// Made-up sound for tests of what is made of sound: it is played into a ring as Windows delivers it, in pieces of 10 ms that
// come after their time, and looked at so many times a second.
#pragma once

#include <cmath>
#include <cstdint>
#include <functional>
#include <numbers>
#include <vector>

#include "audio/ring.h"
#include "widgets/playhead.h"

namespace soundhud {

inline constexpr audio::Ticks kPlayedFrom = 987'654'321'098;

struct SoundPlayer {
    std::function<audio::Frame(int64_t)> sound;
    audio::Ring ring{3, kPlayedFrom};
    int64_t written = 0;
    audio::Ticks now = kPlayedFrom;

    explicit SoundPlayer(std::function<audio::Frame(int64_t)> sound) : sound(std::move(sound)) {}

    // Everything that has been delivered by then.
    void Until(audio::Ticks time) {
        now = time;
        std::vector<audio::Frame> piece(widgets::kCellFrames);
        for (;;) {
            const audio::Ticks at = kPlayedFrom + written * audio::kSecond / audio::kRate;
            const audio::Ticks late = written / widgets::kCellFrames * 7919 % 4 * audio::kSecond / 1000;
            if (at + audio::kSecond / 100 + late > time) return;
            for (size_t i = 0; i < piece.size(); ++i) piece[i] = sound(written + static_cast<int64_t>(i));
            ring.Append(at, piece.data(), piece.size(), false);
            written += widgets::kCellFrames;
        }
    }
};

// `hz` times the circle in a second.
inline float SineAt(int64_t frame, double hz) {
    return static_cast<float>(std::sin(2 * std::numbers::pi * std::fmod(hz * static_cast<double>(frame) / audio::kRate, 1.0)));
}

// The same numbers in every run. From -1 to 1, all equally likely.
inline float NoiseAt(int64_t frame, uint32_t which = 0) {
    uint64_t x = static_cast<uint64_t>(frame) * 0x9E3779B97F4A7C15ull + which * 0xD1B54A32D192ED03ull + 0x632BE59BD9B4E019ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    x ^= x >> 31;
    return static_cast<float>(static_cast<double>(x >> 11) / (1ull << 52) - 1);
}

}  // namespace soundhud
