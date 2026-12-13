#include "audio/streams.h"

#include <avrt.h>

#include "audio/ring.h"

namespace mixbar::audio {

WAVEFORMATEX FrameFormat() {
    WAVEFORMATEX f{};
    f.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
    f.nChannels = 2;
    f.nSamplesPerSec = kRate;
    f.wBitsPerSample = 32;
    f.nBlockAlign = sizeof(Frame);
    f.nAvgBytesPerSec = kRate * sizeof(Frame);
    return f;
}

DWORD WindowsBuild() {
    static const DWORD build = [] {
        OSVERSIONINFOW v{sizeof(v)};
        using Get = LONG(WINAPI*)(OSVERSIONINFOW*);
        const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
        // GetVersionEx answers with what the manifest claims to know.
        const auto get = ntdll ? reinterpret_cast<Get>(reinterpret_cast<void*>(GetProcAddress(ntdll, "RtlGetVersion"))) : nullptr;
        return get && get(&v) == 0 ? v.dwBuildNumber : 0;
    }();
    return build;
}

SoundPriority::SoundPriority() {
    static const auto set = FromSystem<decltype(AvSetMmThreadCharacteristicsW)>(L"avrt.dll", "AvSetMmThreadCharacteristicsW");
    DWORD task = 0;
    if (set) priority_ = set(L"Pro Audio", &task);
}

SoundPriority::~SoundPriority() {
    static const auto revert = FromSystem<decltype(AvRevertMmThreadCharacteristics)>(L"avrt.dll", "AvRevertMmThreadCharacteristics");
    if (priority_ && revert) revert(priority_);
}

}  // namespace mixbar::audio
