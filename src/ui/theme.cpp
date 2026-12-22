#include "ui/theme.h"

#include <windows.h>

#include <algorithm>
#include <cmath>

#include "ui/oklab.h"

namespace soundhud::ui {

namespace {

float Luminance(Color c) { return 0.2126f * Linear(c.r) + 0.7152f * Linear(c.g) + 0.0722f * Linear(c.b); }

}  // namespace

float Contrast(Color a, Color b) {
    const float x = Luminance(a), y = Luminance(b);
    return (std::max(x, y) + 0.05f) / (std::min(x, y) + 0.05f);
}

Color Lighten(Color c, float by) {
    Lab lab = ToLab(c);
    lab.l = std::min(1.0f, lab.l + by);
    return FromLab(lab, c.a);
}

Color InkOnLight(Color c) {
    // What has no colour becomes the ink that words are written in. What has some keeps it, as light as it can still be seen:
    // so the less colour there is, the darker it is.
    constexpr float kDark = 0.27f, kContrast = 3.3f, kLeast = 0.02f, kColoured = 0.07f;
    const LCh own = ToLCh(ToLab(c));
    const float coloured = SmoothStep((own.c - kLeast) / (kColoured - kLeast));
    // A yellow that is only made darker is olive. Dark yellows in nature are orange and brown.
    LCh ink{own.l, own.c, WarmWhenDark(own.h)};
    float most = std::min(own.l, 0.75f), least = 0.2f;
    if (Contrast(FromLab(ToLab(LCh{most, own.c, ink.h})), theme::kLight) < kContrast) {
        for (int i = 0; i < 12; ++i) {
            const float middle = (least + most) / 2;
            (Contrast(FromLab(ToLab(LCh{middle, own.c, ink.h})), theme::kLight) < kContrast ? most : least) = middle;
        }
        ink.l = least;
    }
    ink.l = std::min(ink.l, kDark + (ink.l - kDark) * coloured);
    return FromLab(ToLab(ink), c.a);
}

Color InkOnDark(Color c) {
    constexpr float kContrast = 5.5f;  // as of the accent that is there for this, AccentColors::bright
    const Color body = theme::kBody.Alpha(1);
    if (Contrast(c, body) >= kContrast) return c;
    float least = 0, most = 1;
    for (int i = 0; i < 12; ++i) {
        const float middle = (least + most) / 2;
        (Contrast(Lighten(c, middle), body) < kContrast ? least : most) = middle;
    }
    return Lighten(c, most);
}

namespace theme {

namespace {

struct System {
    Color accent;
    bool animations = true;
    bool operator==(const System&) const = default;
};

System ReadSystem() {
    System s;
    // AccentPalette holds the accent's eight shades as RGBA, lightest first; the fourth is the accent
    // itself, the colour UISettings reports as Accent. DWM's AccentColor is not a substitute: it
    // follows the title-bar colour, which can be set apart from the accent.
    BYTE palette[32];
    DWORD size = sizeof(palette);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Accent",
                     L"AccentPalette", RRF_RT_REG_BINARY, nullptr, palette, &size) == ERROR_SUCCESS &&
        size >= 16)
        s.accent = {palette[12] / 255.0f, palette[13] / 255.0f, palette[14] / 255.0f, 1};
    else
        s.accent = Rgb(0x0078D4);  // the Windows default blue
    BOOL on = TRUE;
    if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &on, 0)) s.animations = on != FALSE;
    return s;
}

System g_system;
AccentColors g_accent;
bool g_read = false;

}  // namespace

AccentColors MakeAccent(Color accent) {
    const Color body = kBody.Alpha(1), white = White(1);
    // People choose navy, and black, for an accent. Lift it until it can be told from a dark body.
    auto lifted = [&](float by, float contrast) {
        while (by < 1 && Contrast(Lighten(accent, by), body) < contrast) by += 0.02f;
        return by > 0 ? Lighten(accent, by) : accent;
    };
    AccentColors a;
    a.fill = lifted(0, 2.2f);
    a.bright = lifted(0.10f, 5.5f);
    // White where it can be read at all, as Windows does it: dark text only on yellows and pastels.
    a.onFill = Contrast(white, a.fill) >= 2.2f ? white : Rgb(0x15161A);
    a.onLight = InkOnLight(accent);
    return a;
}

const AccentColors& Accent() {
    if (!g_read) Refresh();
    return g_accent;
}

bool Refresh() {
    const System now = ReadSystem();
    const bool changed = !g_read || now != g_system;
    g_system = now;
    g_accent = MakeAccent(now.accent);
    g_read = true;
    return changed;
}

void SetAccent(Color accent) {
    if (!g_read) Refresh();
    g_system.accent = accent;
    g_accent = MakeAccent(accent);
}

void SetAnimations(bool on) {
    if (!g_read) Refresh();
    g_system.animations = on;
}

float Seconds(float seconds) {
    if (!g_read) Refresh();
    return g_system.animations ? seconds : 0;
}

}  // namespace theme

}  // namespace soundhud::ui
