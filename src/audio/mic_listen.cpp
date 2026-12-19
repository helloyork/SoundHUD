#include "audio/mic_listen.h"

#include <audioclient.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <optional>
#include <vector>

#include "audio/bridge.h"
#include "audio/capture.h"
#include "audio/devices.h"
#include "audio/streams.h"
#include "core/log.h"
#include "core/reach.h"
#include "core/ui_thread.h"

namespace soundhud::audio {

using Microsoft::WRL::ComPtr;

namespace {

// Sessions of their own, not shown in the volume mixer and not remembered. For the microphone nothing else is done with
// it: its volume and mute are those of the device (see capture.cpp).
const GUID kListening = {0x9a1c3e70, 0x44d2, 0x4b8f, {0x8e, 0x21, 0x0f, 0x5d, 0xc6, 0x73, 0xa8, 0x1b}};
const GUID kPlaying = {0x9a1c3e71, 0x44d2, 0x4b8f, {0x8e, 0x21, 0x0f, 0x5d, 0xc6, 0x73, 0xa8, 0x1b}};
constexpr DWORD kFlags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_NOPERSIST | AUDCLNT_SESSIONFLAGS_DISPLAY_HIDE |
                         AUDCLNT_SESSIONFLAGS_EXPIREWHENUNOWNED;
constexpr REFERENCE_TIME kBuffer = kSecond / 5;  // room for a thread that is late; it is not filled
constexpr double kLeastPeriod = 0.005;
constexpr double kRamp = 0.03;  // for a volume to go all the way

// One of the two streams, in the format the device is mixed in: to let Windows convert would take time.
struct Stream {
    ComPtr<IAudioClient> client;
    std::wstring device;
    HANDLE ready = nullptr;
    int rate = 0, channels = 0;
    UINT32 period = 0;  // in frames

    ~Stream() { Close(); }
    Stream() = default;
    Stream(const Stream&) = delete;

    void Close() {
        if (client) client->Stop();
        client.Reset();
        if (ready) CloseHandle(ready);
        ready = nullptr;
        device.clear();
    }

    HRESULT Open(IMMDevice* from, const GUID& session) {
        HRESULT hr = Activate(from);
        WAVEFORMATEX* mix = nullptr;
        if (FAILED(hr) || FAILED(hr = client->GetMixFormat(&mix))) return hr;
        const bool isFloat = mix->wBitsPerSample == 32 &&
                             (mix->wFormatTag == WAVE_FORMAT_IEEE_FLOAT ||
                              (mix->wFormatTag == WAVE_FORMAT_EXTENSIBLE && reinterpret_cast<WAVEFORMATEXTENSIBLE*>(mix)->SubFormat.Data1 == WAVE_FORMAT_IEEE_FLOAT));
        rate = static_cast<int>(mix->nSamplesPerSec);
        channels = mix->nChannels;
        hr = isFloat && rate > 0 && channels > 0 ? Initialize(from, mix, session) : AUDCLNT_E_UNSUPPORTED_FORMAT;  // it always is
        CoTaskMemFree(mix);
        if (FAILED(hr)) return hr;
        ready = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        return ready ? client->SetEventHandle(ready) : HRESULT_FROM_WIN32(GetLastError());
    }

private:
    HRESULT Activate(IMMDevice* from) {
        return from->Activate(__uuidof(IAudioClient), CLSCTX_INPROC_SERVER, nullptr, reinterpret_cast<void**>(client.ReleaseAndGetAddressOf()));
    }

