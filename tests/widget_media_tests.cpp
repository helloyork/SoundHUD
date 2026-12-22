#include "widgets/media_widget.h"

#include <chrono>
#include <cmath>

#include "check.h"
#include "fake_players.h"
#include "panel_stage.h"
#include "piece.h"
#include "posted.h"
#include "ui/picture.h"
#include "ui_stage.h"
#include "widgets/frame.h"
#include "widgets/outlines.h"

using namespace soundhud;
using namespace soundhud::widgets;
using namespace std::chrono_literals;
using media::Playback;
using ui::Rect;

namespace {

media::Player Song(const wchar_t* id = L"Spotify.exe") {
    media::Player p;
    p.ref = {id, 0};
    p.name = L"Spotify";
    p.title = L"Nocturne";
    p.artist = L"A Pianist";
    p.cover = std::make_shared<media::Cover>(media::Cover{1, 2, 3});
    p.playback = Playback::Playing;
    p.duration = 200s;
    p.asOf = Noon();
    return p;
}

struct Bench {
    Surroundings around;
    std::shared_ptr<FakePlayers> players = std::make_shared<FakePlayers>();
    std::shared_ptr<PlayerControl> control = std::make_shared<PlayerControl>(around.services, players);
    ui::Stage stage{1.0f, {300, 72}};
    std::unique_ptr<WidgetType> type = MakeMedia(control, [this] { return Time(); });
    std::unique_ptr<Widget> widget;
    ui::Layer* layer = nullptr;
    int changed = 0;

    explicit Bench(const char* settings = "{}") {
        widget = type->Start(type->Complete(json::Parse(settings).value()), Ground::Screen);
        widget->onChanged = [this] { ++changed; };
    }
    ~Bench() { Away(); }
    media::Clock::time_point Time() const { return Noon() + std::chrono::milliseconds(std::llround((stage.time - 100) * 1000)); }
    void Look(bool fades = true) {
        layer = &stage.Add({0, 0, 300, 72});
        layer->SetRoot<WidgetBody>().SetContent(widget->CreateView(fades));
        stage.scene.Layout();
    }
    void Away() {
        if (!layer) return;
        widget->DestroyView();
        stage.scene.RemoveLayer(*layer);
        layer = nullptr;
    }
    void Play(const media::Player& p) { Play(std::vector{p}); }
    void Play(std::vector<media::Player> all) {
        const int system = all.empty() ? -1 : 0;
        players->Set({.players = std::move(all), .system = system});
        if (layer) stage.scene.Layout();
    }
    void Pass(double seconds) {
        for (const double end = stage.time + seconds; stage.time < end;) {
            const double next = stage.scene.NextTimer();
            stage.time = std::min(end, stage.time + (next < 0 ? seconds : std::max(next, 0.001)));
            stage.scene.RunTimers();
            if (stage.scene.WantsFrame()) stage.scene.Frame();
            stage.scene.Layout();
        }
    }
    std::vector<std::wstring> Words() {
        std::vector<std::wstring> all;
        for (const OutlinedText* t : FindViews<OutlinedText>(layer->Root())) all.push_back(t->Text());
        return all;
    }
    bool HasCover() { return FindView<ui::Artwork>(layer->Root()) != nullptr; }
};

using Strings = std::vector<std::wstring>;

}  // namespace

TEST(MediaWidgetPutsTheCoverBesideOrAboveTheWords) {
    const MediaPlan wide = PlanMedia({300, 72}, true);
    CHECK((wide.cover == Rect{0, 0, 72, 72}) && !wide.above && wide.title.x > 72 && wide.title.Right() == 300);
    CHECK(wide.artist.y >= wide.title.Bottom() && wide.bar.y > wide.artist.Bottom() && wide.bar.Bottom() == 72);
    const MediaPlan high = PlanMedia({160, 212}, true), square = PlanMedia({200, 200}, true);
    for (const MediaPlan& p : {high, square})
        CHECK(p.above && p.cover.w > 120 && p.title.y > p.cover.Bottom() && p.artist.y >= p.title.Bottom() && p.bar.y > p.artist.Bottom());
    // A piece without an artist has its cover and its progress in the same place.
    for (const ui::Size size : {ui::Size{300, 72}, {160, 212}, {200, 200}}) {
        const MediaPlan with = PlanMedia(size, true), without = PlanMedia(size, false);
        CHECK(with.cover == without.cover && with.bar == without.bar && without.artist.Empty() && !without.title.Empty());
    }
}

