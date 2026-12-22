#include "features/panels/media_panel.h"

#include <cmath>

#include "check.h"
#include "fake_players.h"
#include "panel_stage.h"
#include "piece.h"
#include "posted.h"
#include "ui/cover_tones.h"
#include "ui/panel_frame.h"
#include "ui/picture.h"

using namespace soundhud;
using namespace std::chrono_literals;
using media::Command;
using media::Playback;
using media::Player;

namespace {

struct Bench {
    ~Bench() { stage = nullptr; }

    media::Clock::time_point Time() const {
        return media::Clock::time_point(std::chrono::hours(500000)) +
               std::chrono::round<media::Milliseconds>(std::chrono::duration<double>(stage ? stage->time : 1.0));
    }
    Player Music(Playback playback = Playback::Playing) const {
        Player p;
        p.ref = {L"Music.exe", 0};
        p.name = L"Music";
        p.title = L"海边的日落";
        p.artist = L"晨间电台";
        p.playback = playback;
        p.can = {true, true, true, true, true, true};
        p.duration = 200s;
        p.position = 50s;
        p.asOf = Time();
        return p;
    }
    Player Video() const {
        Player p = Music();
        p.ref = {L"Browser", 0};
        p.name = L"Browser";
        p.title = L"一段视频";
        p.artist = L"";
        return p;
    }
    void Set(std::vector<Player> list, int current = 0) {
        media::State s;
        s.system = list.empty() ? -1 : current;
        s.players = std::move(list);
        system->Set(std::move(s));
        stage->scene.Layout();
    }
    void Open() {
        stage = nullptr;
        if (!panel) panel = MakeMediaPanel(around.services, players, [this] { return Time(); });
        stage = std::make_unique<PanelStage>(*panel);
        system->Tell();
        stage->scene.Layout();
    }
    ui::View& Content() { return *stage->content; }
    // What the ground of the whole panel is made of.
    std::optional<ui::Tones> Ground() { return ui::PanelFrame::Around(Content())->GroundTones(); }
    // A piece with this cover, or without one.
    void Play(const wchar_t* title, std::shared_ptr<const media::Cover> cover) {
        Player p = Music();
        p.title = title;
        p.cover = std::move(cover);
        Set({p});
    }
    ui::Slider& Seek() { return *FindView<ui::Slider>(Content()); }
    ui::Point Cap(float value) { return Seek().WindowBounds().Origin() + Seek().CapAt(value); }
    // The choice of player on the title bar, if it is there.
    ui::DropDown* Choice() { return stage->bar->Visible() ? FindView<ui::DropDown>(*stage->bar) : nullptr; }
    // Previous, play or pause, next.
    ui::IconButton& Button(int i) { return *FindViews<ui::IconButton>(Content())[i]; }
    // Opens the list of players, which has three lines, and takes the nth.
    void Choose(int n) {
        ui::DropDown& d = *Choice();
        stage->Click(d);
        const ui::Layer* list = stage->scene.Popup();
        CHECK(d.IsOpen() && list);
        if (!list) return;
        const ui::Rect r = list->Bounds();
        stage->Click(ui::Point{r.Center().x, r.y + r.h * (1 + 2 * n) / 6});
        stage->Run(0.3);
    }

    const UiThread ui;
    Surroundings around;
    std::shared_ptr<FakePlayers> system = std::make_shared<FakePlayers>();
    std::shared_ptr<PlayerControl> players = std::make_shared<PlayerControl>(around.services, system);
    std::unique_ptr<Panel> panel;
    std::unique_ptr<PanelStage> stage;
};

std::shared_ptr<const media::Cover> Plain(uint32_t color) {
    return CoverOf([color](float, float) { return color; });
}

// The colours of this cover, once they are there. They are kept for the next who asks.
std::optional<ui::Tones> TonesNow(const std::shared_ptr<const media::Cover>& cover) {
    std::optional<ui::Tones> now;
    CHECK(LookUntil([&] { return ui::cover_tones::Get(cover, &now, [](const auto&) {}); }));
    return now;
}
bool Known(const std::shared_ptr<const media::Cover>& cover) {
    std::optional<ui::Tones> now;
    return ui::cover_tones::Get(cover, &now, [](const auto&) {});
}

}  // namespace

