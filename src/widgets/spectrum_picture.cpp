#include "widgets/spectrum_picture.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace soundhud::widgets {

namespace {

constexpr float kFill = 0.5f;          // what is under the line, at the top of the picture: from there it fades out
constexpr float kPaleSeam = 0.6f;      // the dark that makes it seen on white, in parts of the seam: more would turn colours grey
constexpr float kGlow = 0.5f;          // the light of the line, right beside it
constexpr float kGlowReach = 8, kGlowOfHeight = 0.16f;  // DIPs from its edge to where it is gone, and no more than this part of the height
constexpr float kPointEvery = 6;       // DIPs between two points of the line
constexpr int kLeastPoints = 16, kMostPoints = 96;
constexpr float kBarOfPitch = 0.68f;   // the rest is the gap
constexpr float kMostRounding = 3;     // DIPs
constexpr float kMark = 2;             // DIPs, how thick a mark is
constexpr float kMarkGap = 1.5f;       // DIPs between a mark and a bar that is as high
constexpr float kMarkWhite = 0.55f;    // how much paler it is than the top of the bars
constexpr float kMarkBlack = 0.4f;     // and how much darker on a light background
constexpr float kMarkLands = 0.04f;    // of the height: below this it gets thinner, until there is none
constexpr float kGround = 0.67f;       // of the height, where the bars with a reflection stand
constexpr float kReflected = 0.6f;     // of the height of a bar
constexpr float kReflection = 0.45f;   // how strong it is right below the bar
constexpr float kHole = 0.46f;         // of the ring, in parts of its radius
constexpr float kLeastPitch = 3;       // DIPs, at the foot of the bars of the ring

constexpr float kPi = std::numbers::pi_v<float>;

// Bars are whole pixels wide and equally far apart, so that all of them look the same.
struct Bars {
    int count, pitch, bar, left;
};
Bars BarsIn(const SpectrumLook& look, int width) {
    const Columns columns = ColumnsIn(look.bars, width, 3);
    Bars b{.count = columns.count, .pitch = columns.pitch};
    b.bar = std::max(1, b.pitch < 3 ? b.pitch - 1 : static_cast<int>(std::lround(b.pitch * kBarOfPitch)));
    b.left = (width - b.pitch * b.count + (b.pitch - b.bar)) / 2;
    return b;
}
float SeamOf(const Bars& bars, const SpectrumLook& look, float scale) {
    return look.seam > 0 ? std::min(kSeamWidth * scale, std::max(0.5f, (bars.pitch - bars.bar) / 2.0f)) : 0;
}

// Calls `at` for each place across a bar whose middle is at x: with the place, and with how far above its end a cap this
// round goes there. `wider`: with a seam of this width round it.
template <class At>
void Across(float x, float half, float radius, float wider, size_t places, At at) {
    const float reach = half + wider, round = radius + wider;
    const int a = std::max(0, static_cast<int>(std::ceil((x - reach) * Strips::kAcross - 0.5f)));
    const int b = std::min(static_cast<int>(places), static_cast<int>(std::ceil((x + reach) * Strips::kAcross - 0.5f)));
    for (int i = a; i < b; ++i) {
        const float beyond = std::max(0.0f, std::fabs((i + 0.5f) / Strips::kAcross - x) - (half - radius));
        at(i, std::sqrt(std::max(0.0f, round * round - beyond * beyond)));
    }
}

// Bars from `base` up, and down as well if they are mirrored, the highest `room` pixels long, with round ends beyond that.
void Trace(const std::vector<float>& heights, const Bars& bars, bool mirrored, float base, float room, float radius, float seam, Strips& to) {
    std::ranges::fill(to.solid, Strips::Stretch{});
    std::ranges::fill(to.seam, Strips::Stretch{});
    const float half = bars.bar / 2.0f;
    for (int n = 0; n < bars.count && n < static_cast<int>(heights.size()); ++n) {
        const float up = heights[n] * room, x = static_cast<float>(bars.left + n * bars.pitch) + half;
        const auto draw = [&](std::vector<Strips::Stretch>& stretches, float wider) {
            Across(x, half, radius, wider, stretches.size(), [&](int i, float cap) { stretches[i] = {base - up - cap, (mirrored ? base + up : base) + cap}; });
        };
        draw(to.solid, 0);
        if (seam > 0) draw(to.seam, seam);
    }
}

CellsLook CellsOf(const SpectrumLook& look) {
    return {.round = look.style == SpectrumStyle::Dots, .columns = look.bars, .mirrored = look.mirrored, .ink = look.ink, .seam = look.seam, .onLight = look.onLight};
}

struct Ring {
    int bars = 0;
    float foot = 0, radius = 0, room = 0;  // where the bars begin, half of their width, and how long the longest is; pixels
};
Ring RingIn(const SpectrumLook& look, float scale, int width, int height) {
    const float seam = look.seam > 0 ? kSeamWidth * scale : 0, outer = std::min(width, height) / 2.0f - seam;
    const float around = 2 * kPi * outer * kHole;
    Ring r;
    r.bars = std::max(1, std::min(look.bars, static_cast<int>(around / (kLeastPitch * scale))));
    if (look.mirrored) r.bars = std::max(2, r.bars / 2 * 2);
    r.radius = std::min(around / static_cast<float>(r.bars) * kBarOfPitch, 0.22f * outer) / 2;
    r.foot = outer * kHole + r.radius;
    r.room = std::max(0.0f, outer - r.foot - r.radius);
    return r;
}

uint32_t Byte(float v) { return static_cast<uint32_t>(std::clamp(v, 0.0f, 1.0f) * 255 + 0.5f); }

}  // namespace

