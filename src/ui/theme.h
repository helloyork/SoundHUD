// How SoundHUD looks: one set of sizes and timings, and dark bodies with a hairline round them, in one of three looks that
// the user chooses (Surface). Colour is a message and never decoration: the system accent for sound itself, for what is
// on or in use, and for the one thing a panel is for; a warning for what has been silenced; grey for the rest.
//
// Controls and panels take everything from here. A number that only one control needs stays in it.
#pragma once

#include <cstdint>
#include <string_view>

#include "ui/geometry.h"

namespace soundhud::ui {

// Straight (not premultiplied) sRGB.
struct Color {
    float r = 0, g = 0, b = 0, a = 1;
    constexpr Color Alpha(float alpha) const { return {r, g, b, alpha}; }
    constexpr bool operator==(const Color&) const = default;
};
constexpr Color White(float alpha) { return {1, 1, 1, alpha}; }
constexpr Color Black(float alpha) { return {0, 0, 0, alpha}; }
constexpr Color Rgb(uint32_t hex, float alpha = 1) {
    return {((hex >> 16) & 255) / 255.0f, ((hex >> 8) & 255) / 255.0f, (hex & 255) / 255.0f, alpha};
}
constexpr Color Mix(Color a, Color b, float t) {
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
}
// WCAG contrast of two opaque colours, from 1 (the same) to 21 (black on white).
float Contrast(Color a, Color b);
// The same hue, lighter by so much of the way from black to white as the eye sees it (OKLab), and as
// vivid as the screen can show it there. Mixing in white instead would wash it out.
Color Lighten(Color c, float by);
// The same colour as an ink on theme::kLight: dark enough to be seen there, as vivid as it can be then, and where there is
// hardly any colour in it, as white has none, nearly black.
Color InkOnLight(Color c);
// And as one on dark bodies: as it is where it can be seen there, and otherwise lighter, black as a grey.
Color InkOnDark(Color c);

// The shadow under a body: a Gaussian blur of its shape, moved down by `drop`.
struct Shadow {
    float blur = 0;  // the standard deviation, in DIPs
    float drop = 0;
    float alpha = 0;
    // How far it reaches beyond the body. Beyond this it is too faint to see.
    float Extent() const { return std::ceil(2.6f * blur + drop); }
};

namespace theme {

// Bodies. These, and what sits on them below, are the widgets', whose backgrounds are the user's own. Everything that
// belongs to the overlay, a widget's settings card too, takes the colours of the look there is: Surface().
inline constexpr Color kBody = Rgb(0x16171B);
inline constexpr Color kBodyRaised = Rgb(0x23252B);
inline constexpr Color kEdge = White(0.11f);         // the hairline round one
inline constexpr Color kLight = Rgb(0xF6F6F8);       // of a widget only, where the user wants it light
inline constexpr Color kDivider = White(0.07f);
inline constexpr Shadow kPanelShadow{14, 8, 0.50f};
inline constexpr Shadow kPopupShadow{10, 5, 0.50f};
inline constexpr Shadow kNoticeShadow{11, 5, 0.46f};

// Text and icons.
inline constexpr Color kText = White(0.96f);
inline constexpr Color kTextDim = White(0.62f);
inline constexpr Color kTextFaint = White(0.40f);

// What sits on a widget's body. Hover lightens, press goes back down: the surface gives under the finger.
inline constexpr Color kControl = White(0.07f);
inline constexpr Color kControlHover = White(0.125f);
inline constexpr Color kControlPress = White(0.05f);
inline constexpr Color kHover = White(0.08f);  // for what has no fill at rest: icon buttons, rows
inline constexpr Color kPress = White(0.04f);
inline constexpr Color kRowHover = White(0.045f);
inline constexpr Color kCurrent = White(0.075f);  // the one among several that is meant: the program in front
inline constexpr Color kTrack = White(0.12f);
inline constexpr Color kOff = Rgb(0xFF8A94);  // silenced; also the only other colour than the accent
inline constexpr float kDisabled = 0.38f;     // opacity of anything that cannot be used now

// Corners.
inline constexpr float kRadiusPanel = 14;    // a panel, the rail, a notice
inline constexpr float kRadiusControl = 10;  // what lies on one
inline constexpr float kRadiusSmall = 5;

// Spacing.
inline constexpr float kGap = 8;        // between things that belong together
inline constexpr float kPadding = 14;   // a panel's content to its edge
inline constexpr float kControlHeight = 32;
inline constexpr float kMainHeight = 48;  // the button a panel is for
inline constexpr float kIcon = 16;      // glyphs in controls

// Timings, in seconds. Whatever answers the user is there in the first frame; only what follows
// (a highlight fading, a knob arriving) takes time, and never long enough to wait for.
inline constexpr float kFade = 0.12f;
inline constexpr float kMove = 0.16f;
inline constexpr float kOpen = 0.12f;
inline constexpr float kClose = 0.09f;
// The same, or 0 when the user has turned animations off in Windows.
float Seconds(float seconds);

// The system accent, in the shades it is used in.
struct AccentColors {
    Color fill;    // a large area: the chosen button, a switch that is on
    Color onFill;  // text and icons on it
    Color bright;  // thin things on a dark body, where `fill` would be hard to see
    Color onLight;  // anything on a light one
};
AccentColors MakeAccent(Color accent);
const AccentColors& Accent();
// The looks of the overlay's panels, one of which the user chooses in Settings.
enum class Look : uint8_t {
    Layers,  // a dark grey body, and what lies on it a step lighter with a hairline of its own. The default
    Glass,   // bodies that let the blurred screen through
    Tinted,  // as Layers, with a little of the accent in every grey
};
inline constexpr Look kLooks[] = {Look::Layers, Look::Glass, Look::Tinted};
// Its name in settings.json, "overlay": { "look": "layers" }, and back. A name nobody knows is the default.
const wchar_t* NameOf(Look look);
Look LookNamed(std::wstring_view name);

// What the panels, the rail and the notices are made of, in one look. Text on all of it is kText, kTextDim and kTextFaint.
// Take it while painting and keep no copy: another look can be chosen while a panel is open. Widgets do not take part:
// their backgrounds are the user's own, and theirs are the constants above.
struct Surfaces {
    Color body;    // panels and the rail
    Color solid;   // the same where nothing is blurred behind it, which nothing may be seen through: notices, the installer
    Color raised;  // what opens over a panel: a list, a tip. Never seen through
    // The rest lies on any of those and lets it through: over another colour, paint it over that and not in its place.
    Color edge;    // the hairline round all three
    Color divider;
    Color control, controlHover, controlPress;  // a button, a tile, a field
    Color controlEdge;                          // the hairline round one
    Color hover, press, rowHover;               // of what has no fill at rest
    Color current;                              // the one among several that is meant: the program in front
    Color track;                                // of a fader, a slider, a switch that is off
    Color chosen, chosenHover, chosenPress;     // the one in use among several, a tile: a breath of the accent
    Color chosenEdge;
};
// `seeThrough`: whether something blurred is behind the bodies. Without, those of Glass are as solid as the others.
Surfaces MakeSurfaces(Look look, Color accent, bool seeThrough = true);
const Surfaces& Surface();
Look CurrentLook();
// True when something changed, and then everything that is shown has to be painted again.
bool SetLook(Look look, bool seeThrough = true);

// What lies on a ground of other colours than the look's: there its greys would be patches, and the accent would quarrel
// with them.
struct Paints {
    Surfaces surfaces;
    AccentColors accent;
};
// Surface and Accent are these from here on, until it is called with null. For whoever paints such a ground, round what lies
// on it.
void PaintWith(const Paints* paints);

// Reads the accent again, and whether animations are on. True when something changed. Windows call
// this when the system says its colours changed.
bool Refresh();
void SetAccent(Color accent);   // another one, until the next Refresh
void SetAnimations(bool on);    // the same for animations: previews and tests do not depend on the machine

}  // namespace theme

}  // namespace soundhud::ui
