#include "widgets/spectrum.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

#include "widgets/level.h"

namespace soundhud::widgets {

// ---------------------------------------------------------------- the transform

Fourier::Fourier(int size) : size_(size) {
    for (int i = 1, j = 0; i < size; ++i) {
        int bit = size >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) swaps_.push_back(i), swaps_.push_back(j);
    }
    for (int half = 1; half < size; half *= 2)
        for (int k = 0; k < half; ++k) {
            const double angle = -std::numbers::pi * k / half;
            cos_.push_back(static_cast<float>(std::cos(angle)));
            sin_.push_back(static_cast<float>(std::sin(angle)));
        }
}

// Pairs, then pairs of pairs, and so on. The numbers lie one after the other in each inner loop, so that the compiler
// takes several at once.
void Fourier::Transform(float* re, float* im) const {
    for (size_t i = 0; i < swaps_.size(); i += 2) {
        std::swap(re[swaps_[i]], re[swaps_[i + 1]]);
        std::swap(im[swaps_[i]], im[swaps_[i + 1]]);
    }
    for (int half = 1; half < size_; half *= 2) {
        const float* const __restrict c = cos_.data() + half - 1;
        const float* const __restrict s = sin_.data() + half - 1;
        for (int from = 0; from < size_; from += 2 * half) {
            float* const __restrict ar = re + from;
            float* const __restrict ai = im + from;
            float* const __restrict br = ar + half;
            float* const __restrict bi = ai + half;
            for (int k = 0; k < half; ++k) {
                const float r = br[k] * c[k] - bi[k] * s[k], i = br[k] * s[k] + bi[k] * c[k];
                br[k] = ar[k] - r;
                bi[k] = ai[k] - i;
                ar[k] += r;
                ai[k] += i;
            }
        }
    }
}

// ---------------------------------------------------------------- the spectrum

namespace {

constexpr float kLine = static_cast<float>(audio::kRate) / Spectrum::kLook;  // Hz from one line of the transform to the next
constexpr int kLines = static_cast<int>(Spectrum::kHighest / kLine) + 3;
constexpr int kAhead = 3072;  // frames from the greatest weight to the present

// How much of what lies between two lines counts before this place, for a line at 0: the integral of a triangle
// from -1 to 1 whose top is 1.
float Share(float at) {
    at = std::clamp(at, -1.0f, 1.0f);
    return at < 0 ? (at + 1) * (at + 1) / 2 : 1 - (1 - at) * (1 - at) / 2;
}

}  // namespace

Spectrum::Spectrum() : weights_(kLook), frames_(kLook), re_(kLook), im_(kLook), left_(kLines), right_(kLines) {
    // Two halves of a bell, the one into the past longer than the one towards the present.
    double sum = 0;
    for (int i = 0; i < kLook; ++i) {
        const double at = i + 0.5 - (kLook - kAhead), width = at < 0 ? kLook - kAhead : kAhead;
        weights_[i] = static_cast<float>(0.5 + 0.5 * std::cos(std::numbers::pi * at / width));
        sum += static_cast<double>(weights_[i]) * weights_[i];
    }
    // Such that the lines of a full sine add up to 1. The two channels are transformed as one complex sound, which doubles
    // what is taken apart below.
    const float scale = static_cast<float>(1 / std::sqrt(sum * kLook));
    for (float& w : weights_) w *= scale;
    SetBands(48, FrequencyAxis::Logarithmic);
    SetSmoothing(0.4f);
}

float Spectrum::Begin(int band, int count, FrequencyAxis axis) {
    const float at = static_cast<float>(band) / static_cast<float>(count);
    return axis == FrequencyAxis::Linear ? kHighest * at : kLowest * std::pow(kHighest / kLowest, at);
}

