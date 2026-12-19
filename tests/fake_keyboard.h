// A keyboard that a test presses: the state machine that sits in the keyboard hook, and Services::keys on top of it as
// features have it, without a hook, its thread or a desktop.
//
//   FakeKeyboard keyboard;
//   Services services{..., .keys = keyboard.keys};
//   keyboard.Press(VK_RCONTROL);     // handler(true); returns whether the program in front got the press as well
//   keyboard.Release(VK_RCONTROL);   // handler(false)
//
// What a hook reports is handled by the time these return. With `later`, it waits for Deliver(), as it does for a UI thread
// that is busy. The answer to a pick while the wheel is open needs a Deliver() in any case: it never comes from inside Pick.
#pragma once

#include <windows.h>

#include <cstdint>
#include <deque>
#include <set>
#include <utility>
#include <vector>

#include "app/keys.h"
#include "wheel/chord.h"
#include "wheel/hook.h"

class FakeKeyboard : public wheel::KeyRequests {
public:
    // Win+Shift+Z is the wheel's, as in SoundHUD.
    explicit FakeKeyboard(std::vector<wheel::Chord> hotkeys = {})
        : tracker({wheel::kModWin | wheel::kModShift, 'Z'}, {}, std::move(hotkeys)) {}

    wheel::ChordTracker tracker;
    soundhud::HookKeys keys{*this};

    bool later = false;                // keep what the hook reports until Deliver
    uint32_t time = 1000;              // the clock, in milliseconds
    std::vector<wheel::Event> others;  // what the hook reported that is not about single keys: the wheel, a hotkey, Esc
    int requests = 0;                  // how often something was asked of the hook

    // True when the key goes on to the program in front. A press of a key that is down is a repeat.
    bool Press(uint32_t key, uint32_t scan = 0) { return Send(key, true, scan); }
    bool Release(uint32_t key, uint32_t scan = 0) { return Send(key, false, scan); }
    bool Tap(uint32_t key) {
        const bool passed = Press(key);
        return Release(key) && passed;
    }
    // Another program's hook, which decides after this one, keeps the press.
    void PressKeptByAnother(uint32_t key) { Send(key, true, 0, true); }

    // Let go of where the hook cannot see it: in a UAC prompt, or on the lock screen. Wait finds out.
    void ReleaseUnseen(uint32_t key) { system_.erase(key); }
    // Everything the system counts as down.
    const std::set<uint32_t>& Down() const { return system_; }
    // A button of the mouse goes down and up.
    void Click() { clicked_ = true; }

    // This much time passes, with the checks the hook makes every 50 ms while it needs them. Returns how many it made.
    int Wait(uint32_t ms) {
        int checks = 0;
        for (const uint32_t end = time + ms; time < end;) {
            time += 50;
            if (!tracker.NeedsChecks()) continue;
            ++checks;
            for (uint32_t key = 0; (key = tracker.NextWatchedDown(key)) != 0;)
                if (tracker.CheckWatched(key, system_.contains(key))) Report(wheel::Event::Up, key);
            if (tracker.Picking() && tracker.CheckPick(time, std::exchange(clicked_, false)) == wheel::Event::Picked)
                Report(wheel::Event::Picked, 0);
            if (!later) Deliver();
        }
        return checks;
    }
    void Deliver() {
        while (!waiting_.empty()) {
            const auto [event, news] = waiting_.front();
            waiting_.pop_front();
            keys.OnEvent(event, news);
        }
    }

    void Watch(uint32_t key, bool on) override {
        ++requests;
        tracker.Watch(key, on);
    }
    void Take(uint32_t key, bool on) override {
        ++requests;
        tracker.Take(key, on);
    }
    void Pick(bool on) override {
        ++requests;
        if (!on) tracker.EndPick();
        else if (!tracker.Pick(time, std::exchange(clicked_, false))) Report(wheel::Event::Picked, 0);
    }
    uint32_t Asked() const override { return static_cast<uint32_t>(requests); }
    void TakenWasHeard() override { tracker.TakenWasHeard(); }

private:
    bool Send(uint32_t key, bool down, uint32_t scan, bool keptByAnother = false) {
        time += 10;
        const wheel::Verdict v = tracker.OnKey(key, down, time, scan);
        if (v.event == wheel::Event::Taken || v.event == wheel::Event::Picked) Report(v.event, v.key, v.repeat);
        else if (v.event != wheel::Event::None) others.push_back(v.event);
        if (v.watched == wheel::Event::Up) Report(wheel::Event::Up, v.key);
        if (v.watched == wheel::Event::Down) {
            if (keptByAnother) tracker.WatchedWasKept(v.key);
            else Report(wheel::Event::Down, v.key);
        }
        const bool passed = !v.swallow && !keptByAnother;
        if (passed && down) system_.insert(key);
        if (passed && !down) system_.erase(key);
        if (!later) Deliver();
        return passed;
    }
    // Through the message, so that what does not fit into it is noticed here.
    void Report(wheel::Event event, uint32_t key, bool repeat = false) {
        waiting_.push_back({event, wheel::UnpackKeyNews(wheel::PackKeyNews({key, repeat, Asked()}))});
    }

    std::set<uint32_t> system_;
    std::deque<std::pair<wheel::Event, wheel::KeyNews>> waiting_;
    bool clicked_ = false;
};
