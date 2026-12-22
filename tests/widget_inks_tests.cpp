// The colours of the widgets: those that somebody mixes, gradients that go across, and the spots and strips on the settings
// card with which they are chosen.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <string>
#include <vector>

#include "check.h"
#include "sound_room.h"
#include "ui/backdrop.h"
#include "ui/controls.h"
#include "ui/oklab.h"
#include "widgets/ink_lines.h"
#include "widgets/meter_widget.h"
#include "widgets/mixture.h"
#include "widgets/scope_picture.h"
#include "widgets/scope_widget.h"
#include "widgets/spectrum_picture.h"
#include "widgets/spectrum_widget.h"
#include "widgets/style.h"
#include "widgets/wave_settings.h"
#include "widgets/waveform.h"

using namespace soundhud;
using namespace soundhud::widgets;
using ui::Color;
using ui::Contrast;
using ui::Rgb;

namespace {

bool Alike(const Color& a, const Color& b, float by = 1.6f / 255) {
    return std::fabs(a.r - b.r) <= by && std::fabs(a.g - b.g) <= by && std::fabs(a.b - b.b) <= by;
}
float ChromaOf(const Color& c) { return ToLCh(ui::ToLab(c)).c; }

json::Value Of(const char* text) { return json::Parse(text).value_or(json::Value()); }

// What is lit in these columns of a picture, without cells that are off.
Color MeanOf(const ui::Pixels& p, int from, int to) {
    double r = 0, g = 0, b = 0, all = 0;
    for (int y = 0; y < p.height; ++y)
        for (int x = from; x < to; ++x) {
            const uint32_t c = p.data[static_cast<size_t>(y) * p.width + x];
            if (c >> 24 < 50) continue;
            r += c >> 16 & 255, g += c >> 8 & 255, b += c & 255, all += c >> 24;
        }
    return all ? Color{static_cast<float>(r / all), static_cast<float>(g / all), static_cast<float>(b / all), 1} : Color{0, 0, 0, 0};
}

const Color kFirst = Rgb(0xFF2000), kSecond = Rgb(0x0040FF);

// A settings card's page of colours by itself.
struct Colours {
    SoundRoom& room;
    json::Value last;
    bool done = true;
    int told = 0;
    ui::Column* color;

    Colours(SoundRoom& room, const char* settings) : room(room), last(room.type->Complete(Of(settings))) {
        // Not that of this computer: a knob that is already where a test clicks does not move.
        ui::theme::SetAccent(Rgb(0xD9775F));
        ui::Layer& layer = room.stage.Add({0, 0, 288, 800});
        auto& all = layer.SetRoot<ui::Column>();
        auto &bar = all.Add<ui::Row>(), &hidden = all.Add<ui::Row>();
        color = &all.Add<ui::Column>(6.0f);
        auto &style = hidden.Add<ui::Column>(), &background = hidden.Add<ui::Column>(), &behavior = hidden.Add<ui::Column>();
        room.type->AddControls({bar, style, *color, background, behavior}, last, [this](const json::Value& now, bool complete) {
            last = now;
            done = complete;
            ++told;
        });
        hidden.SetVisible(false);
        room.sessions->Tell();
        room.stage.Run(0.1);
    }
    ~Colours() { ui::theme::Refresh(); }
    Inks Now() const { return LoadInks(last); }
    std::vector<InkSpot*> Spots() const { return All<InkSpot>(*color); }  // twelve to choose, and the two ends in the mixer
    std::vector<ColorStrip*> Strips() const { return All<ColorStrip>(*color); }
    void Click(const ui::View& v) {
        room.stage.Run(1);
        room.stage.Click(v.WindowBounds().Center());
    }
    int Chosen() const {
        int at = -1;
        for (int i = 0; i < 12; ++i)
            if (Spots()[i]->Chosen()) at = at < 0 ? i : 99;
        return at;
    }
};

}  // namespace

