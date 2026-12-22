#include "screens.h"

#include <windows.h>

#include <chrono>
#include <cmath>
#include <functional>
#include <utility>
#include <vector>

#include "core/language.h"
#include "core/log.h"
#include "core/tr.h"
#include "every_widget.h"
#include "fake_keyboard.h"
#include "fake_players.h"
#include "fake_sessions.h"
#include "microphone_at.h"
#include "overlay/desk.h"
#include "sound_room.h"
#include "timers_at.h"
#include "ui/offscreen.h"
#include "ui/panel_frame.h"
#include "widgets/countdown.h"
#include "widgets/host.h"
#include "widgets/ink_lines.h"
#include "widgets/media_widget.h"
#include "widgets/meter_widget.h"
#include "widgets/microphone.h"
#include "widgets/output_widget.h"
#include "widgets/panel.h"
#include "widgets/presets.h"
#include "widgets/scope_widget.h"
#include "widgets/spectrum_widget.h"
#include "widgets/wave_settings.h"
#include "widgets/waveform.h"

using namespace soundhud;
using namespace soundhud::widgets;
using ui::Point;
using ui::Rect;

namespace {

constexpr float kScales[] = {1, 1.5f, 2};

const WatchOutput kNoOutput = [](const std::function<void(const OutputNow&)>&) { return std::shared_ptr<void>(); };

// Everybody listens to the same sound, and the time stands still.
struct OneEar : Ear {
    explicit OneEar(std::shared_ptr<const audio::Ring> sound) : ring(std::move(sound)) { state.kind = audio::CaptureState::Kind::Recording; }
    const audio::CaptureState& State() const override { return state; }
    std::shared_ptr<const audio::Ring> Sound() const override { return ring; }
    const std::shared_ptr<const audio::Ring> ring;
    audio::CaptureState state;
};

struct NothingFullScreen : FullScreen {
    bool Fills(const Monitor&) override { return false; }
};

// One scene after the other, with a clock of their own.
struct Clock {
    double time = 100;
    void Step(ui::Scene& s) {
        s.RunTimers();
        if (s.WantsFrame()) s.Frame();
        s.Layout();
    }
    void Wait(double seconds, const std::function<std::vector<ui::Scene*>()>& scenes) {
        for (const double end = time + seconds; time < end;) {
            time += 0.01;
            for (ui::Scene* s : scenes()) Step(*s);
        }
    }
};

Hearing HearingOf(const std::shared_ptr<const audio::Ring>& sound, audio::Ticks now) {
    return {[sound](const audio::CaptureSource&, std::function<void()>) { return std::make_unique<OneEar>(sound); }, [now] { return now; }};
}

// What shows a sound, in the order in which SoundHUD has them.
void AddSounds(WidgetTypes* types, const Hearing& hearing) {
    const auto sessions = std::make_shared<FakeSessions>();
    types->Add(MakeWaveform(sessions, hearing));
    types->Add(MakeSpectrum(sessions, hearing));
    types->Add(MakeScope(sessions, hearing));
    types->Add(MakeMeter(sessions, hearing));
}

// A screen with the overlay and the windows of the widgets, a hand, and a clock.
struct Screen : Clock {
    struct Window : Float {
        explicit Window(Screen& on) : on(on) {
            scene.clock = [&on] { return on.time; };
            on.windows.push_back(this);
        }
        ~Window() override { std::erase(on.windows, this); }
        ui::Scene& GetScene() override { return scene; }
        void SetBounds(const RECT& pixels, float scale) override {
            at = {pixels.left / scale, pixels.top / scale};
            scene.Resize({(pixels.right - pixels.left) / scale, (pixels.bottom - pixels.top) / scale}, scale);
        }
        void SetHiddenFromCapture(bool) override {}
        void Show() override { shown = true; }
        void Hide() override { shown = false; }
        bool Shown() const override { return shown; }
        Screen& on;
        ui::Scene scene;
        Point at;
        bool shown = false;
    };

    const overlay::Screen screen;
    Store settings, state;
    FakeNotices notices;
    FakeShell shell;
    Services services{settings, state, notices, shell};
    WidgetTypes types;
    std::vector<Window*> windows;
    std::unique_ptr<Host> host;
    Panels panels;
    ui::Scene scene;
    std::unique_ptr<overlay::Desk> desk;

    Screen(const overlay::Screen& s, const std::shared_ptr<const audio::Ring>& sound, audio::Ticks now) : screen(s) {
        AddSounds(&types, HearingOf(sound, now));
        host = std::make_unique<Host>(settings, state, types, Outside{
            .open = [this] { return std::make_unique<Window>(*this); },
            .monitors = [this] { return Monitors{{0, 0, screen.width, screen.height, screen.dpi}}; },
            .work = [](const Monitor& m) { return Rect{0, 0, m.Room().w, m.Room().h - 48}; },
            .watch = [](std::function<void()>) { return std::make_unique<NothingFullScreen>(); }});
        panels.Add(MakeWidgetsPanel(services, *host));
        scene.clock = [this] { return time; };
        scene.Resize(screen.InDips(), screen.Scale());
        desk = std::make_unique<overlay::Desk>(scene, state, panels);
        desk->SetGuests(host.get());
        host->Start();
        desk->Open(*panels.All()[0]);
        desk->Show(screen);
        Wait(0.5);
    }
    ~Screen() { host->Stop(); }

