#include "widgets/sound_settings.h"

#include <algorithm>
#include <cmath>

namespace soundhud::widgets {

float Between(const json::Value& v, float fallback, float least, float most) {
    return std::clamp(static_cast<float>(v.AsNumber(fallback)), least, most);
}

double Rounded(float v) { return std::round(v * 1000.0) / 1000.0; }

SoundSettings LoadSound(const json::Value& settings) {
    SoundSettings s;
    s.program = settings[L"program"].AsString();
    if (!s.program.empty()) s.programName = settings[L"programName"].AsString();
    else s.microphone = settings[L"microphone"].AsBool(false);
    s.inks = LoadInks(settings);
    s.fade = settings[L"fade"].AsBool(s.fade);
    return s;
}

void SaveSound(const SoundSettings& sound, json::Value* settings) {
    settings->Set(L"program", sound.program);
    settings->Set(L"programName", sound.programName);
    settings->Set(L"microphone", sound.microphone);
    SaveInks(sound.inks, settings);
    settings->Set(L"fade", sound.fade);
}

std::vector<std::wstring> NotStyleOfSound() { return {L"program", L"programName", L"microphone", L"fade"}; }

}  // namespace soundhud::widgets
