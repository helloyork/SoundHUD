#include "widgets/inks.h"

#include <cmath>
#include <iterator>
#include <string>
#include <utility>

namespace soundhud::widgets {

namespace {

std::optional<Spot> SpotOf(const std::wstring& id) {
    for (const Spot spot : kSpots)
        if (id == IdOf(spot)) return spot;
    return {};
}

// Asked for with every picture, and it takes some work: so the last few are remembered. UI thread only, as all that is drawn.
ui::Color OnLight(const ui::Color& ink) {
    static struct {
        bool there = false;
        ui::Color of, is;
    } known[8];
    static size_t next = 0;
    for (const auto& k : known)
        if (k.there && k.of == ink) return k.is;
    known[next] = {true, ink, ui::InkOnLight(ink)};
    return known[std::exchange(next, (next + 1) % std::size(known))].is;
}

}  // namespace

// Mixed as light is. Mixed as the numbers are, blue and amber would meet in a dull grey.
ui::Color Shade::At(float t) const {
    if (!into) return ink;
    const auto mix = [t](float a, float b) { return std::sqrt(a * a + (b * b - a * a) * t); };
    return {mix(ink.r, into->r), mix(ink.g, into->g), mix(ink.b, into->b), ink.a + (into->a - ink.a) * t};
}

std::optional<ui::Color> ColorOf(Spot spot) {
    switch (spot) {
    case Spot::Accent: return {};
    case Spot::White: return ui::White(1);
    case Spot::Amber: return ui::Rgb(0xFFB84D);
    case Spot::Green: return ui::Rgb(0x5BD68A);
    case Spot::Violet: return ui::Rgb(0xB38CFF);
    }
    return {};
}

Str NameOf(Spot spot) {
    switch (spot) {
    case Spot::Accent: return Str::AccentColor;
    case Spot::White: return Str::White;
    case Spot::Amber: return Str::Amber;
    case Spot::Green: return Str::Green;
    case Spot::Violet: return Str::Violet;
    }
    return Str::AccentColor;
}

const wchar_t* IdOf(Spot spot) {
    switch (spot) {
    case Spot::Accent: return L"accent";
    case Spot::White: return L"white";
    case Spot::Amber: return L"amber";
    case Spot::Green: return L"green";
    case Spot::Violet: return L"violet";
    }
    return L"accent";
}

Shade Inks::Own() const {
    const auto own = [](Spot spot) { return ColorOf(spot).value_or(ui::theme::Accent().fill); };
    Shade shade(own(ink));
    if (into) shade.into = own(*into);
    return shade;
}

Shade Inks::Now(Ground ground) const {
    const auto now = [ground](Spot spot) {
        const std::optional<ui::Color> color = ColorOf(spot);
        const ui::theme::AccentColors& accent = ui::theme::Accent();
        if (ground != Ground::Light) return color.value_or(accent.bright);
        return color ? OnLight(*color) : accent.onLight;
    };
    if (!into || *into == ink) return now(ink);
    return {now(ink), now(*into)};
}

Inks LoadInks(const json::Value& settings) {
    return {SpotOf(settings[L"colour"].AsString()).value_or(Spot::Accent), SpotOf(settings[L"gradient"].AsString())};
}

void SaveInks(const Inks& inks, json::Value* settings) {
    settings->Set(L"colour", IdOf(inks.ink));
    settings->Set(L"gradient", inks.into ? IdOf(*inks.into) : L"none");
}

}  // namespace soundhud::widgets
