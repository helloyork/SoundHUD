// The panel in which the wheel is arranged, with made-up pointers. What it does to a wheel is in sectors_tests.cpp.
#include "features/panels/wheel_panel.h"

#include <algorithm>
#include <cmath>

#include "check.h"
#include "overlay/desk.h"
#include "painted.h"
#include "panel_stage.h"
#include "scenes_bench.h"
#include "wheel/paint.h"

using namespace soundhud;

namespace {

struct At : Bench {
    explicit At(WheelIds ids = DefaultSectors(), float scale = 1, std::optional<ui::Size> size = {}) {
        json::Value all = json::Value::Array();
        for (const std::wstring& id : ids) all.Append(id);
        settings.Section(L"wheel").Set(L"sectors", all);
        sectors = std::make_shared<Sectors>(settings);
        panel = MakeWheelPanel(services, sectors, at.scenes);
        Open(scale, size);
    }
    void Open(float scale = 1, std::optional<ui::Size> size = {}) {
        stage = nullptr;  // the view that was, before the next is made
        stage = std::make_unique<PanelStage>(*panel, size.value_or(panel->Info().size), scale);
        stage->scene.Resize({960, 600}, scale);  // room for the card, with the scenes
        stage->scene.Layout();
    }

    // So far from the middle of the ring, towards the middle of a sector, with the ring as large as the panel lets it be.
    ui::Point Point(int sector, float away = 106) const {
        const ui::Rect r = stage->content->WindowBounds();
        const float wide = std::min(std::min(r.w - 28, r.h - 14), 300.0f), k = wide / 300;
        const float angle = sector * 6.2831853f / static_cast<float>(sectors->Ids().size());
        return {r.x + r.w / 2 + away * k * std::sin(angle), r.y + (r.h - 14) / 2 - away * k * std::cos(angle)};
    }
    void Click(int sector) { stage->Click(Point(sector)), stage->Run(0.3); }
    void ClickPlus() { stage->Click(Point(0, 0)), stage->Run(0.3); }

    ui::View* Card() const { return stage->scene.Popup() ? &stage->scene.Popup()->Root() : nullptr; }
    std::vector<ui::ListRow*> Cells() const { return Card() ? FindViews<ui::ListRow>(*Card()) : std::vector<ui::ListRow*>{}; }
    std::vector<std::wstring> Names() const { return Card() ? Texts(*Card()) : std::vector<std::wstring>{}; }
    bool Offers(const std::wstring& name) const { return std::ranges::count(Names(), name) == 1; }
    void Choose(const std::wstring& name) {
        for (ui::ListRow* cell : Cells())
            if (Texts(*cell).front() == name) {
                stage->Click(*cell);
                stage->Run(0.3);
                return;
            }
        CHECK(!"there is no such line on the card");
    }
    // A press, and some moves on the way to there. The button stays down.
    void Carry(ui::Point from, ui::Point to) {
        stage->scene.PointerMove(from);
        stage->scene.PointerDown(from);
        for (int i = 1; i <= 10; ++i) {
            stage->scene.PointerMove({from.x + (to.x - from.x) * i / 10, from.y + (to.y - from.y) * i / 10});
            stage->Step();
        }
    }
    void LetGo(ui::Point where) { stage->scene.PointerUp(where), stage->Run(0.2); }

    ui::Button* Reset() const { return FindView<ui::Button>(*stage->bar); }  // null while it is not there
    const WheelIds& Ids() const { return sectors->Ids(); }

    std::shared_ptr<Sectors> sectors;
    std::unique_ptr<Panel> panel;
    std::unique_ptr<PanelStage> stage;
};

const WheelIds kFour{L"output", L"solo", L"who", L"mic.mute"};

}  // namespace

TEST(WheelPanelIsInTheGroupOfTheSettings) {
    const At a;
    CHECK(a.panel->Info().id == L"wheel" && Tr(a.panel->Info().title) == L"Wheel" && a.panel->Info().glyph == 0xEB05);
    CHECK(a.panel->Info().intent == Intent::Settings && !a.panel->Info().onRail && !a.panel->Info().openAtFirst);
    // The whole ring, as large as on the screen, with the usual room round it.
    CHECK(a.panel->Info().size.w == 328 && a.panel->Info().size.h == 354);
}

