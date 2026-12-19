// The app recorder over made-up sessions, with a recorder that writes nothing: it has what a test or a picture puts into it, and
// writes down what it is asked to do.
#pragma once

#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "fake_sessions.h"
#include "fake_timers.h"
#include "features/app_recording.h"

class FakeAppRecorder : public soundhud::AppRecorder {
public:
    struct Life {
        soundhud::audio::CaptureState state;
        std::vector<soundhud::RecordedProcess> processes;
        bool stopped = false, ended = false, gone = false, held = false, sounded = true;
        DWORD error = ERROR_SUCCESS;
        std::wstring path;
        double seconds = 0;
        std::function<std::wstring(int)> name;
        std::function<void()> changed;
        std::function<float(double ago)> wave;  // for drawing

        void Is(soundhud::audio::CaptureState::Kind kind) {
            state.kind = kind;
            changed();
        }
        // This process has exited.
        void Exit(DWORD pid) {
            for (auto& p : processes)
                if (p.pid == pid) p.ended = true;
            changed();
        }
        // All of it is in the file.
        void End(double length, DWORD why = ERROR_SUCCESS) {
            ended = true;
            seconds = length;
            error = why;
            changed();
        }
    };
    explicit FakeAppRecorder(std::shared_ptr<Life> l) : life(std::move(l)) {}
    ~FakeAppRecorder() override { life->gone = true; }
    void Stop() override { life->stopped = true; }
    const soundhud::audio::CaptureState& State() const override { return life->state; }
    bool Ended() const override { return life->ended; }
    DWORD Error() const override { return life->error; }
    const std::wstring& Path() const override { return life->path; }
    double Seconds() const override { return life->seconds; }
    bool Sounded() const override { return life->sounded; }
    std::vector<soundhud::RecordedProcess> Processes() const override { return life->processes; }
    void Follow(const soundhud::Followed& change) override {
        for (const DWORD pid : change.add) life->processes.push_back({pid});
        std::erase_if(life->processes, [&](const auto& p) { return std::ranges::find(change.drop, p.pid) != change.drop.end(); });
    }
    void Hold(bool hold) override { life->held = hold; }
    double Envelope(double seconds, soundhud::audio::Column* out, size_t count) const override {
        for (size_t i = 0; i < count; ++i) {
            const double ago = seconds * static_cast<double>(count - i) / static_cast<double>(count);
            const float v = life->wave ? life->wave(ago) : 0.0f;
            out[i] = {{-v, -v}, {v, v}};
        }
        return 0;
    }
    const std::shared_ptr<Life> life;
};

// Processes as a test puts them up.
class FakeProcesses : public soundhud::audio::ProcessFacts {
public:
    explicit FakeProcesses(const std::map<DWORD, DWORD>& parents) : parents_(parents) {}
    std::optional<soundhud::audio::Process> Find(DWORD pid) override {
        const auto at = parents_.find(pid);
        return at == parents_.end() ? std::nullopt : std::optional(soundhud::audio::Process{.parent = at->second});
    }

private:
    const std::map<DWORD, DWORD> parents_;
};

class RecordingAt {
public:
    static constexpr double kClock = 1'796'000'000;  // a day in 2026

    RecordingAt(soundhud::Services& services, std::shared_ptr<FakeSessions> sessions) {
        services.settings.Section(L"replay").Set(L"folder", L"D:\\Recordings");
        recording = soundhud::RegisterAppRecording(services, actions, std::move(sessions), {
            .record = [this](const std::vector<DWORD>& processes, auto name, auto changed) {
                auto life = std::make_shared<FakeAppRecorder::Life>();
                for (const DWORD pid : processes) life->processes.push_back({pid});
                life->name = std::move(name);
                life->changed = std::move(changed);
                life->path = life->name(1);
                made.push_back(life);
                return std::make_unique<FakeAppRecorder>(life);
            },
            .after = [clock = clock](double seconds, std::function<void()> then) { return clock->After(seconds, std::move(then)); },
            .now = [clock = clock] { return clock->awake; },
            .clock = [clock = clock] { return kClock + clock->awake; },
            .processes = [this] { return std::make_unique<FakeProcesses>(parents); }});
    }
    soundhud::SectorAction& Sector() { return *actions.Find(L"record"); }
    FakeAppRecorder::Life& Last() { return *made.back(); }

    std::map<DWORD, DWORD> parents;  // of the processes that run
    std::vector<std::shared_ptr<FakeAppRecorder::Life>> made;
    std::shared_ptr<FakeTimersSystem> clock = std::make_shared<FakeTimersSystem>();
    soundhud::Actions actions;
    std::shared_ptr<soundhud::AppRecording> recording;
};