    void Wait(double seconds) {
        Clock::Wait(seconds, [this] {
            std::vector<ui::Scene*> all{&scene};
            for (Window* w : windows) all.push_back(&w->scene);
            return all;
        });
    }
    void Carry(Point from, Point to, bool drop) {
        time += 1;
        scene.PointerMove(from);
        scene.PointerDown(from);
        for (int i = 1; i <= 50; ++i) {
            Wait(0.01);
            scene.PointerMove({from.x + (to.x - from.x) * i / 50, from.y + (to.y - from.y) * i / 50});
        }
        Wait(0.2);
        if (drop) scene.PointerUp(to);
        Wait(0.4);
    }
    // The middle of the widget that was added last.
    Point Last() const {
        Rect r;
        for (const auto& layer : scene.Layers())
            if (dynamic_cast<WidgetFrame*>(&layer->Root())) r = layer->Bounds();
        return r.Center();
    }
    template <class T>
    T* Find() const {
        for (const auto& layer : scene.Layers())
            if (auto* t = dynamic_cast<T*>(&layer->Root())) return t;
        return nullptr;
    }
    bool Save(const std::wstring& path) {
        ui::Offscreen out(screen.InDips(), screen.Scale());
        if (!out.Ok()) return false;
        out.Backdrop();
        for (Window* w : windows)
            if (w->shown) out.Draw(w->scene, w->at);
        out.Draw(scene, {0, 0});
        return out.Save(path);
    }
};

// ---------------------------------------------------------------- the panel and the card by themselves

struct Waveform {
    WaveSettings wave;
    int monitor = 0;
    const wchar_t* other = nullptr;  // a widget of this type instead
    const char* settings = "{}";     // and what is different about it
    Backing background = Backing::None;
};

WaveSettings From(const wchar_t* program, WaveSettings wave) {
    wave.sound.program = wave.sound.programName = program;
    return wave;
}

// The panel with these widgets, in a frame as the overlay gives it, and nothing else of the overlay.
struct PanelAlone : Clock {
    struct NoWindow : Float {
        ui::Scene scene;
        bool shown = false;
        ui::Scene& GetScene() override { return scene; }
        void SetBounds(const RECT& pixels, float scale) override {
            scene.Resize({(pixels.right - pixels.left) / scale, (pixels.bottom - pixels.top) / scale}, scale);
        }
        void SetHiddenFromCapture(bool) override {}
        void Show() override { shown = true; }
        void Hide() override { shown = false; }
        bool Shown() const override { return shown; }
    };

    Store settings, state;
    FakeNotices notices;
    FakeShell shell;
    Services services{settings, state, notices, shell};
    TimersAt timers{services, state};
    WidgetTypes types;
    std::unique_ptr<Host> host;
    std::unique_ptr<Panel> panel;
    ui::Scene overlay, scene;
    ui::PanelFrame* frame = nullptr;

    PanelAlone(const std::vector<Waveform>& all, ui::Size size, ui::Size canvas, Point at, float scale,
               const std::shared_ptr<const audio::Ring>& sound, audio::Ticks now) {
        const Monitors monitors{{0, 0, 1920, 1080, 96}, {1920, 0, 1920, 1080, 96}};
        {
            KeptWidgets kept(state);
            for (const Waveform& w : all)
                kept.Add(w.other ? w.other : L"waveform", w.other ? json::Parse(w.settings).value_or(json::Value::Object()) : SaveWave(w.wave), {.background = w.background}, monitors, {static_cast<size_t>(w.monitor), {300, 300, 360, 96}});
        }
        AddSounds(&types, HearingOf(sound, now));
        types.Add(MakeCountdown(timers.timers));
        types.Add(MakeMicrophone(IdleMicrophone(services), std::make_shared<audio::Recorders>(std::make_shared<FakeSessions>())));
        types.Add(MakeMedia(std::make_shared<PlayerControl>(services, std::make_shared<FakePlayers>())));
        types.Add(MakeOutput(kNoOutput));
        host = std::make_unique<Host>(settings, state, types, Outside{
            .open = [] { return std::make_unique<NoWindow>(); },
            .monitors = [monitors] { return monitors; },
            .work = [](const Monitor& m) { return m.Room(); },
            .watch = [](std::function<void()>) { return std::make_unique<NothingFullScreen>(); }});
        for (ui::Scene* s : {&overlay, &scene}) s->clock = [this] { return time; };
        overlay.Resize({1920, 1080}, 1);
        scene.Resize(canvas, scale);
        host->Start();
        host->Come(overlay, {1920, 1080, 96}, {0, 0});
        panel = MakeWidgetsPanel(services, *host);
        if (!size.w) size = panel->Info().size;
        ui::Layer& layer = scene.AddLayer();
        frame = &layer.SetRoot<ui::PanelFrame>(Tr(panel->Info().title));
        frame->SetContent(panel->CreateView());
        frame->SetBar(panel->CreateBar());
        panel->Refresh();
        layer.SetBounds({at.x, at.y, size.w, size.h});
        Settle(0.5);
    }
    ~PanelAlone() {
        panel->DestroyView();
        host->Go();
        host->Stop();
    }
    void Settle(double seconds) {
        Wait(seconds, [this] { return std::vector<ui::Scene*>{&overlay, &scene}; });
    }
};

}  // namespace

