// Microphone: whether others can hear me, as a sign that is understood without looking at it. It is lit while they can: a
// disc in the accent colour, with a ring round it while the key for push to talk is held. While they cannot it is dark: with
// the microphone in the colour of what is silenced while it is muted, and in grey while it waits for the key. The accent may
// be a red as well, so colour alone would not do. Beside it, where there is room, the programs that record.
//
// It never opens the microphone itself.
#pragma once

#include <memory>

#include "audio/recorders.h"
#include "features/microphone.h"
#include "widgets/widget.h"

namespace soundhud::widgets {

// How many icons of programs go beside the disc.
int IconsBeside(ui::Size room);

std::unique_ptr<WidgetType> MakeMicrophone(std::shared_ptr<soundhud::Microphone> microphone,
                                           std::shared_ptr<audio::Recorders> recorders = std::make_shared<audio::Recorders>());

}  // namespace soundhud::widgets
