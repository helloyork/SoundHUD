// The widgets on a screen that is made up: windows without Windows, a pointer, a clock, and a type of widget that writes
// down what is done with it. A restart is another Host on a store that has been through the text of the file. The panel
// that lists them is on a scene of its own here, and so is the settings card where it is looked at by itself.
#include <windows.h>

#include <algorithm>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "check.h"
#include "core/json.h"
#include "core/store.h"
#include "every_widget.h"
#include "fake_clipboard.h"
#include "fake_hearing.h"
#include "fake_sessions.h"
#include "panel_bench.h"
#include "ui/panel_frame.h"
#include "ui/scroll.h"
#include "ui_stage.h"
#include "widgets/host.h"
#include "widgets/panel.h"
#include "widgets/preset_line.h"
#include "widgets/presets.h"
#include "widgets/setting_lines.h"
#include "widgets/style.h"
#include "widgets/wave_settings.h"
#include "widgets/waveform.h"

using namespace soundhud;
using namespace soundhud::widgets;
using ui::Point;
using ui::Rect;

namespace {

constexpr Monitor kMain{0, 0, 1920, 1080, 96};
constexpr Monitor kSide{1920, 0, 2560, 1440, 144};

// S Start, V CreateView on the overlay, W in a window, v DestroyView, A Apply, s the end. It checks the order that the
// header promises.
struct DotType : WidgetType {
    struct Dot : Widget {
        Dot(DotType& type, const json::Value& settings, Ground ground) : type(type), settings(settings), ground(ground) { type.running.push_back(this), type.log += 'S'; }
        ~Dot() override {
            CHECK(!viewed);
            std::erase(type.running, this);
            type.log += 's';
        }
        std::unique_ptr<ui::View> CreateView(bool fades) override {
            CHECK(!viewed);
            viewed = true;
            type.log += fades ? 'W' : 'V';
            return std::make_unique<ui::View>();
        }
        void DestroyView() override {
            CHECK(viewed);
            viewed = false;
            type.log += 'v';
        }
        void Apply(const json::Value& now, Ground behind) override { settings = now, ground = behind, type.log += 'A'; }
        bool WantsToFade() const override { return quiet; }
        Status GetStatus() const override { return quiet ? Status{L"安静", L"很久了"} : Status{}; }
        void Become(bool q) {
            quiet = q;
            ui::Call(onChanged);
        }
        DotType& type;
        json::Value settings;
        Ground ground;
        bool viewed = false, quiet = false;
    };

    struct Small : Miniature {
        void Show(const json::Value& settings, Backing) override { colour = settings[L"colour"].AsString(); }
        std::wstring colour;
    };

    explicit DotType(const wchar_t* id = L"dot") : WidgetType({.id = id, .name = Str::Waveform, .glyph = 0xE9D9, .size = {360, 96}, .least = {80, 32}}) {}
    json::Value Complete(const json::Value& settings) const override {
        json::Value all = settings;
        if (all[L"colour"].AsString().empty()) all.Set(L"colour", L"red");
        return all;
    }
    std::vector<std::wstring> NotStyle() const override { return {L"whose"}; }
    std::wstring Summary(const json::Value& settings) const override { return Complete(settings)[L"colour"].AsString(); }
    std::unique_ptr<Widget> Start(const json::Value& settings, Ground behind) override { return std::make_unique<Dot>(*this, settings, behind); }
    std::unique_ptr<Miniature> CreateMiniature() const override { return std::make_unique<Small>(); }
    std::vector<ReadyMade> ReadyMades() const override { return ready; }
    // One line under Color, if it is to have that page, and under Style as many as it says for these settings.
    void AddControls(const CardParts& to, const json::Value& settings, Changed) override {
        for (int i = 0; lines && i < lines(settings); ++i) AddLine(to.style, L"line");
        if (colours) AddLine(to.color, L"line");
    }

    std::vector<ReadyMade> ready;
    std::function<int(const json::Value& settings)> lines;
    bool colours = false;
    std::vector<Dot*> running;
    std::string log;
    std::string Since() { return std::exchange(log, {}); }
};

struct Desktop {
    struct Window : Float {
        explicit Window(Desktop& on) : on(on) {
            scene.clock = [&on] { return on.stage.time; };
            on.windows.push_back(this);
        }
        ~Window() override { std::erase(on.windows, this); }
        ui::Scene& GetScene() override { return scene; }
        void SetBounds(const RECT& pixels, float scale) override {
            bounds = pixels;
            scene.Resize({(pixels.right - pixels.left) / scale, (pixels.bottom - pixels.top) / scale}, scale);
        }
        void SetHiddenFromCapture(bool h) override { secret = h; }
        void Show() override { shown = true; }
        void Hide() override { shown = false; }
        bool Shown() const override { return shown; }
        float Opacity() const { return scene.Layers().empty() ? -1 : scene.Layers()[0]->Opacity().Target(); }
        bool At(LONG x, LONG y, LONG w, LONG h) const {
            return bounds.left == x && bounds.top == y && bounds.right - bounds.left == w && bounds.bottom - bounds.top == h;
        }

        Desktop& on;
        ui::Scene scene;
        RECT bounds{};
        bool shown = false, secret = false;
    };
    struct Watch : FullScreen {
        Watch(Desktop& on, std::function<void()> changed) : on(on), changed(std::move(changed)) { on.watch = this; }
        ~Watch() override { on.watch = nullptr; }
        bool Fills(const Monitor& m) override { return std::ranges::find(on.filled, m) != on.filled.end(); }
        Desktop& on;
        const std::function<void()> changed;
    };

    Store settings, state;
    const std::shared_ptr<FakeClipboard> clipboard = std::make_shared<FakeClipboard>();
    WidgetTypes types;
    DotType& dots;
    Monitors monitors{kMain, kSide};
    std::vector<Monitor> filled;
    std::vector<Window*> windows;
    Watch* watch = nullptr;
    ui::Stage stage{1.0f, {1920, 1080}};  // the overlay's scene
    std::unique_ptr<Host> host;
    int told = 0;

    Desktop() : dots(AddDots()) { Begin(); }
    ~Desktop() { host.reset(); }

    DotType& AddDots() {
        auto type = std::make_unique<DotType>();
        DotType& added = *type;
        types.Add(std::move(type));
        return added;
    }
    void Begin() {
        host = std::make_unique<Host>(settings, state, types, Outside{
            .open = [this]() -> std::unique_ptr<Float> { return std::make_unique<Window>(*this); },
            .monitors = [this] { return monitors; },
            .work = [](const Monitor& m) { return Rect{0, 0, m.Room().w, m.Room().h - 48}; },
            .watch = [this](std::function<void()> changed) -> std::unique_ptr<FullScreen> { return std::make_unique<Watch>(*this, std::move(changed)); },
            .clipboard = clipboard});
        host->onChanged = [this] { ++told; };
        host->Start();
    }
    // SoundHUD ends and starts again: what is left is what is in the file.
    void Restart() {
        host->Stop();
        CHECK(windows.empty() && dots.running.empty() && !watch);
        host.reset();
        const std::string file = json::Dump(state.Root()[L"widgets"]);
        state.Section(L"widgets") = *json::Parse(file);
        Begin();
    }

    void Come(const Monitor& on = kMain) {
        stage.scene.Resize({on.Room().w, on.Room().h}, on.Scale());
        host->Come(stage.scene, {on.width, on.height, on.dpi}, {on.x, on.y});
        Run();
    }
    void Go() {
        host->Go();
        // What the overlay does with everything that is on it.
        while (!stage.scene.Layers().empty()) stage.scene.RemoveLayer(*stage.scene.Layers().back());
        Run();
    }
    // The time goes on for every scene.
    void Run(double seconds = 0.6) {
        for (const double end = stage.time + seconds; stage.time < end;) {
            stage.Run(0.01);
            for (Window* w : std::vector(windows)) {
                if (w->scene.NextTimer() == 0) w->scene.RunTimers();
                w->scene.Layout();
            }
        }
    }

    template <class T>
    std::vector<T*> On() const {
        std::vector<T*> all;
        for (const auto& layer : stage.scene.Layers())
            if (auto* t = dynamic_cast<T*>(&layer->Root())) all.push_back(t);
        return all;
    }
    Rect FrameBounds(size_t index = 0) const { return On<WidgetFrame>().at(index)->GetLayer()->Bounds(); }
    SettingsCard* Card() const {
        const auto cards = On<SettingsCard>();
        CHECK(cards.size() <= 1);
        return cards.empty() ? nullptr : cards[0];
    }
    void Press(Point at) {
        stage.time += 1;  // no double click with whatever was before
        stage.scene.PointerMove(at);
        stage.scene.PointerDown(at);
    }
    void DragTo(Point from, Point to) {
        for (int i = 1; i <= 40; ++i) {
            stage.time += 0.02;
            stage.scene.PointerMove({from.x + (to.x - from.x) * i / 40, from.y + (to.y - from.y) * i / 40});
        }
    }
    void Drag(Point from, Point to) {
        Press(from);
        DragTo(from, to);
        stage.scene.PointerUp(to);
        Run();
    }
    void Click(Point at) {
        Press(at);
        stage.scene.PointerUp(at);
        Run();
    }
};

// The panel as the overlay shows it, with what it has on the title bar.
struct PanelOnItsOwn {
    PanelWorld world;
    const std::unique_ptr<Panel> panel;
    ui::Stage stage;
    ui::Layer* layer = nullptr;

    explicit PanelOnItsOwn(Host& host) : panel(MakeWidgetsPanel(world.services, host)), stage(1, {600, 600}) {
        layer = &stage.scene.AddLayer();
        auto& frame = layer->SetRoot<ui::PanelFrame>(Tr(panel->Info().title));
        frame.SetContent(panel->CreateView());
        frame.SetBar(panel->CreateBar());
        panel->Refresh();
        layer->SetBounds({0, 0, panel->Info().size.w, panel->Info().size.h});
        stage.scene.Layout();
    }
    ~PanelOnItsOwn() { Away(); }
    void Away() {
        if (!layer) return;
        panel->DestroyView();
        stage.scene.RemoveLayer(*layer);
        layer = nullptr;
    }

