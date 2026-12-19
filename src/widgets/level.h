// How loud a piece of sound is, and how high that is drawn: one scale for everything that shows a sound.
#pragma once

#include <cstddef>

#include "audio/ring.h"

namespace soundhud::widgets {

// Anything below this level is silence: -70 dBFS. Some programs play nothing all day, with the faint noise of
// 16-bit sound in it, which stays below -84.
inline constexpr float kSilence = 0.000316f;
inline constexpr float kSilenceDb = -70;

// The effective value, such that a sine from -1 to 1 is 1. That of the louder channel: what plays on one side only is as
// high as what plays on both.
float LevelOf(const audio::Frame* frames, size_t count);

// How high something of this level is drawn, from 0 to 1. A root, so that speech and music fill most of the picture
// and what is quiet is still there; and turning the volume down makes everything lower by the same factor.
float HeightOf(float level);

// The same in decibels, where each has as much room as the next: 0 at kSilence and 1 at full scale. Of the square of a
// level: sums of energy come as squares.
float PlaceOf(float square);

}  // namespace soundhud::widgets
