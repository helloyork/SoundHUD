// Backgrounds that are made of colours: dark shades of those of the widget or of a cover, which go over into each other from the
// upper left to the lower right. So dark, whatever the colours are, that words in white and what is less important in
// Palette::second can be read on them.
//
// Pure: memory in, memory out.
#pragma once

#include <array>
#include <optional>

#include "ui/oklab.h"
#include "ui/pixels.h"
#include "widgets/inks.h"

namespace soundhud::widgets {

struct Tones {
    static constexpr int kStops = 5;
    std::array<ui::Lab, kStops> stops{};  // equally far apart
    ui::Lab edge;                         // the hairline round it
    bool operator==(const Tones&) const = default;
};
Tones Mix(const Tones& a, const Tones& b, float t);

Tones DarkTones();                    // theme::kBody everywhere: where another one begins or ends
Tones TintOf(const Shade& shade);     // of its first colour
Tones GradientOf(const Shade& shade);  // of both; a single colour goes over into one that is close to it
// The two or three colours that a cover is made of. Nothing for a picture without pixels.
std::optional<Tones> TonesOf(const ui::Pixels& cover);
// Those of a cover that is made up, for the tiles: a sunset, as MediaMiniature draws it.
Tones TonesOfSunset();
inline constexpr ui::Color kSunset[] = {ui::Rgb(0xE98C54), ui::Rgb(0x8C4A52), ui::Rgb(0x34385E), ui::Rgb(0xFFD699)};  // sky, land, sea, sun

// Fills `out` with a card of these colours, with round corners and a line round it; both in pixels. No two neighbours differ by
// more than the least step there is, and which of them is lighter is scattered, so that no bands are seen in the dark.
void PaintBackdrop(const Tones& tones, float radius, float line, ui::Pixels& out);

}  // namespace soundhud::widgets