    // All that can be seen of a kind; with a tip, those that have it.
    template <class T>
    static void Collect(ui::View& in, const wchar_t* tip, std::vector<T*>* all) {
        if (!in.Visible()) return;
        if (T* t = dynamic_cast<T*>(&in); t && (!tip || in.Tip() == tip)) all->push_back(t);
        for (const auto& c : in.Children()) Collect(*c, tip, all);
    }
    template <class T>
    std::vector<T*> All(const wchar_t* tip = nullptr) const {
        std::vector<T*> all;
        Collect(layer->Root(), tip, &all);
        return all;
    }
    std::vector<ui::Tile*> Tiles() const { return All<ui::Tile>(); }
    ui::View& Plus() const { return *All<ui::Pressable>(Tr(Str::AddWidget).c_str()).at(0); }
    bool Says(const wchar_t* text) const {
        return std::ranges::any_of(All<ui::Label>(), [&](const ui::Label* l) { return l->Text() == text; });
    }
    // The n-th type in the list that comes up.
    void Add(int n = 0) {
        Click(Plus());
        const Rect list = stage.scene.Layers().back()->Bounds();
        CHECK(list.y >= Plus().WindowBounds().Bottom());
        stage.Click({list.x + 40, list.y + 5 + 34 * (n + 0.5f)});
        stage.scene.Layout();
    }
    void Click(const ui::View& v, Point off = {0, 0}) {
        stage.Run(1);
        const Point middle = v.WindowBounds().Center();
        stage.Click({middle.x + off.x, middle.y + off.y});
        stage.scene.Layout();
    }
};

}  // namespace

TEST(WidgetHostWithNoWidgetHasNothing) {
    Desktop d;
    CHECK(d.host->Empty() && d.host->Shown() && d.host->Entries().empty());
    CHECK(d.windows.empty() && !d.watch && d.dots.log.empty());
    d.Come();
    CHECK(d.stage.scene.Layers().empty() && !d.host->Dismiss());
    d.Go();
}

TEST(WidgetHostANewOneIsOnTheOverlayWithItsCardAndThenInAWindow) {
    Desktop d;
    d.Come();
    d.host->Add(d.dots);
    d.Run();
    CHECK(d.dots.Since() == "SV");
    const auto entries = d.host->Entries();
    CHECK(entries.size() == 1 && entries[0].here && entries[0].selected && entries[0].summary == L"red");
    CHECK(d.FrameBounds() == (Rect{780, 924, 360, 96}));
    CHECK(d.Card() && Intersect(d.Card()->GetLayer()->Bounds(), d.FrameBounds()).Empty());
    CHECK(d.windows.size() == 1 && !d.windows[0]->shown);

    d.Go();
    CHECK(d.dots.Since() == "vW");
    CHECK(d.windows[0]->shown && d.windows[0]->At(780, 924, 360, 96) && d.windows[0]->Opacity() == 1);
    CHECK(!d.host->Entries()[0].here && !d.host->Entries()[0].selected);
    // Standing still, it has nothing to wait for.
    CHECK(d.windows[0]->scene.NextTimer() < 0);
}

// Nobody is to see it gone for a moment: the window goes after the overlay has come, and is there before it fades.
TEST(WidgetHostChangesPlacesWithoutAGap) {
    Desktop d;
    d.host->Add(d.dots);
    d.Run();
    auto& window = *d.windows.at(0);
    CHECK(window.shown);
    d.host->Come(d.stage.scene, {1920, 1080, 96}, {0, 0});
    CHECK(d.On<WidgetFrame>().size() == 1 && window.shown && window.scene.Layers().size() == 1);
    d.Run(0.1);
    CHECK(!window.shown && window.scene.Layers().empty());
    d.host->Go();
    CHECK(window.shown && window.scene.Layers().size() == 1);
    d.stage.scene.RemoveLayer(*d.stage.scene.Layers().back());

    // There and back before the window had gone.
    d.host->Come(d.stage.scene, {1920, 1080, 96}, {0, 0});
    d.host->Go();
    d.Run();
    CHECK(window.shown && window.scene.Layers().size() == 1 && window.Opacity() == 1);
    CHECK(d.dots.running.size() == 1 && d.dots.Since() == "SWvVvWvVvW");
}

TEST(WidgetHostADragMovesItAndTheWindowIsThere) {
    Desktop d;
    d.Come();
    d.host->Add(d.dots);
    d.Run();
    d.Press({960, 970});
    CHECK(!d.Card());  // it would be in the way
    d.DragTo({960, 970}, {500, 400});
    d.stage.scene.PointerUp({500, 400});
    d.Run();
    CHECK(d.FrameBounds() == (Rect{320, 354, 360, 96}));
    CHECK(d.Card() && d.host->Entries()[0].selected);
    d.Go();
    CHECK(d.windows[0]->At(320, 354, 360, 96));

    d.Restart();
    CHECK(d.windows.size() == 1 && d.windows[0]->shown && d.windows[0]->At(320, 354, 360, 96));
}

// Right up to the edges, which panels are kept away from; and the middle holds it.
TEST(WidgetHostADragEndsAtTheEdgeOrInTheMiddle) {
    Desktop d;
    d.Come();
    d.host->Add(d.dots);
    d.Run();
    d.Drag({960, 970}, {100, 1070});
    CHECK(d.FrameBounds() == (Rect{0, 984, 360, 96}));
    d.Drag({180, 1030}, {963, 543});
    CHECK(d.FrameBounds().Center() == (Point{960, 540}));
    d.Go();
}

TEST(WidgetHostAnEdgeResizesItDownToTheLeast) {
    Desktop d;
    d.Come();
    d.host->Add(d.dots);
    d.Run();
    const Rect was = d.FrameBounds();
    d.Drag({was.Right() + 2, was.Center().y}, {was.Right() + 152, was.Center().y});
    CHECK(d.FrameBounds() == (Rect{was.x, was.y, 510, 96}));
    d.Drag({was.x - 2, was.y - 2}, {was.x + 900, was.y + 300});
    CHECK(d.FrameBounds().w == 80 && d.FrameBounds().h == 32 && d.FrameBounds().Right() == was.x + 510);
    d.Go();
    CHECK(d.windows[0]->bounds.right - d.windows[0]->bounds.left == 80);
}

TEST(WidgetHostEscapeBreaksOffADragThenClosesTheCard) {
    Desktop d;
    d.Come();
    d.host->Add(d.dots);
    d.Run();
    const Rect was = d.FrameBounds();
    d.Press(was.Center());
    d.DragTo(was.Center(), {500, 400});
    CHECK(!(d.FrameBounds() == was));
    CHECK(d.host->Dismiss());
    CHECK(d.FrameBounds() == was && d.Card());
    d.DragTo({500, 400}, {600, 500});
    d.stage.scene.PointerUp({600, 500});
    d.Run();
    CHECK(d.FrameBounds() == was);
    CHECK(d.host->Dismiss());
    CHECK(!d.Card() && !d.host->Entries()[0].selected);
    CHECK(!d.host->Dismiss());
    d.Click(was.Center());
    CHECK(d.Card() && d.FrameBounds() == was);
    d.Go();
}

TEST(WidgetHostTheOverlayGoesInTheMiddleOfADrag) {
    Desktop d;
    d.Come();
    d.host->Add(d.dots);
    d.Run();
    const Rect was = d.FrameBounds();
    d.Press(was.Center());
    d.DragTo(was.Center(), {500, 400});
    d.host->Go();
    // It fades for a moment, and the hand is still there.
    d.DragTo({500, 400}, {600, 500});
    d.stage.scene.PointerUp({600, 500});
    d.Press(was.Center());
    d.stage.scene.PointerUp(was.Center());
    CHECK(d.windows[0]->shown && d.windows[0]->At(780, 924, 360, 96));
}

TEST(WidgetHostTheCardChangesIt) {
    Desktop d;
    d.Come();
    d.host->Add(d.dots);
    d.Run();
    json::Value blue = d.dots.Complete(json::Value::Object());
    blue.Set(L"colour", L"blue");
    d.dots.Since();
    d.Card()->onChange({.opacity = 0.5f, .background = Backing::Dark, .hideFromCapture = true}, blue, true);
    CHECK(d.dots.Since() == "A" && d.dots.running[0]->ground == Ground::Dark);
    CHECK(d.dots.running[0]->settings[L"colour"].AsString() == L"blue" && d.host->Entries()[0].summary == L"blue");
    d.Go();
    CHECK(d.windows[0]->Opacity() == 0.5f && d.windows[0]->secret);

    d.Restart();
    CHECK(d.windows[0]->Opacity() == 0.5f && d.windows[0]->secret && d.host->Entries()[0].summary == L"blue");

    // And back, with the same card.
    d.Come();
    d.Click(d.FrameBounds().Center());
    d.Card()->onChange({}, blue, true);
    d.Go();
    CHECK(d.windows[0]->Opacity() == 1 && !d.windows[0]->secret);
}

TEST(WidgetHostOneCardForWhicheverIsSelected) {
    Desktop d;
    d.Come();
    d.host->Add(d.dots);
    d.host->Add(d.dots);
    d.Run();
    CHECK(d.host->Entries().size() == 2 && d.host->Entries()[1].selected && d.Card());
    CHECK(Intersect(d.FrameBounds(0), d.FrameBounds(1)).Empty());
    d.host->Select(d.host->Entries()[0].id);
    d.Run();
    CHECK(d.host->Entries()[0].selected && !d.host->Entries()[1].selected && d.Card());
    d.Card()->onClose();
    d.Run();
    CHECK(!d.Card());

    d.host->Select(d.host->Entries()[0].id);
    d.Card()->onRemove();
    d.Run();
    CHECK(d.host->Entries().size() == 1 && !d.Card() && d.On<WidgetFrame>().size() == 1 && d.dots.running.size() == 1);
    d.Go();
    CHECK(d.windows.size() == 1);
    d.Restart();
    CHECK(d.windows.size() == 1);
}

