// The spectrum, the oscilloscope and the level meter as pictures. They are the real widgets, which listen to a made-up sound
// for a while before they are drawn: what they show depends on what has been.
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "core/json.h"
#include "core/log.h"
#include "fake_sessions.h"
#include "screens.h"
#include "sound_player.h"
#include "ui/canvas.h"
#include "ui/offscreen.h"
#include "ui/scene.h"
#include "widgets/meter_widget.h"
#include "widgets/scope_widget.h"
#include "widgets/spectrum_widget.h"
#include "widgets/waveform.h"

using namespace soundhud;
using namespace soundhud::widgets;
using audio::Frame;
using audio::kRate;
using audio::kSecond;
using audio::Ticks;

namespace {

constexpr float kAround = 16;  // DIPs
constexpr double kSeconds = 2.5;

// A kick, a bass that plays a line, a chord of sawtooth waves, and cymbals: something at every height.
Frame Song(int64_t i) {
    const double t = static_cast<double>(i) / kRate, beat = std::fmod(t, 0.5), half = std::fmod(t + 0.25, 0.5);
    const auto saw = [t](double hz, int overtones) {
        double sum = 0;
        for (int k = 1; k <= overtones; ++k) sum += std::sin(2 * std::numbers::pi * std::fmod(k * hz * t, 1.0)) / k;
        return sum;
    };
    const double bass[] = {55, 55, 82.4, 73.4};
    const double kick = 0.5 * std::exp(-beat * 16) * std::sin(2 * std::numbers::pi * (48 * beat + 4 * (1 - std::exp(-beat * 40))));
    const double low = 0.16 * saw(bass[static_cast<int>(t * 2) % 4], 12), chord = 0.035 * (saw(220, 24) + saw(277.2, 20) + saw(329.6, 18));
    const double cymbal = 0.10 * std::exp(-half * 22) * (NoiseAt(i) - NoiseAt(i - 1));
    return {static_cast<float>(kick + low + chord + cymbal), static_cast<float>(kick + 0.7 * low + 1.4 * chord + cymbal)};
}
Frame Tone(int64_t i) {
    const float v = 0.2f * SineAt(i, 440);
    return {v, 0.5f * v};
}
// A chord that ends after a second.
Frame Ended(int64_t i) { return i < kRate ? Song(i) : Frame{}; }
Frame Noise(int64_t i) { return {0.15f * NoiseAt(i), 0.15f * NoiseAt(i, 1)}; }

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

