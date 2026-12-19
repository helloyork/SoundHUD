// The overlay without a window: a pointer, a clock, and panels that write down what is done with them.
#include <windows.h>

#include <algorithm>
#include <memory>
#include <string>

#include "check.h"
#include "overlay/desk.h"
#include "overlay/samples.h"
#include "ui/controls.h"
#include "ui/notice.h"
#include "ui_stage.h"

using namespace soundhud;
using namespace soundhud::overlay;
using ui::Layer;
using ui::PanelFrame;
using ui::Stage;

namespace {

struct NoNotices : ui::Notices {
    void Show(const ui::Notice&) override {}
};
struct FakeShell : Shell {
    void ToggleOverlay() override {}
    void ShowPanel(const std::wstring&) override {}
    void ToggleWidgets() override {}
    bool WidgetsShown() const override { return false; }
};

// S Start, s Stop, V CreateView, v DestroyView, r Refresh. It checks the order the header promises.
class Recorder : public Panel {
public:
    Recorder(Services& services, PanelInfo info) : Panel(services, std::move(info)) {}

    void Start() override { Note('S', !running && !viewed), running = true; }
    void Stop() override { Note('s', running && !viewed), running = false; }
    std::unique_ptr<ui::View> CreateView() override {
        Note('V', running && !viewed);
        viewed = true;
        auto content = std::make_unique<ui::Column>();
        slider = &content->Add<ui::Slider>(0.5f);
        slider->onChange = [this](float) { Note('c', viewed); };
        return content;
    }
    void DestroyView() override { Note('v', viewed), viewed = false; }
    void Refresh() override { Note('r', viewed); }

    std::string log;
    bool running = false, viewed = false;
    ui::Slider* slider = nullptr;
    // What happened since the last time, without the refreshes unless asked.
    std::string Since(bool refreshes = false) {
        std::string s = std::exchange(log, {});
        if (!refreshes) std::erase(s, 'r');
        return s;
    }

private:
    void Note(char what, bool right) {
        CHECK(right);
        log += what;
    }
};

constexpr Screen kFullHd{1920, 1080, 96};

struct DeskStage {
    Store settings, state;
    NoNotices notices;
    FakeShell shell;
    Services services{settings, state, notices, shell};
    Panels panels;
    std::unique_ptr<Stage> stage;
    std::unique_ptr<Desk> desk;
    Recorder *a, *b, *c;
    int away = 0;

    DeskStage() {
        a = Add({.id = L"a", .title = Str::AppVolume, .glyph = 0xE767, .intent = Intent::Control, .size = {360, 400}, .least = {240, 140}, .onRail = true});
        b = Add({.id = L"b", .title = Str::SoundHistory, .glyph = 0xE9D9, .intent = Intent::Diagnose, .size = {400, 300}, .least = {240, 140}, .refresh = 0.1f, .onRail = true});
        c = Add({.id = L"c", .title = Str::ReplayBuffer, .glyph = 0xEC57, .intent = Intent::Capture, .size = {300, 200}, .least = {200, 120}, .onRail = true});
        Restart();
    }
    Recorder* Add(PanelInfo info) {
        auto panel = std::make_unique<Recorder>(services, std::move(info));
        Recorder* p = panel.get();
        panels.Add(std::move(panel));
        return p;
    }

    // SoundHUD ends and starts again: what is left is what was written.
    void Restart() {
        desk.reset();
        stage = std::make_unique<Stage>(1.0f, ui::Size{1920, 1080});
        desk = std::make_unique<Desk>(stage->scene, state, panels);
        desk->onClickAway = [this] { ++away; };
        desk->StartPanels();
    }
    void Show(const Screen& screen = kFullHd) {
        stage->scene.Resize(screen.InDips(), screen.Scale());
        desk->Show(screen);
        Settle();
    }
    void Hide() {
        desk->Leave(0.09f);
        Settle();
        desk->Clear();
    }
    void Settle() { stage->Run(0.4); }

    // The layer of the open panel with this title, found by what is on the scene.
    Layer* LayerOf(const Recorder& p) const {
        for (const auto& layer : stage->scene.Layers())
            if (p.slider && p.viewed && p.slider->GetLayer() == layer.get()) return layer.get();
        return nullptr;
    }
    Rect Bounds(const Recorder& p) const {
        const Layer* layer = LayerOf(p);
        return layer ? layer->Bounds() : Rect{};
    }
    void Press(Point at) {
        stage->time += 1;  // no double click with whatever was before
        stage->scene.PointerDown(at);
    }
    // In steps, as a hand moves.
    void DragTo(Point from, Point to) {
        for (int i = 1; i <= 40; ++i) {
            stage->time += 0.008;
            stage->scene.PointerMove({from.x + (to.x - from.x) * i / 40, from.y + (to.y - from.y) * i / 40});
        }
    }
    void Drag(Point from, Point to) {
        Press(from);
        DragTo(from, to);
        stage->scene.PointerUp(to);
        Settle();
    }
    void Click(Point at) {
        stage->time += 1;
        stage->Click(at);
        Settle();
    }
    // The buttons of the rail, from the top, while they are as high as they can be.
    Rect Rail() const { return stage->scene.Layers()[1]->Bounds(); }
    Point RailButton(int index) const { return {Rail().Center().x, Rail().y + 6 + 29 + static_cast<float>(index) * (58 + 2)}; }
    // Where it says itself that a button is, by the id of its panel.
    Point OnRail(const std::wstring& id) const {
        for (const auto& [button, at] : desk->RailPlaces())
            if (button == id) return at;
        return {-1, -1};
    }
    std::vector<std::wstring> RailNow() const {
        std::vector<std::wstring> ids;
        for (const auto& [id, at] : desk->RailPlaces()) ids.push_back(id);
        return ids;
    }
    std::vector<std::wstring> RailKept() { return LoadRail(state.Section(L"overlay")).value_or(std::vector<std::wstring>{L"never"}); }
    // The list of all panels, which is opened if it is not.
    AllPanels::Place Listed(const std::wstring& id) {
        if (!stage->scene.Popup()) Click(OnRail(L"all"));
        for (const auto& place : desk->ListPlaces())
            if (place.id == id) return place;
        return {};
    }
    Point Chevron(const Recorder& p) const { return {Bounds(p).Right() - 6 - 28 - 2 - 14, Bounds(p).y + 20}; }
    Point CloseButton(const Recorder& p) const { return {Bounds(p).Right() - 6 - 14, Bounds(p).y + 20}; }
    std::vector<Placed> Places(const Screen& screen = kFullHd) { return LoadPlaces(state.Section(L"overlay"), screen); }
    Placed PlaceOf(const wchar_t* id, const Screen& screen = kFullHd) {
        for (const Placed& p : Places(screen))
            if (p.id == id) return p;
        return {};
    }
    std::vector<std::wstring> Open() { return LoadOpen(state.Section(L"overlay")).value_or(std::vector<std::wstring>{L"never"}); }
};

using Ids = std::vector<std::wstring>;

}  // namespace

