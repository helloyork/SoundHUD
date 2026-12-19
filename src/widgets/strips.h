// Paints shapes that are a few vertical stretches in each column of pixels: waveforms, bars, curves.
//
// It works out the pixels itself instead of having Direct2D draw a path. That is little work, and the edges come out
// exactly as soft as they have to be for a shape that moves by parts of a pixel from one picture to the next.
//
// Pure: memory in, memory out.
#pragma once

#include <vector>

#include "ui/pixels.h"
#include "widgets/sound_settings.h"

namespace soundhud::widgets {

inline constexpr float kSeamWidth = 1.25f;  // DIPs

class Strips {
public:
    // Each column of pixels is looked at in so many places.
    static constexpr int kAcross = 4;

    struct Stretch {
        float from = 0, to = 0;  // pixels from the top
    };
    // What is covered at each of those places, in the shape's own colour, in a paler one, and by the dark seam round it.
    // What is in them after Begin is of the last picture. Whoever uses `pale` or `seam` says so in the look.
    std::vector<Stretch> solid, pale, seam;

    struct Look {
        Shade shade;
        // The gradient begins at this height and ends `room` pixels above it, and below it as well.
        float base = 0, room = 1;
        float pale = 0;        // how strong the paler colour is; 0: there is none
        float seam = 0;        // and the seam
        bool reflect = false;  // the stretches are the upper half of a picture that is the same below its middle
        float fadeOut = 0, fadeIn = 0;  // pixels in which it begins at the left and ends at the right; 0: at once
    };

    void Begin(int width, int height);
    // Allocates nothing once it has painted at this size.
    void Fill(const Look& look, ui::Pixels& out);

    // What a round pen of this radius covers when it is drawn along a curve that goes, at each place, from `high` to `low`.
    static void Widen(const std::vector<float>& high, const std::vector<float>& low, float radius, std::vector<Stretch>* out);

private:
    std::vector<float> solidIn_, paleIn_, seamIn_;  // how much of each pixel of one column is covered
    std::vector<ui::Color> rows_;                   // the colour of each row
};

}  // namespace soundhud::widgets
