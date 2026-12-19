// Whether the user can be looking at what SoundHUD shows: not while the screen is locked, and not while their session has no
// screen, because another user or a remote connection has taken its place. What is only there to be looked at stops then,
// and above all nothing goes on recording the microphone for a picture that nobody sees.
#pragma once

#include <windows.h>

#include <optional>

namespace soundhud {

// What Windows has said about it. Pure.
class SessionScreen {
public:
    // What Windows answers when it is asked; nothing for what it does not say.
    struct Found {
        std::optional<bool> locked, connected;
    };

    void Is(const Found& found);
    // `event` is the wParam of WM_WTSSESSION_CHANGE. True when Windows is to be asked as well: the session has a screen
    // again, and whether that is locked comes with an event of its own only if it changes after that.
    bool Happened(WPARAM event);
    bool Seen() const { return !locked_ && connected_; }

private:
    bool locked_ = false, connected_ = true;
};

SessionScreen::Found AskForSessionScreen();

// `window`, a top-level one, gets WM_WTSSESSION_CHANGE from now on. False when there will be none. On a desktop that a check
// has made for itself (tools\run-hidden.ps1) that is meant so: nobody ever sees what is there, and it runs all the same.
bool FollowSessionScreen(HWND window);

}  // namespace soundhud