    HRESULT Initialize(IMMDevice* from, const WAVEFORMATEX* mix, const GUID& session) {
        // Shorter pieces, for which the driver has to be made.
        ComPtr<IAudioClient3> fast;
        UINT32 usual = 0, unit = 0, least = 0, most = 0;
        if (SUCCEEDED(client.As(&fast)) && SUCCEEDED(fast->GetSharedModeEnginePeriod(mix, &usual, &unit, &least, &most)) && unit) {
            const UINT32 wanted = std::max<UINT32>(least, (static_cast<UINT32>(kLeastPeriod * rate) + unit - 1) / unit * unit);
            if (wanted < usual) {
                if (SUCCEEDED(fast->InitializeSharedAudioStream(kFlags, wanted, mix, &session))) {
                    period = wanted;
                    return S_OK;
                }
                // Another program has fixed the length for everybody, for example. One client cannot be told twice.
                if (const HRESULT hr = Activate(from); FAILED(hr)) return hr;
            }
        }
        const HRESULT hr = client->Initialize(AUDCLNT_SHAREMODE_SHARED, kFlags, kBuffer, 0, mix, &session);
        REFERENCE_TIME length = kSecond / 100;
        client->GetDevicePeriod(&length, nullptr);
        period = static_cast<UINT32>((length * rate + kSecond / 2) / kSecond);
        return hr;
    }
};

HRESULT FindOutput(const std::wstring& id, ComPtr<IMMDevice>* device, std::wstring* found) {
    ComPtr<IMMDeviceEnumerator> devices;
    HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&devices));
    if (FAILED(hr)) return hr;
    IMMDevice** out = device->ReleaseAndGetAddressOf();
    hr = id.empty() ? devices->GetDefaultAudioEndpoint(eRender, eConsole, out) : devices->GetDevice(id.c_str(), out);
    DWORD state = 0;
    if (FAILED(hr) || FAILED(hr = (*device)->GetState(&state))) return hr;
    if (state != DEVICE_STATE_ACTIVE) return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    PWSTR text = nullptr;
    if (FAILED(hr = (*device)->GetId(&text))) return hr;
    *found = text;
    CoTaskMemFree(text);
    return S_OK;
}

bool Gone(HRESULT hr) { return hr == HRESULT_FROM_WIN32(ERROR_NOT_FOUND) || hr == AUDCLNT_E_DEVICE_INVALIDATED; }

ListenState::Kind Describe(HRESULT hr, bool microphone) {
    using Kind = ListenState::Kind;
    if (Gone(hr)) return microphone ? Kind::NoMicrophone : Kind::NoOutput;
    if (hr == AUDCLNT_E_DEVICE_IN_USE) return microphone ? Kind::MicrophoneInUse : Kind::OutputInUse;
    return microphone && hr == E_ACCESSDENIED ? Kind::NoPermission : Kind::Failed;
}

}  // namespace

struct MicListen::Engine : std::enable_shared_from_this<Engine> {
    Engine(const std::wstring& from, const std::wstring& to) : microphone(from), output(to) {}
    ~Engine() { CloseHandle(wake); }

    const std::wstring microphone, output;

    // UI thread only.
    std::function<void()> changed;  // empty once the owner has gone
    ListenState state;

    const HANDLE wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    std::atomic<bool> stop = false;
    std::atomic<bool> moved = false;  // something has happened to the devices
    std::atomic<float> volume = 1;
    std::atomic<double> delay = 0;
    std::atomic<int> breaks = 0;

    // The thread's.
    Stream in, out;
    ComPtr<IAudioCaptureClient> capture;
    ComPtr<IAudioRenderClient> render;
    UINT32 room = 0;  // what the output can hold at most
    std::unique_ptr<Bridge> bridge;
    std::unique_ptr<Supply> supply;
    // Which devices the last two were for. When one of them goes away and comes back, what was found out about it still holds;
    // to find it out again would be heard, for half a minute (see bridge.h).
    struct Known {
        std::wstring device;
        int rate = 0;
        UINT32 period = 0;
        bool operator==(const Known&) const = default;
    } knownIn, knownOut;
    std::optional<Bridge::Habits> habits;
    int broken = 0;    // what the two of them had counted last
    Ticks asked = 0;   // when the output did last
    ComPtr<IAudioClock> clock;
    UINT64 clockRate = 1, given = 0;  // frames, to the output since it was opened
    double beyond = -1;  // how long the output keeps what it has taken before it is heard, by its own account
    Ticks expected = 0;
    float gain = 0;
    std::vector<Frame> part;

