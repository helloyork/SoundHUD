// Whether the headphones have just been pulled out: rule "Pause when headphones are unplugged". Decides over lists of
// output devices.
//
// Many headsets with a USB plug tell Windows that they are speakers. So what counts is not only what a device says it is,
// but also whether it is one that people pull out: everything connected by USB or Bluetooth is. Whoever pulls out USB
// speakers does not want the music to go on from the display either. What is built in, virtual devices and displays do not
// count; a display takes its device with it when it goes to sleep, by whatever it is connected.
//
// Headphones at a jack that Windows shows as one device with the speakers are out of reach, and so are Bluetooth devices
// that say they are speakers and are connected through a sound chip of the computer, which then is what Windows names.
//
// The sound has to have gone to them, so it is about the default device, and it has to be gone: one that is still there
// while another has become the default was switched away from, by whomever, and that is no reason to stop the music.
// Windows tells of both things one after the other, in either order.
#pragma once

#include <optional>
#include <string>

#include "audio/devices.h"

namespace soundhud::rules {

// Whether it is a device that can be pulled out, or go out of range.
bool CanBeUnplugged(const audio::OutputDevice& device);

class Unplugged {
public:
    // What the computer does to its devices around sleep is nobody's hand: they go as it falls asleep and come back, or
    // not, some seconds after it wakes. Until this long after waking, a device that goes has not been unplugged.
    static constexpr double kWaking = 10;

    struct Step {
        // This has been unplugged: what plays is to be paused.
        std::optional<audio::OutputDevice> gone;
        double again = 0;  // look again in so many seconds, with the same list; 0: only when something changes
    };
    // The devices as they are. `awake` is a clock in seconds.
    Step Look(const audio::OutputList& devices, double awake);

    void FallingAsleep() { asleep_ = true; }
    void Woke(double awake);

private:
    std::optional<audio::OutputDevice> in_;  // the one of those that was the default device, as it was last seen
    bool current_ = false;                   // and whether it still was then
    double left_ = 0;                        // when it ceased to be
    bool asleep_ = false;
    std::optional<double> woke_;
    std::optional<double> empty_;  // since when there is no device at all
};

}  // namespace soundhud::rules