TEST(WidgetHostHiddenMeansNothingIsLeft) {
    Desktop d;
    d.host->Add(d.dots);
    d.host->Add(d.dots);
    d.Run();
    CHECK(d.windows.size() == 2 && d.dots.running.size() == 2);
    d.told = 0;
    d.host->SetShown(false);
    CHECK(d.windows.empty() && d.dots.running.empty() && !d.watch && d.told == 1);
    CHECK(d.host->Entries().size() == 2 && !d.host->Empty());

    // Also the next time, until they are shown again.
    d.Restart();
    CHECK(!d.host->Shown() && d.windows.empty() && d.dots.running.empty());
    d.host->SetShown(true);
    CHECK(d.windows.size() == 2 && d.windows[0]->shown && d.windows[1]->shown);
    CHECK(d.windows[0]->Opacity() == 1);  // at once
    d.Restart();
    CHECK(d.windows.size() == 2);
}

TEST(WidgetHostStopsWhileTheScreenIsLocked) {
    Desktop d;
    d.host->Add(d.dots);
    d.host->Add(d.dots);
    d.Run();
    const auto shows = d.host->Entries().size();
    d.host->SetSeen(false);
    CHECK(d.windows.empty() && d.dots.running.empty() && !d.watch);
    CHECK(d.host->Shown() && d.host->Entries().size() == shows);  // what the user chose is as it was
    d.host->SetSeen(false);
    d.host->SetSeen(true);
    CHECK(d.windows.size() == 2 && d.dots.running.size() == 2 && d.windows[0]->shown);

    // Locked from before it started; and the user had hidden them.
    d.host->Stop();
    d.host->SetSeen(false);
    d.host->Start();
    CHECK(d.dots.running.empty());
    d.host->SetShown(false);
    d.host->SetSeen(true);
    CHECK(d.dots.running.empty() && !d.host->Shown());
}

// Windows shows its sign for the microphone as long as somebody records it, and behind the lock screen nobody would look.
TEST(WidgetHostNobodyHearsTheMicrophoneWhileTheScreenIsLocked) {
    Desktop d;
    FakeHearing room([&d] { return static_cast<audio::Ticks>(d.stage.time * audio::kSecond); });
    d.host.reset();
    d.types.Add(MakeWaveform(std::make_shared<FakeSessions>(), room.Get()));
    d.state.Section(L"widgets") = *json::Parse(R"({ "all": [ { "id": 1, "type": "waveform", "settings": { "microphone": true } } ] })");
    d.Begin();
    CHECK(room.ears == 1);
    d.host->SetSeen(false);
    CHECK(room.ears == 0);
    d.host->SetSeen(true);
    CHECK(room.ears == 1);
}

TEST(WidgetHostHidingOnTheOverlay) {
    Desktop d;
    d.Come();
    d.host->Add(d.dots);
    d.Run();
    d.host->SetShown(false);
    CHECK(!d.Card() && d.On<WidgetFrame>().empty() && d.dots.running.empty() && !d.host->Entries()[0].selected);
    d.host->Select(d.host->Entries()[0].id);  // there is nothing to put a card beside
    CHECK(!d.Card());
    d.host->SetShown(true);
    CHECK(d.On<WidgetFrame>().size() == 1 && !d.Card());
    // A new one is there to be seen.
    d.host->SetShown(false);
    d.host->Add(d.dots);
    CHECK(d.host->Shown() && d.On<WidgetFrame>().size() == 2 && d.Card());
    d.Go();
}

TEST(WidgetHostFadesAwayInSilenceButNotOnTheOverlay) {
    Desktop d;
    d.host->Add(d.dots);
    d.Run();
    auto& window = *d.windows[0];
    d.dots.running[0]->Become(true);
    CHECK(window.shown && window.Opacity() == 0);
    d.Run(0.3);
    CHECK(window.shown);
    d.Run(0.3);
    CHECK(!window.shown && window.scene.NextTimer() < 0 && d.dots.running.size() == 1);
    d.dots.running[0]->Become(false);
    CHECK(window.shown && window.Opacity() == 1);
    // Sound that comes back while it fades.
    d.dots.running[0]->Become(true);
    d.Run(0.2);
    d.dots.running[0]->Become(false);
    d.Run();
    CHECK(window.shown && window.Opacity() == 1);

    d.Come();
    d.dots.running[0]->Become(true);
    d.Run();
    CHECK(d.On<WidgetFrame>().size() == 1 && d.On<WidgetFrame>()[0]->GetLayer()->Opacity().Target() == 1);
    d.Go();
    CHECK(!window.shown);
    d.dots.running[0]->Become(false);
    CHECK(window.shown && window.Opacity() == 1);
}

TEST(WidgetHostStopsBehindAFullScreenProgramIfItIsMeantTo) {
    Desktop d;
    d.Come();
    d.host->Add(d.dots);
    d.host->Add(d.dots);
    d.Run();
    CHECK(!d.watch);
    const json::Value red = d.dots.Complete(json::Value::Object());
    d.Card()->onChange({.hideOverFullScreen = true}, red, true);
    CHECK(d.watch);
    d.Go();
    CHECK(d.windows.size() == 2);

    d.filled = {kMain};
    d.watch->changed();
    CHECK(d.windows.size() == 1 && d.dots.running.size() == 1);
    // On the overlay it is there all the same: somebody may want to change just this.
    d.Come();
    CHECK(d.On<WidgetFrame>().size() == 2);
    d.Go();
    CHECK(d.windows.size() == 1);
    d.filled = {kSide};
    d.watch->changed();
    CHECK(d.windows.size() == 2 && d.windows[0]->shown && d.windows[1]->shown);

    d.host->SetShown(false);
    CHECK(!d.watch);
    d.host->SetShown(true);
    CHECK(d.watch);
    d.host->Remove(d.host->Entries()[1].id);
    CHECK(!d.watch);
}

TEST(WidgetHostOnlyThoseOnItsMonitorAreOnTheOverlay) {
    Desktop d;
    d.Come(kSide);
    d.host->Add(d.dots);
    d.Run();
    const Rect there = d.FrameBounds();
    d.Go();
    auto& window = *d.windows[0];
    CHECK(window.bounds.left == 1920 + std::lround(there.x * 1.5f) && window.bounds.right - window.bounds.left == 540);

    d.Come(kMain);
    CHECK(d.On<WidgetFrame>().empty() && window.shown && !d.host->Entries()[0].here);
    d.host->Select(d.host->Entries()[0].id);
    CHECK(!d.Card());
    d.host->BringHere(d.host->Entries()[0].id);
    d.Run();
    CHECK(d.On<WidgetFrame>().size() == 1 && d.Card() && d.host->Entries()[0].here && !window.shown);
    CHECK(kMain.Room().Contains(d.FrameBounds()));

    // The overlay goes to the other monitor by itself when this one is unplugged.
    d.host->Move({2560, 1440, 144}, {1920, 0});
    d.Run();
    CHECK(d.On<WidgetFrame>().empty() && !d.Card() && window.shown);
    d.Go();
}

TEST(WidgetHostMonitorsComeAndGo) {
    Desktop d;
    d.Come(kSide);
    d.host->Add(d.dots);
    d.Run();
    d.Go();
    const RECT there = d.windows[0]->bounds;
    d.monitors = {kMain};
    d.windows[0]->onMonitorsChanged();
    const RECT& now = d.windows[0]->bounds;
    CHECK(now.left >= 0 && now.right <= 1920 && now.top >= 0 && now.bottom <= 1080 && now.right - now.left == 360);
    d.monitors = {kMain, kSide};
    d.windows[0]->onMonitorsChanged();
    CHECK(EqualRect(&d.windows[0]->bounds, &there));
    // None for a moment, as when a graphics driver is replaced.
    d.monitors = {};
    d.windows[0]->onMonitorsChanged();
    CHECK(d.windows.empty());
    d.host->Add(d.dots);
    d.monitors = {kMain, kSide};
    d.host->SetShown(false);
    d.host->SetShown(true);
    CHECK(d.windows.size() == 1 && EqualRect(&d.windows[0]->bounds, &there));
}

TEST(WidgetHostLeavesATypeItDoesNotKnowInTheFile) {
    Desktop d;
    d.host->Stop();
    d.host.reset();
    d.state.Section(L"widgets") = *json::Parse(R"({ "all": [ { "id": 4, "type": "comet", "settings": { "tail": 3 } } ] })");
    d.Begin();
    CHECK(d.host->Empty() && d.windows.empty());
    d.host->Add(d.dots);
    d.Restart();
    CHECK(d.host->Entries().size() == 1);
    CHECK(json::Dump(d.state.Root()[L"widgets"]).find("comet") != std::string::npos);
}

TEST(WidgetCardGoesBesideItsWidget) {
    const Rect room{76, 12, 1832, 1056};
    const ui::Size card{324, 600};
    CHECK(PlaceBeside(card, {300, 400, 360, 96}, room) == (Rect{672, 148, 324, 600}));
    CHECK(PlaceBeside(card, {1500, 400, 360, 96}, room) == (Rect{1164, 148, 324, 600}));
    CHECK(PlaceBeside(card, {780, 972, 360, 96}, room) == (Rect{1152, 468, 324, 600}));
    // From one side to the other: above it, or below.
    CHECK(PlaceBeside(card, {0, 900, 1920, 96}, room) == (Rect{798, 288, 324, 600}));
    CHECK(PlaceBeside(card, {0, 100, 1920, 96}, room) == (Rect{798, 208, 324, 600}));
    // Nowhere: inside the room all the same.
    CHECK(room.Contains(PlaceBeside(card, {0, 0, 1920, 1080}, room)));
}

TEST(WidgetAFullScreenProgramFillsTheMonitor) {
    const RECT monitor{1920, 0, 3840, 1080};
    CHECK(IsFullScreen(monitor, monitor, WS_POPUP, false));
    CHECK(IsFullScreen({1919, -1, 3841, 1081}, monitor, WS_POPUP, false));
    CHECK(!IsFullScreen({1920, 0, 3840, 1040}, monitor, WS_POPUP, false));
    CHECK(!IsFullScreen({0, 0, 1920, 1080}, monitor, WS_POPUP, false));
    // Maximised, with a taskbar that hides itself.
    CHECK(!IsFullScreen({1912, -8, 3848, 1088}, monitor, WS_OVERLAPPEDWINDOW | WS_MAXIMIZE, true));
    // A browser keeps the maximised state when it goes to full screen, and takes its frame off.
    CHECK(IsFullScreen(monitor, monitor, WS_POPUP | WS_MAXIMIZE, true));
}