bool DrawScreens(const std::wstring& folder, const std::shared_ptr<const audio::Ring>& sound, audio::Ticks now) {
    bool good = true;
    for (const overlay::Screen& kind : {overlay::Screen{1366, 768, 96}, {1920, 1080, 96}, {2560, 1440, 144}, {3840, 2160, 192}}) {
        const std::wstring name = Fmt(L"-%d-%d.png", kind.width, kind.dpi);
        const ui::Size size = kind.InDips();
        Screen s(kind, sound, now);
        // On the light half of the backdrop and on the dark one, one of them with a background.
        s.host->Add(*s.types.All()[0]);
        s.Wait(0.5);
        json::Value other = s.types.All()[0]->Complete(json::Value::Object());
        other.Set(L"style", L"filled");
        s.Find<SettingsCard>()->onChange({.opacity = 0.9f, .background = Backing::Dark}, other, true);
        const Point first{std::round(size.w * 0.45f), std::round(size.h * 0.22f)};
        s.Carry(s.Last(), first, true);
        s.host->Add(*s.types.All()[0]);
        s.Wait(0.5);
        good &= s.Save(folder + L"\\card" + name);
        // Below the other one, nearly in line with it and nearly in the middle of the screen.
        s.Carry(s.Last(), {first.x + 4, size.h / 2 + 3}, false);
        good &= s.Save(folder + L"\\drag" + name);
        s.scene.PointerUp({first.x + 4, size.h / 2 + 3});
        s.desk->Leave(0);
        s.desk->Clear();
        s.Wait(0.5);
        good &= s.Save(folder + L"\\alone" + name);
    }
    return good;
}

bool DrawPanels(const std::wstring& folder, const std::shared_ptr<const audio::Ring>& sound, audio::Ticks now) {
    const std::wstring kLongName = Sample(L"A Game with a Very Long Name: Ultimate Deluxe Edition of the Year", L"名字很长的一个游戏：终极豪华年度完整版 (Ultimate Edition)");
    const WaveSettings bars, filled{.style = WaveStyle::Filled, .lineWidth = 1.5f}, line{.style = WaveStyle::Line, .lineWidth = 2};
    const std::vector<Waveform> one{{filled}};
    const std::vector<Waveform> five{{filled},
                                     {From(L"Spotify", bars)},
                                     {From(L"Microsoft Edge", line)},
                                     {From(kLongName.c_str(), {.sound = {.inks = {Spot::White}}, .style = WaveStyle::Bars, .lineWidth = 4, .mirrored = false})},
                                     {.other = L"countdown"}};
    std::vector<Waveform> six = five;
    six.push_back({.other = L"microphone"});
    // One of each kind and style, side by side, and most of the backgrounds.
    const std::vector<Waveform> each{{line},
                                     {filled},
                                     {bars},
                                     {.other = L"spectrum"},
                                     {.other = L"spectrum", .settings = R"({"style": "line", "gradient": "violet"})", .background = Backing::Gradient},
                                     {.other = L"spectrum", .settings = R"({"style": "ring", "bars": 32, "mirrored": true, "gradient": "amber"})"},
                                     {.other = L"scope"},
                                     {.other = L"meter", .settings = R"({"microphone": true, "colour": "green", "gradient": "amber"})", .background = Backing::Light},
                                     {.other = L"countdown", .background = Backing::Tint},
                                     {.other = L"microphone", .background = Backing::Outline},
                                     {.other = L"media", .background = Backing::Cover},
                                     {.other = L"output", .background = Backing::Clear},
                                     {.other = L"output", .settings = R"({"style": "ring", "colour": "green", "gradient": "amber"})"}};
    const std::vector<Waveform> apart{{filled}, {From(kLongName.c_str(), bars), 1}, {From(L"Spotify", line), 1}};

    struct State {
        const std::vector<Waveform>& widgets;
        ui::Size size;                            // none: the usual one
        std::function<void(PanelAlone&)> then = [](PanelAlone&) {};
    };
    // Selects the tile with the plus: the list of what there is comes up under it, with the pointer on the second.
    const auto choose = [](float x, float y) {
        return [x, y](PanelAlone& p) {
            const Rect r = p.frame->GetLayer()->Bounds();
            p.scene.PointerMove({r.x + x, r.y + y});
            p.scene.PointerDown({r.x + x, r.y + y});
            p.scene.PointerUp({r.x + x, r.y + y});
            p.Settle(0.3);
            p.scene.PointerMove({r.x + x, r.y + y + 69 + 34});
            p.Settle(0.5);
        };
    };
    const auto pointAt = [](float x, float y) {
        return [x, y](PanelAlone& p) {
            const Rect r = p.frame->GetLayer()->Bounds();
            p.scene.PointerMove({r.x + x, r.y + y});
            p.Settle(1);
        };
    };
    const std::vector<Waveform> none;
    const std::vector<std::vector<State>> lines{
        {{none, {}, pointAt(90, 80)}, {none, {}, choose(90, 82)}, {one, {}, [](PanelAlone& p) { p.host->Select(1); }}, {five, {}, [](PanelAlone& p) { p.host->Select(2); }}},
        {{five, {340, 324}}, {six, {520, 324}, pointAt(420, 80)}, {one, {180, 139}}, {five, {180, 260}}},
        {{six, {340, 324}, [](PanelAlone& p) { p.host->SetShown(false), p.Settle(1); }}, {apart, {}}, {apart, {}, pointAt(308, 110)}},
        {{each, {520, 518}}, {each, {840, 334}}},
    };

    bool good = true;
    for (const float scale : kScales) {
        constexpr ui::Size kSheet{1500, 1550};
        constexpr float kAround = 24;
        ui::Offscreen out(kSheet, scale);
        if (!out.Ok()) return false;
        out.Backdrop();
        float y = kAround;
        for (const std::vector<State>& in : lines) {
            float x = kAround, below = 0;
            for (const State& state : in) {
                PanelAlone p(state.widgets, state.size, kSheet, {x, y}, scale, sound, now);
                state.then(p);
                out.Draw(p.scene, {0, 0});
                const Rect r = p.frame->GetLayer()->Bounds();
                x = r.Right() + kAround;
                below = std::max(below, r.Bottom());
            }
            y = below + kAround;
        }
        good &= out.Save(folder + Fmt(L"\\panels-%d.png", static_cast<int>(scale * 96)));
    }
    return good;
}

