// From sound to the shape of a waveform: how high it is at every moment of the last seconds.
//
// The picture is a strip of time that moves to the left at a constant speed. To be calm it must do that and nothing
// else, which is why this is made the way it is:
//
//   - Sound is cut into cells of 10 ms at fixed places, and each gets one height, for good. What has been drawn
//     keeps its shape until it has left the picture. Only within the reach of the smoothing from the newest sound
//     are heights not final yet, and there they only grow.
//   - There is one scale, and it never changes: the same sound is as high today as tomorrow, and nothing on the
//     screen is rescaled because something louder comes along.
//   - The picture moves by the clock (playhead.h).
//
// Pure: it reads a Ring and is told the time. One thread.
#pragma once

#include <cstdint>
#include <vector>

#include "audio/ring.h"
#include "widgets/level.h"
#include "widgets/playhead.h"

namespace soundhud::widgets {

class Wave {
public:
    explicit Wave(double seconds);  // how much of the past can be asked about

    // Takes in what has come. Call it before each picture.
    void Follow(const audio::Ring& ring, audio::Ticks now);
    // The next Follow is of another ring: everything up to now is forgotten.
    void Restart();
    // Instead of following a ring: these heights, one for each cell, and this moment at the right edge. For a picture that
    // shows how a waveform looks, and no sound.
    void Hold(const std::vector<float>& heights, double edge);

    // 0 to 1: over how long each height is averaged, from 15 to 120 ms.
    void SetSmoothing(float smoothing);

    // The moment at the right edge of the picture.
    double Edge() const { return playhead_.Moment(); }
    // The height at a moment, 0 to 1, and the greatest between two. Nothing where there is no sound.
    float At(double moment) const;
    float Most(double from, double to) const;

    // Seconds since there was something to hear, or since the beginning.
    double QuietFor() const;
    // Whether there has been nothing but silence since this moment. Where that is the left edge of a picture, the
    // picture stays as it is until there is sound again.
    bool SilentSince(double moment) const { return heard_ + 1 + reach_ < moment; }

private:
    static constexpr int kMostReach = 36;

    float& Slot(std::vector<float>& values, int64_t cell) const;
    float Smoothed(int64_t cell) const;
    void Smooth(int64_t from, int64_t to);

    const int64_t kept_;            // cells
    std::vector<float> heights_;    // by cell, going round
    std::vector<float> smoothed_;
    std::vector<float> weights_;    // of a cell and of those on either side of it
    int reach_ = 0;                 // how many on each side
    int64_t next_ = 0;              // the first cell that has not been taken in
    Playhead playhead_;
    double heard_ = 0;              // the last cell with something in it
};

}  // namespace soundhud::widgets
