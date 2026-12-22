// What the user has chosen for any widget that shows a sound: whose it is, its colours, and whether it goes away in
// silence. In state.json, beside what its type has of its own:
//
//   "program": "", "programName": "", "microphone": false, "fade": true, and the colours (inks.h)
#pragma once

#include <string>
#include <vector>

#include "core/json.h"
#include "widgets/inks.h"

namespace soundhud::widgets {

struct SoundSettings {
    // audio::Program::key, or empty for everything that plays. The name is for while it is not running.
    std::wstring program, programName;
    // The default microphone instead, which is recorded then. So only ever when the user has chosen it.
    bool microphone = false;
    Inks inks;
    bool fade = true;  // away while there is silence

    // What has gone from the screen has to go on listening, or it could not come back. Nobody's microphone is listened to
    // without a sign of it on the screen, so a widget that shows one stays.
    bool Fades() const { return fade && !microphone; }
    bool operator==(const SoundSettings&) const = default;
};

// The default for what is missing or makes no sense.
SoundSettings LoadSound(const json::Value& settings);
// Writes them into `settings`. What else is in there stays.
void SaveSound(const SoundSettings& sound, json::Value* settings);
// Those of them that are no part of a style: whose sound it is, and whether the widget goes away in silence.
std::vector<std::wstring> NotStyleOfSound();

// For the types' own settings.
float Between(const json::Value& v, float fallback, float least, float most);
double Rounded(float v);  // 0.4 and not 0.4000000059604645

}  // namespace soundhud::widgets
