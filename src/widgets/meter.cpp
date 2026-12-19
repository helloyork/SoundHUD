#include "widgets/meter.h"

#include <algorithm>
#include <cmath>

#include "widgets/level.h"

namespace soundhud::widgets {

namespace {

constexpr double kOver = 0.13;        // seconds: nine tenths of a sound that begins are there after 0.3
constexpr int64_t kMostPieces = 2000;  // what is older is over, and has been forgotten by now

float Decibels(double square) { return square > 0 ? std::max(kSilenceDb, static_cast<float>(10 * std::log10(square))) : kSilenceDb; }

}  // namespace

void Meter::Follow(const audio::Ring& ring, int64_t end) {
    const int64_t known = end / kPiece;
    if (!started_) next_ = known;
    started_ = true;
    static const double kTake = 1 - std::exp(-0.001 / kOver);
    static const float kDown = std::pow(10.0f, -kPeakFalls / 20 / 1000);
    audio::Frame frames[kPiece];
    for (next_ = std::max(next_, known - kMostPieces); next_ < known; ++next_) {
        ring.Read(next_ * kPiece, frames, kPiece);
        double square[2] = {};
        float peak[2] = {};
        for (const audio::Frame& f : frames) {
            square[0] += static_cast<double>(f.left) * f.left;
            square[1] += static_cast<double>(f.right) * f.right;
            peak[0] = std::max(peak[0], std::fabs(f.left));
            peak[1] = std::max(peak[1], std::fabs(f.right));
        }
        for (int c = 0; c < 2; ++c) {
            Channel& channel = channels_[c];
            channel.square += (2 * square[c] / kPiece - channel.square) * kTake;
            if (channel.square < 1e-12) channel.square = 0;  // far below silence, where numbers become slow to work with
            if (next_ - channel.since > static_cast<int64_t>(kHold * 1000)) channel.peak *= kDown;
            if (peak[c] < channel.peak || peak[c] == 0) continue;
            channel.peak = peak[c];
            channel.since = next_;
        }
    }
}

void Meter::Hold(float leftLevel, float rightLevel, float leftPeak, float rightPeak) {
    const auto square = [](float db) { return std::pow(10.0, db / 10.0); };
    channels_[0] = {square(leftLevel), static_cast<float>(std::sqrt(square(leftPeak)))};
    channels_[1] = {square(rightLevel), static_cast<float>(std::sqrt(square(rightPeak)))};
}

float Meter::Level(int channel) const { return Decibels(channels_[channel].square); }
float Meter::Peak(int channel) const { return Decibels(static_cast<double>(channels_[channel].peak) * channels_[channel].peak); }

}  // namespace soundhud::widgets
