#include "widgets/halo_picture.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "widgets/strips.h"

namespace soundhud::widgets {

namespace {

constexpr float kPi = std::numbers::pi_v<float>;

constexpr float kHole = 0.46f;                        // in parts of the radius, as that of the ring
constexpr float kLeastBand = 0.05f, kLeastDips = 1.25f;  // how wide it is in silence, in parts of the radius and in DIPs
constexpr float kReach[] = {1, 0.74f, 0.48f};         // of the layers, in parts of the height
constexpr float kStrength[] = {0.22f, 0.36f, 1};  // each over the one before
constexpr float kHeightEvery = 11;                    // DIPs along the outside
constexpr int kLeastHeights = 7, kMostHeights = 13;
constexpr float kDirectionsOfPixel = 3;               // so many to a pixel along the outside
constexpr float kRelief = 1.3f, kCurve = 1.4f;        // see Raise

float Covered(float inside) { return std::clamp(inside + 0.5f, 0.0f, 1.0f); }

// At the top and at the bottom the heights go on with those of the other side, which are the same backwards.
size_t Beyond(int i, int count) { return static_cast<size_t>(std::clamp(i < 0 ? -1 - i : i >= count ? 2 * count - 1 - i : i, 0, count - 1)); }

}  // namespace

int HaloPicture::HeightsOf(float scale, int width, int height) {
    return std::clamp(static_cast<int>(std::lround(kPi * std::min(width, height) / 2 / (kHeightEvery * scale))), kLeastHeights, kMostHeights);
}

void HaloPicture::Measure(float scale, float seam, int width, int height) {
    width_ = width;
    height_ = height;
    scale_ = scale;
    seam_ = seam;
    const float edge = seam > 0 ? kSeamWidth * scale : 0, outer = std::max(0.5f, std::min(width, height) / 2.0f - edge);
    const float hole = outer * kHole;
    circle_ = std::min(outer, hole + std::max(kLeastBand * outer, kLeastDips * scale));
    room_ = outer - circle_;
    directions_.resize(static_cast<size_t>(std::clamp(static_cast<int>(kPi * outer * kDirectionsOfPixel), 16, 60000)));
    reach_.resize(directions_.size() + 1);
    places_.clear();
    for (int y = 0; y < height; ++y)
        for (int x = width / 2; x < width; ++x) {
            const float dx = x + 0.5f - width / 2.0f, dy = y + 0.5f - height / 2.0f, away = std::sqrt(dx * dx + dy * dy);
            if (away < hole - edge - 0.5f || away > outer + edge + 0.5f) continue;
            const float turn = std::atan2(std::max(dx, 0.0f), -dy) / kPi;  // 0 at the top, 1 at the bottom
            const int direction = std::clamp(static_cast<int>(turn * directions_.size()), 0, static_cast<int>(directions_.size()) - 1);
            const uint32_t row = static_cast<uint32_t>(y) * width;
            places_.push_back({.pixel = row + x, .twin = row + (width - 1 - x), .away = away, .clear = Covered(away - hole),
                               .dark = edge > 0 ? Covered(away - hole + edge) : 0, .direction = static_cast<uint16_t>(direction)});
        }
}

// Music has something of everything at any time, so its heights are much alike, and round a circle they would be a plain ring.
// Here what is higher than those beside it stands out more, and what is lower falls back; none and all of it stay as they are.
void HaloPicture::Raise(const std::vector<float>& heights) {
    const int count = static_cast<int>(heights.size());
    raised_.resize(heights.size());
    for (int i = 0; i < count; ++i) {
        const auto height = [&](int k) { return heights[Beyond(k, count)]; };
        const float beside = (height(i - 2) + height(i - 1) + height(i + 1) + height(i + 2)) / 4;
        raised_[i] = std::pow(std::clamp(heights[i] + (heights[i] - beside) * kRelief, 0.0f, 1.0f), kCurve);
    }
}

void HaloPicture::Paint(const std::vector<float>& heights, const Shade& ink, float seam, float scale, ui::Pixels& out) {
    if (width_ != out.width || height_ != out.height || scale_ != scale || seam_ != seam) Measure(scale, seam, out.width, out.height);
    Raise(heights);

    // A curve that goes near the heights and not through them has no corner anywhere, and never reaches beyond them.
    const int count = static_cast<int>(raised_.size()), directions = static_cast<int>(directions_.size());
    const auto height = [&](int i) { return raised_[Beyond(i, count)]; };
    for (int i = 0; i <= directions; ++i) {
        const float at = static_cast<float>(i) / directions * count - 0.5f, whole = std::floor(at), t = at - whole, u = 1 - t;
        const int k = static_cast<int>(whole);
        reach_[i] = (u * u * u * height(k - 1) + (3 * t * t * t - 6 * t * t + 4) * height(k) + (3 * u * u * u - 6 * u * u + 4) * height(k + 1) +
                     t * t * t * height(k + 2)) / 6 * room_;
    }
    float most = 0;
    for (int i = 0; i < directions; ++i) {
        Direction& d = directions_[i];
        const float reach = (reach_[i] + reach_[i + 1]) / 2, slope = (reach_[i + 1] - reach_[i]) * directions / kPi;
        for (int k = 0; k < kLayers; ++k) {
            d.edge[k] = circle_ + reach * kReach[k];
            const float steep = slope * kReach[k] / d.edge[k];
            d.upright[k] = 1 / std::sqrt(1 + steep * steep);
        }
        const float down = (i + 0.5f) / directions, aside = std::sin(kPi * down) / 2;
        d.right = ink.At(ink.across ? 0.5f + aside : down);
        d.left = ink.across ? ink.At(0.5f - aside) : d.right;
        most = std::max(most, d.edge[0]);
    }

    std::fill_n(out.data.begin(), static_cast<size_t>(out.width) * out.height, 0u);
    const float edge = seam > 0 ? kSeamWidth * scale : 0;
    const auto byte = [](float v) { return static_cast<uint32_t>(v * 255 + 0.5f); };
    for (const Place& p : places_) {
        if (p.away > most + edge + 0.5f) continue;
        const Direction& d = directions_[p.direction];
        float through = 1, dark = 0;
        for (int k = 0; k < kLayers; ++k) {
            const float inside = (d.edge[k] - p.away) * d.upright[k];
            through *= 1 - Covered(inside) * kStrength[k];
            // A pale layer has a pale seam.
            if (edge > 0) dark = std::max(dark, Covered(inside + edge) * kStrength[k]);
        }
        const float covered = (1 - through) * p.clear;
        dark *= p.dark * seam;
        const auto pixel = [&](const ui::Color& color) {
            const float a = covered * color.a;
            return byte(a + dark * (1 - a)) << 24 | byte(color.r * a) << 16 | byte(color.g * a) << 8 | byte(color.b * a);
        };
        out.data[p.pixel] = pixel(d.right);
        out.data[p.twin] = ink.across ? pixel(d.left) : out.data[p.pixel];
    }
}

}  // namespace soundhud::widgets
