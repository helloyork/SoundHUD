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

#include <optional>
#include <vector>

#include "audio/ring.h"

namespace soundhud::audio {

// The most of something in the last five to ten minutes, or `least`: what a device has to be expected to do again. After one
// bad moment that does not come back it goes down again, slowly, so that nobody hears it. But never below `least`, which is
// one piece: as two clocks drift, each piece comes a little earlier than the one before, for an hour perhaps, and then
// all of a sudden a whole piece late.
class Habit {
public:
    explicit Habit(double least) : least_(least), most_(least) {}
    void Saw(double value) { now_ = value > now_ ? value : now_; }
    void Pass(double seconds);
    double Most() const { return most_; }

private:
    double least_;
    double most_, before_ = 0, now_ = 0, since_ = 0;
};

// How much has to be waiting at an output device, so that it never runs dry before it asks for more. A sound card asks
// each time it has taken a piece, and to have one more ready is enough. But some devices, virtual ones above all, take
// two or more at once now and then and none for a while after that. That is found out as it happens: a little more than is
// needed is always there, so a device that has left nothing at all wanted more than there was. Each time it costs a break, so
// what is known about a device is kept for when the same one is opened again.
class Supply {
public:
    // `before`: what it was for the same device with the same period, until that went away a moment ago.
    explicit Supply(double period, const Supply* before = nullptr) : period_(period), taken_(before ? before->taken_ : Habit(period)) {}
    // The device asks, `passed` seconds after the last time, and so much is still waiting, in seconds. Returns how much
    // should be waiting after it has been given more.
    double Wanted(double passed, double queued);
    int Dry() const { return dry_; }  // how often it had too little; not counting the beginning, when devices fill themselves

private:
    const double period_;
    Habit taken_;
    double left_ = 0;  // was waiting after the last time
    int asked_ = 0, dry_ = 0;
};

class Bridge {
public:
    // What it has found out, each time with a gap: how late the sound can be between these two devices.
    struct Habits {
        Habit lateness;
        double allowed;
    };

    // The rates in frames a second, and how long the pieces are that come, in seconds. `known` is from the one before, if that
    // was for the same devices. Nothing else of it is of use: the sound is another, and so is the moment.
    Bridge(int inRate, int outRate, double inPeriod, const std::optional<Habits>& known = {});
    Habits Known() const { return {lateness_, allowed_}; }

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

    void Allow(double passed);
    Frame At(double position) const;
    void Render(double& position, double step, Frame* out, size_t count) const;

    const double inRate_, outRate_, inPeriod_;
    std::vector<float> filter_;  // kPhases + 1 rows of kTaps

    // What has been recorded and is still needed. Positions count input frames from the first ever written.
    std::vector<Frame> held_;
    int64_t first_ = 0, end_ = 0;  // of `held_`, which is a ring
    Ticks endTime_ = 0;            // when the frame at `end_` was, or will be, recorded

    double position_ = 0;   // of the next frame to be played
    bool flowing_ = false;  // something is being played
    Frame last_;            // the last frame played
    double delay_ = 0, drift_ = 0;
    int late_ = 0;          // how many times in a row it was far too late
    double leastLate_ = 0;  // and by how much at least
    Habit lateness_;        // how old the newest sound is at worst when some is needed, and by how much that is too early
    double allowed_;        // how old it may get before there is a gap, if the delay is what it should be
    double ahead_ = 0;      // how much waits at the device after a piece has been read
    double oldest_ = 0;     // and how old the newest has become so far
    int64_t seen_ = 0;      // `end_` when last read
    int gaps_ = 0, jumps_ = 0;
};

}  // namespace soundhud::audio
