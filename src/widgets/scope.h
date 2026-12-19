// The last moments of a sound as an oscilloscope shows them: a curve that stands still as long as the sound is the same.
//
// What holds it still is the trigger. The middle of the picture is a moment at which the sound goes up through zero. There
// are many of those, also within one period of a voice or an instrument; the one that is taken is where the sound looks
// most like the last picture. Of equals it is the newest, and it is found to a part of a frame, so that a steady tone does
// not tremble.
//
// Pure: it reads a Ring and is told the moment. One thread.
#pragma once

#include <cstdint>
#include <functional>
#include <vector>

#include "audio/ring.h"

namespace soundhud::widgets {

class Scope {
public:
    static constexpr float kLeastLength = 10, kMostLength = 50;  // milliseconds

    Scope();

    void SetLength(float milliseconds);
    double Length() const { return length_; }  // in frames

    void Restart();
    // Looks at what lies before the frame `end`, `passed` seconds after the last time. Without `sound` there is none to look at.
    void Follow(const audio::Ring& ring, int64_t end, double passed, bool sound);

    // Instead of following a ring: this curve, from 0 to 1 across the picture and between -1 and 1. For a picture that shows
    // how it looks, and no sound.
    void Hold(const std::function<float(double place)>& curve);

    // The sound at a place across the picture, from 0 to 1, and that of the frame nearest to it: between -1 and 1. Higher
    // than it is, as everything that shows sound (HeightOf), and all of one picture by the same factor, so that the curve
    // keeps its shape.
    float At(double place) const;
    float Nearest(double place) const;
    bool Flat() const { return gain_ == 0; }
    // The moment in the middle, in frames since the ring's beginning.
    double Middle() const { return middle_; }

private:
    static constexpr int kSearch = audio::kRate / 30;  // frames: one period of the lowest sound that stands still
    static constexpr int kMargin = 3;                  // frames more at each side, for the curve between them
    static constexpr int kPoints = 100;                // in which two pictures are compared

    double Trigger(int from, int to);

    double length_ = 0;
    std::vector<audio::Frame> frames_;
    std::vector<float> sound_;     // the louder channel
    std::vector<double> sums_;     // of all before each, for averages
    std::vector<float> last_;      // the last picture, in points; empty when there is none
    std::vector<float> points_;
    bool right_ = false;           // the channel that is shown
    double start_ = 0;             // where the picture begins in sound_
    double middle_ = 0;
    float level_ = 0, gain_ = 0;
};

}  // namespace soundhud::widgets
