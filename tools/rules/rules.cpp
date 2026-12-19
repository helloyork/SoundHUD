// rules: what the rules do to programs, measured from outside.
//
//   rules --trace <folder> <seconds>
//       Writes down what happens to the sessions of the programs inside this folder, as Core Audio tells it and with no code
//       of SoundHUD's, a line each: what, process, milliseconds on the clock of QueryPerformanceCounter, volume, and "muted"
//       if it is. "new", "volume", "plays", "stops". Reads only.
//   rules --insist <folder> <pid> <volume> <times a second> <seconds>
//       Sets the volume of a program inside this folder again and again, as one does that has its own idea of it.
//   rules --unplug <times>
//       Runs the rule "Pause when headphones are unplugged" over output devices made up here and the real list of players,
//       of which it sees those with an id that begins with "SoundHUD.Test." (tools/player). Says how long it takes from the
//       news to the answer of the last player.
//   rules --devices
//       What the output devices of this computer are, what each is connected by, and whether that rule counts it. Without
//       their names. Reads only.
//   rules --sounds
//       The apps that send notifications as the Rules panel lists them, and whether each makes a sound. Reads only.
//   rules --sound <name> on|off
//       Switches the sound of the one with this name, as the panel does. Only on a virtual machine.

#include <windows.h>

#include <audiopolicy.h>
#include <mmsystem.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>
#include <wrl/implements.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <iterator>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "../virtual_machine.h"
#include "core/log.h"
#include "core/store.h"
#include "core/ui_thread.h"
#include "fake_outputs.h"
#include "fake_sessions.h"
#include "fake_timers.h"
#include "features/media.h"
#include "rules/rules.h"

using Microsoft::WRL::ComPtr;
using namespace soundhud;

namespace {

double Ms() {
    LARGE_INTEGER t, f;
    QueryPerformanceCounter(&t);
    QueryPerformanceFrequency(&f);
    return t.QuadPart * 1000.0 / f.QuadPart;
}

std::mutex g_lock;
void Say(const wchar_t* format, ...) {
    wchar_t line[256];
    va_list args;
    va_start(args, format);
    vswprintf_s(line, format, args);
    va_end(args);
    std::lock_guard<std::mutex> hold(g_lock);
    wprintf(L"%ls\n", line);
    fflush(stdout);
}

std::wstring Lower(std::wstring s) {
    CharLowerBuffW(s.data(), static_cast<DWORD>(s.size()));
    return s;
}
bool IsInside(DWORD pid, const std::wstring& folder) {
    const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return false;
    wchar_t path[1024];
    DWORD length = ARRAYSIZE(path);
    const bool known = QueryFullProcessImageNameW(process, 0, path, &length);
    CloseHandle(process);
    return known && Lower(path).starts_with(Lower(folder) + L"\\");
}

template <class I>
using Object = Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, I>;

struct Events : Object<IAudioSessionEvents> {
    explicit Events(DWORD p) : pid(p) {}
    const DWORD pid;
    STDMETHODIMP OnSimpleVolumeChanged(float volume, BOOL muted, LPCGUID) override {
        return Say(L"volume %lu %.1f %.3f%ls", pid, Ms(), volume, muted ? L" muted" : L""), S_OK;
    }
    STDMETHODIMP OnStateChanged(AudioSessionState state) override {
        if (state != AudioSessionStateExpired) Say(L"%ls %lu %.1f", state == AudioSessionStateActive ? L"plays" : L"stops", pid, Ms());
        return S_OK;
    }
    STDMETHODIMP OnDisplayNameChanged(LPCWSTR, LPCGUID) override { return S_OK; }
    STDMETHODIMP OnIconPathChanged(LPCWSTR, LPCGUID) override { return S_OK; }
    STDMETHODIMP OnChannelVolumeChanged(DWORD, float*, DWORD, LPCGUID) override { return S_OK; }
    STDMETHODIMP OnGroupingParamChanged(LPCGUID, LPCGUID) override { return S_OK; }
    STDMETHODIMP OnSessionDisconnected(AudioSessionDisconnectReason) override { return S_OK; }
};

// A session that has just been made, with its volume at that moment.
struct Arrival {
    ComPtr<IAudioSessionControl> session;
    ComPtr<ISimpleAudioVolume> volume;
    DWORD pid = 0;
    float level = -1;
};

struct Arrivals : Object<IAudioSessionNotification> {
    explicit Arrivals(std::wstring f) : folder(std::move(f)) {}
    const std::wstring folder;
    const HANDLE came = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    std::vector<Arrival> fresh;  // under the lock
    STDMETHODIMP OnSessionCreated(IAudioSessionControl* session) override {
        const double now = Ms();
        Arrival a{.session = session};
        ComPtr<IAudioSessionControl2> control;
        if (FAILED(session->QueryInterface(IID_PPV_ARGS(&control))) || FAILED(session->QueryInterface(IID_PPV_ARGS(&a.volume)))) return S_OK;
        if (FAILED(control->GetProcessId(&a.pid)) || !IsInside(a.pid, folder)) return S_OK;
        a.volume->GetMasterVolume(&a.level);
        Say(L"new %lu %.1f %.3f", a.pid, now, a.level);
        {
            std::lock_guard<std::mutex> hold(g_lock);
            fresh.push_back(std::move(a));
        }
        SetEvent(came);
        return S_OK;
    }
};

std::vector<ComPtr<IAudioSessionManager2>> Managers() {
    std::vector<ComPtr<IAudioSessionManager2>> managers;
    ComPtr<IMMDeviceEnumerator> all;
    ComPtr<IMMDeviceCollection> active;
    UINT count = 0;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&all)))) return managers;
    if (SUCCEEDED(all->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &active))) active->GetCount(&count);
    for (UINT i = 0; i < count; ++i) {
        ComPtr<IMMDevice> device;
        ComPtr<IAudioSessionManager2> manager;
        if (SUCCEEDED(active->Item(i, &device)) && SUCCEEDED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_INPROC_SERVER, nullptr,
                                                                              reinterpret_cast<void**>(manager.GetAddressOf()))))
            managers.push_back(manager);
    }
    return managers;
}

