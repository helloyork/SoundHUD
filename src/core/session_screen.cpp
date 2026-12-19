#include "core/session_screen.h"

#include <wtsapi32.h>

#include <cwchar>

#include "core/log.h"

namespace soundhud {

void SessionScreen::Is(const Found& found) {
    locked_ = found.locked.value_or(locked_);
    connected_ = found.connected.value_or(connected_);
}

bool SessionScreen::Happened(WPARAM event) {
    switch (event) {
    case WTS_SESSION_LOCK: locked_ = true; return false;
    case WTS_SESSION_UNLOCK: locked_ = false; return false;
    case WTS_CONSOLE_DISCONNECT:
    case WTS_REMOTE_DISCONNECT: connected_ = false; return false;
    case WTS_CONSOLE_CONNECT:
    case WTS_REMOTE_CONNECT: connected_ = true; return true;
    }
    return false;
}

SessionScreen::Found AskForSessionScreen() {
    SessionScreen::Found found;
    wchar_t* text = nullptr;
    DWORD bytes = 0;
    if (!WTSQuerySessionInformationW(WTS_CURRENT_SERVER_HANDLE, WTS_CURRENT_SESSION, WTSSessionInfoEx, &text, &bytes)) {
        Log(L"could not ask whether the screen is locked (%u)", GetLastError());
        return found;
    }
    const auto& info = *reinterpret_cast<const WTSINFOEXW*>(text);
    if (bytes >= sizeof(info) && info.Level == 1) {
        const WTSINFOEX_LEVEL1_W& now = info.Data.WTSInfoExLevel1;
        found.connected = now.SessionState != WTSDisconnected;
        if (now.SessionFlags == WTS_SESSIONSTATE_LOCK) found.locked = true;
        if (now.SessionFlags == WTS_SESSIONSTATE_UNLOCK) found.locked = false;
    }
    WTSFreeMemory(text);
    return found;
}

bool FollowSessionScreen(HWND window) {
    wchar_t desktop[64]{};
    GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()), UOI_NAME, desktop, sizeof(desktop) - sizeof(wchar_t), nullptr);
    if (_wcsicmp(desktop, L"Default") != 0) return false;
    if (WTSRegisterSessionNotification(window, NOTIFY_FOR_THIS_SESSION)) return true;
    Log(L"could not follow the locking of the screen (%u)", GetLastError());
    return false;
}

}  // namespace soundhud