TEST(WheelPanelAClickOpensEveryFunctionThereIs) {
    for (const float scale : {1.0f, 1.5f}) {
        At a(DefaultSectors(), scale);
        a.Click(0);
        // Nineteen, three scenes and Remove.
        CHECK(a.Cells().size() == 23 && a.Names().back() == L"Remove" && a.Offers(L"Night") && a.Offers(L"Party") && a.Offers(L"Work"));
        int here = 0;
        for (const ui::ListRow* cell : a.Cells()) here += cell->Current();
        CHECK(here == 1 && a.Cells().front()->Current());
        // Beside it: nothing has happened.
        a.stage->Click({4, 4});
        a.stage->Run(0.3);
        CHECK(!a.Card() && a.sectors->AreDefault());
        // The present one: nothing either.
        a.Click(0);
        a.Choose(L"Output");
        CHECK(!a.Card() && a.sectors->AreDefault());
    }
}

TEST(WheelPanelAnotherFunctionIsThereAtOnce) {
    for (const float scale : {1.0f, 1.5f}) {
        At a(kFour, scale);
        for (const auto& [sector, name] : {std::pair{0, L"A/B"}, {1, L"Timed mute"}, {3, L"Night"}}) {
            a.Click(sector);
            a.Choose(name);
        }
        CHECK((a.Ids() == WheelIds{L"ab", L"mute.timed", L"who", L"scene.night"}));
        CHECK(ReadSectors(a.settings.Root()) == a.Ids());
        // One that is elsewhere on the wheel swaps.
        a.Click(0);
        a.Choose(L"Sound history");
        CHECK((a.Ids() == WheelIds{L"who", L"mute.timed", L"ab", L"scene.night"}));
    }
}

TEST(WheelPanelThePlusAddsUpToEight) {
    At a(kFour, 1.5f);
    a.ClickPlus();
    CHECK(a.Cells().size() == 18 && !a.Offers(L"Solo") && !a.Offers(L"Remove") && a.Offers(L"Input"));  // 19 and 3 without 4
    for (const wchar_t* name : {L"Input", L"Next", L"Overlay", L"Party"}) {
        if (!a.Card()) a.ClickPlus();
        a.Choose(name);
    }
    CHECK((a.Ids() == WheelIds{L"output", L"solo", L"who", L"mic.mute", L"input", L"media.next", L"overlay", L"scene.party"}));
    a.ClickPlus();
    CHECK(!a.Card());  // there is none any more
}

TEST(WheelPanelRemovesDownToTwo) {
    At a(kFour);
    a.Click(1);
    a.Choose(L"Remove");
    CHECK((a.Ids() == WheelIds{L"output", L"who", L"mic.mute"}));
    a.Click(2);
    a.Choose(L"Remove");
    CHECK((a.Ids() == WheelIds{L"output", L"who"}));
    a.Click(1);
    CHECK(a.Card() && !a.Offers(L"Remove"));
    a.Choose(L"Solo");
    CHECK((a.Ids() == WheelIds{L"output", L"solo"}));
}

TEST(WheelPanelASectorDraggedOntoAnotherSwaps) {
    for (const float scale : {1.0f, 1.5f}) {
        At a(DefaultSectors(), scale);
        a.Carry(a.Point(2), a.Point(6));
        CHECK(a.sectors->AreDefault());  // not before it is let go of
        a.LetGo(a.Point(6));
        CHECK(a.Ids() == Swapped(DefaultSectors(), 2, 6) && !a.Card());
        // A hand that clicks moves a little without meaning it.
        const ui::Point from = a.Point(1), by{from.x + 3, from.y + 1};
        a.Carry(from, by);
        a.LetGo(by);
        CHECK(a.Card() != nullptr);
    }
}

TEST(WheelPanelADragThatEndsNowhereHasNotHappened) {
    for (const float scale : {1.0f, 1.5f}) {
        At a(kFour, scale);
        for (const ui::Point to : {a.Point(2, 160), a.Point(2, 400), a.Point(0, 0), a.Point(3, 50), a.Point(0, 80)}) {
            a.Carry(a.Point(0), to);
            a.LetGo(to);
            CHECK(a.Ids() == kFour && !a.Card());
        }
        // Esc, and the hand goes on and lets go over another one.
        a.Carry(a.Point(0), a.Point(2));
        CHECK(a.stage->scene.Escape());
        CHECK(!a.stage->scene.Escape());  // the next one is for somebody else
        a.stage->scene.PointerMove(a.Point(1));
        a.LetGo(a.Point(1));
        CHECK(a.Ids() == kFour && !a.Card());
        // The system takes the mouse away.
        a.Carry(a.Point(0), a.Point(2));
        a.stage->scene.PointerLost();
        a.LetGo(a.Point(2));
        CHECK(a.Ids() == kFour && !a.Card());
    }
}