TEST(MediaPanelPositionMovesEachSecondWhileItPlays) {
    Bench b;
    b.Open();
    b.Set({b.Music()});
    CHECK(Says(b.Content(), L"0:50") && Says(b.Content(), L"3:20") && std::fabs(b.Seek().Value() - 0.25f) < 0.001f);
    // Every second is shown, each once, and between them the panel does nothing.
    std::vector<std::wstring> seen;
    int work = 0;
    b.stage->Run(0.5);  // what moved when the panel came up has come to rest
    for (const double end = b.stage->time + 10; b.stage->time < end;) {
        b.stage->Step();
        const std::wstring now = Texts(*b.Seek().Parent())[0];
        if (seen.empty() || seen.back() != now) seen.push_back(now);
        work += b.stage->scene.NextTimer() == 0 || b.stage->scene.WantsFrame();
    }
    CHECK(seen.size() == 11 && seen.front() == L"0:50" && seen[1] == L"0:51" && seen.back() == L"1:00");
    CHECK(work <= 11);

    b.Set({b.Music(Playback::Paused)});
    b.stage->Run(0.5);
    CHECK(b.stage->scene.NextTimer() < 0 && !b.stage->scene.WantsFrame());
    b.stage->Run(3);
    CHECK(Says(b.Content(), L"0:50"));
}

TEST(MediaPanelFollowsThePlayersOnlyWhileItIsSeen) {
    Bench b;
    b.panel = MakeMediaPanel(b.around.services, b.players, [&b] { return b.Time(); });
    b.panel->Start();
    CHECK(b.system->Subscribers() == 0);
    b.panel->Stop();
    b.Open();
    b.Set({b.Music()});
    CHECK(b.system->Subscribers() == 1 && b.system->CoversWanted() && b.stage->scene.NextTimer() >= 0);
    b.stage->Hide();
    CHECK(b.system->Subscribers() == 0 && b.stage->scene.NextTimer() < 0);
}

TEST(MediaPanelSeeksWhereTheSliderIsLetGo) {
    Bench b;
    b.Open();
    b.Set({b.Music()});
    b.stage->scene.PointerDown(b.Cap(0.25f));
    b.stage->scene.PointerMove(b.Cap(0.5f));
    b.stage->Run(2);  // it plays on meanwhile, and the slider stays in the hand
    CHECK(b.system->sent.empty() && Says(b.Content(), L"1:40") && std::fabs(b.Seek().Value() - 0.5f) < 0.001f);
    b.stage->scene.PointerMove(b.Cap(0.7525f));
    CHECK(Says(b.Content(), L"2:30"));
    b.stage->scene.PointerUp(b.Cap(0.7525f));
    CHECK(b.system->sent.size() == 1 && b.system->sent[0].command == Command::Seek);
    CHECK(b.system->sent[0].player == media::PlayerRef(L"Music.exe", 0));
    CHECK(std::chrono::abs(b.system->sent[0].position - 150500ms) < 100ms);

    // Until the player says where it is, it is taken to be there: something else that changes does not take the
    // slider back, and time goes on.
    b.system->sent[0].done({media::Outcome::Kind::Done, L"Music"});
    Player p = b.system->Now().players[0];
    p.can.next = false;
    b.Set({p});
    CHECK(Says(b.Content(), L"2:30"));
    b.stage->Run(3);
    CHECK(Says(b.Content(), L"2:33"));
    p.position = 148s;  // a player that goes to the nearest place it can
    p.asOf = b.Time();
    b.Set({p});
    CHECK(Says(b.Content(), L"2:28"));
}

TEST(MediaPanelGoesBackWhenAPlayerDoesNotSeek) {
    Bench b;
    b.Open();
    b.Set({b.Music(Playback::Paused)});
    b.stage->Click(b.Cap(0.7525f));
    CHECK(b.system->sent.size() == 1 && Says(b.Content(), L"2:30"));
    b.system->sent[0].done({media::Outcome::Kind::Refused, L"Music"});
    b.stage->scene.Layout();
    CHECK(Says(b.Content(), L"0:50") && b.around.notices.shown.size() == 1);

    Player p = b.Music();
    p.can.seek = false;
    b.Set({p});
    b.stage->Click(b.Cap(0.75f));
    CHECK(b.system->sent.size() == 1 && !b.Seek().Enabled());
}

