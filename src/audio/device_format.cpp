#include "audio/device_format.h"

#include <audioclient.h>
#include <devicetopology.h>
#include <ks.h>
#include <ksmedia.h>
#include <mmdeviceapi.h>
#include <propidl.h>
#include <propsys.h>
#include <wrl/client.h>
#include <wrl/implements.h>

#include <algorithm>
#include <atomic>
#include <mutex>

#include "audio/background.h"
#include "audio/policy_config.h"
#include "core/log.h"
#include "core/ui_thread.h"

namespace soundhud::audio {

using Microsoft::WRL::ComPtr;

namespace {

constexpr PROPERTYKEY kDeviceFormat = {  // PKEY_AudioEngine_DeviceFormat
    {0xf19f064d, 0x082c, 0x4e27, {0xbc, 0x73, 0x68, 0x82, 0xa1, 0xbb, 0x8e, 0x4c}}, 0};
// The two boxes for exclusive mode in the old Sound control panel: "Allow applications to take exclusive control of this
// device", and "Give exclusive mode applications priority", which is out of use without the first. In no header.
constexpr GUID kExclusive = {0xb3f8fa53, 0x0004, 0x438e, {0x90, 0x03, 0x51, 0xa4, 0x6e, 0x13, 0x9b, 0xfc}};
constexpr PROPERTYKEY kMayBeTaken = {kExclusive, 3}, kTakenFirst = {kExclusive, 4};

constexpr unsigned kRates[] = {44100, 48000, 88200, 96000, 176400, 192000};
constexpr unsigned kBits[] = {16, 24, 32};

ComPtr<IMMDevice> Find(const std::wstring& id) {
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<IMMDevice> device;
    if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&devices))))
        devices->GetDevice(id.c_str(), &device);
    return device;
}

template <typename T>
ComPtr<T> Activate(IMMDevice* device) {
    ComPtr<T> made;
    if (FAILED(device->Activate(__uuidof(T), CLSCTX_INPROC_SERVER, nullptr, reinterpret_cast<void**>(made.GetAddressOf())))) return nullptr;
    return made;
}

WAVEFORMATEXTENSIBLE Make(unsigned rate, unsigned bits, unsigned room, unsigned channels, unsigned speakers, const GUID& kind) {
    WAVEFORMATEXTENSIBLE f{};
    f.Format.wFormatTag = WAVE_FORMAT_EXTENSIBLE;
    f.Format.nChannels = static_cast<WORD>(channels);
    f.Format.nSamplesPerSec = rate;
    f.Format.wBitsPerSample = static_cast<WORD>(room);
    f.Format.nBlockAlign = static_cast<WORD>(channels * room / 8);
    f.Format.nAvgBytesPerSec = rate * f.Format.nBlockAlign;
    f.Format.cbSize = sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX);
    f.Samples.wValidBitsPerSample = static_cast<WORD>(bits);
    f.dwChannelMask = speakers;
    f.SubFormat = kind;
    return f;
}

// The connector by which sound goes into the driver, found against the stream from `part`, which is near the plug.
ComPtr<IPart> WayIn(IPart* part, int depth = 0) {
    ComPtr<IPartsList> before;
    UINT count = 0;
    if (!part || depth > 32 || FAILED(part->EnumPartsIncoming(&before)) || FAILED(before->GetCount(&count))) return nullptr;
    for (UINT i = 0; i < count; ++i) {
        ComPtr<IPart> next;
        ComPtr<IConnector> connector, across;
        ConnectorType type = Unknown_Connector;
        if (FAILED(before->GetPart(i, &next))) continue;
        if (SUCCEEDED(next.As(&connector)) && SUCCEEDED(connector->GetType(&type))) {
            if (type == Software_IO) return next;
            // Where one half of the driver ends and the other begins; or another plug, which leads nowhere.
            if (FAILED(connector->GetConnectedTo(&across)) || FAILED(across.As(&next))) continue;
        }
        if (ComPtr<IPart> found = WayIn(next.Get(), depth + 1)) return found;
    }
    return nullptr;
}

