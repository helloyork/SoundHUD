// The rules on a computer that does not exist: its devices, programs, players, keys and clock. For their tests and those of
// the panel, and for the tool that draws it.
#pragma once

#include <windows.h>

#include <wrl/client.h>

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "core/store.h"
#include "fake_outputs.h"
#include "fake_players.h"
#include "fake_sessions.h"
#include "fake_timers.h"
#include "fake_volume.h"
#include "rules/rules.h"

class RulesAt {
public:
    using Rules = soundhud::rules::Rules;
    using Device = soundhud::audio::OutputDevice;

    // `services` is read when the rules start, so whatever its files are to say has to be in them by then.
    explicit RulesAt(soundhud::Services& services, std::shared_ptr<FakeTimersSystem> clock = std::make_shared<FakeTimersSystem>())
        : system(std::move(clock)), services_(services) {}

    std::shared_ptr<FakeTimersSystem> system;  // the clock, and the volumes of the devices
    std::shared_ptr<FakeSessions> sessions = std::make_shared<FakeSessions>();
    std::shared_ptr<FakePlayers> players = std::make_shared<FakePlayers>();
    std::shared_ptr<FakeOutputs> outputs = std::make_shared<FakeOutputs>();
    Microsoft::WRL::ComPtr<FakeVolume> volume = Microsoft::WRL::Make<FakeVolume>();  // of the current device
    soundhud::audio::VolumeEndpoint endpoint{volume, L"Speakers (Realtek(R) Audio)", soundhud::audio::DeviceForm::Speakers, L"Realtek(R) Audio", L"speakers"};  // until Start
    std::vector<soundhud::rules::AppSound> sounds;
    std::vector<std::pair<std::wstring, bool>> switched;  // by the first id
    bool refusesSounds = false;
    std::vector<std::wstring> heard;  // what Windows' list of programs has
    int readings = 0;                 // how often it was asked for that
    bool shift = false;
    std::function<void(bool awake)> sleep;  // null while nobody listens

    std::shared_ptr<Rules> rules;
    Rules& Start() {
        Rules::Parts parts;
        parts.system = system;
        parts.sessions = sessions;
        parts.players = players;
        parts.outputs = outputs;
        parts.find = [endpoint = endpoint] { return endpoint; };  // on another thread, perhaps when the test is over
        parts.sleep = [this](std::function<void(bool)> told) {
            sleep = std::move(told);
            return std::shared_ptr<void>(this, [this](void*) { sleep = nullptr; });
        };
        parts.shift = [this] { return shift; };
        parts.heard = [this] { return ++readings, heard; };
        parts.sounds = [this] { return sounds; };
        parts.switchSound = [this](const std::vector<std::wstring>& ids, bool on) {
            switched.emplace_back(ids.front(), on);
            if (refusesSounds) return false;
            for (auto& s : sounds)
                if (s.ids == ids) s.on = on;
            return true;
        };
        parts.work = [](std::function<void()> work) { work(); };
        rules = std::make_shared<Rules>(services_, std::move(parts));
        return *rules;
    }

private:
    soundhud::Services& services_;
};
