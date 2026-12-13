// Whether the headphones have just been pulled out: rule "Pause when headphones are unplugged". Decides over lists of
// output devices.
//
// The sound has to have gone to them, so it is about the default device, and it has to be gone: one that is still there
// while another has become the default was switched away from, by whomever, and that is no reason to stop the music.
// Windows tells of both things one after the other, in either order.
#pragma once

#include <optional>
#include <string>

#include "audio/devices.h"

namespace mixbar::rules {

class Unplugged {
public:
    // What the computer does to its devices around sleep is nobody's hand: they go as it falls asleep and come back, or
    // not, some seconds after it wakes. Until this long after waking, a device that goes has not been unplugged.
    static constexpr double kWaking = 10;

    struct Step {
        // These headphones have been unplugged: what plays is to be paused.
        std::optional<audio::OutputDevice> gone;
        double again = 0;  // look again in so many seconds, with the same list; 0: only when something changes
    };
    // The devices as they are. `awake` is a clock in seconds.
    Step Look(const audio::OutputList& devices, double awake);

    void FallingAsleep() { asleep_ = true; }
    void Woke(double awake);

private:
    std::optional<audio::OutputDevice> worn_;  // the headphones that were the default device, as they were last seen
    bool current_ = false;                     // and whether they still were then
    double left_ = 0;                          // when they ceased to be
    bool asleep_ = false;
    std::optional<double> woke_;
    std::optional<double> empty_;  // since when there is no device at all
};

}  // namespace mixbar::rules
