// The overlay: a layer over the whole monitor the user is at, with the panels on it.
//
// This is the window. It comes and goes, takes the focus and gives it back, and knows which window the user was
// in. What is on it is the Desk's.
//
// The focus: the overlay takes it so that a game lets go of the mouse. It remembers the window that had it, which
// stays the app that "the app in front" means for everything in the panels, and gives the focus back to it on the way out. Windows
// can refuse to hand over the focus. Then the overlay is there all the same: the mouse works on it, its first
// click brings the focus, and Esc reaches it through the keyboard hook (onTakeEscape).
//
// The background and the look of the panels are those chosen in Settings (Panels::ChosenBackground), at once, also while it is
// shown. A blur belongs to the window: DWM blurs what is under it while it is shown and not a moment longer. It goes the
// moment the overlay is put away, while the veil fades. Where Windows will not blur, the veil is as dark as without one, and
// no body is seen through; nor is one while it fades away, for what is behind it is sharp again by then.
//
// UI thread only.
#pragma once

#include <windows.h>

#include <functional>
#include <optional>
#include <string>

#include "core/store.h"
#include "overlay/desk.h"
#include "overlay/panel.h"
#include "ui/window.h"

namespace soundhud::overlay {

class Overlay {
public:
    // Both outlive it, and no panel is added later.
    Overlay(Store& state, Panels& panels);
    ~Overlay();
    Overlay(const Overlay&) = delete;
    Overlay& operator=(const Overlay&) = delete;

    // The features of the panels that are open, from SoundHUD's start to its end. The overlay need not be shown.
    void StartPanels() { desk_.StartPanels(); }
    void StopPanels();

    // `front` is the window the user is in, where the caller has known it since before now; otherwise it is the one
    // in front at the moment.
    void Show(HWND front = nullptr);
    void Hide();
    void Toggle(HWND front = nullptr) { Shown() ? Hide() : Show(front); }
    // A click on the tray icon: as Toggle, but the second half of a double click does not undo the first.
    void ToggleFromTray();
    // Shows it with this panel open and in front.
    void ShowPanel(const std::wstring& id, HWND front = nullptr);
    void Escape();
    // Whether anybody can see the screen (core/session_screen.h). When nobody can, the overlay is put away at once and the
    // panels hear of it. It does not come back by itself: the user asks for it again.
    void SetSeen(bool seen);

    bool Shown() const { return desk_.Shown(); }
    HWND Window() const { return window_.Handle(); }
    Desk& GetDesk() { return desk_; }

    // The window that "the app in front" means now.
    HWND Foreground() const { return Meant(GetForegroundWindow()); }
    // The same for a window that was in front: itself, or the one behind the overlay if it was the overlay.
    HWND Meant(HWND front) const;

    // Esc should come to Escape while `window` is shown, whoever has the focus; null when it is put away. `from` is the
    // window the user came from, until they go to another one or back to it: if it has kept the focus, Esc is not meant
    // for it, not even when it is on another monitor.
    std::function<void(HWND window, HWND from)> onTakeEscape;

    // For checks: every screen is this one from now on.
    void Pretend(const Screen& screen) { pretended_ = screen; }

private:
    bool JustShown() const;
    // The chosen background on the window and the desk, and the chosen look, while it is shown or about to be.
    void ApplyBackground();
    // The chosen look. What it changes is drawn again: with another look everything there is, notices too.
    void Wear(bool seeThrough);
    // Has DWM blur what is under the window, or stop. Returns whether it does now. While it is meant to, it hears when Windows shows
    // nothing transparent any more, or does again.
    bool Blur(bool on);
    void TransparencyChanged();
    void TakeFocus();
    void GiveFocusBack();
    void PutAway();
    void MonitorsChanged();
    void LogRail();
    void LogList();
    // Another window has come to the front.
    void WatchFront(bool on);
    void FrontChanged(HWND front);
    static void CALLBACK OnFront(HWINEVENTHOOK, DWORD, HWND window, LONG object, LONG child, DWORD, DWORD);

    struct Place {
        RECT monitor{};
        Screen screen;
    };
    Place PlaceOn(HMONITOR monitor) const;

    ui::Window window_;
    Panels& panels_;
    Desk desk_;
    Place place_;
    std::optional<Screen> pretended_;
    HWND behind_ = nullptr;       // the window the user was in
    ULONGLONG shownAt_ = 0;       // GetTickCount64
    ui::Scene::Timer fading_ = 0;  // until the window can go
    HWINEVENTHOOK frontHook_ = nullptr;
    bool blurred_ = false;  // DWM blurs what is under the window
    std::wstring whyNot_;   // why it did not the last time it was asked to, if it did not
};

}  // namespace soundhud::overlay
