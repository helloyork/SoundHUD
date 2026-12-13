#include "wheel/chord.h"

#include <windows.h>

#include <cwctype>
#include <utility>

#include "wheel/keys.h"

namespace wheel {

namespace {

// A key that is held repeats, the first time after a second at most. (Filter Keys can be set to take two.)
constexpr uint32_t kLongestRepeatMs = 2500;

// How long "press a key" waits.
constexpr uint32_t kPickMs = 10000;

// A program that takes keys and has not got to one after this long hangs.
constexpr uint32_t kHeardWithin = 500;

// The scan code of the left Ctrl that Windows makes up in front of the right Alt where that is AltGr. Nobody pressed it.
constexpr uint32_t kAltGrCtrl = 0x21D;

// Which bit of ChordTracker::modDown_ a modifier key sets, or -1 if it is not a modifier.
int ModifierBit(uint32_t vk) {
    switch (vk) {
    case VK_LCONTROL: return 0;
    case VK_RCONTROL: return 1;
    case VK_LMENU: return 2;
    case VK_RMENU: return 3;
    case VK_LSHIFT: return 4;
    case VK_RSHIFT: return 5;
    case VK_LWIN: return 6;
    case VK_RWIN: return 7;
    default: return -1;
    }
}

// What a chord can end with.
bool IsTriggerKey(uint32_t vk) {
    return (vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9') || (vk >= VK_F1 && vk <= VK_F24);
}

// Text that a program types without a key, the code that programs press to hide a Win key from the Start menu, and what
// Windows has no code for (a laptop's Fn).
bool IsNoKey(uint32_t vk) {
    return vk == VK_PACKET || vk == 0xE8 || vk >= 0xFF;
}

}  // namespace

bool ParseChord(const std::wstring& text, Chord* out) {
    Chord c;
    std::wstring t;
    for (wchar_t ch : text)
        if (!std::iswspace(ch)) t += static_cast<wchar_t>(std::towlower(ch));
    size_t start = 0;
    for (;;) {
        const size_t plus = t.find(L'+', start);
        const std::wstring tok = t.substr(start, plus == std::wstring::npos ? std::wstring::npos : plus - start);
        if (tok == L"ctrl" || tok == L"control") c.mods |= kModCtrl;
        else if (tok == L"alt") c.mods |= kModAlt;
        else if (tok == L"shift") c.mods |= kModShift;
        else if (tok == L"win") c.mods |= kModWin;
        else if (const uint32_t key = ParseKey(tok); IsTriggerKey(key) && !c.vk) c.vk = key;
        else return false;
        if (plus == std::wstring::npos) break;
        start = plus + 1;
    }
    if (!c.vk) return false;
    *out = c;
    return true;
}

std::wstring FormatChord(const Chord& chord) {
    std::wstring s;
    if (chord.mods & kModWin) s += L"Win+";
    if (chord.mods & kModCtrl) s += L"Ctrl+";
    if (chord.mods & kModAlt) s += L"Alt+";
    if (chord.mods & kModShift) s += L"Shift+";
    return s + KeyName(chord.vk);
}

ChordTracker::ChordTracker(Chord chord, SteerKeys keys, std::vector<Chord> hotkeys)
    : chord_(chord), keys_(keys), hotkeys_(std::move(hotkeys)) {}

uint32_t ChordTracker::HeldMods() const {
    uint32_t m = 0;
    if (modDown_ & 0x03) m |= kModCtrl;
    if (modDown_ & 0x0C) m |= kModAlt;
    if (modDown_ & 0x30) m |= kModShift;
    if (modDown_ & 0xC0) m |= kModWin;
    return m;
}

bool ChordTracker::ChordModsHeld() const {
    return (HeldMods() & chord_.mods) == chord_.mods;
}

// The hotkey that a press of this key is with the modifiers that are held, or -1.
int ChordTracker::HotkeyIndex(uint32_t vk) const {
    for (size_t i = 0; i < hotkeys_.size(); ++i)
        if (hotkeys_[i].vk == vk && hotkeys_[i].mods == HeldMods()) return static_cast<int>(i);
    return -1;
}

bool ChordTracker::IsTrigger(uint32_t vk) const {
    if (vk == chord_.vk || (vk == VK_ESCAPE && takeEscape_)) return true;
    for (const Chord& h : hotkeys_)
        if (h.vk == vk) return true;
    return false;
}

int ChordTracker::SteerIndex(uint32_t vk) const {
    if (vk == keys_.up) return 0;
    if (vk == keys_.left) return 1;
    if (vk == keys_.down) return 2;
    if (vk == keys_.right) return 3;
    return -1;
}

void ChordTracker::SyncModifier(uint32_t vk, bool down) {
    const int bit = ModifierBit(vk);
    // One that was picked is down, and the system was never told.
    if (bit < 0 || Is(vk, kOurs)) return;
    if (down) {
        Set(vk, kDown);
        modDown_ |= static_cast<uint8_t>(1u << bit);
    } else {
        Clear(vk, kDown);
        modDown_ &= static_cast<uint8_t>(~(1u << bit));
    }
}

Event ChordTracker::CheckHeld() {
    if (!open_ || ChordModsHeld()) return Event::None;
    Close();
    // The releases of the keys we took are lost as well. Still waiting for them would swallow the next press
    // of each, and the chord would not open the next time. Keys that belong to the foreground program are
    // left as they are.
    for (uint32_t vk = 0; vk < 256; ++vk)
        if (Is(vk, kOurs)) Clear(vk, kDown | kOurs | kTakenDown);
    return Event::Cancel;
}

void ChordTracker::Close() {
    open_ = false;
    for (bool& s : steer_) s = false;
}

void ChordTracker::Watch(uint32_t vk, bool on) {
    if (vk >= 256) return;
    if (on) return Set(vk, kWatched);
    WatchedWasKept(vk);
    Clear(vk, kWatched);
}

uint32_t ChordTracker::NextWatchedDown(uint32_t after) const {
    if (watchedDown_)
        for (uint32_t vk = after + 1; vk < 256; ++vk)
            if (Is(vk, kWatchedDown)) return vk;
    return 0;
}

bool ChordTracker::CheckWatched(uint32_t vk, bool down) {
    if (!IsWatchedDown(vk)) return false;
    const bool first = !Is(vk, kWatchedSeen);
    Set(vk, kWatchedSeen);
    if (down || first) return false;
    WatchedWasKept(vk);
    Clear(vk, kDown);
    SyncModifier(vk, false);
    return true;
}

void ChordTracker::WatchedWasKept(uint32_t vk) {
    if (!IsWatchedDown(vk)) return;
    Clear(vk, kWatchedDown | kWatchedSeen);
    --watchedDown_;
}

void ChordTracker::Take(uint32_t vk, bool on) {
    if (vk >= 256 || IsModifier(vk)) return;
    if (on) Set(vk, kTaken);
    else Clear(vk, kTaken | kTakenDown);
}

bool ChordTracker::Pick(uint32_t now, bool mouse) {
    if (open_) return false;
    picking_ = true;
    pickFrom_ = now;
    mouse_ = mouse;
    return true;
}

Event ChordTracker::CheckPick(uint32_t now, bool mouse) {
    if (!picking_) return Event::None;
    // The button that was down at the beginning is the click that asked for the pick.
    const bool clicked = mouse && !mouse_;
    mouse_ = mouse;
    if (!clicked && now - pickFrom_ < kPickMs) return Event::None;
    picking_ = false;
    return Event::Picked;
}

bool ChordTracker::TooLateForARepeat(uint32_t vk, uint32_t time) const {
    return time && downAt_[vk] && time - downAt_[vk] > kLongestRepeatMs;
}

// One key of the keyboard can come up as another than it went down as. The 0 of the numeric keypad is Insert once Shift is
// held or Num Lock is off, and a letter is another one in a window with another layout. All that comes from that key until
// it is up belongs to the press it began with: nothing else will ever tell of its release, and the system goes on saying
// that the key it was is down.
uint32_t ChordTracker::AsItWentDown(uint32_t vk, bool down, uint32_t time, uint32_t scan) {
    if (!scan || scan >= 512) return vk;
    const uint32_t was = wentDownAs_[scan];
    // Programs that press keys do not always say which: one that is down itself is the one that is meant.
    const bool other = was && was != vk && Is(was, kDown) && !Is(vk, kDown);
    const uint32_t meant = other && !(down && TooLateForARepeat(was, time)) ? was : vk;
    wentDownAs_[scan] = down ? static_cast<uint8_t>(meant) : uint8_t{0};
    return meant;
}

Verdict ChordTracker::OnKey(uint32_t vk, bool down, uint32_t time, uint32_t scan) {
    if (!vk || vk >= 256) return {};
    vk = AsItWentDown(vk, down, time, scan);
    // Down again, but too late for a repeat: it was let go of where the hook could not see it, as happens
    // when a hotkey brings an elevated window to the front. Ours or not, this is a new press.
    if (!open_ && down && Is(vk, kDown) && TooLateForARepeat(vk, time)) Clear(vk, kDown | kOurs | kTakenDown);
    const bool fresh = down && !Is(vk, kDown);
    if (down) {
        Set(vk, kDown);
        downAt_[vk] = time;
    } else {
        Clear(vk, kDown);
    }

    nobodyHears_ = unheard_ && time - unheardFrom_ > kHeardWithin;
    Verdict v = Decide(vk, down, fresh, scan);
    if (v.event == Event::Taken && !std::exchange(unheard_, true)) unheardFrom_ = time;
    if (fresh && !v.swallow && Is(vk, kWatched) && !Is(vk, kWatchedDown) && scan != kAltGrCtrl) {
        Set(vk, kWatchedDown);
        ++watchedDown_;
        v.watched = Event::Down;
        v.key = vk;
    } else if (!down && Is(vk, kWatchedDown)) {
        WatchedWasKept(vk);
        v.watched = Event::Up;
        v.key = vk;
    }
    return v;
}

Verdict ChordTracker::Decide(uint32_t vk, bool down, bool fresh, uint32_t scan) {
    Verdict v;
    if (picking_ && fresh && !IsNoKey(vk) && scan != kAltGrCtrl) {
        picking_ = false;
        Set(vk, kOurs);
        v.swallow = true;
        v.event = Event::Picked;
        v.key = vk == VK_ESCAPE ? 0 : vk;
        return v;
    }

    // Modifiers are never swallowed: the system has to see them go up as well as down, or it
    // would think they are still held. (One that was picked it has not seen go down either.) Letting go of
    // one the chord needs is what commits.
    if (const int bit = ModifierBit(vk); bit >= 0 && !Is(vk, kOurs)) {
        if (down) modDown_ |= static_cast<uint8_t>(1u << bit);
        else modDown_ &= static_cast<uint8_t>(~(1u << bit));
        if (open_ && !down && !ChordModsHeld()) {
            Close();
            v.event = Event::Commit;
        }
        return v;
    }

    if (open_) return OnKeyWhileOpen(vk, down, fresh);

    if (fresh) {
        if (vk == chord_.vk && HeldMods() == chord_.mods) {
            open_ = true;
            for (bool& s : steer_) s = false;
            v.event = Event::Open;
        } else if (const int hotkey = HotkeyIndex(vk); hotkey >= 0) {
            v.event = Event::Hotkey;
            v.hotkey = hotkey;
        } else if (vk == VK_ESCAPE && takeEscape_ && !HeldMods()) {
            v.event = Event::Escape;
        }
        if (v.event != Event::None) {
            Set(vk, kOurs);
            v.swallow = true;
            return v;
        }
    }
    return TakeOrPass(vk, down, fresh);
}

Verdict ChordTracker::OnKeyWhileOpen(uint32_t vk, bool down, bool fresh) {
    Verdict v;
    if (vk == chord_.vk && Is(vk, kOurs)) {
        v.swallow = true;
        if (!down) {
            Clear(vk, kOurs);
            Close();
            v.event = Event::Commit;
        }
        return v;
    }
    if (const int i = SteerIndex(vk); i >= 0 && (fresh || Is(vk, kOurs))) {
        v.swallow = true;
        if (down) {
            Set(vk, kOurs);
            if (!steer_[i]) {
                // Only presses change the direction. Releases do not: two keys are never let
                // go of at exactly the same moment, and the diagonal they spelled must survive.
                steer_[i] = true;
                v.event = Event::Steer;
                v.direction = DirectionFromKeys(steer_[0], steer_[1], steer_[2], steer_[3]);
            }
        } else {
            steer_[i] = false;
            Clear(vk, kOurs | kTakenDown);
        }
        return v;
    }
    if (vk == VK_ESCAPE && fresh) {
        Close();
        Set(vk, kOurs);
        v.swallow = true;
        v.event = Event::Cancel;
        return v;
    }
    // One thing at a time: a hotkey does nothing now, but the program in front is not to get its key either.
    if (fresh && HotkeyIndex(vk) >= 0) {
        Set(vk, kOurs);
        v.swallow = true;
        return v;
    }
    return TakeOrPass(vk, down, fresh);  // anything else passes through, so a game keeps getting its movement keys
}

Verdict ChordTracker::TakeOrPass(uint32_t vk, bool down, bool fresh) {
    Verdict v;
    if (down && nobodyHears_ && Is(vk, kTaken)) {
        Clear(vk, kOurs | kTakenDown);
        return v;
    }
    if (fresh && Is(vk, kTaken)) Set(vk, kOurs | kTakenDown);
    if (!Is(vk, kOurs)) return v;
    // A key whose press was swallowed, whatever it was for: its repeats and its release are ours too.
    v.swallow = true;
    if (!down) {
        Clear(vk, kOurs | kTakenDown);
    } else if (Is(vk, kTakenDown)) {
        v.event = Event::Taken;
        v.key = vk;
        v.repeat = !fresh;
    }
    return v;
}

}  // namespace wheel
