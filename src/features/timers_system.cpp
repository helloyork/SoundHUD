#include "features/timers_system.h"

#include <windows.h>

#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <realtimeapiset.h>
#include <wrl/client.h>
#include <wrl/implements.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <deque>
#include <map>
#include <mutex>

#include "audio/background.h"
#include "audio/devices.h"
#include "core/log.h"
#include "core/reach.h"
#include "core/ui_thread.h"

namespace soundhud {

namespace {

using Microsoft::WRL::ComPtr;

// ---- timers

constexpr double kUnixEpoch = 11644473600.0;  // in seconds since 1601, where FILETIME begins
constexpr double kTicks = 1e7;                // of FILETIME in a second

// One timer of the system. It rings on a thread of the pool, and what is to be done is done on the UI thread.
class Alarm {
public:
    // `due` as SetThreadpoolTimer takes it: a moment when positive, so long from now when negative.
    Alarm(int64_t due, std::function<void()> then) : then_(std::make_shared<std::function<void()>>(std::move(then))) {
        ring_ = [weak = std::weak_ptr(then_)] {
            ui_thread::Post([weak] {
                // Taken by value: the call may be the end of the timer and of everything in it.
                if (const auto then = weak.lock()) (*then)();
            });
        };
        timer_ = CreateThreadpoolTimer([](PTP_CALLBACK_INSTANCE, void* self, PTP_TIMER) { static_cast<Alarm*>(self)->ring_(); }, this, nullptr);
        if (!timer_) {
            Log(L"timers: no timer from Windows (%lu)", GetLastError());
            return;
        }
        FILETIME when{static_cast<DWORD>(due), static_cast<DWORD>(static_cast<uint64_t>(due) >> 32)};
        SetThreadpoolTimer(timer_, &when, 0, 0);
    }
    ~Alarm() {
        if (!timer_) return;
        SetThreadpoolTimer(timer_, nullptr, 0, 0);
        WaitForThreadpoolTimerCallbacks(timer_, TRUE);  // it only posts, so this is not waiting
        CloseThreadpoolTimer(timer_);
    }
    Alarm(const Alarm&) = delete;
    Alarm& operator=(const Alarm&) = delete;

private:
    const std::shared_ptr<std::function<void()>> then_;
    std::function<void()> ring_;
    PTP_TIMER timer_ = nullptr;
};

// ---- devices

class VolumeCallback : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, IAudioEndpointVolumeCallback> {
public:
    VolumeCallback(const GUID& ours, std::function<void()> changed) : ours_(ours), changed_(std::move(changed)) {}
    STDMETHODIMP OnNotify(AUDIO_VOLUME_NOTIFICATION_DATA* data) override {
        if (data && data->guidEventContext != ours_) changed_();
        return S_OK;
    }

private:
    const GUID ours_;
    const std::function<void()> changed_;
};

// The output devices on threads of the pool, one piece of work after the other. Shared with that work and with the
// system's callbacks, which may all still be running when the owner lets go of it.
class Devices : public std::enable_shared_from_this<Devices> {
public:
    using Changed = std::function<void(const DeviceSounds&)>;

    // UI thread.
    std::shared_ptr<void> Watch(Changed changed) {
        auto watcher = std::make_shared<Changed>(std::move(changed));
        {
            std::lock_guard<std::mutex> hold(lock_);
            watcher_ = watcher;
        }
        Do([this] {
            // Listen first and look afterwards, so that no change falls in between.
            if (!events_)
                events_ = audio::DeviceEvents::Register([weak = weak_from_this()](audio::DeviceEvents::What) {
                    if (const auto self = weak.lock()) self->Look(true);
                });
            Find();
            Tell();
        });
        // When this one goes and no other has come, so does everything that was held for it.
        return {watcher.get(), [watcher, self = shared_from_this()](void*) mutable {
                    watcher.reset();
                    if (!self->Watcher().expired()) return;
                    self->Do([self = self.get()] {
                        self->events_.reset();
                        self->LetGo();
                    });
                }};
    }
    uint64_t Apply(std::vector<SoundChange> changes) {
        Do([this, changes = std::move(changes), ticket = ++tickets_] {
            Carry(changes, ticket);
            Tell();
        });
        return tickets_;
    }
    std::optional<DeviceSounds> ApplyAndWait(std::vector<SoundChange> changes, unsigned ms) {
        struct Answer {
            HANDLE there = CreateEventW(nullptr, TRUE, FALSE, nullptr);
            DeviceSounds sounds;
            ~Answer() { CloseHandle(there); }
        };
        const auto answer = std::make_shared<Answer>();
        Do([this, changes = std::move(changes), ticket = ++tickets_, answer] {
            Find();
            Carry(changes, ticket);
            answer->sounds = Read();
            SetEvent(answer->there);
        });
        if (WaitForSingleObject(answer->there, ms) != WAIT_OBJECT_0) return std::nullopt;
        return answer->sounds;
    }

private:
    struct Endpoint {
        ComPtr<IAudioEndpointVolume> volume;
        ComPtr<IAudioEndpointVolumeCallback> callback;
    };

