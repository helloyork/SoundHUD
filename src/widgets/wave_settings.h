// What the user has chosen for one waveform, as it stands in state.json:
//
//   { "style": "bars", "lineWidth": 2.5, "smoothing": 0.4, "mirrored": true } and what is in sound_settings.h
#pragma once

#include "core/json.h"
#include "widgets/sound_settings.h"
#include "widgets/wave_picture.h"

namespace soundhud::widgets {

struct WaveSettings {
    static constexpr float kLeastLine = 1, kMostLine = 8;  // DIPs

    SoundSettings sound;
    WaveStyle style = WaveStyle::Bars;
    float lineWidth = 2.5f;
    float smoothing = 0.4f;  // Wave::SetSmoothing
    bool mirrored = true;

    bool operator==(const WaveSettings&) const = default;
};

// The default for what is missing or makes no sense.
WaveSettings LoadWave(const json::Value& settings);
// Writes them into `settings`. What else is in there stays.
json::Value SaveWave(const WaveSettings& wave, json::Value settings = json::Value::Object());

}  // namespace soundhud::widgets
