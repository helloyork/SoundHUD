#include "widgets/mixture.h"

#include <algorithm>
#include <cmath>

#include "ui/oklab.h"

namespace soundhud::widgets {

namespace {

constexpr float kRed = 29.23f;       // degrees, of the red of the screen
constexpr float kPleasant = 0.6f;    // the shade of what had no colour: a little lighter than the strongest
constexpr float kNoColour = 0.012f;  // chroma
constexpr float kEnd = 0.002f;       // of the strip of the shades, where it is black and white and nothing close to them

float Degrees(float hue) { return kRed + 360 * hue; }

// How light a hue is where the screen has the most of it: yellow very, blue hardly.
float Strongest(float degrees) {
    float least = 0.2f, most = 1;
    for (int i = 0; i < 24; ++i) {
        const float third = (most - least) / 3;
        if (ui::MostChroma(least + third, degrees) < ui::MostChroma(most - third, degrees)) least += third;
        else most -= third;
    }
    return (least + most) / 2;
}

}  // namespace

ui::Color ColorOf(const Mixture& m) {
    if (m.shade < kEnd) return ui::Black(1);
    if (m.shade > 1 - kEnd) return ui::White(1);
    const float degrees = Degrees(m.hue), strongest = Strongest(degrees);
    const float l = m.shade < Mixture::kVivid ? strongest * m.shade / Mixture::kVivid
                                              : strongest + (1 - strongest) * (m.shade - Mixture::kVivid) / (1 - Mixture::kVivid);
    return ui::FromLab(ui::ToLab(ui::LCh{l, m.strength * ui::MostChroma(l, degrees), degrees}));
}

// Neither yellow is as light here as it can be nor blue as dark: beside each other those are stripes, and no even row.
ui::Color HueOf(float hue) {
    constexpr float kLight = 0.76f, kOwn = 0.4f, kMost = 0.17f, kPart = 0.9f;
    const float degrees = Degrees(hue), l = kLight + (Strongest(degrees) - kLight) * kOwn;
    return ui::FromLab(ui::ToLab(ui::LCh{l, std::min(kMost, kPart * ui::MostChroma(l, degrees)), degrees}));
}

Mixture MixtureOf(const ui::Color& color, float hue) {
    const ui::LCh lch = ui::ToLCh(ui::ToLab(color));
    const bool coloured = lch.c > kNoColour;
    Mixture m{.hue = hue};
    if (coloured) {
        m.hue = (lch.h - kRed) / 360;
        m.hue -= std::floor(m.hue);
        if (m.hue > 0.9995f) m.hue = 0;  // the red at the beginning, and not the one at the end
    }
    const float degrees = Degrees(m.hue), strongest = Strongest(degrees), l = std::clamp(lch.l, 0.0f, 1.0f);
    m.shade = l < strongest ? l / strongest * Mixture::kVivid : Mixture::kVivid + (l - strongest) / (1 - strongest) * (1 - Mixture::kVivid);
    // Black and white have as much colour as there can be of it there: none. They are followed by strong ones.
    if (m.shade > kEnd && m.shade < 1 - kEnd) m.strength = coloured ? std::min(1.0f, lch.c / std::max(kNoColour, ui::MostChroma(l, degrees))) : 0;
    return m;
}

Mixture WithHue(Mixture m, float hue) {
    m.hue = hue;
    if (m.strength < 0.15f) m.strength = 1;
    if (m.shade < 0.04f || m.shade > 0.98f) m.shade = kPleasant;
    return m;
}

}  // namespace soundhud::widgets
