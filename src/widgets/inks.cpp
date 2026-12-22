#include "widgets/inks.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

#include "core/log.h"

namespace soundhud::widgets {

namespace {

constexpr const wchar_t* kDirection = L"direction";

// Nothing but a # and six digits is one that somebody has mixed.
std::optional<InkColor> InkOf(const std::wstring& id) {
    for (const Spot spot : kSpots)
        if (id == IdOf(spot)) return spot;
    if (id.size() != 7 || id[0] != L'#') return {};
    uint32_t rgb = 0;
    for (const wchar_t c : id.substr(1)) {
        const int digit = c >= L'0' && c <= L'9' ? c - L'0' : c >= L'A' && c <= L'F' ? c - L'A' + 10 : c >= L'a' && c <= L'f' ? c - L'a' + 10 : -1;
        if (digit < 0) return {};
        rgb = rgb << 4 | static_cast<uint32_t>(digit);
    }
    InkColor ink;
    ink.own = rgb;
    return ink;
}

// Asked for with every picture, and it takes some work: so the last few are remembered. UI thread only, as all that is drawn.
ui::Color SeenOn(Ground ground, const ui::Color& ink) {
    const bool light = ground == Ground::Light;
    static struct {
        bool there = false, light = false;
        ui::Color of, is;
    } known[16];
    static size_t next = 0;
    for (const auto& k : known)
        if (k.there && k.light == light && k.of == ink) return k.is;
    known[next] = {true, light, ink, light ? ui::InkOnLight(ink) : ui::InkOnDark(ink)};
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
    case Spot::Blue: return ui::Rgb(0x5CA8FF);
    }
    return {};
}

InkColor InkColor::Own(const ui::Color& color) {
    const auto byte = [](float v) { return static_cast<uint32_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255)); };
    InkColor ink;
    ink.own = byte(color.r) << 16 | byte(color.g) << 8 | byte(color.b);
    return ink;
}

std::optional<ui::Color> ColorOf(const InkColor& ink) { return ink.own ? ui::Rgb(*ink.own) : ColorOf(ink.spot); }

Str NameOf(const InkColor& ink) {
    if (ink.own) return Str::CustomColor;
    switch (ink.spot) {
    case Spot::Accent: return Str::AccentColor;
    case Spot::White: return Str::White;
    case Spot::Amber: return Str::Amber;
    case Spot::Green: return Str::Green;
    case Spot::Violet: return Str::Violet;
    case Spot::Blue: return Str::Blue;
    }
    return Str::AccentColor;
}

std::wstring IdOf(const InkColor& ink) {
    if (ink.own) return Fmt(L"#%06X", *ink.own);
    switch (ink.spot) {
    case Spot::Accent: return L"accent";
    case Spot::White: return L"white";
    case Spot::Amber: return L"amber";
    case Spot::Green: return L"green";
    case Spot::Violet: return L"violet";
    case Spot::Blue: return L"blue";
    }
    return L"accent";
}

Shade Inks::Own() const {
    const auto own = [](const InkColor& c) { return ColorOf(c).value_or(ui::theme::Accent().fill); };
    if (!into) return own(ink);
    return {own(ink), own(*into), across};
}

Shade Inks::Now(Ground ground) const {
    const auto now = [ground](const InkColor& c) {
        const std::optional<ui::Color> color = ColorOf(c);
        const ui::theme::AccentColors& accent = ui::theme::Accent();
        if (!color) return ground == Ground::Light ? accent.onLight : accent.bright;
        return SeenOn(ground, *color);
    };
    if (!into || *into == ink) return now(ink);
    return {now(ink), now(*into), across};
}

Inks LoadInks(const json::Value& settings) {
    return {InkOf(settings[L"colour"].AsString()).value_or(Spot::Accent), InkOf(settings[L"gradient"].AsString()),
            settings[kDirection].AsString() == L"horizontal"};
}

void SaveInks(const Inks& inks, json::Value* settings) {
    settings->Set(L"colour", IdOf(inks.ink));
    settings->Set(L"gradient", inks.into ? IdOf(*inks.into) : L"none");
}

void SaveDirection(const Inks& inks, json::Value* settings) { settings->Set(kDirection, inks.across ? L"horizontal" : L"vertical"); }

}  // namespace soundhud::widgets