TEST(WidgetsPanelAddsSelectsAndHides) {
    Desktop d;
    d.Come();
    PanelOnItsOwn p(*d.host);
    // With none there is the place for the first one, and nothing else.
    CHECK(p.Tiles().empty() && p.All<ui::Toggle>().empty() && p.All<ui::Label>().size() == 1);
    p.Add();
    CHECK(d.host->Entries().size() == 1 && p.Tiles().size() == 1 && p.Says(L"red") && p.All<DotType::Small>()[0]->colour == L"red");
    CHECK(p.Tiles()[0]->GetMark() == ui::Tile::Mark::Selected && d.Card() && p.All<ui::Toggle>()[0]->On());
    CHECK(p.Plus().WindowBounds().x > p.Tiles()[0]->WindowBounds().Right());  // it stays the last

    // A click selects it, or takes that back.
    p.Click(*p.Tiles()[0]);
    CHECK(p.Tiles()[0]->GetMark() == ui::Tile::Mark::None && !d.Card());
    p.Click(*p.Tiles()[0]);
    CHECK(p.Tiles()[0]->GetMark() == ui::Tile::Mark::Selected && d.Card());

    // It looks like what it stands for, also while a slider of the card is being dragged.
    json::Value blue = d.dots.Complete(json::Value::Object());
    blue.Set(L"colour", L"blue");
    d.Card()->onChange({}, blue, false);
    CHECK(p.Says(L"blue") && p.All<DotType::Small>()[0]->colour == L"blue");

    p.Click(*p.All<ui::Toggle>(L"显示挂件")[0]);
    CHECK(!d.host->Shown() && !p.Tiles()[0]->onClick && !p.Tiles()[0]->Enabled() && !p.All<ui::Toggle>()[0]->On());
    // From the wheel, while the panel is looked at.
    d.host->SetShown(true);
    CHECK(p.All<ui::Toggle>()[0]->On() && p.Tiles()[0]->onClick && p.Tiles()[0]->Enabled());
    // A new one shows them all.
    p.Click(*p.All<ui::Toggle>()[0]);
    p.Add();
    CHECK(d.host->Shown() && p.Tiles().size() == 2 && p.Tiles()[1]->GetMark() == ui::Tile::Mark::Selected);

    // Both go by way of their cards.
    d.Card()->onRemove();
    CHECK(p.Tiles().size() == 1 && !d.Card());
    p.Click(*p.Tiles()[0]);
    d.Card()->onRemove();
    CHECK(d.host->Empty() && p.Tiles().empty() && p.All<ui::Toggle>().empty());
    p.Away();
    d.Go();
    d.host->Add(d.dots);  // nobody is told
}

TEST(WidgetsPanelBringsOneFromAnotherMonitor) {
    Desktop d;
    d.Come(kSide);
    d.host->Add(d.dots);
    d.Go();
    d.Come(kMain);
    PanelOnItsOwn p(*d.host);
    const auto bring = [&] { return p.All<ui::IconButton>(L"移到此显示器"); };
    CHECK(bring().size() == 1 && !p.Tiles()[0]->onClick);
    p.Click(*p.Tiles()[0], {0, -20});  // there is nothing here that could be set up
    CHECK(!d.Card() && !d.host->Entries()[0].here);
    // Hidden, it cannot be brought.
    d.host->SetShown(false);
    CHECK(bring().empty());
    d.host->SetShown(true);
    p.Click(*bring().at(0));
    CHECK(d.host->Entries()[0].here && d.Card() && bring().empty() && p.Tiles()[0]->onClick);
    // The overlay is put away. The panel fades as it was.
    d.Go();
    CHECK(bring().empty());
}

// ---------------------------------------------------------------- the settings card by itself

namespace {

constexpr Page kEveryPage[] = {Page::Style, Page::Color, Page::Background, Page::Behavior};

// As high as it wants to be, with all the presets there can be.
struct CardAlone {
    ui::Stage stage;
    ui::Layer& layer;
    SettingsCard& card;

    explicit CardAlone(WidgetType& type, float scale = 1, const WidgetLook& look = {}, const json::Value& settings = json::Value::Object())
        : stage(scale, {800, 800}), layer(stage.scene.AddLayer()), card(layer.SetRoot<SettingsCard>(type, look, type.Complete(settings))) {
        card.SetPresets(std::vector<WidgetStyle>(Presets::kMost, card.Style()));
        layer.SetBounds({0, 0, SettingsCard::kWidth, Height()});
        stage.scene.Layout();
    }
    float Height() const { return layer.Measure({SettingsCard::kWidth, ui::kUnbounded}).h; }
    template <class T>
    std::vector<T*> All() const {
        std::vector<T*> all;
        PanelOnItsOwn::Collect<T>(card, nullptr, &all);
        return all;
    }
    // That of the page: the presets scroll to the side.
    ui::ScrollView& Scroll() const {
        const auto all = All<ui::ScrollView>();
        CHECK(all.size() == 1);
        return *all.at(0);
    }
    // On the page: those of the presets are above it.
    std::vector<ui::Tile*> Tiles() const {
        std::vector<ui::Tile*> all;
        PanelOnItsOwn::Collect<ui::Tile>(Scroll(), nullptr, &all);
        return all;
    }
    void Click(const ui::View& v) {
        stage.Run(1);
        stage.Click(v.WindowBounds().Center());
        stage.scene.Layout();
    }
};

// The names of the pages, in a line.
void ClickPage(ui::Stage& stage, SettingsCard& card, Page page) {
    std::vector<ui::Segmented*> names;
    PanelOnItsOwn::Collect<ui::Segmented>(card, nullptr, &names);
    int at = 0, count = 0;
    for (const Page one : kEveryPage) {
        if (one == page) at = count;
        count += card.HasPage(one);
    }
    const Rect r = names.at(0)->WindowBounds();
    stage.time += 1;
    stage.Click({r.x + r.w * (at + 0.5f) / count, r.Center().y});
    stage.scene.Layout();
}

}  // namespace

// The smallest screen has 768 lines, 48 of them under the taskbar, and the card keeps 12 from everything.
TEST(WidgetCardFitsASmallScreen) {
    PanelWorld world;
    const EveryWidget every(world.services);
    EightStyles eight;
    std::vector<WidgetType*> types{&eight};
    for (const auto& type : every.types.All()) types.push_back(type.get());
    for (const Language language : {Language::English, Language::Chinese}) {
        const SpeakingIn speaking(language);
        for (WidgetType* type : types) {
            for (const float scale : {1.0f, 1.5f, 2.0f}) {
                CardAlone c(*type, scale, {.background = Backing::Dark});
                const float height = c.Height();
                CHECK(height <= 768 - 48 - 2 * 12);
                if (height > 768 - 48 - 2 * 12) std::printf("  %ls: %.0f\n", type->Info().id.c_str(), height);
                for (const Page page : kEveryPage) {
                    if (!c.card.HasPage(page)) continue;
                    c.card.SetPage(page);
                    c.stage.scene.Layout();
                    // The host does not place it again for another page, and nothing on it has to be scrolled to.
                    CHECK(c.Height() == height && c.Scroll().MaxOffset() == 0);
                    int lines = 0;
                    for (const auto& line : c.Scroll().Content().Children()) {
                        std::vector<ui::Tile*> tiles;
                        PanelOnItsOwn::Collect<ui::Tile>(*line, nullptr, &tiles);
                        lines += line->Visible() && tiles.empty();
                    }
                    CHECK(lines >= 1 && lines <= 5);
                }
            }
        }
    }
    // With less room the page scrolls, and what is above and below it stays.
    CardAlone c(eight);
    c.layer.SetBounds({0, 0, SettingsCard::kWidth, 300});
    c.stage.scene.Layout();
    const Rect page = c.Scroll().WindowBounds();
    CHECK(c.Scroll().MaxOffset() > 0 && page.h > 100);
    const auto words = c.All<WordButton>();
    CHECK(words.size() == 3 && c.All<ui::Segmented>().at(0)->WindowBounds().Bottom() <= page.y);
    for (const WordButton* w : words) CHECK(w->WindowBounds().y >= page.Bottom() && w->WindowBounds().Bottom() <= 300);
}

TEST(WidgetCardHasThePagesThatHaveSomethingOnThem) {
    PanelWorld world;
    const EveryWidget every(world.services);
    const auto pages = [](WidgetType& type) {
        CardAlone c(type);
        std::string all;
        for (const Page page : kEveryPage) all += c.card.HasPage(page) ? "SCBH"[static_cast<int>(page)] : '.';
        // It opens with the first of them.
        CHECK(static_cast<size_t>(c.card.GetPage()) == all.find_first_not_of('.'));
        return all;
    };
    for (const wchar_t* id : {L"waveform", L"spectrum", L"scope", L"output"}) CHECK(pages(*every.types.Find(id)) == "SCBH");
    for (const wchar_t* id : {L"meter", L"media"}) CHECK(pages(*every.types.Find(id)) == ".CBH");
    for (const wchar_t* id : {L"countdown", L"microphone"}) CHECK(pages(*every.types.Find(id)) == "..BH");

    // How opaque it is goes with the colours, or where there are none with the background.
    const auto sliders = [&](const wchar_t* id, Page page) {
        CardAlone c(*every.types.Find(id));
        c.card.SetPage(page);
        return c.All<ui::Slider>().size();
    };
    CHECK(sliders(L"meter", Page::Color) == 1 && sliders(L"meter", Page::Background) == 1);
    CHECK(sliders(L"microphone", Page::Background) == 2);

    // Nobody has a single page. There would be no line of names then.
    ui::Stage stage;
    auto& alone = stage.Add({0, 0, 300, 200}).SetRoot<Pages>();
    CHECK(!alone.Children()[0]->Visible());
    AddLine(alone.On(Page::Color), L"line");
    alone.Fill();
    stage.scene.Layout();
    CHECK(alone.Shown() == Page::Color && !alone.Children()[0]->Visible() && alone.On(Page::Color).WindowBounds().y == 0);
    AddLine(alone.On(Page::Behavior), L"line");
    alone.Fill();
    CHECK(alone.Shown() == Page::Color && alone.Children()[0]->Visible());
}

