#include "audio/play_once.h"

#include <audioclient.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>

#include "audio/streams.h"
#include "core/log.h"
#include "core/ui_thread.h"

namespace soundhud::audio {

using Microsoft::WRL::ComPtr;

namespace {

const GUID kSession = {0x7be4d2a0, 0x1c95, 0x4f3e, {0xb6, 0x08, 0x2d, 0x97, 0xe1, 0x5a, 0x40, 0xcf}};
constexpr DWORD kFlags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY |
                         AUDCLNT_STREAMFLAGS_NOPERSIST | AUDCLNT_SESSIONFLAGS_DISPLAY_HIDE | AUDCLNT_SESSIONFLAGS_EXPIREWHENUNOWNED;
constexpr UINT32 kAhead = kRate / 25;  // given to Windows in advance: little, so that stopping is quick, but some devices take 30 ms at once
constexpr size_t kEdge = kRate / 200;  // the beginning and the end come and go within 5 ms: a sound cut off clicks
constexpr int kTries = 20;             // that fail one after the other, 100 ms apart

}  // namespace

struct PlayOnce::Engine {
    std::vector<Frame> sound;
    std::wstring output;
    std::function<void(HRESULT)> ended;  // UI thread; empty once the owner has gone
    const HANDLE wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    std::atomic<bool> stop = false;
    std::atomic<size_t> heard = 0;

    ~Engine() { CloseHandle(wake); }

    // Plays from `heard` on. S_OK when there is nothing left, or it was stopped.
    HRESULT Play() {
        ComPtr<IMMDeviceEnumerator> devices;
        ComPtr<IMMDevice> device;
        ComPtr<IAudioClient> client;
        ComPtr<IAudioRenderClient> render;
        HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&devices));
        if (FAILED(hr)) return hr;
        hr = output.empty() ? devices->GetDefaultAudioEndpoint(eRender, eConsole, &device) : devices->GetDevice(output.c_str(), &device);
        if (FAILED(hr) || FAILED(hr = device->Activate(__uuidof(IAudioClient), CLSCTX_INPROC_SERVER, nullptr, reinterpret_cast<void**>(client.GetAddressOf()))))
            return hr;
        const WAVEFORMATEX format = FrameFormat();
        UINT32 size = 0;
        if (FAILED(hr = client->Initialize(AUDCLNT_SHAREMODE_SHARED, kFlags, kSecond / 10, 0, &format, &kSession)) ||
            FAILED(hr = client->SetEventHandle(wake)) || FAILED(hr = client->GetBufferSize(&size)) || FAILED(hr = client->GetService(IID_PPV_ARGS(&render))))
            return hr;
        const size_t from = heard;
        size_t given = from, end = sound.size();
        bool started = false, stopping = false;
        while (SUCCEEDED(hr)) {
            UINT32 queued = 0;
            if (FAILED(hr = client->GetCurrentPadding(&queued))) break;
            heard = given - std::min<size_t>(queued, given - from);
            if (stop && !stopping) {
                stopping = true;
                end = std::min(end, given + kEdge);
            }
            if (given == end && !queued) break;
            if (const size_t count = std::min<size_t>(std::min(kAhead, size) - std::min(queued, std::min(kAhead, size)), end - given)) {
                BYTE* data = nullptr;
                if (FAILED(hr = render->GetBuffer(static_cast<UINT32>(count), &data))) break;
                auto* out = reinterpret_cast<Frame*>(data);
                for (size_t i = given; i < given + count; ++i) {
                    const float edge = static_cast<float>(std::min({i - from, end - i, kEdge})) / static_cast<float>(kEdge);
                    *out++ = {sound[i].left * edge, sound[i].right * edge};
                }
                given += count;
                if (FAILED(hr = render->ReleaseBuffer(static_cast<UINT32>(count), 0))) break;
            }
            if (!started && FAILED(hr = client->Start())) break;
            started = true;
            WaitForSingleObject(wake, 200);
        }
        client->Stop();
        return hr;
    }

    HRESULT Run() {
        HRESULT hr = S_OK;
        for (int tries = 0; tries < kTries && !stop; ++tries) {
            const size_t before = heard;
            if (SUCCEEDED(hr = Play())) return S_OK;
            Log(L"playing once: stopped at %.2f of %.2f s (0x%08X)", static_cast<double>(heard) / kRate, static_cast<double>(sound.size()) / kRate,
                static_cast<unsigned>(hr));
            if (heard != before) tries = 0;
            WaitForSingleObject(wake, 100);  // a moment for another device to become the default
        }
        return hr;
    }
};

PlayOnce::PlayOnce(std::vector<Frame> sound, std::function<void(HRESULT)> ended, const std::wstring& output) : engine_(std::make_shared<Engine>()) {
    engine_->sound = std::move(sound);
    engine_->output = output;
    engine_->ended = std::move(ended);
    const auto tell = [](const std::shared_ptr<Engine>& engine, HRESULT hr) {
        ui_thread::Post([engine, hr] {
            if (const auto call = std::exchange(engine->ended, nullptr)) call(hr);
        });
    };
    if (!StartSoundThread(L"SoundHUD playing", true, [engine = engine_, tell] { tell(engine, engine->Run()); }))
        tell(engine_, HRESULT_FROM_WIN32(GetLastError()));
}

PlayOnce::~PlayOnce() {
    engine_->ended = nullptr;
    engine_->stop = true;
    SetEvent(engine_->wake);
}

double PlayOnce::Position() const { return static_cast<double>(engine_->heard) / kRate; }

}  // namespace soundhud::audio
