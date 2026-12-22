// One of every type of widget that SoundHUD has, for what has to hold for all of them. None of them hears or finds anything.
// And one that it does not have, with as much on its settings card as there may ever be.
#pragma once

#include <functional>
#include <memory>

#include "audio/recorders.h"
#include "fake_players.h"
#include "fake_sessions.h"
#include "features/media.h"
#include "microphone_at.h"
#include "timers_at.h"
#include "ui/controls.h"
#include "widgets/card_settings.h"
#include "widgets/ink_lines.h"
#include "widgets/countdown.h"
#include "widgets/media_widget.h"
#include "widgets/meter_widget.h"
#include "widgets/microphone.h"
#include "widgets/output_widget.h"
#include "widgets/scope_widget.h"
#include "widgets/setting_lines.h"
#include "widgets/spectrum_widget.h"
#include "widgets/waveform.h"
#include "widgets/widget.h"

// `services` and its stores outlive it.
struct EveryWidget {
    explicit EveryWidget(soundhud::Services& services) : timers(services, services.state) {
        using namespace soundhud;
        using namespace soundhud::widgets;
        const auto sessions = std::make_shared<FakeSessions>();
        types.Add(MakeWaveform(sessions, {}));
        types.Add(MakeSpectrum(sessions, {}));
        types.Add(MakeScope(sessions, {}));
        types.Add(MakeMeter(sessions, {}));
        types.Add(MakeCountdown(timers.timers));
        types.Add(MakeMicrophone(IdleMicrophone(services), std::make_shared<audio::Recorders>(sessions)));
        types.Add(MakeMedia(std::make_shared<PlayerControl>(services, std::make_shared<FakePlayers>())));
        types.Add(MakeOutput([](const std::function<void(const OutputNow&)>&) { return std::shared_ptr<void>(); }));
    }
    TimersAt timers;
    soundhud::widgets::WidgetTypes types;
};

// A spectrum with eight styles, and five lines under them: "style" is a to h, and all of them are drawn as bars.
class EightStyles : public soundhud::widgets::WidgetType {
public:
    EightStyles()
        : WidgetType({.id = L"eight", .name = soundhud::Str::Spectrum, .glyph = 0xE908}),
          spectrum_(soundhud::widgets::MakeSpectrum(std::make_shared<FakeSessions>(), {})) {}

    soundhud::json::Value Complete(const soundhud::json::Value& settings) const override {
        const std::wstring style = settings[L"style"].AsString();
        soundhud::json::Value all = spectrum_->Complete(settings);
        all.Set(L"style", style.size() == 1 && style[0] >= L'a' && style[0] <= L'h' ? style : std::wstring(L"a"));
        return all;
    }
    std::vector<std::wstring> NotStyle() const override { return spectrum_->NotStyle(); }
    std::wstring Summary(const soundhud::json::Value& settings) const override { return spectrum_->Summary(settings); }
    std::unique_ptr<soundhud::widgets::Miniature> CreateMiniature() const override { return spectrum_->CreateMiniature(); }
    std::unique_ptr<soundhud::widgets::Widget> Start(const soundhud::json::Value& settings, soundhud::widgets::Ground ground) override {
        return spectrum_->Start(settings, ground);
    }
    void AddControls(const CardParts& to, const soundhud::json::Value& settings, Changed changed) override {
        using namespace soundhud;
        using namespace soundhud::widgets;
        const auto now = std::make_shared<CardSettings>(settings, std::move(changed));
        AddStyles(to.style, *this, now,
                  {{L"a", Str::Bars}, {L"b", Str::Line}, {L"c", Str::Filled}, {L"d", Str::CircleStyle}, {L"e", Str::Bars}, {L"f", Str::Line}, {L"g", Str::Filled}, {L"h", Str::CircleStyle}},
                  [](json::Value* its) { its->Set(L"bars", 16); });
        AddThickness(to.style, 2, {1, 8, 0.5f}, [now](float v, bool done) { now->Set(L"lineWidth", v, done); });
        AddSmoothing(to.style, 0.4f, [now](float v, bool done) { now->Set(L"smoothing", v, done); });
        AddLine(to.style, Tr(Str::Frequency)).Add<ui::DropDown>(std::vector<ui::Choice>{{Tr(Str::Logarithmic)}, {Tr(Str::Linear)}}, 0).SetGrow(1);
        for (int i = 0; i < 2; ++i) AddSwitch(to.style, Tr(Str::Mirror), false, [now](bool on) { now->Set(L"mirrored", on); });
        AddInkLines(to.color, now);
        AddSwitch(to.behavior, Tr(Str::FadeWhenSilent), true, [now](bool on) { now->Set(L"fade", on); });
    }

private:
    const std::unique_ptr<soundhud::widgets::WidgetType> spectrum_;
};
