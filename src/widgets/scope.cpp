#include "widgets/scope.h"

#include <algorithm>
#include <cmath>

#include "widgets/level.h"

namespace soundhud::widgets {

namespace {

constexpr float kArmed = 0.06f;    // of the greatest there is: so far below zero it has to have been before it goes up through it
constexpr float kAsGood = 0.02f;   // two places that are so nearly as much like the last picture are the same
constexpr float kKeep = 0.4f;      // of the pictures before the last one in what the next is compared with
constexpr float kFall = 0.25f;     // seconds, until a third is left of a loudness that is over
constexpr float kOtherSide = 4;    // times as much energy as the side that is shown

}  // namespace

Scope::Scope() : points_(kPoints) { SetLength(20); }

void Scope::SetLength(float milliseconds) {
    const double length = std::clamp(milliseconds, kLeastLength, kMostLength) * audio::kRate / 1000.0;
    if (length == length_) return;
    length_ = length;
    const size_t all = static_cast<size_t>(kSearch + std::ceil(length) + 2 * kMargin + 2);
    frames_.assign(all, {});
    sound_.assign(all, 0.0f);
    sums_.assign(all + 1, 0.0);
    last_.clear();
    gain_ = 0;
}

void Scope::Restart() {
    last_.clear();
    level_ = gain_ = 0;
}

// Where in sound_ the middle of the picture is to be, between these two.
double Scope::Trigger(int from, int to) {
    float most = 0;
    for (const float v : sound_) most = std::max(most, std::fabs(v));
    const double every = length_ / kPoints;
    const int wide = std::max(1, static_cast<int>(every));
    // What the sound around `middle` looks like, without what is too quick to hold on to, and how strong that is.
    const auto look = [&](double middle) {
        float strength = 0;
        for (int i = 0; i < kPoints; ++i) {
            const int at = std::clamp(static_cast<int>(middle + (i + 0.5) * every - length_ / 2) - wide / 2, 0, static_cast<int>(sound_.size()) - wide);
            points_[i] = static_cast<float>(sums_[at + wide] - sums_[at]);
            strength += points_[i] * points_[i];
        }
        return std::sqrt(strength);
    };
    double chosen = to;
    float good = -2;
    bool armed = false;
    for (int i = 1; i <= to; ++i) {
        if (sound_[i] < -kArmed * most) armed = true;
        if (!armed || sound_[i] < 0 || sound_[i - 1] >= 0) continue;
        armed = false;
        const double middle = i - 1 + sound_[i - 1] / static_cast<double>(sound_[i - 1] - sound_[i]);
        if (middle < from || middle > to) continue;
        const float strength = look(middle);
        float alike = 0;
        if (!last_.empty() && strength > 0) {
            for (int k = 0; k < kPoints; ++k) alike += points_[k] * last_[k];
            alike /= strength;
        }
        if (alike < good - kAsGood) continue;
        chosen = middle;
        good = std::max(good, alike);
    }
    const float strength = look(chosen);
    if (strength > 0) {
        const bool first = last_.empty();
        if (first) last_.assign(kPoints, 0.0f);
        float all = 0;
        for (int k = 0; k < kPoints; ++k) {
            last_[k] = last_[k] * kKeep + points_[k] / strength;
            all += last_[k] * last_[k];
        }
        all = std::sqrt(all);
        for (float& v : last_) v = all > 0 ? v / all : 0;
    }
    return chosen;
}

void Scope::Follow(const audio::Ring& ring, int64_t end, double passed, bool sound) {
    if (!sound) return Restart();
    const int64_t begin = end - static_cast<int64_t>(frames_.size());
    ring.Read(begin, frames_.data(), frames_.size());
    double left = 0, right = 0;
    for (const audio::Frame& f : frames_) left += f.left * f.left, right += f.right * f.right;
    if (right_ ? left > right * kOtherSide : right > left * kOtherSide) right_ = !right_;
    for (size_t i = 0; i < frames_.size(); ++i) {
        sound_[i] = right_ ? frames_[i].right : frames_[i].left;
        sums_[i + 1] = sums_[i] + sound_[i];
    }

    const int half = static_cast<int>(std::ceil(length_ / 2)), to = static_cast<int>(sound_.size()) - half - kMargin;
    const double middle = Trigger(half + kMargin, to);
    middle_ = static_cast<double>(begin) + middle;
    start_ = middle - length_ / 2;

    float most = 0;
    for (int i = static_cast<int>(start_), last = static_cast<int>(start_ + length_); i <= last; ++i) most = std::max(most, std::fabs(sound_[i]));
    level_ = std::max(most, level_ * std::exp(-static_cast<float>(passed) / kFall));
    gain_ = level_ >= kSilence ? HeightOf(level_) / level_ : 0;
}

void Scope::Hold(const std::function<float(double)>& curve) {
    start_ = kMargin;
    for (size_t i = 0; i < sound_.size(); ++i) sound_[i] = curve((static_cast<double>(i) - start_) / length_);
    gain_ = level_ = 1;
}

float Scope::At(double place) const {
    const double at = start_ + place * length_, whole = std::floor(at);
    const size_t i = static_cast<size_t>(std::clamp(whole, 1.0, static_cast<double>(sound_.size() - 3)));
    const float t = static_cast<float>(at - whole), a = sound_[i - 1], b = sound_[i], c = sound_[i + 1], d = sound_[i + 2];
    return gain_ * (b + 0.5f * t * (c - a + t * (2 * a - 5 * b + 4 * c - d + t * (3 * (b - c) + d - a))));
}

float Scope::Nearest(double place) const {
    const double at = std::round(start_ + place * length_);
    return gain_ * sound_[static_cast<size_t>(std::clamp(at, 0.0, static_cast<double>(sound_.size() - 1)))];
}

}  // namespace soundhud::widgets