    std::weak_ptr<Changed> Watcher() {
        std::lock_guard<std::mutex> hold(lock_);
        return watcher_;
    }
    // Runs the work after all that was given before it.
    void Do(std::function<void()> work) {
        std::lock_guard<std::mutex> hold(lock_);
        work_.push_back(std::move(work));
        if (std::exchange(working_, true)) return;
        audio::RunInBackground([self = shared_from_this()] {
            for (;;) {
                std::function<void()> next;
                {
                    std::lock_guard<std::mutex> hold(self->lock_);
                    if (self->work_.empty()) {
                        self->working_ = false;
                        return;
                    }
                    next = std::move(self->work_.front());
                    self->work_.pop_front();
                }
                next();
            }
        });
    }
    // From the system's threads: somebody changed a volume, or the devices are others. Whoever drags a volume causes a
    // hundred of these a second, so one look stands for all that arrived until it begins.
    void Look(bool devices) {
        if (devices) others_ = true;
        if (looking_.exchange(true)) return;
        Do([this] {
            looking_ = false;
            if (Watcher().expired()) return;
            if (others_.exchange(false)) Find();
            Tell();
        });
    }

    // ---- in the background, one at a time

    // The devices there are and which is the default one.
    void Find() {
        ComPtr<IMMDeviceEnumerator> all;
        ComPtr<IMMDeviceCollection> active;
        std::map<std::wstring, Endpoint> found;
        current_.clear();
        if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&all)))) {
            ComPtr<IMMDevice> current;
            if (SUCCEEDED(all->GetDefaultAudioEndpoint(eRender, eConsole, &current))) current_ = IdOf(*current.Get());
            UINT count = 0;
            if (SUCCEEDED(all->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &active))) active->GetCount(&count);
            for (UINT i = 0; i < count; ++i) {
                ComPtr<IMMDevice> device;
                if (FAILED(active->Item(i, &device))) continue;
                const std::wstring id = IdOf(*device.Get());
                if (const auto known = endpoints_.find(id); known != endpoints_.end()) {
                    found.insert(endpoints_.extract(known));
                    continue;
                }
                Endpoint e;
                if (id.empty() || FAILED(device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_INPROC_SERVER, nullptr,
                                                          reinterpret_cast<void**>(e.volume.ReleaseAndGetAddressOf()))))
                    continue;
                auto callback = Microsoft::WRL::Make<VolumeCallback>(context_, [weak = weak_from_this()] {
                    if (const auto self = weak.lock()) self->Look(false);
                });
                if (callback && SUCCEEDED(e.volume->RegisterControlChangeNotify(callback.Get()))) e.callback = callback;
                found.emplace(id, std::move(e));
            }
        }
        LetGo();
        endpoints_ = std::move(found);
    }
    static std::wstring IdOf(IMMDevice& device) {
        PWSTR id = nullptr;
        std::wstring text;
        if (SUCCEEDED(device.GetId(&id)) && id) text = id;
        CoTaskMemFree(id);
        return text;
    }
    void LetGo() {
        for (auto& [id, e] : endpoints_)
            if (e.callback) e.volume->UnregisterControlChangeNotify(e.callback.Get());
        endpoints_.clear();
    }

    void Carry(const std::vector<SoundChange>& changes, uint64_t ticket) {
        failed_ = false;
        for (const SoundChange& c : changes) {
            const auto at = endpoints_.find(c.device);
            if (at == endpoints_.end()) continue;
            IAudioEndpointVolume& volume = *at->second.volume.Get();
            if (c.muted.value_or(false)) Note(SetMute(volume, true), c, L"mute");
            float now = 0;
            // A device without steps of its own gives back what it was given, the others the nearest they have.
            const bool there = !c.from || (SUCCEEDED(volume.GetMasterVolumeLevelScalar(&now)) && std::fabs(now - *c.from) < 0.002f);
            if (c.volume && there) Note(SetVolume(volume, *c.volume), c, L"set the volume of");
            if (!c.muted.value_or(true)) Note(SetMute(volume, false), c, L"unmute");
        }
        applied_ = ticket;
    }
    HRESULT SetMute(IAudioEndpointVolume& volume, bool muted) const {
        return MayChangeOutput(L"the mute of the output device") ? volume.SetMute(muted, &context_) : E_ACCESSDENIED;
    }
    HRESULT SetVolume(IAudioEndpointVolume& volume, float to) const {
        return MayChangeOutput(L"the master volume") ? volume.SetMasterVolumeLevelScalar(std::clamp(to, 0.0f, 1.0f), &context_) : E_ACCESSDENIED;
    }
    void Note(HRESULT result, const SoundChange& change, const wchar_t* what) {
        if (SUCCEEDED(result)) return;
        failed_ = true;
        Log(L"timers: could not %ls %ls (0x%08X)", what, change.device.c_str(), static_cast<unsigned>(result));
    }

    DeviceSounds Read() {
        DeviceSounds sounds{.current = current_, .applied = applied_, .failed = failed_};
        for (const auto& [id, e] : endpoints_) {
            DeviceSound d{.id = id};
            BOOL muted = FALSE;
            // One that has just been pulled out. The news of that is on its way.
            if (FAILED(e.volume->GetMasterVolumeLevelScalar(&d.volume)) || FAILED(e.volume->GetMute(&muted))) continue;
            d.muted = muted != FALSE;
            sounds.devices.push_back(std::move(d));
        }
        return sounds;
    }
    void Tell() {
        ui_thread::Post([weak = Watcher(), sounds = Read()] {
            if (const auto changed = weak.lock()) (*changed)(sounds);
        });
    }

    static GUID NewContext() {
        GUID id{};
        if (FAILED(CoCreateGuid(&id))) Log(L"timers: no id from Windows");
        return id;
    }

    // Marks our own changes in the notifications that every change causes. Another one of these, which has something else in
    // mind, is told of them like of anybody's.
    const GUID context_ = NewContext();
    uint64_t tickets_ = 0;  // UI thread

    std::mutex lock_;  // for these
    std::weak_ptr<Changed> watcher_;
    std::deque<std::function<void()>> work_;
    bool working_ = false;
    std::atomic<bool> looking_ = false, others_ = false;

    // In the background.
    std::unique_ptr<audio::DeviceEvents> events_;
    std::map<std::wstring, Endpoint> endpoints_;
    std::wstring current_;
    uint64_t applied_ = 0;
    bool failed_ = false;
};

