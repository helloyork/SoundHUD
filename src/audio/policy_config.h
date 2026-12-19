// Making a device the default one, and changing what it is set to. Windows has no documented way to do this; what it
// uses itself is in policy_config.cpp and nowhere else. devices.h and device_format.h are what to call.
#pragma once

#include <windows.h>
#include <mmdeviceapi.h>
#include <mmreg.h>

#include <functional>
#include <string>

namespace soundhud::audio {

// Makes the device the default for one role. Blocks; the calling thread must have COM initialised.
// A failure code means that this Windows has no such interface or that it refused. Success only means
// that the call was accepted: read the default back to know (SetDefaultOutput in devices.h does).
// A SoundHUD that runs for a check is refused here (core/reach.h), with E_ACCESSDENIED. `call` is for tests, in place
// of Windows' own.
HRESULT SetDefaultEndpoint(const std::wstring& deviceId, ERole role, const std::function<HRESULT(PCWSTR, ERole)>& call = {});
// The same for a recording device. Windows tells by the id which of the two a device is, and takes the id of an output
// here as well: SetDefaultInput in devices.h looks first.
HRESULT SetDefaultRecordingEndpoint(const std::wstring& deviceId, ERole role, const std::function<HRESULT(PCWSTR, ERole)>& call = {});

// Sets the format of a device: what it gets from Windows, and what Windows mixes in, which is floating point at the same
// rate with the same channels. Whatever plays on the device is interrupted. The same goes for this one as for the above.
HRESULT SetEndpointFormat(const std::wstring& deviceId, const WAVEFORMATEXTENSIBLE& device, const WAVEFORMATEXTENSIBLE& mix,
                          const std::function<HRESULT(PCWSTR)>& call = {});
// Sets a property of a device to a number, as Windows' own dialogs do: without administrator rights, which
// IMMDevice::OpenPropertyStore wants for this.
HRESULT SetEndpointProperty(const std::wstring& deviceId, const PROPERTYKEY& key, DWORD value,
                            const std::function<HRESULT(PCWSTR, DWORD)>& call = {});

}  // namespace soundhud::audio
