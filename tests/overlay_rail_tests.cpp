// What is on the rail for a screen, and what becomes of its list of panels.
#include <string>
#include <vector>

#include "check.h"
#include "overlay/desk.h"
#include "overlay/geometry.h"
#include "overlay/layouts.h"
#include "overlay/rail_plan.h"
#include "painted.h"
#include "panel_stage.h"
#include "ui/geometry.h"
#include "ui_stage.h"

using namespace soundhud;
using namespace soundhud::overlay;

namespace {

RailPlan On(const Screen& screen, int chosen) { return PlanRail(chosen, 2, screen.InDips().h - 2 * kMargin, screen.Scale()); }
bool Close(float a, float b, float by = 0.02f) { return std::fabs(a - b) <= by; }

// Nothing but a button on the rail.
struct OnTheRail : Panel {
    OnTheRail(Services& services, const wchar_t* id, wchar_t glyph) : Panel(services, {.id = id, .title = Str::Scenes, .glyph = glyph, .size = {300, 200}, .least = {200, 120}, .onRail = true}) {}
    std::unique_ptr<ui::View> CreateView() override { return std::make_unique<ui::Column>(); }
    void DestroyView() override {}
};

// The panels that this SoundHUD has.
bool IsKnown(const std::wstring& id) { return id.size() == 1; }

}  // namespace

// How many of the panels are seen, and how high a button is, on the screens there are.
TEST(RailShowsAsManyPanelsAsFitWithTheirNames) {
    const struct {
        Screen screen;
        int chosen, shown;
        float button;
    } kinds[] = {
        {{1920, 1080, 96}, 8, 8, 58},   {{1920, 1080, 96}, 13, 13, 58},  {{2560, 1440, 144}, 13, 13, 58}, {{3840, 2160, 192}, 13, 13, 58},
        {{1366, 768, 96}, 8, 8, 58},    {{1366, 768, 96}, 13, 11, 53},   {{1280, 720, 96}, 8, 8, 58},     {{1280, 720, 96}, 13, 10, 54},
        {{1920, 1080, 144}, 13, 10, 54}, {{800, 600, 96}, 8, 8, 53},      {{960, 540, 96}, 8, 7, 53},      {{1920, 1080, 192}, 8, 7, 53},
        {{960, 540, 96}, 3, 3, 58},     {{800, 600, 96}, 0, 0, 58},
    };
    for (const auto& kind : kinds) {
        const RailPlan plan = On(kind.screen, kind.chosen);
        CHECK(plan.panels == kind.shown && plan.fixed == 2);
        CHECK(std::fabs(plan.button - kind.button) < 1);
        CHECK(plan.height <= kind.screen.InDips().h - 2 * kMargin + 0.02f);
    }
}

// For every height and scale: what is below the line is always there, nothing overlaps, everything is on whole pixels, and
// there is no room left for one more.
TEST(RailPlanHoldsForEveryHeight) {
    for (const float scale : {1.0f, 1.25f, 1.5f, 1.75f, 2.0f, 2.5f, 3.0f}) {
        for (int height = 150; height <= 1400; height += 7) {
            const float room = static_cast<float>(height);
            const auto whole = [scale](float dips) { return Close(dips * scale, std::round(dips * scale), 0.03f); };
            int last = 0;
            for (int chosen = 0; chosen <= 13; ++chosen) {
                const RailPlan p = PlanRail(chosen, 2, room, scale);
                CHECK(p.panels <= chosen && p.Buttons() == p.panels + 2 && p.button >= 49.5f && p.button <= 58.5f);
                CHECK(whole(p.button) && whole(p.height) && whole(p.Top(p.panels)));
                if (p.panels) CHECK(p.height <= room + 0.02f);
                for (int i = 0; i + 1 < p.Buttons(); ++i) CHECK(p.Top(i + 1) >= p.Top(i) + p.button + 1);
                CHECK(Close(p.Top(p.Buttons() - 1) + p.button + p.around, p.height));
                CHECK((p.line > 0) == (p.panels > 0));
                if (p.line > 0) CHECK(whole(p.LineTop()) && p.LineTop() > p.Top(p.panels - 1) + p.button + 4 && p.LineTop() + p.line < p.Top(p.panels) - 4);
                // What is on it with fewer chosen is still on it with more, and only the last stay out.
                CHECK(p.panels >= last && (p.panels == chosen || p.panels == last));
                last = p.panels;
            }
        }
    }
}

TEST(RailAButtonInTheHandTakesAPlaceWhenItIsClearlyThere) {
    CHECK(PlaceInHand(2.4f, 2, 8) == 2 && PlaceInHand(2.59f, 2, 8) == 2 && PlaceInHand(2.61f, 2, 8) == 3);
    CHECK(PlaceInHand(2.45f, 3, 8) == 3 && PlaceInHand(2.39f, 3, 8) == 2);  // and not back again at once
    CHECK(PlaceInHand(7.0f, 0, 8) == 7 && PlaceInHand(0.0f, 7, 8) == 0 && PlaceInHand(9.0f, 3, 4) == 3 && PlaceInHand(0, 0, 1) == 0);
}