TEST(MediaPanelNextPieceUnderTheHandIsNotSoughtIn) {
    Bench b;
    b.Open();
    b.Set({b.Music()});
    b.stage->scene.PointerDown(b.Cap(0.25f));
    b.stage->scene.PointerMove(b.Cap(0.9f));
    Player next = b.Music();
    next.title = L"下一首";
    next.position = 0s;
    b.Set({next});
    CHECK(Says(b.Content(), L"下一首") && Says(b.Content(), L"0:00") && b.Seek().Enabled());
    b.stage->scene.PointerMove(b.Cap(0.95f));
    b.stage->scene.PointerUp(b.Cap(0.95f));
    CHECK(b.system->sent.empty());
    b.stage->Click(b.Cap(0.5f));  // and the next press is a new one
    CHECK(b.system->sent.size() == 1);
}

TEST(MediaPanelButtonsTellThePlayerThatIsShown) {
    Bench b;
    b.Open();
    b.Set({b.Video(), b.Music()}, 1);
    for (int i = 0; i < 3; ++i) b.stage->Click(b.Button(i));
    CHECK(b.system->sent.size() == 3);
    for (const FakePlayers::Sent& s : b.system->sent) CHECK(s.player && s.player->id == L"Music.exe");
    CHECK(b.system->sent[0].command == Command::Previous && b.system->sent[1].command == Command::Pause &&
          b.system->sent[2].command == Command::Next);

    Player p = b.Music();
    p.can = {};
    b.Set({p});
    for (int i = 0; i < 3; ++i) {
        CHECK(!b.Button(i).Enabled());
        b.stage->Click(b.Button(i));
    }
    CHECK(b.system->sent.size() == 3);
    p.can.next = true;
    b.Set({p});
    CHECK(b.Button(2).Enabled() && !b.Button(0).Enabled());
}

TEST(MediaPanelChoiceOfPlayerIsTheSectorsToo) {
    Bench b;
    Actions actions;
    RegisterMedia(b.around.services, actions, b.players);
    b.Open();
    b.Set({b.Music(), b.Video()}, 0);
    CHECK(Says(b.Content(), L"海边的日落") && b.Choice() && b.Choice()->Selected() == 0);
    b.Choose(1);  // 自动, Browser, Music
    CHECK(b.around.settings.Root()[L"media"][L"player"].AsString() == L"Browser" && Says(b.Content(), L"一段视频"));
    CHECK(b.system->Chosen() == L"Browser");
    actions.Find(L"media.next")->Run(nullptr);
    CHECK(b.system->sent.size() == 1);

    // It is closed. The choice stands, and the panel says so instead of showing another.
    b.Set({b.Music()});
    CHECK(Texts(b.Content()) == std::vector<std::wstring>{L"无媒体播放"});
    CHECK(b.Choice() && b.Choice()->Selected() == 1);
    b.Choose(0);
    CHECK(!b.around.settings.Root()[L"media"].Find(L"player") && Says(b.Content(), L"海边的日落"));
}

TEST(MediaPanelHasNoChoiceWhereThereIsNothingToChoose) {
    Bench b;
    b.Open();
    CHECK(!b.Choice());
    b.Set({});
    CHECK(!b.Choice());
    b.Set({b.Music()});
    CHECK(!b.Choice());
    Player second = b.Music();  // two windows of one program
    second.ref.nth = 1;
    b.Set({b.Music(), second});
    CHECK(!b.Choice());
    b.Set({b.Music(), b.Video()});
    CHECK(b.Choice());
    // With one chosen, there is always a way back.
    b.players->Choose(L"Music.exe");
    b.Set({b.Music()});
    CHECK(b.Choice() && b.Choice()->Selected() == 1);
}