ComPtr<IKsFormatSupport> DriverOf(IMMDevice* device) {
    const ComPtr<IDeviceTopology> topology = Activate<IDeviceTopology>(device);
    ComPtr<IConnector> plug, driver;
    ComPtr<IPart> part;
    ComPtr<IKsFormatSupport> formats;
    if (topology && SUCCEEDED(topology->GetConnector(0, &plug)) && SUCCEEDED(plug->GetConnectedTo(&driver)) && SUCCEEDED(driver.As(&part)))
        if (const ComPtr<IPart> in = WayIn(part.Get())) in->Activate(CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&formats));
    return formats;
}

bool DriverTakes(IKsFormatSupport* driver, const WAVEFORMATEXTENSIBLE& f) {
    KSDATAFORMAT_WAVEFORMATEXTENSIBLE ks{};
    ks.DataFormat.FormatSize = sizeof(ks);
    ks.DataFormat.SampleSize = f.Format.nBlockAlign;
    ks.DataFormat.MajorFormat = KSDATAFORMAT_TYPE_AUDIO;
    ks.DataFormat.SubFormat = f.SubFormat;
    ks.DataFormat.Specifier = KSDATAFORMAT_SPECIFIER_WAVEFORMATEX;
    ks.WaveFormatExt = f;
    BOOL takes = FALSE;
    return SUCCEEDED(driver->IsFormatSupported(&ks.DataFormat, sizeof(ks), &takes)) && takes;
}

}  // namespace

// ---- the facts

bool ParseFormat(const void* data, size_t size, DeviceSettings* out) {
    WAVEFORMATEXTENSIBLE f{};
    if (size < sizeof(PCMWAVEFORMAT)) return false;
    memcpy(&f, data, std::min(size, sizeof(f)));
    const bool extensible = f.Format.wFormatTag == WAVE_FORMAT_EXTENSIBLE && size >= sizeof(f);
    out->channels = f.Format.nChannels;
    out->speakers = extensible ? f.dwChannelMask : f.Format.nChannels == 1 ? KSAUDIO_SPEAKER_MONO : KSAUDIO_SPEAKER_STEREO;
    const unsigned room = f.Format.wBitsPerSample, bits = extensible ? f.Samples.wValidBitsPerSample : 0;
    out->format = {f.Format.nSamplesPerSec, bits ? bits : room, room};
    return out->format.rate && room && out->channels;
}

WAVEFORMATEXTENSIBLE MakeFormat(const DeviceSettings& s) {
    return Make(s.format.rate, s.format.bits, s.format.room, s.channels, s.speakers, KSDATAFORMAT_SUBTYPE_PCM);
}

WAVEFORMATEXTENSIBLE MakeMixFormat(const DeviceSettings& s) {
    return Make(s.format.rate, 32, 32, s.channels, s.speakers, KSDATAFORMAT_SUBTYPE_IEEE_FLOAT);
}

std::vector<SampleFormat> FormatsTaken(const std::function<bool(const SampleFormat&)>& takes, unsigned room) {
    std::vector<SampleFormat> all;
    for (const unsigned rate : kRates) {
        for (const unsigned bits : kBits) {
            SampleFormat f{rate, bits, bits};
            if (bits == 24 && room == 32) f.room = 32;
            bool taken = takes(f);
            if (!taken && bits == 24) {
                f.room = f.room == 24 ? 32 : 24;
                taken = takes(f);
            }
            if (taken) all.push_back(f);
        }
    }
    return all;
}

// ---- asking and telling Windows

std::optional<DeviceSettings> ReadDeviceSettings(const std::wstring& id) {
    const ComPtr<IMMDevice> device = Find(id);
    ComPtr<IPropertyStore> props;
    if (!device || FAILED(device->OpenPropertyStore(STGM_READ, &props))) return std::nullopt;
    DeviceSettings now;
    PROPVARIANT v;
    PropVariantInit(&v);
    if (FAILED(props->GetValue(kDeviceFormat, &v)) || v.vt != VT_BLOB || !ParseFormat(v.blob.pBlobData, v.blob.cbSize, &now)) now = {};
    PropVariantClear(&v);
    // Nothing is written there until somebody has changed it, and then both boxes are ticked.
    if (SUCCEEDED(props->GetValue(kMayBeTaken, &v)) && v.vt == VT_UI4) now.exclusive = v.ulVal != 0;
    PropVariantClear(&v);
    return now;
}

