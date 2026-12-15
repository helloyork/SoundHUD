// What the user has chosen for any widget that shows a sound: whose it is, its colours, and whether it goes away in
// silence. In state.json, beside what its type has of its own:
//
//   "program": "", "programName": "", "microphone": false, "colour": "accent", "gradient": "none", "fade": true
#pragma once

#include <optional>
#include <string>

#include "core/json.h"
#include "core/tr.h"
#include "ui/theme.h"

namespace mixbar::widgets {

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
    Shade Now() const;         // with the accent as it is now
    bool operator==(const Inks&) const = default;
};

struct SoundSettings {
    // audio::Program::key, or empty for everything that plays. The name is for while it is not running.
    std::wstring program, programName;
    // The default microphone instead, which is recorded then. So only ever when the user has chosen it.
    bool microphone = false;
    Inks inks;
    bool fade = true;  // away while there is silence

    // What has gone from the screen has to go on listening, or it could not come back. Nobody's microphone is listened to
    // without a sign of it on the screen, so a widget that shows one stays.
    bool Fades() const { return fade && !microphone; }
    bool operator==(const SoundSettings&) const = default;
};

// The default for what is missing or makes no sense.
SoundSettings LoadSound(const json::Value& settings);
// Writes them into `settings`. What else is in there stays.
void SaveSound(const SoundSettings& sound, json::Value* settings);

// For the types' own settings.
float Between(const json::Value& v, float fallback, float least, float most);
double Rounded(float v);  // 0.4 and not 0.4000000059604645

}  // namespace mixbar::widgets
