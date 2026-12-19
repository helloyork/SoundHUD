#include "audio/bluetooth.h"

#include <windows.h>

#include <audioclient.h>
#include <mmdeviceapi.h>
#include <propidl.h>
#include <propsys.h>
#include <wrl/client.h>
#include <wrl/implements.h>

#include <algorithm>
#include <atomic>
#include <map>
#include <mutex>

#include "audio/background.h"
#include "core/log.h"
#include "core/ui_thread.h"

namespace soundhud::audio {

using Microsoft::WRL::ComPtr;

// ---- the rules

bool IsCallFormat(const MixFormat& mix) {
    return mix.rate && (mix.rate <= 16000 || (mix.channels == 1 && mix.rate <= 32000));
}

namespace {

bool CanBeHeadset(const Contained& c) {
    return !c.container.empty() && _wcsicmp(c.device.bus.c_str(), L"USB") != 0 && c.device.form != DeviceForm::Display &&
           c.device.form != DeviceForm::Digital;
}

bool Has(const std::vector<std::wstring>& ids, const std::wstring& id) {
    return std::find(ids.begin(), ids.end(), id) != ids.end();
}

// Nobody speaks into these: they pass on what a program plays to them, and the others on a call would hear nothing.
bool IsVirtual(const Device& d) {
    return _wcsicmp(d.bus.c_str(), L"ROOT") == 0 || _wcsicmp(d.bus.c_str(), L"SWD") == 0;
}

// The microphone to use in place of the one of `headset`. See CallQuality::instead.
std::wstring Another(const Headset& headset, const HeadsetList& headsets, const InputList& inputs) {
    const auto current = std::find_if(inputs.begin(), inputs.end(), [](const InputDevice& d) { return d.IsDefault(); });
    if (current != inputs.end() && !Has(headset.inputs, current->id)) return current->roles == kAllRoles ? L"" : current->id;
    for (const InputDevice& d : inputs) {
        if (_wcsnicmp(d.bus.c_str(), L"BTH", 3) == 0 || d.form == DeviceForm::LineIn || d.form == DeviceForm::Digital || IsVirtual(d)) continue;
        if (std::none_of(headsets.begin(), headsets.end(), [&](const Headset& h) { return Has(h.inputs, d.id); })) return d.id;
    }
    return {};
}

}  // namespace

HeadsetList HeadsetsAmong(const std::vector<Contained>& outputs, const std::vector<Contained>& inputs) {
    std::map<std::wstring, Headset> found;
    for (const Contained& c : inputs)
        if (CanBeHeadset(c)) found[c.container].inputs.push_back(c.device.id);
    for (const Contained& c : outputs)
        if (const auto it = found.find(c.container); it != found.end() && CanBeHeadset(c)) it->second.outputs.push_back({c.device.id, {}});
    HeadsetList headsets;
    for (auto& [container, headset] : found)
        if (!headset.outputs.empty()) headsets.push_back(std::move(headset));
    return headsets;
}

std::vector<CallQuality> CallQualityAmong(const HeadsetList& headsets, const InputList& inputs, const RecorderList& recorders,
                                          const std::vector<std::wstring>& playing) {
    std::vector<CallQuality> all;
    for (const Headset& h : headsets) {
        CallQuality call;
        for (const Recorder& r : recorders)
            for (const std::wstring& id : r.devices)
                if (Has(h.inputs, id) && !Has(call.holders, r.key)) {
                    if (call.holders.empty()) call.input = id;
                    call.holders.push_back(r.key);
                }
        if (call.holders.empty()) call.input = h.inputs.front();
        else call.instead = Another(h, headsets, inputs);
        for (const Headset::Output& o : h.outputs) {
            // The device that Windows 10 has for calls is in this format day and night. That concerns nobody until it is used.
            if (!IsCallFormat(o.mix) || (call.holders.empty() && !Has(playing, o.id))) continue;
            call.output = o.id;
            all.push_back(call);
        }
    }
    return all;
}

// ---- asking Windows

namespace {

constexpr PROPERTYKEY kContainer = {  // PKEY_Device_ContainerId
    {0x8c7ed206, 0x3f8a, 0x4827, {0xb3, 0xab, 0xae, 0x9e, 0x1f, 0xae, 0xfc, 0x6c}}, 2};
// The properties of the audio engine; number 0 is the format of the device.
constexpr GUID kEngine = {0xf19f064d, 0x082c, 0x4e27, {0xbc, 0x73, 0x68, 0x82, 0xa1, 0xbb, 0x8e, 0x4c}};
// Where everything is that is built into the computer, and every virtual device.
constexpr GUID kComputer = {0, 0, 0, {0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff}};

ComPtr<IMMDeviceEnumerator> Enumerator() {
    ComPtr<IMMDeviceEnumerator> devices;
    CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&devices));
    return devices;
}

std::wstring ContainerOf(IMMDeviceEnumerator* devices, const std::wstring& id) {
    ComPtr<IMMDevice> device;
    ComPtr<IPropertyStore> props;
    std::wstring name;
    if (FAILED(devices->GetDevice(id.c_str(), &device)) || FAILED(device->OpenPropertyStore(STGM_READ, &props))) return name;
    PROPVARIANT v;
    PropVariantInit(&v);
    if (SUCCEEDED(props->GetValue(kContainer, &v)) && v.vt == VT_CLSID && v.puuid && *v.puuid != GUID_NULL && *v.puuid != kComputer) {
        wchar_t text[40] = L"";
        if (StringFromGUID2(*v.puuid, text, ARRAYSIZE(text))) name = text;
    }
    PropVariantClear(&v);
    return name;
}

