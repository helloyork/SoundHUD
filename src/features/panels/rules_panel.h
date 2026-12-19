// The panel Rules (`rules`): what SoundHUD does by itself, one line for each thing, with its switch and, for those that have
// one, its value. See rules/rules.h. The last line has no switch: it opens the list of the apps that send notifications,
// with one for each.
#pragma once

#include <functional>
#include <memory>

#include "audio/master_volume.h"
#include "overlay/panel.h"
#include "rules/rules.h"

namespace soundhud {

// `find` is where the current output device comes from, whose limit the panel shows.
std::unique_ptr<Panel> MakeRulesPanel(Services& services, std::shared_ptr<rules::Rules> rules,
                                      std::function<audio::VolumeEndpoint()> find = audio::DefaultVolumeEndpoint);

}  // namespace soundhud
