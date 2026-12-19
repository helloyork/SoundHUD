// Recording devices made up for a test, as audio/mic_mute.h sees them. Those of the computer the tests run on are neither
// read nor touched.
#pragma once

#include <windows.h>

#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "audio/mic_mute.h"
#include "fake_volume.h"

// Marks what somebody else does to a device.
inline constexpr GUID kSomebodyElse = {1, 2, 3, {4}};

// Recording devices that can be plugged in and out. Each remembers its mute while it is away, as Windows does.
class FakeMics : public soundhud::audio::MicSystem {
public:
    struct One {
        Microsoft::WRL::ComPtr<FakeVolume> volume = Microsoft::WRL::Make<FakeVolume>();
        bool main = false, there = true;
        std::wstring name;
    };
    std::map<std::wstring, One> all;
    std::atomic<int> listening = 0, finds = 0;

    FakeVolume& operator[](const std::wstring& id) { return *all.at(id).volume.Get(); }
    void Add(const wchar_t* id, bool main = false, bool muted = false, const wchar_t* name = L"") {
        {
            std::lock_guard<std::mutex> hold(lock_);
            all[id].name = name;
            all[id].main = main;
            all[id].volume->muted = muted;
        }
        Tell();
    }
    void Plug(const wchar_t* id, bool there) {
        {
            std::lock_guard<std::mutex> hold(lock_);
            all.at(id).there = there;
        }
        Tell();
    }
    // Windows gives a device another id, and its mute goes along.
    void Renumber(const std::wstring& from, const std::wstring& to) {
        {
            std::lock_guard<std::mutex> hold(lock_);
            auto one = all.extract(from);
            one.key() = to;
            all.insert(std::move(one));
        }
        Tell();
    }
    // Windows tells of that as of a device that comes or goes.
    void MakeMain(const std::wstring& id) {
        {
            std::lock_guard<std::mutex> hold(lock_);
            for (auto& [other, one] : all) one.main = other == id;
        }
        Tell();
    }
    void ByHand(const wchar_t* id, bool muted) { (*this)[id].SetMute(muted, &kSomebodyElse); }
    bool Muted(const wchar_t* id) { return (*this)[id].muted; }
    size_t Registered() {
        size_t n = static_cast<size_t>(listening.load());
        for (auto& [id, one] : all) n += one.volume->Listeners();
        return n;
    }

    std::vector<soundhud::audio::MicEndpoint> Find() override {
        ++finds;
        std::lock_guard<std::mutex> hold(lock_);
        std::vector<soundhud::audio::MicEndpoint> found;
        for (const auto& [id, one] : all)
            if (one.there) found.push_back({id, one.main, one.volume, one.name});
        return found;
    }
    std::shared_ptr<void> Listen(std::function<void()> changed) override {
        {
            std::lock_guard<std::mutex> hold(lock_);
            changed_ = std::move(changed);
        }
        ++listening;
        return std::shared_ptr<void>(this, [](void* self) { --static_cast<FakeMics*>(self)->listening; });
    }

private:
    void Tell() {
        std::function<void()> changed;
        {
            std::lock_guard<std::mutex> hold(lock_);
            if (listening) changed = changed_;
        }
        if (changed) changed();
    }
    std::mutex lock_;
    std::function<void()> changed_;
};
