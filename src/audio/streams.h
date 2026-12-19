// What the classes that open sound streams have in common.
#pragma once

#include <windows.h>
#include <mmreg.h>

#include <functional>

namespace soundhud::audio {

// Runs `work` on a thread of its own, with this name and with COM ready for use, and lets go of it there. `urgent`: the
// thread comes before everything but other sound. False if there can be no thread. They are counted: the way out of the
// program waits for them with WaitForCapturesToEnd (capture.h).
bool StartSoundThread(const wchar_t* name, bool urgent, std::function<void()> work);
bool WaitForSoundThreads(DWORD ms);

// Two channels of 32-bit float at kRate: a Frame each (ring.h). Windows converts from and to what the device has.
WAVEFORMATEX FrameFormat();

// The build of Windows this really is.
DWORD WindowsBuild();

// A function of a system DLL that is loaded when it is first needed: most of the time SoundHUD opens no stream,
// and then does without these. The DLL stays loaded. Null if there is no such function.
template <typename Function>
Function* FromSystem(const wchar_t* dll, const char* name) {
    const HMODULE module = LoadLibraryExW(dll, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    return module ? reinterpret_cast<Function*>(reinterpret_cast<void*>(GetProcAddress(module, name))) : nullptr;
}

}  // namespace soundhud::audio
