// Countdown: how long the output device stays muted and how long it is to the end of the sleep timer, to be read at a
// glance and from across the room. Nothing runs, nothing to see: it fades away, and is there again with the next timer.
#pragma once

#include <memory>
#include <vector>

#include "features/timers.h"
#include "widgets/widget.h"

namespace soundhud::widgets {

// Where each of some things goes, all of them as high as one another. `height` is how high in DIPs.
struct Placing {
    float height = 0;
    std::vector<ui::Point> at;  // the top left corner of each
};
// Beside each other or one below the other, whichever makes them larger, in the middle of the room. `widths` in heights.
Placing PlaceIn(ui::Size room, const std::vector<float>& widths);

std::unique_ptr<WidgetType> MakeCountdown(std::shared_ptr<Timers> timers);

}  // namespace soundhud::widgets