int SpectrumPicture::BandsIn(const SpectrumLook& look, float scale, int width, int height) {
    if (width <= 0 || height <= 0) return 1;
    switch (look.style) {
    case SpectrumStyle::Bars:
    case SpectrumStyle::Peaks:
    case SpectrumStyle::Reflection: return BarsIn(look, width).count;
    case SpectrumStyle::Segments:
    case SpectrumStyle::Dots: return CellsPicture::ColumnsOf(CellsOf(look), scale, width, height);
    case SpectrumStyle::Line: return std::clamp(static_cast<int>(std::lround(width / scale / kPointEvery)), kLeastPoints, kMostPoints);
    case SpectrumStyle::Ring: return RingIn(look, scale, width, height).bars / (look.mirrored ? 2 : 1);
    case SpectrumStyle::Halo: return HaloPicture::HeightsOf(scale, width, height);
    }
    return 1;
}

void SpectrumPicture::Paint(const std::vector<float>& heights, const std::vector<float>& marks, const SpectrumLook& look, float scale, ui::Pixels& out) {
    if (out.width <= 0 || out.height <= 0 || heights.empty()) return;
    switch (look.style) {
    case SpectrumStyle::Bars: return PaintBars(heights, look, scale, out);
    case SpectrumStyle::Peaks: return PaintPeaks(heights, marks, look, scale, out);
    case SpectrumStyle::Segments:
    case SpectrumStyle::Dots: return cells_.Paint(heights, CellsOf(look), scale, out);
    case SpectrumStyle::Reflection: return PaintReflection(heights, look, scale, out);
    case SpectrumStyle::Line: return PaintLine(heights, look, scale, out);
    case SpectrumStyle::Ring: return PaintRing(heights, look, scale, out);
    case SpectrumStyle::Halo: return halo_.Paint(heights, look.ink, look.seam, scale, out);
    }
}

void SpectrumPicture::PaintBars(const std::vector<float>& heights, const SpectrumLook& look, float scale, ui::Pixels& out) {
    const Bars bars = BarsIn(look, out.width);
    const float radius = std::min(bars.bar / 2.0f, kMostRounding * scale), seam = SeamOf(bars, look, scale);
    const float base = look.mirrored ? out.height / 2.0f : out.height - seam - radius;
    const float room = std::max(0.0f, base - seam - radius);
    strips_.Begin(out.width, out.height);
    Trace(heights, bars, look.mirrored, base, room, radius, seam, strips_);
    strips_.Fill({.shade = look.ink, .base = base, .room = room, .seam = look.seam}, out);
}

