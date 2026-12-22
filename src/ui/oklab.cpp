#include "ui/oklab.h"

#include <cmath>
#include <iterator>
#include <numbers>

namespace soundhud::ui {

namespace {

float Encoded(float v) { return v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1 / 2.4f) - 0.055f; }

constexpr float kDegree = std::numbers::pi_v<float> / 180;

}  // namespace

float Linear(float v) { return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f); }

Lab ToLab(Color c) {
    const float r = Linear(c.r), g = Linear(c.g), b = Linear(c.b);
    const float l = std::cbrt(0.4122214708f * r + 0.5363325363f * g + 0.0514459929f * b);
    const float m = std::cbrt(0.2119034982f * r + 0.6806995451f * g + 0.1073969566f * b);
    const float s = std::cbrt(0.0883024619f * r + 0.2817188376f * g + 0.6299787005f * b);
    return {0.2104542553f * l + 0.7936177850f * m - 0.0040720468f * s, 1.9779984951f * l - 2.4285922050f * m + 0.4505937099f * s,
            0.0259040371f * l + 0.7827717662f * m - 0.8086757660f * s};
}

Color FromLab(const Lab& lab, float alpha) {
    float da = lab.a, db = lab.b;
    for (int i = 0;; ++i) {
        if (i == 40) da = db = 0;
        const float x = lab.l + 0.3963377774f * da + 0.2158037573f * db;
        const float y = lab.l - 0.1055613458f * da - 0.0638541728f * db;
        const float z = lab.l - 0.0894841775f * da - 1.2914855480f * db;
        const float l3 = x * x * x, m3 = y * y * y, s3 = z * z * z;
        const float rgb[] = {4.0767416621f * l3 - 3.3077115913f * m3 + 0.2309699292f * s3,
                             -1.2684380046f * l3 + 2.6097574011f * m3 - 0.3413193965f * s3,
                             -0.0041960863f * l3 - 0.7034186147f * m3 + 1.7076147010f * s3};
        const bool shown = std::all_of(std::begin(rgb), std::end(rgb), [](float v) { return v >= -0.001f && v <= 1.001f; });
        if (shown || i >= 40) {
            const auto out = [](float v) { return Encoded(std::clamp(v, 0.0f, 1.0f)); };
            return {out(rgb[0]), out(rgb[1]), out(rgb[2]), alpha};
        }
        da *= 0.95f;
        db *= 0.95f;
    }
}

LCh ToLCh(const Lab& lab) {
    const float hue = std::atan2(lab.b, lab.a) / kDegree;
    return {lab.l, std::hypot(lab.a, lab.b), hue < 0 ? hue + 360 : hue};
}

Lab ToLab(const LCh& lch) { return {lch.l, lch.c * std::cos(lch.h * kDegree), lch.c * std::sin(lch.h * kDegree)}; }

float WarmWhenDark(float hue) {
    constexpr float kFrom = 55, kYellow = 105, kWarm = 72, kTo = 132;  // up to kYellow it goes slowly, and then it catches up
    if (hue <= kFrom || hue >= kTo) return hue;
    if (hue <= kYellow) return kFrom + (hue - kFrom) * (kWarm - kFrom) / (kYellow - kFrom);
    return kWarm + (hue - kYellow) * (kTo - kWarm) / (kTo - kYellow);
}

}  // namespace soundhud::ui
