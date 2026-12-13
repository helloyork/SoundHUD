#include "rules/unplugged.h"

#include <algorithm>
#include <utility>

namespace mixbar::rules {

namespace {

constexpr double kTogether = 0.5;  // another default device and the old one gone, as one event
constexpr double kNoDevices = 2;   // so long the audio service may take to start again

bool IsWorn(const audio::OutputDevice& d) {
    return d.form == audio::DeviceForm::Headphones || d.form == audio::DeviceForm::Headset;
}

}  // namespace

void Unplugged::Woke(double awake) {
    asleep_ = false;
    woke_ = awake;
}

Unplugged::Step Unplugged::Look(const audio::OutputList& devices, double awake) {
    const auto current = std::ranges::find_if(devices, [](const audio::OutputDevice& d) { return d.IsDefault(); });
    const bool there = worn_ && std::ranges::any_of(devices, [&](const audio::OutputDevice& d) { return d.id == worn_->id; });
    // No device at all: either the only one was unplugged, or the audio service has stopped for a moment, and then they
    // come back one by one.
    if (devices.empty() && !empty_) empty_ = awake;
    if (empty_ && worn_ && !there)
        if (const double wait = kNoDevices - (awake - *empty_); wait > 0) return {.again = wait};
    if (!devices.empty()) empty_.reset();

    Step step;
    if (worn_ && !there) {
        const bool sleep = asleep_ || (woke_ && awake - *woke_ < kWaking);
        if (!sleep && (current_ || awake - left_ < kTogether)) step.gone = worn_;
        worn_.reset();
    }
    if (current != devices.end() && IsWorn(*current)) {
        worn_ = *current;
        current_ = true;
    } else if (worn_ && std::exchange(current_, false)) {
        left_ = awake;
    }
    return step;
}

}  // namespace mixbar::rules
