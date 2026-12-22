#include "features/panels/scenes_panel.h"

#include "painted.h"
#include "panel_stage.h"
#include "scenes_bench.h"

using namespace soundhud;

namespace {

// The panel over the three scenes of the bench.
struct PanelOver : Bench {
    std::unique_ptr<Panel> panel = MakeScenesPanel(services, at.scenes);
    std::unique_ptr<PanelStage> stage = std::make_unique<PanelStage>(*panel);

    std::vector<ui::Tile*> Tiles() { return FindViews<ui::Tile>(*stage->content); }
    std::vector<std::wstring> Says() { return Texts(*stage->content); }
    ui::Pressable& Plus() {
        ui::View& tiles = *FindViews<ui::ScrollView>(*stage->content)[0]->Content().Children()[0];
        return dynamic_cast<ui::Pressable&>(*tiles.Children().back());
    }
    ui::IconButton& Way() { return *FindView<ui::IconButton>(*stage->bar); }
    ui::DropDown* Which() { return FindView<ui::DropDown>(*stage->bar); }
    std::vector<ui::Toggle*> Switches() { return FindViews<ui::Toggle>(*stage->content); }
    ui::Button& Update() { return *FindView<ui::Button>(*stage->content); }
    // Beside it: another picture on the left, Remove on the right.
    ui::View& Beside(size_t i) { return *Update().Parent()->Children()[i]; }
    void Press(const ui::View& view) {
        stage->Click(view);
        at.Run();
        stage->scene.Layout();
    }
};

}  // namespace

TEST(ScenesPanelTurnsThemOnAndOff) {
    PanelOver p;
    CHECK(p.Says() == (std::vector<std::wstring>{L"Night", L"Party", L"Work"}) && p.Tiles().size() == 3);
    for (const ui::Tile* t : p.Tiles()) CHECK(t->GetMark() == ui::Tile::Mark::None);
    CHECK(p.Tiles()[0]->Tip() == L"WH-1000XM5 40%, Realtek(R) Audio, Microphone: Muted, 3 apps" && p.Tiles()[2]->Tip() == L"2 apps");
    // It is marked at once, and not when all of it has been done.
    p.stage->Click(*p.Tiles()[0]);
    CHECK(p.Tiles()[0]->GetMark() == ui::Tile::Mark::Chosen);
    p.at.Run();
    CHECK(p.at.Output() == L"headphones");
    p.Press(*p.Tiles()[1]);
    CHECK(p.Tiles()[1]->GetMark() == ui::Tile::Mark::Chosen && p.Tiles()[0]->GetMark() == ui::Tile::Mark::None && p.scenes().On() == L"party");
    p.Press(*p.Tiles()[1]);
    CHECK(p.Tiles()[1]->GetMark() == ui::Tile::Mark::None && p.scenes().On().empty() && p.at.Output() == L"speakers");
}

TEST(ScenesPanelShowsWhichOneIsOn) {
    ui::InEveryLook({0x0078D4, 0xE81123, 0xFFB900}, [] {
        PanelOver p;
        p.Press(*p.Tiles()[1]);
        p.stage->scene.PointerLeave();
        p.stage->Run(0.3);
        const ui::Painted picture(p.stage->scene);
        const ui::theme::Surfaces& s = ui::theme::Surface();
        for (size_t i = 0; i < 3; ++i) {
            const ui::Rect r = p.Tiles()[i]->WindowBounds(), icon{r.x + 12, r.y + 10, 24, 24};
            const ui::Color body = picture.At({r.x - 4, r.Center().y});
            CHECK(picture.Has(r, body, i == 1 ? s.chosen : s.control, i == 1 ? s.chosenEdge : s.controlEdge));
            const int inked = picture.Count(icon, ui::Readable(ui::theme::Accent().bright, s.chosen));
            CHECK(i == 1 ? inked > 15 : inked == 0);
        }
    });
}

TEST(ScenesPanelMakesOneOfTheMoment) {
    PanelOver p;
    CHECK(p.Plus().Tip() == L"Add scene");
    p.Press(p.Plus());
    CHECK(p.Says() == (std::vector<std::wstring>{L"Meeting", L"Game", L"Music", L"Movie", L"Night", L"Work", L"Streaming"}));
    CHECK(p.Way().Tip() == L"Back" && !p.Which());
    p.Press(p.Way());
    CHECK(p.Says().size() == 3 && p.scenes().All().size() == 3);
    p.Press(p.Plus());
    p.Press(*p.Tiles()[4]);
    CHECK(p.at.Until([&] { return p.scenes().All().size() == 4; }));
    p.stage->scene.Layout();
    CHECK(p.Says() == (std::vector<std::wstring>{L"Night", L"Party", L"Work", L"Night 2"}));
    CHECK(p.scenes().Find(L"night-2")->output->device.id == L"speakers");
}

