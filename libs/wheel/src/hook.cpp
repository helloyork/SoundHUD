#include "wheel/hook.h"

#include <utility>

namespace wheel {

namespace {

// The hook callback has no context argument, so the one running hook is kept here.
KeyboardHook* g_active = nullptr;

// Marks keys we inject ourselves, so the hook lets them through untouched.
constexpr ULONG_PTR kInjectTag = 0x4D584252;  // "MXBR"

// Thread message asking the hook thread to close the tracker.
constexpr UINT kMsgCloseWheel = WM_APP + 1;
// And with a request about a key: what in the low word of wParam, the key in the high one, on or off in lParam. The hook's
// thread alone touches the tracker, and whoever asks hands over a message and goes on: a lock here would be one that a
// keystroke has to wait for.
constexpr UINT kMsgAsk = WM_APP + 2;
constexpr WORD kAskWatch = 1, kAskTake = 2, kAskPick = 3;

// How often the hook thread looks for what it is not told of, while there is something to look for: a chord or a key whose
// release the hook was not shown, which lasts this much longer at most, and the end of a pick.
constexpr UINT kCheckMs = 50;

// Win pressed and released with nothing in between opens the Start menu, and Alt the menu of the program in front. Any key
// event while it is held prevents that, so after taking a Win chord we send an unassigned key (0xE8) down and up.
void GuardStartMenu() {
    INPUT in[2] = {};
    in[0].type = in[1].type = INPUT_KEYBOARD;
    in[0].ki.wVk = in[1].ki.wVk = 0xE8;
    in[1].ki.dwFlags = KEYEVENTF_KEYUP;
    in[0].ki.dwExtraInfo = in[1].ki.dwExtraInfo = kInjectTag;
    SendInput(2, in, sizeof(INPUT));
}

// Whether a button of the mouse is down, or was pressed since this was last asked. There is no hook for the mouse: games
// would feel it.
bool MouseUsed() {
    bool used = false;
    for (const int button : {VK_LBUTTON, VK_RBUTTON, VK_MBUTTON, VK_XBUTTON1, VK_XBUTTON2})
        used = GetAsyncKeyState(button) != 0 || used;  // every one of them, as asking also forgets
    return used;
}

}  // namespace

static_assert(sizeof(LPARAM) == 8, "KeyNews has the number of requests in the upper half");

LPARAM PackKeyNews(const KeyNews& news) {
    return static_cast<LPARAM>(static_cast<uint64_t>(news.asked) << 32 | (news.repeat ? 0x10000u : 0u) | (news.key & 0xFFFF));
}

KeyNews UnpackKeyNews(LPARAM lp) {
    const auto bits = static_cast<uint64_t>(lp);
    return {static_cast<uint32_t>(bits & 0xFFFF), (bits & 0x10000) != 0, static_cast<uint32_t>(bits >> 32)};
}

LRESULT CALLBACK KeyboardHook::Proc(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION && g_active) {
        const auto* k = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lp);
        if (k->dwExtraInfo != kInjectTag) {
            const bool down = wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN;
            if (down && k->vkCode == VK_ESCAPE) g_active->tracker_.TakeEscape(g_active->EscapeIsOurs());
            if (down && g_active->tracker_.IsTrigger(k->vkCode)) {
                // What this press does depends on the modifiers, so ask the system
                // rather than trust our own count, which misses releases (see SyncModifier). The
                // asynchronous state is updated after the hook runs, but only for the key being
                // reported; the modifiers pressed before it are already current.
                g_active->SyncModifiers();
            }
            if (g_active->takenHeard_.exchange(false)) g_active->tracker_.TakenWasHeard();
            const DWORD scan = k->scanCode ? k->scanCode | (k->flags & LLKHF_EXTENDED ? 0x100 : 0) : 0;
            const Verdict v = g_active->tracker_.OnKey(k->vkCode, down, k->time, scan);
            if (v.event != Event::None) g_active->Dispatch(v);
            if (v.watched == Event::Up) g_active->DispatchKey(Event::Up, v.key);
            LRESULT kept = 0;
            if (v.watched == Event::Down) {
                // Programs that give keys another meaning have hooks too, and those that came before this one decide
                // after it. What they keep never happened for the system, which would then say that the key is up.
                kept = CallNextHookEx(nullptr, code, wp, lp);
                // While they decided they can have pressed keys themselves, and this one can be up again.
                if (kept) g_active->tracker_.WatchedWasKept(v.key);
                else if (g_active->tracker_.IsWatchedDown(v.key)) g_active->DispatchKey(Event::Down, v.key);
            }
            g_active->CheckWhileNeeded();
            if (v.swallow) return 1;
            if (v.watched == Event::Down) return kept;
        }
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}

