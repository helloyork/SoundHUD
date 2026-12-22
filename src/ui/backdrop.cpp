#include "ui/backdrop.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace soundhud::ui {

namespace {

constexpr float kNoColour = 0.02f, kColoured = 0.07f;  // what counts as grey, and from where on all of the colour is there

float Coloured(float chroma) { return SmoothStep((chroma - kNoColour) / (kColoured - kNoColour)); }

// The shade of a colour that is as light as this, and as strong, or less where the colour itself is hardly one. What is between
// yellow and orange has still to become warm, once nothing more is done to the hue.
LCh ShadeOf(const LCh& own, float light, float strong) { return {light, strong * Coloured(own.c), own.h}; }
Lab Warm(const LCh& c) { return ToLab(LCh{c.l, c.c, WarmWhenDark(std::fmod(c.h + 360, 360.0f))}); }
LCh Own(const Color& c) { return ToLCh(ToLab(c)); }

// The shorter way round from one hue to the other, from -180 to 180.
float Turn(float from, float to) { return std::remainder(to - from, 360.0f); }

Tones Edged(Tones tones) {
    const LCh first = ToLCh(tones.stops[0]);
    tones.edge = ToLab(LCh{first.l + 0.11f, first.c * 1.1f, first.h});
    return tones;
}

}  // namespace

Tones Mix(const Tones& a, const Tones& b, float t) {
    Tones tones;
    for (int i = 0; i < Tones::kStops; ++i) tones.stops[i] = Mix(a.stops[i], b.stops[i], t);
    tones.edge = Mix(a.edge, b.edge, t);
    return tones;
}

theme::Paints PaintsOn(const Tones& tones) {
    theme::Paints on{theme::Surface(), theme::Accent()};
    theme::Surfaces& s = on.surfaces;
    s.edge = FromLab(tones.edge);
    s.solid = FromLab(tones.stops[Tones::kStops - 1]);  // the darkest there is
    s.divider = White(0.12f);
    s.control = s.current = White(0.10f);
    s.controlHover = White(0.17f);
    s.controlPress = White(0.08f);
    s.controlEdge = White(0.05f);
    s.hover = White(0.13f);
    s.press = White(0.07f);
    s.rowHover = White(0.08f);
    s.track = White(0.20f);
    s.chosen = White(0.18f);
    s.chosenHover = White(0.24f);
    s.chosenPress = White(0.14f);
    s.chosenEdge = White(0.55f);
    on.accent.fill = on.accent.bright = White(1);
    on.accent.onFill = s.solid;
    return on;
}

Tones SeenThrough(const Tones& tones) {
    constexpr float kMost = 0.33f;
    float lightest = 0;
    for (const Lab& stop : tones.stops) lightest = std::max(lightest, stop.l);
    if (lightest <= kMost) return tones;
    Tones darker = Mix(Tones{}, tones, kMost / lightest);  // from black, so that they stay as strong for how light they are
    darker.edge = tones.edge;
    return darker;
}

Tones DarkTones() {
    Tones tones;
    tones.stops.fill(ToLab(theme::kBody));
    tones.edge = ToLab(Mix(theme::kBody, White(1), theme::kEdge.a));
    return tones;
}

Tones TintOf(const Color& color) {
    // One colour, a little lighter where the light comes from: that is what keeps a large flat area from looking dull.
    constexpr float kLight = 0.325f, kDeep = 0.265f, kStrong = 0.078f;
    const LCh own = Own(color);
    Tones tones;
    for (int i = 0; i < Tones::kStops; ++i) tones.stops[i] = Warm(ShadeOf(own, kLight + (kDeep - kLight) * i / (Tones::kStops - 1), kStrong));
    return Edged(tones);
}

