// Colours of every kind, covers made of them, and how well something is seen on them: for the tests of what is made of colours.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

#include "ui/backdrop.h"
#include "ui/oklab.h"
#include "ui/theme.h"

namespace soundhud {

// All round the circle of hues, pale and strong, dark and light; and those that people really have: a yellow, what is nearly
// white, black, navy.
inline std::vector<ui::Color> EveryColour() {
    using ui::Rgb;
    std::vector<ui::Color> all{Rgb(0xF7E600), Rgb(0xFFFF00), Rgb(0xFFFFFF), Rgb(0xF4F2FA), Rgb(0xFFFDE8), Rgb(0x000000), Rgb(0x00003C), Rgb(0x101820),
                               Rgb(0x808080), Rgb(0x0078D4), Rgb(0xFFB84D), Rgb(0x5BD68A), Rgb(0xB38CFF), Rgb(0x0000FF), Rgb(0x00FF00), Rgb(0xFF0000)};
    for (float light = 0.2f; light < 1; light += 0.15f)
        for (const float strong : {0.03f, 0.1f, 0.25f})
            for (float hue = 0; hue < 360; hue += 24) all.push_back(FromLab(ToLab(ui::LCh{light, strong, hue})));
    return all;
}

// `ink` painted over `ground`, as the screen shows it, and how much it differs from that.
inline ui::Color On(const ui::Color& ink, const ui::Color& ground) { return Mix(ground, ink.Alpha(1), ink.a).Alpha(1); }
inline float ContrastOn(const ui::Color& ink, const ui::Color& ground) { return ui::Contrast(On(ink, ground), ground); }

inline uint32_t Packed(const ui::Color& c) {
    const auto byte = [](float v) { return static_cast<uint32_t>(std::lround(v * 255)); };
    return 0xFF000000u | byte(c.r) << 16 | byte(c.g) << 8 | byte(c.b);
}

inline ui::Pixels Painted(const ui::Tones& tones, int width = 180, int height = 60, float radius = 0, float line = 0) {
    ui::Pixels out{width, height, std::vector<uint32_t>(static_cast<size_t>(width) * height, 0x12345678)};
    PaintBackdrop(tones, radius, line, out);
    return out;
}

// A cover of stripes, each as wide as it says.
inline ui::Pixels Striped(const std::vector<std::pair<ui::Color, int>>& stripes) {
    ui::Pixels out;
    out.height = 24;
    for (const auto& [color, width] : stripes) out.width += width;
    out.data.reserve(static_cast<size_t>(out.width) * out.height);
    for (int y = 0; y < out.height; ++y)
        for (const auto& [color, width] : stripes)
            for (int x = 0; x < width; ++x) out.data.push_back(Packed(color));
    return out;
}

}  // namespace soundhud
