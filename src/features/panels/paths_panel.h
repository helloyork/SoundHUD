// The panel Audio paths (`paths`): which app plays on which device, drawn as lines from the one to the other, and below it
// which app records from which. A click on an app opens the list of the output devices it can have, the one of App volume.
//
// A Bluetooth headset that is in the format of a call says so, and so does its microphone, with the app that has it open. Below
// the picture there is then the one button that helps: another microphone as the default one. See audio/bluetooth.h.
//
// Nothing is held while the panel cannot be seen. With a view, Windows tells what changes; nothing in it polls, and no
// device is opened.
#pragma once

#include <memory>

#include "audio/app_routes.h"
#include "audio/bluetooth.h"
#include "audio/recorders.h"
#include "audio/sessions.h"
#include "features/microphone.h"
#include "features/output.h"
#include "overlay/panel.h"

namespace soundhud {

// What it watches and changes, so that a test can make it up.
struct PathsParts {
    std::shared_ptr<audio::Sessions> sessions;
    std::shared_ptr<audio::Recorders> recorders;
    std::shared_ptr<Outputs> outputs;
    std::shared_ptr<Inputs> inputs;
    std::shared_ptr<audio::AppRoutes> routes;
    std::shared_ptr<audio::Headsets> headsets;
};
std::unique_ptr<Panel> MakePathsPanel(Services& services, PathsParts parts);

}  // namespace soundhud