bool Spectrum::SetBands(int count, FrequencyAxis axis) {
    count = std::clamp(count, 1, kMostBands);
    if (count == static_cast<int>(bands_.size()) && axis == axis_) return false;
    axis_ = axis;
    bands_.clear();
    shares_.clear();
    // Between two lines the energy goes over from the one to the other, so that bands narrower than the distance between
    // lines, in the bass, follow each other in a curve and not in steps. What all bands take of a line adds up to 1.
    for (int i = 0; i < count; ++i) {
        const float from = Begin(i, count, axis) / kLine, to = Begin(i + 1, count, axis) / kLine;
        Band band{.first = std::max(1, static_cast<int>(std::floor(from))), .shares = shares_.size()};
        for (int line = band.first; line < kLines && line - 1 < to; ++line) shares_.push_back(Share(to - line) - Share(from - line));
        band.count = static_cast<int>(shares_.size() - band.shares);
        bands_.push_back(band);
    }
    energy_.assign(bands_.size(), 0.0f);
    heights_.assign(bands_.size(), 0.0f);
    fresh_ = true;
    return true;
}

void Spectrum::SetSmoothing(float smoothing) {
    const float s = std::clamp(smoothing, 0.0f, 1.0f);
    rise_ = 0.008f * std::pow(6.0f, s);  // seconds, until a third is left
    fall_ = 3.0f * std::pow(0.08f, s);   // of the whole height in a second: from 210 to 17 dB
}

void Spectrum::Restart() {
    std::ranges::fill(energy_, 0.0f);
    std::ranges::fill(heights_, 0.0f);
    flat_ = true;
    fresh_ = true;
}

void Spectrum::Measure(const audio::Ring& ring, int64_t end) {
    ring.Read(end - kLook, frames_.data(), frames_.size());
    for (int i = 0; i < kLook; ++i) {
        re_[i] = frames_[i].left * weights_[i];
        im_[i] = frames_[i].right * weights_[i];
    }
    fourier_.Transform(re_.data(), im_.data());
    // The left one is the part of it that is symmetric, the right one the rest.
    left_[0] = right_[0] = 0;
    for (int k = 1; k < kLines; ++k) {
        const float a = re_[k], b = im_[k], c = re_[kLook - k], d = im_[kLook - k];
        left_[k] = (a + c) * (a + c) + (b - d) * (b - d);
        right_[k] = (a - c) * (a - c) + (b + d) * (b + d);
    }
    for (size_t i = 0; i < bands_.size(); ++i) {
        const Band& band = bands_[i];
        const float* const shares = shares_.data() + band.shares;
        float left = 0, right = 0;
        for (int k = 0; k < band.count; ++k) {
            left += left_[band.first + k] * shares[k];
            right += right_[band.first + k] * shares[k];
        }
        energy_[i] = std::max(left, right);
    }
}

void Spectrum::Follow(const audio::Ring& ring, int64_t end, double passed, bool sound) {
    if (sound) Measure(ring, end);
    else std::ranges::fill(energy_, 0.0f);
    const float up = fresh_ ? 1 : 1 - std::exp(-static_cast<float>(passed) / rise_), down = fall_ * static_cast<float>(passed);
    fresh_ = false;
    flat_ = true;
    for (size_t i = 0; i < heights_.size(); ++i) {
        const float now = PlaceOf(energy_[i]);
        float& height = heights_[i];
        height = now > height ? height + (now - height) * up : std::max(now, height - down);
        flat_ &= height == 0;
    }
}

// ---------------------------------------------------------------- the marks above it

// Where a mark is follows from when it was let go, and not from where it was in the last picture: so it falls alike however
// often somebody looks.
void SpectrumMarks::Follow(const std::vector<float>& heights, double passed) {
    if (marks_.size() != heights.size()) marks_.assign(heights.size(), {});
    places_.resize(heights.size());
    landed_ = true;
    for (size_t i = 0; i < heights.size(); ++i) {
        Mark& mark = marks_[i];
        mark.age += static_cast<float>(passed);
        const float falls = std::max(0.0f, mark.age - kRest), place = mark.from - kPull / 2 * falls * falls;
        if (place <= heights[i]) mark = {.from = heights[i]};
        places_[i] = std::max(place, heights[i]);
        landed_ &= places_[i] == 0;
    }
}

}  // namespace soundhud::widgets