// Bars that leave room for the marks above the highest.
void SpectrumPicture::PaintPeaks(const std::vector<float>& heights, const std::vector<float>& marks, const SpectrumLook& look, float scale, ui::Pixels& out) {
    const Bars bars = BarsIn(look, out.width);
    const float half = bars.bar / 2.0f, radius = std::min(half, kMostRounding * scale), seam = SeamOf(bars, look, scale);
    const float thick = std::max(1.0f, kMark * scale), gap = std::max(1.0f, kMarkGap * scale), rounding = std::min(half, thick / 2);
    const float base = look.mirrored ? out.height / 2.0f : out.height - seam - radius;
    const float room = std::max(0.0f, base - seam - radius - gap - thick);
    strips_.Begin(out.width, out.height);
    Trace(heights, bars, look.mirrored, base, room, radius, seam, strips_);
    std::ranges::fill(strips_.mark, Strips::Stretch{});
    std::ranges::fill(strips_.markSeam, Strips::Stretch{});
    for (int n = 0; n < bars.count && n < static_cast<int>(heights.size()); ++n) {
        const float at = std::max(heights[n], n < static_cast<int>(marks.size()) ? marks[n] : 0.0f), there = std::min(1.0f, at / kMarkLands);
        if (there <= 0) continue;
        const float x = static_cast<float>(bars.left + n * bars.pitch) + half, middle = base - at * room - radius - gap - thick / 2, flat = thick / 2 - rounding;
        const auto draw = [&](std::vector<Strips::Stretch>& to, float wider) {
            Across(x, half, rounding, wider, to.size(), [&](int i, float cap) { to[i] = {middle - (flat + cap) * there, middle + (flat + cap) * there}; });
        };
        draw(strips_.mark, 0);
        if (seam > 0) draw(strips_.markSeam, seam);
    }
    // Each as its own bar is, and where that gets another colour upwards, all as the highest would be at its top.
    const auto pale = [&look](const ui::Color& c) { return look.onLight ? ui::Mix(c, ui::Black(c.a), kMarkBlack) : ui::Mix(c, ui::White(c.a), kMarkWhite); };
    const Shade tops = look.ink.across ? Shade(pale(look.ink.ink), pale(*look.ink.into), true) : Shade(pale(look.ink.At(1)));
    strips_.Fill({.shade = look.ink, .base = base, .room = room, .seam = look.seam, .reflect = look.mirrored,
                  .marks = tops}, out);
}

void SpectrumPicture::PaintReflection(const std::vector<float>& heights, const SpectrumLook& look, float scale, ui::Pixels& out) {
    const Bars bars = BarsIn(look, out.width);
    const float half = bars.bar / 2.0f, radius = std::min(half, kMostRounding * scale), seam = SeamOf(bars, look, scale);
    // Both have flat feet, whole pixels apart, so that the ground is one straight line.
    const float gap = std::max(1.0f, std::round(kMarkGap * scale)), ground = std::round(kGround * out.height), below = ground + gap;
    const float base = ground - radius, room = std::max(0.0f, base - seam - radius);
    strips_.Begin(out.width, out.height);
    for (auto* v : {&strips_.solid, &strips_.seam, &strips_.pale, &strips_.paleSeam}) std::ranges::fill(*v, Strips::Stretch{});
    for (int n = 0; n < bars.count && n < static_cast<int>(heights.size()); ++n) {
        const float up = heights[n] * room, x = static_cast<float>(bars.left + n * bars.pitch) + half;
        const auto draw = [&](std::vector<Strips::Stretch>& to, std::vector<Strips::Stretch>& reflected, float wider) {
            Across(x, half, radius, wider, to.size(), [&](int i, float cap) {
                to[i] = {base - up - cap, ground + wider};
                reflected[i] = {below - wider, below + radius + up * kReflected + cap};
            });
        };
        draw(strips_.solid, strips_.pale, 0);
        if (seam > 0) draw(strips_.seam, strips_.paleSeam, seam);
    }
    strips_.Fill({.shade = look.ink, .base = base, .room = room, .pale = kReflection, .seam = look.seam, .paleFrom = below,
                  .paleTo = static_cast<float>(out.height), .paleSeam = kPaleSeam}, out);
}

void SpectrumPicture::PaintLine(const std::vector<float>& heights, const SpectrumLook& look, float scale, ui::Pixels& out) {
    const float pen = std::max(1.0f, look.lineWidth * scale) / 2, seam = look.seam > 0 ? kSeamWidth * scale : 0;
    const float border = pen + seam, middle = out.height / 2.0f, base = look.mirrored ? middle : out.height - border;
    const float room = std::max(0.0f, base - border);
    const int n = static_cast<int>(heights.size()), places = out.width * Strips::kAcross;
    strips_.Begin(out.width, out.height);
    // A curve through all points that never goes beyond them: level at each that is higher or lower than both beside it.
    slopes_.resize(heights.size());
    for (int i = 0; i < n; ++i) {
        const float before = i ? heights[i] - heights[i - 1] : 0, after = i + 1 < n ? heights[i + 1] - heights[i] : 0;
        slopes_[i] = before * after > 0 ? 2 * before * after / (before + after) : 0;
    }
    line_.resize(static_cast<size_t>(places));
    for (int i = 0; i < places; ++i) {
        const float at = std::clamp((i + 0.5f) / places * n - 0.5f, 0.0f, static_cast<float>(n - 1));
        const int k = std::min(static_cast<int>(at), std::max(0, n - 2)), next = std::min(k + 1, n - 1);
        const float t = at - k, t2 = t * t, t3 = t2 * t;
        const float height = heights[k] * (2 * t3 - 3 * t2 + 1) + slopes_[k] * (t3 - 2 * t2 + t) + heights[next] * (3 * t2 - 2 * t3) + slopes_[next] * (t3 - t2);
        line_[i] = base - height * room;
    }
    Strips::Widen(line_, line_, pen, &strips_.solid);
    if (seam > 0) Strips::Widen(line_, line_, pen + seam, &strips_.seam);
    for (int i = 0; i < places; ++i) strips_.pale[i] = strips_.paleSeam[i] = {line_[i], base};
    strips_.Shine(std::min(kGlowReach * scale, kGlowOfHeight * out.height));
    strips_.Fill({.shade = look.ink, .base = base, .room = room, .pale = kFill, .seam = look.seam, .reflect = look.mirrored, .paleFrom = base - std::max(room, 1.0f),
                  .paleTo = base, .paleSeam = kPaleSeam, .glow = kGlow}, out);
}

