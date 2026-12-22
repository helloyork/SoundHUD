// What is behind widgets, and that everything on it can be read, whatever colours somebody has.
#include "ui/backdrop.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "check.h"
#include "ui/theme.h"
#include "widgets/inks.h"

using namespace soundhud;
using namespace soundhud::widgets;
using ui::Color;
using ui::Contrast;
using ui::DarkTones;
using ui::GradientOf;
using ui::Rgb;
using ui::TintOf;
using ui::Tones;
using ui::TonesOf;

namespace {

// All round the circle of hues, pale and strong, dark and light; and those that people really have: a yellow, what is nearly
// white, black, navy.
std::vector<Color> EveryColour() {
    std::vector<Color> all{Rgb(0xF7E600), Rgb(0xFFFF00), Rgb(0xFFFFFF), Rgb(0xF4F2FA), Rgb(0xFFFDE8), Rgb(0x000000), Rgb(0x00003C), Rgb(0x101820),
                           Rgb(0x808080), Rgb(0x0078D4), Rgb(0xFFB84D), Rgb(0x5BD68A), Rgb(0xB38CFF), Rgb(0x0000FF), Rgb(0x00FF00), Rgb(0xFF0000)};
    for (float light = 0.2f; light < 1; light += 0.15f)
        for (const float strong : {0.03f, 0.1f, 0.25f})
            for (float hue = 0; hue < 360; hue += 24) all.push_back(FromLab(ToLab(ui::LCh{light, strong, hue})));
    return all;
}

Color On(const Color& ink, const Color& ground) { return Mix(ground, ink.Alpha(1), ink.a).Alpha(1); }
float ContrastOn(const Color& ink, const Color& ground) { return Contrast(On(ink, ground), ground); }

uint32_t Packed(const Color& c) {
    const auto byte = [](float v) { return static_cast<uint32_t>(std::lround(v * 255)); };
    return 0xFF000000u | byte(c.r) << 16 | byte(c.g) << 8 | byte(c.b);
}

float Hue(const Color& c) { return ToLCh(ui::ToLab(c)).h; }
float HueApart(float a, float b) { return std::fabs(std::remainder(a - b, 360.0f)); }

ui::Pixels Painted(const Tones& tones, int width = 180, int height = 60, float radius = 0, float line = 0) {
    ui::Pixels out{width, height, std::vector<uint32_t>(static_cast<size_t>(width) * height, 0x12345678)};
    PaintBackdrop(tones, radius, line, out);
    return out;
}

// The least contrast that there is with this ink anywhere on it.
float LeastOn(const Tones& tones, const Color& ink) {
    float least = 99;
    const ui::Pixels all = Painted(tones, 120, 40);
    for (size_t i = 0; i < all.data.size(); i += 7) least = std::min(least, ContrastOn(ink, Rgb(all.data[i] & 0xFFFFFF)));
    return least;
}

// A cover of stripes, each as wide as it says.
ui::Pixels Striped(const std::vector<std::pair<Color, int>>& stripes) {
    ui::Pixels out;
    out.height = 24;
    for (const auto& [color, width] : stripes) out.width += width;
    out.data.reserve(static_cast<size_t>(out.width) * out.height);
    for (int y = 0; y < out.height; ++y)
        for (const auto& [color, width] : stripes)
            for (int x = 0; x < width; ++x)
                out.data.push_back(Packed(color));
    return out;
}

}  // namespace

TEST(BackgroundsHaveNames) {
    for (const Backing backing : kBackings) CHECK(LoadBacking(json::Value(std::wstring(IdOf(backing)))) == backing);
    CHECK(LoadBacking(json::Value(true)) == Backing::Dark && LoadBacking(json::Value(false)) == Backing::None && LoadBacking({}) == Backing::None);
    CHECK(GroundOf(Backing::None) == Ground::Screen && GroundOf(Backing::Clear) == Ground::Glass && GroundOf(Backing::Outline) == Ground::Glass);
    CHECK(GroundOf(Backing::Light) == Ground::Light);
    for (const Backing backing : {Backing::Dark, Backing::Tint, Backing::Gradient, Backing::Cover}) CHECK(GroundOf(backing) == Ground::Dark);
    CHECK(NeedsEdge(Ground::Screen) && NeedsEdge(Ground::Glass) && !NeedsEdge(Ground::Dark) && !NeedsEdge(Ground::Light));
    CHECK(!HasMargin(Ground::Screen) && HasMargin(Ground::Glass) && HasMargin(Ground::Dark) && HasMargin(Ground::Light));
}

