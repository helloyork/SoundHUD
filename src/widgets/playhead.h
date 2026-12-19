// Which moment of a sound a picture is of.
//
// It goes by the clock and not by what has been recorded: sound arrives in pieces, some of them late, and a picture that
// followed their end would stutter. It is a little behind the clock, so that the sound for it has normally come.
//
// Pure: it reads a Ring and is told the time.
#pragma once

#include "audio/ring.h"

namespace soundhud::widgets {

// Moments are in cells of 10 ms since the ring's beginning.
inline constexpr int kCellFrames = audio::kRate / 100;
inline constexpr double kCellsPerSecond = 100;

class Playhead {
public:
    // The next Follow is of another ring.
    void Restart() { *this = {}; }
    void Follow(const audio::Ring& ring, audio::Ticks now);
    // Stands at this moment instead, with no ring.
    void Hold(double moment);

    bool Started() const { return started_; }
    double Clock() const { return at_; }             // where the sound is by the clock
    double Moment() const { return at_ - kBehind; }  // and what is to be seen of it
    // The frame after the last one to be seen: that moment, or where the sound ends if that is earlier and more is to come.
    int64_t End(const audio::Ring& ring, audio::Ticks now) const;

private:
    static constexpr double kBehind = 3;  // cells

    bool started_ = false;
    audio::Ticks last_ = 0;
    double at_ = 0;
};

}  // namespace soundhud::widgets