// The tiles of the styles stand four in a row, all of the same width.
TEST(WidgetCardHasFourStylesInARow) {
    EightStyles eight;
    CardAlone c(eight);
    const auto tiles = c.Tiles();
    CHECK(tiles.size() == 8);
    for (size_t i = 0; i < tiles.size(); ++i) {
        const Rect r = tiles[i]->WindowBounds(), first = tiles[0]->WindowBounds();
        CHECK(r.w == 66 && r.y == first.y + (i / 4) * (first.h + 8) && r.x == 16 + (i % 4) * 74);
    }
    c.Click(*tiles[6]);
    CHECK(tiles[6]->GetMark() == ui::Tile::Mark::Selected && tiles[0]->GetMark() == ui::Tile::Mark::None);
}

// What every widget has on its card, whatever its type.
TEST(WidgetCardChangesTheLook) {
    DotType type;
    CardAlone c(type);
    WidgetLook look;
    bool done = false;
    int removed = 0, closed = 0;
    c.card.onChange = [&](const WidgetLook& now, const json::Value&, bool complete) { look = now, done = complete; };
    c.card.onRemove = [&] { ++removed; };
    c.card.onClose = [&] { ++closed; };

    const auto labels = c.All<ui::Label>();
    CHECK(labels.at(0)->Text() == Tr(Str::Waveform));
    ui::Slider& opacity = *c.All<ui::Slider>().at(1);  // the first one is for the corners
    CHECK(opacity.Tip() == L"100%");
    ui::Call(opacity.onChange, 0.0f);
    CHECK(ui::Near(look.opacity, 0.1f) && !done && opacity.Tip() == L"10%");  // never out of sight altogether
    ui::Call(opacity.onCommit, 0.5f);
    CHECK(ui::Near(look.opacity, 0.55f) && done && opacity.Tip() == L"55%");
    const auto backgrounds = c.Tiles();
    CHECK(backgrounds.size() == 7);
    c.Click(*backgrounds.at(2));
    CHECK(look.background == Backing::Light && done && !look.hideOverFullScreen && !look.hideFromCapture);

    ClickPage(c.stage, c.card, Page::Behavior);
    CHECK(c.card.GetPage() == Page::Behavior);
    const auto hiding = c.All<ui::Toggle>();
    CHECK(hiding.size() == 2);
    c.Click(*hiding[0]);
    CHECK(look.background == Backing::Light && look.hideOverFullScreen && !look.hideFromCapture);
    c.Click(*hiding[1]);
    CHECK(look.background == Backing::Light && look.hideOverFullScreen && look.hideFromCapture && ui::Near(look.opacity, 0.55f));
    CHECK(hiding[1]->Parent()->Tip() == L"叠层打开时不生效");

    std::vector<ui::IconButton*> close;
    PanelOnItsOwn::Collect<ui::IconButton>(c.card, L"关闭", &close);
    c.Click(*close.at(0));
    CHECK(closed == 1 && removed == 0);
    // The last thing on it. Its words end where the controls above end.
    const auto words = c.All<WordButton>();
    CHECK(words.size() == 3 && words[0]->Words() == L"复制样式" && words[1]->Words() == L"粘贴样式" && words[2]->Words() == L"删除");
    CHECK(words[0]->WindowBounds().x + WordButton::kPadding == 16 && words[2]->WindowBounds().Right() - WordButton::kPadding == SettingsCard::kWidth - 16);
    c.Click(*words[2]);
    CHECK(removed == 1);
}

// Why nothing can be shown, beside a long name of an app: whole, or its tip has what was cut short.
TEST(WidgetCardSaysWhyNothingCanBeShown) {
    const auto type = MakeWaveform(std::make_shared<FakeSessions>(), {});
    for (const Language language : {Language::English, Language::Chinese}) {
        const SpeakingIn speaking(language);
        json::Value settings = json::Value::Object();
        settings.Set(L"program", L"c:\\game.exe");
        settings.Set(L"programName", L"A Game with a Very Long Name: Ultimate Deluxe Edition of the Year");
        CardAlone c(*type, 1, {}, settings);
        const auto all = c.All<ui::Label>();
        const ui::Label& name = *all.at(0);
        const Rect alone = name.WindowBounds();
        const ui::View& source = *c.All<ui::DropDown>().at(0);
        const auto says = [&](const Widget::Status& status) -> const ui::Label& {
            c.card.SetStatus(status);
            c.stage.scene.Layout();
            const auto now = c.All<ui::Label>();
            CHECK(now.at(1)->Text() == status.text);
            // Under the name, on the title bar, and nothing lies over anything else.
            const Rect words = now[1]->WindowBounds(), list = source.WindowBounds();
            CHECK(words.y >= name.WindowBounds().Bottom() && words.Bottom() <= 40 && words.x == name.WindowBounds().x);
            CHECK(words.Right() <= list.x && name.WindowBounds().Right() <= list.x && list.w >= 80 && list.Right() < SettingsCard::kWidth - 34);
            CHECK(!name.Trimmed());
            return *now[1];
        };
        for (const Str reason : {Str::WaitingForPlayback, Str::CouldNotGetAudio, Str::NoOutputDevices, Str::NoMicrophonePermission, Str::DeviceInExclusiveUse,
                                 Str::MicrophoneInExclusiveUse, Str::CaptureMutedByAnotherApp}) {
            const ui::Label& words = says({Tr(reason)});
            CHECK(!words.Trimmed() && words.Tip().empty());
        }
        const ui::Label& longest = says({Tr(Str::CannotCaptureOneApp)});
        CHECK(longest.Tip() == (longest.Trimmed() ? longest.Text() : L""));
        const std::wstring error = Tr(Str::ErrorNumber, L"0x88890004");
        CHECK(says({Tr(Str::CouldNotGetAudio), error}).Tip() == error);
        const std::wstring endless(200, L'w');
        const ui::Label& cut = says({endless});
        CHECK(cut.Trimmed() && cut.Tip() == endless);
        CHECK(says({endless, error}).Tip() == Tr(Str::ProblemBecause, endless, error));
        CHECK(source.Tip().find(L"Edition of the Year") != std::wstring::npos);
        // All is well again: the name is where it was.
        c.card.SetStatus({});
        c.stage.scene.Layout();
        CHECK(name.WindowBounds() == alone && c.All<ui::Label>().size() == all.size());
    }
}

TEST(WidgetCardStaysOnItsPage) {
    Desktop d;
    d.dots.colours = true;
    d.dots.lines = [](const json::Value&) { return 2; };
    DotType* plain = nullptr;
    {
        auto type = std::make_unique<DotType>(L"plain");
        plain = type.get();
        d.host.reset();
        d.types.Add(std::move(type));
        d.Begin();
    }
    d.Come();
    d.host->Add(d.dots);
    d.host->Add(d.dots);
    d.host->Add(*plain);
    d.Run();
    const auto select = [&](int i) {
        d.host->Select(d.host->Entries().at(i).id);
        d.Run();
        return d.Card()->GetPage();
    };
    CHECK(select(0) == Page::Style);
    ClickPage(d.stage, *d.Card(), Page::Color);
    CHECK(d.Card()->GetPage() == Page::Color);
    // Another style is put on, the widget is moved, another one is selected.
    const WidgetStyle blue = StyleOf(d.dots, {.background = Backing::Dark}, *json::Parse(R"({ "colour": "blue" })"));
    ui::Call(d.Card()->onUse, blue);
    d.Run();
    CHECK(d.host->Entries()[0].summary == L"blue" && d.Card()->GetPage() == Page::Color);
    const Rect at = d.FrameBounds();
    d.Drag(at.Center(), {at.Center().x + 40, at.Center().y - 200});
    CHECK(d.Card()->GetPage() == Page::Color && select(1) == Page::Color);
    // One that does not have that page shows its first; the others are on it all the same.
    CHECK(select(2) == Page::Background && select(0) == Page::Color);
    CHECK(select(2) == Page::Background);
    ClickPage(d.stage, *d.Card(), Page::Behavior);
    CHECK(select(0) == Page::Behavior);
    d.Go();
}

// A style with a line more than there were when the card came: nothing on it has to be scrolled to, and it moves only where
// there is no room below it.
TEST(WidgetCardGrowsWithTheStyle) {
    Desktop d;
    d.dots.lines = [](const json::Value& settings) { return settings[L"colour"].AsString() == L"blue" ? 9 : 1; };
    d.Come();
    d.host->Add(d.dots);
    d.Run();
    const Rect widget = d.FrameBounds();
    for (const bool low : {false, true}) {
        d.Drag(d.FrameBounds().Center(), {widget.Center().x, low ? 1000.0f : 400.0f});
        const Rect before = d.Card()->GetLayer()->Bounds();
        ui::Call(d.Card()->onUse, StyleOf(d.dots, {}, *json::Parse(R"({ "colour": "blue" })")));
        d.Run();
        const Rect after = d.Card()->GetLayer()->Bounds();
        CHECK(after.h > before.h + 100 && after.x == before.x && (low ? after.Bottom() == 1068 : after.y == before.y));
        // Back again it stays as it is.
        ui::Call(d.Card()->onUse, StyleOf(d.dots, {}, *json::Parse(R"({ "colour": "red" })")));
        d.Run();
        CHECK(d.Card()->GetLayer()->Bounds() == after);
    }
    d.Go();
}

// ---------------------------------------------------------------- presets, copying and pasting

namespace {

// The line of the presets on the card that is open.
struct Line {
    explicit Line(const Desktop& d) : card(*d.Card()) {
        std::vector<PresetLine*> lines;
        PanelOnItsOwn::Collect<PresetLine>(card, nullptr, &lines);
        line = lines.at(0);
        PanelOnItsOwn::Collect<PresetTile>(*line, nullptr, &tiles);
        std::vector<WordButton*> words;
        PanelOnItsOwn::Collect<WordButton>(card, nullptr, &words);
        copy = words.at(0), paste = words.at(1);
        for (const Str tip : {Str::KeepAsPreset, Str::AlreadyAPreset, Str::PresetsAtMost, Str::RemovePreset}) {
            std::vector<ui::View*> views;
            PanelOnItsOwn::Collect<ui::View>(*line, tip == Str::PresetsAtMost ? Tr(tip, 12).c_str() : Tr(tip).c_str(), &views);
            if (!views.empty()) plus = views[0], why = tip;
        }
    }
    bool Marked(size_t i) const { return tiles.at(i)->GetMark() == ui::Tile::Mark::Selected; }
    bool PlusIsOn() const { return plus->Children()[0]->Enabled(); }

