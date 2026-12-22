#include "widgets/cells_picture.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace soundhud::widgets {

namespace {

constexpr float kMostUnused = 0.03f;  // of the width

// Flat cells.
constexpr float kLeastWide = 7, kLeastHigh = 5, kMostHigh = 9;  // DIPs from one to the next
constexpr float kHighOfWide = 0.72f;
constexpr float kGap = 0.2f, kMostGap = 2.5f;  // in parts of the lesser of both, and in DIPs
constexpr float kRounding = 1.5f;              // DIPs
// Points, in parts of the distance from one to the next.
constexpr float kLeastPitch = 7;  // DIPs
constexpr float kPoint = 0.37f, kFaintPoint = 0.17f;
constexpr int kLeastRows = 4, kLeastRowsMirrored = 3;  // of all, and of each half

constexpr float kSeam = 1.25f;  // DIPs, and no more than half of the gap

// A cell that is off. On a background a trace of white, or of black on a light one; without one there may be anything behind it,
// and a grey that is between black and white can just be seen on both.
constexpr ui::Color kOffOnDark = ui::White(0.075f), kOffOnLight = ui::Black(0.07f), kOffAlone{0.5f, 0.5f, 0.5f, 0.17f};

struct Ink {  // premultiplied
    float r = 0, g = 0, b = 0, a = 0;
};
Ink Of(const ui::Color& c) { return {c.r * c.a, c.g * c.a, c.b * c.a, c.a}; }
Ink Between(const Ink& a, const Ink& b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t}; }

// So much of a pixel in this colour, and the dark of the seam under it.
uint32_t Pack(const Ink& ink, float covered, float dark) {
    const float a = ink.a * covered;
    const auto byte = [](float v) { return static_cast<uint32_t>(v * 255 + 0.5f); };
    return byte(a + dark * (1 - a)) << 24 | byte(ink.r * covered) << 16 | byte(ink.g * covered) << 8 | byte(ink.b * covered);
}

float Covered(float inside) { return std::clamp(inside + 0.5f, 0.0f, 1.0f); }  // by a shape whose edge is so many pixels away

}  // namespace

Columns ColumnsIn(int wanted, int width, int least) {
    const int count = std::clamp(wanted, 1, std::max(1, width / least));
    Columns c{.count = count, .pitch = std::max(1, width / count)};
    if (static_cast<float>(width - c.pitch * count) > kMostUnused * static_cast<float>(width)) {
        c.pitch = std::max(least, static_cast<int>(std::lround(static_cast<float>(width) / count)));
        c.count = std::max(1, width / c.pitch);
    }
    return c;
}

CellsPicture::Grid CellsPicture::GridOf(const CellsLook& look, float scale, int width, int height) {
    const int room = std::max(1, look.mirrored ? height / 2 : height);
    const auto pixels = [scale](float dips) { return std::max(1, static_cast<int>(std::lround(dips * scale))); };
    Grid g;
    Columns columns = ColumnsIn(look.columns, width, std::max(3, pixels(look.round ? kLeastPitch : kLeastWide)));
    if (look.round) {
        // Square, so where there is not height enough for a few rows of points this large they are smaller, and there are more.
        const int rows = std::min(look.mirrored ? kLeastRowsMirrored : kLeastRows, std::max(1, room / 3));
        if (columns.pitch * rows > room) {
            columns.pitch = std::clamp(room / rows, 1, columns.pitch);
            columns.count = std::max(1, width / columns.pitch);
        }
        g.high = columns.pitch;
    } else {
        // About as high as they look right, and such that the rows fill the height as well as they can.
        const float right = std::clamp(kHighOfWide * columns.pitch, kLeastHigh * scale, kMostHigh * scale);
        const int from = std::max(3, static_cast<int>(std::ceil(right * 0.9f))), to = std::max(from, static_cast<int>(std::ceil(right * 1.2f)));
        float best = 1e9f;
        for (int high = from; high <= to; ++high) {
            const float wrong = static_cast<float>(room % high) + std::fabs(high - right);
            if (high > room || wrong >= best) continue;
            best = wrong;
            g.high = high;
        }
        if (!g.high) g.high = room;
    }
    g.wide = columns.pitch;
    g.columns = columns.count;
    g.rows = std::max(1, room / g.high);
    g.left = (width - g.columns * g.wide) / 2;
    g.foot = look.mirrored ? room : height;
    return g;
}

int CellsPicture::ColumnsOf(const CellsLook& look, float scale, int width, int height) { return GridOf(look, scale, width, height).columns; }