TEST(WheelPanelSaysWhatCanBeDoneWithoutWords) {
    At a(kFour);
    a.stage->scene.PointerMove(a.Point(1));
    CHECK(a.stage->scene.CurrentCursor() == ui::Cursor::Move && a.stage->scene.HoveredView()->Tip() == L"Change");
    a.stage->scene.PointerMove(a.Point(0, 0));
    CHECK(a.stage->scene.CurrentCursor() == ui::Cursor::Arrow && a.stage->scene.HoveredView()->Tip() == L"Add");
    CHECK(Texts(*a.stage->content).empty());
    // All of a sector is the sector, not only where its symbol is.
    a.stage->Click(a.Point(1, 144));
    CHECK(a.Card() != nullptr);
}

TEST(WheelPanelResetAndUndo) {
    At a;
    CHECK(!a.Reset());
    a.Click(0);
    a.Choose(L"Input");
    const WheelIds mine = a.Ids();
    a.stage->Step();
    CHECK(a.Reset() && a.Reset()->Text() == L"Reset");
    a.stage->Click(*a.Reset());
    CHECK(a.sectors->AreDefault() && a.Reset() && a.Reset()->Text() == L"Undo" && !a.settings.Root().Find(L"wheel"));
    a.stage->Step();
    a.stage->Click(*a.Reset());
    CHECK(a.Ids() == mine && a.Reset()->Text() == L"Reset");
    // Something else is changed: there is nothing to undo any more.
    a.stage->Step();
    a.stage->Click(*a.Reset());
    a.Carry(a.Point(0), a.Point(1));
    a.LetGo(a.Point(1));
    CHECK(a.Reset() && a.Reset()->Text() == L"Reset");
    // Nor once the panel has been out of sight.
    a.stage->Step();
    a.stage->Click(*a.Reset());
    CHECK(a.Reset());
    a.Open();
    CHECK(!a.Reset() && a.sectors->AreDefault());
}

TEST(WheelPanelUnknownAndDoubleOnesStay) {
    const WheelIds strange{L"who", L"output.next", L"who", L"scene.gone"};
    At a(strange);
    CHECK(a.Ids() == strange);
    a.Click(1);
    for (const ui::ListRow* cell : a.Cells()) CHECK(!cell->Current());
    a.stage->scene.ClosePopup();
    a.Click(3);
    a.Choose(L"Solo");
    CHECK((a.Ids() == WheelIds{L"who", L"output.next", L"who", L"solo"}));
    // And one alone, which the panel would not leave: there is nothing to swap with.
    At one({L"who"});
    one.Carry(one.Point(0), {one.Point(0).x, one.Point(0).y + 30});
    CHECK(!one.stage->scene.Escape() && one.stage->scene.CurrentCursor() == ui::Cursor::Arrow);
    one.LetGo(one.Point(0));
    CHECK(one.Card() && !one.Offers(L"Remove"));
    one.stage->scene.ClosePopup();
    one.ClickPlus();
    one.Choose(L"Solo");
    CHECK((one.Ids() == WheelIds{L"who", L"solo"}));
}

TEST(WheelPanelFollowsTheScenes) {
    At a({L"scene.night", L"who"});
    a.Click(0);
    CHECK(a.Offers(L"Night") && !a.Offers(L"Movie"));
    // Renamed, while the card is open: one that says something else does not stay.
    a.scenes().SetIcon(L"night", Icon(L"movie"));
    a.stage->Run(0.3);
    CHECK(!a.Card());
    a.Click(0);
    CHECK(a.Offers(L"Movie") && !a.Offers(L"Night"));
    a.stage->scene.ClosePopup();
    // One comes on: that is nothing to the card.
    a.Click(1);
    a.scenes().TurnOn(L"quiet", kWindow);
    a.at.Run();
    CHECK(a.Card() != nullptr);
    a.stage->scene.ClosePopup();
    a.scenes().Add(Icon(L"game"));
    CHECK(a.at.Until([&] { return a.scenes().Find(L"game").has_value(); }));
    a.at.Run();
    a.Click(1);
    CHECK(a.Offers(L"Game"));
    a.stage->scene.ClosePopup();
    a.scenes().Remove(L"night", kWindow);
    a.at.Run();
    CHECK((a.Ids() == WheelIds{L"scene.night", L"who"}));  // it keeps its place, as on the wheel
    a.Click(0);
    CHECK(!a.Offers(L"Movie"));
    a.Choose(L"Game");
    CHECK(a.Ids()[0] == L"scene." + a.scenes().All().back().id);
    // Out of sight, with the card open.
    a.Click(0);
    a.stage->Hide();
    a.scenes().Remove(L"party", kWindow);
    a.sectors->Reset();
}