    Band(Frame (*sound)(int64_t), ui::Size size, float scale) : player(sound) {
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
    void Put(const std::wstring& type, const std::string& settings, const ui::Rect& at, bool background) {
        for (const auto& t : types) {
            if (t->Info().id != type) continue;
            widgets.push_back(t->Start(t->Complete(json::Parse(settings).value_or(json::Value::Object())), background));
            ui::Layer& layer = scene.AddLayer();
            layer.SetBounds(at);
            layer.SetRoot<ui::Column>().Insert(0, [&] {
                auto view = widgets.back()->CreateView(false);
                view->SetGrow(1);
                return view;
            }());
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
            player.Until(player.now + kSecond / rate);
            scene.RunTimers();
            if (scene.WantsFrame()) scene.Frame();
            scene.Layout();
        }
    }
};

struct One {
    const wchar_t* type;
    std::string settings;
    ui::Size size;
    bool background = false;
};

const std::vector<std::vector<One>>& Examples() {
    static const std::vector<std::vector<One>> all{
        {{L"spectrum", "{}", {320, 120}}, {L"spectrum", R"({"mirrored": true, "colour": "white", "bars": 32})", {240, 120}, true}, {L"spectrum", "{}", {96, 40}}},
        {{L"spectrum", R"({"style": "line", "gradient": "violet"})", {320, 120}}, {L"spectrum", R"({"style": "line", "mirrored": true, "colour": "white"})", {240, 120}},
         {L"spectrum", R"({"style": "line"})", {96, 40}}},
        {{L"spectrum", R"({"bars": 96, "axis": "linear", "colour": "white"})", {320, 80}}, {L"spectrum", R"({"bars": 8, "colour": "green", "gradient": "amber"})", {240, 80}},
         {L"spectrum", R"({"bars": 96})", {96, 80}, true}},
        {{L"spectrum", R"({"style": "ring", "bars": 72})", {170, 170}}, {L"spectrum", R"({"style": "ring", "mirrored": true, "colour": "violet", "gradient": "amber"})", {170, 170}},
         {L"spectrum", R"({"style": "ring", "colour": "white", "bars": 24})", {110, 110}, true}, {L"spectrum", R"({"style": "ring"})", {48, 48}},
         {L"meter", R"({"gradient": "amber"})", {64, 170}}, {L"meter", R"({"colour": "white"})", {24, 100}}},
        {{L"scope", "{}", {320, 120}}, {L"scope", R"({"duration": 50, "lineWidth": 3, "colour": "green", "gradient": "white"})", {240, 120}}, {L"scope", R"({"colour": "white"})", {96, 40}}},
        {{L"meter", "{}", {320, 56}}, {L"meter", R"({"colour": "green", "gradient": "amber"})", {240, 48}, true}, {L"meter", R"({"colour": "white"})", {96, 20}}},
    };
    return all;
}

bool Sheet(Frame (*sound)(int64_t), float scale, const std::wstring& path) {
    constexpr float kColumn = 760;
    float height = kAround;
    for (const auto& row : Examples()) {
        float most = 0;
        for (const One& one : row) most = std::max(most, one.size.h);
        height += most + kAround;
    }
    const ui::Size size{2 * kColumn, height};
    ui::Offscreen sheet(size, scale);
    if (!sheet.Ok()) return false;
    Band band(sound, size, scale);
    for (int light = 0; light < 2; ++light) {
        sheet.GetCanvas().Fill({light * kColumn, 0, kColumn, height}, 0, light ? ui::Rgb(0xFFFFFF) : ui::Rgb(0x14171C));
        float y = kAround;
        for (const auto& row : Examples()) {
            float x = light * kColumn + kAround, below = 0;
            for (const One& one : row) {
                const ui::Rect at{x, y, one.size.w, one.size.h};
                if (one.background) sheet.GetCanvas().Fill(at, 12, ui::Rgb(0x1B1E24, 0.8f));
                band.Put(one.type, one.settings, one.background ? ui::Rect{at.x + 12, at.y + 8, at.w - 24, at.h - 16} : at, one.background);
                x += at.w + kAround;
                below = std::max(below, at.h);
            }
            y += below + kAround;
        }
    }
    band.Begin(sheet, kSeconds);
    sheet.Draw(band.scene, {0, 0});
    return sheet.Save(path);
}

// What there is behind the spectra.
enum class Ground { Black, White, Page };

// The spectrum in every style, one to a row: in the sizes it has on people's desktops, the least there is among them, in one
// colour and in two, mirrored, and on a background.
bool Spectra(Ground ground, float scale, const std::wstring& path) {
    static const char* const kStyles[] = {"bars", "peaks", "segments", "dots", "reflection", "line", "ring", "halo"};
    struct Way {
        ui::Size size;
        const char* settings;
        bool background = false;
    };
    static const Way kWays[] = {{{320, 120}, ""},
                                {{240, 120}, R"(, "gradient": "amber")", true},
                                {{200, 120}, R"(, "colour": "green", "gradient": "violet", "bars": 24, "mirrored": true)"},
                                {{160, 64}, R"(, "colour": "white")"},
                                {{120, 64}, R"(, "colour": "white", "bars": 24)", true},
                                {{96, 40}, R"(, "colour": "violet", "gradient": "amber")"},
                                {{48, 32}, ""}};
    constexpr float kHigh = 120;
    float width = kAround;
    for (const Way& way : kWays) width += way.size.w + kAround;
    const ui::Size size{width, std::size(kStyles) * (kHigh + kAround) + kAround};
    ui::Offscreen sheet(size, scale);
    if (!sheet.Ok()) return false;
    ui::Canvas& canvas = sheet.GetCanvas();
    canvas.Fill({0, 0, size.w, size.h}, 0, ground == Ground::Black ? ui::Rgb(0x000000) : ui::Rgb(0xFFFFFF));
    if (ground == Ground::Page)
        for (float y = 0; y < size.h; y += 9)
            for (float x = 0; x < size.w; x += 7) canvas.Fill({x, y, 5 - std::fmod(x * 0.37f + y, 4.0f), 6}, 0, ui::Rgb(0x202020));
    Band band(Song, size, scale);
    float y = kAround;
    for (const char* style : kStyles) {
        float x = kAround;
        for (const Way& way : kWays) {
            const ui::Rect at{x, y, way.size.w, way.size.h};
            if (way.background) canvas.Fill(at, 12, ui::Rgb(0x1B1E24, 0.8f));
            band.Put(L"spectrum", std::string(R"({"style": ")") + style + '"' + way.settings + "}",
                     way.background ? ui::Rect{at.x + 12, at.y + 8, at.w - 24, at.h - 16} : at, way.background);
            x += way.size.w + kAround;
        }
        y += kHigh + kAround;
    }
    band.Begin(sheet, kSeconds);
    sheet.Draw(band.scene, {0, 0});
    return sheet.Save(path);
}

// The tiles that the styles are chosen by, as they are on the settings card: standing and mirrored, in one colour and in two.
bool Tiles(float scale, const std::wstring& path) {
    constexpr float kWide = 288, kHigh = 2 * 48 + ui::theme::kGap;
    static const char* const kLooks[] = {"{}", R"({"style": "dots", "colour": "green", "gradient": "amber"})", R"({"style": "line", "colour": "white", "mirrored": true})"};
    const ui::Size size{kWide + 2 * kAround, std::size(kLooks) * (kHigh + kAround) + kAround};
    ui::Offscreen sheet(size, scale);
    if (!sheet.Ok()) return false;
    sheet.GetCanvas().Fill({0, 0, size.w, size.h}, 0, ui::theme::kBody);
    const auto sessions = std::make_shared<FakeSessions>();
    const auto type = MakeSpectrum(sessions);
    float y = kAround;
    for (const char* look : kLooks) {
        ui::Scene scene;
        scene.Resize(size, scale);
        ui::Layer& layer = scene.AddLayer();
        layer.SetBounds({kAround, y, kWide, kHigh});  // nothing but the tiles, which come first
        auto& all = layer.SetRoot<ui::Column>();
        auto &style = all.Add<ui::Column>(), &color = all.Add<ui::Column>(), &background = all.Add<ui::Column>(), &behavior = all.Add<ui::Column>();
        type->AddControls({all.Add<ui::Row>(), style, color, background, behavior}, type->Complete(json::Parse(look).value_or(json::Value::Object())), [](const json::Value&, bool) {});
        scene.Layout();
        sheet.Draw(scene, {0, 0});
        y += kHigh + kAround;
    }
    return sheet.Save(path);
}

const std::vector<One>& OfEach() {
    static const std::vector<One> all{{L"spectrum", "{}", {180, 64}}, {L"spectrum", R"({"style": "line"})", {180, 64}}, {L"spectrum", R"({"style": "ring"})", {64, 64}},
                                      {L"scope", "{}", {180, 64}}, {L"scope", R"({"duration": 50})", {180, 64}}, {L"meter", "{}", {180, 64}}};
    return all;
}
const std::vector<One>& OfTheSpectrum() {
    static const std::vector<One> all{{L"spectrum", R"({"style": "peaks", "bars": 24})", {180, 64}}, {L"spectrum", R"({"style": "segments", "bars": 20})", {180, 64}},
                                      {L"spectrum", R"({"style": "dots", "bars": 20})", {180, 64}}, {L"spectrum", R"({"style": "reflection", "bars": 24})", {180, 64}},
                                      {L"spectrum", R"({"style": "line"})", {180, 64}}, {L"spectrum", R"({"style": "halo"})", {64, 64}}};
    return all;
}

// Under each other, a sixtieth of a second apart unless it says otherwise: what stands still shows as straight edges from one
// to the next.
bool Frames(Frame (*sound)(int64_t), const std::vector<One>& all, const std::wstring& path, double apart = 1.0 / 60) {
    constexpr int kFrames = 10;
    constexpr float kScale = 1.5f, kHigh = 64;
    float width = kAround;
    for (const One& one : all) width += one.size.w + kAround;
    ui::Offscreen sheet({width, kFrames * (kHigh + 4) + 2 * kAround}, kScale);
    if (!sheet.Ok()) return false;
    sheet.GetCanvas().Fill({0, 0, width, kFrames * (kHigh + 4) + 2 * kAround}, 0, ui::Rgb(0x14171C));
    Band band(sound, {width, kHigh}, kScale);
    float x = kAround;
    for (const One& one : all) {
        band.Put(one.type, one.settings, {x, 0, one.size.w, one.size.h}, true);
        x += one.size.w + kAround;
    }
    band.Begin(sheet, 0.9);
    for (int i = 0; i < kFrames; ++i) {
        band.Play(apart);
        sheet.Draw(band.scene, {0, kAround + i * (kHigh + 4)});
    }
    return sheet.Save(path);
}

}  // namespace