Tones GradientOf(const Color& color, const std::optional<Color>& into) {
    constexpr float kLight = 0.37f, kDeep = 0.225f, kStrong = 0.105f, kStrongDeep = 0.075f;
    constexpr float kNight = 270, kTurn = 62, kClose = 45;  // the hue that dark things lean to, and how far a single colour goes there
    const LCh own = Own(color);
    LCh from = ShadeOf(own, kLight, kStrong), to;
    const bool two = into.has_value();
    if (two) {
        to = ShadeOf(Own(*into), kDeep + 0.03f, kStrongDeep);
        // Grey has no hue: it takes that of the other, and there is no detour on the way.
        if (Coloured(own.c) < 0.05f) from.h = to.h;
        if (Coloured(Own(*into).c) < 0.05f) to.h = from.h;
    } else {
        // As the sky does in the evening: from yellow by way of red, and not of green. What is close to the night already goes
        // past it.
        from.h = WarmWhenDark(from.h);
        const float left = Turn(from.h, kNight), turn = std::fabs(left) < kClose ? (left < 0 ? -kTurn : kTurn) : std::clamp(left, -kTurn, kTurn);
        to = {kDeep, kStrongDeep * Coloured(own.c), from.h + turn};
    }
    // Along the colours between the two and not straight through the grey in the middle of all of them.
    const float turn = Turn(from.h, to.h);
    Tones tones;
    for (int i = 0; i < Tones::kStops; ++i) {
        const float t = static_cast<float>(i) / (Tones::kStops - 1);
        const LCh stop{from.l + (to.l - from.l) * t, from.c + (to.c - from.c) * t, from.h + turn * t};
        tones.stops[i] = two ? Warm(stop) : ToLab(stop);
    }
    return Edged(tones);
}

// ---------------------------------------------------------------- of a cover

namespace {

struct Group {
    Lab middle;
    float share = 0;  // of the picture
};

float Apart(const Lab& x, const Lab& y) { return std::hypot(x.l - y.l, x.a - y.a, x.b - y.b); }

// The colours that most of the picture is close to: from a few that are as far apart as they can be, each moves to the middle of
// those that are closer to it than to any other.
std::vector<Group> GroupsIn(const std::vector<Lab>& all) {
    constexpr int kGroups = 6, kRounds = 8;
    std::vector<Group> groups;
    Lab mean;
    for (const Lab& p : all) mean.l += p.l / all.size(), mean.a += p.a / all.size(), mean.b += p.b / all.size();
    std::vector<float> away(all.size(), 1e9f);
    Lab last = mean;
    for (int k = 0; k < kGroups; ++k) {
        size_t furthest = 0;
        for (size_t i = 0; i < all.size(); ++i) {
            away[i] = std::min(away[i], Apart(all[i], last));
            if (away[i] > away[furthest]) furthest = i;
        }
        if (k && away[furthest] < 0.03f) break;
        // The first one stands for all; the mean itself need not be a colour of the picture.
        last = k ? all[furthest] : mean;
        groups.push_back({last});
    }
    for (int round = 0; round < kRounds; ++round) {
        std::vector<Group> sums(groups.size());
        for (const Lab& p : all) {
            size_t nearest = 0;
            for (size_t k = 1; k < groups.size(); ++k)
                if (Apart(p, groups[k].middle) < Apart(p, groups[nearest].middle)) nearest = k;
            Group& s = sums[nearest];
            s.middle.l += p.l, s.middle.a += p.a, s.middle.b += p.b, s.share += 1;
        }
        for (size_t k = 0; k < groups.size(); ++k)
            if (sums[k].share > 0) groups[k] = {{sums[k].middle.l / sums[k].share, sums[k].middle.a / sums[k].share, sums[k].middle.b / sums[k].share}, sums[k].share / all.size()};
            else groups[k].share = 0;
    }
    return groups;
}

// As dark as a background has to be, and what is lighter in the cover stays lighter than the rest.
Lab Darkened(const Lab& c) {
    constexpr float kLeast = 0.19f, kMost = 0.40f, kMostGrey = 0.31f, kStrong = 0.105f, kPale = 0.055f;
    LCh own = ToLCh(c);
    own.l = kLeast + (kMostGrey + (kMost - kMostGrey) * Coloured(own.c) - kLeast) * SmoothStep((c.l - 0.1f) / 0.75f);
    // Pastels are pale because they are light. As dark as this they would be mud, so they get more than they had, and what has
    // much of it already hardly any less. White is none of them, however cream it may be.
    const float more = kStrong * (1 - std::exp(-own.c / kPale));
    own.c += (more - own.c) * std::max(SmoothStep((own.c - 0.005f) / 0.02f), own.c > kStrong ? 1.0f : 0.0f);
    own.h = WarmWhenDark(own.h);
    return ToLab(own);
}

// The way of a curve that sets out for the middle one and ends at the last: so there is no crease in the middle.
Tones Through(const Lab& first, const Lab& middle, const Lab& last) {
    Tones tones;
    for (int i = 0; i < Tones::kStops; ++i) {
        const float t = static_cast<float>(i) / (Tones::kStops - 1);
        // As much of the middle one as is there at the most, twice what a plain curve through three points has beside it.
        const float half = 2 * t * (1 - t), before = (1 - t) * (1 - t), after = t * t, all = before + after + 1.6f * half;
        const auto mix = [&](float a, float b, float c) { return (a * before + b * 1.6f * half + c * after) / all; };
        const Lab stop{mix(first.l, middle.l, last.l), mix(first.a, middle.a, last.a), mix(first.b, middle.b, last.b)};
        // Half way between two colours that are opposite each other there is grey. It gets some of the colour back.
        const float strong = mix(ToLCh(first).c, ToLCh(middle).c, ToLCh(last).c), left = ToLCh(stop).c;
        const float more = left > 0.001f ? std::min(1 + 0.6f * (strong / left - 1), 4.0f) : 1;
        tones.stops[i] = {stop.l, stop.a * more, stop.b * more};
    }
    return Edged(tones);
}

}  // namespace