std::vector<SampleFormat> OfferedFormats(const std::wstring& id, bool driverOnly) {
    const std::optional<DeviceSettings> now = ReadDeviceSettings(id);
    const ComPtr<IMMDevice> device = Find(id);
    if (!now || !now->channels || !device) return {};
    const auto with = [&](const SampleFormat& f) {
        DeviceSettings s = *now;
        s.format = f;
        return MakeFormat(s);
    };
    if (!driverOnly) {
        const ComPtr<IAudioClient> engine = Activate<IAudioClient>(device.Get());
        bool answers = engine != nullptr;
        const std::vector<SampleFormat> all = FormatsTaken([&](const SampleFormat& f) {
            if (!answers) return false;
            const WAVEFORMATEXTENSIBLE wave = with(f);
            const HRESULT hr = engine->IsFormatSupported(AUDCLNT_SHAREMODE_EXCLUSIVE, &wave.Format, nullptr);
            if (FAILED(hr) && hr != AUDCLNT_E_UNSUPPORTED_FORMAT) {
                Log(L"format: %ls does not say what it takes (0x%08X)", id.c_str(), static_cast<unsigned>(hr));
                answers = false;
            }
            return hr == S_OK;
        }, now->format.room);
        if (answers) return all;
    }
    const ComPtr<IKsFormatSupport> driver = DriverOf(device.Get());
    if (!driver) return {};
    return FormatsTaken([&](const SampleFormat& f) { return DriverTakes(driver.Get(), with(f)); }, now->format.room);
}

namespace {

// What is written can take a moment to be there. Reads until `done`, for a second at the most.
bool ReadBack(const std::wstring& id, HRESULT told, const std::function<bool(const DeviceSettings&)>& done, DeviceSettings* now) {
    for (int waited = 0;; waited += 25) {
        if (const std::optional<DeviceSettings> read = ReadDeviceSettings(id)) *now = *read;
        if (done(*now)) return true;
        if (FAILED(told) || waited >= 1000) return false;
        Sleep(25);
    }
}

}  // namespace

bool SetDeviceFormat(const std::wstring& id, const SampleFormat& format, DeviceSettings* now) {
    const std::optional<DeviceSettings> before = ReadDeviceSettings(id);
    if (!before || !before->channels) return false;
    *now = *before;
    DeviceSettings wanted = *before;
    wanted.format = format;
    const HRESULT hr = SetEndpointFormat(id, MakeFormat(wanted), MakeMixFormat(wanted));
    const bool ok = ReadBack(id, hr, [&](const DeviceSettings& s) { return s.format == format; }, now);
    Log(L"format: %ls was at %u Hz, %u bits and is to be at %u Hz, %u bits: 0x%08X, it is at %u Hz, %u bits", id.c_str(), before->format.rate,
        before->format.bits, format.rate, format.bits, static_cast<unsigned>(hr), now->format.rate, now->format.bits);
    return ok;
}

bool SetExclusiveUse(const std::wstring& id, bool allowed, DeviceSettings* now) {
    HRESULT hr = SetEndpointProperty(id, kMayBeTaken, allowed);
    if (SUCCEEDED(hr)) hr = SetEndpointProperty(id, kTakenFirst, allowed);
    const bool ok = ReadBack(id, hr, [&](const DeviceSettings& s) { return s.exclusive == allowed; }, now);
    Log(L"format: exclusive mode of %ls is to be %ls: 0x%08X, it is %ls", id.c_str(), allowed ? L"on" : L"off", static_cast<unsigned>(hr),
        now->exclusive ? L"on" : L"off");
    return ok;
}