TEST(DeskTheRailOpensAndClosesPanels) {
    DeskStage s;
    CHECK(s.Open() == Ids{L"never"});
    s.Show();
    s.Click(s.RailButton(0));
    CHECK(s.a->Since(true) == "SVr" && s.Bounds(*s.a) == (Rect{100, 12, 360, 400}));
    CHECK(s.Open() == Ids{L"a"});
    s.Click(s.RailButton(1));
    CHECK(s.Bounds(*s.b) == (Rect{472, 12, 400, 300}));
    CHECK((s.Open() == Ids{L"a", L"b"}));
    s.Click(s.RailButton(0));
    CHECK(s.a->Since(true) == "vs" && s.b->Since() == "SV");
    CHECK(s.Open() == Ids{L"b"});
    CHECK(s.away == 0);
    // It opens where it was.
    s.Click(s.RailButton(0));
    CHECK(s.Bounds(*s.a) == (Rect{100, 12, 360, 400}));
}

// The gear of the settings is the last button, whatever order the panels were added in, and All is above it.
TEST(DeskTheSettingsAreAtTheBottomOfTheRail) {
    DeskStage s;
    Recorder* gear = s.Add({.id = L"settings", .title = Str::Settings, .glyph = 0xE713, .intent = Intent::Settings, .size = {380, 300}});
    Recorder* watch = s.Add({.id = L"w", .title = Str::LiveSources, .glyph = 0xE718, .intent = Intent::Watch, .size = {300, 200}, .onRail = true});
    s.Restart();
    s.Show();
    CHECK((s.RailNow() == Ids{L"a", L"b", L"c", L"w", L"all", L"settings"}));
    for (int i = 0; i < 4; ++i) CHECK(s.desk->RailPlaces()[i].second == s.RailButton(i));
    s.Click(s.OnRail(L"settings"));
    CHECK(s.desk->IsOpen(*gear) && !s.desk->IsOpen(*watch));
    s.Click(s.RailButton(3));
    CHECK(s.desk->IsOpen(*watch));
}

// The buttons come closer together on a lower screen, and then the last panels stay out, still chosen: a higher screen has
// them again. Where each button is, the desk says itself.
TEST(DeskTheRailFitsOnLowScreens) {
    DeskStage s;
    for (int i = 4; i <= 13; ++i)
        s.Add({.id = std::to_wstring(i), .title = Str::Widgets, .glyph = 0xE718, .intent = i < 8 ? Intent::Control : i < 10 ? Intent::Watch : Intent::Settings, .size = {200, 140}, .least = {200, 140}, .onRail = true});
    s.Add({.id = L"settings", .title = Str::Settings, .glyph = 0xE713, .intent = Intent::Settings, .size = {200, 140}, .least = {200, 140}});
    s.Restart();
    const struct {
        Screen screen;
        size_t panels;
        float height;  // of a button
    } kinds[] = {{{1920, 1080, 96}, 13, 58}, {{960, 540, 96}, 7, 53}, {{2560, 1440, 144}, 13, 58}, {{1920, 1080, 192}, 7, 53}, {{800, 600, 96}, 8, 53}, {{1366, 768, 96}, 11, 53}};
    for (const auto& kind : kinds) {
        s.Show(kind.screen);
        const Rect rail = s.Rail();
        CHECK(rail.y >= kMargin - 0.5f && rail.Bottom() <= kind.screen.InDips().h - kMargin + 0.5f);
        const auto places = s.desk->RailPlaces();
        CHECK(places.size() == kind.panels + 2 && places.front().first == L"a" && places.back().first == L"settings" && places[kind.panels].first == L"all");
        for (size_t i = 0; i + 1 < places.size(); ++i) CHECK(places[i + 1].second.y - places[i].second.y >= kind.height + 1);
        for (const auto& [id, at] : places) {
            s.stage->scene.PointerMove(at);
            const ui::View* button = s.stage->scene.HoveredView();
            CHECK(button && std::fabs(button->Bounds().h - kind.height) < 1 && std::fabs(button->WindowBounds().Center().y - at.y) < 0.6f);
        }
        s.Click(places[5].second);
        CHECK(s.desk->IsOpen(*s.panels.Find(places[5].first)));
        s.desk->Close(*s.panels.Find(places[5].first));
        CHECK(s.RailKept() == Ids{L"never"});  // looking at a small screen changes nothing
        s.Hide();
    }
}

namespace {

// Every text of the labels and tips in the scene.
std::vector<std::wstring> Words(ui::Scene& scene) {
    std::vector<std::wstring> words;
    const auto walk = [&](const auto& self, ui::View& v) -> void {
        if (const auto* label = dynamic_cast<ui::Label*>(&v)) words.push_back(label->Text());
        if (!v.Tip().empty()) words.push_back(v.Tip());
        for (const auto& child : v.Children()) self(self, *child);
    };
    for (const auto& layer : scene.Layers()) walk(walk, layer->Root());
    return words;
}
size_t Count(ui::Scene& scene, const std::wstring& text) {
    const std::vector<std::wstring> words = Words(scene);
    return static_cast<size_t>(std::count(words.begin(), words.end(), text));
}

}  // namespace

