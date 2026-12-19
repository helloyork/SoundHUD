// From sound to a spectrum: how much there is in each band of frequencies at this moment.
//
//   - There is one scale, in decibels from kSilence to full scale, and nothing is ever rescaled to fit. A band is as high as
//     all the energy in it: a full sine reaches the top of the one band it is in, and pink noise, which has the same energy
//     in each octave, is level where the bands are parts of an octave.
//   - The bass needs a long look and the beat a short one. So the look is long, 171 ms, and leans towards the present: the
//     weight is greatest 64 ms back and falls slowly into the past. What begins now is seen at once, and that the end
//     of it lingers does not matter, because what is drawn falls slowly anyway.
//   - What is drawn rises fast and falls slowly, by the clock: at 30 pictures a second it is as high as at 144.
//
// Pure: it reads a Ring and is told the moment. One thread.
#pragma once

#include <cstdint>
#include <vector>

#include "audio/ring.h"

namespace soundhud::widgets {

enum class FrequencyAxis { Logarithmic, Linear };

// The Fourier transform of `size` complex numbers, a power of two, in place.
class Fourier {
public:
    explicit Fourier(int size);
    void Transform(float* re, float* im) const;

private:
    const int size_;
    std::vector<int> swaps_;  // pairs of places to be exchanged first
    std::vector<float> cos_, sin_;  // for each stage those it needs, one after the other
};

class Spectrum {
public:
    static constexpr int kLook = 8192;        // frames
    static constexpr float kLowest = 32, kHighest = 16000;  // Hz; a linear axis begins at 0
    static constexpr int kMostBands = 256;

    Spectrum();

    // True when they are others than before: they are empty then, and the next Follow puts them where they belong at once.
    bool SetBands(int count, FrequencyAxis axis);
    int Bands() const { return static_cast<int>(heights_.size()); }
    // The frequency at which a band begins; that of `count` is where the last one ends.
    static float Begin(int band, int count, FrequencyAxis axis);
    // 0 to 1: how fast it moves, from all at once to hardly.
    void SetSmoothing(float smoothing);

    void Restart();
    // Looks at what lies before the frame `end`, `passed` seconds after the last time. Without `sound` there is none to look at.
    void Follow(const audio::Ring& ring, int64_t end, double passed, bool sound);

    // The square of the level of each band as it is at this moment, that of the louder channel.
    const std::vector<float>& Energy() const { return energy_; }
    // And how high it is drawn, 0 to 1.
    const std::vector<float>& Heights() const { return heights_; }
    bool Flat() const { return flat_; }  // all of them are 0

private:
    void Measure(const audio::Ring& ring, int64_t end);

    const Fourier fourier_{kLook};
    std::vector<float> weights_;       // of the frames that are looked at
    std::vector<audio::Frame> frames_;
    std::vector<float> re_, im_, left_, right_;

    // Each band takes these shares of the lines of the transform.
    struct Band {
        int first = 0, count = 0;
        size_t shares = 0;  // where they begin in shares_
    };
    std::vector<Band> bands_;
    std::vector<float> shares_;
    FrequencyAxis axis_ = FrequencyAxis::Logarithmic;

    std::vector<float> energy_, heights_;
    float rise_ = 0, fall_ = 0;
    bool fresh_ = true;  // nothing has been looked at since the bands are these
    bool flat_ = true;
};

}  // namespace soundhud::widgets