TEST(EveryColourCanBeSeenOnALightBackground) {
    const Color light = ui::theme::kLight;
    for (const Color& c : EveryColour()) {
        const Color ink = ui::InkOnLight(c);
        CHECK(Contrast(ink, light) >= 3.0f);
        // It is still that colour, or one that is close to it. Yellows go towards orange, as they do in the shade.
        const ui::LCh own = ToLCh(ui::ToLab(c)), is = ToLCh(ui::ToLab(ink));
        if (own.c > 0.08f && is.c > 0.03f) CHECK(HueApart(own.h, is.h) < (own.h > 55 && own.h < 132 ? 42.0f : 12.0f));
        if (own.c < 0.015f) CHECK(is.l < 0.35f && Contrast(ink, light) > 7);
        CHECK(Contrast(ui::theme::MakeAccent(c).onLight, light) >= 3.0f);
    }
    const Palette& on = PaletteOf(Ground::Light);
    for (const Color& words : {on.words, on.second, on.off}) CHECK(ContrastOn(words, light) >= 4.5f);
    // White is not to be seen there, and a colour that is dark enough stays as it is.
    CHECK(Contrast(ui::InkOnLight(ui::White(1)), light) > 10);
    CHECK(Contrast(ui::InkOnLight(Rgb(0x1B3FA0)), Rgb(0x1B3FA0)) < 1.05f);
    // The sign and the disc under it: a muted one is red on that.
    const Color disc = On(on.disc, light);
    CHECK(Contrast(On(on.off, disc), disc) >= 3 && Contrast(On(on.words, disc), disc) >= 4.5f);
    // What is not lit, or not full, is there and no more than that.
    CHECK(ContrastOn(on.track, light) > 1.15f && ContrastOn(on.track, light) < 1.6f);
}

TEST(WordsCanBeReadOnTheColoursOfAWidget) {
    const Palette& on = PaletteOf(Ground::Dark);
    std::vector<Shade> shades;
    const std::vector<Color> all = EveryColour();
    for (size_t i = 0; i < all.size(); ++i) {
        shades.push_back(Shade(all[i]));
        shades.push_back(Shade(all[i], all[(i * 7 + 3) % all.size()]));
    }
    for (const Shade& shade : shades) {
        for (const Tones& tones : {TintOf(shade.ink), GradientOf(shade.ink, shade.into)}) {
            const float words = LeastOn(tones, on.words), second = LeastOn(tones, on.second);
            CHECK(words >= 7 && second >= 4.5f);
            // And the widget can be seen: its accent as it is on dark ones.
            CHECK(LeastOn(tones, ui::theme::MakeAccent(shade.ink).bright) >= 2.8f);
            if (second < 4.5f) std::printf("  %06X: %.2f\n", Packed(shade.ink) & 0xFFFFFF, second);
        }
    }
}

TEST(ABackgroundHasTheColourOfItsWidget) {
    for (const Color& c : {Rgb(0x0078D4), Rgb(0x5BD68A), Rgb(0xB38CFF), Rgb(0xE3242B), Rgb(0xD6409F)}) {
        const Tones tint = TintOf(c), gradient = GradientOf(c);
        for (const ui::Lab& stop : tint.stops) CHECK(HueApart(ToLCh(stop).h, Hue(c)) < 1 && ToLCh(stop).c > 0.06f);
        CHECK(HueApart(ToLCh(gradient.stops[0]).h, Hue(c)) < 1 && HueApart(ToLCh(gradient.stops[4]).h, Hue(c)) > 30);
        CHECK(tint.stops[0].l > tint.stops[4].l && gradient.stops[0].l > gradient.stops[4].l + 0.1f);
    }
    // White and black have no colour to give, and it is not made up.
    for (const Color& c : {ui::White(1), ui::Black(1), Rgb(0x777777)})
        for (const ui::Lab& stop : TintOf(c).stops) CHECK(ToLCh(stop).c < 0.005f);
    const Tones two = GradientOf(ui::White(1), Rgb(0x0078D4));
    CHECK(ToLCh(two.stops[0]).c < 0.005f && HueApart(ToLCh(two.stops[4]).h, Hue(Rgb(0x0078D4))) < 1);
}