// Another language from the settings: the rail and the title bars say it at once, and what was open stays open, its views
// made anew in the new words. A word for the rail where the title is too long for it, with the title as its tip.
TEST(DeskSaysItAgainInAnotherLanguage) {
    DeskStage s;
    Recorder* mixer = s.Add({.id = L"v", .title = Str::AppVolume, .railName = Str::RailAppVolume, .glyph = 0xE767, .size = {300, 300}, .onRail = true});
    s.Restart();
    s.Show();
    s.desk->Open(*s.a);
    s.desk->Open(*mixer);
    s.Settle();
    // Two title bars, and the tip of the one that is 「音量」 on the rail.
    CHECK(Count(s.stage->scene, L"应用音量") == 3 && Count(s.stage->scene, L"关闭") == 2 && !Count(s.stage->scene, L"App volume"));
    s.a->Since();
    mixer->Since();
    SetLanguage(Language::English);
    s.desk->Retell();
    s.Settle();
    CHECK(s.a->Since() == "vV" && mixer->Since() == "vV" && s.b->Since().empty());
    // Two title bars and the tip of "Volume" on the rail.
    CHECK(Count(s.stage->scene, L"App volume") == 3 && Count(s.stage->scene, L"Close") == 2 && !Count(s.stage->scene, L"应用音量"));
    CHECK(s.desk->IsOpen(*s.a) && s.desk->IsOpen(*mixer) && s.Bounds(*s.a).w == 360);
    s.desk->Open(*s.b);
    s.Settle();
    CHECK(s.desk->IsOpen(*s.b) && Count(s.stage->scene, L"Sound history") == 1);
    // While the overlay is away there is nothing to tell; the next time it comes it speaks the new language.
    s.Hide();
    SetLanguage(Language::Chinese);
    s.desk->Retell();
    s.Show();
    CHECK(Count(s.stage->scene, L"应用音量") == 3 && !Count(s.stage->scene, L"App volume"));
}

// What dims the screen is the layer at the back, and the background says how dark it is: at once, and the next time too.
TEST(DeskTheVeilIsAsDarkAsItIsTold) {
    DeskStage s;
    s.Show();
    const auto veil = [&] { return s.stage->scene.Layers().front()->Fill(); };
    CHECK(veil() == ui::Black(LookOf(Background::Dim).veil));
    s.desk->SetVeil(0.3f);
    CHECK(veil() == ui::Black(0.3f));
    s.Hide();
    s.desk->SetVeil(0.2f);
    CHECK(s.stage->scene.Layers().empty());
    s.Show();
    CHECK(veil() == ui::Black(0.2f));
}

TEST(DeskTheRailBringsACoveredPanelForward) {
    DeskStage s;
    s.Show();
    s.desk->Open(*s.a);
    s.desk->Open(*s.b);
    s.Settle();
    s.Drag({524, 30}, {224, 130});  // b over a
    s.a->Since(), s.b->Since();
    s.Click(s.RailButton(0));
    CHECK(s.a->Since().empty());
    CHECK(s.stage->scene.Layers().back().get() == s.LayerOf(*s.a));
    CHECK(s.Places().back().id == L"a");
    s.Click(s.RailButton(0));  // nothing covers it now
    CHECK(s.a->Since() == "vs");
}

TEST(DeskPanelsThatWereOpenedAloneStepAsideForEachOther) {
    DeskStage s;
    s.Show();
    for (int i : {0, 0, 1}) s.Click(s.RailButton(i));
    CHECK(s.Bounds(*s.b) == (Rect{100, 12, 400, 300}));
    s.Drag({499, 100}, {559, 100});  // wider
    s.Click(s.RailButton(0));        // its place is taken
    CHECK(s.Bounds(*s.b) == (Rect{100, 12, 460, 300}) && s.Bounds(*s.a) == (Rect{572, 12, 360, 400}));
    s.Click(s.RailButton(1));
    s.Click(s.RailButton(0));
    s.Click(s.RailButton(0));
    s.Click(s.RailButton(1));
    CHECK(s.Bounds(*s.b) == (Rect{100, 12, 460, 300}) && s.Bounds(*s.a) == (Rect{572, 12, 360, 400}));
    s.Drag({624, 30}, {624, 60});  // a little lower, so that both title bars are seen: that is the user's choice
    s.Click(s.RailButton(1));
    s.Drag({624, 60}, {182, 100});
    const Rect chosen = s.Bounds(*s.a);
    s.Click(s.RailButton(1));
    CHECK(s.Bounds(*s.a) == chosen && s.Bounds(*s.b) == (Rect{100, 12, 460, 300}));
}

TEST(DeskPanelsRunFromTheStartToTheEndWhetherSeenOrNot) {
    DeskStage s;
    s.Show();
    s.desk->Open(*s.a);
    s.desk->Open(*s.c);
    s.Hide();
    CHECK(s.a->Since() == "SVv" && s.a->running);
    CHECK(s.stage->scene.Layers().empty() && s.stage->Still());
    s.Show();
    s.Hide();
    CHECK(s.a->Since() == "Vv");
    s.Restart();
    CHECK(s.a->Since() == "sS" && s.c->running && !s.b->running);
    CHECK((s.Open() == Ids{L"a", L"c"}));
    s.desk.reset();
    CHECK(!s.a->running && !s.c->running);
    CHECK((s.Open() == Ids{L"a", L"c"}));  // SoundHUD's end closes no panel
}

TEST(DeskDraggingIsFollowedAndRememberedWhenItEnds) {
    DeskStage s;
    s.Show();
    s.desk->Open(*s.a);
    s.Settle();
    const std::string before = json::Dump(s.state.Root());
    s.stage->Drawn();
    s.Press({224, 30});
    s.DragTo({224, 30}, {724, 330});
    CHECK(s.Bounds(*s.a) == (Rect{600, 312, 360, 400}));
    for (const auto& layer : s.stage->scene.Layers()) CHECK(layer->Dirty().Empty());  // moved, not drawn
    CHECK(json::Dump(s.state.Root()) == before);
    s.stage->scene.PointerUp({724, 330});
    CHECK(s.PlaceOf(L"a").bounds == (Rect{600, 312, 360, 400}));
    s.Restart();
    s.Show();
    CHECK(s.Bounds(*s.a) == (Rect{600, 312, 360, 400}));
}

