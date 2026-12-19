// How loud the two channels are: their effective value and the greatest sample of the last moments.
//
// Both are in decibels below full scale, such that a full sine is at 0 in either. The effective value is that of about the
// last third of a second, as of a programme meter. The peak stays where it was for a while and then comes down.
//
// Sound is taken in pieces of a millisecond at fixed places, so what is shown does not depend on how often it is asked for.
//
// Pure: it reads a Ring and is told the moment. One thread.
#pragma once

#include <cstdint>

#include "audio/ring.h"

namespace soundhud::widgets {

class Meter {
public:
    static constexpr double kHold = 1.5;     // seconds that the peak stays
    static constexpr float kPeakFalls = 20;  // dB in a second after that

    void Restart() { *this = {}; }
    // Takes in what lies before the frame `end`.
    void Follow(const audio::Ring& ring, int64_t end);
    // Instead of following a ring: for a picture that shows how a meter looks. In dB.
    void Hold(float leftLevel, float rightLevel, float leftPeak, float rightPeak);

    // 0 is the left channel, 1 the right one. In dB, kSilenceDb at least.
    float Level(int channel) const;
    float Peak(int channel) const;
    bool Flat() const { return Level(0) <= kFloor && Level(1) <= kFloor && Peak(0) <= kFloor && Peak(1) <= kFloor; }

private:
    static constexpr int kPiece = audio::kRate / 1000;
    static constexpr float kFloor = -69.99f;

    struct Channel {
        double square = 0;  // of the effective value
        float peak = 0;
        int64_t since = 0;  // the piece with the peak in it
    };
    Channel channels_[2];
    bool started_ = false;
    int64_t next_ = 0;  // the first piece that has not been taken in
};

}  // namespace soundhud::widgets