bool DrawVisuals(const std::wstring& folder) {
    bool good = true;
    for (const float scale : {1.0f, 1.5f, 2.0f}) good &= Sheet(Song, scale, folder + Fmt(L"\\visuals-%d.png", static_cast<int>(scale * 96)));
    good &= Frames(Tone, OfEach(), folder + L"\\visuals-frames-tone.png");
    good &= Frames(Noise, OfEach(), folder + L"\\visuals-frames-noise.png");
    good &= Frames(Song, OfEach(), folder + L"\\visuals-frames-song.png");
    for (const float scale : {1.0f, 1.5f, 2.0f})
        for (const auto& [ground, name] : {std::pair{Ground::Black, L"black"}, {Ground::White, L"white"}, {Ground::Page, L"page"}})
            good &= Spectra(ground, scale, folder + Fmt(L"\\spectra-%s-%d.png", name, static_cast<int>(scale * 96)));
    for (const float scale : {1.0f, 1.5f, 2.0f}) good &= Tiles(scale, folder + Fmt(L"\\spectra-tiles-%d.png", static_cast<int>(scale * 96)));
    good &= Frames(Tone, OfTheSpectrum(), folder + L"\\spectra-frames-tone.png");
    good &= Frames(Song, OfTheSpectrum(), folder + L"\\spectra-frames-song.png");
    good &= Frames(Ended, OfTheSpectrum(), folder + L"\\spectra-frames-ended.png", 0.15);
    return good;
}