TEST(DeskGuidesAreThereOnlyWhileAPanelIsHeld) {
    DeskStage s;
    s.Show();
    s.desk->Open(*s.a);
    s.desk->Open(*s.b);
    s.Settle();
    s.Drag({524, 30}, {924, 600});  // b somewhere else
    const size_t layers = s.stage->scene.Layers().size();
    s.Press({924, 600});
    s.DragTo({924, 600}, {528, 600});  // its left at 476, four from a gap beside a... which it is below
    s.DragTo({528, 600}, {156, 600});  // its left at 104: the room's edge, and in line with a
    s.stage->Run(0.1);  // it came there fast, and has stopped
    CHECK(s.Bounds(*s.b).x == 100);
    CHECK(s.stage->scene.Layers().size() == layers + 2);
    CHECK(s.stage->scene.Layers().back()->Fill().has_value());
    s.stage->scene.PointerUp({156, 600});
    CHECK(s.stage->scene.Layers().size() == layers);
}

// Past the screen's edge and let go there: it glides back inside, and that is what is remembered.
TEST(DeskADroppedPanelComesBackInside) {
    DeskStage s;
    s.Show();
    s.desk->Open(*s.a);
    s.Settle();
    s.Press({224, 30});
    s.DragTo({224, 30}, {1900, 1070});
    CHECK(s.Bounds(*s.a).x == 1776);
    s.stage->scene.PointerUp({1900, 1070});
    CHECK(s.PlaceOf(L"a").bounds == (Rect{1548, 668, 360, 400}));
    // Taken again on the way: from where it is seen.
    s.stage->time += 0.02;
    const double now = s.stage->time;
    const float seen = s.LayerOf(*s.a)->X().At(now);
    CHECK(seen > 1548 && seen < 1776);
    s.stage->scene.PointerDown({1700, 690});
    CHECK(std::fabs(s.Bounds(*s.a).x - seen) <= 1);
    s.stage->scene.PointerUp({1700, 690});
    CHECK(s.Bounds(*s.a) == (Rect{1548, 668, 360, 400}));
}

TEST(DeskResizingIsRememberedAndStopsAtTheLeast) {
    DeskStage s;
    s.Show();
    s.desk->Open(*s.a);
    s.Settle();
    s.Drag({462, 414}, {724, 600});
    CHECK(s.Bounds(*s.a) == (Rect{100, 12, 622, 586}));
    s.Drag({724, 600}, {124, 20});
    CHECK(s.Bounds(*s.a) == (Rect{100, 12, 240, 140}));
    CHECK(s.PlaceOf(L"a").bounds == (Rect{100, 12, 240, 140}));
    CHECK(s.a->Since() == "SV");  // the same view all along
}

TEST(DeskAFoldedPanelHasNoViewAndKeepsItsHeight) {
    DeskStage s;
    s.Show();
    s.desk->Open(*s.b);
    s.Settle();
    CHECK(s.b->Since(true) == "SVrrrr");  // at once, and then every tenth of a second
    Layer* layer = s.LayerOf(*s.b);
    s.Click(s.Chevron(*s.b));
    CHECK(s.b->Since() == "v" && s.b->running);
    CHECK(layer->Bounds().h == PanelFrame::kTitleHeight && layer->Bounds().w == 400);
    CHECK(s.PlaceOf(L"b").collapsed && s.PlaceOf(L"b").bounds.h == 300);
    CHECK(s.stage->Still());  // nothing to refresh
    // Moved as a bar, and made wider.
    s.Drag({224, 30}, {624, 1010});
    s.Drag({layer->Bounds().Right() + 2, layer->Bounds().y + 24}, {layer->Bounds().Right() + 52, layer->Bounds().y + 24});
    CHECK(layer->Bounds().w == 450 && s.PlaceOf(L"b").bounds.h == 300);
    const Rect bar = layer->Bounds();
    s.Restart();
    s.Show();
    CHECK(s.b->Since() == "sS");  // still folded up
    layer = s.stage->scene.Layers().back().get();
    CHECK(layer->Bounds() == bar);
    // Near the bottom there is no room to unfold downwards. It comes up, and goes back where it was.
    s.stage->time += 1;
    s.stage->Click({bar.x + 100, bar.y + 20});
    s.stage->Click({bar.x + 100, bar.y + 20});
    s.Settle();
    CHECK(s.b->Since() == "V" && s.Bounds(*s.b) == (Rect{bar.x, 1068 - 300, 450, 300}));
    s.Click(s.Chevron(*s.b));
    CHECK(layer->Bounds() == bar);
}

TEST(DeskOpeningAFoldedPanelUnfoldsIt) {
    DeskStage s;
    s.Show();
    s.desk->Open(*s.a);
    s.Settle();
    s.Click(s.Chevron(*s.a));
    CHECK(!s.a->viewed);
    s.Click(s.RailButton(0));
    CHECK(s.a->viewed && s.Bounds(*s.a).h == 400);
    s.Click(s.Chevron(*s.a));
    s.desk->Open(*s.a);
    s.Settle();
    CHECK(s.a->viewed);
}

// Quickly, again and again, with everything still on its way.
TEST(DeskFoldingInAHurryEndsWhereItShould) {
    DeskStage s;
    s.Show();
    s.desk->Open(*s.a);
    s.Settle();
    Layer* layer = s.LayerOf(*s.a);
    const Point chevron = s.Chevron(*s.a);
    for (int i = 0; i < 7; ++i) {
        s.stage->Click(chevron);
        s.stage->Run(0.03 + 0.01 * i);
    }
    s.Settle();
    CHECK(!s.a->viewed && layer->Bounds() == (Rect{100, 12, 360, PanelFrame::kTitleHeight}));
    s.stage->Click(chevron);
    s.Settle();
    CHECK(s.a->viewed && layer->Bounds() == (Rect{100, 12, 360, 400}));
}

