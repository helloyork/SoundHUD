// The timers on a computer that does not exist, in whatever state a picture or a test is to show. For the tools that draw
// them, and for the tests of the panel and of the widget.
#pragma once

#include <windows.h>

#include <algorithm>
#include <memory>
#include <string>

#include "core/store.h"
#include "fake_players.h"
#include "fake_sessions.h"
#include "fake_timers.h"
#include "features/timers.h"

class TimersAt {
public:
    // `state` is that of the services. Nothing is taken from a device that cannot be written down, so it gets a file.
    TimersAt(soundhud::Services& services, soundhud::Store& state) {
        wchar_t folder[MAX_PATH] = L"", file[MAX_PATH] = L"";
        GetTempPathW(MAX_PATH, folder);
        GetTempFileNameW(folder, L"mxp", 0, file);
        file_ = file;
        DeleteFileW(file);
        state.Load(file_);
        system->Plug(L"speakers", 0.5f);
        timers = soundhud::RegisterTimers(services, actions, {system, std::make_shared<FakePlayers>(), sessions});
    }
    ~TimersAt() {
        actions = {};
        DeleteFileW(file_.c_str());
    }
    TimersAt(const TimersAt&) = delete;
    TimersAt& operator=(const TimersAt&) = delete;

    void Start(soundhud::TimerKind kind, int minutes) {
        timers->Start(kind, minutes, nullptr);
        Pass(0);
    }
    void Pass(double seconds) {
        do {
            system->Pass(std::min(seconds, 0.25));
            sessions->Pump();
        } while ((seconds -= 0.25) > 0);
    }
    // Something that plays on when the sleep timer has run out.
    void PlayGame() { sessions->Play(L"C:\\game.exe", 7).peak = 0.2f; }

    std::shared_ptr<FakeTimersSystem> system = std::make_shared<FakeTimersSystem>();
    std::shared_ptr<FakeSessions> sessions = std::make_shared<FakeSessions>();
    soundhud::Actions actions;
    std::shared_ptr<soundhud::Timers> timers;

private:
    std::wstring file_;
};