TEST(MediaWidgetLeavesOutWhatDoesNotFitAndTheTitleNever) {
    const MediaPlan low = PlanMedia({300, 30}, true), lower = PlanMedia({300, 20}, true), narrow = PlanMedia({80, 40}, true);
    CHECK(low.artist.Empty() && !low.bar.Empty() && !low.cover.Empty());
    CHECK(lower.artist.Empty() && lower.bar.Empty());
    CHECK(narrow.cover.Empty() && !narrow.bar.Empty());
    for (float w = 64; w <= 640; w += 13) {
        for (float h = 20; h <= 400; h += 7) {
            for (const bool artist : {true, false}) {
                const MediaPlan p = PlanMedia({w, h}, artist);
                CHECK(p.title.w >= 5 * 11 && p.titleType >= 11);
                const Rect room{-0.01f, -0.01f, w + 0.02f, h + 0.02f};
                const Rect* all[] = {&p.cover, &p.title, &p.artist, &p.bar};
                for (const Rect* a : all) {
                    CHECK(a->Empty() || room.Contains(*a));
                    for (const Rect* b : all) CHECK(a == b || Intersect(*a, *b).Area() < 0.01f);
                }
            }
        }
    }
}

TEST(MediaWidgetProgressLooksAtTheClockOnceForEachPixel) {
    media::Player p = Song();  // 200 s
    CHECK(ProgressOf(p, Noon(), 100).full == 0);
    for (const double rate : {1.0, 2.0}) {
        p.rate = rate;
        auto now = Noon();
        for (int i = 0; i < 100; ++i) {
            const MediaProgress at = ProgressOf(p, now, 100);
            CHECK(at.full == i && at.next > 0 && at.next <= 2 / rate + 0.01);
            CHECK(ProgressOf(p, now + std::chrono::milliseconds(static_cast<int>(at.next * 1000) - 5), 100).full == i);
            now += std::chrono::microseconds(static_cast<int64_t>(std::ceil(at.next * 1e6)));
        }
        CHECK(ProgressOf(p, now, 100).full == 100 && ProgressOf(p, now, 100).next < 0);  // the end
    }
    p.rate = 1;
    p.playback = Playback::Paused;
    p.position = 100s;
    CHECK(ProgressOf(p, Noon() + 1h, 100).full == 50 && ProgressOf(p, Noon(), 100).next < 0);
    p = Song();
    p.duration = 0s;  // a station has no end
    CHECK(ProgressOf(p, Noon() + 1h, 100).full == 0 && ProgressOf(p, Noon(), 100).next < 0 && ProgressOf(Song(), Noon(), 0).next < 0);
}

TEST(MediaWidgetShowsWhatThePlayerOfTheWheelPlays) {
    Bench b;
    CHECK(b.widget->WantsToFade() && b.players->CoversWanted());
    b.Play(Song());
    CHECK(!b.widget->WantsToFade() && b.changed == 1);
    b.Look();
    CHECK((b.Words() == Strings{L"Nocturne", L"A Pianist"}) && b.HasCover());
    // Another one is chosen, as on the panel.
    media::Player other = Song(L"Other.exe");
    other.title = L"Waltz";
    other.artist.clear();
    b.control->Choose(L"Other.exe");
    b.Play(std::vector{Song(), other});
    CHECK(b.Words() == Strings{L"Waltz"});
    // It says nothing about the piece: its own name.
    other.title.clear();
    b.Play(std::vector{Song(), other});
    CHECK(b.Words() == Strings{L"Spotify"});
    // It ends. The one that still plays is not meant, and what was there last fades away.
    b.Play(Song());
    CHECK(b.widget->WantsToFade() && b.changed == 2 && b.Words() == Strings{L"Spotify"});
    b.control->Choose(L"");
    b.Play(Song());
    CHECK(!b.widget->WantsToFade() && b.changed == 3 && b.Words()[0] == L"Nocturne");
}

