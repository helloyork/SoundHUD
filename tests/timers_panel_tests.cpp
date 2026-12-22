#include "features/panels/timers_panel.h"

#include "check.h"
#include "painted.h"
#include "panel_stage.h"
#include "posted.h"
#include "timers_at.h"

using namespace soundhud;

namespace {

struct Bench {
    const UiThread ui;
    const SpeakingIn english{Language::English};
    Surroundings around;
    TimersAt at{around.services, around.state};
    std::unique_ptr<Panel> panel = MakeTimersPanel(around.services, at.timers);
    std::unique_ptr<PanelStage> stage = std::make_unique<PanelStage>(*panel);

    ui::View& Half(TimerKind kind) { return *stage->content->Children()[static_cast<size_t>(kind)]; }
    std::vector<std::wstring> Says(TimerKind kind) { return Texts(Half(kind)); }
    ui::Button& Button(TimerKind kind) { return *FindView<ui::Button>(Half(kind)); }
    // Shorter and longer, while they are there.
    std::vector<ui::IconButton*> Steps(TimerKind kind) { return FindViews<ui::IconButton>(Half(kind)); }
    void Press(const ui::View& view) {
        stage->Click(view);
        at.Pass(0);
        stage->scene.Layout();
    }
    void Pass(double seconds) {
        at.Pass(seconds);
        stage->scene.Layout();
    }
};

}  // namespace

TEST(TimersPanelChoosesTheMinutesOfEachTimer) {
    Bench b;
    CHECK(b.Says(TimerKind::Mute) == (std::vector<std::wstring>{L"Timed mute", L"15 min"}));
    CHECK(b.Says(TimerKind::Sleep) == (std::vector<std::wstring>{L"Sleep timer", L"30 min"}));
    CHECK(b.Steps(TimerKind::Mute).size() == 2 && b.Steps(TimerKind::Mute)[0]->Tip() == L"Shorter" && b.Steps(TimerKind::Mute)[1]->Tip() == L"Longer");

    b.Press(*b.Steps(TimerKind::Mute)[1]);
    CHECK(b.at.timers->Minutes(TimerKind::Mute) == 30 && b.Says(TimerKind::Mute)[1] == L"30 min" && b.Says(TimerKind::Sleep)[1] == L"30 min");
    for (int i = 0; i < 4; ++i) b.Press(*b.Steps(TimerKind::Mute)[0]);
    CHECK(b.at.timers->Minutes(TimerKind::Mute) == 5 && !b.Steps(TimerKind::Mute)[0]->Enabled() && b.Steps(TimerKind::Mute)[1]->Enabled());

    // The wheel turns them too, and stops at either end.
    const ui::Point over = b.Half(TimerKind::Sleep).WindowBounds().Center();
    b.stage->scene.PointerWheel(over, 1);
    CHECK(b.at.timers->Minutes(TimerKind::Sleep) == 45);
    b.stage->scene.PointerWheel(over, 20);
    CHECK(b.at.timers->Minutes(TimerKind::Sleep) == 120 && !b.Steps(TimerKind::Sleep)[1]->Enabled());
    b.stage->scene.PointerWheel(over, -0.5f);
    CHECK(b.at.timers->Minutes(TimerKind::Sleep) == 120);
    b.stage->scene.PointerWheel(over, -0.5f);
    CHECK(b.at.timers->Minutes(TimerKind::Sleep) == 90);
    CHECK(b.at.timers->Minutes(TimerKind::Mute) == 5);
}