TEST(MediaPanelKeepsItsButtonsWhenItGetsSmaller) {
    Bench b;
    b.Open();
    b.Set({b.Music()});
    const auto with = [&](ui::Size size, auto check) {
        b.stage = nullptr;
        b.stage = std::make_unique<PanelStage>(*b.panel, size, 1.0f);
        b.Set({b.Music()});
        const ui::Rect panel{PanelStage::kRoom, PanelStage::kRoom, size.w, size.h};
        for (int i = 0; i < 3; ++i) {
            const ui::Rect r = b.Button(i).WindowBounds();
            CHECK(r.w == (i == 1 ? 56 : 44) && r.h == r.w && r.x >= panel.x && r.Right() <= panel.Right());
            CHECK(r.Bottom() <= b.Seek().WindowBounds().y);
        }
        check(FindView<ui::Artwork>(b.Content())->Bounds().w, *FindView<ui::Artwork>(b.Content()));
    };
    const ui::Size usual = b.panel->Info().size, least = b.panel->Info().least;
    with(usual, [](float cover, ui::View&) { CHECK(cover == 116); });
    with({300, usual.h}, [](float cover, ui::View&) { CHECK(cover < 116 && cover >= 64); });
    with(least, [](float cover, ui::View&) { CHECK(cover == 0); });
    // And larger: first beside the words, then above them.
    with({560, 300}, [&](float cover, ui::View& art) {
        CHECK(cover > 180 && art.WindowBounds().Right() < b.Button(0).WindowBounds().x);
    });
    with({420, 560}, [&](float cover, ui::View& art) {
        CHECK(cover > 240 && art.WindowBounds().Bottom() < b.Button(0).WindowBounds().y);
    });
}

TEST(MediaPanelFindsTheNameOfAPlayerThatDoesNotRun) {
    Bench b;
    b.players->Choose(L"cloudmusic.exe");
    b.system->names = {{L"cloudmusic.exe", L"网易云音乐"}};
    b.Open();
    b.Set({});
    CHECK(Says(b.Content(), L"无媒体播放") && b.Choice() && b.Choice()->Text() == L"cloudmusic");
    b.system->AnswerNames();
    CHECK(b.Choice()->Text() == L"网易云音乐");
    b.Open();
    CHECK(b.system->asked.empty());  // it is asked once
}

TEST(MediaPanelWithoutAPlayerSaysSo) {
    Bench b;
    b.Open();
    CHECK(!Says(b.Content(), L"没有"));  // not before it is known
    b.Set({});
    CHECK(Says(b.Content(), L"无媒体播放") && !FindView<ui::Slider>(b.Content()));
    b.Set({b.Music()});
    CHECK(Says(b.Content(), L"海边的日落") && !Says(b.Content(), L"没有"));

    // It exits while its slider is held, and again while a command is on its way to it.
    b.stage->scene.PointerDown(b.Cap(0.25f));
    b.stage->scene.PointerMove(b.Cap(0.5f));
    b.Set({});
    b.stage->scene.PointerMove({100, 100});
    b.stage->scene.PointerUp({100, 100});
    b.stage->Run(1.5);
    CHECK(b.system->sent.empty() && Says(b.Content(), L"无媒体播放") && b.stage->scene.NextTimer() < 0);
    b.Set({b.Music()});
    b.stage->Click(b.Cap(0.75f));
    b.Set({});
    CHECK(b.system->sent.size() == 1);
    b.system->sent.back().done({media::Outcome::Kind::NoPlayer, L"Music"});
    CHECK(Says(b.Content(), L"无媒体播放"));
}

TEST(MediaPanelShowsWhatLittleAPlayerSays) {
    Bench b;
    b.Open();
    Player p = b.Music();
    p.title = L"";
    b.Set({p});
    CHECK(Texts(b.Content())[0] == L"晨间电台" && Texts(b.Content())[1] == L"0:50");  // the artist once, as the title
    p.artist = L"";
    p.duration = p.position = 0s;
    p.asOf = {};
    b.Set({p});
    CHECK(Texts(b.Content()) == std::vector<std::wstring>{L"Music"} && !FindView<ui::Slider>(b.Content()));
    // A stream without an end says how long it has been going.
    p.position = 90s;
    p.asOf = b.Time();
    b.Set({p});
    CHECK(Says(b.Content(), L"1:30") && !FindView<ui::Slider>(b.Content()));
}

TEST(MediaPanelIsInTheColoursOfTheCover) {
    Bench b;
    b.Open();
    const auto red = Plain(0xC21F2C), blue = Plain(0x2050BE);
    b.Play(L"One", red);
    CHECK(!b.Ground());  // they take a moment, and until then it is as the others are
    CHECK(LookUntil([&] { return b.Ground().has_value(); }));
    CHECK(b.Ground() == TonesNow(red));  // what the widget has for this cover: both ask in the same place
    b.stage->Run(1);
    CHECK(!b.stage->scene.WantsFrame());

    // The same picture handed over again, as players do with every change of anything, is no work.
    b.stage->scene.Layers().front()->ClearDirty();
    b.Play(L"One", std::make_shared<const media::Cover>(*red));
    CHECK(!b.stage->scene.WantsFrame() && b.stage->scene.Layers().front()->Dirty().Empty());

    // The next one: the ground stays as it is until its colours are there.
    b.Play(L"Two", blue);
    CHECK(b.Ground() == TonesNow(red));
    CHECK(LookUntil([&] { return b.Ground() != TonesNow(red); }));
    CHECK(b.Ground() == TonesNow(blue));

    // Back to one that is known: at once.
    b.Play(L"One", red);
    CHECK(b.Ground() == TonesNow(red));
    // Nothing plays any more: neither does the ground wait for another cover.
    b.Set({});
    CHECK(!b.Ground());
}

