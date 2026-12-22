// Paints shapes that are a few vertical stretches in each column of pixels: waveforms, bars, curves.
//
// It works out the pixels itself instead of having Direct2D draw a path. That is little work, and the edges come out
// exactly as soft as they have to be for a shape that moves by parts of a pixel from one picture to the next.
//
// Pure: memory in, memory out.
#pragma once

#include <optional>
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
    // The same for what only some shapes have, and whoever sets them says so in the look as well: a seam round what is paler,
    // which fades out with it, and something small apart from the shape, in a colour of its own, with its seam.
    std::vector<Stretch> paleSeam, mark, markSeam;

    struct Look {
        Shade shade;
        // The gradient begins at this height and ends `room` pixels above it, and below it as well. One that goes across goes from
        // the left edge to the right one, or where the picture fades out there, from where half of it can be seen.
        float base = 0, room = 1;
        float pale = 0;        // how strong the paler colour is; 0: there is none
        float seam = 0;        // and the seam
        bool reflect = false;  // the stretches are the upper half of a picture that is the same below its middle
        float fadeOut = 0, fadeIn = 0;  // pixels in which it begins at the left and ends at the right; 0: at once
        // The paler colour is that strong at the first of these heights and fades out on the way to the second; the same
        // everywhere where they are equal.
        float paleFrom = 0, paleTo = 0;
        float paleSeam = 0;  // how strong its seam is there, in parts of the other one
        std::optional<Shade> marks;  // the colour of what is in `mark`; none: nothing is. Two of them go across
        float glow = 0;  // how strong the light is right beside the shape; Shine has said how far it goes
    };

    void Begin(int width, int height);
    // Allocates nothing once it has painted at this size.
    void Fill(const Look& look, ui::Pixels& out);

    // What a round pen of this radius covers when it is drawn along a curve that goes, at each place, from `high` to `low`.
    static void Widen(const std::vector<float>& high, const std::vector<float>& low, float radius, std::vector<Stretch>* out);
    // Lets the line that is in `solid` shine, once that is complete: the light gets weaker with the distance to it, and is
    // gone after so many pixels.
    void Shine(float reach);

private:
    static float Along(int x, const Look& look, int width);  // how far a gradient that goes across has come there
    void FillPlainly(const Look& look, ui::Pixels& out);
    void FillRichly(const Look& look, ui::Pixels& out);
    void Light(int x, const Look& look, int rows);
    void Paint(const ui::Color& color, int first, int last);

    std::vector<float> solidIn_, paleIn_, seamIn_;  // how much of each pixel of one column is covered
    std::vector<ui::Color> rows_, columns_;         // the colour of each row, or of each column where the gradient goes across

    // Of FillRichly: the same for the rest, and what each row is multiplied with, number by number so that the compiler takes
    // several rows at once.
    std::vector<float> paleSeamIn_, markIn_, markSeamIn_, glowIn_;
    std::vector<float> red_, green_, blue_, alpha_, faded_, lit_;
    std::vector<uint32_t> column_;
    // How far the light has come after each of kSteps steps, above the line and below it, at each column of pixels.
    static constexpr int kSteps = 8;
    std::vector<float> above_, below_;
    float reach_ = 1;
    int width_ = 0, height_ = 0;
};

}  // namespace soundhud::widgets