    SettingsCard& card;
    PresetLine* line;
    std::vector<PresetTile*> tiles;
    WordButton *copy, *paste;
    ui::View* plus = nullptr;  // or the minus that takes its place
    Str why{};                 // what it says
};

// A text with something else in place of a part of it, which has to be there.
std::wstring Styled(std::wstring text, const std::wstring& part, const std::wstring& other) {
    const size_t at = text.find(part);
    CHECK(at != text.npos);
    return at == text.npos ? text : text.replace(at, part.size(), other);
}

void Click(Desktop& d, const ui::View& v) { d.Click(v.WindowBounds().Center()); }

json::Value Coloured(const wchar_t* colour, const wchar_t* whose = L"") {
    json::Value v = json::Value::Object();
    v.Set(L"colour", colour);
    if (*whose) v.Set(L"whose", whose);
    return v;
}

}  // namespace

TEST(WidgetCardKeepsAStyleAndUsesItAgain) {
    Desktop d;
    d.Come();
    d.host->Add(d.dots);
    d.Run();
    CHECK(Line(d).tiles.empty() && Line(d).why == Str::KeepAsPreset && Line(d).PlusIsOn());
    const float height = d.Card()->GetLayer()->Bounds().h;
    d.Card()->onChange({.background = Backing::Dark, .corners = 30}, Coloured(L"blue", L"mine"), true);
    d.Card()->Show({.background = Backing::Dark, .corners = 30}, Coloured(L"blue", L"mine"));
    Click(d, *Line(d).plus);
    CHECK(Line(d).tiles.size() == 1 && Line(d).Marked(0));
    CHECK(Line(d).why == Str::RemovePreset && Line(d).PlusIsOn());
    CHECK(d.Card()->GetLayer()->Bounds().h == height);
    CHECK(json::Dump(d.settings.Root()).find("mine") == std::string::npos);

    // Another style of the same widget, and back with a click. Whose it is stays.
    d.dots.Since();
    d.Card()->onChange({}, Coloured(L"green", L"other"), true);
    d.Card()->Show({}, Coloured(L"green", L"other"));
    CHECK(!Line(d).Marked(0) && Line(d).why == Str::KeepAsPreset && Line(d).PlusIsOn());
    Click(d, *Line(d).tiles[0]);
    CHECK(d.dots.Since() == "AA" && d.dots.running[0]->ground == Ground::Dark && d.dots.running[0]->settings[L"colour"].AsString() == L"blue");
    CHECK(d.dots.running[0]->settings[L"whose"].AsString() == L"other" && Line(d).Marked(0));
    d.Go();
    d.Restart();

    // It is there for the next one of its type, and goes from there as well.
    d.Come();
    d.host->Add(d.dots);
    d.Run();
    CHECK(Line(d).tiles.size() == 1 && !Line(d).Marked(0));
    Click(d, *Line(d).tiles[0]);
    CHECK(d.host->Entries()[1].summary == L"blue" && Line(d).Marked(0));
    Click(d, *Line(d).plus);
    CHECK(Line(d).tiles.empty() && Line(d).why == Str::KeepAsPreset && d.host->Entries()[1].summary == L"blue");
    CHECK(d.host->PresetsOf(d.dots).empty());
    // A click more and it is there again.
    Click(d, *Line(d).plus);
    CHECK(Line(d).tiles.size() == 1 && Line(d).Marked(0) && d.host->PresetsOf(d.dots).size() == 1);
    d.Go();
}

// One that hides goes on hiding, and one that does not is not made to, whoever the style is from.
TEST(WidgetHidesAsItDidInAnotherStyle) {
    Desktop d;
    d.Come();
    d.host->Add(d.dots);
    d.Run();
    const WidgetLook hides{.hideOverFullScreen = true, .hideFromCapture = true};
    const auto look = [&](int i) {
        const json::Value all = json::Parse(json::Dump(d.state.Root()[L"widgets"][L"all"])).value();
        return LoadLook(all.Items().at(i)[L"look"]);
    };
    d.Card()->onChange(hides, Coloured(L"blue"), true);
    d.Card()->Show(hides, Coloured(L"blue"));
    Click(d, *Line(d).plus);
    CHECK(json::Dump(d.settings.Root()).find("hide") == std::string::npos);
    Click(d, *Line(d).copy);
    d.clipboard->Answer();
    CHECK(d.clipboard->text && d.clipboard->text->find(L"hide") == std::wstring::npos);

    // A new one in this style, by the list, the preset on its card and the clipboard: it does not hide.
    const WidgetStyle preset = d.host->PresetsOf(d.dots).at(0);
    d.host->Add(d.dots, &preset);
    d.Run();
    CHECK(Line(d).Marked(0) && look(1) == WidgetLook{});
    d.clipboard->text = Styled(*d.clipboard->text, L"\"look\":{", L"\"look\":{\"hideOverFullScreen\":true,\"hideFromCapture\":true,");
    Click(d, *Line(d).paste);
    d.clipboard->Answer();
    CHECK(Line(d).paste->Words() == Tr(Str::PasteStyle) && look(1) == WidgetLook{});

    // The first one has other colours, and then that style again: with both on all the time, also on its card.
    d.host->Select(d.host->Entries()[0].id);
    d.Run();
    d.Card()->onChange(hides, Coloured(L"green"), true);
    d.Card()->Show(hides, Coloured(L"green"));
    Click(d, *Line(d).tiles.at(0));
    CHECK(d.host->Entries()[0].summary == L"blue" && look(0) == hides && Line(d).Marked(0));
    d.clipboard->text = Styled(*d.clipboard->text, L"true,\"hideFromCapture\":true", L"false,\"hideFromCapture\":false");
    Click(d, *Line(d).paste);
    d.clipboard->Answer();
    CHECK(look(0) == hides);
    d.Card()->SetPage(Page::Behavior);
    std::vector<ui::Toggle*> switches;
    PanelOnItsOwn::Collect<ui::Toggle>(*d.Card(), nullptr, &switches);
    CHECK(switches.size() == 2 && switches[0]->On() && switches[1]->On());
    CHECK(d.watch);
    d.Go();
    CHECK(d.windows[0]->secret && !d.windows[1]->secret);
}

TEST(WidgetCardHasRoomForTwelvePresets) {
    Desktop d;
    d.Come();
    d.host->Add(d.dots);
    d.Run();
    const Rect plusBefore = Line(d).plus->WindowBounds();
    for (int i = 0; i < 12; ++i) {
        d.Card()->onChange({.opacity = 0.2f + 0.05f * i}, Coloured(L"red"), true);
        d.Card()->Show({.opacity = 0.2f + 0.05f * i}, Coloured(L"red"));
        CHECK(Line(d).PlusIsOn());
        Click(d, *Line(d).plus);
        const Line now(d);
        // The one just kept is in sight, and so is the plus.
        const Rect tile = now.tiles.back()->WindowBounds(), plus = now.plus->WindowBounds(), line = now.line->WindowBounds();
        CHECK(now.tiles.size() == static_cast<size_t>(i) + 1 && tile.x >= line.x && tile.Right() <= plus.x && plus.Right() <= line.Right());
        CHECK(plus.y == plusBefore.y);
    }
    CHECK(Line(d).why == Str::RemovePreset);
    // The card opens with the one that the widget looks like in sight: the minus is for that one.
    d.host->Select(0);
    d.Run();
    d.host->Select(d.host->Entries()[0].id);
    d.Run();
    CHECK(Line(d).Marked(11) && Line(d).tiles[11]->WindowBounds().Right() <= Line(d).plus->WindowBounds().x);
    CHECK(Line(d).tiles[0]->WindowBounds().x < Line(d).line->WindowBounds().x);
    d.Card()->onChange({}, Coloured(L"red"), true);
    d.Card()->Show({}, Coloured(L"red"));
    CHECK(Line(d).why == Str::PresetsAtMost && !Line(d).PlusIsOn());
    Click(d, *Line(d).plus);
    CHECK(Line(d).tiles.size() == 12);
    d.Go();
}

// Where the presets scroll, the minus comes under the pointer that has just pressed the plus.
TEST(WidgetCardKeepsAStyleWhenThePlusIsClickedTwice) {
    Desktop d;
    for (int i = 0; i < 6; ++i) CHECK(Presets(d.settings, d.types).Keep(StyleOf(d.dots, {.opacity = 0.2f + 0.05f * i}, Coloured(L"red"))));
    d.Come();
    d.host->Add(d.dots);
    d.Run();
    const Rect plus = Line(d).plus->WindowBounds();
    d.stage.time += 1;
    d.stage.scene.PointerMove(plus.Center());
    d.stage.Click(plus.Center());
    d.stage.Click(plus.Center());
    d.Run();
    CHECK(Line(d).tiles.size() == 7 && Line(d).Marked(6) && Line(d).why == Str::RemovePreset && Line(d).plus->WindowBounds() == plus);
    Click(d, *Line(d).plus);
    CHECK(Line(d).tiles.size() == 6 && Line(d).why == Str::KeepAsPreset);
    d.Go();
}