TEST(RailMovesPanelsAndLeavesOthersWhereTheyAre) {
    const PanelIds ids{L"a", L"later", L"b", L"c", L"sooner", L"d"};
    CHECK((Reordered(ids, IsKnown, 0, 2) == PanelIds{L"b", L"later", L"c", L"a", L"sooner", L"d"}));
    CHECK((Reordered(ids, IsKnown, 3, 0) == PanelIds{L"d", L"later", L"a", L"b", L"sooner", L"c"}));
    CHECK(Reordered(ids, IsKnown, 1, 1) == ids && Reordered(ids, IsKnown, 0, 4) == ids && Reordered(ids, IsKnown, -1, 0) == ids);
    CHECK(Reordered({}, IsKnown, 0, 0).empty());
    CHECK((Without(ids, L"b") == PanelIds{L"a", L"later", L"c", L"sooner", L"d"}));
    CHECK(Without(ids, L"z") == ids);
}

// A star taken away by mistake and given back leaves everything as it was, also after several.
TEST(RailAPanelThatComesBackIsWhereItWas) {
    const PanelIds before{L"a", L"b", L"c", L"d"};
    CHECK(With(Without(before, L"b"), L"b", before) == before);
    CHECK(With(Without(before, L"d"), L"d", before) == before);
    for (const auto& [first, second] : {std::pair{L"b", L"c"}, {L"c", L"b"}}) {
        PanelIds ids = Without(Without(before, L"b"), L"c");
        CHECK(With(With(ids, first, before), second, before) == before);
    }
    CHECK((With(before, L"e", before) == PanelIds{L"a", L"b", L"c", L"d", L"e"}));
    CHECK(With(before, L"b", {}) == before);  // once is enough
    CHECK((With({}, L"b", before) == PanelIds{L"b"}));
}

TEST(OverlayRemembersWhatIsOnTheRail) {
    json::Value state = json::Value::Object();
    CHECK(!LoadRail(state));  // nothing was ever changed, which is not the same as an empty rail
    SaveRail(state, {});
    CHECK(LoadRail(*json::Parse(json::Dump(state))) && LoadRail(state)->empty());
    SaveRail(state, {L"who", L"later", L"volume"});
    CHECK(*LoadRail(*json::Parse(json::Dump(state))) == (PanelIds{L"who", L"later", L"volume"}));
    CHECK(*LoadRail(*json::Parse("{\"rail\": [\"who\", 7, \"\", \"who\", null, \"volume\", \"who\"]}")) == (PanelIds{L"who", L"volume"}));
    for (const char* broken : {"{\"rail\": \"who\"}", "{\"rail\": null}", "{\"rail\": {}}"}) CHECK(!LoadRail(*json::Parse(broken)));
}

// The icon of an open panel is in the accent colour, and its button has less of a fill than one that is pointed at; the others have
// neither. So it is while one is dragged.
TEST(RailShowsWhichPanelsAreOpen) {
    ui::InEveryLook({0x0078D4, 0xE81123, 0xFFB900}, [] {
        Surroundings around;
        Panels panels;
        for (const auto& [id, glyph] : {std::pair{L"a", wchar_t(0xE767)}, {L"b", wchar_t(0xE9D9)}, {L"c", wchar_t(0xEC57)}})
            panels.Add(std::make_unique<OnTheRail>(around.services, id, glyph));
        ui::Stage stage(1, {1280, 720});
        Desk desk(stage.scene, around.state, panels);
        desk.Show({1280, 720, 96});
        desk.Open(*panels.Find(L"b"));
        stage.Run(1);
        const ui::theme::Surfaces& s = ui::theme::Surface();
        const auto look = [&](size_t i, float down = 0) {
            const ui::Point at = desk.RailPlaces()[i].second;
            const ui::Rect icon{at.x - 12, at.y - 22 + down, 24, 24}, name{at.x - 30, at.y + 6 + down, 60, 18};
            const ui::Painted p(stage.scene);
            struct {
                float icon, name;  // how much colour there is in them
                ui::Color fill;
            } seen{p.MostColour(icon), p.MostColour(name), p.At({at.x - 28, at.y + down})};
            return seen;
        };
        const auto shut = look(0), open = look(1);
        CHECK(open.icon > 0.2f && shut.icon < 0.12f && look(2).icon < 0.12f);
        CHECK(open.name < 0.12f && shut.name < 0.12f);
        CHECK(Apart(open.fill, OnGround(shut.fill, s.rowHover)) < 0.012f);
        const ui::Point from = desk.RailPlaces()[0].second;
        stage.scene.PointerMove(from);
        stage.Run(0.3);
        CHECK(Apart(look(0).fill, OnGround(shut.fill, s.hover)) < 0.012f && Contrast(look(0).fill, open.fill) > 1.05f && look(0).icon < 0.12f);
        // One in the hand is over the others, and still says whether it is open.
        const ui::Point second = desk.RailPlaces()[1].second;
        stage.scene.PointerDown(second);
        for (int i = 1; i <= 20; ++i) stage.scene.PointerMove({second.x, second.y + i});
        stage.scene.Layout();
        CHECK(look(1, 20).icon > 0.2f && look(1, 20).name < 0.12f);
        stage.scene.PointerUp({second.x, second.y + 20});
    });
}
