// Carries a sound from a device that records to one that plays, as it comes and without ever falling behind.
//
// Two devices have two clocks, and what is 48000 samples a second to one is 48001 to the other. Over an hour that is
// many thousands of samples too many, which would be heard later and later, or too few, which would be gaps. So the
// sound is played a little faster or slower than it came, by less than anybody hears, such that the time from recording
// to playing stays the same. The same calculation takes care of devices that work at different rates.
//
// Where that cannot help, because a device has stood still for a moment, the sound fades out and in again, or goes from
// one place to a later one within a few milliseconds. It never clicks and never stays late.
//
// No Windows in here: the tests make up the devices and their clocks. One thread at a time.
#pragma once

#include <cstddef>
#include <cstdint>

#include <vector>

#include "audio/ring.h"

namespace mixbar::audio {

class Bridge {
public:
    // The rates in frames a second, and how long the pieces are that the devices give and take, in seconds. The shorter
    // these are, the sooner the sound is heard.
    Bridge(int inRate, int outRate, double inPeriod, double outPeriod);

    // Sound that began at `at`. Pieces follow each other.
    void Write(Ticks at, const Frame* frames, size_t count);

    // The next `count` frames to be played, where `queued` are waiting to be played before these, at this time. Silence
    // until enough has come.
    void Read(Ticks now, size_t queued, Frame* out, size_t count);

    // How much later a sound is played than it was recorded, in seconds, apart from what the playing device takes by
    // itself; as it has been on average for a moment. 0 while there is silence.
    double Delay() const { return flowing_ ? delay_ : 0; }
    // How long it tries to make it: as short as it can be without gaps, with devices as punctual as these.
    double Wanted() const;

    int Gaps() const { return gaps_; }    // how often there was not enough to play, after it had begun
    int Jumps() const { return jumps_; }  // and how often it was so late that something was left out

private:
    static constexpr int kTaps = 32, kPhases = 256;

    Frame At(double position) const;
    void Render(double& position, double step, Frame* out, size_t count) const;

    const double inRate_, outRate_, outPeriod_;
    std::vector<float> filter_;  // kPhases + 1 rows of kTaps

    // What has been recorded and is still needed. Positions count input frames from the first ever written.
    std::vector<Frame> held_;
    int64_t first_ = 0, end_ = 0;  // of `held_`, which is a ring
    Ticks endTime_ = 0;            // when the frame at `end_` was, or will be, recorded

    double position_ = 0;   // of the next frame to be played
    bool flowing_ = false;  // something is being played
    Frame last_;            // the last frame played
    double delay_ = 0, drift_ = 0;
    double lateness_;       // how old the newest sound is at worst when some is needed
    double oldest_ = 0;     // and how old the newest has become so far
    int64_t seen_ = 0;      // `end_` when last read
    int gaps_ = 0, jumps_ = 0;
};

}  // namespace mixbar::audio
