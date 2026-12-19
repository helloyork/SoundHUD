#include "audio/bridge.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace soundhud::audio {

namespace {

// Kept between what is needed next and what has come, for threads that wake up late by a little and times that waver. A device
// that is now and then later than by one piece will be later still some other time: it gets a part of that on top.
constexpr double kMargin = 0.002, kMoreMargin = 0.25;
// When the newest sound there is is older than this, that is no habit of the device's: it has stood still. And no output is
// given more than this in advance.
constexpr double kMostLateness = 0.06, kMostTaken = 0.06;

constexpr double kRemember = 300;   // seconds
constexpr double kForget = 0.0002;  // a second in a second: how fast what is no longer true is given up. The speed can follow

constexpr double kSpare = 0.001;  // always left over at the output
constexpr int kBeginning = 5;

// How the speed follows the delay. The delay is averaged over kSmooth seconds first. An error of a millisecond changes
// the speed by 0.1 %, so it is gone within a second or two: while the delay is too short there can be gaps. What is left
// over is the difference of the clocks and is learnt, slowly; an error larger than kMostLearnt comes from something else.
constexpr double kSmooth = 0.5, kFollow = 1, kLearn = 0.05, kMostLearnt = 0.0005;
constexpr double kMostDrift = 0.002, kMostChange = 0.004;  // 0.4 % is a fifteenth of a semitone

constexpr double kTooLate = 0.012;  // beyond this the rest is left out instead,
constexpr int kStaysLate = 5;       // if it has been so that many times in a row: a thread that woke up late is no reason
constexpr double kFade = 0.005;

double Bessel(double x) {  // I0
    double sum = 1, term = 1;
    for (int k = 1; k < 40; ++k) sum += term *= x * x / (4.0 * k * k);
    return sum;
}

Frame Mix(Frame a, Frame b, float of) {  // `of` b
    return {a.left + (b.left - a.left) * of, a.right + (b.right - a.right) * of};
}

}  // namespace

void Habit::Pass(double seconds) {
    if ((since_ += seconds) >= kRemember) {
        before_ = now_;
        now_ = since_ = 0;
    }
    most_ = std::max({least_, before_, now_, most_ - kForget * seconds});
}

double Supply::Wanted(double passed, double queued) {
    if (asked_ < kBeginning) ++asked_;
    else if (queued > 0) taken_.Saw(left_ - queued);
    else ++dry_, taken_.Saw(std::min(taken_.Most() + period_, kMostTaken));
    taken_.Pass(passed);
    return left_ = std::max(taken_.Most() + kSpare, queued);
}

Bridge::Bridge(int inRate, int outRate, double inPeriod, const std::optional<Habits>& known)
    : inRate_(inRate), outRate_(outRate), inPeriod_(inPeriod), lateness_(known ? known->lateness : Habit(inPeriod)),
      allowed_(known ? known->allowed : inPeriod + kMargin) {
    held_.resize(static_cast<size_t>(inRate));  // a second
    // A low pass at the lower of the two limits, cut to kTaps with a Kaiser window; a row for each of kPhases places
    // between two input frames. Places in between are interpolated.
    const double cut = std::min(1.0, outRate_ / inRate_) * 0.92;
    constexpr double kBeta = 8;
    filter_.resize((kPhases + 1) * kTaps);
    for (int p = 0; p <= kPhases; ++p) {
        double sum = 0;
        for (int t = 0; t < kTaps; ++t) {
            const double x = t - (kTaps / 2 - 1) - static_cast<double>(p) / kPhases;
            const double w = x / (kTaps / 2.0);
            const double window = std::abs(w) >= 1 ? 0 : Bessel(kBeta * std::sqrt(1 - w * w)) / Bessel(kBeta);
            const double a = std::numbers::pi * x * cut;
            const double v = (std::abs(a) < 1e-9 ? 1 : std::sin(a) / a) * cut * window;
            filter_[static_cast<size_t>(p * kTaps + t)] = static_cast<float>(v);
            sum += v;
        }
        for (int t = 0; t < kTaps; ++t) filter_[static_cast<size_t>(p * kTaps + t)] /= static_cast<float>(sum);
    }
}

double Bridge::Wanted() const { return ahead_ + allowed_ + kTaps / 2 / inRate_; }

void Bridge::Allow(double passed) {
    lateness_.Pass(passed);
    const double most = lateness_.Most(), good = most + kMargin + (most - inPeriod_) * kMoreMargin;
    // It stays as it is until the margin is used up, so that the delay does not creep up with each record.
    if (most + kMargin > allowed_) allowed_ = good;
    else if (allowed_ > good) allowed_ = std::max(allowed_ - kForget * passed, good);
}

void Bridge::Write(Ticks at, const Frame* frames, size_t count) {
    const int64_t room = static_cast<int64_t>(held_.size());
    for (size_t i = 0; i < count; ++i) held_[static_cast<size_t>(end_++ % room)] = frames ? frames[i] : Frame{};
    first_ = std::max(first_, end_ - room);
    endTime_ = at + static_cast<Ticks>(static_cast<double>(count) / inRate_ * kSecond);
}