TEST(MediaPanelTakesNoColoursThatComeTooLate) {
    Bench b;
    b.Open();
    const auto red = Plain(0xC4202E), slow = Plain(0x2C9A4C), blue = Plain(0x2252C2);
    TonesNow(red), TonesNow(blue);
    b.Play(L"One", red);
    CHECK(b.Ground() == TonesNow(red));
    // The next track has begun before the colours of this one are there.
    b.Play(L"Two", slow);
    b.Play(L"Three", blue);
    CHECK(b.Ground() == TonesNow(blue));
    CHECK(LookUntil([&] { return Known(slow); }));
    HandlePosted();
    CHECK(b.Ground() == TonesNow(blue));

    // Nor after the panel has been put away, or another has taken its place.
    const auto last = Plain(0x8344C4);
    b.Play(L"Four", last);
    b.stage->Hide();
    CHECK(LookUntil([&] { return Known(last); }));
    HandlePosted();
}

TEST(MediaPanelKeepsItsColoursBetweenTwoPieces) {
    Bench b;
    b.Open();
    const auto red = Plain(0xC62230), blue = Plain(0x2454C4);
    TonesNow(red), TonesNow(blue);
    b.Play(L"One", red);
    // The title first, and the cover a moment later.
    b.Play(L"Two", nullptr);
    b.stage->Run(0.4);
    CHECK(b.Ground() == TonesNow(red) && Says(b.Content(), L"Two"));
    b.Play(L"Two", blue);
    CHECK(b.Ground() == TonesNow(blue));
    b.stage->Run(1);
    CHECK(b.Ground() == TonesNow(blue));
    // One that has none at all, and one that is no picture.
    b.Play(L"Three", nullptr);
    b.stage->Run(1);
    CHECK(!b.Ground());
    b.Play(L"One", red);
    CHECK(b.Ground().has_value());
    const auto broken = std::make_shared<const media::Cover>(media::Cover{1, 2, 3});
    CHECK(!TonesNow(broken));
    b.Play(L"Four", broken);
    CHECK(!b.Ground());
    // Put away between two pieces.
    b.Play(L"One", red);
    b.Play(L"Five", nullptr);
    b.stage->Hide();
    b.stage->Run(1);
}

// As when the language changes, or a panel that is folding up is unfolded again: another view in the panel that is there.
TEST(MediaPanelLeavesNoColoursOfTheViewBefore) {
    Bench b;
    b.Open();
    const auto red = Plain(0xC82432);
    TonesNow(red);
    b.Play(L"One", red);
    ui::PanelFrame& frame = *ui::PanelFrame::Around(b.Content());
    CHECK(frame.GroundTones().has_value());
    const auto again = [&](std::vector<Player> meanwhile) {
        b.panel->DestroyView();
        b.Set(std::move(meanwhile));
        auto view = b.panel->CreateView();
        b.stage->content = view.get();
        frame.SetContent(std::move(view));
        auto bar = b.panel->CreateBar();
        b.stage->bar = bar.get();
        frame.SetBar(std::move(bar));
        b.panel->Refresh();
        b.stage->scene.Layout();
    };
    // While there was no view, the next piece has begun, which has no cover; or the player is gone.
    Player bare = b.Music();
    bare.cover = nullptr;
    again({bare});
    CHECK(!frame.GroundTones());
    b.Play(L"One", red);
    CHECK(frame.GroundTones().has_value());
    again({});
    CHECK(!frame.GroundTones());
    // And one that has the same cover keeps the colours as they are.
    b.Play(L"One", red);
    Player same = b.Music();
    same.cover = red;
    again({same});
    CHECK(frame.GroundTones() == TonesNow(red));
}