void SpectrumPicture::PaintRing(const std::vector<float>& heights, const SpectrumLook& look, float scale, ui::Pixels& out) {
    const Ring ring = RingIn(look, scale, out.width, out.height);
    const float seam = look.seam > 0 ? kSeamWidth * scale : 0;
    // The round foot of a bar is round its middle here, and the head round that of the longest one at most.
    if (const Round now{out.width, out.height, ring.bars, seam}; now != round_) {
        round_ = now;
        places_.clear();
        const float each = 2 * kPi / ring.bars, reach = ring.radius + seam + 0.5f;
        for (int y = 0; y < out.height; ++y)
            for (int x = 0; x < out.width; ++x) {
                const float dx = x + 0.5f - out.width / 2.0f, dy = y + 0.5f - out.height / 2.0f, far = std::sqrt(dx * dx + dy * dy);
                if (far < ring.foot - reach || far > ring.foot + ring.room + reach) continue;
                float angle = std::atan2(dx, -dy);  // from the top, the way the clock goes
                if (angle < 0) angle += 2 * kPi;
                const int bar = std::min(static_cast<int>(angle / each), ring.bars - 1);
                const float off = angle - (bar + 0.5f) * each, aside = far * std::sin(off), along = far * std::cos(off) - ring.foot;
                const float from = along < 0 ? std::sqrt(aside * aside + along * along) : std::fabs(aside);
                if (from > reach) continue;
                places_.push_back({static_cast<uint32_t>(y * out.width + x), static_cast<uint16_t>(bar), along, aside * aside,
                                   std::clamp(ring.radius - from + 0.5f, 0.0f, 1.0f), seam > 0 ? std::clamp(ring.radius + seam - from + 0.5f, 0.0f, 1.0f) : 0});
            }
    }
    colors_.resize(static_cast<size_t>(ring.bars));
    tips_.resize(static_cast<size_t>(ring.bars));
    const int bands = static_cast<int>(heights.size());
    for (int i = 0; i < ring.bars; ++i) {
        const float around = (i + 0.5f) / ring.bars;
        // From the left to the right, or down from the top on either side: so it closes without a break.
        colors_[i] = look.ink.At(look.ink.across ? (1 + std::sin(2 * kPi * around)) / 2 : 1 - std::fabs(2 * around - 1));
        tips_[i] = heights[std::min(look.mirrored && i >= ring.bars / 2 ? ring.bars - 1 - i : i, bands - 1)] * ring.room;
    }
    std::ranges::fill(out.data, 0u);
    for (const Place& p : places_) {
        const float beyond = p.along - tips_[p.bar];
        float solid = p.solid, dark = p.dark;
        if (beyond > 0) {
            if (beyond > ring.radius + seam + 0.5f) continue;
            const float from = std::sqrt(beyond * beyond + p.aside);
            solid = std::clamp(ring.radius - from + 0.5f, 0.0f, 1.0f);
            dark = seam > 0 ? std::clamp(ring.radius + seam - from + 0.5f, 0.0f, 1.0f) : 0;
        }
        const ui::Color& color = colors_[p.bar];
        const float ink = solid * color.a, edge = dark * look.seam * (1 - ink);
        out.data[p.pixel] = Byte(ink + edge) << 24 | Byte(color.r * ink) << 16 | Byte(color.g * ink) << 8 | Byte(color.b * ink);
    }
}

}  // namespace soundhud::widgets
