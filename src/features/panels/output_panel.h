// The panel Output devices (`output`): a tile for each playback device, the default one filled. A click makes another one the
// default; a button in the tile's corner says whether the sector goes through it (output.skip, see features/output.h).
// Below them, for the default one: its format, and whether an app may have it for itself (device_line.h).
//
// Nothing is held while the panel cannot be seen. With a view, it watches the devices; nothing in it polls.
#pragma once

#include <memory>

#include "audio/device_format.h"
#include "features/output.h"
#include "overlay/panel.h"

namespace soundhud {

std::unique_ptr<Panel> MakeOutputPanel(Services& services, std::shared_ptr<Outputs> outputs,
                                       std::shared_ptr<audio::DeviceFormats> formats);

}  // namespace soundhud