std::optional<Tones> TonesOf(const Pixels& cover) {
    std::vector<Lab> all;
    all.reserve(cover.data.size());
    for (const uint32_t p : cover.data) {
        const float a = static_cast<float>(p >> 24);
        if (a < 128) continue;
        all.push_back(ToLab(Color{(p >> 16 & 255) / a, (p >> 8 & 255) / a, (p & 255) / a, 1}));
    }
    if (all.empty()) return {};
    const std::vector<Group> groups = GroupsIn(all);

    // What somebody would name when asked for the colours of the cover: much of it, or not so much of a strong colour. Of black,
    // white and grey there is always some.
    const auto weight = [](const Group& g) { return std::pow(g.share, 0.6f) * (0.16f + std::min(ToLCh(g.middle).c, 0.16f) / 0.16f); };
    const Group* chosen[3] = {};
    int count = 0;
    for (; count < 3; ++count) {
        float best = 0;
        for (const Group& g : groups) {
            // Only what is not like one that is there already, and is more than a speck.
            float far = 1;
            for (int i = 0; i < count; ++i) {
                const Lab other = Darkened(chosen[i]->middle), its = Darkened(g.middle);
                far = std::min(far, Apart(its, other) / 0.12f);
            }
            const float worth = g.share < 0.02f ? 0 : weight(g) * far;
            if (worth > best && (count < 2 || far > 0.35f)) best = worth, chosen[count] = &g;
        }
        if (!chosen[count]) break;
    }
    if (!count) return {};
    constexpr float kFalls = 0.085f;  // so much darker it is at the lower right, at least
    std::vector<Lab> dark;
    for (int i = 0; i < count; ++i) dark.push_back(Darkened(chosen[i]->middle));
    // The light comes from the upper left, as on the other backgrounds.
    std::ranges::sort(dark, [](const Lab& x, const Lab& y) { return x.l > y.l; });
    if (dark.size() == 1) dark.push_back({dark[0].l - kFalls, dark[0].a * 0.8f, dark[0].b * 0.8f});
    // Of a cover in one shade both would be the same, and it would lie there like a sheet of paper.
    if (dark.front().l - dark.back().l < kFalls) dark.back().l = std::max(0.17f, dark.front().l - kFalls);
    if (dark.size() == 2) return Through(dark[0], Mix(dark[0], dark[1], 0.5f), dark[1]);
    return Through(dark[0], dark[1], dark[2]);
}

Tones TonesOfSunset() { return Through(Darkened(ToLab(kSunset[0])), Darkened(ToLab(kSunset[1])), Darkened(ToLab(kSunset[2]))); }

// ---------------------------------------------------------------- as pixels

