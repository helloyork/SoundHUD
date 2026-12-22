// Widgets that show a sound, which listen to a made-up one for a while before they are drawn: what they show depends on what
// has been.
#pragma once

#include <cmath>
#include <functional>
#include <memory>
#include <numbers>
#include <string>
#include <vector>

#include "core/json.h"
#include "fake_sessions.h"
#include "sound_player.h"
#include "ui/offscreen.h"
#include "ui/scene.h"
#include "widgets/frame.h"
#include "widgets/meter_widget.h"
#include "widgets/scope_widget.h"
#include "widgets/spectrum_widget.h"
#include "widgets/waveform.h"

// A kick, a bass that plays a line, a chord of sawtooth waves, and cymbals: something at every height.
inline soundhud::audio::Frame Song(int64_t i) {
    const double t = static_cast<double>(i) / soundhud::audio::kRate, beat = std::fmod(t, 0.5), half = std::fmod(t + 0.25, 0.5);
    const auto saw = [t](double hz, int overtones) {
        double sum = 0;
        for (int k = 1; k <= overtones; ++k) sum += std::sin(2 * std::numbers::pi * std::fmod(k * hz * t, 1.0)) / k;
        return sum;
    };
    const double bass[] = {55, 55, 82.4, 73.4};
    const double kick = 0.5 * std::exp(-beat * 16) * std::sin(2 * std::numbers::pi * (48 * beat + 4 * (1 - std::exp(-beat * 40))));
    const double low = 0.16 * saw(bass[static_cast<int>(t * 2) % 4], 12), chord = 0.035 * (saw(220, 24) + saw(277.2, 20) + saw(329.6, 18));
    const double cymbal = 0.10 * std::exp(-half * 22) * (soundhud::NoiseAt(i) - soundhud::NoiseAt(i - 1));
    return {static_cast<float>(kick + low + chord + cymbal), static_cast<float>(kick + 0.7 * low + 1.4 * chord + cymbal)};
}
namespace soundhud::widgets {

struct OneEar : Ear {
    explicit OneEar(std::shared_ptr<const audio::Ring> sound) : ring(std::move(sound)) { state.kind = audio::CaptureState::Kind::Recording; }
    const audio::CaptureState& State() const override { return state; }
    std::shared_ptr<const audio::Ring> Sound() const override { return ring; }
    const std::shared_ptr<const audio::Ring> ring;
    audio::CaptureState state;
};

// Widgets on a sheet, and a clock for them and the sound.
struct Band {
    SoundPlayer player;
    double time = 100;
    ui::Scene scene;
    const std::shared_ptr<audio::Sessions> sessions = std::make_shared<FakeSessions>();
    std::vector<std::unique_ptr<WidgetType>> types;
    std::vector<std::unique_ptr<Widget>> widgets;
    std::vector<WidgetBody*> bodies;  // of these, in their order

    Band(audio::Frame (*sound)(int64_t), ui::Size size, float scale) : player(sound) {
        scene.clock = [this] { return time; };
        scene.Resize(size, scale);
        const std::shared_ptr<const audio::Ring> ring(std::shared_ptr<void>(), &player.ring);
        const Hearing hearing{[ring](const audio::CaptureSource&, std::function<void()>) { return std::make_unique<OneEar>(ring); },
                              [this] { return player.now; }};
        types.push_back(MakeWaveform(sessions, hearing));
        types.push_back(MakeSpectrum(sessions, hearing));
        types.push_back(MakeScope(sessions, hearing));
        types.push_back(MakeMeter(sessions, hearing));
    }
    // `at` is all of the widget, with the background that it has.
    void Put(const std::wstring& type, const std::string& settings, const ui::Rect& at, Backing backing = Backing::None, float corners = 12) {
        for (const auto& t : types) {
            if (t->Info().id != type) continue;
            const json::Value all = t->Complete(json::Parse(settings).value_or(json::Value::Object()));
            widgets.push_back(t->Start(all, GroundOf(backing)));
            ui::Layer& layer = scene.AddLayer();
            layer.SetBounds(at);
            auto& body = layer.SetRoot<WidgetBody>();
            body.SetContent(widgets.back()->CreateView(true));
            body.SetCover(widgets.back()->GetCover());
            body.SetBackground(backing, corners, LoadInks(all));
            bodies.push_back(&body);
        }
    }
    // Once out of sight, and then for so long: with the first picture they know how large they are, and of how many bands that
    // makes them, so what they show at the end has a past.
    void Begin(ui::Offscreen& sheet, double seconds) {
        Play(0.1);
        sheet.Draw(scene, {-10000, -10000});
        Play(seconds);
    }
    void Play(double seconds, int rate = 60) {
        for (int i = 0; i < static_cast<int>(std::lround(seconds * rate)); ++i) {
            time += 1.0 / rate;
            player.Until(player.now + audio::kSecond / rate);
            scene.RunTimers();
            if (scene.WantsFrame()) scene.Frame();
            scene.Layout();
        }
    }
};

}  // namespace soundhud::widgets