int Trace(const std::wstring& folder, DWORD seconds) {
    const auto arrivals = Microsoft::WRL::Make<Arrivals>(folder);
    const auto managers = Managers();
    for (const auto& m : managers) {
        m->RegisterSessionNotification(arrivals.Get());
        // Windows tells of new ones only to who has asked for those there are.
        ComPtr<IAudioSessionEnumerator> sessions;
        int count = 0;
        if (SUCCEEDED(m->GetSessionEnumerator(&sessions))) sessions->GetCount(&count);
    }
    Say(L"ready 0 %.1f", Ms());
    // Not from within the call that tells of a session: that one must not go back into the audio service.
    std::vector<ComPtr<IUnknown>> kept;
    const double end = Ms() + seconds * 1000.0;
    for (double left; (left = end - Ms()) > 0;) {
        WaitForSingleObject(arrivals->came, static_cast<DWORD>(left) + 1);
        std::vector<Arrival> fresh;
        {
            std::lock_guard<std::mutex> hold(g_lock);
            fresh.swap(arrivals->fresh);
        }
        for (const Arrival& a : fresh) {
            const auto events = Microsoft::WRL::Make<Events>(a.pid);
            a.session->RegisterAudioSessionNotification(events.Get());
            float now = a.level;
            // What has happened in between.
            if (SUCCEEDED(a.volume->GetMasterVolume(&now)) && now != a.level) Say(L"volume %lu %.1f %.3f", a.pid, Ms(), now);
            kept.push_back(a.session);
            kept.push_back(events);
        }
    }
    fflush(stdout);
    ExitProcess(0);  // with the callbacks still there
}

int Insist(const std::wstring& folder, DWORD pid, float volume, double times, double seconds) {
    if (!IsInside(pid, folder)) return Say(L"process %lu is not a program of %ls", pid, folder.c_str()), 2;
    ComPtr<ISimpleAudioVolume> mine;
    for (const auto& m : Managers()) {
        ComPtr<IAudioSessionEnumerator> sessions;
        int count = 0;
        if (SUCCEEDED(m->GetSessionEnumerator(&sessions))) sessions->GetCount(&count);
        for (int i = 0; i < count && !mine; ++i) {
            ComPtr<IAudioSessionControl> session;
            ComPtr<IAudioSessionControl2> control;
            DWORD owner = 0;
            if (SUCCEEDED(sessions->GetSession(i, &session)) && SUCCEEDED(session.As(&control)) && SUCCEEDED(control->GetProcessId(&owner)) && owner == pid)
                session.As(&mine);
        }
    }
    if (!mine) return Say(L"process %lu has no session", pid), 2;
    timeBeginPeriod(1);
    int set = 0;
    for (const double from = Ms(); Ms() - from < seconds * 1000;) {
        const double now = Ms();
        mine->SetMasterVolume(volume, nullptr);
        Say(L"set %lu %.1f %.3f", pid, now, volume);
        ++set;
        Sleep(static_cast<DWORD>(1000 / times));
    }
    timeEndPeriod(1);
    float last = -1;
    Sleep(300);
    mine->GetMasterVolume(&last);
    Say(L"end %lu %.1f %.3f after %d times", pid, Ms(), last, set);
    return 0;
}

