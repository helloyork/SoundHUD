// The microphone on a computer that does not exist: made-up devices, keys and time. For the tests of everything that
// shows or changes it, and for the tools that draw that.
//
// A UiThread (posted.h) has to be there: the devices are found in the background, as the real ones are.
#pragma once

#include <windows.h>

#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <string>

#include "core/store.h"
#include "fake_mics.h"
#include "fake_outputs.h"
#include "fake_timers.h"
#include "features/microphone.h"
#include "posted.h"

// One that nobody has looked at, for what only needs to have one.
inline std::shared_ptr<mixbar::Microphone> IdleMicrophone(mixbar::Services& services) {
    const auto clock = std::make_shared<FakeTimersSystem>();
    return std::make_shared<mixbar::Microphone>(
        services, mixbar::Microphone::Parts{std::make_shared<FakeMics>(),
                                            [clock](double seconds, std::function<void()> then) { return clock->After(seconds, std::move(then)); }});
}

class MicrophoneAt {
public:
    using State = mixbar::Microphone::State;

    // `state` is that of the services. Nothing is muted that cannot be written down, so it
    // gets a file. There is one microphone, "headset", and Start begins.
    MicrophoneAt(mixbar::Services& services, mixbar::Store& state) : services_(services), state_(state) {
        wchar_t folder[MAX_PATH] = L"", file[MAX_PATH] = L"";
        GetTempPathW(MAX_PATH, folder);
        GetTempFileNameW(folder, L"mxm", 0, file);
        file_ = file;
        DeleteFileW(file);
        state_.Load(file_);
        mics->Add(L"headset", true);
    }
    ~MicrophoneAt() {
        Exit();
        DeleteFileW(file_.c_str());
    }
    MicrophoneAt(const MicrophoneAt&) = delete;
    MicrophoneAt& operator=(const MicrophoneAt&) = delete;

    // Mixbar starts; `key` is what settings.json has for push to talk.
    void Start(uint32_t key = 0) {
        if (key) mixbar::WriteTalkKey(services_.settings, key);
        parts = mixbar::RegisterMicrophone(services_, actions, {mics, Clock()}, inputs);
        microphone = parts.microphone;
    }
    // And exits.
    void Exit() {
        actions = {};
        parts = {};
        microphone = nullptr;
    }
    // It is ended by force, and state.json and the devices stay as they are.
    void Crash() {
        const std::string before = File();
        std::map<std::wstring, bool> muted;
        for (auto& [id, one] : mics->all) muted[id] = one.volume->muted;
        Exit();
        std::ofstream(file_, std::ios::binary) << before;
        for (auto& [id, one] : mics->all) one.volume->muted = muted[id];
        state_.Load(file_);
    }
    std::string File() const {
        std::ifstream in(file_, std::ios::binary);
        return {std::istreambuf_iterator<char>(in), {}};
    }
    const std::wstring& Path() const { return file_; }

    mixbar::After Clock() const {
        return [clock = clock](double seconds, std::function<void()> then) { return clock->After(seconds, std::move(then)); };
    }
    State Now() const { return microphone->Now(); }
    // Until it is in this state. What is going on in the background gets its time.
    bool Until(State state) {
        return LookUntil([&] { return Now() == state; });
    }
    // Whether programs get sound from this device.
    bool Heard(const wchar_t* id) { return !mics->Muted(id); }
    mixbar::SectorAction& Sector() { return *actions.Find(L"mic.mute"); }

    std::shared_ptr<FakeMics> mics = std::make_shared<FakeMics>();
    std::shared_ptr<FakeOutputs> inputs = std::make_shared<FakeOutputs>();
    std::shared_ptr<FakeTimersSystem> clock = std::make_shared<FakeTimersSystem>();
    mixbar::Actions actions;
    mixbar::MicrophoneParts parts;
    std::shared_ptr<mixbar::Microphone> microphone;

private:
    mixbar::Services& services_;
    mixbar::Store& state_;
    std::wstring file_;
};