    void Tell(const ListenState& now) {
        ui_thread::Post([self = shared_from_this(), now] {
            self->state = now;
            if (const auto call = self->changed) call();
        });
    }

    HRESULT OpenIn() {
        ComPtr<IMMDevice> device;
        std::wstring id;
        HRESULT hr = FindInput(microphone, eConsole, &device, &id);
        if (FAILED(hr)) return hr;
        if (!MayOpenMicrophone(id)) return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
        if (FAILED(hr = in.Open(device.Get(), kListening)) || FAILED(hr = in.client->GetService(IID_PPV_ARGS(&capture)))) return hr;
        in.device = id;
        return in.client->Start();
    }
    HRESULT OpenOut() {
        ComPtr<IMMDevice> device;
        std::wstring id;
        HRESULT hr = FindOutput(output, &device, &id);
        if (FAILED(hr) || FAILED(hr = out.Open(device.Get(), kPlaying)) || FAILED(hr = out.client->GetService(IID_PPV_ARGS(&render))) ||
            FAILED(hr = out.client->GetBufferSize(&room)) || FAILED(hr = out.client->GetService(IID_PPV_ARGS(&clock))) || FAILED(hr = clock->GetFrequency(&clockRate)))
            return hr;
        given = out.period;
        beyond = -1;
        out.device = id;
        BYTE* data = nullptr;
        if (FAILED(hr = render->GetBuffer(out.period, &data)) || FAILED(hr = render->ReleaseBuffer(out.period, AUDCLNT_BUFFERFLAGS_SILENT))) return hr;
        return out.client->Start();
    }
    void CloseIn() {
        if (render) FadeOut();
        capture.Reset();
        in.Close();
        Separate();
    }
    void CloseOut() {
        if (render && FadeOut())
            for (int i = 0; i < 3; ++i) WaitForSingleObject(out.ready, 30);  // until it has been heard
        render.Reset();
        clock.Reset();
        out.Close();
        Separate();
    }
    void Separate() {
        if (bridge) habits = bridge->Known();
        bridge.reset();
        delay = 0;
    }

    HRESULT Hear();
    HRESULT Play();
    HRESULT Put(UINT32 queued, UINT32 count, float target, float step);
    bool FadeOut();
    void Run();
};

// Takes what has been recorded.
HRESULT MicListen::Engine::Hear() {
    for (;;) {
        UINT32 count = 0;
        HRESULT hr = capture->GetNextPacketSize(&count);
        if (FAILED(hr) || !count) return hr;
        BYTE* data = nullptr;
        DWORD flags = 0;
        UINT64 stamp = 0;
        if (FAILED(hr = capture->GetBuffer(&data, &count, &flags, nullptr, &stamp))) return hr;
        if (hr == AUDCLNT_S_BUFFER_EMPTY) return S_OK;
        const Ticks length = static_cast<Ticks>(count) * kSecond / in.rate;
        const Ticks at = flags & AUDCLNT_BUFFERFLAGS_TIMESTAMP_ERROR ? (expected ? expected : Now() - length) : static_cast<Ticks>(stamp);
        expected = at + length;
        if (flags & AUDCLNT_BUFFERFLAGS_SILENT) {
            bridge->Write(at, nullptr, count);
        } else {
            // One channel goes to both sides as loud as it is. Of more than two, the first two are the left and the right.
            const auto* sample = reinterpret_cast<const float*>(data);
            part.resize(count);
            for (Frame& f : part) {
                f = {sample[0], sample[in.channels > 1 ? 1 : 0]};
                sample += in.channels;
            }
            bridge->Write(at, part.data(), count);
        }
        if (FAILED(hr = capture->ReleaseBuffer(count))) return hr;
    }
}

