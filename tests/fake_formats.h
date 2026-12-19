// What playback devices are set to, made up for a test.
#pragma once

#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "audio/device_format.h"

class FakeFormats : public soundhud::audio::DeviceFormats {
public:
    using Format = soundhud::audio::SampleFormat;
    using Settings = soundhud::audio::DeviceSettings;

    std::map<std::wstring, Settings> devices;
    std::map<std::wstring, std::vector<Format>> offers;
    bool refuse = false;
    bool wait = false;  // keep work back until Finish
    int asked = 0;      // for what a device takes
    std::vector<Format> set;
    std::vector<bool> allowed;

    void Finish() {
        std::vector<std::function<void()>> work;
        work.swap(work_);
        for (const auto& w : work) w();
    }
    // Somebody has changed it, or it has been read for the first time.
    void Tell() {
        std::erase_if(watchers_, [](const auto& w) { return w.expired(); });
        const auto all = watchers_;
        for (const auto& weak : all)
            if (const auto w = weak.lock(); w && devices.contains(w->id)) w->changed(devices[w->id]);
    }
    size_t Watchers() const {
        return std::count_if(watchers_.begin(), watchers_.end(), [](const auto& w) { return !w.expired(); });
    }

    std::shared_ptr<void> Watch(const std::wstring& id, std::function<void(const Settings&)> changed) override {
        auto watcher = std::make_shared<Watcher>(Watcher{id, std::move(changed)});
        watchers_.push_back(watcher);
        return watcher;  // what it is set to comes with the next Tell, as it comes later in the real one
    }
    std::vector<Format> Offered(const std::wstring& id) override {
        ++asked;
        return offers[id];
    }
    bool SetFormat(const std::wstring& id, const Format& format, Settings* now) override {
        set.push_back(format);
        if (!refuse) devices[id].format = format;
        *now = devices[id];
        return !refuse;
    }
    bool SetExclusive(const std::wstring& id, bool allow, Settings* now) override {
        allowed.push_back(allow);
        if (!refuse) devices[id].exclusive = allow;
        *now = devices[id];
        return !refuse;
    }
    void Run(std::function<void()> work) override {
        if (wait) work_.push_back(std::move(work));
        else work();
    }

private:
    struct Watcher {
        std::wstring id;
        std::function<void(const Settings&)> changed;
    };
    std::vector<std::weak_ptr<Watcher>> watchers_;
    std::vector<std::function<void()>> work_;
};
