// What the classes that open sound streams have in common.
#pragma once

#include <windows.h>
#include <mmreg.h>

namespace mixbar::audio {

// Two channels of 32-bit float at kRate: a Frame each (ring.h). Windows converts from and to what the device has.
WAVEFORMATEX FrameFormat();

// The build of Windows this really is.
DWORD WindowsBuild();

// A function of a system DLL that is loaded when it is first needed: most of the time Mixbar opens no stream,
// and then does without these. The DLL stays loaded. Null if there is no such function.
template <typename Function>
Function* FromSystem(const wchar_t* dll, const char* name) {
    const HMODULE module = LoadLibraryExW(dll, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    return module ? reinterpret_cast<Function*>(reinterpret_cast<void*>(GetProcAddress(module, name))) : nullptr;
}

// While it exists, the thread that made it comes before everything but other sound.
class SoundPriority {
public:
    SoundPriority();
    ~SoundPriority();
    SoundPriority(const SoundPriority&) = delete;

private:
    HANDLE priority_ = nullptr;
};

}  // namespace mixbar::audio
