#include "rules/unplugged.h"

#include <algorithm>
#include <cwchar>
#include <utility>

namespace soundhud::rules {

namespace {

constexpr double kTogether = 0.5;  // another default device and the old one gone, as one event
constexpr double kNoDevices = 2;   // so long the audio service may take to start again

}  // namespace

bool CanBeUnplugged(const audio::OutputDevice& d) {
    switch (d.form) {
    case audio::DeviceForm::Headphones:
    case audio::DeviceForm::Headset: return true;
    case audio::DeviceForm::Display: return false;
    // Bluetooth has several: BTHENUM for music, BTHHFENUM for calls, BTHLE and BTHLEDevice for the low energy ones.
    default: return _wcsicmp(d.bus.c_str(), L"USB") == 0 || _wcsnicmp(d.bus.c_str(), L"BTH", 3) == 0;
    }
}

void Unplugged::Woke(double awake) {
    asleep_ = false;
    woke_ = awake;
}

Unplugged::Step Unplugged::Look(const audio::OutputList& devices, double awake) {
    const auto current = std::ranges::find_if(devices, [](const audio::OutputDevice& d) { return d.IsDefault(); });
    const bool there = in_ && std::ranges::any_of(devices, [&](const audio::OutputDevice& d) { return d.id == in_->id; });
    // No device at all: either the only one was unplugged, or the audio service has stopped for a moment, and then they
    // come back one by one.
    if (devices.empty() && !empty_) empty_ = awake;
    if (empty_ && in_ && !there)
        if (const double wait = kNoDevices - (awake - *empty_); wait > 0) return {.again = wait};
    if (!devices.empty()) empty_.reset();

    Step step;
    if (in_ && !there) {
        const bool sleep = asleep_ || (woke_ && awake - *woke_ < kWaking);
        if (!sleep && (current_ || awake - left_ < kTogether)) step.gone = in_;
        in_.reset();
    }
    if (current != devices.end() && CanBeUnplugged(*current)) {
        in_ = *current;
        current_ = true;
    } else if (in_ && std::exchange(current_, false)) {
        left_ = awake;
    }
    return step;
}

}  // namespace soundhud::rules