// Gives the output as much as it needs until it asks again, and no more: what waits there is heard later.
HRESULT MicListen::Engine::Play() {
    UINT32 queued = 0;
    HRESULT hr = out.client->GetCurrentPadding(&queued);
    if (FAILED(hr)) return hr;
    const Ticks now = Now();
    const double wanted = supply->Wanted(static_cast<double>(now - asked) / kSecond, static_cast<double>(queued) / out.rate);
    asked = now;
    const UINT32 full = std::min(static_cast<UINT32>(wanted * out.rate + 0.5), room);
    if (queued >= full) return S_OK;
    hr = Put(queued, full - queued, stop ? 0.0f : volume.load(), static_cast<float>(1 / (kRamp * out.rate)));
    if (UINT64 played = 0; SUCCEEDED(clock->GetPosition(&played, nullptr)) && played) {
        const double takenBy = static_cast<double>(given - full) / out.rate - static_cast<double>(played) / static_cast<double>(clockRate);
        beyond = beyond < 0 ? std::max(takenBy, 0.0) : std::max(beyond + (takenBy - beyond) * 0.02, 0.0);
    }
    delay = bridge->Delay() > 0 ? bridge->Delay() + std::max(beyond, 0.0) : 0;
    const int all = bridge->Gaps() + bridge->Jumps() + supply->Dry();
    if (std::exchange(broken, all) < all) ++breaks;  // one interruption may count as two or three of these
    return hr;
}

// One more piece after what is queued, at the end of which there is silence: before one of the devices is let go of, or
// after it has gone. False if there was nothing to fade, or no way to.
bool MicListen::Engine::FadeOut() {
    UINT32 queued = 0;
    if (!bridge || gain <= 0 || FAILED(out.client->GetCurrentPadding(&queued)) || queued + out.period > room) return false;
    return SUCCEEDED(Put(queued, out.period, 0, gain / static_cast<float>(out.period)));
}

HRESULT MicListen::Engine::Put(UINT32 queued, UINT32 count, float target, float step) {
    BYTE* data = nullptr;
    if (const HRESULT hr = render->GetBuffer(count, &data); FAILED(hr)) return hr;
    part.resize(count);
    bridge->Read(Now(), queued, part.data(), count);
    auto* sample = reinterpret_cast<float*>(data);
    for (const Frame& f : part) {
        gain += std::clamp(target - gain, -step, step);
        const float left = f.left * gain, right = f.right * gain;
        if (out.channels == 1) *sample++ = (left + right) / 2;
        else {
            *sample++ = left;
            *sample++ = right;
            for (int c = 2; c < out.channels; ++c) *sample++ = 0;
        }
    }
    given += count;
    return render->ReleaseBuffer(count, 0);
}

