#include "widgets/waveform.h"

#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include "widgets/setting_lines.h"
#include "widgets/wave_miniature.h"
#include "widgets/wave_settings.h"
#include "widgets/wave_view.h"

namespace soundhud::widgets {

namespace {

constexpr wchar_t kGlyph = 0xE9D9;  // Diagnostic: a line that beats

class Waveform : public SoundWidget {
public:
    Waveform(const SoundParts& parts, std::shared_ptr<WaveSound> sound, const json::Value& settings, Ground ground)
        : SoundWidget(parts, sound, settings, ground), sound_(std::move(sound)), settings_(LoadWave(settings)) {
        sound_->wave.SetSmoothing(settings_.smoothing);
    }

private:
    Views MakeView() override {
        auto view = std::make_unique<WaveView>(sound_);
        view_ = view.get();
        return {std::move(view), view_};
    }
    bool Take(const json::Value& settings) override {
        const WaveSettings before = std::exchange(settings_, LoadWave(settings));
        if (settings_.smoothing == before.smoothing) return false;
        sound_->wave.SetSmoothing(settings_.smoothing);
        return true;
    }
    void ShowLook(const Inks& inks, Ground ground) override {
        view_->SetLook({.style = settings_.style,
                        .lineWidth = settings_.lineWidth,
                        .mirrored = settings_.mirrored,
                        .seam = NeedsEdge(ground) ? WaveLook{}.seam : 0.0f});
        view_->SetInks(inks, ground);
    }

    const std::shared_ptr<WaveSound> sound_;
    WaveSettings settings_;
    WaveView* view_ = nullptr;
};

class WaveformType : public SoundType {
public:
    explicit WaveformType(SoundParts parts)
        : SoundType({.id = L"waveform", .name = Str::Waveform, .glyph = kGlyph, .size = {360, 96}, .least = {80, 32}}, std::move(parts)) {}

    json::Value Complete(const json::Value& settings) const override {
        return SaveWave(LoadWave(settings), settings.IsObject() ? settings : json::Value::Object());
    }
    std::vector<ReadyMade> ReadyMades() const override {
        return {{},
                {R"({ "style": "filled", "colour": "violet", "gradient": "amber" })", {.background = Backing::Gradient, .corners = 24}},
                {R"({ "style": "line", "lineWidth": 3.5, "colour": "green" })", {.background = Backing::Dark, .corners = 24}},
                {R"({ "mirrored": false, "lineWidth": 4 })", {.background = Backing::Light, .corners = 24}}};
    }
    std::unique_ptr<Miniature> CreateMiniature() const override { return std::make_unique<WaveMiniature>(); }
    std::unique_ptr<Widget> Start(const json::Value& settings, Ground ground) override {
        return std::make_unique<Waveform>(Parts(), std::make_shared<WaveSound>(Parts().hearing.now), settings, ground);
    }

protected:
    std::vector<Style> Styles() const override { return {{L"line", Str::Line}, {L"filled", Str::Filled}, {L"bars", Str::Bars}}; }
    // The thickness and the smoothing can be such that two styles look alike.
    void Plain(json::Value* settings) const override {
        settings->Set(L"lineWidth", 2);
        settings->Set(L"smoothing", WaveSettings{}.smoothing);
    }
    void AddLines(const CardParts& to, const std::shared_ptr<CardSettings>& now) const override {
        const WaveSettings wave = LoadWave(now->All());
        AddThickness(to.style, wave.lineWidth, {WaveSettings::kLeastLine, WaveSettings::kMostLine, 0.5f}, [now](float v, bool done) { now->Set(L"lineWidth", Rounded(v), done); });
        AddSmoothing(to.style, wave.smoothing, [now](float v, bool done) { now->Set(L"smoothing", Rounded(v), done); });
        AddSwitch(to.style, Tr(Str::Mirror), wave.mirrored, [now](bool on) { now->Set(L"mirrored", on); });
    }
};

}  // namespace

std::unique_ptr<WidgetType> MakeWaveform(std::shared_ptr<audio::Sessions> sessions, Hearing hearing) {
    return std::make_unique<WaveformType>(SoundParts{std::move(sessions), std::move(hearing)});
}

}  // namespace soundhud::widgets
