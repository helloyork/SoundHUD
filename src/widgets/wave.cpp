#include "widgets/wave.h"

#include <algorithm>
#include <cmath>

namespace soundhud::widgets {

namespace {

constexpr double kLeastSigma = 1.5, kMostSigma = 12;  // cells

}  // namespace

Wave::Wave(double seconds)
    : kept_(static_cast<int64_t>(std::ceil(seconds * kCellsPerSecond)) + 2 * kMostReach),
      heights_(static_cast<size_t>(kept_ + 2 * kMostReach)),
      smoothed_(heights_.size()) {
    SetSmoothing(0.4f);
}

void Wave::Restart() {
    playhead_.Restart();
    next_ = 0;
    std::fill(heights_.begin(), heights_.end(), 0.0f);
    std::fill(smoothed_.begin(), smoothed_.end(), 0.0f);
}

void Wave::Hold(const std::vector<float>& heights, double edge) {
    Restart();
    next_ = static_cast<int64_t>(heights.size());
    for (int64_t cell = std::max<int64_t>(0, next_ - kept_); cell < next_; ++cell) Slot(heights_, cell) = heights[static_cast<size_t>(cell)];
    heard_ = static_cast<double>(next_);
    playhead_.Hold(edge);
    Smooth(next_ - kept_, next_ + kMostReach);
}

void Wave::SetSmoothing(float smoothing) {
    const double sigma = kLeastSigma * std::pow(kMostSigma / kLeastSigma, std::clamp(smoothing, 0.0f, 1.0f));
    const int reach = std::min(static_cast<int>(std::ceil(sigma * 3)), kMostReach);
    std::vector<float> weights(static_cast<size_t>(reach) + 1);
    double sum = 0;
    for (int i = 0; i <= reach; ++i) sum += (i ? 2 : 1) * std::exp(-i * i / (2 * sigma * sigma));
    for (int i = 0; i <= reach; ++i) weights[i] = static_cast<float>(std::exp(-i * i / (2 * sigma * sigma)) / sum);
    if (weights == weights_) return;
    weights_ = std::move(weights);
    reach_ = reach;
    Smooth(next_ - kept_, next_ + kMostReach);
}

float& Wave::Slot(std::vector<float>& values, int64_t cell) const {
    const int64_t n = static_cast<int64_t>(values.size());
    return values[static_cast<size_t>(((cell % n) + n) % n)];
}

// Cells that have not come yet count as silence. When they come they only add to this.
void Wave::Smooth(int64_t from, int64_t to) {
    const auto height = [&](int64_t cell) { return cell >= next_ - kept_ && cell < next_ ? Slot(heights_, cell) : 0.0f; };
    for (int64_t cell = from; cell < to; ++cell) {
        float sum = height(cell) * weights_[0];
        for (int i = 1; i <= reach_; ++i) sum += (height(cell - i) + height(cell + i)) * weights_[i];
        Slot(smoothed_, cell) = std::min(sum, 1.0f);
    }
}

void Wave::Follow(const audio::Ring& ring, audio::Ticks now) {
    const bool first = !playhead_.Started();
    playhead_.Follow(ring, now);
    if (first) heard_ = playhead_.Clock();

    const int64_t known = ring.End() / kCellFrames;  // only whole cells: a height is final
    if (known <= next_) return;
    const int64_t from = next_;
    // After a long pause the ring is full of silence, or we were not called for long. What is too old is not needed.
    next_ = std::max(next_, known - kept_);
    audio::Frame frames[kCellFrames];
    for (; next_ < known; ++next_) {
        ring.Read(next_ * kCellFrames, frames, kCellFrames);
        const float height = HeightOf(LevelOf(frames, kCellFrames));
        Slot(heights_, next_) = height;
        if (height > 0) heard_ = static_cast<double>(next_);
    }
    Smooth(std::max(from, known - kept_) - reach_, known + kMostReach);
}

float Wave::Smoothed(int64_t cell) const {
    if (cell < next_ - kept_ + kMostReach || cell >= next_ + kMostReach) return 0;
    return Slot(const_cast<std::vector<float>&>(smoothed_), cell);
}

float Wave::At(double moment) const {
    // The height of a cell is that of its middle.
    const double at = moment - 0.5, cell = std::floor(at);
    const float t = static_cast<float>(at - cell);
    const int64_t i = static_cast<int64_t>(cell);
    return Smoothed(i) * (1 - t) + Smoothed(i + 1) * t;
}

float Wave::Most(double from, double to) const {
    float most = std::max(At(from), At(to));
    for (int64_t i = static_cast<int64_t>(std::ceil(from - 0.5)); i + 0.5 < to; ++i) most = std::max(most, Smoothed(i));
    return most;
}

double Wave::QuietFor() const {
    return playhead_.Started() ? std::max(0.0, playhead_.Clock() - heard_) / kCellsPerSecond : 0;
}

}  // namespace soundhud::widgets
