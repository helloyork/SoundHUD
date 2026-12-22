// The colours of a widget, as the user has chosen them. In state.json, beside what its type has of its own:
//
//   "colour": "accent", "gradient": "none"
//
// Each is the name of a colour, or one that somebody has mixed, as "#RRGGBB". Types whose gradient can go either way have
// "direction" as well: "vertical" or "horizontal".
#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "core/json.h"
#include "core/tr.h"
#include "ui/theme.h"
#include "widgets/background.h"

namespace soundhud::widgets {

// One colour, or two that go over into each other.
struct Shade {
    ui::Color ink;
    std::optional<ui::Color> into;
    // The gradient goes from the left end of the picture to the right one. Otherwise each picture has a way of its own, most of
    // them up from the bottom.
    bool across = false;

    Shade(ui::Color ink = ui::White(1), std::optional<ui::Color> into = {}, bool across = false) : ink(ink), into(into), across(across && into) {}
    ui::Color At(float t) const;  // 0: ink, 1: into
    bool operator==(const Shade&) const = default;
};

// The colours there are to choose from, in the order they are offered in.
enum class Spot { Accent, White, Amber, Green, Violet, Blue };
inline constexpr Spot kSpots[] = {Spot::Accent, Spot::White, Spot::Amber, Spot::Green, Spot::Violet, Spot::Blue};
std::optional<ui::Color> ColorOf(Spot spot);  // none: the system's accent, whatever that is at the time

// One of these, or one that somebody has mixed.
struct InkColor {
    Spot spot = Spot::Accent;
    std::optional<uint32_t> own;  // 0xRRGGBB, in place of the spot

    InkColor(Spot spot = Spot::Accent) : spot(spot) {}
    static InkColor Own(const ui::Color& color);
    bool operator==(const InkColor&) const = default;
};
std::optional<ui::Color> ColorOf(const InkColor& ink);  // none: as above
Str NameOf(const InkColor& ink);
std::wstring IdOf(const InkColor& ink);  // in state.json

struct Inks {
    InkColor ink;
    std::optional<InkColor> into;  // a gradient that ends in this one
    bool across = false;           // from left to right, for the types that can (SaveDirection)
    // With the accent as it is now, and such that they can be seen on what is behind them.
    Shade Now(Ground ground = Ground::Dark) const;
    // As they were chosen, for a background that is made of them (ui/backdrop.h).
    Shade Own() const;
    bool operator==(const Inks&) const = default;
};

// The accent alone for what is missing or makes no sense.
Inks LoadInks(const json::Value& settings);
// Writes them into `settings`. What else is in there stays.
void SaveInks(const Inks& inks, json::Value* settings);
// And Inks::across, for the types whose gradient can go either way. Only they have the setting, and a choice on their cards.
void SaveDirection(const Inks& inks, json::Value* settings);

}  // namespace soundhud::widgets
