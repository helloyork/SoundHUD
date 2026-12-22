// A UI thread for tests of what answers later: make one of these, and handle what has been posted to it.
#pragma once

#include <windows.h>

#include "audio/background.h"
#include "core/ui_thread.h"

struct UiThread {
    UiThread() { soundhud::ui_thread::Init(); }
    ~UiThread() { soundhud::ui_thread::Shutdown(); }
};

// Handles what is posted to this thread until `done`. Returns false if nothing more comes for 5 s.
template <typename F>
bool HandleUntil(F done) {
    while (!done()) {
        if (MsgWaitForMultipleObjects(0, nullptr, FALSE, 5000, QS_ALLINPUT) == WAIT_TIMEOUT) return false;
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
    }
    return true;
}

// The same for what comes about without anything being posted here, or beside much that is: looks again and again, for 5 s.
template <typename F>
bool LookUntil(F done) {
    for (const ULONGLONG end = GetTickCount64() + 5000; !done();) {
        if (GetTickCount64() > end) return false;
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 2, QS_ALLINPUT);
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
    }
    return true;
}

// Everything posted before this has been handled once it returns.
inline void HandlePosted() {
    bool reached = false;
    soundhud::ui_thread::Post([&] { reached = true; });
    HandleUntil([&] { return reached; });
}

// The same for what is under way in the background, and what that brings about in turn.
inline void HandleBackground() {
    do {
        if (!LookUntil([] { return soundhud::audio::WorkInBackground() == 0; })) return;
        HandlePosted();
    } while (soundhud::audio::WorkInBackground());
}