TEST(ABackgroundHasTheColoursOfItsCover) {
    const Color red = Rgb(0xC81E2D), blue = Rgb(0x1F4FBF), black = Rgb(0x0B0B0D), white = Rgb(0xF7F6F2);
    const auto near = [](const std::optional<Tones>& tones, const Color& c) {
        float least = 999;
        for (const ui::Lab& stop : tones->stops)
            if (ToLCh(stop).c > 0.03f) least = std::min(least, HueApart(ToLCh(stop).h, Hue(c)));
        return least;
    };
    // Both of two, and a little red among much black.
    const auto both = TonesOf(Striped({{red, 20}, {blue, 20}})), little = TonesOf(Striped({{black, 36}, {red, 4}}));
    CHECK(both && near(both, red) < 15 && near(both, blue) < 15);
    CHECK(little && near(little, red) < 15 && near(little, blue) > 60);
    // Photographs without colours get none.
    for (const auto& cover : {Striped({{black, 10}, {Rgb(0x808080), 10}, {white, 10}}), Striped({{white, 30}}), Striped({{black, 30}})}) {
        const auto grey = TonesOf(cover);
        CHECK(grey.has_value());
        for (const ui::Lab& stop : grey->stops) CHECK(ToLCh(stop).c < 0.012f);
        CHECK(grey->stops[0].l > grey->stops[4].l);
    }
    CHECK(!TonesOf({}) && !TonesOf({2, 1, {0, 0}}));
    CHECK(TonesOf(Striped({{red, 20}, {blue, 20}})) == both);  // the same every time

    const Palette& on = PaletteOf(Ground::Dark);
    const std::vector<Color> all = EveryColour();
    for (size_t i = 0; i < all.size(); ++i) {
        const auto tones = TonesOf(Striped({{all[i], 14}, {all[(i * 5 + 1) % all.size()], 9}, {all[(i * 11 + 7) % all.size()], 5}}));
        CHECK(tones && LeastOn(*tones, on.words) >= 7 && LeastOn(*tones, on.second) >= 4.5f);
        // Nor less on the way from one cover to the next.
        const Tones between = Mix(*tones, *both, 0.5f);
        CHECK(LeastOn(between, on.second) >= 4.5f);
    }
    CHECK(LeastOn(DarkTones(), on.second) >= 4.5f && LeastOn(ui::TonesOfSunset(), on.second) >= 4.5f);
}

TEST(ABackgroundInColoursIsPaintedWithRoundCorners) {
    const Tones tones = GradientOf(Rgb(0x0078D4));
    const ui::Pixels all = Painted(tones, 200, 80, 20, 1);
    const auto at = [&](int x, int y) { return all.data[static_cast<size_t>(y) * 200 + x]; };
    CHECK(at(0, 0) == 0 && at(199, 0) == 0 && at(0, 79) == 0 && at(199, 79) == 0 && at(3, 3) == 0);
    CHECK(at(100, 0) >> 24 == 255 && at(0, 40) >> 24 == 255 && at(100, 40) >> 24 == 255 && at(7, 7) >> 24 == 255);
    for (const uint32_t p : all.data)
        for (const int shift : {0, 8, 16}) CHECK((p >> shift & 255) <= p >> 24);  // premultiplied
    // The line is lighter than what is beside it.
    CHECK((at(100, 0) & 255) > (at(100, 2) & 255) + 15);
    // No two neighbours differ by more than a step, so there is nothing to be seen of the steps.
    int most = 0;
    for (int y = 10; y < 70; ++y)
        for (int x = 25; x < 175; ++x)
            for (const int shift : {0, 8, 16}) most = std::max(most, std::abs(static_cast<int>(at(x, y) >> shift & 255) - static_cast<int>(at(x + 1, y) >> shift & 255)));
    CHECK(most <= 2);
    // As small as it may be, and nothing at all.
    for (const auto& [w, h] : {std::pair{1, 1}, {3, 200}, {200, 2}, {0, 5}}) {
        ui::Pixels small{w, h, std::vector<uint32_t>(static_cast<size_t>(w) * h)};
        PaintBackdrop(tones, 48, 2, small);
        CHECK(small.data.empty() || small.data[small.data.size() / 2]);
    }
}