TEST(ScenesPanelChangesWhatASceneHas) {
    PanelOver p;
    CHECK(p.Way().Tip() == L"Edit");
    p.Go(L"party");
    p.Press(p.Way());
    // The one that is on is the one that is meant.
    CHECK(p.Which() && p.Which()->Text() == L"Party" && p.Switches().size() == 5);
    CHECK(p.Says() == (std::vector<std::wstring>{L"Output device", L"Realtek(R) Audio", L"Master volume", L"90%", L"Input device", L"Microphone", L"Unmuted", L"App volume", L"2 apps"}));
    CHECK(p.Switches()[0]->On() && p.Switches()[1]->On() && !p.Switches()[2]->On() && p.Switches()[3]->On() && p.Switches()[4]->On());

    const auto line = [&](size_t i) { return FindViews<ui::Label>(*p.Switches()[i]->Parent())[1]->Text(); };
    // Off and on again is as before, although the device is at another volume by now.
    p.at.system->SetVolume(L"speakers", 0.3f);
    p.Press(*p.Switches()[1]);
    CHECK(!p.scenes().Find(L"party")->volume && line(1).empty());
    p.Press(*p.Switches()[1]);
    CHECK(Near(p.scenes().Find(L"party")->volume->volume, 0.9f) && line(1) == L"90%");
    // One that it has never had is as things are now.
    p.Press(*p.Switches()[2]);
    CHECK(line(2) == L"WH-1000XM5" && p.scenes().Find(L"party")->input->device.id == L"headset");

    p.Press(p.Update());
    CHECK(p.at.Until([&] { return p.Update().Text() == L"Updated"; }) && line(1) == L"30%");
    for (int i = 0; i < 200 && p.Update().Text() == L"Updated"; ++i) p.stage->Step();
    CHECK(p.Update().Text() == L"Update to current");

    p.Press(p.Beside(0));
    CHECK(p.Tiles().size() == 7 && p.Tiles()[2]->GetMark() == ui::Tile::Mark::Selected);
    p.Press(*p.Tiles()[1]);
    CHECK(p.Which() && p.scenes().Find(L"party")->Glyph() == 0xE7FC && p.scenes().Find(L"party")->Label() == L"Party");
    p.Press(p.Way());
    CHECK(p.Says() == (std::vector<std::wstring>{L"Night", L"Party", L"Work"}));
}

TEST(ScenesPanelRemovesOne) {
    PanelOver p;
    p.Go(L"party");
    p.Press(p.Way());
    CHECK(p.Beside(2).Tip() == L"Remove");
    p.Press(p.Beside(2));
    CHECK(p.Says() == (std::vector<std::wstring>{L"Night", L"Work"}) && p.scenes().On().empty());
    p.Press(p.Way());
    p.Press(p.Beside(2));
    p.Press(p.Way());
    p.Press(p.Beside(2));
    // Without any there is nothing to edit.
    CHECK(p.Says().empty() && !FindView<ui::IconButton>(*p.stage->bar));
}

TEST(ScenesPanelOfASceneWithNothingInIt) {
    PanelOver p;
    p.settings.Set(L"scenes", json::Parse(R"([{"id": "odd", "volume": "loud"}])").value_or(json::Value()));
    p.panel->Refresh();
    p.stage->scene.Layout();
    CHECK(p.Says() == (std::vector<std::wstring>{L"odd"}) && p.Tiles()[0]->Tip().empty());
    p.Press(p.Way());
    for (const ui::Toggle* t : p.Switches()) CHECK(!t->On());
    CHECK(!p.Update().Enabled());
    // Nothing that somebody has written goes by looking at it.
    CHECK(json::Dump(p.settings.Root()).find("\"volume\": \"loud\"") != std::string::npos);
}

TEST(ScenesPanelListensToNothingWhileNoSceneIsOn) {
    PanelOver p;
    CHECK(p.at.Until([&] { return p.Listeners() == 0; }));
    p.stage->Hide();
    p.at.Run();
    CHECK(p.at.Until([&] { return p.Listeners() == 0; }));
}

// Names that are cut short have all of it for a tip, and the tiles of the ready ones are cut in no language.
TEST(ScenesPanelHasRoomForTheReadyNames) {
    for (const Language language : {Language::English, Language::Chinese}) {
        PanelOver p;
        const SpeakingIn speaking(language);
        for (const ui::Size size : {p.panel->Info().size, p.panel->Info().least}) {
            p.stage = nullptr;
            p.stage = std::make_unique<PanelStage>(*p.panel, size, 1.0f);
            p.Press(p.Plus());
            for (const ui::Label* label : FindViews<ui::Label>(*p.stage->content)) CHECK(!label->Trimmed());
            p.stage->Click(p.Way());
            p.stage->Click(p.Way());
            for (const ui::Label* label : FindViews<ui::Label>(*p.stage->content)) CHECK(!label->Trimmed() || label->Text().find(L"1000XM5") != std::wstring::npos || label->Text().find(L"Realtek") != std::wstring::npos);
        }
    }
}

TEST(ScenesPanelGoesWithTheLook) {
    for (const bool editing : {false, true}) {
        ui::GoesWithTheLook([&](const auto& scene) {
            PanelOver p;
            p.Press(*p.Tiles()[1]);
            if (editing) p.Press(p.Way());
            p.stage->scene.PointerLeave();
            p.stage->Run(0.5);
            scene(p.stage->scene);
        });
    }
}