bool DrawCards(const std::wstring& folder) {
    const auto type = MakeWaveform(std::make_shared<FakeSessions>(), {});
    Store settings, kept;
    FakeNotices notices;
    FakeShell shell;
    Services services{settings, kept, notices, shell};
    TimersAt timers(services, kept);
    const auto spectrum = MakeSpectrum(std::make_shared<FakeSessions>(), {}), meter = MakeMeter(std::make_shared<FakeSessions>(), {});
    const auto output = MakeOutput(kNoOutput);
    struct State {
        WaveSettings wave;
        WidgetLook look;
        Widget::Status status;
        uint32_t accent = 0;  // another one than the system's
        float height = 0;     // less than it needs
        Point pointer{-1, -1};
        WidgetType* other = nullptr;  // not the waveform
        const char* settings = "{}";  // and what is different about it
        Page page = Page::Style;
    };
    EightStyles eight;
    const std::wstring kLongName = Sample(L"A Game with a Very Long Name: Ultimate Edition", L"名字很长的一个游戏：终极豪华年度完整版");
    const std::vector<State> states{
        {{}, {}, {}},
        {.wave = From(L"Spotify", {.sound = {.inks = {Spot::White}, .fade = false}, .style = WaveStyle::Line, .lineWidth = 6, .mirrored = false}),
         .look = {.opacity = 0.4f, .background = Backing::Dark, .hideOverFullScreen = true, .hideFromCapture = true},
         .status = {Tr(Str::WaitingForPlayback)}, .pointer = {220, 157}, .page = Page::Background},
        {From(kLongName.c_str(), {.style = WaveStyle::Filled}), {}, {Tr(Str::WaitingForPlayback)}, 0xFFB900, 0, {240, 20}},
        {From(kLongName.c_str(), {.style = WaveStyle::Filled}), {}, {Tr(Str::CannotCaptureOneApp)}},
        {From(kLongName.c_str(), {}), {}, {Tr(Str::CaptureMutedByAnotherApp)}, 0, 0, {60, 28}},
        {From(kLongName.c_str(), {}), {}, {}},
        {.status = {Tr(Str::NoOutputDevices)}, .accent = 0x0B1F5C, .pointer = {180, 160}, .page = Page::Color},
        {{}, {}, {Tr(Str::CouldNotGetAudio), Tr(Str::ErrorNumber, L"0x88890004")}, 0x000000, 280, {60, 28}},
        {{}, {}, {Tr(Str::DeviceInExclusiveUse)}, 0, 0, {60, 28}},
        {.pointer = {180, 106}, .other = &eight},
        {.status = {Tr(Str::MicrophoneInExclusiveUse)}, .pointer = {260, 380}, .other = spectrum.get(), .settings = R"({"style": "line", "microphone": true, "gradient": "violet", "axis": "linear"})"},
        {.other = spectrum.get(), .settings = R"({"style": "ring", "mirrored": true, "bars": 64, "colour": "violet", "gradient": "amber"})"},
        {.status = {Tr(Str::NoMicrophonePermission)}, .other = meter.get(), .settings = R"({"microphone": true, "colour": "green", "gradient": "amber"})", .page = Page::Behavior},
        {.other = output.get(), .settings = R"({"style": "ring", "always": true, "gradient": "amber"})"},
    };
    bool good = true;
    for (const float scale : kScales) {
        constexpr float kAround = 24;
        const ui::Size sheet{kAround + states.size() * (SettingsCard::kWidth + kAround), 520};
        ui::Offscreen out(sheet, scale);
        if (!out.Ok()) return false;
        out.Backdrop();
        float x = kAround;
        for (const State& state : states) {
            if (state.accent || state.height) ui::theme::SetAccent(ui::Rgb(state.accent));
            Clock clock;
            ui::Scene scene;
            scene.clock = [&clock] { return clock.time; };
            scene.Resize(sheet, scale);
            ui::Layer& layer = scene.AddLayer();
            auto& card = layer.SetRoot<SettingsCard>(state.other ? *state.other : *type, state.look, state.other ? state.other->Complete(json::Parse(state.settings).value_or(json::Value::Object())) : SaveWave(state.wave));
            layer.SetOutset(card.GetShadow().Extent());
            card.SetStatus(state.status);
            card.SetPage(state.page);
            const float height = state.height ? state.height : std::ceil(layer.Measure({SettingsCard::kWidth, ui::kUnbounded}).h);
            layer.SetBounds({x, kAround, SettingsCard::kWidth, height});
            scene.Layout();
            if (state.pointer.x >= 0) scene.PointerMove({x + state.pointer.x, kAround + state.pointer.y});
            clock.Wait(1, [&scene] { return std::vector{&scene}; });
            out.Draw(scene, {0, 0});
            x += SettingsCard::kWidth + kAround;
            ui::theme::Refresh();
        }
        good &= out.Save(folder + Fmt(L"\\cards-%d.png", static_cast<int>(scale * 96)));
    }
    return good;
}