class Windows : public TimersSystem {
public:
    double Now() override {
        FILETIME now;
        GetSystemTimePreciseAsFileTime(&now);
        return static_cast<double>(static_cast<uint64_t>(now.dwHighDateTime) << 32 | now.dwLowDateTime) / kTicks - kUnixEpoch;
    }
    double Awake() override {
        ULONGLONG ticks = 0;
        QueryUnbiasedInterruptTime(&ticks);
        return static_cast<double>(ticks) / kTicks;
    }
    std::shared_ptr<void> At(double when, std::function<void()> then) override {
        return std::make_shared<Alarm>(std::max<int64_t>(1, static_cast<int64_t>((when + kUnixEpoch) * kTicks)), std::move(then));
    }
    std::shared_ptr<void> After(double seconds, std::function<void()> then) override {
        return std::make_shared<Alarm>(-std::max<int64_t>(1, static_cast<int64_t>(seconds * kTicks)), std::move(then));
    }
    std::shared_ptr<void> Watch(std::function<void(const DeviceSounds&)> changed) override { return devices_->Watch(std::move(changed)); }
    uint64_t Apply(std::vector<SoundChange> changes) override { return devices_->Apply(std::move(changes)); }
    std::optional<DeviceSounds> ApplyAndWait(std::vector<SoundChange> changes, unsigned ms) override {
        return devices_->ApplyAndWait(std::move(changes), ms);
    }

private:
    const std::shared_ptr<Devices> devices_ = std::make_shared<Devices>();
};

}  // namespace

std::shared_ptr<TimersSystem> WindowsTimersSystem() {
    return std::make_shared<Windows>();
}

}  // namespace soundhud
