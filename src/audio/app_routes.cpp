#include "audio/app_routes.h"

#include <inspectable.h>
#include <roapi.h>
#include <winstring.h>
#include <wrl/client.h>
#include <wrl/wrappers/corewrappers.h>

#include <algorithm>
#include <deque>
#include <mutex>
#include <utility>

#include "audio/background.h"
#include "audio/programs.h"
#include "audio/sessions.h"
#include "core/log.h"
#include "core/reach.h"
#include "core/ui_thread.h"

namespace soundhud::audio {

using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Wrappers::HString;
using Microsoft::WRL::Wrappers::HStringReference;

namespace {

// The factory of Windows.Media.Internal.AudioPolicyConfig, in AudioSes.dll. It is in no SDK header; EarTrumpet
// (IAudioPolicyConfigFactory in its sources) and SoundSwitch use it as it is written down here. Windows 11 gave it
// another IID and left the table as it was.
constexpr wchar_t kClass[] = L"Windows.Media.Internal.AudioPolicyConfig";
constexpr IID kFactories[] = {
    {0xab3d4648, 0xe242, 0x459f, {0xb0, 0x2f, 0x54, 0x1c, 0x70, 0x30, 0x63, 0x24}},  // Windows 11, and Server 2022
    {0x2a59116d, 0x6c4f, 0x45e0, {0xa7, 0x4f, 0x70, 0x7e, 0x3f, 0xef, 0x92, 0x58}},  // Windows 10
};

// Nothing may call the methods in front; they put the two that are used in their places in the table. After these two
// there is one that clears the devices of every app there is. It is left out on purpose.
struct __declspec(novtable) IAudioPolicyConfigFactory : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE AddCtxVolumeChanged() = 0;
    virtual HRESULT STDMETHODCALLTYPE RemoveCtxVolumeChanged() = 0;
    virtual HRESULT STDMETHODCALLTYPE AddRingerVibrateStateChanged() = 0;
    virtual HRESULT STDMETHODCALLTYPE RemoveRingerVibrateStateChanged() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetVolumeGroupGainForId() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetVolumeGroupGainForId() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetActiveVolumeGroupForEndpointId() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetVolumeGroupsForEndpoint() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetCurrentVolumeContext() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetVolumeGroupMuteForId() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetVolumeGroupMuteForId() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetRingerVibrateState() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetRingerVibrateState() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetPreferredChatApplication() = 0;
    virtual HRESULT STDMETHODCALLTYPE ResetPreferredChatApplication() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPreferredChatApplication() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetCurrentChatApplications() = 0;
    virtual HRESULT STDMETHODCALLTYPE AddChatContextChanged() = 0;
    virtual HRESULT STDMETHODCALLTYPE RemoveChatContextChanged() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetPersistedDefaultAudioEndpoint(UINT32 pid, EDataFlow flow, ERole role, HSTRING device) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPersistedDefaultAudioEndpoint(UINT32 pid, EDataFlow flow, ERole role, HSTRING* device) = 0;
};

// What Windows' own mixer sets, and no more: communications is left to follow the default for that role.
constexpr ERole kRouted[] = {eConsole, eMultimedia};

constexpr wchar_t kBefore[] = LR"(\\?\SWD#MMDEVAPI#)";
constexpr wchar_t kAfter[] = L"#{e6327cad-dcec-4949-ae8a-991e976a79d2}";  // DEVINTERFACE_AUDIO_RENDER

// Nobody promised anything about this interface. If a call runs into memory that is not there, the feature is missing
// and SoundHUD goes on. Apart from its callers because a function with __try cannot hold objects that need destroying.
template <typename F>
HRESULT Guarded(const F& call) {
    __try {
        return call();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return HRESULT_FROM_WIN32(ERROR_INVALID_FUNCTION);
    }
}

ComPtr<IAudioPolicyConfigFactory> Factory() {
    ComPtr<IAudioPolicyConfigFactory> factory;
    HRESULT hr = E_NOINTERFACE;
    for (const IID& iid : kFactories) {
        hr = RoGetActivationFactory(HStringReference(kClass).Get(), iid, reinterpret_cast<void**>(factory.ReleaseAndGetAddressOf()));
        if (SUCCEEDED(hr) && factory) return factory;
    }
    static std::once_flag said;
    std::call_once(said, [&] { Log(L"routes: this Windows keeps no output device for an app (0x%08X)", static_cast<unsigned>(hr)); });
    return nullptr;
}

// E_INVALIDARG for a process that is not there, or has never used sound.
HRESULT Read(IAudioPolicyConfigFactory* factory, DWORD pid, ERole role, std::wstring* device) {
    HString name;
    HRESULT hr = Guarded([&] { return factory->GetPersistedDefaultAudioEndpoint(pid, eRender, role, name.GetAddressOf()); });
    if (FAILED(hr)) return hr;
    UINT32 length = 0;
    const wchar_t* text = nullptr;
    hr = Guarded([&] {
        text = name.GetRawBuffer(&length);
        return S_OK;
    });
    if (FAILED(hr)) return hr;
    *device = DeviceIdOf(std::wstring(text ? text : L"", length));
    return length && device->empty() ? HRESULT_FROM_WIN32(ERROR_INVALID_DATA) : S_OK;
}

std::wstring PathOf(DWORD pid) {
    RunningProcesses processes;
    const std::optional<Process> p = processes.Find(pid);
    return p ? p->path : std::wstring();
}

}  // namespace

std::wstring RouteNameOf(const std::wstring& id) {
    return id.empty() ? id : kBefore + id + kAfter;
}