void Run(DWORD ms, const std::function<bool()>& done) {
    for (const ULONGLONG end = GetTickCount64() + ms; GetTickCount64() < end && !done();) {
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 1, QS_ALLINPUT);
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
    }
}

int Unplug(int times) {
    Store settings, state;
    settings.Section(L"rules").Set(L"pauseOnUnplug", true);
    FakeNotices notices;
    FakeShell shell;
    Services services{settings, state, notices, shell};
    const auto outputs = std::make_shared<FakeOutputs>();
    const audio::OutputDevice speakers{L"s", L"Speakers", L"Realtek(R) Audio", audio::DeviceForm::Speakers};
    const audio::OutputDevice phones{L"h", L"Headphones", L"WH-1000XM5", audio::DeviceForm::Headphones};
    rules::Rules::Parts parts;
    parts.system = std::make_shared<FakeTimersSystem>();
    parts.sessions = std::make_shared<FakeSessions>();
    parts.players = WindowsPlayers([](const std::wstring& id) { return id.starts_with(L"SoundHUD.Test."); });
    parts.outputs = outputs;
    rules::Rules rules(services, std::move(parts));
    for (int i = 0; i < times; ++i) {
        outputs->Set({phones, speakers}, L"h");
        Run(1500, [] { return false; });  // the players are told to play again by whoever runs this
        const size_t before = notices.shown.size();
        const double from = Ms();
        outputs->Set({speakers}, L"s");
        Run(6000, [&] { return notices.shown.size() > before; });
        if (notices.shown.size() > before) Say(L"paused %d %.1f: %ls, %ls", i + 1, Ms() - from, notices.shown.back().title.c_str(), notices.shown.back().text.c_str());
        else Say(L"nothing %d", i + 1);
    }
    return 0;
}

int Devices() {
    const wchar_t* const forms[] = {L"speakers", L"headphones", L"headset", L"display", L"digital", L"other"};
    for (const audio::OutputDevice& d : audio::ListOutputs())
        Say(L"%-10ls  by %-12ls  %ls%ls", forms[std::min<size_t>(static_cast<size_t>(d.form), std::size(forms) - 1)],
            d.bus.empty() ? L"(not said)" : d.bus.c_str(), rules::CanBeUnplugged(d) ? L"counts" : L"does not count",
            d.IsDefault() ? L"  default" : L"");
    return 0;
}

int Sounds(const std::wstring& name, const std::wstring& to) {
    if (!name.empty() && !OnAVirtualMachine()) return Say(L"this is not a virtual machine, so nothing is switched"), 2;
    const double from = Ms();
    const std::vector<rules::AppSound> all = rules::ReadAppSounds();
    const double took = Ms() - from;
    for (const rules::AppSound& app : all) {
        if (!name.empty() && app.name != name) continue;
        if (!name.empty() && !rules::SwitchAppSound(app.ids, to == L"on")) return Say(L"refused"), 2;
        Say(L"%ls  %ls", (name.empty() ? app.on : to == L"on") ? L"on " : L"off", app.name.c_str());
        for (const std::wstring& id : app.ids) Say(L"       %ls", id.c_str());
        if (!name.empty()) return 0;
    }
    Say(L"%zu apps, read in %.0f ms", all.size(), took);
    return name.empty() ? 0 : 2;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    const std::vector<std::wstring> args(argv + 1, argv + argc);
    if (FAILED(CoInitializeEx(nullptr, args.size() && args[0] == L"--unplug" ? COINIT_APARTMENTTHREADED : COINIT_MULTITHREADED))) return 3;
    if (args.size() == 3 && args[0] == L"--trace") return Trace(args[1], _wtoi(args[2].c_str()));
    if (args.size() == 6 && args[0] == L"--insist")
        return Insist(args[1], _wtoi(args[2].c_str()), static_cast<float>(_wtof(args[3].c_str())), _wtof(args[4].c_str()), _wtof(args[5].c_str()));
    if (args.size() == 1 && args[0] == L"--devices") return Devices();
    if (args.size() == 1 && args[0] == L"--sounds") return Sounds(L"", L"");
    if (args.size() == 3 && args[0] == L"--sound" && (args[2] == L"on" || args[2] == L"off")) return Sounds(args[1], args[2]);
    if (args.size() == 2 && args[0] == L"--unplug") {
        ui_thread::Init();
        const int result = Unplug(_wtoi(args[1].c_str()));
        ui_thread::Shutdown();
        return result;
    }
    wprintf(L"usage: rules --trace <folder> <seconds> | --insist <folder> <pid> <volume> <times a second> <seconds> | --unplug <times> |\n"
            L"             --devices | --sounds | --sound <name> on|off\n");
    return 1;
}
