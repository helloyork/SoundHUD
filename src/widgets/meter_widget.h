// Level meter: how loud the left and the right channel of a sound are.
#pragma once

#include <memory>

#include "widgets/meter_view.h"
#include "widgets/sound_widget.h"

namespace soundhud::widgets {

// It has no settings but those in sound_settings.h.
std::unique_ptr<WidgetType> MakeMeter(std::shared_ptr<audio::Sessions> sessions, Hearing hearing = Hearing::Real(2));

}  // namespace soundhud::widgets
