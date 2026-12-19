#include "widgets/playhead.h"

#include <algorithm>
#include <cmath>

namespace soundhud::widgets {

namespace {

// Further apart than this, in cells, the clock and the picture have nothing to do with each other any more: the
// sound has begun anew after a pause, or the computer was asleep.
constexpr double kJump = 5;
// Smaller differences are made up for over about this long, which changes the speed by too little to see.
constexpr double kCatchUp = 2;  // seconds

}  // namespace

void Playhead::Follow(const audio::Ring& ring, audio::Ticks now) {
    const double at = static_cast<double>(ring.PositionAt(now)) / kCellFrames;
    const double passed = started_ ? static_cast<double>(now - last_) / audio::kSecond : 0;
    const double expected = at_ + passed * kCellsPerSecond;
    last_ = now;
    if (!started_ || std::fabs(at - expected) > kJump) at_ = at;
    else at_ = std::max(at_, expected + (at - expected) * std::min(1.0, passed / kCatchUp));
    started_ = true;
}

void Playhead::Hold(double moment) {
    started_ = true;
    at_ = moment + kBehind;
}

int64_t Playhead::End(const audio::Ring& ring, audio::Ticks now) const {
    return std::min(static_cast<int64_t>(std::floor(Moment() * kCellFrames)), ring.EdgeAt(now));
}

}  // namespace soundhud::widgets