// microphone-<dpi>.png: on black, on white, on a page full of text and on the dimmed screen, in each of its states and
// sizes, with and without programs that record.
bool DrawMicrophones(const std::wstring& folder) {
    using State = soundhud::Microphone::State;
    struct One {
        ui::Size size;
        uint32_t key = 0;
        bool muted = false, held = false;
        int recording = 0;
        Backing background = Backing::None;
        bool overlay = false;
        const wchar_t* show = L"always";
    };
    const std::vector<One> all{
        {{136, 48}},
        {{136, 48}, 0, true},
        {{136, 48}, VK_RCONTROL},
        {{136, 48}, VK_RCONTROL, false, true, 2},
        {{136, 48}, 0, false, false, 2},
        {{136, 48}, 0, true, false, 1, Backing::Dark},
        {{136, 48}, 0, false, false, 0, Backing::None, true, L"muted"},
        {{300, 48}, 0, false, false, 6},
        {{48, 48}, VK_RCONTROL, false, true, 2},
        {{32, 32}, 0, true},
        {{32, 32}},
        {{220, 120}, VK_RCONTROL, false, true, 1},
    };
    wchar_t windows[MAX_PATH] = L"";
    GetWindowsDirectoryW(windows, MAX_PATH);
    const wchar_t* const programs[] = {L"\\explorer.exe", L"\\System32\\mspaint.exe", L"\\System32\\notepad.exe", L"\\regedit.exe", L"\\System32\\mmc.exe", L"\\System32\\cmd.exe"};
    bool good = true;
    for (const float scale : kScales) {
        constexpr float kAround = 20, kColumn = 340;
        float height = kAround;
        for (const One& o : all) height += o.size.h + kAround;
        const ui::Size sheet{4 * kColumn, height};
        ui::Offscreen out(sheet, scale);
        if (!out.Ok()) return false;
        out.Backdrop();
        ui::Canvas& canvas = out.GetCanvas();
        canvas.Fill({0, 0, kColumn, height}, 0, ui::Rgb(0x05070A));
        canvas.Fill({kColumn, 0, kColumn, height}, 0, ui::White(1));
        for (float y = 0; y < height; y += 9)
            for (float x = 2 * kColumn; x < 3 * kColumn; x += 7)
                canvas.Fill({x, y, 5 - std::fmod(x * 0.37f + y, 4.0f), 6}, 0, ui::Rgb(std::fmod(y, 180.0f) < 90 ? 0x202020 : 0xE8E8E8));
        for (int column = -1; column < 4; ++column) {  // once beside the sheet, where the icons are read
            float y = kAround;
            for (const One& o : all) {
                Store settings, kept;
                FakeNotices notices;
                FakeShell shell;
                FakeKeyboard keyboard;
                Services services{.settings = settings, .state = kept, .notices = notices, .shell = shell, .keys = keyboard.keys};
                MicrophoneAt at(services, kept);
                at.Start(o.key);
                const auto recording = std::make_shared<FakeSessions>();
                for (int i = 0; i < o.recording; ++i) recording->Play(windows + std::wstring(programs[i]), static_cast<DWORD>(10 + i), L"headset");
                const auto type = MakeMicrophone(at.microphone, std::make_shared<audio::Recorders>(recording));
                json::Value own = json::Value::Object();
                own.Set(L"show", o.show);
                const auto widget = type->Start(type->Complete(own), GroundOf(o.background));
                if (o.muted) at.microphone->SetMuted(true);
                at.Until(o.muted ? State::Muted : o.key ? State::Waiting : State::Open);
                if (o.held) keyboard.Press(o.key);
                recording->Pump();
                recording->Tell();
                Clock clock;
                ui::Scene scene;
                scene.clock = [&clock] { return clock.time; };
                scene.Resize(sheet, scale);
                ui::Layer& layer = scene.AddLayer();
                auto& body = layer.SetRoot<WidgetBody>();
                body.SetBackground(o.background);
                body.SetContent(widget->CreateView(!o.overlay));
                layer.SetBounds({column * kColumn + 20, y, o.size.w, o.size.h});
                for (int i = 0; i < 20; ++i) {  // for the icons, which are read on other threads
                    scene.Layout();
                    out.Draw(scene, {-10000, -10000});
                    clock.Wait(0.05, [&scene] { return std::vector{&scene}; });
                    Sleep(2);
                }
                out.Draw(scene, {0, 0});
                widget->DestroyView();
                y += o.size.h + kAround;
            }
        }
        good &= out.Save(folder + Fmt(L"\\microphone-%d.png", static_cast<int>(scale * 96)));
    }
    return good;
}

