// Scenes: a tile for each, the one that is on filled, and a place for the next one. Behind the pencil on the title bar is
// what a scene has, and what can be done with it. See features/scenes.h.
#pragma once

#include <memory>

#include "features/scenes.h"
#include "overlay/panel.h"

namespace soundhud {

std::unique_ptr<Panel> MakeScenesPanel(Services& services, std::shared_ptr<Scenes> scenes);

}  // namespace soundhud
