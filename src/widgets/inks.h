// The colours of a widget, as the user has chosen them. In state.json, beside what its type has of its own:
//
//   "colour": "accent", "gradient": "none"
#pragma once

#include <optional>

#include "core/json.h"
#include "core/tr.h"
#include "ui/theme.h"
#include "widgets/background.h"

namespace soundhud::widgets {

// One colour, or two that go over into each other.
struct Shade {
    ui::Color ink;
    std::optional<ui::Color> into;

    Shade(ui::Color ink = ui::White(1), std::optional<ui::Color> into = {}) : ink(ink), into(into) {}
    ui::Color At(float t) const;  // 0: ink, 1: into
    bool operator==(const Shade&) const = default;
};

// The colours there are to choose from, in the order they are offered in.
enum class Spot { Accent, White, Amber, Green, Violet };
inline constexpr Spot kSpots[] = {Spot::Accent, Spot::White, Spot::Amber, Spot::Green, Spot::Violet};
std::optional<ui::Color> ColorOf(Spot spot);  // none: the system's accent, whatever that is at the time
Str NameOf(Spot spot);
const wchar_t* IdOf(Spot spot);  // in state.json

struct Inks {
    Spot ink = Spot::Accent;
    std::optional<Spot> into;  // a gradient that ends in this one
    // With the accent as it is now, and such that they can be seen on what is behind them.
    Shade Now(Ground ground = Ground::Dark) const;
    // As they were chosen, for a background that is made of them (backdrop.h).
    Shade Own() const;
    bool operator==(const Inks&) const = default;
};

// The accent alone for what is missing or makes no sense.
Inks LoadInks(const json::Value& settings);
// Writes them into `settings`. What else is in there stays.
void SaveInks(const Inks& inks, json::Value* settings);

}  // namespace soundhud::widgets
