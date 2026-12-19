// A computer made up for testing the timers: a clock, sleep, and output devices with their volumes.
//
// It has the property of Windows that matters here: a device that is unplugged keeps its mute and its volume, and comes
// back with them. Time passes only in Pass and Sleep, and what is asked for is carried out there or in Pump.
#pragma once

#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "features/timers_system.h"

class FakeTimersSystem : public soundhud::TimersSystem {
public:
    using Device = soundhud::DeviceSound;
    using Sounds = soundhud::DeviceSounds;
    using Change = soundhud::SoundChange;

    // ---- the world, as tests set it up

    std::map<std::wstring, Device> all;  // everything that was ever plugged in
    std::vector<std::wstring> plugged;
    std::wstring current;

    void Plug(const std::wstring& id, float volume = 0.5f, bool makeDefault = false) {
        if (!all.count(id)) all[id] = {id, volume, false};
        plugged.push_back(id);
        if (makeDefault || current.empty()) current = id;
        Tell();
    }
    // Another one becomes the default, as in Windows.
    void Unplug(const std::wstring& id) {
        std::erase(plugged, id);
        if (current == id) current = plugged.empty() ? L"" : plugged.front();
        Tell();
    }
    void MakeDefault(const std::wstring& id) {
        current = id;
        Tell();
    }
    // By somebody else, in the volume flyout, say.
    void SetVolume(const std::wstring& id, float volume) {
        all[id].volume = volume;
        Tell();
    }
    void SetMuted(const std::wstring& id, bool muted) {
        all[id].muted = muted;
        Tell();
    }
    Device& operator[](const std::wstring& id) { return all[id]; }

    bool refuses = false;  // every change fails
    bool dead = false;     // the audio service does not answer
    std::function<void(const std::vector<Change>&)> beforeApply;
    int applies = 0;
    size_t Alarms() const {
        return std::count_if(alarms_.begin(), alarms_.end(), [](const auto& a) { return !a.expired(); });
    }
    bool Watched() const { return Watchers() > 0; }
    size_t Watchers() const {
        return std::count_if(watchers_.begin(), watchers_.end(), [](const auto& w) { return !w.expired(); });
    }

    // ---- time

    double now = 1'765'500'000, awake = 5000;

    // The computer is on. Everything due in between happens at its time.
    void Pass(double seconds) {
        const double end = awake + seconds;
        for (;;) {
            Pump();
            std::shared_ptr<Alarm> next;
            for (const auto& weak : alarms_)
                if (const auto a = weak.lock(); a && !a->rung && (!next || Wait(*a) < Wait(*next))) next = a;
            if (!next || awake + Wait(*next) > end) break;
            Advance(Wait(*next));
            next->rung = true;
            next->then();
            ++rings;
        }
        Advance(end - awake);
        Pump();
    }
    // The computer sleeps; as it wakes, everything that was due by the clock happens.
    void Sleep(double seconds) {
        now += seconds;
        Pass(0);
    }
    int rings = 0;

    // Carries out what was asked for, until nothing more is asked, and says so.
    void Pump() {
        while (!jobs_.empty() || news_) {
            for (const auto& [changes, ticket] : std::exchange(jobs_, {})) Carry(changes, ticket);
            news_ = false;
            const auto everybody = watchers_;
            for (const auto& weak : everybody)
                if (const auto changed = weak.lock()) (*changed)(Read());
        }
    }
    void Tell() { news_ = true; }
    Sounds Read() const {
        Sounds s{.current = current, .applied = applied_, .failed = failed_};
        for (const std::wstring& id : plugged) s.devices.push_back(all.at(id));
        return s;
    }

    // ---- TimersSystem

    double Now() override { return now; }
    double Awake() override { return awake; }
    std::shared_ptr<void> At(double when, std::function<void()> then) override { return Keep({when, true, std::move(then)}); }
    std::shared_ptr<void> After(double seconds, std::function<void()> then) override { return Keep({awake + seconds, false, std::move(then)}); }
    std::shared_ptr<void> Watch(std::function<void(const Sounds&)> changed) override {
        const auto watcher = std::make_shared<std::function<void(const Sounds&)>>(std::move(changed));
        std::erase_if(watchers_, [](const auto& w) { return w.expired(); });
        watchers_.push_back(watcher);
        Tell();
        return watcher;
    }
    uint64_t Apply(std::vector<Change> changes) override {
        jobs_.emplace_back(std::move(changes), ++tickets_);
        return tickets_;
    }
    std::optional<Sounds> ApplyAndWait(std::vector<Change> changes, unsigned) override {
        if (dead) return std::nullopt;
        for (const auto& [c, ticket] : std::exchange(jobs_, {})) Carry(c, ticket);
        Carry(changes, ++tickets_);
        return Read();
    }

private:
    struct Alarm {
        double when;
        bool byClock;
        std::function<void()> then;
        bool rung = false;
    };
    std::shared_ptr<void> Keep(Alarm alarm) {
        std::erase_if(alarms_, [](const auto& a) { return a.expired(); });
        auto kept = std::make_shared<Alarm>(std::move(alarm));
        alarms_.push_back(kept);
        return kept;
    }
    double Wait(const Alarm& a) const { return std::max(0.0, a.when - (a.byClock ? now : awake)); }
    void Advance(double seconds) { now += seconds, awake += seconds; }

    void Carry(const std::vector<Change>& changes, uint64_t ticket) {
        if (!changes.empty()) ++applies;
        if (beforeApply && !changes.empty()) beforeApply(changes);
        failed_ = refuses && !changes.empty();
        applied_ = ticket;
        news_ = true;
        if (failed_) return;
        for (const Change& c : changes) {
            if (std::find(plugged.begin(), plugged.end(), c.device) == plugged.end()) continue;
            Device& d = all[c.device];
            if (c.volume && (!c.from || std::abs(*c.from - d.volume) < 0.002f)) d.volume = *c.volume;
            if (c.muted) d.muted = *c.muted;
        }
    }

    std::vector<std::weak_ptr<Alarm>> alarms_;
    std::vector<std::weak_ptr<std::function<void(const Sounds&)>>> watchers_;  // several features may each think it theirs
    std::vector<std::pair<std::vector<Change>, uint64_t>> jobs_;
    uint64_t tickets_ = 0, applied_ = 0;
    bool failed_ = false, news_ = false;
};
