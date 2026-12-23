#include "overlay/overlay.h"

#include <dwmapi.h>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

#include "core/log.h"
#include "overlay/blur.h"
#include "overlay/transparency.h"
#include "ui/theme.h"

namespace soundhud::overlay {

namespace {

namespace theme = ui::theme;

// DWM starts a fade with its next frame, and the window has to stay until the last one.
constexpr float kFadeSlack = 0.03f;

// After the overlay has come up, a window that comes to the front does not put it away for so long: games take
// the focus back as soon as they lose it, and windows on their way out change places.
constexpr ULONGLONG kSettling = 700;

Overlay* g_overlay = nullptr;  // for the event hook, which takes no argument

bool IsOurs(HWND window) {
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    return pid == GetCurrentProcessId();
}

// The taskbar and what belongs to it. It comes to the front when its icons are clicked, but nobody works in it.
bool IsTaskbar(HWND window) {
    wchar_t name[64] = L"";
    GetClassNameW(window, name, static_cast<int>(std::size(name)));
    for (const wchar_t* taskbar : {L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd", L"NotifyIconOverflowWindow", L"TopLevelWindowForOverflowXamlIsland"})
        if (!wcscmp(name, taskbar)) return true;
    return false;
}

bool CanBeWorkedIn(HWND window) {
    if (!IsWindowVisible(window) || IsIconic(window)) return false;
    if (GetWindowLongPtrW(window, GWL_EXSTYLE) & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE)) return false;
    DWORD cloaked = 0;  // on another virtual desktop, or a suspended app
    DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
    return !cloaked && !IsOurs(window) && !IsTaskbar(window);
}

// The window that was in front before one of those that do not count: the uppermost. Windows that are always on top
// say nothing about where the user was, so they come last.
HWND UppermostWindow() {
    struct Found {
        HWND window = nullptr, onTop = nullptr;
    } found;
    EnumWindows(
        [](HWND window, LPARAM param) -> BOOL {
            auto& found = *reinterpret_cast<Found*>(param);
            if (!CanBeWorkedIn(window)) return TRUE;
            if (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOPMOST) {
                if (!found.onTop) found.onTop = window;
                return TRUE;
            }
            found.window = window;
            return FALSE;
        },
        reinterpret_cast<LPARAM>(&found));
    return found.window ? found.window : found.onTop;
}

// The window the user is in, given what is in front.
HWND WorkedIn(HWND front) {
    return front && !IsOurs(front) && !IsTaskbar(front) ? front : UppermostWindow();
}

}  // namespace

Overlay::Overlay(Store& state, Panels& panels) : panels_(panels), desk_(window_.GetScene(), state, panels) {
    g_overlay = this;
    Wear(false);  // notices have it before the overlay is shown for the first time
    panels_.ChosenBackground().onChanged = [this] {
        if (!Shown()) return Wear(false);  // the background is looked at when the overlay comes up
        ApplyBackground();
        Log(L"overlay background now %ls%ls; the look of the panels is %ls", NameOf(panels_.ChosenBackground().Behind()), blurred_ ? L", blurred" : L"",
            theme::NameOf(theme::CurrentLook()));
    };
    desk_.onClickAway = [this] {
        if (!JustShown()) Hide();  // or it is the second half of a double click on what brought it up
    };
    desk_.onRailChanged = [this] { LogRail(); };
    desk_.onListed = [this] { LogList(); };
    window_.onKey = [this](UINT vk) {
        if (vk == VK_ESCAPE) Escape();  // when the hook has not taken it
    };
    window_.onActivating = [this] { behind_ = WorkedIn(GetForegroundWindow()); };
    window_.onCloseAsked = [this] { Hide(); };
    window_.onMonitorsChanged = [this] { MonitorsChanged(); };
    window_.onSettingsChanged = [this] { TransparencyChanged(); };  // one of them may have been the effects
}

Overlay::~Overlay() {
    StopPanels();
    panels_.ChosenBackground().onChanged = nullptr;
    g_overlay = nullptr;
}

void Overlay::StopPanels() {
    if (Shown()) GiveFocusBack();
    desk_.StopPanels();
    PutAway();
}

// ---- coming and going

Overlay::Place Overlay::PlaceOn(HMONITOR monitor) const {
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(monitor, &info);
    const RECT& r = info.rcMonitor;
    if (pretended_) return {{r.left, r.top, r.left + pretended_->width, r.top + pretended_->height}, *pretended_};
    return {r, {r.right - r.left, r.bottom - r.top, static_cast<int>(std::lround(ui::MonitorScale(monitor) * 96))}};
}

void Overlay::Show(HWND front) {
    if (Shown()) return;
    if (!window_.Create({.activates = true, .title = Tr(Str::OverlayWindow).c_str()})) return;
    window_.GetScene().Cancel(std::exchange(fading_, 0));
    behind_ = WorkedIn(front ? front : GetForegroundWindow());

    POINT at{};
    GetCursorPos(&at);
    place_ = PlaceOn(MonitorFromPoint(at, MONITOR_DEFAULTTOPRIMARY));
    window_.SetBounds(place_.monitor, place_.screen.Scale());
    ApplyBackground();
    desk_.Show(place_.screen, {place_.monitor.left, place_.monitor.top});
    window_.Show();
    shownAt_ = GetTickCount64();
    const HWND from = GetForegroundWindow();
    TakeFocus();
    ui::Call(onTakeEscape, window_.Handle(), from);
    WatchFront(true);
    Log(L"overlay shown on %dx%d at %d dpi%ls, over %ls%ls", place_.screen.width, place_.screen.height, place_.screen.dpi,
        blurred_ ? L", blurred" : L"", DescribeWindow(behind_).c_str(),
        GetForegroundWindow() == window_.Handle() ? L"" : L"; it did not get the focus");
    LogRail();
}

// Where the buttons of the rail are, in pixels from the top left of the overlay: "rail: volume 50,291; output 50,351; ...;
// all 50,700; settings 50,760", each time one has another place. The check scripts press them there (tools\rail.ps1), so
// that a panel more or less is none of their business.
void Overlay::LogRail() {
    std::wstring places;
    for (const auto& [id, at] : desk_.RailPlaces())
        places += Fmt(L"%ls%ls %d,%d", places.empty() ? L"" : L"; ", id.c_str(), static_cast<int>(std::lround(at.x * place_.screen.Scale())),
                      static_cast<int>(std::lround(at.y * place_.screen.Scale())));
    Log(L"rail: %ls", places.c_str());
}

// The same for the list of all panels when it opens, with the x of the star at the end: "all panels: volume 190,240,322; ...".
void Overlay::LogList() {
    const auto px = [this](float dips) { return static_cast<int>(std::lround(dips * place_.screen.Scale())); };
    std::wstring places;
    for (const auto& [id, line, star] : desk_.ListPlaces())
        places += Fmt(L"%ls%ls %d,%d,%d", places.empty() ? L"" : L"; ", id.c_str(), px(line.x), px(line.y), px(star.x));
    Log(L"all panels: %ls", places.c_str());
}

void Overlay::Hide() {
    if (!Shown()) return;
    WatchFront(false);
    ui::Call(onTakeEscape, nullptr, nullptr);
    GiveFocusBack();
    const float seconds = theme::Seconds(theme::kClose);
    // Before the blur goes, and in a picture of its own: what is behind the bodies would be sharp for as long as they fade.
    if (theme::Surface().body.a < 1 && seconds > 0) {
        Wear(false);
        window_.Prepare();
    }
    Blur(false);  // at once: a blur cannot fade, and one that stayed until the veil had gone would linger
    desk_.Leave(seconds);
    Log(L"overlay put away");
    if (seconds <= 0) return PutAway();
    fading_ = window_.GetScene().After(seconds + kFadeSlack, [this] {
        fading_ = 0;
        PutAway();
    });
}

void Overlay::SetSeen(bool seen) {
    if (!seen) {
        Hide();
        PutAway();
    }
    for (const auto& panel : panels_.All()) panel->SetSeen(seen);
}

// The window goes, and with it everything that was drawn.
void Overlay::PutAway() {
    WatchFront(false);
    window_.GetScene().Cancel(std::exchange(fading_, 0));
    Blur(false);
    Wear(false);
    desk_.Clear();
    window_.Hide();
}

// ---- the background

void Overlay::ApplyBackground() {
    const Worn worn = PutOn(panels_.ChosenBackground(), [this](bool on) { return Blur(on); });
    desk_.SetVeil(worn.veil);
    Wear(worn.blurred);
}

void Overlay::Wear(bool seeThrough) {
    const theme::Look before = theme::CurrentLook(), look = panels_.ChosenBackground().Look();
    if (!theme::SetLook(look, seeThrough && look == theme::Look::Glass)) return;  // the others are the same either way
    if (look != before) ui::Window::PaintAllAgain();
    else window_.GetScene().PaintAgain();
}

bool Overlay::Blur(bool on) {
    std::wstring why;
    if (on) WindowsTransparency().Start([this] { TransparencyChanged(); });
    else WindowsTransparency().Stop();
    // Asked for one all the same, DWM would paint the screen behind the panels black and say nothing.
    if (const Transparency now = on ? WindowsTransparency().Now() : Transparency::Shown; now != Transparency::Shown) {
        why = now == Transparency::EffectsOff ? L"transparency effects are off in Windows" : L"the energy saver of Windows is on";
        on = false;
    }
    if (on != blurred_ && SetBlurBehind(window_.Handle(), on, &why)) blurred_ = on;
    if (blurred_) whyNot_.clear();
    else if (!why.empty() && why != std::exchange(whyNot_, why)) Log(L"overlay: no blur behind it: %ls", why.c_str());  // once for each reason, not each time it comes up
    return blurred_;
}

void Overlay::TransparencyChanged() {
    if (!Shown()) return;
    const bool before = blurred_;
    const std::wstring reason = whyNot_;
    ApplyBackground();
    if (blurred_ != before) Log(L"overlay %ls: Windows' settings have changed", blurred_ ? L"blurred again" : L"no longer blurred");
    else if (whyNot_ == reason) return;
    if (Panel* settings = panels_.Find(kSettingsPanel)) settings->Refresh();  // it says why
}

bool Overlay::JustShown() const {
    return GetTickCount64() - shownAt_ < GetDoubleClickTime();
}

void Overlay::ToggleFromTray() {
    if (Shown() && JustShown()) return;
    Toggle();
}

void Overlay::ShowPanel(const std::wstring& id, HWND front) {
    Panel* panel = panels_.Find(id);
    if (!panel) return Log(L"there is no panel %ls", id.c_str());
    Show(front);
    desk_.Open(*panel);
}

void Overlay::Escape() {
    if (Shown() && !desk_.Escape()) Hide();
}

void Overlay::MonitorsChanged() {
    if (!Shown()) return;
    const Place now = PlaceOn(MonitorFromRect(&place_.monitor, MONITOR_DEFAULTTONEAREST));
    const bool same = now.screen == place_.screen && EqualRect(&now.monitor, &place_.monitor);
    place_ = now;
    window_.SetBounds(place_.monitor, place_.screen.Scale());
    if (same) return;
    Log(L"overlay now on %dx%d at %d dpi", now.screen.width, now.screen.height, now.screen.dpi);
    desk_.MoveTo(place_.screen, {place_.monitor.left, place_.monitor.top});
    LogRail();
}

// ---- the focus

// Windows may refuse: it gives the foreground to the process that had the last input, and after the hotkey or the
// wheel that can be the one in front. Sending a key of our own would change its mind, but the one in front may be a
// game, and the overlay sends those no input. It works without the focus: the mouse reaches it, a click gives it
// the focus, and the hook brings Esc.
void Overlay::TakeFocus() {
    if (GetForegroundWindow() != window_.Handle()) SetForegroundWindow(window_.Handle());
}

// Only if the overlay has it: otherwise the user has gone somewhere else already.
void Overlay::GiveFocusBack() {
    if (GetForegroundWindow() != window_.Handle()) return;
    // When that window is gone, Windows picks the next one as the overlay is hidden.
    if (IsWindow(behind_) && IsWindowVisible(behind_) && !IsIconic(behind_)) SetForegroundWindow(behind_);
}

HWND Overlay::Meant(HWND front) const {
    if (!front || front != window_.Handle()) return front;
    return IsWindow(behind_) ? behind_ : nullptr;
}

void Overlay::WatchFront(bool on) {
    if (on == (frontHook_ != nullptr)) return;
    if (on) frontHook_ = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, OnFront, 0, 0,
                                         WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    else UnhookWinEvent(std::exchange(frontHook_, nullptr));
}

void CALLBACK Overlay::OnFront(HWINEVENTHOOK, DWORD, HWND window, LONG object, LONG, DWORD, DWORD) {
    if (g_overlay && window && object == OBJID_WINDOW) g_overlay->FrontChanged(window);
}

// The user went to another window, with Alt+Tab or from the Start menu. If that is under the overlay, they want to
// see it. One on another monitor can be used next to the overlay, and one that is in front of it, such as the
// screenshot tool, is there because of it.
void Overlay::FrontChanged(HWND front) {
    if (!Shown() || GetTickCount64() - shownAt_ < kSettling || front != GetForegroundWindow()) return;
    const HWND window = window_.Handle();
    ui::Call(onTakeEscape, window, nullptr);  // from now on, Esc on another monitor is for the window there
    if (IsTaskbar(front)) return;
    if (MonitorFromWindow(front, MONITOR_DEFAULTTONEAREST) != MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST)) return;
    // Few windows are ever above one that is always on top. The limit is for a stack that changes meanwhile.
    HWND above = window;
    for (int i = 0; i < 100 && (above = GetWindow(above, GW_HWNDPREV)) != nullptr; ++i)
        if (above == front) return;
    Log(L"the user has gone to %ls", DescribeWindow(front).c_str());
    Hide();
}

}  // namespace soundhud::overlay
