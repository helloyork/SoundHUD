// The panel App volume (`volume`), a mixer: a fader for the device, and one for each program that has sound, with its
// volume, what is heard of it, mute, Solo, the output device it plays on, and the group of A/B that it is in. The switch
// between the two groups is in the title bar, as soon as there is one.
//
// Nothing is held while the panel cannot be seen. With a view, it is subscribed to the sessions, follows the devices and
// the default one's volume, and reads the meters some 30 times a second while a stream is running. Which device a program
// has is asked when the sessions change.
#pragma once

#include <functional>
#include <memory>

#include "audio/app_routes.h"
#include "audio/master_volume.h"
#include "audio/sessions.h"
#include "features/ab.h"
#include "features/output.h"
#include "features/solo.h"
#include "overlay/panel.h"

namespace soundhud {

// `find` is where the default device comes from; tests give their own.
std::unique_ptr<Panel> MakeVolumePanel(Services& services, std::shared_ptr<audio::Sessions> sessions,
                                       std::shared_ptr<SoloStatus> solo, std::shared_ptr<AbStatus> ab,
                                       std::shared_ptr<Outputs> outputs,
                                       std::shared_ptr<audio::AppRoutes> routes,
                                       std::function<audio::VolumeEndpoint()> find = audio::DefaultVolumeEndpoint);

}  // namespace soundhud
