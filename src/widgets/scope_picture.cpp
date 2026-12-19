#include "widgets/scope_picture.h"

#include <algorithm>
#include <cmath>

namespace soundhud::widgets {

namespace {

constexpr float kEnds = 20, kMostEnds = 0.08f;  // DIPs in which it fades at either end, and no more than this share of the width

}  // namespace

void ScopePicture::Paint(const Scope& scope, const ScopeLook& look, float scale, ui::Pixels& out) {
    if (out.width <= 0 || out.height <= 0) return;
    const int places = out.width * Strips::kAcross;
    strips_.Begin(out.width, out.height);
    high_.resize(static_cast<size_t>(places));
    low_.resize(static_cast<size_t>(places));

    const float pen = std::max(1.0f, look.lineWidth * scale) / 2, seam = look.seam > 0 ? kSeamWidth * scale : 0;
    const float middle = out.height / 2.0f, room = std::max(0.0f, middle - pen - seam);
    const auto y = [&](float v) { return middle - std::clamp(v, -1.0f, 1.0f) * room; };
    const double frames = scope.Length() / places;  // to a place
    float before = y(scope.At(0));
    for (int i = 0; i < places; ++i) {
        const float after = y(scope.At(static_cast<double>(i + 1) / places));
        float high = std::min(before, after), low = std::max(before, after);
        // In a small picture several frames meet in one place, and the greatest of them must not be missed.
        for (double k = 1; k < frames; ++k) {
            const float v = y(scope.Nearest((i + k / frames) / places));
            high = std::min(high, v);
            low = std::max(low, v);
        }
        high_[i] = high;
        low_[i] = low;
        before = after;
    }
    Strips::Widen(high_, low_, pen, &strips_.solid);
    if (seam > 0) Strips::Widen(high_, low_, pen + seam, &strips_.seam);
    const float ends = std::min(kEnds * scale, kMostEnds * out.width);
    strips_.Fill({.shade = look.ink, .base = middle, .room = room, .seam = look.seam, .fadeOut = ends, .fadeIn = ends}, out);
}

}  // namespace soundhud::widgets
