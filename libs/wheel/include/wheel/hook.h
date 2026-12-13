// Runs a low-level keyboard hook on its own thread and drives a ChordTracker with it.
//
// A low-level hook rather than RegisterHotKey, because the wheel needs what RegisterHotKey cannot
// give: the chord's release, the steering keys while it is held, and first claim on combinations
// the system or another program already registered. The hook has its own thread so that nothing
// the UI thread does can delay keystrokes system-wide or make Windows drop the hook for being slow.
#pragma once

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <vector>

#include "wheel/chord.h"

namespace wheel {

// What a program can ask of the hook about single keys, as ChordTracker describes it. Apart from KeyboardHook so that tests
// can stand in for it. From the thread that starts the hook; keys asked for before that are watched and taken from the start.
//
// Asking does not wait for the hook's thread, so events from before can still be on their way. Each event says how many
// requests had reached the hook when it happened (KeyNews::asked); one that says less than Asked() did after a request is
// older than that request and not an answer to it.
class KeyRequests {
public:
    virtual ~KeyRequests() = default;
    virtual void Watch(uint32_t vk, bool on) = 0;
    virtual void Take(uint32_t vk, bool on) = 0;
    // The answer is Event::Picked, whatever it is, and it comes at once while the wheel is open or there is no hook; after
    // Pick(false) there is none.
    virtual void Pick(bool on) = 0;
    virtual uint32_t Asked() const = 0;
    // Event::Taken has arrived. Say so for each one: see ChordTracker::TakenWasHeard.
    virtual void TakenWasHeard() {}
};

// What the lParam of Down, Up, Taken and Picked says.
struct KeyNews {
    uint32_t key = 0;     // 0 with Picked: none
    bool repeat = false;  // with Taken
    uint32_t asked = 0;
};
LPARAM PackKeyNews(const KeyNews& news);
KeyNews UnpackKeyNews(LPARAM lp);

class KeyboardHook : public KeyRequests {
public:
    KeyboardHook() = default;
    ~KeyboardHook() override { Stop(); }
    KeyboardHook(const KeyboardHook&) = delete;
    KeyboardHook& operator=(const KeyboardHook&) = delete;

    // Events are posted to `target` as `message`, with the Event in the low word of wParam and lParam:
    //   Open    the foreground window at the moment the chord went down (an HWND), captured before
    //           anything of ours can appear, so actions aimed at "the current program" hit the right one
    //   Hotkey  the same; the high word of wParam is the hotkey's place in `hotkeys`
    //   Steer   the Direction, as an int
    //   Down, Up, Taken, Picked   see UnpackKeyNews
    // Only one hook may run per process. Returns false if the hook could not be installed.
    bool Start(const Chord& chord, HWND target, UINT message, SteerKeys keys = {}, std::vector<Chord> hotkeys = {});
    void Stop();

    // While `window` is not null, Esc is taken for it, whether it has the focus or not: the event is Escape, and
    // no program gets the key, not even its release after the window is gone. Except when the user is clearly
    // somewhere else: in a window on another monitor, or in one that is in front of `window`. `from` is never
    // somewhere else: the window that was in front when `window` appeared, which may have kept the focus although
    // the user is done with it. From any thread.
    void TakeEscapeFor(HWND window, HWND from = nullptr) {
        escapeFrom_ = from;
        escapeFor_ = window;
    }

    // Tells the tracker the wheel was closed some other way, from any thread.
    void CloseWheel();

    void Watch(uint32_t vk, bool on) override;
    void Take(uint32_t vk, bool on) override;
    void Pick(bool on) override;
    uint32_t Asked() const override { return asked_; }
    void TakenWasHeard() override { takenHeard_ = true; }

private:
    static LRESULT CALLBACK Proc(int code, WPARAM wp, LPARAM lp);
    static DWORD WINAPI ThreadMain(void* param);
    void Dispatch(const Verdict& v);
    void DispatchKey(Event event, uint32_t key, bool repeat = false);
    void Ask(WORD what, uint32_t vk, bool on);
    void Answer(WORD what, uint32_t vk, bool on);
    void SyncModifiers();
    void LookAgain();
    void CheckWhileNeeded();
    bool EscapeIsOurs() const;

    ChordTracker tracker_{Chord{}};
    HWND target_ = nullptr;
    UINT message_ = 0;
    HANDLE thread_ = nullptr;
    DWORD threadId_ = 0;
    HANDLE ready_ = nullptr;
    bool installed_ = false;
    std::atomic<HWND> escapeFor_ = nullptr;
    std::atomic<HWND> escapeFrom_ = nullptr;
    std::atomic<bool> takenHeard_ = false;  // news for the tracker, which it gets with the next key
    // The starting thread's: what has been asked for, for Start.
    bool watched_[256] = {}, taken_[256] = {};
    uint32_t asked_ = 0;
    // The hook thread's.
    uint32_t heard_ = 0;   // how many requests have arrived
    UINT_PTR checks_ = 0;  // its timer, only while ChordTracker::NeedsChecks
};

}  // namespace wheel