bool KeyboardHook::EscapeIsOurs() const {
    const HWND window = escapeFor_;
    if (!window) return false;
    const HWND front = GetForegroundWindow();
    if (!front || front == window || front == escapeFrom_) return true;
    if (MonitorFromWindow(front, MONITOR_DEFAULTTONEAREST) != MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST)) return false;
    // Few windows are ever above one that is always on top. The limit is for a stack that changes meanwhile.
    HWND above = window;
    for (int i = 0; i < 100 && (above = GetWindow(above, GW_HWNDPREV)) != nullptr; ++i)
        if (above == front) return false;
    return true;
}

// While another desktop has the keyboard (a UAC prompt, the lock screen) the system reports every key as up,
// which is what the tracker should believe then.
void KeyboardHook::SyncModifiers() {
    static constexpr int kModifiers[] = {VK_LCONTROL, VK_RCONTROL, VK_LMENU, VK_RMENU,
                                         VK_LSHIFT,   VK_RSHIFT,   VK_LWIN,  VK_RWIN};
    for (int m : kModifiers) tracker_.SyncModifier(m, GetAsyncKeyState(m) < 0);
}

// Starts or stops the timer for what the hook is not told of. It cannot overtake a release that does reach the hook: the
// system calls the hook, on this thread, before it counts the key as up.
void KeyboardHook::CheckWhileNeeded() {
    if (tracker_.NeedsChecks() == (checks_ != 0)) return;
    if (checks_) {
        KillTimer(nullptr, checks_);
        checks_ = 0;
    } else {
        checks_ = SetTimer(nullptr, 0, kCheckMs, nullptr);
    }
}

void KeyboardHook::LookAgain() {
    if (tracker_.IsOpen()) {
        SyncModifiers();
        Verdict v;
        v.event = tracker_.CheckHeld();
        if (v.event != Event::None) Dispatch(v);
    }
    for (uint32_t vk = 0; (vk = tracker_.NextWatchedDown(vk)) != 0;)
        if (tracker_.CheckWatched(vk, GetAsyncKeyState(static_cast<int>(vk)) < 0)) DispatchKey(Event::Up, vk);
    if (tracker_.Picking() && tracker_.CheckPick(GetTickCount(), MouseUsed()) == Event::Picked) DispatchKey(Event::Picked, 0);
}

void KeyboardHook::DispatchKey(Event event, uint32_t key, bool repeat) {
    PostMessageW(target_, message_, MAKEWPARAM(event, 0), PackKeyNews({key, repeat, heard_}));
}

void KeyboardHook::Dispatch(const Verdict& v) {
    if (v.event == Event::Taken || v.event == Event::Picked) {
        // The system sees a Win or an Alt that is pressed and let go of with nothing in between.
        if (!v.repeat && (tracker_.HeldMods() & (kModWin | kModAlt))) GuardStartMenu();
        return DispatchKey(v.event, v.key, v.repeat);
    }
    LPARAM lp = 0;
    if (v.event == Event::Open || v.event == Event::Hotkey) {
        const Chord& pressed = v.event == Event::Open ? tracker_.chord() : tracker_.hotkeys()[v.hotkey];
        if (pressed.mods & kModWin) GuardStartMenu();
        lp = reinterpret_cast<LPARAM>(GetForegroundWindow());
    } else if (v.event == Event::Steer) {
        lp = static_cast<LPARAM>(v.direction);
    }
    PostMessageW(target_, message_, MAKEWPARAM(v.event, v.hotkey), lp);
}

