// The wheel's keyboard model: hold a chord to open the wheel, steer with four keys, let go of the
// chord to choose. Next to it, hotkeys that do one thing each time they are pressed, Esc for something
// else of the program's that is open, and single keys: one that is held, some that are taken over, and "press a key".
//
// ChordTracker is a pure state machine. It is fed every key event the low-level hook sees and says
// what to do with each one, so the hook around it stays a thin shell and the behaviour can be tested
// without a keyboard.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "wheel/geometry.h"

namespace wheel {

enum Mod : uint32_t { kModCtrl = 1, kModAlt = 2, kModShift = 4, kModWin = 8 };

struct Chord {
    uint32_t mods = 0;  // Mod bits; all of them must be held, and no others
    uint32_t vk = 0;    // the trigger key, a Windows virtual-key code
    bool operator==(const Chord&) const = default;
};

// "win+shift+z" -> {kModWin | kModShift, 'Z'}. Case-insensitive. Accepts letters, digits and F1-F24
// as the trigger. Returns false for anything else.
bool ParseChord(const std::wstring& text, Chord* out);
std::wstring FormatChord(const Chord& chord);  // "Win+Shift+Z"

// The keys that steer the wheel while it is open, as virtual-key codes.
struct SteerKeys {
    uint32_t up = 'I', left = 'J', down = 'K', right = 'L';
};

enum class Event {
    None,
    Open,    // the chord went down: show the wheel
    Steer,   // the steering keys now spell `direction` (None when they cancel out)
    Commit,  // part of the chord was let go: run the selection, if there is one
    Cancel,  // Esc, or the chord's release was lost: close without running anything
    Hotkey,  // hotkey number `hotkey` was pressed
    Escape,  // Esc, while TakeEscape asks for it
    Down,    // a key that Watch names went down, and goes on to the program in front
    Up,      // it is up again, or its release was lost
    Taken,   // a press or a repeat of a key that Take names
    Picked,  // the key that Pick waited for, or 0 for none
};

struct Verdict {
    bool swallow = false;  // keep this key from the system and from the foreground program
    Event event = Event::None;
    Direction direction = Direction::None;  // with Steer
    int hotkey = 0;                         // with Hotkey
    uint32_t key = 0;                       // with Taken and Picked; and the key of `watched`
    bool repeat = false;                    // with Taken: the key is held, and this is not its press
    // Down, Up or None, beside what `event` says: letting go of a Shift can end the wheel and somebody's speech at once.
    Event watched = Event::None;
};

class ChordTracker {
public:
    explicit ChordTracker(Chord chord, SteerKeys keys = {}, std::vector<Chord> hotkeys = {});

    // vk as the low-level hook reports it, with left and right modifiers told apart (VK_LSHIFT,
    // VK_RSHIFT, ...). `down` is true for key-down and auto-repeat. `time` is when, in milliseconds on any
    // clock, or 0 when that is not known; it tells a key that is held from one whose release was never
    // reported, which would otherwise swallow the key's next press. `scan` is which key of the keyboard it is, the hook's
    // scan code with 0x100 for an extended key, or 0 when that is not known either.
    Verdict OnKey(uint32_t vk, bool down, uint32_t time = 0, uint32_t scan = 0);

    // Whether the next press of Esc without modifiers is reported (Event::Escape) and kept from the program in
    // front. An open wheel comes first: its Esc is Cancel.
    void TakeEscape(bool take) { takeEscape_ = take; }

    // Whether what a press of this key does depends on the modifiers that are held.
    bool IsTrigger(uint32_t vk) const;

    // Corrects what the tracker believes about one modifier key (VK_LSHIFT, VK_RWIN, ...; other
    // keys are ignored). Its belief comes from the events it is shown, and some releases never
    // reach a low-level hook: the one after Win+L happens on the lock screen, and one made while
    // an elevated window is in front is withheld from a hook that is not elevated. Left alone, a
    // missed release keeps the modifier "held" for good and the chord opens without it (Shift+Z,
    // or Z alone, opening a Win+Shift+Z wheel). So before a press of the trigger key is judged,
    // the hook asks the system which modifiers are really down and passes each of them here.
    void SyncModifier(uint32_t vk, bool down);

    // The same for a wheel that is open: if a UAC prompt, the lock screen or an elevated window comes to the
    // front while the chord is held, its release is never reported and the wheel would stay open for good.
    // So while it is open the hook syncs the modifiers every now and then and calls this. When those of the
    // chord are no longer held, the wheel closes and this returns Cancel: whatever was selected, the user
    // has been somewhere else since. Otherwise None.
    //
    // Only modifiers can be checked. The system never saw the trigger go down, because its press was
    // swallowed. A chord without modifiers therefore stays open until its key or Esc is pressed again.
    Event CheckHeld();

    // Ends an open wheel from outside. Keys whose press was swallowed still have their release
    // swallowed, so the foreground program never sees half a keystroke.
    void Close();

    uint32_t HeldMods() const;  // Mod bits, as far as they are known

    bool IsOpen() const { return open_; }
    const Chord& chord() const { return chord_; }
    const std::vector<Chord>& hotkeys() const { return hotkeys_; }