namespace {

// Between the stop k and the next, on a curve that goes through all of them without a corner (Catmull and Rom's): the eye sees a
// line where a colour begins to change faster.
Lab Between(const Tones& tones, int k, float t) {
    const auto stop = [&](int i) -> const Lab& { return tones.stops[std::clamp(i, 0, Tones::kStops - 1)]; };
    const auto way = [t](float a, float b, float c, float d) { return b + 0.5f * t * (c - a + t * (2 * a - 5 * b + 4 * c - d + t * (3 * (b - c) + d - a))); };
    const Lab &a = stop(k - 1), &b = stop(k), &c = stop(k + 1), &d = stop(k + 2);
    return {way(a.l, b.l, c.l, d.l), way(a.a, b.a, c.a, d.a), way(a.b, b.b, c.b, d.b)};
}

}  // namespace

void PaintBackdrop(const Tones& tones, float radius, float line, Pixels& out) {
    const int width = out.width, height = out.height;
    if (width <= 0 || height <= 0) return;
    // The colour is the same along each diagonal. One after the other in memory, those of a row can be worked on several at once.
    const int ways = width + height;
    std::vector<float> reds(ways), greens(ways), blues(ways);
    // There are fewer colours than that on a large one, and each takes a while.
    constexpr int kSteps = 512;
    std::array<Color, kSteps + 1> colors;
    for (int i = 0; i <= kSteps; ++i) {
        const float at = static_cast<float>(i) / kSteps * (Tones::kStops - 1);
        const int k = std::min(static_cast<int>(at), Tones::kStops - 2);
        colors[i] = FromLab(Between(tones, k, at - k));
    }
    for (int i = 0; i < ways; ++i) {
        const Color& c = colors[static_cast<size_t>((i + 1) * static_cast<float>(kSteps) / ways)];
        reds[i] = c.r * 255, greens[i] = c.g * 255, blues[i] = c.b * 255;
    }
    // Whichever of the two nearest steps, in the proportion in which the colour lies between them: noise that is even in every
    // small area, "interleaved gradient noise".
    const auto fraction = [](float v) { return v - static_cast<float>(static_cast<int>(v)); };
    const auto scattered = [fraction](int x, int y) { return fraction(52.9829189f * fraction(0.06711056f * static_cast<float>(x) + 0.00583715f * static_cast<float>(y))); };
    for (int y = 0; y < height; ++y) {
        const float *red = reds.data() + y, *green = greens.data() + y, *blue = blues.data() + y;
        uint32_t* const row = out.data.data() + static_cast<size_t>(y) * width;
        for (int x = 0; x < width; ++x) {
            const float more = scattered(x, y);
            const int r = static_cast<int>(red[x] + more), g = static_cast<int>(green[x] + more), b = static_cast<int>(blue[x] + more);
            row[x] = 0xFF000000u | static_cast<uint32_t>(r << 16 | g << 8 | b);
        }
    }

    // The line, and the corners.
    const Color edge = FromLab(tones.edge);
    radius = std::clamp(radius, 0.0f, std::min(width, height) / 2.0f);
    const auto finish = [&](int x, int y) {
        const float fromTop = std::min(y + 0.5f, height - y - 0.5f), fromSide = std::min(x + 0.5f, width - x - 0.5f);
        // How far inside the outline it is.
        const float dx = radius - fromSide, dy = radius - fromTop;
        const float inside = dx > 0 && dy > 0 ? radius - std::sqrt(dx * dx + dy * dy) : std::min(fromSide, fromTop);
        const float covered = std::clamp(inside + 0.5f, 0.0f, 1.0f), lined = std::clamp(line - inside + 0.5f, 0.0f, 1.0f), more = scattered(x, y);
        const auto byte = [&](float own, float its) { return static_cast<uint32_t>(std::min(own + (its * 255 - own) * lined + more, 255.0f) * covered); };
        out.data[static_cast<size_t>(y) * width + x] =
            static_cast<uint32_t>(covered * 255 + 0.5f) << 24 | byte(reds[x + y], edge.r) << 16 | byte(greens[x + y], edge.g) << 8 | byte(blues[x + y], edge.b);
    };
    const int corner = static_cast<int>(std::ceil(radius)) + 1, rim = static_cast<int>(std::ceil(line)) + 1;
    for (int y = 0; y < height; ++y) {
        const int in = std::min(y, height - 1 - y) < rim ? width : std::min(y, height - 1 - y) < corner ? std::max(corner, rim) : rim;
        for (int x = 0; x < std::min(in, width); ++x) finish(x, y);
        for (int x = std::max(in, width - in); x < width; ++x) finish(x, y);
    }
}

}  // namespace soundhud::ui
