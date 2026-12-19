// Why a Bluetooth headset sounds like a telephone.
//
// Bluetooth carries either music to a headset, in stereo and at 44.1 or 48 kHz, or a call: sound both ways at once, in mono
// and at 8, 16 or 32 kHz. As soon as one app opens the headset's microphone, everything that plays on the headset is carried
// as a call; when the last one lets go of it, music is music again some seconds later. Windows 11 has one output device for
// both and changes the format it mixes in. Windows 10 has two, and the one for calls is always in that format.
//
// An open microphone by itself proves nothing: with LE Audio the sound can stay in stereo at 32 kHz and more. So what is said
// here goes by what the output device is mixed in, and by nothing else.
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "audio/devices.h"
#include "audio/recorders.h"

namespace soundhud::audio {

// What the sound of all apps is mixed in on its way to a device. A rate of 0: Windows does not say.
struct MixFormat {
    unsigned rate = 0, channels = 0;
    bool operator==(const MixFormat&) const = default;
};
// Mono at up to 32 kHz, or anything at up to 16 kHz, which has nothing above 8 kHz left in it. Pure.
bool IsCallFormat(const MixFormat& mix);

// One thing that people wear, or put on the table, and that both plays and records.
struct Headset {
    struct Output {
        std::wstring id;
        MixFormat mix;
        bool operator==(const Output&) const = default;
    };
    std::vector<Output> outputs;       // one, or on Windows 10 one for music and one for calls
    std::vector<std::wstring> inputs;  // InputDevice::id of its microphone
    bool operator==(const Headset&) const = default;
};
using HeadsetList = std::vector<Headset>;

// A device and the container it is in: what Windows calls the thing a device is part of, whatever the device is called.
// Empty for the computer itself, and when Windows does not say.
struct Contained {
    Device device;
    std::wstring container;
};
// The Bluetooth headsets among these, without what they are mixed in: an output and a recording device in one container, and
// neither connected by USB. A computer whose sound chip does the Bluetooth names that as the connection, so the connection
// alone does not tell; a wire besides USB would pass too, but nothing at the end of a wire is ever in the format of a call.
// Pure.
HeadsetList HeadsetsAmong(const std::vector<Contained>& outputs, const std::vector<Contained>& inputs);

// A headset that is in the format of a call while somebody is there to hear it or speaks into it.
struct CallQuality {
    std::wstring output;                // the device it is heard on
    std::wstring input;                 // its microphone
    std::vector<std::wstring> holders;  // Recorder::key of the apps that record from that; none when it is not known who
    // The microphone that would do instead, if it became the default: the one that is the default for most things already, if
    // that is another one, or else the first that is neither a Bluetooth one nor virtual. Empty when there is none, when
    // nobody records, and when it is the default for everything: then the app has chosen the headset itself, and no default
    // changes that.
    std::wstring instead;
    bool operator==(const CallQuality&) const = default;
};
// `playing`: the ids of the output devices that something plays on. Pure.
std::vector<CallQuality> CallQualityAmong(const HeadsetList& headsets, const InputList& inputs, const RecorderList& recorders,
                                          const std::vector<std::wstring>& playing);

// An interface, so that what is shown can be tested with made-up headsets. UI thread only.
class Headsets {
public:
    virtual ~Headsets() = default;
    // The headsets there are: as soon as they have been looked up, and each time one comes or goes or is mixed in another
    // format, for as long as the result is kept. Opens no device and keeps none awake.
    [[nodiscard]] virtual std::shared_ptr<void> Watch(std::function<void(const HeadsetList&)> changed) = 0;
    // Looks at the formats once more, for a driver that changes one and has Windows tell nobody. Nothing happens while
    // nobody watches or there is no headset.
    virtual void LookAgain() = 0;
};
std::shared_ptr<Headsets> WindowsHeadsets();

// Blocks for some milliseconds; COM must be initialised.
HeadsetList ListHeadsets();

}  // namespace soundhud::audio