TEST(DeskTheLastTouchedPanelIsInFront) {
    DeskStage s;
    s.Show();
    for (Recorder* p : {s.a, s.b, s.c}) s.desk->Open(*p);
    s.Settle();
    const auto front = [&] { return s.stage->scene.Layers().back().get(); };
    CHECK(front() == s.LayerOf(*s.c));
    s.Click(s.a->slider->WindowBounds().Center());  // anywhere in it
    CHECK(front() == s.LayerOf(*s.a));
    Ids order;
    for (const Placed& p : s.Places()) order.push_back(p.id);
    CHECK((order == Ids{L"b", L"c", L"a"}));
    s.Restart();
    s.Show();
    CHECK(front() == s.LayerOf(*s.a));
}

TEST(DeskEscPutsADraggedPanelBack) {
    DeskStage s;
    s.Show();
    s.desk->Open(*s.a);
    s.Settle();
    CHECK(!s.desk->Escape());
    s.Press({224, 30});
    s.DragTo({224, 30}, {724, 330});
    CHECK(s.desk->Escape());
    // The button is still down. The pointer goes on, the panel does not.
    s.DragTo({724, 330}, {924, 500});
    s.stage->scene.PointerUp({924, 500});
    s.Settle();
    CHECK(s.Bounds(*s.a) == (Rect{100, 12, 360, 400}) && s.PlaceOf(L"a").bounds == (Rect{100, 12, 360, 400}));
    CHECK(!s.desk->Escape());
}

// One layer of its own, and something open that has to close first.
struct Visitor : Guests {
    ui::Scene* scene = nullptr;
    Layer* layer = nullptr;
    Screen screen;
    POINT origin{};
    int open = 0;
    std::string log;

    void Come(ui::Scene& s, const Screen& on, POINT at) override {
        log += 'c';
        scene = &s;
        layer = &s.AddLayer();
        screen = on, origin = at;
    }
    void Move(const Screen& on, POINT at) override { log += 'm', screen = on, origin = at; }
    void Go() override { log += 'g', layer = nullptr; }
    bool Dismiss() override { return open && open--; }
};

TEST(DeskGuestsComeAndGoWithIt) {
    DeskStage s;
    Visitor guest;
    s.desk->SetGuests(&guest);
    s.desk->Open(*s.a);
    CHECK(guest.log.empty());
    s.stage->scene.Resize(kFullHd.InDips(), 1);
    s.desk->Show(kFullHd, {-1920, 0});
    CHECK(guest.log == "c" && guest.scene == &s.stage->scene && guest.screen == kFullHd && guest.origin.x == -1920);
    // Over what dims the screen, and under the rail and the panels.
    CHECK(s.stage->scene.Layers()[1].get() == guest.layer && s.stage->scene.Layers().back().get() == s.LayerOf(*s.a));
    s.desk->MoveTo({2560, 1440, 144}, {0, 0});
    CHECK(guest.log == "cm" && guest.screen.dpi == 144 && guest.origin.x == 0);
    s.Hide();
    CHECK(guest.log == "cmg" && s.stage->scene.Layers().empty());
    s.desk.reset();
}

TEST(DeskWhatAGuestHasOpenClosesBeforeTheOverlay) {
    DeskStage s;
    Visitor guest;
    s.desk->SetGuests(&guest);
    s.Show();
    guest.open = 2;
    CHECK(s.desk->Escape());
    s.Click({1000, 900});
    CHECK(s.away == 0 && guest.open == 0);
    CHECK(!s.desk->Escape());
    s.Click({1000, 900});
    CHECK(s.away == 1);
    s.desk.reset();
}

TEST(DeskAClickOnNothingAsksToLeave) {
    DeskStage s;
    s.Show();
    s.desk->Open(*s.a);
    s.Settle();
    s.Click({1000, 900});
    CHECK(s.away == 1);
    s.Click({300, 300});
    s.Click({94, 300});  // between the rail and the panel, which can be grabbed from there
    CHECK(s.away == 1);
}

// The hotkey while a slider, or a panel, is in the hand.
TEST(DeskLeavingInTheMiddleOfADrag) {
    DeskStage s;
    s.Show();
    s.desk->Open(*s.a);
    s.Settle();
    const Point on = s.a->slider->WindowBounds().Center();
    s.Press(on);
    s.DragTo(on, {on.x + 50, on.y});
    s.a->Since();
    s.desk->Leave(0.09f);
    s.DragTo({on.x + 50, on.y}, {on.x + 90, on.y});
    s.stage->scene.PointerUp({on.x + 90, on.y});
    s.Settle();
    s.desk->Clear();
    CHECK(s.a->Since() == "v");

    s.Show();
    s.Press({224, 30});
    s.DragTo({224, 30}, {724, 330});
    s.desk->Leave(0.09f);
    s.Show();  // again, before it has gone
    s.stage->scene.PointerUp({724, 330});
    CHECK(s.Bounds(*s.a) == (Rect{100, 12, 360, 400}));
    CHECK(s.a->Since() == "VvV");
}

TEST(DeskAPanelCanCloseWhileItIsHeld) {
    DeskStage s;
    s.Show();
    s.desk->Open(*s.a);
    s.Settle();
    s.Press({224, 30});
    s.DragTo({224, 30}, {424, 200});
    s.desk->Close(*s.a);
    s.DragTo({424, 200}, {624, 200});
    s.stage->scene.PointerUp({624, 200});
    s.Settle();
    CHECK(s.a->Since() == "SVvs" && s.stage->Still());
}

