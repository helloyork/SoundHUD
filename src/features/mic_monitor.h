// Hearing one's own microphone (Listen in the panel), without it howling.
//
// Through loudspeakers the microphone hears itself: what comes out goes in again, and from some volume on one tone grows
// until everything is at its loudest. So it begins quietly and comes up, and what the microphone hears is looked at
// meanwhile. A howl is one steady tone, which no voice is; as soon as there is one the sound is turned down far enough for
// it to die, comes back to a quarter of where it began, and stays there. Through headphones nothing of this happens.
#pragma once

#include <functional>
#include <memory>

#include "features/hearing.h"
#include "features/push_to_talk.h"

namespace soundhud {

inline constexpr wchar_t kListenGlyph = 0xF270;  // an ear: headphones are the sign of a device

// Pure: from what the microphone hears to how loud it may be played.
class HowlGuard {
public:
    static constexpr size_t kWindow = audio::kRate / 25;  // samples to look at each time: 40 ms

    // `sound` is the newest kWindow of them, and `seconds` have passed since the last call. How loud from now on, 0 to 1.
    float Next(const float* sound, double seconds);
    float Volume() const { return volume_; }
    int Howls() const { return howls_; }

    static constexpr float kFirst = 0.08f;

private:
    float volume_ = kFirst;
    float most_ = 1;      // as loud as it may get
    float last_ = 0;      // how loud it was the last time
    double steady_ = 0;   // for how long there has been a tone
    double calm_ = 0;     // and how much longer it stays down after a howl
    int howls_ = 0;
};

// Who plays it: audio::MicListen, except in tests. See there.
class MicPlayer {
public:
    virtual ~MicPlayer() = default;
    virtual void SetVolume(float volume) = 0;
};
using MakeMicPlayer = std::function<std::unique_ptr<MicPlayer>()>;
MakeMicPlayer MicToTheDefaultOutput();

// UI thread only. Costs nothing while it is off.
class MicMonitor {
public:
    struct Parts {
        MakeMicPlayer play;
        Hearing hearing;
        After after;
    };
    explicit MicMonitor(Parts parts) : parts_(std::move(parts)) {}

    void Set(bool on);
    bool On() const { return player_ != nullptr; }

private:
    void Look();

    const Parts parts_;
    std::unique_ptr<MicPlayer> player_;
    std::unique_ptr<Ear> ear_;
    HowlGuard guard_;
    std::shared_ptr<void> timer_;
    audio::Ticks looked_ = 0;
};
MicMonitor::Parts RealMicMonitor();

}  // namespace soundhud
