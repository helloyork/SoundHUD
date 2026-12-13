// What App volume shows and offers about the output device of an app: which one an app with several processes has, what its
// button looks like, and the list it opens. It decides and words, and does nothing.
#pragma once

#include <string>
#include <vector>

#include "audio/app_routes.h"
#include "ui/controls.h"

namespace mixbar {

struct AppDevice {
    bool known = false;   // Windows keeps a device for it: there is something to show and to choose
    std::wstring id;      // the one it has of its own; empty while it follows the default
    bool mixed = false;   // and some of its processes have another: whichever is chosen is for all of them

    bool operator==(const AppDevice&) const = default;
};
// An app can consist of several programs, each with a device of its own in Windows. `pids` are those with a session, the
// ones that play first. The first that has a device of its own is the one that counts.
AppDevice DeviceOf(const std::vector<DWORD>& pids, const audio::Routes& routes);

struct DeviceFace {
    enum class State {
        Default,  // it goes where everything goes
        Own,      // a device of its own
        Away,     // which is not there at the moment, and Windows uses the default
    } state = State::Default;
    wchar_t glyph = 0;
    std::wstring tip;
};
// `devices`: those that are there. `named`: others that apps have, as far as Windows still knows them.
DeviceFace FaceOf(const AppDevice& device, const audio::OutputList& devices, const audio::OutputList& named);

struct DeviceMenu {
    std::vector<ui::Choice> choices;
    std::vector<std::wstring> ids;  // for each of them; the first is the default, and empty
    int selected = -1;
};
// The default, the devices in their order, and last the one the app has if that is not there.
DeviceMenu MenuOf(const AppDevice& device, const audio::OutputList& devices, const audio::OutputList& named);

}  // namespace mixbar
