// The list of features. Each has a Register function in its own file that adds its actions and its
// panel; what they share between them, they share through objects created here.
#pragma once

#include <memory>

#include "audio/sessions.h"
#include "features/feature.h"
#include "features/sectors.h"
#include "overlay/panel.h"

namespace soundhud {

// `sectors`: what is on the wheel, for the panel that arranges it.
void RegisterFeatures(Services& services, Actions& actions, Panels& panels, const std::shared_ptr<audio::Sessions>& sessions,
                      const std::shared_ptr<Sectors>& sectors);

}  // namespace soundhud