// ---- keeping up with it

namespace {

class PropertyListener : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,
                                                             IMMNotificationClient> {
public:
    PropertyListener(std::wstring id, std::function<void()> changed) : id_(std::move(id)), changed_(std::move(changed)) {}

    STDMETHODIMP OnDeviceStateChanged(PCWSTR, DWORD) override { return S_OK; }
    STDMETHODIMP OnDeviceAdded(PCWSTR) override { return S_OK; }
    STDMETHODIMP OnDeviceRemoved(PCWSTR) override { return S_OK; }
    STDMETHODIMP OnDefaultDeviceChanged(EDataFlow, ERole, PCWSTR) override { return S_OK; }
    STDMETHODIMP OnPropertyValueChanged(PCWSTR id, const PROPERTYKEY key) override {
        const auto is = [&](const PROPERTYKEY& k) { return key.pid == k.pid && key.fmtid == k.fmtid; };
        if (id && id_ == id && (is(kDeviceFormat) || is(kMayBeTaken))) changed_();
        return S_OK;
    }

private:
    const std::wstring id_;
    const std::function<void()> changed_;
};

// As OutputWatch in devices.cpp: shared by the watch, its work in the background and what that has posted.
struct SettingsWatch : std::enable_shared_from_this<SettingsWatch> {
    // UI thread only.
    std::function<void(const DeviceSettings&)> changed;  // empty once nobody watches
    std::optional<DeviceSettings> last;

    const std::wstring id;
    explicit SettingsWatch(std::wstring device) : id(std::move(device)) {}

    // Background.
    std::mutex reading;
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<IMMNotificationClient> listener;
    std::atomic<bool> ended = false, queued = false;

    void Read() {
        if (queued.exchange(true)) return;
        RunInBackground([self = shared_from_this()] {
            std::lock_guard<std::mutex> hold(self->reading);
            self->queued = false;
            if (self->ended) return;
            if (!self->devices) self->Listen();
            if (const std::optional<DeviceSettings> now = ReadDeviceSettings(self->id)) ui_thread::Post([self, now] { self->Deliver(*now); });
        });
    }
    void Listen() {
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&devices)))) return;
        listener = Microsoft::WRL::Make<PropertyListener>(id, [weak = weak_from_this()] {
            if (const auto self = weak.lock()) self->Read();
        });
        if (FAILED(devices->RegisterEndpointNotificationCallback(listener.Get()))) listener.Reset();
    }
    void Deliver(const DeviceSettings& now) {
        if (!changed || last == now) return;
        last = now;
        const auto call = changed;
        call(now);
    }
    void End() {
        changed = nullptr;
        ended = true;
        RunInBackground([self = shared_from_this()] {
            std::lock_guard<std::mutex> hold(self->reading);
            if (self->listener) self->devices->UnregisterEndpointNotificationCallback(self->listener.Get());
            self->listener.Reset();
            self->devices.Reset();
        });
    }
};

class FormatsOfWindows : public DeviceFormats {
public:
    std::shared_ptr<void> Watch(const std::wstring& id, std::function<void(const DeviceSettings&)> changed) override {
        const auto watch = std::make_shared<SettingsWatch>(id);
        watch->changed = std::move(changed);
        watch->Read();
        return std::shared_ptr<void>(watch.get(), [watch](void*) { watch->End(); });
    }
    std::vector<SampleFormat> Offered(const std::wstring& id) override { return OfferedFormats(id); }
    bool SetFormat(const std::wstring& id, const SampleFormat& format, DeviceSettings* now) override { return SetDeviceFormat(id, format, now); }
    bool SetExclusive(const std::wstring& id, bool allowed, DeviceSettings* now) override { return SetExclusiveUse(id, allowed, now); }
    void Run(std::function<void()> work) override { RunInBackground(std::move(work)); }
};

}  // namespace

std::shared_ptr<DeviceFormats> WindowsFormats() {
    return std::make_shared<FormatsOfWindows>();
}

}  // namespace soundhud::audio