TEST(AMixtureIsTheColourItWasMadeOf) {
    std::vector<uint32_t> all{0x000000, 0xFFFFFF, 0x808080, 0xFF0000, 0x00FF00, 0x0000FF, 0xFFFF00, 0x00FFFF, 0xFF00FF, 0x0078D4, 0xFFB84D, 0x5BD68A, 0xB38CFF, 0x5CA8FF, 0x010101, 0xFEFDFF};
    for (uint32_t c = 0x102030; c < 0xFFFFFF; c += 0x0B1735) all.push_back(c);
    for (const uint32_t rgb : all) {
        const Mixture m = MixtureOf(Rgb(rgb), 0.5f);
        CHECK(m.hue >= 0 && m.hue <= 1 && m.shade >= 0 && m.shade <= 1 && m.strength >= 0 && m.strength <= 1);
        CHECK(Alike(ColorOf(m), Rgb(rgb)));
        if (!Alike(ColorOf(m), Rgb(rgb))) std::printf("  %06X: hue %.4f, shade %.4f, strength %.4f\n", rgb, m.hue, m.shade, m.strength);
    }
}

TEST(TheStripsLookEven) {
    // Lighter and lighter, from black to white, with the most colour in the middle.
    for (float hue = 0; hue < 1; hue += 0.07f) {
        float before = -1;
        for (int i = 0; i <= 40; ++i) {
            const ui::Lab lab = ui::ToLab(ColorOf({.hue = hue, .shade = static_cast<float>(i) / 40}));
            CHECK(lab.l > before && lab.l < before + 0.06f + (before < 0 ? 1 : 0));
            if (!(lab.l > before && lab.l < before + 0.06f + (before < 0 ? 1 : 0))) std::printf("  hue %.2f, %d: %.4f after %.4f\n", hue, i, lab.l, before);
            before = lab.l;
        }
        CHECK(Alike(ColorOf({.hue = hue, .shade = 0}), ui::Black(1)) && Alike(ColorOf({.hue = hue, .shade = 1}), ui::White(1)));
        CHECK(ChromaOf(ColorOf({.hue = hue})) > ChromaOf(ColorOf({.hue = hue, .shade = 0.3f})) && ChromaOf(ColorOf({.hue = hue})) > ChromaOf(ColorOf({.hue = hue, .shade = 0.7f})));
    }
    // Red at both ends, and no two neighbours of the hues that look alike.
    for (int i = 0; i < 24; ++i) {
        const ui::Lab a = ui::ToLab(HueOf(i / 24.0f)), b = ui::ToLab(HueOf((i + 1) / 24.0f));
        const float step = std::hypot(a.l - b.l, a.a - b.a, a.b - b.b);
        CHECK(step > 0.02f && step < 0.09f);
        if (step <= 0.02f || step >= 0.09f) std::printf("  hue %d: %.4f\n", i, step);
    }
    CHECK(Alike(ColorOf({.hue = 0}), Rgb(0xFF0000), 0.02f) && Alike(ColorOf({.hue = 1}), Rgb(0xFF0000), 0.02f));
    // What has no colour gets some with a hue; a soft colour stays a soft one.
    for (const uint32_t rgb : {0x000000u, 0xFFFFFFu, 0x777777u}) CHECK(ChromaOf(ColorOf(WithHue(MixtureOf(Rgb(rgb), 0), 0.6f))) > 0.1f);
    CHECK(WithHue(MixtureOf(Rgb(0x5BD68A), 0), 0.6f).strength < 0.9f);
}

