#include "widgets/strips.h"

#include <algorithm>
#include <cmath>

namespace soundhud::widgets {

namespace {

float SmoothStep(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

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
    for (auto* v : {&solid, &pale, &seam}) v->resize(static_cast<size_t>(width) * kAcross);
    for (auto* v : {&solidIn_, &paleIn_, &seamIn_}) v->resize(static_cast<size_t>(height));
    rows_.resize(static_cast<size_t>(height));
}

void Strips::Widen(const std::vector<float>& high, const std::vector<float>& low, float radius, std::vector<Stretch>* out) {
    const int n = static_cast<int>(high.size()), reach = static_cast<int>(radius * kAcross);
    for (int i = 0; i < n; ++i) (*out)[i] = {high[i] - radius, low[i] + radius};
    for (int d = 1; d <= reach; ++d) {
        const float dx = static_cast<float>(d) / kAcross, dy = std::sqrt(std::max(0.0f, radius * radius - dx * dx));
        const auto include = [&](int to, int from) {
            (*out)[to].from = std::min((*out)[to].from, high[from] - dy);
            (*out)[to].to = std::max((*out)[to].to, low[from] + dy);
        };
        for (int i = d; i < n; ++i) include(i, i - d);
        for (int i = 0; i + d < n; ++i) include(i, i + d);
    }
}

void Strips::Fill(const Look& look, ui::Pixels& out) {
    const int width = out.width, height = out.height;
    for (int y = 0; y < height; ++y) rows_[y] = look.shade.At(std::clamp(std::fabs(look.base - y - 0.5f) / std::max(look.room, 1.0f), 0.0f, 1.0f));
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
            const ui::Color& color = rows_[y];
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

}  // namespace soundhud::widgets