DWORD WINAPI KeyboardHook::ThreadMain(void* param) {
    auto* self = static_cast<KeyboardHook*>(param);
    // Every keystroke on the machine waits on this thread while the hook runs, so it must never
    // queue behind ordinary work, least of all a game's.
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    MSG msg;
    PeekMessageW(&msg, nullptr, WM_USER, WM_USER, PM_NOREMOVE);  // create the queue before Start returns
    HHOOK hook = SetWindowsHookExW(WH_KEYBOARD_LL, Proc, GetModuleHandleW(nullptr), 0);
    self->installed_ = hook != nullptr;
    SetEvent(self->ready_);
    if (!hook) return 1;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.hwnd) continue;
        if (msg.message == kMsgCloseWheel) {
            self->tracker_.Close();
        } else if (msg.message == kMsgAsk) {
            self->Answer(LOWORD(msg.wParam), HIWORD(msg.wParam), msg.lParam != 0);
        } else if (msg.message == WM_TIMER && msg.wParam == self->checks_) {
            self->LookAgain();
        }
        self->CheckWhileNeeded();
    }
    UnhookWindowsHookEx(hook);
    return 0;
}

bool KeyboardHook::Start(const Chord& chord, HWND target, UINT message, SteerKeys keys, std::vector<Chord> hotkeys) {
    if (g_active) return false;
    tracker_ = ChordTracker(chord, keys, std::move(hotkeys));
    for (uint32_t vk = 0; vk < 256; ++vk) {
        tracker_.Watch(vk, watched_[vk]);
        tracker_.Take(vk, taken_[vk]);
    }
    heard_ = asked_;
    target_ = target;
    message_ = message;
    g_active = this;
    ready_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    thread_ = CreateThread(nullptr, 0, ThreadMain, this, 0, &threadId_);
    if (!thread_) {
        g_active = nullptr;
        return false;
    }
    WaitForSingleObject(ready_, 5000);
    if (!installed_) {
        Stop();
        return false;
    }
    return true;
}

void KeyboardHook::Stop() {
    if (thread_) {
        PostThreadMessageW(threadId_, WM_QUIT, 0, 0);
        WaitForSingleObject(thread_, 2000);
        CloseHandle(thread_);
        thread_ = nullptr;
    }
    if (ready_) {
        CloseHandle(ready_);
        ready_ = nullptr;
    }
    if (g_active == this) g_active = nullptr;
    installed_ = false;
    checks_ = 0;  // went with the thread
}

void KeyboardHook::CloseWheel() {
    if (thread_) PostThreadMessageW(threadId_, kMsgCloseWheel, 0, 0);
}

// ---- requests: made on the thread that started the hook, carried out on the hook's

void KeyboardHook::Watch(uint32_t vk, bool on) {
    if (vk >= 256) return;
    watched_[vk] = on;
    Ask(kAskWatch, vk, on);
}

void KeyboardHook::Take(uint32_t vk, bool on) {
    if (vk >= 256) return;
    taken_[vk] = on;
    Ask(kAskTake, vk, on);
}

void KeyboardHook::Pick(bool on) {
    Ask(kAskPick, 0, on);
    // Nobody is there to say that there is no key.
    if (on && !thread_ && target_) PostMessageW(target_, message_, MAKEWPARAM(Event::Picked, 0), PackKeyNews({0, false, asked_}));
}

void KeyboardHook::Ask(WORD what, uint32_t vk, bool on) {
    ++asked_;
    if (thread_) PostThreadMessageW(threadId_, kMsgAsk, MAKEWPARAM(what, vk), on);
}

void KeyboardHook::Answer(WORD what, uint32_t vk, bool on) {
    ++heard_;
    if (what == kAskWatch) tracker_.Watch(vk, on);
    else if (what == kAskTake) tracker_.Take(vk, on);
    else if (!on) tracker_.EndPick();
    else if (!tracker_.Pick(GetTickCount(), MouseUsed())) DispatchKey(Event::Picked, 0);
}

}  // namespace wheel
