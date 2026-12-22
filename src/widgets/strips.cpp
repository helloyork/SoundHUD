#include "widgets/strips.h"

#include <algorithm>
#include <cmath>

namespace soundhud::widgets {

namespace {

float SmoothStep(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

// As std::min and std::max, but by value: with references the compiler does not take several numbers at once.
float Least(float a, float b) { return b < a ? b : a; }
float Most(float a, float b) { return a < b ? b : a; }

// Adds what a stretch covers of each pixel of a column.
void Cover(std::vector<float>& pixels, float from, float to, float weight) {
    from = std::max(from, 0.0f);
    to = std::min(to, static_cast<float>(pixels.size()));
    if (from >= to) return;
    const int first = static_cast<int>(from), last = std::min(static_cast<int>(to), static_cast<int>(pixels.size()) - 1);
    if (first == last) {
        pixels[first] += (to - from) * weight;
        return;
    }
    pixels[first] += (first + 1 - from) * weight;
    for (int i = first + 1; i < last; ++i) pixels[i] += weight;
    pixels[last] += (to - last) * weight;
}

uint32_t Byte(float v) { return static_cast<uint32_t>(std::clamp(v, 0.0f, 1.0f) * 255 + 0.5f); }

}  // namespace

void Strips::Begin(int width, int height) {
    width_ = width;
    height_ = height;
    for (auto* v : {&solid, &pale, &seam, &paleSeam, &mark, &markSeam}) v->resize(static_cast<size_t>(width) * kAcross);
    for (auto* v : {&solidIn_, &paleIn_, &seamIn_, &paleSeamIn_, &markIn_, &markSeamIn_, &glowIn_}) v->resize(static_cast<size_t>(height));
    for (auto* v : {&red_, &green_, &blue_, &alpha_, &faded_, &lit_}) v->resize(static_cast<size_t>(height));
    rows_.resize(static_cast<size_t>(height));
    columns_.resize(static_cast<size_t>(width));
    column_.resize(static_cast<size_t>(height));
}

void Strips::Widen(const std::vector<float>& high, const std::vector<float>& low, float radius, std::vector<Stretch>* out) {
    constexpr int kBlock = 256;  // places at a time, with above and below apart, so that the compiler takes several at once
    const int n = static_cast<int>(high.size()), reach = static_cast<int>(radius * kAcross);
    float from[kBlock], to[kBlock];
    for (int start = 0; start < n; start += kBlock) {
        const int many = std::min(kBlock, n - start);
        const float *const above = high.data() + start, *const below = low.data() + start;
        for (int i = 0; i < many; ++i) from[i] = above[i] - radius, to[i] = below[i] + radius;
        for (int d = 1; d <= reach; ++d) {
            const float dx = static_cast<float>(d) / kAcross, dy = std::sqrt(std::max(0.0f, radius * radius - dx * dx));
            const int first = std::min(std::max(0, d - start), many), last = std::min(many, n - d - start);  // what has a place that far to its left, and to its right
            for (int i = first; i < many; ++i) from[i] = Least(from[i], above[i - d] - dy);
            for (int i = first; i < many; ++i) to[i] = Most(to[i], below[i - d] + dy);
            for (int i = 0; i < last; ++i) from[i] = Least(from[i], above[i + d] - dy);
            for (int i = 0; i < last; ++i) to[i] = Most(to[i], below[i + d] + dy);
        }
        for (int i = 0; i < many; ++i) (*out)[start + i] = {from[i], to[i]};
    }
}

// Points of one curve are never further apart than the pen reaches, so what lies within a distance of it is one stretch of
// each column. Going on by a small step from where the last one came to is going that much further from the curve: two round
// pens one after the other are one as large as both. So each step looks only at the columns right beside.
void Strips::Shine(float reach) {
    const size_t width = static_cast<size_t>(width_);
    above_.resize(width * (kSteps + 1));
    below_.resize(width * (kSteps + 1));
    for (size_t x = 0; x < width; ++x) {
        float from = solid[x * kAcross].from, to = solid[x * kAcross].to;
        for (size_t i = x * kAcross + 1; i < (x + 1) * kAcross; ++i) {
            from = std::min(from, solid[i].from);
            to = std::max(to, solid[i].to);
        }
        above_[x] = from;
        below_[x] = to;
    }
    reach_ = std::max(reach, 0.01f);
    const float step = reach_ / kSteps;
    for (int k = 0; k < kSteps; ++k) {
        const float* const __restrict high = above_.data() + k * width;
        const float* const __restrict low = below_.data() + k * width;
        float* const __restrict higher = above_.data() + (k + 1) * width;
        float* const __restrict lower = below_.data() + (k + 1) * width;
        for (size_t x = 0; x < width; ++x) higher[x] = high[x] - step, lower[x] = low[x] + step;
        for (size_t d = 1; d <= static_cast<size_t>(step) && d < width; ++d) {
            const float up = std::sqrt(step * step - static_cast<float>(d * d));
            for (size_t x = d; x < width; ++x) {
                higher[x] = Least(higher[x], high[x - d] - up);
                lower[x] = Most(lower[x], low[x - d] + up);
            }
            for (size_t x = 0; x + d < width; ++x) {
                higher[x] = Least(higher[x], high[x + d] - up);
                lower[x] = Most(lower[x], low[x + d] + up);
            }
        }
    }
}

// How strong the light is in the first `rows` pixels of a column.
void Strips::Light(int x, const Look& look, int rows) {
    const size_t width = static_cast<size_t>(width_);
    const auto row = [rows](float y) { return std::clamp(static_cast<int>(std::ceil(y - 0.5f)), 0, rows); };  // the first at or below it
    const auto strength = [&look](int k) {
        const float left = 1 - static_cast<float>(k) / kSteps;
        return look.glow * left * left;
    };
    std::fill(glowIn_.begin(), glowIn_.begin() + rows, 0.0f);
    std::fill(glowIn_.begin() + row(above_[x]), glowIn_.begin() + std::max(row(above_[x]), row(below_[x])), look.glow);
    for (int k = 0; k < kSteps; ++k) {
        const float before = strength(k), after = strength(k + 1);
        const auto ramp = [&](float from, float to, int first, int last) {  // from the height nearer to the line to the other
            const float each = (after - before) / (to - from), start = before + (0.5f - from) * each;
            for (int y = first; y < last; ++y) glowIn_[y] = start + each * static_cast<float>(y);
        };
        const float up = above_[k * width + x], higher = above_[(k + 1) * width + x], down = below_[k * width + x], lower = below_[(k + 1) * width + x];
        ramp(up, higher, row(higher), row(up));
        ramp(down, lower, row(down), row(lower));
    }
    for (int y = 0; y < rows; ++y) glowIn_[y] *= lit_[y];
}

float Strips::Along(int x, const Look& look, int width) {
    const float from = look.fadeOut / 2, to = static_cast<float>(width) - look.fadeIn / 2;
    return std::clamp((static_cast<float>(x) + 0.5f - from) / std::max(to - from, 1.0f), 0.0f, 1.0f);
}

void Strips::Fill(const Look& look, ui::Pixels& out) {
    if (look.shade.across)
        for (int x = 0; x < out.width; ++x) columns_[x] = look.shade.At(Along(x, look, out.width));
    if (look.marks || look.glow > 0 || look.paleFrom != look.paleTo) FillRichly(look, out);
    else FillPlainly(look, out);
}

void Strips::FillPlainly(const Look& look, ui::Pixels& out) {
    const int width = out.width, height = out.height;
    const bool across = look.shade.across;
    for (int y = 0; !across && y < height; ++y) rows_[y] = look.shade.At(std::clamp(std::fabs(look.base - y - 0.5f) / std::max(look.room, 1.0f), 0.0f, 1.0f));
    const bool paled = look.pale > 0, seamed = look.seam > 0;
    constexpr float kWeight = 1.0f / kAcross;
    for (int x = 0; x < width; ++x) {
        for (auto* v : {&solidIn_, &paleIn_, &seamIn_}) std::fill(v->begin(), v->end(), 0.0f);
        for (int i = x * kAcross; i < (x + 1) * kAcross; ++i) {
            const auto cover = [&](std::vector<float>& pixels, Stretch s) {
                if (!look.reflect) return Cover(pixels, s.from, s.to, kWeight);
                // Both halves meet in the middle. Where they reach into each other, it counts once.
                const float middle = height / 2.0f;
                s.to = std::min(s.to, middle);
                Cover(pixels, s.from, s.to, kWeight);
                Cover(pixels, height - s.to, height - s.from, kWeight);
            };
            cover(solidIn_, solid[i]);
            if (paled) cover(paleIn_, pale[i]);
            if (seamed) cover(seamIn_, seam[i]);
        }
        float shown = 1;
        if (look.fadeOut > 0) shown *= SmoothStep((x + 0.5f) / look.fadeOut);
        if (look.fadeIn > 0) shown *= SmoothStep((width - x - 0.5f) / look.fadeIn);
        uint32_t* pixel = out.data.data() + x;
        for (int y = 0; y < height; ++y, pixel += width) {
            const ui::Color& color = across ? columns_[x] : rows_[y];
            const float solidly = std::min(solidIn_[y], 1.0f);
            const float ink = (solidly + (1 - solidly) * std::min(paleIn_[y], 1.0f) * look.pale) * color.a * shown;
            const float dark = std::min(seamIn_[y], 1.0f) * look.seam * shown * (1 - ink);
            if (ink + dark <= 0) {
                *pixel = 0;
                continue;
            }
            *pixel = Byte(ink + dark) << 24 | Byte(color.r * ink) << 16 | Byte(color.g * ink) << 8 | Byte(color.b * ink);
        }
    }
}

// One colour for these rows.
void Strips::Paint(const ui::Color& color, int first, int last) {
    std::fill(red_.begin() + first, red_.begin() + last, color.r);
    std::fill(green_.begin() + first, green_.begin() + last, color.g);
    std::fill(blue_.begin() + first, blue_.begin() + last, color.b);
    std::fill(alpha_.begin() + first, alpha_.begin() + last, color.a);
}

void Strips::FillRichly(const Look& look, ui::Pixels& out) {
    const int width = out.width, height = out.height;
    // Of a picture that is the same below its middle the upper half is worked out, and the other is that one upside down.
    const int rows = look.reflect ? (height + 1) / 2 : height;
    const bool across = look.shade.across;
    for (int y = 0; y < rows; ++y) {
        const float at = static_cast<float>(y) + 0.5f;
        if (!across) {
            const ui::Color color = look.shade.At(std::clamp(std::fabs(look.base - at) / std::max(look.room, 1.0f), 0.0f, 1.0f));
            red_[y] = color.r, green_[y] = color.g, blue_[y] = color.b, alpha_[y] = color.a;
        }
        faded_[y] = look.paleFrom == look.paleTo ? 1 : std::clamp((at - look.paleTo) / (look.paleFrom - look.paleTo), 0.0f, 1.0f);
        // Light that ended at the edge of the picture would show where that is. So it is gone when it gets there.
        lit_[y] = look.glow > 0 ? SmoothStep(3 * std::min(at, static_cast<float>(height) - at) / reach_) : 0;
    }
    constexpr float kWeight = 1.0f / kAcross;
    const bool paled = look.pale > 0, seamed = look.seam > 0, paleSeamed = seamed && paled && look.paleSeam > 0, marked = look.marks.has_value();
    const float middle = static_cast<float>(height) / 2;
    for (int x = 0; x < width; ++x) {
        float top = static_cast<float>(rows), bottom = 0;  // of everything in this column
        const auto cover = [&](bool there, std::vector<float>& pixels, const std::vector<Stretch>& stretches) {
            std::fill(pixels.begin(), pixels.begin() + rows, 0.0f);
            if (!there) return;
            for (int i = x * kAcross; i < (x + 1) * kAcross; ++i) {
                Stretch s = stretches[i];
                if (look.reflect) s.to = std::min(s.to, middle);
                if (s.from >= s.to) continue;
                Cover(pixels, s.from, s.to, kWeight);
                top = std::min(top, s.from);
                bottom = std::max(bottom, s.to);
            }
        };
        cover(true, solidIn_, solid);
        cover(paled, paleIn_, pale);
        cover(seamed, seamIn_, seam);
        cover(paleSeamed, paleSeamIn_, paleSeam);
        cover(marked, markIn_, mark);
        cover(marked && seamed, markSeamIn_, markSeam);
        if (look.glow > 0) {
            Light(x, look, rows);
            top = std::min(top, above_[static_cast<size_t>(kSteps) * width_ + x]);
            bottom = std::max(bottom, below_[static_cast<size_t>(kSteps) * width_ + x]);
        } else {
            std::fill(glowIn_.begin(), glowIn_.begin() + rows, 0.0f);
        }
        float shown = 1;
        if (look.fadeOut > 0) shown *= SmoothStep((x + 0.5f) / look.fadeOut);
        if (look.fadeIn > 0) shown *= SmoothStep((width - x - 0.5f) / look.fadeIn);

        const int first = std::clamp(static_cast<int>(std::floor(top)), 0, rows);
        // In the middle, where the two halves meet, the lower one covers as much of the row as the upper one.
        const int last = std::clamp(static_cast<int>(std::ceil(bottom)), first, rows);
        if (look.reflect && height % 2)
            for (auto* v : {&solidIn_, &paleIn_, &seamIn_, &paleSeamIn_, &markIn_, &markSeamIn_}) (*v)[rows - 1] *= 2;
        std::fill(column_.begin(), column_.begin() + first, 0u);
        std::fill(column_.begin() + last, column_.begin() + rows, 0u);
        if (across) Paint(columns_[x], first, last);
        const ui::Color markColor = look.marks ? look.marks->At(Along(x, look, width)) : ui::Color{};
        const float markRed = markColor.r, markGreen = markColor.g, markBlue = markColor.b, markAlpha = markColor.a;
        const float *const __restrict solidIn = solidIn_.data(), *const __restrict paleIn = paleIn_.data(), *const __restrict seamIn = seamIn_.data(),
                    *const __restrict paleSeamIn = paleSeamIn_.data(), *const __restrict markIn = markIn_.data(), *const __restrict markSeamIn = markSeamIn_.data(),
                    *const __restrict glow = glowIn_.data(), *const __restrict red = red_.data(), *const __restrict green = green_.data(),
                    *const __restrict blue = blue_.data(), *const __restrict alpha = alpha_.data(), *const __restrict faded = faded_.data();
        uint32_t* const __restrict column = column_.data();
        for (int y = first; y < last; ++y) {
            // From the top: a mark, the shape, half of the seam of both, the light and what is paler, the rest of the seam.
            // With all of the seam over the light, the line would be cut off from it on black; with all of it under the
            // light, there would be hardly anything to see of a white line on white.
            const float over = Least(markIn[y], 1.0f) * markAlpha * shown;
            const float shape = Least(solidIn[y], 1.0f) * alpha[y] * shown * (1 - over);
            const float round = Least(seamIn[y] + markSeamIn[y], 1.0f) * look.seam * shown, half = round / 2;
            const float open = (1 - over - shape) * (1 - half);
            const float soft = (1 - (1 - Least(paleIn[y], 1.0f) * faded[y] * look.pale) * (1 - glow[y])) * alpha[y] * shown * open;
            const float rest = Most(half / (1 - half), Least(paleSeamIn[y], 1.0f) * faded[y] * look.paleSeam * look.seam * shown);
            const float ink = shape + soft, all = over + ink, dark = (1 - over - shape) * half + (open - soft) * rest;
            const int a = static_cast<int>((all + dark) * 255 + 0.5f), r = static_cast<int>((red[y] * ink + markRed * over) * 255 + 0.5f),
                      g = static_cast<int>((green[y] * ink + markGreen * over) * 255 + 0.5f), b = static_cast<int>((blue[y] * ink + markBlue * over) * 255 + 0.5f);
            column[y] = static_cast<uint32_t>(a << 24 | r << 16 | g << 8 | b);
        }
        uint32_t* pixel = out.data.data() + x;
        for (int y = 0; y < rows; ++y, pixel += width) *pixel = column[y];
        for (int y = height - rows - 1; y >= 0; --y, pixel += width) *pixel = column[y];
    }
}

}  // namespace soundhud::widgets
