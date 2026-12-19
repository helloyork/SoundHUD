#include "audio/policy_config.h"

#include <wrl/client.h>

#include "core/reach.h"

namespace soundhud::audio {

namespace {

// CPolicyConfigClient, in AudioSes.dll: the object Windows' own sound settings set defaults through.
// Neither the class nor the interface is in any SDK header. The layout below is the one that has been
// passed around since Windows 7; EarTrumpet (IPolicyConfigWin7 in its sources) and SoundSwitch switch
// devices with it on Windows 10 and 11. Some builds of Windows 10 from 2015 and 2016 are said to have
// answered to other IIDs; they are older than anything SoundHUD runs on, and fail here like any Windows
// without the interface.
constexpr CLSID kPolicyConfigClient = {0x870af99c, 0x171d, 0x4f9e, {0xaf, 0x0d, 0xe6, 0x3d, 0xf4, 0x0c, 0x2b, 0xc9}};

// Only the methods with parameters are ever called. The others are here to put them in their places in
// the table; their parameters are left out, because nothing may call them through this declaration.
struct __declspec(uuid("f8679f50-850a-41cf-9c72-430f290290c8")) __declspec(novtable) IPolicyConfig : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetMixFormat() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetDeviceFormat() = 0;
    virtual HRESULT STDMETHODCALLTYPE ResetDeviceFormat() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDeviceFormat(PCWSTR deviceId, WAVEFORMATEX* device, WAVEFORMATEX* mix) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetProcessingPeriod() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetProcessingPeriod() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetShareMode() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetShareMode() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPropertyValue() = 0;
    // `effects`: in the store of the device's effects instead of its properties.
    virtual HRESULT STDMETHODCALLTYPE SetPropertyValue(PCWSTR deviceId, BOOL effects, const PROPERTYKEY& key, PROPVARIANT* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDefaultEndpoint(PCWSTR deviceId, ERole role) = 0;
};

// A Windows that kept the IID and changed what is behind it would break COM's own rules, but nobody
// promised anything about this one. If the call runs into memory that is not there, that is a failure
// to change something and not the end of SoundHUD. Apart from its caller because a function with __try
// cannot hold objects that need destroying.
template <typename F>
HRESULT Guarded(const F& call) {
    __try {
        return call();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return HRESULT_FROM_WIN32(ERROR_INVALID_FUNCTION);
    }
}

template <typename F>
HRESULT WithPolicy(const F& call) {
    Microsoft::WRL::ComPtr<IPolicyConfig> policy;
    const HRESULT hr = CoCreateInstance(kPolicyConfigClient, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&policy));
    if (FAILED(hr)) return hr;  // this Windows has no such class, or the class no such interface
    return Guarded([&] { return call(policy.Get()); });
}

HRESULT SetDefault(const std::wstring& deviceId, ERole role, const std::function<HRESULT(PCWSTR, ERole)>& call) {
    if (call) return call(deviceId.c_str(), role);
    return WithPolicy([&](IPolicyConfig* policy) { return policy->SetDefaultEndpoint(deviceId.c_str(), role); });
}

}  // namespace

HRESULT SetDefaultEndpoint(const std::wstring& deviceId, ERole role, const std::function<HRESULT(PCWSTR, ERole)>& call) {
    return MayChangeOutput(L"the default output device") ? SetDefault(deviceId, role, call) : E_ACCESSDENIED;
}

HRESULT SetDefaultRecordingEndpoint(const std::wstring& deviceId, ERole role, const std::function<HRESULT(PCWSTR, ERole)>& call) {
    return MayChangeDefaultMicrophone() ? SetDefault(deviceId, role, call) : E_ACCESSDENIED;
}

HRESULT SetEndpointFormat(const std::wstring& deviceId, const WAVEFORMATEXTENSIBLE& device, const WAVEFORMATEXTENSIBLE& mix,
                          const std::function<HRESULT(PCWSTR)>& call) {
    if (!MayChangeOutput(L"the format of an output device")) return E_ACCESSDENIED;
    if (call) return call(deviceId.c_str());
    // Copies: the table does not say that they are left as they are.
    WAVEFORMATEXTENSIBLE its = device, mixed = mix;
    return WithPolicy([&](IPolicyConfig* policy) { return policy->SetDeviceFormat(deviceId.c_str(), &its.Format, &mixed.Format); });
}

HRESULT SetEndpointProperty(const std::wstring& deviceId, const PROPERTYKEY& key, DWORD value,
                            const std::function<HRESULT(PCWSTR, DWORD)>& call) {
    if (!MayChangeOutput(L"the settings of an output device")) return E_ACCESSDENIED;
    if (call) return call(deviceId.c_str(), value);
    PROPVARIANT number{};
    number.vt = VT_UI4;
    number.ulVal = value;
    return WithPolicy([&](IPolicyConfig* policy) { return policy->SetPropertyValue(deviceId.c_str(), FALSE, key, &number); });
}

}  // namespace soundhud::audio