TEST(OwnColoursAreReadAsAStrangersAre) {
    const auto load = [](const char* text) { return LoadInks(Of(text)); };
    const Inks own = load(R"({ "colour": "#12ab9F", "gradient": "#000000" })");
    CHECK(own.ink.own == 0x12AB9Fu && own.into && own.into->own == 0u && ColorOf(own.ink) == Rgb(0x12AB9F));
    json::Value saved = json::Value::Object();
    SaveInks(own, &saved);
    CHECK(saved[L"colour"].AsString() == L"#12AB9F" && saved[L"gradient"].AsString() == L"#000000" && LoadInks(saved) == own);
    for (const char* junk : {R"("#12345")", R"("#1234567")", R"("12AB9F")", R"("#12AB9G")", R"("#+2AB9F")", R"("# 2AB9F")", R"("#")", R"("")", R"x("rgb(1,2,3)")x", "5", "null", "[]", R"("#１２３４５６")"})
        CHECK(load((std::string(R"({ "colour": )") + junk + R"(, "gradient": )" + junk + " }").c_str()) == Inks{});
    CHECK((load(R"({ "colour": "blue", "gradient": "violet" })") == Inks{Spot::Blue, Spot::Violet}));
    CHECK(Alike(*ColorOf(InkColor::Own(Rgb(0xFE0137))), Rgb(0xFE0137), 0));
}

TEST(OnlyGradientsThatCanGoEitherWayHaveADirection) {
    for (SoundRoom::Maker* make : {MakeWaveform, MakeSpectrum, MakeScope, MakeMeter}) {
        SoundRoom room(make);
        const json::Value fresh = room.type->Complete(json::Value::Object()), across = room.type->Complete(Of(R"({ "direction": "horizontal" })")),
                          junk = room.type->Complete(Of(R"({ "direction": "sideways" })"));
        if (make == MakeMeter) {
            CHECK(fresh[L"direction"].IsNull());
            continue;
        }
        CHECK(!LoadInks(fresh).across && LoadInks(across).across && !LoadInks(junk).across);
        CHECK(fresh[L"direction"].AsString() == L"vertical" && across[L"direction"].AsString() == L"horizontal" && junk[L"direction"].AsString() == L"vertical");
        // One that was kept before there was a choice is the same style as the one it is read as.
        json::Value old = fresh;
        old.Remove(L"direction");
        CHECK(StyleOf(*room.type, {}, old) == StyleOf(*room.type, {}, fresh) && !(StyleOf(*room.type, {}, old) == StyleOf(*room.type, {}, across)));
    }
    CHECK(!Shade(kFirst, {}, true).across && Shade(kFirst, kSecond, true).across);
}

TEST(OwnColoursCanBeSeenOnEveryGround) {
    const Color body = ui::theme::kBody.Alpha(1);
    for (uint32_t c = 0; c < 0xFFFFFF; c += 0x0A1B2F) {
        const Inks inks{InkColor::Own(Rgb(c)), InkColor::Own(Rgb(0xFFFFFF - c))};
        for (const Ground ground : {Ground::Screen, Ground::Glass, Ground::Dark}) {
            const Shade now = inks.Now(ground);
            CHECK(Contrast(now.ink, body) >= 5.45f && Contrast(*now.into, body) >= 5.45f);
            if (Contrast(Rgb(c), body) >= 5.5f) CHECK(now.ink == Rgb(c));  // no other than was chosen where that will do
        }
        const Shade light = inks.Now(Ground::Light);
        CHECK(Contrast(light.ink, ui::theme::kLight) >= 3 && Contrast(*light.into, ui::theme::kLight) >= 3);
        // And on dark shades of itself.
        for (const ui::Tones& tones : {ui::TintOf(inks.Own().ink), ui::GradientOf(inks.Own().ink, inks.Own().into)})
            for (const ui::Lab& stop : tones.stops) CHECK(Contrast(inks.Now(Ground::Dark).ink, FromLab(stop)) >= 2.8f);
    }
    for (const Spot spot : kSpots)
        if (const auto color = ColorOf(spot)) CHECK(Inks{spot}.Now(Ground::Dark).ink == *color);
}

TEST(AGradientGoesAcrossEveryPicture) {
    constexpr int kWidth = 240, kHeight = 120;
    ui::Pixels out{kWidth, kHeight, std::vector<uint32_t>(static_cast<size_t>(kWidth) * kHeight)};
    const Shade across(kFirst, kSecond, true);
    const auto check = [&](int from, int to) {  // the shape's own columns
        const int part = (to - from) / 6;
        const Color left = MeanOf(out, from, from + part), middle = MeanOf(out, from + 2 * part, to - 2 * part), right = MeanOf(out, to - part, to);
        const bool there = left.r > 0.85f && left.b < 0.45f && right.b > 0.85f && right.r < 0.45f;
        CHECK(there);
        if (!there) std::printf("  from %d to %d: %.2f %.2f, %.2f %.2f\n", from, to, left.r, left.b, right.r, right.b);
        CHECK(middle.r < left.r && middle.r > right.r && middle.b > left.b && middle.b < right.b);
    };
    const std::vector<float> heights(64, 0.8f);
    for (const SpectrumStyle style : {SpectrumStyle::Bars, SpectrumStyle::Peaks, SpectrumStyle::Segments, SpectrumStyle::Dots, SpectrumStyle::Reflection, SpectrumStyle::Line,
                                      SpectrumStyle::Ring, SpectrumStyle::Halo}) {
        for (const bool mirrored : {false, true}) {
            SpectrumPicture picture;
            const SpectrumLook look{.style = style, .bars = 24, .lineWidth = 6, .mirrored = mirrored && CanMirror(style), .ink = across, .seam = 0};
            picture.Paint(std::vector<float>(static_cast<size_t>(SpectrumPicture::BandsIn(look, 1, kWidth, kHeight)), 0.8f), look, 1, out);
            const bool round = style == SpectrumStyle::Ring || style == SpectrumStyle::Halo;
            // Round ones are as wide as they are high, and their colours go round with them.
            check(round ? (kWidth - kHeight) / 2 : 0, round ? (kWidth + kHeight) / 2 : kWidth);
        }
    }
    Scope scope;
    ScopePicture().Paint(scope, {.lineWidth = 5, .ink = across, .seam = 0}, 1, out);
    check(12, kWidth - 12);
    // With one colour there is nothing that could go anywhere.
    SpectrumPicture one, other;
    ui::Pixels same = out;
    one.Paint(heights, {.ink = Shade(kFirst)}, 1, out);
    other.Paint(heights, {.ink = Shade(kFirst, {}, true)}, 1, same);
    CHECK(out.data == same.data);
}

TEST(OneClickOnASpotPutsOnAColourOrAGradient) {
    SoundRoom room(MakeSpectrum);
    Colours card(room, "{}");
    const auto spots = card.Spots();
    CHECK(spots.size() == 14 && card.Chosen() == 0 && spots[5]->Tip() == L"蓝色" && spots[9]->Tip() == L"蓝色 – 紫色" && !spots[11]->Shown());
    auto& way = *All<ui::Segmented>(*card.color).front();
    CHECK(!way.Enabled() && way.Selected() == 0);
    card.Click(*spots[5]);
    CHECK(card.Now() == Inks{Spot::Blue} && card.done && card.Chosen() == 5 && !way.Enabled());
    card.Click(*spots[9]);
    CHECK((card.Now() == Inks{Spot::Blue, Spot::Violet}) && card.Chosen() == 9 && way.Enabled());
    ui::Call(way.onSelect, 1);
    CHECK((card.Now() == Inks{Spot::Blue, Spot::Violet, true}) && card.Chosen() == 9 && way.Selected() == 1 && spots[6]->Shown()->across);
    // A single colour has no direction; it is kept for the next gradient.
    card.Click(*spots[1]);
    CHECK((card.Now() == Inks{Spot::White, {}, true}) && !way.Enabled() && way.Selected() == 1 && card.Chosen() == 1);
}

TEST(APairThatIsNotOfferedHasASpotOfItsOwn) {
    SoundRoom room(MakeSpectrum);
    Colours card(room, R"({ "colour": "violet", "gradient": "amber" })");
    CHECK(card.Chosen() == 11 && *card.Spots()[11]->Shown() == (Inks{Spot::Violet, Spot::Amber}));
    // It stays for as long as the card is there, to go back to.
    card.Click(*card.Spots()[3]);
    CHECK(card.Now() == Inks{Spot::Green} && card.Chosen() == 3 && card.Spots()[11]->Shown());
    card.Click(*card.Spots()[11]);
    CHECK((card.Now() == Inks{Spot::Violet, Spot::Amber}) && card.Chosen() == 11);
    // A gradient from a colour to the same is that colour.
    SoundRoom another(MakeSpectrum);
    CHECK(Colours(another, R"({ "colour": "green", "gradient": "green" })").Chosen() == 3);
}

TEST(OnesOwnColourIsMixedOnTwoStrips) {
    SoundRoom room(MakeSpectrum);
    Colours card(room, R"({ "later": 5 })");
    const auto spots = card.Spots();
    const auto strips = card.Strips();
    CHECK(strips.size() == 2);
    const float before = card.color->GetSize().h;
    card.Click(*spots[11]);
    room.stage.Run(1);
    // Nothing has changed yet, neither the colour nor how high the page is.
    CHECK(card.told == 0 && card.color->GetSize().h == before && strips[0]->Bounds().h >= 28);
    const auto at = [&](const ColorStrip& strip, float value) {
        const ui::Rect r = strip.WindowBounds();
        const ui::Point p = strip.CapAt(value);
        return ui::Point{r.x + p.x, r.y + p.y};
    };
    // Taking hold of the knob and letting it go is no change: the accent is the accent, also when that becomes another one.
    room.stage.Click(at(*strips[0], strips[0]->Value()));
    CHECK(card.told == 0);
    room.stage.Click(at(*strips[0], 0.62f));
    CHECK(card.Now().ink.own && !card.Now().into && card.done && card.told >= 2 && card.last[L"later"].AsInt() == 5);
    CHECK(std::fabs(MixtureOf(*ColorOf(card.Now().ink), 0).hue - 0.62f) < 0.02f);
    room.stage.Click(at(*strips[1], 0));
    CHECK(card.Now().ink.own == 0u);
    // Black has forgotten its hue in the file, and not on the strip.
    CHECK(std::fabs(strips[0]->Value() - 0.62f) < 0.01f);
    room.stage.Click(at(*strips[1], 0.6f));
    CHECK(std::fabs(MixtureOf(*ColorOf(card.Now().ink), 0).hue - 0.62f) < 0.02f);

    // A second one makes a gradient, which can be seen at once, and is the one to be mixed now.
    const InkColor first = card.Now().ink;
    const auto buttons = All<ui::Pressable>(*card.color);  // the spots, back, the two ends, and what adds the second or takes one away
    CHECK(buttons.size() == 16 && buttons[12]->Tip() == L"返回" && buttons[15]->Tip() == L"渐变" && !spots[13]->Visible());
    card.Click(*buttons[15]);
    CHECK(card.Now().ink == first && card.Now().into && card.Now().into->own && spots[13]->Chosen() && !spots[12]->Chosen());
    CHECK(ui::Contrast(*ColorOf(*card.Now().into), ui::Black(1)) > 1.5f && !Alike(*ColorOf(*card.Now().into), *ColorOf(first), 0.2f));
    const float hue = strips[0]->Value();
    card.Click(*spots[12]);
    CHECK(spots[12]->Chosen() && std::fabs(strips[0]->Value() - 0.62f) < 0.02f && std::fabs(hue - 0.42f) < 0.02f);
    room.stage.Click(at(*strips[0], 0.1f));
    CHECK(card.Now().ink != first && std::fabs(MixtureOf(*ColorOf(*card.Now().into), 0).hue - 0.42f) < 0.02f);
    // The one that is chosen is taken away, and the other is left.
    const InkColor second = *card.Now().into;
    CHECK(buttons[15]->Tip() == L"删除");
    card.Click(*buttons[15]);
    CHECK(card.Now() == Inks{second} && std::fabs(strips[0]->Value() - 0.42f) < 0.02f);

    // Back at the spots, the last one is what has been mixed.
    card.Click(*buttons[12]);
    CHECK(card.Chosen() == 11 && *spots[11]->Shown() == (Inks{second}));
    const int told = card.told;
    card.Click(*spots[11]);
    CHECK(card.told == told && card.Now() == Inks{second});
}

TEST(WhiteGetsAColourFromTheStripOfHues) {
    SoundRoom room(MakeMeter);
    Colours card(room, R"({ "colour": "white" })");
    CHECK(All<ui::Segmented>(*card.color).empty());
    card.Click(*card.Spots()[11]);
    const auto strips = card.Strips();
    CHECK(strips[1]->Value() > 0.99f);
    ui::Call(strips[0]->onChange, 0.3f);
    CHECK(!card.done && ChromaOf(*ColorOf(card.Now().ink)) > 0.1f && strips[1]->Value() < 0.7f);
    ui::Call(strips[0]->onCommit, 0.3f);
    CHECK(card.done);
}