TEST(WheelPanelSpeaksTheOtherLanguageWhileItIsOpen) {
    Bench b;
    const auto sectors = std::make_shared<Sectors>(b.settings);
    Panels panels;
    panels.Add(MakeWheelPanel(b.services, sectors, b.at.scenes));
    ui::Scene scene;
    double time = 1;
    scene.clock = [&time] { return time; };
    overlay::Screen screen{1280, 720, 96};
    scene.Resize(screen.InDips(), screen.Scale());
    overlay::Desk desk(scene, b.state, panels);
    desk.Show(screen);
    desk.Open(*panels.Find(L"wheel"));
    scene.Layout();
    sectors->Set(Swapped(sectors->Ids(), 0, 1));
    const auto says = [&](const wchar_t* text) {
        for (const auto& layer : scene.Layers())
            if (Says(layer->Root(), text)) return true;
        return false;
    };
    const auto reset = [&] {
        for (const auto& layer : scene.Layers())
            for (const ui::Button* button : FindViews<ui::Button>(layer->Root())) return button->Text();
        return std::wstring();
    };
    CHECK(says(L"Wheel") && reset() == L"Reset");
    {
        SpeakingIn chinese(Language::Chinese);
        desk.Retell();
        scene.Layout();
        CHECK(says(L"轮盘") && reset() == L"恢复默认");
    }
    // Esc with a sector in the hand is for that sector, and not for the overlay.
    const auto frame = std::ranges::find_if(scene.Layers(), [](const auto& l) { return Says(l->Root(), L"轮盘"); });
    CHECK(frame != scene.Layers().end());
    const ui::Rect at = (*frame)->Bounds();
    const ui::Point top{at.x + at.w / 2, at.y + 40 + 44}, below{at.x + at.w / 2, at.y + 40 + 256};
    scene.PointerMove(top), scene.PointerDown(top), scene.PointerMove(below);
    CHECK(desk.Escape());
    scene.PointerUp(below);
    CHECK(sectors->Ids() == Swapped(DefaultSectors(), 0, 1));
    CHECK(!desk.Escape());
}

// The whole ring, smaller, and everything where it looks to be.
TEST(WheelPanelInLittleRoom) {
    for (const float scale : {1.0f, 1.25f, 2.0f}) {
        At a(DefaultSectors(), scale, ui::Size{252, 278});
        a.Carry(a.Point(0), a.Point(4));
        a.LetGo(a.Point(4));
        CHECK(a.Ids() == Swapped(DefaultSectors(), 0, 4));
        a.stage->Click(a.Point(3, 146));
        CHECK(a.Card() != nullptr);
        a.stage->scene.ClosePopup();
        a.stage->Run(0.3);
        a.stage->Click(a.Point(3, 154));
        CHECK(!a.Card());
        // More room than it needs: as large as on the screen, in the middle.
        At large(kFour, scale, ui::Size{600, 500});
        large.stage->Click(large.Point(1, 148));
        CHECK(large.Card() != nullptr);
    }
}

// Without scenes all of the card is in sight on the lowest screen there is, wherever the panel is.
TEST(WheelPanelTheCardFitsALowScreen) {
    for (const Language language : {Language::English, Language::Chinese}) {
        SpeakingIn speaking(language);
        Bench b;
        b.settings.Set(L"scenes", json::Value::Array());
        const auto sectors = std::make_shared<Sectors>(b.settings);
        const auto panel = MakeWheelPanel(b.services, sectors, b.at.scenes);
        PanelStage stage(*panel);
        stage.scene.Resize({960, 540}, 1);
        const ui::Rect r = stage.content->WindowBounds();
        stage.Click({r.x + r.w / 2, r.y + 44});
        CHECK(stage.scene.Popup() != nullptr);
        if (!stage.scene.Popup()) continue;
        const auto* list = FindView<ui::ScrollView>(stage.scene.Popup()->Root());
        CHECK(list->Content().GetSize().h <= list->GetSize().h + 0.5f);
        for (const ui::ListRow* cell : FindViews<ui::ListRow>(stage.scene.Popup()->Root())) CHECK(cell->Tip().empty());  // no name is cut short
    }
}

// With the card of the functions open, on which the present one has the accent.
TEST(WheelPanelGoesWithTheLook) {
    ui::GoesWithTheLook([](const auto& scene) {
        At a;
        a.Click(0);
        CHECK(a.Card());
        a.stage->scene.PointerLeave();
        a.stage->Run(0.5);
        scene(a.stage->scene);
    });
}
