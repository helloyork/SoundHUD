// Waveform: what the computer plays, one program, or the microphone, as a strip of sound that moves past.
#pragma once

#include <memory>

#include "widgets/sound_widget.h"

namespace soundhud::widgets {

std::unique_ptr<WidgetType> MakeWaveform(std::shared_ptr<audio::Sessions> sessions, Hearing hearing = Hearing::Real(2));

}  // namespace soundhud::widgets