TEST(TimersPanelStartsCountsAndCancels) {
    Bench b;
    CHECK(b.Button(TimerKind::Mute).Text() == L"Start");
    b.Press(b.Button(TimerKind::Mute));
    CHECK((*b.at.system)[L"speakers"].muted);
    CHECK(b.Says(TimerKind::Mute)[1] == L"15 min" && b.Steps(TimerKind::Mute).empty() && b.Button(TimerKind::Mute).Text() == L"Cancel");
    // The other one is as it was.
    CHECK(b.Steps(TimerKind::Sleep).size() == 2 && b.Button(TimerKind::Sleep).Text() == L"Start");
    b.Pass(5 * 60 + 1);
    CHECK(b.Says(TimerKind::Mute)[1] == L"9 min" || b.Says(TimerKind::Mute)[1] == L"10 min");
    b.Pass(9 * 60 + 10);
    CHECK(b.Says(TimerKind::Mute)[1].ends_with(L" s"));
    // The wheel changes nothing while it counts.
    b.stage->scene.PointerWheel(b.Half(TimerKind::Mute).WindowBounds().Center(), 1);
    CHECK(b.at.timers->Minutes(TimerKind::Mute) == 15);
    b.Press(b.Button(TimerKind::Mute));
    CHECK(!(*b.at.system)[L"speakers"].muted && b.Says(TimerKind::Mute)[1] == L"15 min" && b.Steps(TimerKind::Mute).size() == 2);
}

TEST(TimersPanelSaysThatTheSleepTimerHasMuted) {
    Bench b;
    b.at.PlayGame();
    b.Press(b.Button(TimerKind::Sleep));
    b.Pass(32 * 60);
    CHECK((*b.at.system)[L"speakers"].muted);
    CHECK(b.Says(TimerKind::Sleep)[1] == L"Muted" && b.Button(TimerKind::Sleep).Text() == L"Unmute");
    b.Press(b.Button(TimerKind::Sleep));
    CHECK(!(*b.at.system)[L"speakers"].muted && (*b.at.system)[L"speakers"].volume == 0.5f);
    CHECK(b.Says(TimerKind::Sleep)[1] == L"30 min" && b.Button(TimerKind::Sleep).Text() == L"Start");
}

TEST(TimersPanelHasNoTimerWhileItIsNotSeen) {
    Bench b;
    b.at.Start(TimerKind::Sleep, 60);
    b.Pass(10);
    const size_t seen = b.at.system->Alarms();
    b.stage->Hide();
    b.at.Pass(0);
    // What is left is the end itself.
    CHECK(seen == 2 && b.at.system->Alarms() == 1 && !b.at.system->Watched());
}

TEST(TimersPanelFitsInItsLeastSizeInBothLanguages) {
    for (const Language language : {Language::English, Language::Chinese}) {
        Bench b;
        const SpeakingIn speaking(language);
        for (const bool running : {false, true}) {
            if (running) b.at.Start(TimerKind::Mute, 120), b.at.Start(TimerKind::Sleep, 120);
            b.stage = nullptr;
            b.stage = std::make_unique<PanelStage>(*b.panel, b.panel->Info().least, 1.0f);
            for (const TimerKind kind : {TimerKind::Mute, TimerKind::Sleep}) {
                ui::View& half = b.Half(kind);
                const ui::Rect room = half.WindowBounds();
                for (const auto& child : half.Children())
                    if (child->Visible()) CHECK(child->WindowBounds().y >= room.y && child->WindowBounds().Bottom() <= room.Bottom());
                for (ui::Label* label : FindViews<ui::Label>(half)) {
                    ui::TextBlock text(label->Text(), running && label != FindViews<ui::Label>(half)[0] ? ui::TextStyle::Value : ui::TextStyle::Title);
                    const float beside = running ? 0.0f : 2 * ui::theme::kControlHeight;
                    CHECK(text.Measure(ui::kUnbounded).w <= room.w - (label == FindViews<ui::Label>(half)[0] ? 0.0f : beside));
                }
            }
        }
    }
}

TEST(TimersPanelGoesWithTheLook) {
    ui::GoesWithTheLook([](const auto& scene) {
        Bench b;
        b.at.Start(TimerKind::Mute, 30);
        b.at.Start(TimerKind::Sleep, 60);
        b.Pass(600);
        scene(b.stage->scene);
    });
}