// Another resolution, another scaling, a small screen and back: everything inside, and the first arrangement as
// it was.
TEST(DeskAnotherScreenAndBack) {
    DeskStage s;
    s.Show();
    for (Recorder* p : {s.a, s.b, s.c}) s.desk->Open(*p);
    s.Settle();
    s.Drag({224, 30}, {1724, 800});
    s.Click(s.Chevron(*s.c));
    const std::vector<Placed> before = s.Places();
    const Rect a = s.Bounds(*s.a), b = s.Bounds(*s.b);
    for (const Screen& screen : {Screen{1366, 768, 120}, Screen{3840, 2160, 192}, Screen{1080, 1920, 96}, Screen{640, 480, 96}}) {
        s.stage->scene.Resize(screen.InDips(), screen.Scale());
        s.desk->MoveTo(screen);
        s.Settle();
        const Rect room = RoomOn(screen.InDips());
        for (const Recorder* p : {s.a, s.b}) CHECK(room.Outset(1).Contains(s.Bounds(*p)) && !s.Bounds(*p).Empty());
        CHECK(s.Places() == before);
    }
    // Changed on a small one, which then has an arrangement of its own.
    const Screen laptop{1366, 768, 96};
    s.stage->scene.Resize(laptop.InDips(), laptop.Scale());
    s.desk->MoveTo(laptop);
    s.Settle();
    const Rect was = s.Bounds(*s.b);
    s.Drag({was.x + 250, was.y + 20}, {was.x + 300, was.y + 120});  // c lies over its left half
    CHECK(s.PlaceOf(L"b", laptop).bounds == was.Offset({50, 100}));
    s.stage->scene.Resize(kFullHd.InDips(), 1);
    s.desk->MoveTo(kFullHd);
    s.Settle();
    CHECK(s.Places() == before && s.Bounds(*s.a) == a && s.Bounds(*s.b) == b && !s.c->viewed);
    CHECK(s.a->Since() == "SV");  // the panels themselves noticed nothing
}

TEST(DeskPanelsOfAnotherVersionStayOpenInTheFile) {
    DeskStage s;
    overlay::SaveOpen(s.state.Section(L"overlay"), {L"later", L"a"});
    s.Restart();
    CHECK(s.a->running);
    s.Show();
    s.desk->Open(*s.b);
    s.desk->Close(*s.a);
    CHECK((s.Open() == Ids{L"later", L"b"}));
}

TEST(DeskWithoutPanelsOnlyDimsTheScreen) {
    Store state;
    Panels none;
    Stage stage(1, {1920, 1080});
    Desk desk(stage.scene, state, none);
    desk.StartPanels();
    desk.Show(kFullHd);
    stage.Run(0.3);
    CHECK(stage.scene.Layers().size() == 1);
    desk.Leave(0);
    desk.Clear();
    CHECK(stage.scene.Layers().empty() && stage.Still());
}

// The samples, as the overlay uses them.
TEST(DeskTheSamplePanelsKeepTheirSettings) {
    Store settings, state;
    NoNotices notices;
    FakeShell shell;
    Services services{settings, state, notices, shell};
    Panels panels;
    RegisterSamplePanels(services, panels);
    Stage stage(1, {1920, 1080});
    Desk desk(stage.scene, state, panels);
    desk.StartPanels();
    desk.Show(kFullHd);
    for (const auto& p : panels.All()) desk.Open(*p);
    stage.Run(1);
    CHECK(desk.IsOpen(*panels.Find(L"sample.recorder")));
    stage.Click({100 + 14 + 150, 12 + 40 + 16});  // the middle one of three
    CHECK(state.Root()[L"panels"][L"sample.settings"][L"style"].AsInt(-1) == 1);
    desk.StopPanels();
}

// ---- what the user does with the rail

TEST(DeskTheListOfAllPanelsOpensAndClosesThem) {
    DeskStage s;
    Recorder* other = s.Add({.id = L"o", .title = Str::Timers, .glyph = 0xE916, .intent = Intent::Control, .size = {300, 200}});
    s.Add({.id = L"settings", .title = Str::Settings, .glyph = 0xE713, .intent = Intent::Settings, .size = {300, 200}});
    s.Restart();
    s.Show();
    CHECK((s.RailNow() == Ids{L"a", L"b", L"c", L"all", L"settings"}));
    int listed = 0;
    s.desk->onListed = [&] { ++listed; };
    s.Click(s.OnRail(L"all"));
    CHECK(s.stage->scene.Popup() && listed == 1);
    // Every panel but the settings, by what it is for, beside the rail and level with All.
    Ids ids;
    for (const auto& place : s.desk->ListPlaces()) ids.push_back(place.id);
    CHECK((ids == Ids{L"a", L"o", L"b", L"c"}));
    const Rect list = s.stage->scene.Popup()->Bounds();
    CHECK(list.x == s.Rail().Right() + 8 && std::fabs(list.Bottom() - (s.OnRail(L"all").y + 29)) < 1);
    // A name opens its panel, on the rail or not, and the list is done.
    s.Click(s.Listed(L"o").line);
    CHECK(s.desk->IsOpen(*other) && !s.stage->scene.Popup() && (s.RailNow() == Ids{L"a", L"b", L"c", L"all", L"settings"}));
    s.Click(s.Listed(L"o").line);
    CHECK(!s.desk->IsOpen(*other) && !s.stage->scene.Popup());
    // Pressed on All, dragged to a line and let go there.
    const Point all = s.OnRail(L"all");
    s.Press(all);
    s.stage->Run(0.2);
    const Point line = s.desk->ListPlaces()[2].line;
    s.DragTo(all, line);
    s.stage->scene.PointerUp(line);
    s.Settle();
    CHECK(s.desk->IsOpen(*s.b) && !s.stage->scene.Popup());
    // All again, a click outside and Esc only close it.
    for (int way = 0; way < 3; ++way) {
        s.Listed(L"a");
        CHECK(s.stage->scene.Popup());
        if (way == 2) CHECK(s.desk->Escape());
        else s.Click(way ? Point{1800, 900} : all);
        s.Settle();
        CHECK(!s.stage->scene.Popup() && s.away == 0 && s.desk->Shown());
    }
    CHECK(!s.desk->Escape() && s.RailKept() == Ids{L"never"});
}