Frame Bridge::At(double position) const {
    const int64_t whole = static_cast<int64_t>(std::floor(position));
    const double phase = (position - static_cast<double>(whole)) * kPhases;
    const int row = static_cast<int>(phase);
    const float between = static_cast<float>(phase - row);
    const float* a = &filter_[static_cast<size_t>(row) * kTaps];
    const float* b = a + kTaps;
    const int64_t room = static_cast<int64_t>(held_.size());
    Frame sum;
    for (int t = 0; t < kTaps; ++t) {
        const int64_t i = whole - (kTaps / 2 - 1) + t;
        if (i < first_ || i >= end_) continue;
        const float k = a[t] + (b[t] - a[t]) * between;
        const Frame f = held_[static_cast<size_t>(i % room)];
        sum.left += f.left * k;
        sum.right += f.right * k;
    }
    return sum;
}

void Bridge::Render(double& position, double step, Frame* out, size_t count) const {
    for (size_t i = 0; i < count; ++i, position += step) out[i] = At(position);
}

void Bridge::Read(Ticks now, size_t queued, Frame* out, size_t count) {
    if (!count) return;
    const double passed = static_cast<double>(count) / outRate_;
    const double before = static_cast<double>(queued) / outRate_;
    ahead_ = before + passed;
    // The age of the newest sound there is; what comes next is younger, and not here yet.
    const double newest = end_ ? static_cast<double>(now - endTime_) / kSecond : 0;
    const double is = newest + (static_cast<double>(end_) - position_) / inRate_ + before;
    // How old it gets before there is newer sound is known once that has come. An output that has just taken more than
    // usual needs the next piece sooner: it counts as if the sound were older by that much.
    const double age = newest + (flowing_ ? std::max(delay_ - is, 0.0) : 0);
    if (end_ != seen_ && oldest_ <= kMostLateness) lateness_.Saw(oldest_);
    Allow(passed);
    oldest_ = end_ != seen_ ? age : std::max(oldest_, age);
    seen_ = end_;

    const double nominal = inRate_ / outRate_;
    const double needed = static_cast<double>(count) * nominal * (1 + kMostChange) + kTaps / 2 + 1;
    const size_t fade = std::min(count, static_cast<size_t>(kFade * outRate_));

    if (!flowing_) {
        std::fill(out, out + count, Frame{});
        if (!end_) return;
        // From where the delay is what it should be, if that much has come.
        const double start = static_cast<double>(end_) - (Wanted() - newest - before) * inRate_;
        if (start < static_cast<double>(first_) || static_cast<double>(end_) - start < needed) return;
        position_ = start;
        flowing_ = true;
        delay_ = Wanted();
        Render(position_, nominal * (1 + drift_), out, count);
        for (size_t i = 0; i < fade; ++i) out[i] = Mix({}, out[i], static_cast<float>(i) / static_cast<float>(fade));
        last_ = out[count - 1];
        return;
    }

    delay_ += (is - delay_) * std::min(1.0, passed / kSmooth);
    const double late = delay_ - Wanted();
    const double learnt = std::clamp(drift_ + std::clamp(late, -kMostLearnt, kMostLearnt) * kLearn * passed, -kMostDrift, kMostDrift);
    const double step = nominal * (1 + std::clamp(learnt + late * kFollow, -kMostChange, kMostChange));

    if (static_cast<double>(end_) - position_ < static_cast<double>(count) * step + kTaps / 2 + 1 || position_ < static_cast<double>(first_)) {
        // Not enough. The sound dies away from where it was, and begins anew when there is.
        for (size_t i = 0; i < count; ++i) out[i] = i < fade ? Mix(last_, {}, static_cast<float>(i + 1) / static_cast<float>(fade)) : Frame{};
        flowing_ = false;
        first_ = end_;  // what is left is too old to be heard after the silence
        last_ = {};
        ++gaps_;
        return;
    }
    leastLate_ = late_ ? std::min(leastLate_, is - Wanted()) : is - Wanted();
    late_ = leastLate_ > kTooLate ? late_ + 1 : 0;
    if (late_ >= kStaysLate) {
        late_ = 0;
        double from = position_;
        position_ += leastLate_ * inRate_;
        if (static_cast<double>(end_) - position_ >= needed) {
            std::vector<Frame> old(fade);
            Render(from, nominal, old.data(), fade);
            Render(position_, nominal, out, count);
            for (size_t i = 0; i < fade; ++i) out[i] = Mix(old[i], out[i], static_cast<float>(i + 1) / static_cast<float>(fade));
            delay_ = is - leastLate_;
            last_ = out[count - 1];
            ++jumps_;
            return;
        }
        position_ = from;
    }
    drift_ = learnt;
    Render(position_, step, out, count);
    last_ = out[count - 1];
}

}  // namespace soundhud::audio
