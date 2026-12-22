// Backgrounds that are made of colours: dark shades of those of a cover, or of one or two that somebody has chosen, which go
// over into each other from the upper left to the lower right. So dark, whatever the colours are, that words in white and what
// is less important in kSecondOnTones can be read on them. The widgets have them, and the panel of what is playing.
//
// Pure: memory in, memory out.
#pragma once

#include <array>
#include <optional>

#include "ui/oklab.h"
#include "ui/pixels.h"
#include "ui/theme.h"

namespace soundhud::ui {

struct Tones {
    static constexpr int kStops = 5;
    std::array<Lab, kStops> stops{};  // equally far apart
    Lab edge;                         // the hairline round it
    bool operator==(const Tones&) const = default;
};
Tones Mix(const Tones& a, const Tones& b, float t);

// Words on them that are less important than those in white: with a contrast of 4.5 at least.
inline constexpr Color kSecondOnTones = White(0.66f);
// Everything else that lies on them: white over the ground, so that it goes with whatever colours there are. No accent.
theme::Paints PaintsOn(const Tones& tones);

// For a body that something shines through (theme::Look::Glass), which may be a white page: no lighter than that what is
// written on them can still be read.
Tones SeenThrough(const Tones& tones);

Tones DarkTones();                    // theme::kBody everywhere: where another one begins or ends
Tones TintOf(const Color& color);
// From the one into the other; a single colour goes over into one that is close to it.
Tones GradientOf(const Color& color, const std::optional<Color>& into = {});
// The two or three colours that a cover is made of. Nothing for a picture without pixels.
std::optional<Tones> TonesOf(const Pixels& cover);
// Those of a cover that is made up, for the tiles: a sunset, as MediaMiniature draws it.
Tones TonesOfSunset();
inline constexpr Color kSunset[] = {Rgb(0xE98C54), Rgb(0x8C4A52), Rgb(0x34385E), Rgb(0xFFD699)};  // sky, land, sea, sun

// Fills `out` with a card of these colours, with round corners and a line round it; both in pixels. No two neighbours differ by
// more than the least step there is, and which of them is lighter is scattered, so that no bands are seen in the dark.
void PaintBackdrop(const Tones& tones, float radius, float line, Pixels& out);

}  // namespace soundhud::ui
