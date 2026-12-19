#include "widgets/level.h"

#include <algorithm>
#include <cmath>

namespace soundhud::widgets {

float LevelOf(const audio::Frame* frames, size_t count) {
    if (!count) return 0;
    double left = 0, right = 0;
    for (size_t i = 0; i < count; ++i) {
        left += static_cast<double>(frames[i].left) * frames[i].left;
        right += static_cast<double>(frames[i].right) * frames[i].right;
    }
    return static_cast<float>(std::sqrt(2 * std::max(left, right) / static_cast<double>(count)));
}

float HeightOf(float level) {
    if (!(level >= kSilence)) return 0;  // nor what is not a number
    return std::min(1.0f, std::sqrt(level));
}

float PlaceOf(float square) {
    if (!(square > kSilence * kSilence)) return 0;
    return std::clamp(1 - 10 * std::log10(square) / kSilenceDb, 0.0f, 1.0f);
}

}  // namespace soundhud::widgets