std::wstring DeviceIdOf(const std::wstring& name) {
    constexpr size_t kStart = std::size(kBefore) - 1;
    const size_t end = name.rfind(L'#');
    if (name.size() <= kStart || _wcsnicmp(name.c_str(), kBefore, kStart) != 0 || end == std::wstring::npos || end <= kStart) return {};
    std::wstring id = name.substr(kStart, end - kStart);
    CharLowerBuffW(id.data(), static_cast<DWORD>(id.size()));  // as the devices have theirs
    return id;
}

RoutesNow ReadRoutes(const std::vector<DWORD>& pids) {
    RoutesNow now;
    const ComPtr<IAudioPolicyConfigFactory> factory = Factory();
    now.possible = factory != nullptr;
    if (!factory) return now;
    for (const DWORD pid : pids) {
        std::wstring device;
        HRESULT hr = S_OK;
        for (const ERole role : kRouted)
            if (device.empty() && SUCCEEDED(hr)) hr = Read(factory.Get(), pid, role, &device);
        if (SUCCEEDED(hr)) now.routes[pid] = device;
        else if (hr != E_INVALIDARG) Log(L"routes: no answer about process %u (0x%08X)", pid, static_cast<unsigned>(hr));
        if (device.empty() || std::any_of(now.named.begin(), now.named.end(), [&](const OutputDevice& d) { return d.id == device; })) continue;
        if (std::optional<OutputDevice> found = FindOutput(device)) now.named.push_back(std::move(*found));
    }
    return now;
}

HRESULT SetRoute(DWORD pid, const std::wstring& path, const std::wstring& device,
                 const std::function<HRESULT(DWORD, ERole, const std::wstring&)>& call) {
    bool limited = false;
    if (!InSight(path, &limited)) {
        Log(L"refused to give process %u another output device: it is not one of this check", pid);
        return E_ACCESSDENIED;
    }
    if (!MayChangeProgram(path, limited)) return E_ACCESSDENIED;
    const std::wstring name = RouteNameOf(device);
    ComPtr<IAudioPolicyConfigFactory> factory;
    if (!call && !(factory = Factory())) return E_NOINTERFACE;
    for (const ERole role : kRouted) {
        const HRESULT hr = call ? call(pid, role, name) : Guarded([&] {
            const HStringReference text(name.c_str(), static_cast<unsigned>(name.size()));
            return factory->SetPersistedDefaultAudioEndpoint(pid, eRender, role, name.empty() ? nullptr : text.Get());
        });
        if (FAILED(hr)) return hr;
    }
    return S_OK;
}

bool SetRoutes(const std::vector<DWORD>& pids, const std::wstring& device) {
    const ComPtr<IAudioPolicyConfigFactory> factory = Factory();
    if (!factory) return false;
    bool any = false, all = true;
    for (const DWORD pid : pids) {
        const std::wstring path = PathOf(pid);
        const HRESULT hr = SetRoute(pid, path, device);
        // The call has done what it was asked to when it returns. Whether it has, the next ones say.
        bool has = true;
        HRESULT answer = S_OK;
        for (const ERole role : kRouted) {
            std::wstring now;
            answer = Read(factory.Get(), pid, role, &now);
            has &= SUCCEEDED(answer) && now == device;
        }
        Log(L"routes: %ls (process %u) is to %ls%ls: 0x%08X, it %ls", path.c_str(), pid, device.empty() ? L"follow the default" : L"play on ",
            device.c_str(), static_cast<unsigned>(hr), has ? L"does" : L"does not");
        if (answer == E_INVALIDARG) continue;  // it has ended
        any |= has;
        all &= has;
    }
    return any && all;
}

namespace {

class RoutesOfWindows : public AppRoutes {
public:
    void Read(std::vector<DWORD> pids, std::function<void(const RoutesNow&)> done) override {
        RunInBackground([pids = std::move(pids), done = std::move(done)]() mutable {
            ui_thread::Post([done = std::move(done), now = ReadRoutes(pids)] { done(now); });
        });
    }
    void Set(std::vector<DWORD> pids, std::wstring device, std::function<void(bool, const RoutesNow&)> done) override {
        InTurn([pids = std::move(pids), device = std::move(device), done = std::move(done)] {
            const bool ok = SetRoutes(pids, device);
            ui_thread::Post([ok, done, now = ReadRoutes(pids)] { done(ok, now); });
        });
    }

private:
    // In the order in which it was asked for, one piece at a time: of two devices for the same program, the later one
    // has to be the one it ends up with. Holds no thread once everything is done.
    void InTurn(std::function<void()> work) {
        {
            const std::lock_guard lock(line_->mutex);
            line_->waiting.push_back(std::move(work));
            if (std::exchange(line_->busy, true)) return;
        }
        RunInBackground([line = line_] {
            for (;;) {
                std::function<void()> next;
                {
                    const std::lock_guard lock(line->mutex);
                    line->busy = !line->waiting.empty();
                    if (!line->busy) return;
                    next = std::move(line->waiting.front());
                    line->waiting.pop_front();
                }
                next();
            }
        });
    }

    struct Line {
        std::mutex mutex;
        std::deque<std::function<void()>> waiting;
        bool busy = false;
    };
    const std::shared_ptr<Line> line_ = std::make_shared<Line>();
};

}  // namespace

std::shared_ptr<AppRoutes> WindowsRoutes() {
    return std::make_shared<RoutesOfWindows>();
}

}  // namespace soundhud::audio
