// How loud each output device may get at most. Decides only: what to turn down, and when to look again.
//
// Whoever turns a device up past its limit is undone at once: a program, the keyboard, the volume flyout, another part of
// SoundHUD. Two that insist would go on forever, so there is a budget for it. A key that is held repeats some 30 times a
// second and goes one step too far each time, which costs next to nothing; a volume that is dragged or set far above the
// limit costs more. Who has used up the budget is left alone until nobody has touched the volume for a moment, and each
// time that does not last the moment gets longer, up to ten seconds. Then it is worth a word to the user.
//
// The limit is given in percent, as Windows shows the volume; 100 is none. It belongs to a device and not to an id: Windows
// may give the same device another one (audio::Device::id), and a limit that is gone without a word is worse than none. So
// the name is on record beside the percentage, and Recognise finds the device by it. It may find another one of the same
// kind, as nothing tells the two apart. So the id that a limit was set for keeps it whatever happens, and one limit too many
// is what a mistake comes to.
#pragma once

#include <algorithm>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "audio/devices.h"
#include "features/timers_system.h"

namespace soundhud::rules {

class VolumeLimit {
public:
    static constexpr int kNone = 100, kLeast = 5;

    struct Limit {
        int percent = kNone;
        std::wstring name;  // audio::OutputName, when the limit was set; empty until the device has been seen
    };

    // For a device by its id; kNone takes it away. Without a name, the one on record stays.
    void Set(const std::wstring& device, int percent, const std::wstring& name = {});
    // What somebody has chosen for a device; `all` are those that are there now. It goes for every limit of the same name whose
    // device is not there, too: that may be an id this device had before, and what is on record for it would come back with
    // the next one.
    void Choose(const std::wstring& device, int percent, const audio::OutputList& all);
    int Of(const std::wstring& device) const;
    bool Any() const { return !limits_.empty(); }
    // Whether the devices have to be known: there is a limit, or something to give back.
    bool Busy() const { return Any() || std::ranges::any_of(devices_, [](const auto& d) { return d.second.lowered || d.second.before; }); }
    const std::map<std::wstring, Limit>& All() const { return limits_; }
    // The devices that are there now. A limit without a name gets one, and one whose device has another id holds for that one
    // as well, unless there is a limit for it already. Nothing is taken away. Whether anything has changed.
    bool Recognise(const audio::OutputList& all);

    // While somebody moves the limit up and down to find the right one, a device gets back what the limit has taken from it
    // as soon as that is allowed again, unless the volume has been changed since. Not later: a volume that comes back long
    // after it went is a surprise.
    void SetTrying(bool trying);

    struct Step {
        std::vector<SoundChange> changes;
        double again = 0;         // look again in so many seconds; 0: only when something changes
        std::wstring overridden;  // the device that somebody keeps turning up; told once
    };
    // The devices as they are. `awake` is the clock: seconds while the computer is awake.
    Step Look(const DeviceSounds& now, double awake);
    // What Look has asked for went out with this ticket. Lists from before it say nothing about what came of it.
    void Asked(const Step& step, uint64_t ticket);

private:
    struct Device {
        uint64_t ticket = 0;          // of our last change, which `answered` by the list with it
        bool answered = true;
        float set = -1;               // what that change set it to; negative: there was none
        std::optional<float> nearest;  // what the device made of that: not all can be set to every volume
        std::optional<float> refused;  // the device would not be set; at this volume there is no use in asking again
        float seen = -1;
        double moved = 0;    // when it changed last
        double put = -1000;  // when we last turned it down
        double left = 0, counted = -1;  // the budget, and when that was
        double quiet = 0;               // how long nobody may have touched it; 0 while there is budget
        bool told = false;
        bool lowered = false;         // the limit has just been moved by hand
        std::optional<float> before;  // what it was before the limit was moved below it
    };
    void Refill(Device& d, double awake) const;

    std::map<std::wstring, Limit> limits_;
    std::map<std::wstring, Device> devices_;
    bool trying_ = false;
};

// The limit that a device gets when the rule is switched on: what it is set to, but neither so little that it is a surprise
// later nor so much that it is none.
int FirstLimit(int percent);

}  // namespace soundhud::rules