TEST(MediaWidgetWaitsForNothingButTheNextPixel) {
    Bench b;
    b.Play(Song());
    b.Look();
    // 200 s over a bar of some 210 pixels.
    const double next = b.stage.scene.NextTimer();
    CHECK(next > 0.8 && next < 1.1 && !b.stage.scene.WantsFrame());
    int timers = 0;
    for (const double end = b.stage.time + 100; b.stage.time < end; ++timers) b.Pass(b.stage.scene.NextTimer());
    CHECK(timers > 90 && timers < 120);
    media::Player paused = Song();
    paused.playback = Playback::Paused;
    b.Play(paused);
    b.Pass(1);  // it is dimmed
    CHECK(b.stage.scene.NextTimer() < 0 && !b.stage.scene.WantsFrame());
    media::Player station = Song();
    station.duration = 0s;
    b.Play(station);
    b.Pass(1);
    CHECK(b.stage.scene.NextTimer() < 0 && !b.stage.scene.WantsFrame());
    // Gone while it played: it does not go on behind the closed window.
    b.Play(Song());
    CHECK(b.stage.scene.NextTimer() >= 0);
    b.Play(std::vector<media::Player>{});
    CHECK(b.widget->WantsToFade() && b.stage.scene.NextTimer() < 0);
    b.Away();
    b.widget = nullptr;
    CHECK(b.players->Subscribers() == 0);
}

TEST(MediaWidgetFadesAwayWhenPausedForAWhileIfThatIsWanted) {
    media::Player paused = Song();
    paused.playback = Playback::Paused;
    {
        Bench b;
        b.Play(Song());
        b.Look();
        b.Play(paused);
        b.Pass(3600);
        CHECK(!b.widget->WantsToFade() && b.changed == 1);
    }
    Bench b(R"({"fade": true})");
    b.Play(Song());
    b.Look();
    b.Play(paused);
    b.Pass(8);
    CHECK(!b.widget->WantsToFade());
    b.Play(Song());  // only a short rest
    b.Pass(8);
    CHECK(!b.widget->WantsToFade() && b.changed == 1);
    b.Play(paused);
    b.Pass(9);
    CHECK(!b.widget->WantsToFade());
    b.Play(paused);  // what else it says does not begin the time anew
    b.Pass(2);
    CHECK(b.widget->WantsToFade() && b.changed == 2 && b.stage.scene.NextTimer() < 0);
    // It is there again at once.
    b.Play(Song());
    CHECK(!b.widget->WantsToFade() && b.changed == 3);
    // Somebody turns it on when it has been paused for long.
    b.widget->Apply(b.type->Complete({}), Ground::Screen);
    b.Play(paused);
    b.Pass(60);
    CHECK(!b.widget->WantsToFade());
    b.widget->Apply(b.type->Complete(json::Parse(R"({"fade": true})").value()), Ground::Screen);
    CHECK(b.widget->WantsToFade());
}

TEST(MediaWidgetOfAPlayerThatWasPausedLongAgoIsGoneFromTheStart) {
    media::Player paused = Song();
    paused.playback = Playback::Paused;
    Bench b(R"({"fade": true})");
    b.Play(paused);
    CHECK(b.widget->WantsToFade() && b.changed == 0);
    b.Play(Song());
    CHECK(!b.widget->WantsToFade());
    // Made anew, as after the screen was locked, while somebody else follows the players: it knows at once.
    const std::unique_ptr<Widget> another = b.type->Start(b.type->Complete({}), Ground::Screen);
    CHECK(!another->WantsToFade());
}

TEST(MediaWidgetHasTheIconOfThePlayerWhereThereIsNoCover) {
    Bench b;
    b.Play(Song());
    b.Look();
    media::Player bare = Song();
    bare.title = L"Waltz";
    bare.cover = nullptr;
    b.Play(bare);
    // Many players have the cover a moment after the title: nothing flashes up in between.
    CHECK(b.HasCover() && b.Words()[0] == L"Waltz");
    media::Player late = bare;
    late.cover = std::make_shared<media::Cover>(media::Cover{4, 5});
    b.Pass(0.4);
    b.Play(late);
    b.Pass(2);
    CHECK(b.HasCover());
    b.Play(bare);
    b.Pass(2);
    CHECK(!b.HasCover());
}

TEST(MediaWidgetHasSomethingToTakeHoldOfOnTheOverlay) {
    Bench b;
    b.Play(std::vector<media::Player>{});
    b.Look(false);
    CHECK((b.Words() == Strings{Tr(Str::NothingPlaying)}) && !b.HasCover() && b.widget->WantsToFade());
    b.Play(Song());
    CHECK(b.Words()[0] == L"Nocturne");
    b.Play(std::vector<media::Player>{});
    CHECK(b.Words() == Strings{Tr(Str::NothingPlaying)});
}