void CellsPicture::Shape(const CellsLook& look, float scale) {
    const size_t pixels = static_cast<size_t>(grid_.wide) * grid_.high;
    for (auto* v : {&solid_, &dark_, &faint_, &from_}) v->assign(pixels, 0.0f);
    off_.resize(pixels);
    const int lesser = std::min(grid_.wide, grid_.high);
    if (look.round) {
        const float solid = kPoint * lesser, seam = look.seam > 0 ? std::min(kSeam * scale, lesser / 2.0f - solid) : 0;
        for (int y = 0; y < grid_.high; ++y)
            for (int x = 0; x < grid_.wide; ++x) {
                const size_t i = static_cast<size_t>(y) * grid_.wide + x;
                const float dx = x + 0.5f - grid_.wide / 2.0f, dy = y + 0.5f - grid_.high / 2.0f;
                from_[i] = std::sqrt(dx * dx + dy * dy);
                solid_[i] = Covered(solid - from_[i]);
                dark_[i] = seam > 0 ? Covered(solid + seam - from_[i]) : 0;
                faint_[i] = Covered(std::max(0.5f, kFaintPoint * lesser) - from_[i]);
            }
        return;
    }
    // The gap is whole pixels, half of it on either side as far as that goes: so the edges are sharp.
    const int gap = lesser < 4 ? 1 : std::max(2, static_cast<int>(std::lround(std::min(kGap * lesser, kMostGap * scale))));
    const int before = gap / 2;
    const float wide = static_cast<float>(std::max(1, grid_.wide - gap)), high = static_cast<float>(std::max(1, grid_.high - gap));
    const float round = std::min({kRounding * scale, wide / 2, high / 2}), seam = look.seam > 0 ? std::min(kSeam * scale, static_cast<float>(before)) : 0;
    for (int y = 0; y < grid_.high; ++y)
        for (int x = 0; x < grid_.wide; ++x) {
            const float dx = std::fabs(x + 0.5f - before - wide / 2) - (wide / 2 - round), dy = std::fabs(y + 0.5f - before - high / 2) - (high / 2 - round);
            const float outside = std::sqrt(std::max(dx, 0.0f) * std::max(dx, 0.0f) + std::max(dy, 0.0f) * std::max(dy, 0.0f)) + std::min(std::max(dx, dy), 0.0f) - round;
            const size_t i = static_cast<size_t>(y) * grid_.wide + x;
            solid_[i] = faint_[i] = Covered(-outside);
            dark_[i] = seam > 0 ? Covered(seam - outside) : 0;
        }
}

void CellsPicture::Paint(const std::vector<float>& heights, const CellsLook& look, float scale, ui::Pixels& out) {
    if (const Grid grid = GridOf(look, scale, out.width, out.height); grid != grid_ || look.round != round_ || scale != scale_ || look.seam != seam_) {
        grid_ = grid;
        round_ = look.round;
        scale_ = scale;
        seam_ = look.seam;
        Shape(look, scale);
    }
    const auto [columns, rows, wide, high, left, foot] = grid_;
    const size_t cell = static_cast<size_t>(wide) * high;
    const bool across = look.ink.across;
    const int colors = across ? columns : rows;
    const auto color = [&](int i) { return Of(look.ink.At(colors > 1 ? static_cast<float>(i) / (colors - 1) : 0)); };
    lit_.resize(cell * colors);
    const Ink off = Of(look.seam > 0 ? kOffAlone : look.onLight ? kOffOnLight : kOffOnDark);
    for (size_t i = 0; i < cell; ++i) off_[i] = Pack(off, faint_[i], 0);
    for (int k = 0; k < colors; ++k) {
        const Ink ink = color(k);
        for (size_t i = 0; i < cell; ++i) lit_[k * cell + i] = Pack(ink, solid_[i], dark_[i] * look.seam);
    }

    std::fill_n(out.data.begin(), static_cast<size_t>(out.width) * out.height, 0u);
    const auto line = [&](int column, int row, int y) {  // where a line of pixels of a cell begins
        return out.data.data() + static_cast<size_t>(foot - (row + 1) * high + y) * out.width + left + column * wide;
    };
    const float point = kPoint * wide, faint = std::max(0.5f, kFaintPoint * wide), seam = std::min(kSeam * scale, wide / 2.0f - point);
    for (int n = 0; n < columns && n < static_cast<int>(heights.size()); ++n) {
        const float reached = std::clamp(heights[n], 0.0f, 1.0f) * rows;
        for (int row = 0; row < rows; ++row) {
            const float part = std::clamp(reached - row, 0.0f, 1.0f);
            if (part == 0 || part == 1) {
                const uint32_t* const pixels = part == 0 ? off_.data() : lit_.data() + (across ? n : row) * cell;
                for (int y = 0; y < high; ++y) std::memcpy(line(n, row, y), pixels + static_cast<size_t>(y) * wide, static_cast<size_t>(wide) * sizeof(uint32_t));
                continue;
            }
            // Between the two: a flat one gets brighter, a point brighter and larger.
            const float lit = look.round ? part * (2 - part) : part * part * (3 - 2 * part), radius = faint + (point - faint) * part;
            const Ink ink = Between(off, color(across ? n : row), lit);
            for (int y = 0; y < high; ++y) {
                uint32_t* const to = line(n, row, y);
                const size_t first = static_cast<size_t>(y) * wide;
                for (int x = 0; x < wide; ++x) {
                    const float solid = look.round ? Covered(radius - from_[first + x]) : solid_[first + x];
                    const float dark = look.seam <= 0 ? 0 : (look.round ? Covered(radius + seam - from_[first + x]) : dark_[first + x]) * look.seam * lit;
                    to[x] = Pack(ink, solid, dark);
                }
            }
        }
    }
    if (!look.mirrored) return;
    for (int y = 0; y < out.height / 2; ++y)
        std::memcpy(out.data.data() + static_cast<size_t>(out.height - 1 - y) * out.width, out.data.data() + static_cast<size_t>(y) * out.width,
                    static_cast<size_t>(out.width) * sizeof(uint32_t));
}

}  // namespace soundhud::widgets
