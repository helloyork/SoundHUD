#include "widgets/inks.h"

#include <cmath>
#include <string>

namespace soundhud::widgets {

namespace {

std::optional<Spot> SpotOf(const std::wstring& id) {
    for (const Spot spot : kSpots)
        if (id == IdOf(spot)) return spot;
    return {};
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

Shade Inks::Now() const {
    const auto now = [](Spot spot) { return ColorOf(spot).value_or(ui::theme::Accent().bright); };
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
