// What the timers need of the computer: a clock, something that wakes them, and the output devices with their volumes. An
// interface, so that everything that is decided can be tested with a clock and devices made up for the purpose.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace soundhud {

// An output device as its own volume and mute go, those of the system's volume flyout.
struct DeviceSound {
    std::wstring id;
    float volume = 1;  // 0 to 1, the scale the flyout shows
    bool muted = false;
    bool operator==(const DeviceSound&) const = default;
};

struct DeviceSounds {
    std::vector<DeviceSound> devices;  // those that are plugged in and enabled
    std::wstring current;              // the id of the default one; empty when there is none
    // The ticket of the last Apply that is already in this, and whether one of its changes was refused or failed.
    uint64_t applied = 0;
    bool failed = false;

    const DeviceSound* Find(const std::wstring& id) const {
        for (const DeviceSound& d : devices)
            if (d.id == id) return &d;
        return nullptr;
    }
    const DeviceSound* Current() const { return Find(current); }
};

// A device that is gone by now is skipped.
struct SoundChange {
    std::wstring device;
    std::optional<bool> muted;
    std::optional<float> volume;
    // `volume` is only set while the device still has this one. Whoever goes down step by step must not take back what
    // somebody has just turned up. That it was not set is no failure.
    std::optional<float> from;
};

class TimersSystem {
public:
    virtual ~TimersSystem() = default;

    // The clock on the wall: seconds since 1970, also while the computer sleeps.
    virtual double Now() = 0;
    // Seconds since some moment, while the computer is awake. Nobody sets this one.
    virtual double Awake() = 0;

    // Calls `then` on the UI thread once, when Now() has got to `when`: if the computer sleeps at that moment, as it wakes.
    // Nothing is called any more once the result is gone, and it may go from inside the call.
    [[nodiscard]] virtual std::shared_ptr<void> At(double when, std::function<void()> then) = 0;
    // The same after so many seconds of Awake().
    [[nodiscard]] virtual std::shared_ptr<void> After(double seconds, std::function<void()> then) = 0;

    // Calls `changed` on the UI thread with the devices now, and again whenever somebody changes the volume or the mute of
    // one, a device comes or goes or another becomes the default, and after every Apply. As long as the result is kept.
    [[nodiscard]] virtual std::shared_ptr<void> Watch(std::function<void(const DeviceSounds&)> changed) = 0;
    // Changes devices, in order with everything else asked for, and returns at once with the ticket that `applied` has
    // from then on. A change with both first mutes, or last unmutes. Only while somebody watches.
    virtual uint64_t Apply(std::vector<SoundChange> changes) = 0;
    // The same, waiting for it: for the way out, when nothing comes back to the UI thread any more. Nothing if it took
    // longer than `ms`.
    virtual std::optional<DeviceSounds> ApplyAndWait(std::vector<SoundChange> changes, unsigned ms) = 0;
};

// A SoundHUD that runs for a check changes nothing here (core/reach.h): every change fails.
std::shared_ptr<TimersSystem> WindowsTimersSystem();

}  // namespace soundhud