bool DrawCountdowns(const std::wstring& folder) {
    struct State {
        ui::Size size;
        std::function<void(TimersAt&)> set;
        Backing background = Backing::None;
        bool overlay = false;
    };
    const auto sleep = [](TimersAt& t) { t.Start(TimerKind::Sleep, 30), t.Pass(16 * 60); };
    const auto mute = [](TimersAt& t) { t.Start(TimerKind::Mute, 5), t.Pass(255); };
    const auto both = [](TimersAt& t) { t.Start(TimerKind::Sleep, 90), t.Pass(8 * 60), t.Start(TimerKind::Mute, 15), t.Pass(9 * 60); };
    const auto muted = [](TimersAt& t) { t.PlayGame(), t.Start(TimerKind::Sleep, 5), t.Pass(6 * 60); };
    const auto nothing = [](TimersAt&) {};
    const std::vector<State> states{
        {{216, 72}, sleep}, {{216, 72}, mute},           {{216, 72}, both},      {{440, 72}, both},
        {{216, 72}, muted}, {{216, 72}, nothing, Backing::None, true}, {{72, 28}, sleep}, {{90, 60}, both},
        {{216, 72}, sleep, Backing::Dark}, {{160, 120}, both, Backing::Dark}, {{480, 150}, mute}};
    bool good = true;
    for (const float scale : kScales) {
        constexpr float kAround = 20, kColumn = 500;
        float height = kAround;
        for (const State& s : states) height += s.size.h + kAround;
        const ui::Size sheet{4 * kColumn, height};
        ui::Offscreen out(sheet, scale);
        if (!out.Ok()) return false;
        out.Backdrop();
        ui::Canvas& canvas = out.GetCanvas();
        canvas.Fill({0, 0, kColumn, height}, 0, ui::Rgb(0x05070A));
        canvas.Fill({kColumn, 0, kColumn, height}, 0, ui::White(1));
        // Lines of black and white, as on a page full of text.
        for (float y = 0; y < height; y += 9)
            for (float x = 2 * kColumn; x < 3 * kColumn; x += 7)
                canvas.Fill({x, y, 5 - std::fmod(x * 0.37f + y, 4.0f), 6}, 0, ui::Rgb(std::fmod(y, 180.0f) < 90 ? 0x202020 : 0xE8E8E8));
        for (int column = 0; column < 4; ++column) {
            float y = kAround;
            for (const State& state : states) {
                Store settings, kept;
                FakeNotices notices;
                FakeShell shell;
                Services services{settings, kept, notices, shell};
                TimersAt world(services, kept);
                state.set(world);
                const auto type = MakeCountdown(world.timers);
                const auto widget = type->Start(json::Value::Object(), GroundOf(state.background));
                Clock clock;
                ui::Scene scene;
                scene.clock = [&clock] { return clock.time; };
                scene.Resize(sheet, scale);
                ui::Layer& layer = scene.AddLayer();
                auto& body = layer.SetRoot<WidgetBody>();
                body.SetBackground(state.background);
                body.SetContent(widget->CreateView(!state.overlay));
                layer.SetBounds({column * kColumn + 10, y, state.size.w, state.size.h});
                scene.Layout();
                out.Draw(scene, {0, 0});
                widget->DestroyView();
                y += state.size.h + kAround;
            }
        }
        good &= out.Save(folder + Fmt(L"\\countdown-%d.png", static_cast<int>(scale * 96)));
    }
    return good;
}

namespace {

// pages-<dpi>.png: a line of cards for each language and half of the types, each type on one page after the other.
bool DrawPages(const std::wstring& folder) {
    Store settings, kept;
    FakeNotices notices;
    FakeShell shell;
    Services services{settings, kept, notices, shell};
    const EveryWidget every(services);
    bool good = true;
    for (const float scale : kScales) {
        constexpr float kAround = 24, kLine = 464;
        constexpr int kInALine = 13;
        const ui::Size sheet{kAround + kInALine * (SettingsCard::kWidth + kAround), kAround + 4 * kLine};
        ui::Offscreen out(sheet, scale);
        if (!out.Ok()) return false;
        out.Backdrop();
        float y = kAround;
        for (const Language language : {Language::English, Language::Chinese}) {
            const SpeakingIn speaking(language);
            int at = 0;
            for (const auto& type : every.types.All()) {
                for (const Page page : {Page::Style, Page::Color, Page::Background, Page::Behavior}) {
                    Clock clock;
                    ui::Scene scene;
                    scene.clock = [&clock] { return clock.time; };
                    scene.Resize(sheet, scale);
                    ui::Layer& layer = scene.AddLayer();
                    auto& card = layer.SetRoot<SettingsCard>(*type, WidgetLook{.background = Backing::Dark}, type->Complete(json::Value::Object()));
                    if (!card.HasPage(page)) continue;
                    card.SetPage(page);
                    layer.SetOutset(card.GetShadow().Extent());
                    layer.SetBounds({kAround + at % kInALine * (SettingsCard::kWidth + kAround), y + at / kInALine * kLine, SettingsCard::kWidth,
                                     std::ceil(layer.Measure({SettingsCard::kWidth, ui::kUnbounded}).h)});
                    clock.Wait(1, [&scene] { return std::vector{&scene}; });
                    out.Draw(scene, {0, 0});
                    ++at;
                }
            }
            y += 2 * kLine;
        }
        good &= out.Save(folder + Fmt(L"\\pages-%d.png", static_cast<int>(scale * 96)));
    }
    return good;
}

}  // namespace

