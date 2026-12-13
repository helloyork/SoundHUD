// Making a device the default one. Windows has no documented way to do this; what it uses itself is
// in policy_config.cpp and nowhere else.
#pragma once

#include <windows.h>
#include <mmdeviceapi.h>

#include <functional>
#include <string>

namespace mixbar::audio {

// Makes the device the default for one role. Blocks; the calling thread must have COM initialised.
// A failure code means that this Windows has no such interface or that it refused. Success only means
// that the call was accepted: read the default back to know (SetDefaultOutput in devices.h does).
// A Mixbar that runs for a check is refused here (core/reach.h), with E_ACCESSDENIED. `call` is for tests, in place
// of Windows' own.
HRESULT SetDefaultEndpoint(const std::wstring& deviceId, ERole role, const std::function<HRESULT(PCWSTR, ERole)>& call = {});
// The same for a recording device. Windows tells by the id which of the two a device is, and takes the id of an output
// here as well: SetDefaultInput in devices.h looks first.
HRESULT SetDefaultRecordingEndpoint(const std::wstring& deviceId, ERole role, const std::function<HRESULT(PCWSTR, ERole)>& call = {});

}  // namespace mixbar::audio