    // ---- Single keys. Who comes first: Pick, then the wheel, the hotkeys and Esc, then Take. Watch takes nothing from
    // anybody and is told of what is left: the presses that reach the program in front.

    // Reports when this key goes down (Verdict::watched is Down, once) and when it is up again (Up). The key is not
    // swallowed. A press that is swallowed for something else is not reported, nor is one from before this call: neither
    // has an Up then. Any key, also a modifier by itself, which can be one of the wheel's chord as well: both work.
    void Watch(uint32_t vk, bool on);

    // Swallows this key, whatever modifiers are held, and reports its presses and repeats (Event::Taken). A key that is
    // down already is let go of first: its repeats and its release go to the program that had its press. The other way
    // round, the rest of a press that was taken is swallowed also after this has ended, and not reported. Not for
    // modifiers, which the system has to see.
    void Take(uint32_t vk, bool on);
    // Whoever takes keys has to say so each time it has got to one. When the last one has not been heard of for half a
    // second, the program hangs, and keys that do nothing would be worse than none taken: they pass, the repeats of one
    // that is held included, until this is called again.
    void TakenWasHeard() { unheard_ = false; }

    // The next key that goes down is reported (Event::Picked) and swallowed up to its release, whatever it would have
    // done otherwise, and a modifier too. Esc means none. Returns false while the wheel is open. `now` is on the clock of
    // OnKey's `time`; `mouse` says whether a button of the mouse is down.
    bool Pick(uint32_t now, bool mouse);
    void EndPick() { picking_ = false; }
    // Ends a pick, with Event::Picked for none, once a button of the mouse has been pressed or 10 s are over; None otherwise.
    Event CheckPick(uint32_t now, bool mouse);
    bool Picking() const { return picking_; }

    // A release can get lost for a watched key as for the chord (see CheckHeld). The system counts this key as down, since
    // its press went on, so while there is one the hook asks every now and then. The first watched key after this one that
    // was reported Down and not Up, or 0:
    uint32_t NextWatchedDown(uint32_t after = 0) const;
    bool IsWatchedDown(uint32_t vk) const { return vk < 256 && Is(vk, kWatchedDown); }
    // What the system says about it. Returns true when its release was lost: the hook reports Up, and the next press is a
    // new one. The first answer after the press does not count, as the system takes note of a press a moment after the hook
    // has returned.
    bool CheckWatched(uint32_t vk, bool down);
    // Another program's hook has kept the press from everybody, so it is none. Its repeats are not presses either.
    void WatchedWasKept(uint32_t vk);

    // Whether the hook has to look every now and then, at what it is not told: the chord, watched keys, the mouse and the
    // clock. Not once while this is false.
    bool NeedsChecks() const { return open_ || watchedDown_ || picking_; }

private:
    Verdict Decide(uint32_t vk, bool down, bool fresh, uint32_t scan);
    Verdict OnKeyWhileOpen(uint32_t vk, bool down, bool fresh);
    Verdict TakeOrPass(uint32_t vk, bool down, bool fresh);
    bool TooLateForARepeat(uint32_t vk, uint32_t time) const;
    uint32_t AsItWentDown(uint32_t vk, bool down, uint32_t time, uint32_t scan);
    int HotkeyIndex(uint32_t vk) const;
    bool ChordModsHeld() const;
    int SteerIndex(uint32_t vk) const;

    // What is known about each key, in one byte, so that looking a key up costs one read.
    enum KeyState : uint8_t {
        // It is down. So an auto-repeat can be told from a fresh press, and a key that was down before the wheel opened
        // is known to belong to the foreground program: we never take its repeats or its release, or the program would be
        // left with a key it thinks is stuck.
        kDown = 1,
        kOurs = 2,          // its press was swallowed, and its repeats and its release will be too
        kWatched = 4,
        kWatchedDown = 8,   // and reported as Down
        kWatchedSeen = 16,  // and the system has been asked about it since
        kTaken = 32,
        kTakenDown = 64,    // the press was reported as Taken, so the repeats are as well
    };
    bool Is(uint32_t vk, uint8_t state) const { return (state_[vk] & state) != 0; }
    void Set(uint32_t vk, uint8_t state) { state_[vk] |= state; }
    void Clear(uint32_t vk, uint8_t state) { state_[vk] &= static_cast<uint8_t>(~state); }

    Chord chord_;
    SteerKeys keys_;
    std::vector<Chord> hotkeys_;
    bool takeEscape_ = false;
    bool open_ = false;
    bool steer_[4] = {};
    uint8_t modDown_ = 0;  // bits: LCtrl RCtrl LAlt RAlt LShift RShift LWin RWin
    int watchedDown_ = 0;  // how many keys are kWatchedDown
    bool picking_ = false;
    uint32_t pickFrom_ = 0;  // when it began
    bool mouse_ = false;     // whether a button was down when the pick last looked
    bool unheard_ = false;   // a key was reported as Taken, and nobody has said that it arrived
    uint32_t unheardFrom_ = 0;  // since when
    bool nobodyHears_ = false;  // which is too long ago at the key of the moment
    uint8_t state_[256] = {};       // KeyState bits
    uint32_t downAt_[256] = {};     // when each key was last reported down
    uint8_t wentDownAs_[512] = {};  // by scan code: the key it was when it went down
};

}  // namespace wheel