bool DrawInks(const std::wstring& folder) {
    struct One {
        const wchar_t* type;
        const char* settings;
        int pressed = 0;  // 1: the last spot; 2: and then the second end
        Backing backing = Backing::Dark;
    };
    static const One all[] = {{L"spectrum", "{}"},
                              {L"spectrum", R"({ "style": "line", "colour": "blue", "gradient": "violet", "direction": "horizontal" })"},
                              {L"spectrum", R"({ "colour": "violet", "gradient": "amber" })"},
                              {L"spectrum", R"({ "colour": "#000000" })"},
                              {L"spectrum", "{}", 1},
                              {L"spectrum", R"({ "colour": "blue" })", 2},
                              {L"spectrum", R"({ "colour": "accent", "gradient": "violet", "direction": "horizontal" })", 2, Backing::Gradient},
                              {L"waveform", R"({ "colour": "#000000" })", 1},
                              {L"scope", R"({ "colour": "white", "gradient": "#1B9E77" })", 1, Backing::Tint},
                              {L"output", R"({ "colour": "#7CE3B1", "gradient": "#2B50FF" })", 2}};
    Store settings, kept;
    FakeNotices notices;
    FakeShell shell;
    Services services{settings, kept, notices, shell};
    const EveryWidget every(services);
    bool good = true;
    for (const float scale : kScales) {
        constexpr float kAround = 24, kLine = 464;
        const ui::Size sheet{kAround + std::size(all) / 2 * (SettingsCard::kWidth + kAround), kAround + 4 * kLine};
        ui::Offscreen out(sheet, scale);
        if (!out.Ok()) return false;
        out.Backdrop();
        int at = 0;
        for (const Language language : {Language::English, Language::Chinese}) {
            const SpeakingIn speaking(language);
            for (const One& one : all) {
                Clock clock;
                ui::Scene scene;
                scene.clock = [&clock] { return clock.time; };
                scene.Resize(sheet, scale);
                ui::Layer& layer = scene.AddLayer();
                WidgetType& type = *every.types.Find(one.type);
                auto& card = layer.SetRoot<SettingsCard>(type, WidgetLook{.background = one.backing}, type.Complete(json::Parse(one.settings).value_or(json::Value::Object())));
                card.SetPage(Page::Color);
                layer.SetOutset(card.GetShadow().Extent());
                layer.SetBounds({kAround + at % 5 * (SettingsCard::kWidth + kAround), kAround + at / 5 * kLine, SettingsCard::kWidth,
                                 std::ceil(layer.Measure({SettingsCard::kWidth, ui::kUnbounded}).h)});
                if (scale == 1 && language == Language::English) std::printf("%ls: %.0f high\n", one.type, layer.Bounds().h);
                const auto spots = All<InkSpot>(card);
                if (one.pressed) ui::Call(spots[11]->onClick);
                if (one.pressed > 1 && spots[13]->Visible()) ui::Call(spots[13]->onClick);
                else if (one.pressed > 1) ui::Call(All<ui::Pressable>(*spots[13]->Parent()).back()->onClick);
                clock.Wait(1, [&scene] { return std::vector{&scene}; });
                out.Draw(scene, {0, 0});
                ++at;
                if (scale != 2 || language != Language::English || !one.pressed) continue;
                // What one step of a strip takes, with all the pictures on the card that change with it.
                constexpr int kSteps = 200;
                const auto strips = All<ColorStrip>(card);
                const auto from = std::chrono::steady_clock::now();
                for (int i = 0; i < kSteps; ++i) {
                    ui::Call(strips[i / 100]->onChange, static_cast<float>(i % 100) / 100);
                    out.Draw(scene, {0, 0});
                }
                std::printf("%ls: a step of a strip takes %.2f ms\n", one.type, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count() / kSteps);
            }
        }
        good &= out.Save(folder + Fmt(L"\\inks-%d.png", static_cast<int>(scale * 96)));
    }
    return good;
}

// presets-<dpi>.png: the line of the presets on settings cards, from none of the user's to as many as there can be, and what
// comes of copying and pasting; the list of the Widgets panel with the presets in it; how round a background can be; and the
// ready-made looks of each type as large as a new widget is.
bool DrawPresets(const std::wstring& folder) {
    Store settings, kept;
    FakeNotices notices;
    FakeShell shell;
    Services services{settings, kept, notices, shell};
    const EveryWidget every(services);
    struct Preset {
        const char* settings = "{}";
        WidgetLook look;
    };
    const std::vector<Preset> waves{{R"({ "style": "filled", "colour": "green", "gradient": "amber" })"},
                                    {R"({ "style": "line", "lineWidth": 5, "colour": "white" })", {.background = Backing::Dark, .corners = 30}},
                                    {R"({ "mirrored": false, "colour": "white" })", {.opacity = 0.5f}}};
    std::vector<Preset> spectra{{R"({ "style": "ring", "colour": "violet" })"}, {R"({ "style": "line", "gradient": "green" })", {.background = Backing::Tint}}, {R"({ "bars": 64 })"}};
    for (int i = 0; i < 9; ++i) spectra.push_back({i % 2 ? R"({ "style": "ring", "gradient": "amber" })" : R"({ "colour": "green" })", {.opacity = 0.2f + 0.08f * i}});
    const std::vector<Preset> media{{}, {R"({ "colour": "amber" })", {.background = Backing::Dark}}, {R"({ "colour": "green" })", {.background = Backing::Cover, .corners = 48}}};
    const std::vector<Preset> outputs{{R"({ "style": "ring", "colour": "green" })"}, {R"({ "gradient": "violet" })", {.background = Backing::Dark}}, {},
                                      {R"({ "colour": "amber" })", {.background = Backing::Light, .corners = 48}}, {R"({ "style": "ring" })", {.opacity = 0.4f}}};
    const auto styles = [&](const wchar_t* id, const std::vector<Preset>& presets) {
        std::vector<WidgetStyle> all;
        for (const Preset& p : presets) all.push_back(StyleOf(*every.types.Find(id), p.look, *json::Parse(p.settings)));
        return all;
    };
    struct State {
        const wchar_t* type;
        std::vector<WidgetStyle> presets;
        Preset now;
        std::wstring copied, pasted;     // what is said of these
        Point pointer{-1, -1};           // from the upper left corner of the card
        bool turned = false;             // the mouse wheel, there
    };
    constexpr Point kPlus{278, 62}, kThird{160, 62};
    const std::vector<State> states{
        {.type = L"waveform", .pointer = kPlus},
        {.type = L"waveform", .now = {R"({ "style": "filled", "colour": "violet" })"}, .pointer = kPlus},
        {.type = L"waveform", .presets = styles(L"waveform", waves), .now = waves[1], .pointer = kPlus},
        {.type = L"spectrum", .presets = styles(L"spectrum", spectra), .now = {R"({ "bars": 72 })"}, .pointer = kPlus},
        {.type = L"spectrum", .presets = styles(L"spectrum", spectra), .now = {R"({ "bars": 72 })"}, .pointer = kThird, .turned = true},
        {.type = L"scope"},
        {.type = L"meter", .now = {R"({ "colour": "green" })"}, .pasted = Tr(Str::NotAWidgetStyle)},
        {.type = L"media", .presets = styles(L"media", media), .now = media[1], .copied = Tr(Str::StyleCopied)},
        {.type = L"output", .presets = styles(L"output", outputs), .copied = Tr(Str::CouldNotCopy)},
        {.type = L"microphone", .presets = styles(L"microphone", {{"{}", {.background = Backing::Dark}}}), .now = {"{}", {.background = Backing::Dark}}},
        {.type = L"countdown", .now = {"{}", {.background = Backing::Outline, .corners = 0}}},
    };
    const auto sound = std::make_shared<audio::Ring>(1.0, 0);

    bool good = true;
    for (const float scale : kScales) {
        constexpr float kAround = 24;
        constexpr float kBelow = 480, kLooks = kBelow + 420;
        const ui::Size sheet{kAround + states.size() * (SettingsCard::kWidth + kAround), kLooks + 4 * (120 + kAround)};
        ui::Offscreen out(sheet, scale);
        if (!out.Ok()) return false;
        out.Backdrop();
        float x = kAround;
        for (const State& state : states) {
            Clock clock;
            ui::Scene scene;
            scene.clock = [&clock] { return clock.time; };
            scene.Resize(sheet, scale);
            ui::Layer& layer = scene.AddLayer();
            WidgetType& type = *every.types.Find(state.type);
            auto& card = layer.SetRoot<SettingsCard>(type, state.now.look, type.Complete(*json::Parse(state.now.settings)));
            card.SetPresets(state.presets);
            layer.SetOutset(card.GetShadow().Extent());
            const Rect at{x, kAround, SettingsCard::kWidth, std::ceil(layer.Measure({SettingsCard::kWidth, ui::kUnbounded}).h)};
            layer.SetBounds(at);
            scene.Layout();
            if (!state.copied.empty()) card.SayOfCopy(state.copied);
            if (!state.pasted.empty()) card.SayOfPaste(state.pasted);
            if (state.pointer.x >= 0) scene.PointerMove({at.x + state.pointer.x, at.y + state.pointer.y});
            if (state.turned) scene.PointerWheel({at.x + state.pointer.x, at.y + state.pointer.y}, -1);
            clock.Wait(1, [&scene] { return std::vector{&scene}; });
            out.Draw(scene, {0, 0});
            x += SettingsCard::kWidth + kAround;
        }

        // The list, with the pointer on a preset of the second type; and at the right, after a notch of the mouse wheel there.
        for (const bool turned : {false, true}) {
            PanelAlone p({{}}, {}, sheet, {turned ? 2280 : kAround, kBelow}, scale, sound, 0);
            Presets presets(p.settings, p.types);
            for (const auto& [id, all] : {std::pair{L"waveform", waves}, {L"spectrum", spectra}, {L"media", media}, {L"output", outputs}})
                for (const Preset& one : all) presets.Keep(StyleOf(*p.types.Find(id), one.look, *json::Parse(one.settings)));
            const Rect r = p.frame->GetLayer()->Bounds();
            const Point plus{r.x + 250, r.y + 82};
            p.scene.PointerMove(plus);
            p.scene.PointerDown(plus);
            p.scene.PointerUp(plus);
            p.Settle(0.3);
            if (ui::Layer* list = p.scene.Popup()) {
                const Point at{list->Bounds().Right() - 40, list->Bounds().y + 60};
                p.scene.PointerMove(at);
                if (turned) p.scene.PointerWheel(at, -1);
            }
            p.Settle(0.5);
            out.Draw(p.scene, {0, 0});
        }

        // As round as it can be, and the least of widgets.
        float y = kBelow;
        x = 700;
        for (const float round : {0.0f, 10.0f, 24.0f, 48.0f}) {
            for (const ui::Size size : {ui::Size{360, 96}, {160, 160}, {80, 32}, {32, 32}}) {
                Clock clock;
                ui::Scene scene;
                scene.clock = [&clock] { return clock.time; };
                scene.Resize(sheet, scale);
                ui::Layer& layer = scene.AddLayer();
                auto& frame = layer.SetRoot<WidgetFrame>();
                frame.Body().SetBackground(Backing::Dark, round);
                auto picture = every.types.Find(L"spectrum")->CreateMiniature();
                picture->Show(every.types.Find(L"spectrum")->Complete(json::Value::Object()), Backing::Dark);
                frame.Body().SetContent(std::move(picture));
                frame.SetSelected(size.w == 160);
                layer.SetOutset(12);
                layer.SetBounds({x, y, size.w, size.h});
                scene.Layout();
                out.Draw(scene, {0, 0});
                x += size.w + kAround;
            }
            x = round < 10 ? 1500.0f : round < 24 ? 700.0f : 1500.0f;
            y = round < 10 ? kBelow : kBelow + 190;
        }

        x = kAround;
        for (const auto& type : every.types.All()) {
            y = kLooks;
            for (const WidgetStyle& look : ReadyMade(*type)) {
                ui::Scene scene;
                scene.Resize(sheet, scale);
                ui::Layer& layer = scene.AddLayer();
                auto& body = layer.SetRoot<WidgetBody>();
                ShowSmall(*type, look.look, type->Complete(look.settings), &body);
                layer.SetBounds({x, y, type->Info().size.w, type->Info().size.h});
                scene.Layout();
                out.Draw(scene, {0, 0});
                y += type->Info().size.h + kAround;
            }
            x += 360 + kAround;
        }
        good &= out.Save(folder + Fmt(L"\\presets-%d.png", static_cast<int>(scale * 96)));
    }
    return DrawPages(folder) && good;
}
