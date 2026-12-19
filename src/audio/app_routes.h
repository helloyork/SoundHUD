// An output device of its own for an app, which it keeps whatever the default is: what Windows sets under Settings >
// System > Sound > Volume mixer. Windows has kept one per app since version 1803 and documents no way to it; the
// interface behind it is in app_routes.cpp and nowhere else.
//
// Windows remembers the device by the executable (for a package, by its app id) in the user's registry. So all processes
// of it have the same one, those that run and those that will. But it is asked and told about processes, and it
// answers only for those that have used sound.
//
// Seen on 26200: a new process starts on that device. On 19045 it depends on the program: one that plays with the MediaPlayer
// of WinRT or of WPF does, one that opens the default device itself starts on the default one, also when Windows' own
// Settings chose the device. A process that plays already goes over if it follows changes of the device, on both.
#pragma once

#include <windows.h>
#include <mmdeviceapi.h>

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "audio/devices.h"

namespace soundhud::audio {

// The device of its own that a process has, by OutputDevice::id; empty while it follows the default. A process that
// Windows has no answer for is not in it.
using Routes = std::map<DWORD, std::wstring>;

struct RoutesNow {
    bool possible = true;  // false: this Windows has no such interface, or one that does not work
    Routes routes;
    OutputList named;  // the devices that occur in it, also those that are unplugged or disabled
};

// An interface, so that what is shown and decided can be tested with made-up ones. UI thread only, answers there, and
// nothing waits.
class AppRoutes {
public:
    virtual ~AppRoutes() = default;
    virtual void Read(std::vector<DWORD> pids, std::function<void(const RoutesNow&)> done) = 0;
    // Gives each of these processes the device, or with an empty id none, so that it follows the default. `done` gets
    // what Windows says of them afterwards, and whether that is what was asked for: at least one has taken it, and
    // none that Windows knows has another. What is asked for first is done first.
    virtual void Set(std::vector<DWORD> pids, std::wstring device, std::function<void(bool ok, const RoutesNow&)> done) = 0;
};
std::shared_ptr<AppRoutes> WindowsRoutes();

// ---- what it is made of, for tests and tools

// The interface has a name of its own for a device: the id with the path of the device interface round it. Empty for
// empty, and for a name that is none.
std::wstring RouteNameOf(const std::wstring& deviceId);
std::wstring DeviceIdOf(const std::wstring& routeName);

// Both block for some milliseconds; COM must be initialised.
RoutesNow ReadRoutes(const std::vector<DWORD>& pids);
bool SetRoutes(const std::vector<DWORD>& pids, const std::wstring& device);

// How every change gets to Windows: for the roles that its own mixer sets, console and multimedia. `path` is the
// executable of the process. A SoundHUD that runs for a check is refused every program but its own (core/reach.h). `call`
// is for tests, in place of Windows'.
HRESULT SetRoute(DWORD pid, const std::wstring& path, const std::wstring& device,
                 const std::function<HRESULT(DWORD, ERole, const std::wstring& name)>& call = {});

}  // namespace soundhud::audio
