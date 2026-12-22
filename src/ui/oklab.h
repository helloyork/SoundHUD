// Colours as the eye sees them: OKLab (https://bottosson.github.io/posts/oklab/), where the same step in lightness looks like
// the same step in every colour, and its other form, in which a colour is how strong it is and in which direction.
#pragma once

#include <algorithm>

#include "ui/theme.h"

namespace soundhud::ui {

struct Lab {
    float l = 0, a = 0, b = 0;  // from black, 0, to white, 1; and the colour
    bool operator==(const Lab&) const = default;
};
struct LCh {
    float l = 0, c = 0, h = 0;  // the hue in degrees: 29 red, 70 orange, 110 yellow, 142 green, 195 cyan, 264 blue, 328 magenta
};

float Linear(float encoded);  // of one channel of sRGB
Lab ToLab(Color c);
// With less colour where the screen has not as much of it at this lightness. Any grey can be shown.
Color FromLab(const Lab& lab, float alpha = 1);
LCh ToLCh(const Lab& lab);
Lab ToLab(const LCh& lch);
// The most colour, as in LCh::c, that the screen has at this lightness in this hue.
float MostChroma(float l, float hue);

constexpr Lab Mix(const Lab& x, const Lab& y, float t) { return {x.l + (y.l - x.l) * t, x.a + (y.a - x.a) * t, x.b + (y.b - x.b) * t}; }
constexpr float SmoothStep(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

// The hue in which a dark shade of a colour still looks like that colour: a yellow that is only made darker turns to olive, so
// it goes towards orange. All others stay.
float WarmWhenDark(float hue);

}  // namespace soundhud::ui
