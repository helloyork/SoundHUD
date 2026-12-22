// What a widget can have behind it, and what that means for everything that is drawn on it.
#pragma once

#include <string>

#include "core/json.h"
#include "core/tr.h"
#include "ui/theme.h"

namespace soundhud::widgets {

// What the user chooses. In the order they are offered in.
enum class Backing {
    None,
    Dark,
    Light,
    Clear,     // darkened, and what is on the screen is seen through it
    Tint,      // a dark shade of the widget's own colour (ui/backdrop.h)
    Gradient,  // two of them
    Outline,   // nothing but a line round it
    Cover,     // the colours of the cover, for a widget that shows one; Dark while there is none
};
inline constexpr Backing kBackings[] = {Backing::None, Backing::Dark, Backing::Light, Backing::Clear, Backing::Tint, Backing::Gradient, Backing::Outline, Backing::Cover};
const wchar_t* IdOf(Backing backing);  // in the files
Str NameOf(Backing backing);
// SoundHUD 0.1.0 had one background, or none: true is the dark one. Whatever makes no sense is none.
Backing LoadBacking(const json::Value& value);

// What is right behind whatever a widget draws.
enum class Ground {
    Screen,  // whatever is on the screen: light, dark or a page full of text
    Glass,   // the same, seen through a background
    Dark,
    Light,
};
Ground GroundOf(Backing backing);
// What is drawn there needs an edge of its own, a dark one, to be seen on anything.
constexpr bool NeedsEdge(Ground ground) { return ground == Ground::Screen || ground == Ground::Glass; }
// There is some of the background round the widget. Without that it ends where its window does.
constexpr bool HasMargin(Ground ground) { return ground != Ground::Screen; }

// What a widget is made of besides the colours its user has chosen (Inks::Now).
struct Palette {
    ui::Color words, second;  // the main ones, and what is less important
    ui::Color track;          // the rest of a bar or a ring that is not full
    ui::Color disc;           // under a sign, and in place of a cover
    ui::Color sign;           // on that, where it says nothing in particular
    ui::Color off;            // silenced
};
const Palette& PaletteOf(Ground ground);

}  // namespace soundhud::widgets