// The ones that SoundHUD brings come first. They are used like the others, and are nobody's to keep or to remove.
TEST(WidgetCardOffersTheReadyMadeLooksFirst) {
    Desktop d;
    d.dots.ready = {{}, {R"({ "colour": "blue" })", {.background = Backing::Dark, .corners = 30}}, {R"({ "colour": "green" })"}};
    CHECK(Presets(d.settings, d.types).Keep(StyleOf(d.dots, {.opacity = 0.5f}, Coloured(L"red"))));
    const std::string file = json::Dump(d.settings.Root());
    d.Come();
    d.host->Add(d.dots);
    d.Run();
    CHECK(Line(d).tiles.size() == 4 && Line(d).Marked(0) && Line(d).why == Str::AlreadyAPreset && !Line(d).PlusIsOn());
    // All of them and the plus are in sight without scrolling.
    CHECK(Line(d).tiles[3]->WindowBounds().Right() <= Line(d).plus->WindowBounds().x && Line(d).plus->WindowBounds().Right() == Line(d).line->WindowBounds().Right());
    Click(d, *Line(d).tiles[1]);
    CHECK(d.host->Entries()[0].summary == L"blue" && d.dots.running[0]->ground == Ground::Dark && Line(d).Marked(1) && !Line(d).PlusIsOn());
    Click(d, *Line(d).plus);
    CHECK(Line(d).tiles.size() == 4 && json::Dump(d.settings.Root()) == file);
    Click(d, *Line(d).tiles[3]);
    CHECK(Line(d).Marked(3) && Line(d).why == Str::RemovePreset);
    Click(d, *Line(d).plus);
    CHECK(Line(d).tiles.size() == 3 && Line(d).why == Str::KeepAsPreset && d.host->PresetsOf(d.dots).size() == 3);

    // Beside the type in the list as well, and the user's after them.
    Click(d, *Line(d).plus);
    PanelOnItsOwn p(*d.host);
    p.Click(p.Plus());
    std::vector<PresetTile*> tiles;
    PanelOnItsOwn::Collect<PresetTile>(p.stage.scene.Layers().back()->Root(), nullptr, &tiles);
    CHECK(tiles.size() == 4 && tiles[1]->Style().settings[L"colour"].AsString() == L"blue" && tiles[3]->Style().look.opacity == 0.5f);
    p.Click(*tiles[2]);
    CHECK(d.host->Entries().size() == 2 && d.host->Entries()[1].summary == L"green" && Line(d).Marked(2));
    p.Away();
    d.Go();
}

TEST(WidgetStyleGoesFromOneToAnotherByTheClipboard) {
    Desktop d;
    d.Come();
    d.host->Add(d.dots);
    d.Card()->onChange({.opacity = 0.5f, .background = Backing::Dark}, Coloured(L"blue", L"mine"), true);
    d.Card()->Show({.opacity = 0.5f, .background = Backing::Dark}, Coloured(L"blue", L"mine"));
    d.Run();
    const Rect paste = Line(d).paste->WindowBounds();
    Click(d, *Line(d).copy);
    CHECK(!d.clipboard->text && d.clipboard->Waiting() == 1 && Line(d).copy->Words() == Tr(Str::CopyStyle));
    d.clipboard->Answer();
    CHECK(d.clipboard->text == L"soundhud-widget:{\"format\":1,\"type\":\"dot\",\"look\":{\"opacity\":0.5,\"background\":\"dark\",\"corners\":10},"
                               L"\"settings\":{\"colour\":\"blue\"}}");
    // In place of the words that were pressed, and what is beside them stays where it is.
    CHECK(Line(d).copy->Words() == Tr(Str::StyleCopied) && Line(d).paste->WindowBounds() == paste);
    d.Run(3);
    CHECK(Line(d).copy->Words() == Tr(Str::CopyStyle) && d.stage.scene.NextTimer() < 0);

    d.host->Add(d.dots);
    d.Run();
    d.dots.Since();
    Click(d, *Line(d).paste);
    CHECK(d.dots.Since().empty());
    d.clipboard->Answer();
    CHECK(d.dots.Since() == "A" && d.host->Entries()[1].summary == L"blue" && d.dots.running[1]->ground == Ground::Dark);
    CHECK(!d.dots.running[1]->settings.Find(L"whose") && Line(d).paste->Words() == Tr(Str::PasteStyle));
    d.Go();
    CHECK(d.windows[1]->Opacity() == 0.5f);
    d.Restart();
    CHECK(d.windows[1]->Opacity() == 0.5f && d.host->Entries()[1].summary == L"blue");
}

