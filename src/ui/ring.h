// A ring that empties with the time that is left, as the hand of a clock would wipe it: from the top, clockwise.
#pragma once

#include "ui/canvas.h"

namespace soundhud::ui {

// `radius` to the middle of the line, which is `width` wide and has round ends. `left` is how much of it there still is,
// from 0 to 1.
void PaintRing(Canvas& canvas, Point center, float radius, float width, float left, Color color);

}  // namespace soundhud::ui
