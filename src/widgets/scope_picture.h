// Paints a Scope: one line.
//
// Pure: memory in, memory out.
#pragma once

#include <vector>

#include "ui/pixels.h"
#include "widgets/scope.h"
#include "widgets/strips.h"

namespace soundhud::widgets {

struct ScopeLook {
    float lineWidth = 2;  // DIPs
    Shade ink;            // a gradient goes from the middle to the top and to the bottom, or across
    float seam = 0.4f;    // as of a waveform
};

class ScopePicture {
public:
    // Allocates nothing once it has painted at this size.
    void Paint(const Scope& scope, const ScopeLook& look, float scale, ui::Pixels& out);

private:
    Strips strips_;
    std::vector<float> high_, low_;  // how far up and down the curve goes within each place across the picture
};

}  // namespace soundhud::widgets