TEST(WidgetCardSaysWhenWhatIsPastedIsNoStyle) {
    Desktop d;
    DotType* other = nullptr;
    {
        auto type = std::make_unique<DotType>(L"star");
        other = type.get();
        d.host.reset();
        d.types.Add(std::move(type));
        d.Begin();
    }
    d.Come();
    d.host->Add(d.dots);
    d.Run();
    const std::string before = json::Dump(d.state.Root());
    d.dots.Since();
    const std::wstring good = StyleText(StyleOf(d.dots, {}, Coloured(L"blue")));
    const std::optional<std::wstring> junk[] = {std::nullopt, L"", L"hello", good + L"}", std::wstring(100'000, L'x'), good + std::wstring(kMostStyleText, L' '),
                                                StyleText(StyleOf(*other, {}, Coloured(L"blue")))};  // of another type
    for (const auto& text : junk) {
        d.clipboard->text = text;
        Click(d, *Line(d).paste);
        d.clipboard->Answer();
        CHECK(Line(d).paste->Words() == Tr(Str::NotAWidgetStyle) && Line(d).copy->Words() == Tr(Str::CopyStyle));
        CHECK(d.dots.Since().empty() && json::Dump(d.state.Root()) == before && d.clipboard->text == text);
    }
    // Said again, it stays for as long again; then the line is as it was.
    d.Run(2);
    CHECK(Line(d).paste->Words() == Tr(Str::NotAWidgetStyle));
    d.Run(1);
    CHECK(Line(d).paste->Words() == Tr(Str::PasteStyle));

    d.clipboard->refuses = true;
    Click(d, *Line(d).copy);
    d.clipboard->Answer();
    CHECK(Line(d).copy->Words() == Tr(Str::CouldNotCopy) && d.clipboard->text == junk[6]);
    d.clipboard->refuses = false;

    // An answer that comes when that card has gone is for nobody, also when there is another one by then.
    d.clipboard->text = good;
    Click(d, *Line(d).paste);
    d.host->Add(d.dots);
    d.Run();
    d.dots.Since();
    d.clipboard->Answer();
    CHECK(d.dots.Since().empty() && d.host->Entries()[0].summary == L"red" && d.host->Entries()[1].summary == L"red");
    Click(d, *Line(d).paste);
    d.Go();
    d.clipboard->Answer();
    CHECK(d.host->Entries()[1].summary == L"red");
    d.Come();
    d.host->Select(d.host->Entries()[1].id);
    Click(d, *Line(d).paste);
    d.host->Remove(d.host->Entries()[1].id);
    d.clipboard->Answer();
    CHECK(d.host->Entries().size() == 1 && d.host->Entries()[0].summary == L"red");
    d.Go();
}

TEST(WidgetsPanelOffersThePresetsBesideTheirType) {
    Desktop d;
    for (int i = 0; i < 5; ++i) {
        Presets(d.settings, d.types).Keep(StyleOf(d.dots, {.opacity = 0.5f + 0.1f * i, .background = i == 1 ? Backing::Dark : Backing::None}, Coloured(i == 1 ? L"blue" : L"green")));
    }
    d.Come();
    PanelOnItsOwn p(*d.host);
    p.Add();  // the plain one, at the left
    CHECK(d.host->Entries().size() == 1 && d.host->Entries()[0].summary == L"red");
    p.Click(p.Plus());
    std::vector<PresetTile*> tiles;
    PanelOnItsOwn::Collect<PresetTile>(p.stage.scene.Layers().back()->Root(), nullptr, &tiles);
    CHECK(tiles.size() == 5);
    for (const PresetTile* tile : tiles) CHECK(tile->WindowBounds().y == tiles[0]->WindowBounds().y);
    p.Click(*tiles[1]);
    CHECK(!p.stage.scene.Popup() && d.host->Entries().size() == 2 && d.host->Entries()[1].summary == L"blue" && d.host->Entries()[1].selected);
    CHECK(Line(d).Marked(1));
    // Held, taken to the presets, turned on to the last one and let go there.
    p.stage.Run(1);
    const Point plus = p.Plus().WindowBounds().Center();
    p.stage.scene.PointerMove(plus);
    p.stage.scene.PointerDown(plus);
    tiles.clear();
    PanelOnItsOwn::Collect<PresetTile>(p.stage.scene.Layers().back()->Root(), nullptr, &tiles);
    p.stage.scene.PointerWheel(tiles.at(0)->WindowBounds().Center(), -5);
    p.stage.Run(1);
    const Point at = tiles.at(4)->WindowBounds().Center();
    p.stage.scene.PointerMove(at);
    p.stage.scene.PointerUp(at);
    CHECK(!p.stage.scene.Popup() && d.host->Entries().size() == 3 && d.host->Entries()[2].summary == L"green");
    p.Away();
    d.Go();
}

namespace {

// A list of types with so many presets each, in a window of its own.
struct ListOfTypes {
    DotType type;
    ui::Stage stage;
    Point plus;
    std::vector<float> chosen;  // how round, which is another one for each preset: 1 for the first, and so on

    ListOfTypes(const std::vector<int>& counts, ui::Size window, const Rect& at) : stage(1, window), plus(at.Center()) {
        auto& button = stage.Add(at).SetRoot<ui::MenuButton>(L'+');
        button.menu = [this, counts] {
            ui::MenuButton::Menu menu;
            for (size_t i = 0; i < counts.size(); ++i) menu.choices.push_back({L"Type"});
            menu.beside = [this, counts](int i) {
                std::vector<WidgetStyle> presets;
                for (int n = 1; n <= counts[i]; ++n) presets.push_back(StyleOf(type, {.background = Backing::Dark, .corners = static_cast<float>(n)}, Coloured(L"red")));
                return PresetsBeside(type, presets, [this](const WidgetStyle& style) { chosen.push_back(style.look.corners); });
            };
            return menu;
        };
        stage.scene.Layout();
    }
    void Open() {
        stage.Click(plus);
        stage.Run(1);
    }
    template <class T>
    std::vector<T*> All() {
        std::vector<T*> all;
        CHECK(stage.scene.Popup());
        if (ui::Layer* popup = stage.scene.Popup()) PanelOnItsOwn::Collect<T>(popup->Root(), nullptr, &all);
        return all;
    }
    ui::ScrollView& List() { return *All<ui::ScrollView>().at(0); }
    ui::SideScrollView& Line(int i = 0) { return *All<ui::SideScrollView>().at(i); }
    void Wheel(Point at, float notches) {
        stage.scene.PointerWheel(at, notches);
        stage.Run(1);
    }
};

}  // namespace

TEST(PresetsInTheListAreOnOneLineAsWideAsFour) {
    for (const int count : {0, 1, 4, 5, 12}) {
        ListOfTypes l({count, 1}, {800, 600}, {20, 20, 100, 40});
        l.Open();
        const auto lines = l.All<ui::SideScrollView>();
        CHECK(lines.size() == (count ? 2u : 1u));
        for (const ui::SideScrollView* line : lines)
            CHECK(line->Bounds().w == 4 * 44 + 3 * 6 && line->WindowBounds().x == lines[0]->WindowBounds().x);
        const auto tiles = l.All<PresetTile>();
        CHECK(static_cast<int>(tiles.size()) == count + 1);
        for (int i = 0; i < count; ++i) CHECK(tiles[i]->WindowBounds().y == tiles[0]->WindowBounds().y);
        CHECK(lines[0]->MaxOffset() == (count > 4 ? (count - 4) * 50 : 0));
        // Two lines as without presets, but for the bar; and no higher with twelve than with five.
        CHECK(l.stage.scene.Popup()->Bounds().h == 2 * 34 + 10 + (count > 4 ? 5 : 0));
        l.stage.Click(tiles[0]->WindowBounds().Center());
        CHECK(!l.stage.scene.Popup() && l.chosen == std::vector{1.0f});
    }
}

TEST(PresetsInTheListScrollToTheLastOne) {
    ListOfTypes l({12}, {800, 600}, {20, 20, 100, 40});
    l.Open();
    const Rect line = l.Line().WindowBounds();
    const auto last = [&] { return l.All<PresetTile>().at(11)->WindowBounds(); };
    CHECK(last().x > line.Right());
    l.Wheel(l.All<PresetTile>()[1]->WindowBounds().Center(), -20);
    CHECK(l.Line().Offset() == l.Line().MaxOffset() && last().Right() == line.Right());
    l.stage.Click(last().Center());
    CHECK(l.chosen == std::vector{12.0f});

    // With the button held, over the line and its bar: nothing scrolls by that. The wheel does it then too, and the preset
    // on which the button is let go is taken, also where only a piece of it is to be seen.
    l.stage.Run(1);
    l.stage.scene.PointerMove(l.plus);
    l.stage.scene.PointerDown(l.plus);
    for (float x = 0; x <= line.w; x += 10) l.stage.scene.PointerMove({line.x + x, line.Bottom() - 1 - x / 10});
    l.stage.Run(1);
    CHECK(l.Line().Offset() == 0);
    l.Wheel(line.Center(), -1);
    const Rect second = l.All<PresetTile>()[1]->WindowBounds();
    CHECK(second.x < line.x && second.Right() > line.x + 8);
    const Point piece{line.x + 4, second.Center().y};
    l.stage.scene.PointerMove(piece);
    l.stage.scene.PointerUp(piece);
    CHECK(!l.stage.scene.Popup() && l.chosen == std::vector({12.0f, 2.0f}));
}

TEST(PresetsInTheListLeaveTheWheelToTheListAtTheirEnd) {
    ListOfTypes l({12, 2, 0, 0, 0, 0, 0, 0}, {800, 260}, {20, 20, 100, 40});
    l.Open();
    CHECK(l.List().MaxOffset() > 34);
    const Point on = l.Line().WindowBounds().Center();
    l.Wheel(on, -1);
    CHECK(l.Line().Offset() > 0 && l.List().Offset() == 0);
    l.Wheel(on, -20);
    CHECK(l.Line().Offset() == l.Line().MaxOffset() && l.List().Offset() == 0);
    l.Wheel(on, -1);
    CHECK(l.List().Offset() > 0);
    // And back: what is under the pointer now is the line with two, which has nothing to scroll.
    l.Wheel(l.Line(1).WindowBounds().Center(), 5);
    CHECK(l.List().Offset() == 0 && l.Line().Offset() == l.Line().MaxOffset());
    l.Wheel(on, 20);
    CHECK(l.Line().Offset() == 0);
    l.Wheel(l.Line(1).WindowBounds().Center(), -1);
    CHECK(l.List().Offset() > 0);
}

// Wherever the plus is on a screen of 1366x768, with as many presets of each type as there can be, and four ready-made ones.
TEST(PresetsDoNotPushTheTypesOutOfSight) {
    for (float y = 0; y <= 684; y += 38) {
        ListOfTypes l(std::vector<int>(8, static_cast<int>(Presets::kMost) + 4), {1366, 768}, {600, y, 152, 84});
        l.Open();
        CHECK(l.List().MaxOffset() == 0);
    }
}

// SoundHUD 0.1.0 had one background or none. A cover is none that this type can have.
TEST(WidgetsHaveTheBackgroundsThatAreInTheFile) {
    const std::pair<const char*, Backing> written[] = {{"true", Backing::Dark}, {"false", Backing::None}, {"\"dark\"", Backing::Dark}, {"\"light\"", Backing::Light},
                                                       {"\"clear\"", Backing::Clear}, {"\"outline\"", Backing::Outline}, {"\"tint\"", Backing::Tint},
                                                       {"\"gradient\"", Backing::Gradient}, {"\"cover\"", Backing::Dark}, {"\"glass\"", Backing::None}, {"3", Backing::None}};
    Desktop d;
    d.host->Add(d.dots);
    d.Restart();
    const std::string before = json::Dump(d.state.Root()[L"widgets"]);
    const std::string plain = "\"background\": \"none\"";
    const size_t at = before.find(plain);
    CHECK(at != std::string::npos);
    if (at == std::string::npos) return;
    for (const auto& [text, backing] : written) {
        d.host->Stop();
        d.host.reset();
        d.state.Section(L"widgets") = *json::Parse(std::string(before).replace(at, plain.size(), std::string("\"background\": ") + text));
        const std::string file = json::Dump(d.state.Root()[L"widgets"]);
        d.Begin();
        CHECK(d.dots.running.size() == 1 && d.dots.running[0]->ground == GroundOf(backing) && d.host->Entries()[0].look.background == backing);
        // Being shown changes nothing in the file. From then on it has the name.
        CHECK(json::Dump(d.state.Root()[L"widgets"]) == file);
        d.Come();
        d.Click(d.FrameBounds().Center());
        CHECK(d.Card() != nullptr);
        if (d.Card()) d.Card()->onChange({.background = Backing::Clear}, Coloured(L"red"), true);
        CHECK(json::Value(d.state.Root()[L"widgets"][L"all"].Items().at(0)[L"look"])[L"background"].AsString() == L"clear");
        d.Go();
    }
}

// Each shows itself, four in a row like the styles. A cover is only for a widget that shows one.
TEST(WidgetCardHasATileForEveryBackground) {
    PanelWorld world;
    const EveryWidget every(world.services);
    for (const auto& type : every.types.All()) {
        const bool covers = type->Info().id == L"media";
        CHECK(type->Info().covers == covers);
        CardAlone c(*type, 1, {.background = Backing::Cover});
        c.card.SetPage(Page::Background);
        c.stage.scene.Layout();
        WidgetLook look;
        int changes = 0;
        c.card.onChange = [&](const WidgetLook& now, const json::Value&, bool done) { look = now, changes += done; };
        const auto tiles = c.Tiles();
        CHECK(tiles.size() == (covers ? 8u : 7u));
        for (size_t i = 0; i < tiles.size(); ++i) {
            const Rect r = tiles[i]->WindowBounds(), first = tiles[0]->WindowBounds();
            CHECK(r.w == 66 && r.h == 48 && r.y == first.y + (i / 4) * 56 && r.x == 16 + (i % 4) * 74 && tiles[i]->Tip() == Tr(NameOf(kBackings[i])));
            c.Click(*tiles[i]);
            CHECK(look.background == kBackings[i] && changes == static_cast<int>(i) + 1);
            for (const ui::Tile* other : tiles) CHECK((other->GetMark() == ui::Tile::Mark::Selected) == (other == tiles[i]));
        }
    }
}

// How round it is has a line of its own under them, and no effect without one.
TEST(WidgetCardMakesTheBackgroundRounder) {
    DotType type;
    CardAlone c(type);
    ui::Stage& s = c.stage;
    WidgetLook look;
    c.card.onChange = [&](const WidgetLook& now, const json::Value&, bool) { look = now; };
    const float height = c.Height();
    CHECK(c.card.GetPage() == Page::Background && c.All<ui::Slider>().size() == 2);
    ui::Slider& corners = *c.All<ui::Slider>()[0];
    CHECK(!corners.Enabled() && corners.Tip() == L"10");
    c.Click(*c.Tiles().at(1));
    CHECK(look.background == Backing::Dark && look.corners == 10 && corners.Enabled() && c.Height() == height);
    const Rect at = corners.WindowBounds();
    s.Click({at.Right() - 1, at.Center().y});
    CHECK(look.corners == WidgetLook::kMostCorners && corners.Tip() == L"48");
    s.Click({at.x + 1, at.Center().y});
    CHECK(look.corners == 0);
    c.Click(*c.Tiles().at(0));
    CHECK(look.background == Backing::None && look.corners == 0 && !corners.Enabled());

    // However round, the view is on the background, and nothing is cut off by a small size.
    struct Inside : ui::View {};
    for (const ui::Size size : {ui::Size{360, 96}, {32, 32}, {80, 400}, {20, 20}}) {
        for (const auto& [backing, round] : {std::pair{Backing::Dark, 0.0f}, {Backing::Light, 10.0f}, {Backing::Outline, 48.0f}, {Backing::Gradient, 48.0f}}) {
            ui::Layer& other = s.scene.AddLayer();
            auto& body = other.SetRoot<WidgetBody>();
            body.SetContent(std::make_unique<Inside>());
            body.SetBackground(backing, round);
            other.SetBounds({0, 0, size.w, size.h});
            s.scene.Layout();
            const float radius = body.Radius();
            CHECK(radius == std::min({round, size.w / 2, size.h / 2}));
            const Rect in = body.Children()[0]->Bounds();
            const float dx = std::max(0.0f, radius - in.x), dy = std::max(0.0f, radius - in.y);
            CHECK(in.w > 0 && in.h > 0 && dx * dx + dy * dy <= radius * radius * 1.06f);
            s.scene.RemoveLayer(other);
        }
    }
}