void MicListen::Engine::Run() {
    // Listening starts before the devices are looked up, so that no change falls in between.
    const auto mark = [weak = weak_from_this()](DeviceEvents::What) {
        if (const auto engine = weak.lock()) {
            engine->moved = true;
            SetEvent(engine->wake);
        }
    };
    const std::unique_ptr<DeviceEvents> inputs = DeviceEvents::Register(mark, eCapture), outputs = DeviceEvents::Register(mark, eRender);
    ListenState told, now;
    int failures = 0, quiet = 0;
    Ticks opened = 0;
    while (!stop || (gain > 0 && quiet < 24)) {
        if (stop) ++quiet;  // it fades out first
        if (moved.exchange(false) && !stop) {
            ComPtr<IMMDevice> device;
            std::wstring id;
            if (in.client && SUCCEEDED(FindInput(microphone, eConsole, &device, &id)) && id != in.device) CloseIn(), failures = 0;
            if (out.client && SUCCEEDED(FindOutput(output, &device, &id)) && id != out.device) CloseOut(), failures = 0;
        }
        if (!capture || !render) {
            if (stop) break;
            // The output first: a microphone is not opened, which Windows shows, while nobody can hear it. But that there is none
            // is said before anything else.
            bool microphoneFailed = false;
            HRESULT hr = S_OK;
            if (ComPtr<IMMDevice> device; !capture) {
                std::wstring id;
                microphoneFailed = FAILED(hr = FindInput(microphone, eConsole, &device, &id));
            }
            if (SUCCEEDED(hr) && !render) hr = OpenOut();
            if (SUCCEEDED(hr) && !capture) microphoneFailed = FAILED(hr = OpenIn());
            if (FAILED(hr)) CloseIn(), CloseOut(), ++failures;
            now.kind = SUCCEEDED(hr) ? ListenState::Kind::Running : Describe(hr, microphoneFailed);
            now.error = SUCCEEDED(hr) ? S_OK : hr;
            now.microphone = in.device;
            now.output = out.device;
            if (SUCCEEDED(hr)) {
                opened = Now();
                expected = 0;
                gain = 0;
                asked = opened;
                broken = 0;
                const Known newIn{in.device, in.rate, in.period}, newOut{out.device, out.rate, out.period};
                const bool sameOut = supply && newOut == knownOut, same = sameOut && newIn == knownIn;
                supply = std::make_unique<Supply>(static_cast<double>(out.period) / out.rate, sameOut ? supply.get() : nullptr);
                bridge = std::make_unique<Bridge>(in.rate, out.rate, static_cast<double>(in.period) / in.rate, same ? habits : std::nullopt);
                if (same) Log(L"listening: the same devices again, and what was found out about them holds");
                knownIn = newIn, knownOut = newOut;
            }
            if (now != told) {
                Log(L"listening: %ls (0x%08X)", now.kind == ListenState::Kind::Running
                        ? Fmt(L"%ls to %ls, in pieces of %u at %d Hz and %u at %d Hz", now.microphone.c_str(), now.output.c_str(), in.period, in.rate,
                              out.period, out.rate).c_str()
                        : microphoneFailed ? L"the microphone does not open" : L"the output does not open",
                    static_cast<unsigned>(now.error));
                told = now;
                Tell(now);
            }
            if (FAILED(hr)) {
                WaitForSingleObject(wake, RetryDelay(failures));
                continue;
            }
        }
        const HANDLE handles[] = {out.ready, in.ready, wake};
        const DWORD what = WaitForMultipleObjects(3, handles, FALSE, stop ? 50 : INFINITE);
        HRESULT hr = Hear();
        const bool microphoneBroke = FAILED(hr);
        if (SUCCEEDED(hr) && what == WAIT_OBJECT_0) hr = Play();
        if (FAILED(hr)) {
            if (Now() - opened > kSecond) failures = 0;
            ++failures;
            microphoneBroke ? CloseIn() : CloseOut();
            if (const DWORD delayMs = RetryDelay(failures)) WaitForSingleObject(wake, delayMs);
        }
    }
    Log(L"listening: ended after %d breaks", breaks.load());
    if (render) WaitForSingleObject(out.ready, 30);  // the last piece, which is silence at its end
    CloseIn();
    CloseOut();
}

MicListen::MicListen(std::function<void()> changed, const std::wstring& microphone, const std::wstring& output)
    : engine_(std::make_shared<Engine>(microphone, output)) {
    engine_->changed = std::move(changed);
    if (StartSoundThread(L"SoundHUD listening", true, [engine = engine_] { engine->Run(); })) return;
    engine_->state.kind = ListenState::Kind::Failed;
    engine_->state.error = HRESULT_FROM_WIN32(GetLastError());
}

MicListen::~MicListen() {
    engine_->changed = nullptr;
    engine_->stop = true;
    SetEvent(engine_->wake);
}

const ListenState& MicListen::State() const { return engine_->state; }
void MicListen::SetVolume(float volume) { engine_->volume = std::clamp(volume, 0.0f, 1.0f); }
double MicListen::Delay() const { return engine_->delay; }
int MicListen::Breaks() const { return engine_->breaks; }

}  // namespace soundhud::audio