TEST(DeskAStarPutsAPanelOnTheRailAndTakesItOff) {
    DeskStage s;
    s.Add({.id = L"o", .title = Str::Timers, .glyph = 0xE916, .intent = Intent::Control, .size = {300, 200}});
    s.Restart();
    s.Show();
    int changed = 0;
    s.desk->onRailChanged = [&] { ++changed; };
    s.desk->Open(*s.a);
    s.Settle();
    const auto tip = [&](const wchar_t* id) {
        s.stage->scene.PointerMove(s.Listed(id).star);
        const ui::View* star = s.stage->scene.HoveredView();
        return star ? star->Tip() : L"";
    };
    CHECK(tip(L"a") == Tr(Str::RemoveFromRail) && tip(L"o") == Tr(Str::ShowOnRail));
    // The tip is seen over the list.
    s.stage->Run(0.6);
    CHECK(Count(s.stage->scene, Tr(Str::ShowOnRail)) == 2 && s.stage->scene.Layers().back().get() != s.stage->scene.Popup());
    s.Click(s.Listed(L"a").star);
    CHECK(s.stage->scene.Popup() && (s.RailNow() == Ids{L"b", L"c", L"all"}) && (s.RailKept() == Ids{L"b", L"c"}) && changed == 1);
    CHECK(s.desk->IsOpen(*s.a) && s.a->running);  // what is off the rail goes on
    s.Click(s.Listed(L"o").star);
    CHECK((s.RailKept() == Ids{L"b", L"c", L"o"}));
    s.Click(s.Listed(L"a").star);  // back where it was
    CHECK((s.RailKept() == Ids{L"a", L"b", L"c", L"o"}) && (s.RailNow() == Ids{L"a", L"b", L"c", L"o", L"all"}));
    for (const wchar_t* id : {L"a", L"b", L"c", L"o"}) s.Click(s.Listed(id).star);
    // None is a choice like any other.
    CHECK(s.RailKept().empty() && s.RailNow() == Ids{L"all"} && s.stage->scene.Popup());
    s.Hide();
    s.Restart();
    s.Show();
    CHECK(s.RailNow() == Ids{L"all"} && s.Rail().h == 70);
    s.Click(s.Listed(L"b").star);
    CHECK((s.RailNow() == Ids{L"b", L"all"}));
}

// The rail grows and shrinks with its buttons: in every frame of it all of them are inside, and it ends where it should.
TEST(DeskTheRailGlidesToItsNewSize) {
    DeskStage s;
    s.Show();
    const float high = s.Rail().h;
    const auto glide = [&](const wchar_t* star) {
        const Point at = s.Listed(star).star;
        s.stage->time += 1;
        const float from = s.Rail().h;
        s.stage->Click(at);
        int frames = 0;
        for (; s.stage->scene.WantsFrame() && frames < 100; ++frames) {
            s.stage->Run(0.01);
            const ui::View& rail = s.stage->scene.Layers()[1]->Root();
            for (const auto& button : rail.Children()) CHECK(rail.LocalBounds().Outset(1).Contains(button->Bounds()));
        }
        CHECK(frames > 5 && frames < 40 && s.Rail().h != from);
        CHECK(std::fabs(s.Rail().Center().y - 540) < 1);
    };
    glide(L"a");
    CHECK(ui::Near(s.Rail().h, high - 60));
    glide(L"b");
    glide(L"a");
    glide(L"b");
    CHECK(ui::Near(s.Rail().h, high) && (s.RailNow() == Ids{L"a", L"b", L"c", L"all"}));
    // Where the desk says a button is, it is.
    s.desk->Escape();
    s.Settle();
    for (const auto& [id, at] : s.desk->RailPlaces()) {
        s.stage->scene.PointerMove(at);
        CHECK(s.stage->scene.HoveredView() && s.stage->scene.HoveredView()->WindowBounds().Center() == at);
    }
}

TEST(DeskAFullRailTakesNoMore) {
    DeskStage s;
    for (int i = 4; i <= 12; ++i) s.Add({.id = std::to_wstring(i), .title = Str::Widgets, .glyph = 0xE718, .intent = Intent::Watch, .size = {200, 140}, .least = {200, 140}, .onRail = i < 9});
    s.Restart();
    const Screen low{960, 540, 96};
    s.Show(low);
    // Eight are chosen, one more than there is room for.
    CHECK(s.RailNow().size() == 8 + 1 && s.RailNow()[7] == L"8");
    const auto tip = [&](const wchar_t* id) {
        s.stage->scene.PointerMove(s.Listed(id).star);
        return s.stage->scene.HoveredView()->Tip();
    };
    s.desk->Escape();
    s.Hide();
    const Screen lower{960, 480, 96};
    s.Show(lower);
    CHECK(s.RailNow().size() == 7 + 1);
    CHECK(tip(L"7") == Tr(Str::RemoveFromRail) && tip(L"8") == Tr(Str::NoRoomOnScreen) && tip(L"9") == Tr(Str::RailFull));
    const Rect list = s.stage->scene.Popup()->Bounds();
    CHECK(list.y >= 8 && list.Bottom() <= 472);
    s.Click(s.Listed(L"9").star);
    CHECK(s.RailKept() == Ids{L"never"} && s.stage->scene.Popup());  // nothing happens, and the list stays
    s.Click(s.Listed(L"a").star);
    CHECK(tip(L"8") == Tr(Str::RemoveFromRail) && tip(L"9") == Tr(Str::RailFull));
    s.Click(s.Listed(L"8").star);
    CHECK(tip(L"9") == Tr(Str::ShowOnRail) && tip(L"a") == Tr(Str::ShowOnRail));
    s.Click(s.Listed(L"9").star);
    CHECK((s.RailKept() == Ids{L"b", L"c", L"4", L"5", L"6", L"7", L"9"}) && tip(L"a") == Tr(Str::RailFull));
}

