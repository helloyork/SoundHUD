#include "audio/streams.h"

#include <avrt.h>
#include <objbase.h>

#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>

#include "audio/ring.h"

namespace soundhud::audio {

namespace {

// While it exists, the thread that made it comes before everything but other sound.
class SoundPriority {
public:
    SoundPriority() {
        static const auto set = FromSystem<decltype(AvSetMmThreadCharacteristicsW)>(L"avrt.dll", "AvSetMmThreadCharacteristicsW");
        DWORD task = 0;
        if (set) priority_ = set(L"Pro Audio", &task);
    }
    ~SoundPriority() {
        static const auto revert = FromSystem<decltype(AvRevertMmThreadCharacteristics)>(L"avrt.dll", "AvRevertMmThreadCharacteristics");
        if (priority_ && revert) revert(priority_);
    }
    SoundPriority(const SoundPriority&) = delete;

private:
    HANDLE priority_ = nullptr;
};

// Never destroyed: a thread may be on its last steps when the program ends.
struct Threads {
    std::mutex lock;
    std::condition_variable ended;
    int running = 0;
};
Threads& AllThreads() {
    static Threads* const threads = new Threads;
    return *threads;
}

struct Start {
    const wchar_t* name;
    bool urgent;
    std::function<void()> work;
};

void Work(std::unique_ptr<Start> start) {
    std::unique_ptr<SoundPriority> priority;
    if (start->urgent) priority = std::make_unique<SoundPriority>();
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    start->work();
    start.reset();  // what it captured may be COM objects
    if (SUCCEEDED(com)) CoUninitialize();
}

void Ended() {
    std::lock_guard<std::mutex> hold(AllThreads().lock);
    --AllThreads().running;
    AllThreads().ended.notify_all();
}

DWORD WINAPI ThreadMain(void* param) {
    std::unique_ptr<Start> start(static_cast<Start*>(param));
    SetThreadDescription(GetCurrentThread(), start->name);
    Work(std::move(start));
    Ended();
    return 0;
}

}  // namespace

bool StartSoundThread(const wchar_t* name, bool urgent, std::function<void()> work) {
    {
        std::lock_guard<std::mutex> hold(AllThreads().lock);
        ++AllThreads().running;
    }
    auto* start = new Start{name, urgent, std::move(work)};
    if (const HANDLE thread = CreateThread(nullptr, 0, ThreadMain, start, 0, nullptr)) {
        CloseHandle(thread);
        return true;
    }
    const DWORD error = GetLastError();
    delete start;
    Ended();
    SetLastError(error);
    return false;
}

bool WaitForSoundThreads(DWORD ms) {
    Threads& threads = AllThreads();
    std::unique_lock<std::mutex> hold(threads.lock);
    return threads.ended.wait_for(hold, std::chrono::milliseconds(ms), [&] { return threads.running == 0; });
}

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

}  // namespace soundhud::audio
