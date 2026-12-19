// Timers: the output device muted for a while on the left, the sleep timer on the right. See features/timers.h.
#pragma once

#include <memory>

#include "features/timers.h"
#include "overlay/panel.h"

namespace soundhud {

std::unique_ptr<Panel> MakeTimersPanel(Services& services, std::shared_ptr<Timers> timers);

}  // namespace soundhud
