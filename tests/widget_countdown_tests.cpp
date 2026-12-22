#include "widgets/countdown.h"

#include <cmath>

#include "check.h"
#include "panel_stage.h"
#include "posted.h"
#include "timers_at.h"
#include "ui_stage.h"
#include "widgets/frame.h"
#include "widgets/outlines.h"

using namespace soundhud;
using namespace soundhud::widgets;

namespace {

bool Near(float a, float b) { return std::abs(a - b) < 0.01f; }

struct Bench {
    const UiThread ui;
    Surroundings around;
    TimersAt at{around.services, around.state};
    std::unique_ptr<WidgetType> type = MakeCountdown(at.timers);
    std::unique_ptr<Widget> widget = type->Start(type->Complete({}), Ground::Screen);
    ui::Stage stage{1.0f, {216, 72}};
    ui::Layer* layer = nullptr;
    int changed = 0;

    Bench() { widget->onChanged = [this] { ++changed; }; }
    ~Bench() { Away(); }
    void Look(bool fades) {
        layer = &stage.Add({0, 0, 216, 72});
        layer->SetRoot<WidgetBody>().SetContent(widget->CreateView(fades));
        Drawn();
    }
    void Away() {
        if (!layer) return;
        widget->DestroyView();
        stage.scene.RemoveLayer(*layer);
        layer = nullptr;
    }
    // True if there is something to paint again since the last call.
    bool Drawn() {
        stage.scene.Layout();
        const bool dirty = !layer->Dirty().Empty();
        stage.Drawn();
        return dirty;
    }
};

}  // namespace

TEST(CountdownPutsTwoTimersWhereTheyAreLargest) {
    // Wide: beside each other. Two that are 3 wide and half a height between them are 6.5 heights.
    Placing p = PlaceIn({650, 200}, {3, 3});
    CHECK(Near(p.height, 100) && p.at.size() == 2 && Near(p.at[0].x, 0) && Near(p.at[0].y, 50) && Near(p.at[1].x, 350) && p.at[1].y == p.at[0].y);
    // High: one below the other, with their left edges in line.
    p = PlaceIn({300, 222}, {3, 2});
    CHECK(Near(p.height, 100) && Near(p.at[0].x, 0) && Near(p.at[0].y, 0) && p.at[1].x == p.at[0].x && Near(p.at[1].y, 122));
    // One, in the middle.
    p = PlaceIn({400, 100}, {3});
    CHECK(Near(p.height, 100) && Near(p.at[0].x, 50) && Near(p.at[0].y, 0));
    p = PlaceIn({150, 100}, {3});
    CHECK(Near(p.height, 50) && Near(p.at[0].x, 0) && Near(p.at[0].y, 25));
    CHECK(PlaceIn({100, 100}, {}).at.empty());
}

TEST(CountdownIsThereWhileATimerRuns) {
    Bench b;
    CHECK(b.widget->WantsToFade() && b.widget->GetStatus().text.empty());
    b.at.Start(TimerKind::Sleep, 5);
    CHECK(!b.widget->WantsToFade() && b.changed == 1);
    b.at.Start(TimerKind::Mute, 5);
    b.at.Pass(60);
    CHECK(!b.widget->WantsToFade() && b.changed == 1);  // it was there already
    b.at.timers->Stop(TimerKind::Sleep, nullptr);
    b.at.Pass(0);
    CHECK(!b.widget->WantsToFade() && b.changed == 1);
    b.at.Pass(5 * 60);
    CHECK(b.widget->WantsToFade() && b.changed == 2);
}

TEST(CountdownStaysWhileTheSleepTimerKeepsTheDeviceMuted) {
    Bench b;
    b.at.PlayGame();
    b.at.Start(TimerKind::Sleep, 5);
    b.at.Pass(10 * 60);
    CHECK(b.at.timers->Now(TimerKind::Sleep).muted && !b.widget->WantsToFade());
    b.at.system->SetMuted(L"speakers", false);
    b.at.Pass(0);
    CHECK(b.widget->WantsToFade());
}

TEST(CountdownIsPaintedWhenItShowsSomethingElseAndNotInBetween) {
    Bench b;
    b.at.Start(TimerKind::Sleep, 60);
    b.Look(true);
    b.Drawn();
    int painted = 0;
    for (int i = 0; i < 600; ++i) {
        b.at.Pass(1);
        painted += b.Drawn();
    }
    // Ten minutes of sixty and a half: ten numbers, and forty steps of a ring that has 240 of them.
    CHECK(painted >= 39 && painted <= 52);
    // Nothing moves by itself.
    CHECK(b.stage.Still());
}

TEST(CountdownShowsAnExampleOnlyWhereItCanBeMoved) {
    Bench b;
    b.Look(false);  // on the overlay
    b.Drawn();
    b.at.Start(TimerKind::Mute, 5);
    CHECK(b.Drawn());
    b.at.timers->Stop(TimerKind::Mute, nullptr);
    b.at.Pass(0);
    CHECK(b.Drawn());  // the example again
    b.Away();

    b.at.Start(TimerKind::Mute, 5);
    b.Look(true);  // in its window
    b.Drawn();
    b.at.timers->Stop(TimerKind::Mute, nullptr);
    b.at.Pass(0);
    CHECK(b.widget->WantsToFade() && !b.Drawn());  // what was there last fades away as it is
}

TEST(CountdownHasNothingOfItsOwnToSet) {
    Bench b;
    CHECK(b.type->Info().id == L"countdown" && b.type->Complete({}).IsObject());
    CHECK(b.type->Summary(json::Value::Object()) == L"倒计时");
    const SpeakingIn english(Language::English);
    CHECK(b.type->Summary(json::Value::Object()) == L"Countdown");
}

TEST(OutlinesAreAsWideAsTheTextAndStandOnTheLine) {
    const float one = WidthOf(L"1"), two = WidthOf(L"11");
    CHECK(one > 0.3f && one < 0.8f && std::abs(two - 2 * one) < 0.05f && WidthOf(L"分钟") > 1.5f && WidthOf(L"") == 0);
    Microsoft::WRL::ComPtr<ID2D1Factory> factory;
    CHECK(SUCCEEDED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory.GetAddressOf())));
    for (const wchar_t* text : {L"0123456789", L"分钟"}) {
        const TextShape words = ShapeOf(text, factory.Get());
        D2D1_RECT_F ink{};
        CHECK(words.shape && SUCCEEDED(words.shape->GetBounds(nullptr, &ink)));
        CHECK(Near(words.width, WidthOf(text)));
        CHECK(ink.left > -0.05f && ink.right < words.width + 0.05f && ink.top < -0.6f && ink.top > -1 && ink.bottom > -0.05f && ink.bottom < 0.2f);
    }
    CHECK(!ShapeOf(L"", factory.Get()).shape);
    const auto icon = ShapeOf(kSleepGlyph, factory.Get());
    D2D1_RECT_F ink{};
    CHECK(icon && SUCCEEDED(icon->GetBounds(nullptr, &ink)) && Near(ink.left, -ink.right) && Near(ink.top, -ink.bottom) && ink.right > 0.2f && ink.right < 0.55f);
}