// The one that is to be seen: while the next piece has not brought its own yet, that is still the one before.
TEST(MediaWidgetSaysWhichCoverItShows) {
    Bench b;
    const media::Player first = Song();
    b.Play(first);
    b.Look();
    CHECK(b.widget->GetCover() == first.cover);
    b.changed = 0;
    media::Player next = Song();
    next.title = L"Another";
    next.cover = nullptr;
    b.Play(next);
    CHECK(b.widget->GetCover() == first.cover && b.changed == 0);
    next.cover = std::make_shared<media::Cover>(media::Cover{4, 5});
    b.Play(next);
    CHECK(b.widget->GetCover() == next.cover && b.changed == 1);
    // One that has none at all.
    next.title = L"And another", next.cover = nullptr;
    b.Play(next);
    b.Pass(2);
    CHECK(b.widget->GetCover() == nullptr && b.changed == 2);
}

namespace {

std::shared_ptr<const media::Cover> Plain(uint32_t color) {
    return CoverOf([color](float, float) { return color; });
}

bool Knows(const std::shared_ptr<const media::Cover>& cover) {
    std::optional<ui::Tones> now;
    return ui::cover_tones::Get(cover, &now, [](const auto&) {});
}

}  // namespace

TEST(BackgroundGoesOverIntoTheColoursOfTheNextCover) {
    const UiThread thread;
    ui::Stage stage{1.0f, {300, 72}};
    auto& body = stage.Add({0, 0, 300, 72}).SetRoot<WidgetBody>();
    const auto red = Plain(0xC81E2D), blue = Plain(0x1F4FBF);
    const auto hue = [&] { return body.CoverTones() ? ToLCh(body.CoverTones()->stops[1]).h : -1.0f; };
    stage.Drawn();
    // Nobody unpacks a cover for a background that is not made of it.
    body.SetBackground(Backing::Dark);
    body.SetCover(red);
    CHECK(!body.CoverTones());
    body.SetBackground(Backing::Cover);
    CHECK(!body.CoverTones());  // that takes a moment, and until then it is dark
    CHECK(LookUntil([&] { return body.CoverTones().has_value(); }));
    CHECK(hue() > 10 && hue() < 40);
    stage.Drawn();
    CHECK(stage.scene.WantsFrame());
    const int frames = stage.Run(2);
    CHECK(frames > 10 && frames < 70 && stage.Still());  // 0.6 s, and then nothing

    body.SetCover(blue);
    CHECK(LookUntil([&] { return hue() > 200; }));
    stage.Run(0.3);
    CHECK(stage.scene.WantsFrame());
    // Back to one that is known: at once, and from where it is.
    body.SetCover(red);
    CHECK(hue() < 40 && Knows(red) && Knows(blue));
    body.SetCover(nullptr);
    CHECK(!body.CoverTones());
    stage.Run(2);
    CHECK(stage.Still());

    // One that nobody waits for any more changes nothing, and neither does one that is no picture.
    const auto green = Plain(0x2E9E4F), broken = std::make_shared<const media::Cover>(media::Cover{1, 2, 3});
    body.SetCover(green);
    body.SetCover(broken);
    CHECK(LookUntil([&] { return Knows(green) && Knows(broken); }));
    CHECK(!body.CoverTones());
    // The same picture again, as players send it with every change.
    body.SetCover(std::make_shared<const media::Cover>(*blue));
    CHECK(hue() > 200);
}

// A widget that has gone does not mind the colours that come for it.
TEST(BackgroundMayGoBeforeItsColoursCome) {
    const UiThread thread;
    const auto cover = Plain(0x8040C0);
    {
        ui::Stage stage{1.0f, {300, 72}};
        auto& body = stage.Add({0, 0, 300, 72}).SetRoot<WidgetBody>();
        body.SetBackground(Backing::Cover);
        body.SetCover(cover);
    }
    CHECK(LookUntil([&] { return Knows(cover); }));
}

TEST(MediaWidgetKeepsItsColoursAndWhetherItFades) {
    Bench b;
    const json::Value usual = b.type->Complete({});
    CHECK(usual[L"colour"].AsString() == L"accent" && usual[L"gradient"].AsString() == L"none" && !usual[L"fade"].AsBool(true));
    const json::Value odd = b.type->Complete(json::Parse(R"({"colour": "plaid", "gradient": "amber", "fade": true, "later": 1})").value());
    CHECK(odd[L"colour"].AsString() == L"accent" && odd[L"gradient"].AsString() == L"amber" && odd[L"fade"].AsBool(false) && odd[L"later"].AsInt() == 1);
}
