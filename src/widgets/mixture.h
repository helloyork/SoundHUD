// A colour as two strips say it: which hue it has, and how light it is. For mixing one's own.
//
// Pure, and in the space in which equal steps look equal (ui/oklab.h).
#pragma once

#include "ui/theme.h"

namespace soundhud::widgets {

struct Mixture {
    static constexpr float kVivid = 0.5f;

    float hue = 0;         // from red, 0, by way of yellow, green, blue and violet to red again, 1
    float shade = kVivid;  // from black, 0, by way of the hue at its strongest to white, 1
    // Of the most colour that the screen has there: 1, but for a colour that was not mixed here. It stays what it is, so that
    // a soft colour is followed by soft ones, and none jumps when its strip is touched.
    float strength = 1;
};

ui::Color ColorOf(const Mixture& mixture);
// What a hue looks like on the strip of all of them.
ui::Color HueOf(float hue);
// That of a colour, which ColorOf gives back. `hue` is for one that has none itself.
Mixture MixtureOf(const ui::Color& color, float hue);
// Another hue, and one that can be seen: white, black and greys get some colour.
Mixture WithHue(Mixture mixture, float hue);

}  // namespace soundhud::widgets
