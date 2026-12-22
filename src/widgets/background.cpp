#include "widgets/background.h"

namespace soundhud::widgets {

const wchar_t* IdOf(Backing backing) {
    switch (backing) {
    case Backing::None: return L"none";
    case Backing::Dark: return L"dark";
    case Backing::Light: return L"light";
    case Backing::Clear: return L"clear";
    case Backing::Tint: return L"tint";
    case Backing::Gradient: return L"gradient";
    case Backing::Outline: return L"outline";
    case Backing::Cover: return L"cover";
    }
    return L"none";
}

Str NameOf(Backing backing) {
    switch (backing) {
    case Backing::None: return Str::BackgroundNone;
    case Backing::Dark: return Str::BackgroundDark;
    case Backing::Light: return Str::BackgroundLight;
    case Backing::Clear: return Str::BackgroundTranslucent;
    case Backing::Tint: return Str::BackgroundTinted;
    case Backing::Gradient: return Str::BackgroundGradient;
    case Backing::Outline: return Str::BackgroundOutline;
    case Backing::Cover: return Str::BackgroundCover;
    }
    return Str::BackgroundNone;
}

Backing LoadBacking(const json::Value& value) {
    if (value.AsBool(false)) return Backing::Dark;
    const std::wstring id = value.AsString();
    for (const Backing backing : kBackings)
        if (id == IdOf(backing)) return backing;
    return Backing::None;
}

Ground GroundOf(Backing backing) {
    switch (backing) {
    case Backing::None: return Ground::Screen;
    case Backing::Clear:
    case Backing::Outline: return Ground::Glass;
    case Backing::Light: return Ground::Light;
    case Backing::Dark:
    case Backing::Tint:
    case Backing::Gradient:
    case Backing::Cover: return Ground::Dark;
    }
    return Ground::Screen;
}

const Palette& PaletteOf(Ground ground) {
    using namespace ui;
    // On the screen nobody knows what is behind a disc, so it is solid. On a card it is a little of white or of black, and goes
    // with the colour of the card.
    static constexpr Palette kScreen{White(1), White(0.86f), White(0.34f), Rgb(0x1D1F23), White(0.62f), theme::kOff};
    static constexpr Palette kDark{White(1), White(0.66f), White(0.16f), White(0.034f), White(0.62f), theme::kOff};
    static constexpr Palette kLight{Rgb(0x1A1C21), Black(0.62f), Black(0.13f), Black(0.06f), Black(0.58f), Rgb(0xC42B3C)};
    return NeedsEdge(ground) ? kScreen : ground == Ground::Light ? kLight : kDark;
}

}  // namespace soundhud::widgets
