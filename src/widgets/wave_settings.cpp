#include "widgets/wave_settings.h"

#include <string>
#include <utility>

namespace soundhud::widgets {

namespace {

constexpr std::pair<WaveStyle, const wchar_t*> kStyles[] = {
    {WaveStyle::Line, L"line"}, {WaveStyle::Filled, L"filled"}, {WaveStyle::Bars, L"bars"}};

}  // namespace

WaveSettings LoadWave(const json::Value& settings) {
    WaveSettings w;
    w.sound = LoadSound(settings);
    const std::wstring style = settings[L"style"].AsString();
    for (const auto& [value, name] : kStyles)
        if (style == name) w.style = value;
    w.lineWidth = Between(settings[L"lineWidth"], w.lineWidth, WaveSettings::kLeastLine, WaveSettings::kMostLine);
    w.smoothing = Between(settings[L"smoothing"], w.smoothing, 0, 1);
    w.mirrored = settings[L"mirrored"].AsBool(w.mirrored);
    return w;
}

json::Value SaveWave(const WaveSettings& wave, json::Value settings) {
    SaveSound(wave.sound, &settings);
    SaveDirection(wave.sound.inks, &settings);
    for (const auto& [value, name] : kStyles)
        if (wave.style == value) settings.Set(L"style", name);
    settings.Set(L"lineWidth", Rounded(wave.lineWidth));
    settings.Set(L"smoothing", Rounded(wave.smoothing));
    settings.Set(L"mirrored", wave.mirrored);
    return settings;
}

}  // namespace soundhud::widgets