TEST(DeskAButtonOfTheRailIsDraggedToAnotherPlace) {
    DeskStage s;
    s.Add({.id = L"d", .title = Str::Widgets, .glyph = 0xE718, .intent = Intent::Watch, .size = {200, 140}, .least = {200, 140}, .onRail = true});
    s.Add({.id = L"settings", .title = Str::Settings, .glyph = 0xE713, .intent = Intent::Settings, .size = {200, 140}, .least = {200, 140}});
    overlay::SaveRail(s.state.Section(L"overlay"), {L"a", L"later", L"b", L"c", L"d"});
    s.Restart();
    s.Show();
    CHECK((s.RailNow() == Ids{L"a", L"b", L"c", L"d", L"all", L"settings"}));
    int changed = 0;
    s.desk->onRailChanged = [&] { ++changed; };
    const Point a = s.OnRail(L"a"), c = s.OnRail(L"c");
    // A hand that shakes clicks, also to the side.
    s.Press(a);
    s.DragTo(a, a + Point{20, 4});
    s.stage->scene.PointerUp(a + Point{20, 4});
    s.Settle();
    CHECK(s.desk->IsOpen(*s.a) && changed == 0);
    s.desk->Close(*s.a);
    s.a->Since();
    // Down to the third place: the others make way meanwhile, and it is there when the hand opens.
    s.Press(a);
    s.DragTo(a, {a.x, c.y - 10});
    CHECK((s.RailNow() == Ids{L"b", L"c", L"a", L"d", L"all", L"settings"}));
    s.Settle();
    CHECK(s.RailKept()[0] == L"a" && changed == 0);  // not yet
    s.stage->scene.PointerUp({a.x, c.y - 10});
    s.Settle();
    CHECK((s.RailKept() == Ids{L"b", L"later", L"c", L"a", L"d"}) && changed == 1);
    CHECK(s.OnRail(L"a") == c && s.OnRail(L"b") == a && s.a->Since().empty() && !s.desk->IsOpen(*s.a) && s.stage->Still());
    s.Click(c);
    CHECK(s.desk->IsOpen(*s.a));
    // Nothing goes below the line, and what is below it stays there.
    s.Drag(s.OnRail(L"b"), {a.x, 1070});
    CHECK((s.RailNow() == Ids{L"c", L"a", L"d", L"b", L"all", L"settings"}));
    s.Drag(s.OnRail(L"settings"), a);
    CHECK((s.RailNow() == Ids{L"c", L"a", L"d", L"b", L"all", L"settings"}) && changed == 2 && !s.desk->IsOpen(*s.panels.Find(L"settings")));
    // To another place and back again is no change.
    s.Press(a);
    s.DragTo(a, c);
    s.DragTo(c, a);
    s.stage->scene.PointerUp(a);
    s.Settle();
    CHECK(changed == 2 && !s.desk->IsOpen(*s.c));
    s.Hide();
    s.Restart();
    s.Show();
    CHECK((s.RailNow() == Ids{L"c", L"a", L"d", L"b", L"all", L"settings"}));
}

TEST(DeskAButtonOfTheRailGoesBackWhenTheDragIsBrokenOff) {
    for (const char* how : {"esc", "lost", "screen", "words", "leave"}) {
        DeskStage s;
        s.Show();
        const Point a = s.OnRail(L"a"), b = s.OnRail(L"b");
        s.Press(a);
        s.DragTo(a, {a.x, b.y + 5});
        CHECK((s.RailNow() == Ids{L"b", L"a", L"c", L"all"}));
        const std::string way = how;
        const Screen other{1366, 768, 120};
        if (way == "esc") CHECK(s.desk->Escape());
        if (way == "lost") s.stage->scene.PointerLost();
        if (way == "screen") s.stage->scene.Resize(other.InDips(), other.Scale()), s.desk->MoveTo(other);
        if (way == "words") s.desk->Retell();
        if (way == "leave") s.Hide();
        s.Settle();
        s.stage->scene.PointerMove(b);
        s.stage->scene.PointerUp(b);
        s.Settle();
        CHECK(s.RailKept() == Ids{L"never"} && !s.desk->IsOpen(*s.a) && !s.desk->IsOpen(*s.b));
        if (way == "leave") continue;
        CHECK((s.RailNow() == Ids{L"a", L"b", L"c", L"all"}) && s.desk->Shown() && s.away == 0);
        s.Click(s.OnRail(L"a"));
        CHECK(s.desk->IsOpen(*s.a));
    }
}

TEST(DeskTheListClosesWhenTheScreenOrTheLanguageChanges) {
    for (const int way : {0, 1, 2}) {
        DeskStage s;
        s.Show();
        s.Listed(L"a");
        const Screen other{3840, 2160, 192};
        if (way == 0) s.stage->scene.Resize(other.InDips(), other.Scale()), s.desk->MoveTo(other);
        if (way == 1) s.desk->MoveTo(kFullHd, {1920, 0});  // a monitor like this one
        if (way == 2) s.desk->Retell();
        CHECK(!s.stage->scene.Popup() && s.desk->ListPlaces().empty());
        s.Settle();
        s.Click(s.Listed(L"b").line);
        CHECK(s.desk->IsOpen(*s.b));
        s.Listed(L"a");
        s.Hide();
        CHECK(s.desk->ListPlaces().empty() && s.stage->scene.Layers().empty());
    }
}

// Panels this SoundHUD does not have are not shown and not forgotten.
TEST(DeskTheRailOfAnotherVersionKeepsItsPanels) {
    DeskStage s;
    overlay::SaveRail(s.state.Section(L"overlay"), {L"later", L"c", L"a", L"settings"});
    s.Restart();
    s.Show();
    CHECK((s.RailNow() == Ids{L"c", L"a", L"all"}));
    s.Click(s.Listed(L"c").star);
    CHECK((s.RailKept() == Ids{L"later", L"a", L"settings"}));
    s.Click(s.Listed(L"b").star);
    CHECK((s.RailKept() == Ids{L"later", L"a", L"settings", L"b"}) && (s.RailNow() == Ids{L"a", L"b", L"all"}));
}