// Asks the audio engine, which needs no stream for the answer: the device stays asleep if it is.
MixFormat MixOf(IMMDeviceEnumerator* devices, const std::wstring& id) {
    ComPtr<IMMDevice> device;
    ComPtr<IAudioClient> client;
    WAVEFORMATEX* format = nullptr;
    MixFormat mix;
    if (SUCCEEDED(devices->GetDevice(id.c_str(), &device)) &&
        SUCCEEDED(device->Activate(__uuidof(IAudioClient), CLSCTX_INPROC_SERVER, nullptr, reinterpret_cast<void**>(client.GetAddressOf()))) &&
        SUCCEEDED(client->GetMixFormat(&format)) && format)
        mix = {format->nSamplesPerSec, format->nChannels};
    CoTaskMemFree(format);
    return mix;
}

std::vector<Contained> WithContainers(IMMDeviceEnumerator* devices, const DeviceList& list) {
    std::vector<Contained> all;
    for (const Device& d : list)
        if (_wcsicmp(d.bus.c_str(), L"USB") != 0) all.push_back({d, ContainerOf(devices, d.id)});
    return all;
}

}  // namespace

HeadsetList ListHeadsets() {
    const ComPtr<IMMDeviceEnumerator> devices = Enumerator();
    if (!devices) return {};
    const std::vector<Contained> inputs = WithContainers(devices.Get(), ListInputs());
    // On most computers that is all there is to look at.
    if (std::all_of(inputs.begin(), inputs.end(), [](const Contained& c) { return c.container.empty(); })) return {};
    HeadsetList headsets = HeadsetsAmong(WithContainers(devices.Get(), ListOutputs()), inputs);
    for (Headset& h : headsets)
        for (Headset::Output& o : h.outputs) o.mix = MixOf(devices.Get(), o.id);
    return headsets;
}

// ---- keeping up with them

namespace {

// Calls from a thread of the system's when a device has come or gone, or when the engine's properties of one have changed.
class Listener : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, IMMNotificationClient> {
public:
    explicit Listener(std::function<void()> changed) : changed_(std::move(changed)) {}

    STDMETHODIMP OnDeviceStateChanged(PCWSTR, DWORD) override { return Tell(); }
    STDMETHODIMP OnDeviceAdded(PCWSTR) override { return Tell(); }
    STDMETHODIMP OnDeviceRemoved(PCWSTR) override { return Tell(); }
    STDMETHODIMP OnDefaultDeviceChanged(EDataFlow, ERole, PCWSTR) override { return S_OK; }
    STDMETHODIMP OnPropertyValueChanged(PCWSTR, const PROPERTYKEY key) override { return key.fmtid == kEngine ? Tell() : S_OK; }

private:
    HRESULT Tell() {
        changed_();
        return S_OK;
    }
    const std::function<void()> changed_;
};

// Shared by the watch, its work in the background and what that has posted, so that each can end after the others.
struct Watching : std::enable_shared_from_this<Watching> {
    // UI thread only.
    std::function<void(const HeadsetList&)> changed;  // empty once nobody watches
    HeadsetList last;
    bool delivered = false;

    // Background. The lock keeps one reading after the other, so that what is posted last was also read last.
    std::mutex reading;
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<IMMNotificationClient> listener;
    std::atomic<bool> ended = false, queued = false;

    // From any thread. Windows calls several times for one change: one reading answers them all.
    void Read() {
        if (queued.exchange(true)) return;
        RunInBackground([self = shared_from_this()] {
            std::lock_guard<std::mutex> hold(self->reading);
            self->queued = false;
            if (self->ended) return;
            // Listen first and read afterwards, so that no change falls between the two.
            if (!self->devices) self->Listen();
            ui_thread::Post([self, list = ListHeadsets()] { self->Deliver(list); });
        });
    }
    void Listen() {
        devices = Enumerator();
        if (!devices) return;
        listener = Microsoft::WRL::Make<Listener>([weak = weak_from_this()] {
            if (const auto self = weak.lock()) self->Read();
        });
        if (FAILED(devices->RegisterEndpointNotificationCallback(listener.Get()))) listener.Reset();
    }
    void Deliver(const HeadsetList& list) {
        if (!changed || (delivered && list == last)) return;
        delivered = true;
        last = list;
        for (const Headset& h : list)
            for (const Headset::Output& o : h.outputs)
                Log(L"bluetooth: %ls and the microphone %ls are one headset; mixed at %u Hz, channels: %u, which is %ls", o.id.c_str(),
                    h.inputs.front().c_str(), o.mix.rate, o.mix.channels, IsCallFormat(o.mix) ? L"a call" : L"no call");
        const auto call = changed;  // the watch may end inside the call
        call(list);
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

class HeadsetsOfWindows : public Headsets {
public:
    std::shared_ptr<void> Watch(std::function<void(const HeadsetList&)> changed) override {
        const auto watching = std::make_shared<Watching>();
        watching->changed = std::move(changed);
        watching->Read();
        std::erase_if(all_, [](const auto& w) { return w.expired(); });
        all_.push_back(watching);
        return std::shared_ptr<void>(watching.get(), [watching](void*) { watching->End(); });
    }
    void LookAgain() override {
        for (const auto& weak : all_)
            if (const auto watching = weak.lock(); watching && watching->changed && !watching->last.empty()) watching->Read();
    }

private:
    std::vector<std::weak_ptr<Watching>> all_;
};

}  // namespace

std::shared_ptr<Headsets> WindowsHeadsets() {
    return std::make_shared<HeadsetsOfWindows>();
}

}  // namespace soundhud::audio
