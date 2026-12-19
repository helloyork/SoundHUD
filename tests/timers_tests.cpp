// The temporary mute and the sleep timer, with a clock, output devices, players and programs made up for it.
#include <windows.h>

#include <cmath>
#include <fstream>
#include <iterator>

#include "check.h"
#include "core/tr.h"
#include "fake_players.h"
#include "fake_sessions.h"
#include "fake_timers.h"
#include "features/timers.h"

using namespace soundhud;

namespace {

const HWND kWindow = reinterpret_cast<HWND>(0x1234);
const std::wstring kSpeakers = L"speakers", kHeadset = L"headset";

bool Near(double a, double b, double by = 0.002) { return std::fabs(a - b) < by; }

// A SoundHUD with nothing in it but the timers, and a state.json of its own. Kill and Restart are a crash and the next
// start; leaving the scope is an orderly exit.
struct Bench {
    explicit Bench(bool start = true) {
        wchar_t dir[MAX_PATH], file[MAX_PATH];
        GetTempPathW(MAX_PATH, dir);
        GetTempFileNameW(dir, L"mxt", 0, file);
        path = file;
        DeleteFileW(file);
        system->Plug(kSpeakers, 0.4f);
        if (start) Restart();
    }
    ~Bench() {
        actions.reset();
        DeleteFileW(path.c_str());
    }
    void Exit() { actions.reset(), timers.reset(); }
    void Restart() {
        Exit();
        state = std::make_unique<Store>();
        state->Load(path);
        services = std::make_unique<Services>(Services{settings, *state, notices, shell});
        services->sectorsChanged = [this] { ++sectorsChanged; };
        actions = std::make_unique<Actions>();
        timers = RegisterTimers(*services, *actions, {system, players, sessions});
        Pass(0);
    }
    // The process is gone from one moment to the next: nothing it would do on exit happens.
    void Kill() {
        system->Pump();  // what was asked for is out of its hands
        const std::string file = File();
        system->dead = true;  // what the destructor tries comes to nothing
        Exit();
        std::ofstream(path, std::ios::binary) << file;
        system->dead = false;
    }
    // What is played goes on, and the players do what they are told.
    void Pass(double seconds) {
        for (double left = seconds;;) {
            const double step = std::min(left, 0.05);
            system->Pass(step);
            sessions->Pump();
            if (obedient) Obey();
            left -= step;
            if (left <= 1e-9) break;
        }
    }
    void Minutes(double minutes) { Pass(minutes * 60); }
    void Obey() {
        for (auto& sent : std::exchange(players->sent, {})) {
            CHECK(sent.command == media::Command::Pause && sent.player);
            pauses.push_back(sent.player->id);
            for (media::Player& p : playing.players)
                if (p.ref == *sent.player) p.playback = media::Playback::Paused;
            sent.done({media::Outcome::Kind::Done});
        }
        players->Set(playing);
    }
    void Play(const std::wstring& id, media::Playback playback = media::Playback::Playing) {
        media::Player p;
        p.ref.id = p.name = id;
        p.playback = playback;
        playing.players.push_back(p);
    }
    // A program that can be heard, with no player to pause.
    audio::Session& PlayGame(float peak = 0.2f) {
        audio::Session& s = sessions->Play(L"C:\\game.exe", 7, kSpeakers);
        s.peak = peak;
        return s;
    }

    // Everything taken from a device must be in the file by then.
    void CheckRecords() {
        system->beforeApply = [this](const std::vector<SoundChange>& changes) {
            const auto saved = json::Parse(File());
            CHECK(saved);
            for (const SoundChange& c : changes) {
                const json::Value* owed = nullptr;
                for (const json::Value& v : (*saved)[L"timers"][L"owed"].Items())
                    if (v[L"device"].AsString() == c.device) owed = &v;
                if (c.muted.value_or(false)) {
                    CHECK(owed && (*owed)[L"muted"].AsBool());
                    ++mutes;
                }
                if (c.from) {
                    CHECK(owed && Near((*owed)[L"volume"].AsNumber(-1), original));
                    ++steps;
                }
            }
        };
    }
    std::string File() const {
        std::ifstream f(path, std::ios::binary);
        return {std::istreambuf_iterator<char>(f), {}};
    }
    bool OwesNothing() const { return File().find("owed") == std::string::npos; }

    SectorAction& Sector(TimerKind kind) { return *actions->Find(kind == TimerKind::Mute ? L"mute.timed" : L"sleep.timer"); }
    void Start(TimerKind kind, int minutes) {
        timers->Start(kind, minutes, kWindow);
        Pass(0);
    }
    void Stop(TimerKind kind) {
        timers->Stop(kind, kWindow);
        Pass(0);
    }
    bool On(TimerKind kind) const { return timers->Now(kind).on; }
    bool Muted(const std::wstring& device = kSpeakers) { return (*system)[device].muted; }
    float Volume(const std::wstring& device = kSpeakers) { return (*system)[device].volume; }
    std::wstring Said() const { return notices.shown.empty() ? L"" : notices.shown.back().text; }
    // Nothing waits, and nothing is listened to.
    bool Idle() const { return system->Alarms() == 0 && !system->Watched() && players->Subscribers() == 0; }

    std::wstring path;
    Store settings;
    std::unique_ptr<Store> state;
    FakeNotices notices;
    FakeShell shell;
    std::unique_ptr<Services> services;
    std::shared_ptr<FakeTimersSystem> system = std::make_shared<FakeTimersSystem>();
    std::shared_ptr<FakePlayers> players = std::make_shared<FakePlayers>();
    std::shared_ptr<FakeSessions> sessions = std::make_shared<FakeSessions>();
    std::unique_ptr<Actions> actions;
    std::shared_ptr<Timers> timers;
    media::State playing;
    std::vector<std::wstring> pauses;
    bool obedient = true;
    float original = 0.4f;
    int sectorsChanged = 0, mutes = 0, steps = 0;
};

constexpr TimerKind kMute = TimerKind::Mute, kSleep = TimerKind::Sleep;

}  // namespace

// ---- the time, as it is shown

TEST(TimersShowMinutesAndThenSeconds) {
    SpeakingIn english(Language::English);
    CHECK(Words(Shown(14 * 60)) == L"14 min" && Words(Shown(45)) == L"45 s");
    CHECK(Words(Shown(60)) == L"1 min" && Words(Shown(59.2)) == L"1 min" && Words(Shown(59)) == L"59 s");
    CHECK(Words(Shown(0.2)) == L"1 s" && Words(Shown(0)) == L"0 s" && Words(Shown(-3)) == L"0 s");
    // What was chosen, at first; also with the half minute in which the volume falls.
    CHECK(Words(Shown(15 * 60 - 0.01)) == L"15 min" && Words(Shown(30 * 60 + 30)) == L"30 min");
    CHECK(Words(Shown(90)) == L"1 min" && Words(Shown(90.1)) == L"2 min" && Words(Shown(120 * 60)) == L"120 min");
    CHECK(PartsOf({14, true}).number == L"14" && PartsOf({14, true}).unit == L"min" && PartsOf({5, false}).unit == L"s");
    SpeakingIn chinese(Language::Chinese);
    CHECK(Words(Shown(14 * 60)) == L"14 分钟" && Words(Shown(45)) == L"45 秒");
    CHECK(PartsOf({14, true}).number == L"14" && PartsOf({14, true}).unit == L"分钟");
}

TEST(TimersKnowWhenTheirWordsChange) {
    for (double left = 130 * 60; left > 0.5;) {
        const double lasts = ShownFor(left);
        CHECK(lasts > 0 && lasts <= 61);
        CHECK(Shown(left - lasts + 1e-6) == Shown(left));
        CHECK(left - lasts < 1e-6 || Shown(left - lasts - 1e-6) != Shown(left));
        left -= lasts + 0.005;
    }
}

// ---- mute for a while

TEST(TimedMuteIsTakenBackWhenTheTimeIsUp) {
    Bench b;
    b.CheckRecords();
    b.Start(kMute, 15);
    CHECK(b.Muted() && b.On(kMute) && b.mutes == 1);
    CHECK(b.notices.shown.size() == 1 && b.notices.shown[0].title == Tr(Str::TimedMute) && b.Said() == Tr(Str::Minutes, 15));
    CHECK(b.notices.shown[0].window == kWindow && b.notices.shown[0].tone == ui::Notice::Tone::Off);
    CHECK(!b.OwesNothing());
    b.Minutes(14.9);
    CHECK(b.Muted() && Near(b.timers->Now(kMute).left, 6, 0.1) && b.timers->Now(kMute).length == 900);
    b.Minutes(0.2);
    CHECK(!b.Muted() && !b.On(kMute) && b.OwesNothing() && b.Idle());
    CHECK(b.notices.shown.size() == 2 && b.Said() == Tr(Str::Unmuted));
    CHECK(Near(b.Volume(), 0.4));
}

// One timer of the system, and nothing else, while nobody looks.
TEST(TimersWaitWithOneAlarmEach) {
    Bench b;
    b.Start(kMute, 60);
    b.Start(kSleep, 90);
    const int rings = b.system->rings;
    CHECK(b.system->Alarms() == 2);
    b.Minutes(59);
    CHECK(b.system->rings == rings && b.system->Alarms() == 2 && b.system->applies == 1);
    // The sleep timer alone needs to know nothing of the devices until it is up.
    b.Minutes(2);
    CHECK(!b.system->Watched() && b.system->Alarms() == 1);
}

TEST(TimedMuteEndsByHand) {
    Bench b;
    b.Start(kMute, 5);
    b.Stop(kMute);
    CHECK(!b.Muted() && !b.On(kMute) && b.OwesNothing() && b.Idle() && b.Said() == Tr(Str::Unmuted));
    // Faster than the device: it ends as it should all the same.
    b.timers->Start(kMute, 5, kWindow);
    b.timers->Stop(kMute, kWindow);
    b.Pass(1);
    CHECK(!b.Muted() && !b.On(kMute) && b.Idle());
    b.Start(kMute, 5);
    b.timers->Stop(kMute, kWindow);
    b.timers->Start(kMute, 10, kWindow);
    b.Pass(1);
    CHECK(b.Muted() && b.On(kMute) && !b.OwesNothing());
    b.Minutes(10);
    CHECK(!b.Muted() && b.OwesNothing() && b.Idle());
}

// With the mute key, in the flyout or in the volume panel: that is over, and nobody needs to be told.
TEST(TimedMuteIsOverWhenSomebodyUnmutes) {
    Bench b;
    b.Start(kMute, 15);
    b.Minutes(3);
    const size_t said = b.notices.shown.size();
    b.system->SetMuted(kSpeakers, false);
    b.Pass(0);
    CHECK(!b.On(kMute) && !b.Muted() && b.OwesNothing() && b.Idle() && b.notices.shown.size() == said);
    // And muted again by hand, it stays muted when the time would have been up.
    b.system->SetMuted(kSpeakers, true);
    b.Minutes(20);
    CHECK(b.Muted());
}

TEST(TimedMuteIsNotForADeviceThatIsMuted) {
    Bench b;
    b.system->SetMuted(kSpeakers, true);
    b.Start(kMute, 15);
    CHECK(!b.On(kMute) && b.Said() == Tr(Str::AlreadyMuted) && b.notices.shown.back().tone == ui::Notice::Tone::Quiet);
    b.Minutes(20);
    CHECK(b.Muted() && b.system->applies == 0 && b.Idle() && b.OwesNothing());
}

TEST(TimedMuteGoesAlongWithTheDefaultDevice) {
    Bench b;
    b.CheckRecords();
    b.system->Plug(kHeadset, 0.7f);
    b.Start(kMute, 15);
    b.Minutes(5);
    b.system->MakeDefault(kHeadset);
    b.Pass(0);
    CHECK(b.Muted(kHeadset) && !b.Muted(kSpeakers) && b.On(kMute));
    b.system->MakeDefault(kSpeakers);
    b.Pass(0);
    CHECK(!b.Muted(kHeadset) && b.Muted(kSpeakers) && b.mutes == 3);
    b.Minutes(10.1);
    CHECK(!b.Muted(kHeadset) && !b.Muted(kSpeakers) && b.OwesNothing() && b.Idle());
    CHECK(b.notices.shown.size() == 2);
}

// One that the user had muted: the time goes on, and it stays as it is.
TEST(TimedMuteLeavesAnotherMutedDeviceMuted) {
    Bench b;
    b.system->Plug(kHeadset, 0.7f);
    (*b.system)[kHeadset].muted = true;
    b.Start(kMute, 15);
    b.system->MakeDefault(kHeadset);
    b.Pass(0);
    CHECK(b.On(kMute) && !b.Muted(kSpeakers));
    b.Minutes(16);
    CHECK(!b.On(kMute) && b.Muted(kHeadset) && b.OwesNothing());
}

// Windows keeps the mute of a device that is unplugged, so it comes back with it.
TEST(TimedMuteIsTakenBackFromADeviceThatWasUnplugged) {
    Bench b;
    b.system->Plug(kHeadset, 0.7f);
    b.Start(kMute, 5);
    b.system->Unplug(kSpeakers);
    b.Pass(0);
    CHECK(b.Muted(kHeadset) && b.Muted(kSpeakers) && b.On(kMute));
    b.Minutes(6);
    CHECK(!b.On(kMute) && !b.Muted(kHeadset) && b.Muted(kSpeakers) && !b.OwesNothing());
    // While it waits for the device, nothing happens.
    const int rings = b.system->rings;
    b.Minutes(60);
    CHECK(b.system->rings == rings && b.system->Alarms() == 0);
    b.system->Plug(kSpeakers);
    b.Pass(0);
    CHECK(!b.Muted(kSpeakers) && b.OwesNothing() && b.Idle());
}
// The same when SoundHUD has been started again in between.
TEST(TimersWaitForAnUnpluggedDeviceAcrossARestart) {
    Bench b;
    b.system->Plug(kHeadset, 0.7f);
    b.Start(kMute, 5);
    b.system->Unplug(kSpeakers);
    b.Pass(0);
    b.Restart();
    CHECK(!b.Muted(kHeadset) && b.Muted(kSpeakers) && !b.OwesNothing());
    b.system->Plug(kSpeakers);
    b.Pass(0);
    CHECK(!b.Muted(kSpeakers) && b.OwesNothing() && b.Idle());
}

TEST(TimedMuteWithoutAnyDevice) {
    Bench b;
    b.system->Unplug(kSpeakers);
    b.Start(kMute, 5);
    CHECK(!b.On(kMute) && b.Said() == Tr(Str::NoOutputDevices) && b.Idle());
    // It goes while the timer runs, and another comes.
    b.system->Plug(kSpeakers);
    b.Start(kMute, 5);
    b.system->Unplug(kSpeakers);
    b.Minutes(1);
    CHECK(b.On(kMute));
    b.system->Plug(kHeadset);
    b.Pass(0);
    CHECK(b.Muted(kHeadset) && b.On(kMute));
    b.system->Plug(kSpeakers, 0.4f, true);
    b.Pass(0);
    CHECK(!b.Muted(kHeadset) && b.Muted(kSpeakers) && b.On(kMute));
    b.Minutes(5);
    CHECK(!b.Muted(kSpeakers) && b.OwesNothing());
}

// As a SoundHUD that runs for a check is refused.
TEST(TimedMuteSaysThatItCouldNotMute) {
    Bench b;
    b.system->refuses = true;
    b.Start(kMute, 15);
    CHECK(!b.On(kMute) && b.Said() == Tr(Str::CouldNotMute) && b.notices.shown.back().window == kWindow && b.OwesNothing() && b.Idle());
    CHECK(b.notices.shown.size() == 1 && b.system->applies == 1);
}

TEST(TimedMuteSaysThatItCouldNotUnmute) {
    Bench b;
    b.Start(kMute, 15);
    b.system->refuses = true;
    b.Stop(kMute);
    CHECK(b.Muted() && b.Said() == Tr(Str::CouldNotUnmute) && !b.OwesNothing() && b.system->applies == 2);
    b.Minutes(10);
    CHECK(b.system->applies == 2);  // asking over and over would not help
    b.system->refuses = false;
    b.Restart();
    CHECK(!b.Muted() && b.OwesNothing());
}

// Without a record of what to give back, a crash would leave the device silent.
TEST(TimersTakeNothingThatCannotBeWrittenDown) {
    Bench b;
    b.Play(L"music");
    CreateDirectoryW((b.path + L".tmp").c_str(), nullptr);  // where the file is written first
    b.Start(kMute, 15);
    CHECK(!b.Muted() && !b.On(kMute) && b.Said() == Tr(Str::CouldNotMute) && b.system->applies == 0);
    b.Start(kSleep, 5);
    b.Minutes(6);
    CHECK(b.system->applies == 0 && b.pauses.size() == 1 && !b.On(kSleep));  // the volume stays, the music ends
    RemoveDirectoryW((b.path + L".tmp").c_str());
}

TEST(TimedMuteStartedAnewGoesOnForThatLong) {
    Bench b;
    b.Start(kMute, 5);
    b.Minutes(4);
    b.Start(kMute, 30);
    CHECK(b.system->applies == 1 && Near(b.timers->Now(kMute).left, 1800, 0.1));
    b.Minutes(29);
    CHECK(b.Muted());
    b.Minutes(2);
    CHECK(!b.Muted() && b.OwesNothing());
}

// ---- the sleep timer

TEST(SleepTimerFadesPausesAndPutsTheVolumeBack) {
    Bench b;
    b.CheckRecords();
    b.Play(L"music");
    b.Play(L"radio", media::Playback::Changing);
    b.Play(L"video", media::Playback::Paused);
    audio::Session& s = b.PlayGame();
    b.Start(kSleep, 30);
    CHECK(b.On(kSleep) && b.timers->Now(kSleep).left == 1830 && b.Said() == Tr(Str::Minutes, 30) && b.system->applies == 0);
    b.Minutes(29.99);
    CHECK(b.Volume() == 0.4f && b.system->applies == 0 && b.system->Alarms() == 1);
    b.Pass(0.6 + 15);
    CHECK(Near(b.Volume(), 0.2, 0.004) && b.pauses.empty() && Near(b.timers->Now(kSleep).left, 15, 0.1));
    CHECK(b.steps > 100);
    s.peak = 0;  // the program plays what the player is told
    b.Pass(15.1);
    CHECK(b.Volume() == 0 && (b.pauses == std::vector<std::wstring>{L"music", L"radio"}) && b.On(kSleep) && !b.OwesNothing());
    b.Pass(6);
    CHECK(Near(b.Volume(), 0.4) && !b.Muted() && !b.On(kSleep) && b.OwesNothing() && b.Idle());
    CHECK(b.Said() == Tr(Str::PlaybackPaused) && b.notices.shown.size() == 2);
}

// With nothing playing there is nothing to say at the end.
TEST(SleepTimerWithNothingPlaying) {
    Bench b;
    b.PlayGame(0);
    b.Start(kSleep, 5);
    b.Minutes(6);
    CHECK(!b.On(kSleep) && Near(b.Volume(), 0.4) && b.pauses.empty() && b.notices.shown.size() == 1 && b.Idle());
}

TEST(SleepTimerMutesWhatCannotBePaused) {
    Bench b;
    b.CheckRecords();
    b.Play(L"music");
    b.PlayGame();
    b.Start(kSleep, 5);
    b.Minutes(6);
    TimerState now = b.timers->Now(kSleep);
    CHECK(b.Muted() && Near(b.Volume(), 0.4) && now.on && now.muted && now.left == 0);
    CHECK(b.Said() == Tr(Str::Muted) && b.notices.shown.back().title == Tr(Str::SleepTimer) && b.notices.shown.size() == 2);
    CHECK(!b.OwesNothing() && b.mutes == 1);
    // Until somebody unmutes it, all night if need be.
    b.Minutes(480);
    CHECK(b.Muted() && b.timers->Now(kSleep).muted);
    b.system->SetMuted(kSpeakers, false);
    b.Pass(0);
    CHECK(!b.On(kSleep) && !b.Muted() && Near(b.Volume(), 0.4) && b.OwesNothing() && b.Idle() && b.notices.shown.size() == 2);
}

TEST(SleepTimerThatHasMutedIsEndedFromTheWheel) {
    Bench b;
    b.PlayGame();
    b.Start(kSleep, 5);
    b.Minutes(6);
    CHECK(b.Sector(kSleep).Describe(kWindow).detail == Tr(Str::MutedValue) && b.Sector(kSleep).Describe(kWindow).on);
    b.Sector(kSleep).Run(kWindow);
    b.Pass(0);
    CHECK(!b.Muted() && !b.On(kSleep) && b.Said() == Tr(Str::Unmuted) && b.OwesNothing() && b.Idle());
}

// The system sounds, programs muted in the mixer and those on another device do not keep anybody awake.
TEST(SleepTimerListensToWhatCanBeHeard) {
    Bench b;
    b.PlayGame().muted = true;
    b.sessions->PlaySystemSounds().peak = 0.5f;
    b.sessions->Play(L"C:\\call.exe", 9, kHeadset).peak = 0.5f;
    b.sessions->Play(L"C:\\low.exe", 10).peak = 0.0001f;
    b.Start(kSleep, 5);
    b.Minutes(6);
    CHECK(!b.Muted() && !b.On(kSleep) && Near(b.Volume(), 0.4));
}

// A pause in what is played is no silence: it is listened for a while.
TEST(SleepTimerWaitsForAQuietPassage) {
    Bench b;
    audio::Session& s = b.PlayGame(0);
    b.Start(kSleep, 5);
    b.Pass(330 + 3);
    CHECK(b.On(kSleep) && b.Volume() == 0);
    s.peak = 0.3f;
    b.Pass(1);
    CHECK(b.Muted() && b.timers->Now(kSleep).muted);
}

TEST(SleepTimerEndsWhenSomebodyTurnsTheVolumeUp) {
    Bench b;
    b.Play(L"music");
    b.Start(kSleep, 5);
    b.Pass(300 + 20);
    CHECK(b.Volume() < 0.15f);
    b.system->SetVolume(kSpeakers, b.Volume() + 0.02f);  // one press of the key
    b.Pass(0.2);
    CHECK(!b.On(kSleep) && Near(b.Volume(), 0.4) && b.OwesNothing() && b.Said() == Tr(Str::TurnedOff) && b.Idle());
    b.Minutes(5);
    CHECK(b.pauses.empty());
    // Louder than it was: that is how it stays.
    b.Start(kSleep, 5);
    b.Pass(300 + 20);
    b.system->SetVolume(kSpeakers, 0.8f);
    b.Pass(1);
    CHECK(!b.On(kSleep) && Near(b.Volume(), 0.8) && b.OwesNothing());
}

// A step of ours that was on its way when somebody turned the volume up must not take that back.
TEST(SleepTimerNeverTurnsDownWhatWasJustTurnedUp) {
    Bench b;
    b.Start(kSleep, 5);
    b.Pass(300 + 20);
    const float before = b.Volume();
    b.system->beforeApply = [&](const std::vector<SoundChange>& changes) {
        if (changes[0].from) (*b.system)[kSpeakers].volume = before + 0.02f;
    };
    b.Pass(0.1);
    b.system->beforeApply = {};
    b.Pass(0.2);
    CHECK(!b.On(kSleep) && Near(b.Volume(), 0.4) && b.OwesNothing());
}

// Turned down, it goes on falling from there, and is what it was afterwards.
TEST(SleepTimerGoesOnWhenSomebodyTurnsTheVolumeDown) {
    Bench b;
    b.Start(kSleep, 5);
    b.Pass(300 + 10);
    b.system->SetVolume(kSpeakers, 0.1f);
    b.Pass(1);
    CHECK(b.On(kSleep) && Near(b.Volume(), 0.1, 0.004));
    b.Pass(14);
    CHECK(b.Volume() < 0.1f);
    b.Pass(20);
    CHECK(!b.On(kSleep) && Near(b.Volume(), 0.4) && b.OwesNothing());
}

TEST(SleepTimerIsCancelledAtEveryPoint) {
    for (const double at : {10.0, 299.0, 300.5, 315.0, 329.9, 330.1, 332.0, 333.5}) {
        Bench b;
        b.Play(L"music");
        b.Start(kSleep, 5);
        b.Pass(at);
        CHECK(b.On(kSleep));
        b.Stop(kSleep);
        CHECK(!b.On(kSleep) && Near(b.Volume(), 0.4) && !b.Muted() && b.OwesNothing() && b.Idle() && b.Said() == Tr(Str::TurnedOff));
        CHECK(b.pauses.size() == (at > 330 ? 1u : 0u));
    }
}

TEST(SleepTimerGoesAlongWithTheDefaultDevice) {
    Bench b;
    b.system->Plug(kHeadset, 0.8f);
    b.Start(kSleep, 5);
    b.Pass(300 + 15);
    b.system->MakeDefault(kHeadset);
    b.Pass(1);
    CHECK(Near(b.Volume(kSpeakers), 0.4) && Near(b.Volume(kHeadset), 0.8 * 14 / 30, 0.01) && b.On(kSleep));
    // Pulled out, it comes back as low as it was, and gets its volume then.
    b.system->Unplug(kHeadset);
    b.Pass(1);
    CHECK(b.Volume(kHeadset) < 0.5f && Near(b.Volume(kSpeakers), 0.4 * 13 / 30, 0.01));
    b.Pass(20);
    CHECK(!b.On(kSleep) && Near(b.Volume(kSpeakers), 0.4) && !b.OwesNothing());
    b.system->Plug(kHeadset);
    b.Pass(0);
    CHECK(Near(b.Volume(kHeadset), 0.8) && b.OwesNothing() && b.Idle());
}

// A player that does not answer is not waited for, and then it is one of those who play on.
TEST(SleepTimerDoesNotWaitForAPlayerThatHangs) {
    Bench b;
    b.obedient = false;
    b.Play(L"music");
    b.players->Set(b.playing);
    b.PlayGame();
    b.Start(kSleep, 5);
    for (int i = 0; i < 40 && !b.Muted(); ++i) b.Pass(i ? 1 : 300), b.players->Tell();
    CHECK(b.Muted() && b.players->sent.size() == 1);
}

// Refused, as a SoundHUD that runs for a check is: the rest is done all the same, and nothing is tried over and over.
TEST(SleepTimerWithoutAVolumeToTakeDown) {
    Bench b;
    b.Play(L"music");
    b.system->refuses = true;
    b.Start(kSleep, 5);
    b.Minutes(6);
    CHECK(b.pauses.size() == 1 && !b.On(kSleep) && b.system->applies == 1 && b.Volume() == 0.4f && b.OwesNothing() && b.Idle());
    CHECK(b.Said() == Tr(Str::PlaybackPaused));
    b.PlayGame();
    b.Start(kSleep, 5);
    b.Minutes(6);
    CHECK(!b.On(kSleep) && b.Said() == Tr(Str::CouldNotMute) && b.OwesNothing() && b.Idle() && b.system->applies == 3);
}

// ---- both at once

TEST(TimedMuteRunsOutBeforeTheSleepTimer) {
    Bench b;
    b.Play(L"music");
    b.Start(kMute, 5);
    b.Start(kSleep, 15);
    b.Minutes(6);
    CHECK(!b.On(kMute) && !b.Muted() && b.On(kSleep));
    b.Minutes(10);
    CHECK(!b.On(kSleep) && b.pauses.size() == 1 && Near(b.Volume(), 0.4) && !b.Muted() && b.OwesNothing() && b.Idle());
}

// What plays on would be heard when the mute is over. So the sleep timer keeps it muted.
TEST(SleepTimerTakesOverTheTimedMute) {
    Bench b;
    b.PlayGame();
    b.Start(kMute, 10);
    b.Start(kSleep, 5);
    b.Minutes(6);
    CHECK(b.On(kMute) && b.timers->Now(kSleep).muted && b.Muted() && Near(b.Volume(), 0.4) && b.Said() == Tr(Str::Muted));
    const size_t said = b.notices.shown.size();
    b.Minutes(5);
    CHECK(!b.On(kMute) && b.timers->Now(kSleep).muted && b.Muted() && b.notices.shown.size() == said);
    b.Stop(kSleep);
    CHECK(!b.Muted() && b.OwesNothing() && b.Idle());
    // Unmuted by somebody: both are over.
    b.Start(kMute, 10);
    b.Start(kSleep, 5);
    b.Minutes(6);
    b.system->SetMuted(kSpeakers, false);
    b.Pass(0);
    CHECK(!b.On(kMute) && !b.On(kSleep) && !b.Muted() && b.OwesNothing() && b.Idle());
}

TEST(TimedMuteRunsOutWhileTheVolumeFalls) {
    Bench b;
    b.Play(L"music");
    b.Start(kSleep, 10);
    b.Pass(15);
    b.Start(kMute, 10);  // 15 s into the half minute
    b.Pass(600 - 1);
    CHECK(b.Muted() && b.On(kMute) && Near(b.Volume(), 0.4 * 16 / 30, 0.02));
    b.Pass(2);
    // Our own unmuting is nobody who wants to hear something.
    CHECK(!b.Muted() && !b.On(kMute) && b.On(kSleep) && b.Volume() < 0.2f);
    b.Pass(25);
    CHECK(!b.On(kSleep) && b.pauses.size() == 1 && Near(b.Volume(), 0.4) && b.OwesNothing() && b.Idle());
}

TEST(UnmutingWhileTheVolumeFallsEndsBoth) {
    Bench b;
    b.Start(kMute, 60);
    b.Start(kSleep, 5);
    b.Pass(300 + 10);
    b.system->SetMuted(kSpeakers, false);
    b.Pass(0.2);
    CHECK(!b.On(kMute) && !b.On(kSleep) && Near(b.Volume(), 0.4) && !b.Muted() && b.OwesNothing() && b.Idle());
}

// ---- the computer sleeps

TEST(TimedMuteRunsOutWhileTheComputerSleeps) {
    Bench b;
    b.Start(kMute, 15);
    b.Minutes(1);
    b.system->Sleep(3600 * 8);
    b.Pass(0);
    CHECK(!b.Muted() && !b.On(kMute) && b.OwesNothing() && b.Idle());
    // Awake again before the time is up: the time goes on by the clock.
    b.Start(kMute, 15);
    b.system->Sleep(600);
    b.Pass(0);
    CHECK(b.Muted() && Near(b.timers->Now(kMute).left, 300, 0.1));
    b.Pass(301);
    CHECK(!b.Muted());
}

// Nobody wants their music paused in the morning.
TEST(SleepTimerThatRanOutWhileTheComputerSleptDoesNothing) {
    Bench b;
    b.Play(L"music");
    b.Start(kSleep, 30);
    b.Minutes(20);
    b.system->Sleep(3600 * 8);
    b.Minutes(2);
    CHECK(!b.On(kSleep) && b.pauses.empty() && b.system->applies == 0 && b.Idle() && b.notices.shown.size() == 1);
    // A little late is in time.
    b.Start(kSleep, 5);
    b.Minutes(4);
    b.system->Sleep(80);
    b.Minutes(1);
    CHECK(!b.On(kSleep) && b.pauses.size() == 1);
}

TEST(SleepInTheMiddleOfTheFadeGivesTheVolumeBack) {
    Bench b;
    b.Play(L"music");
    b.Start(kSleep, 5);
    b.Pass(300 + 15);
    b.system->Sleep(3600);
    b.Pass(1);
    CHECK(!b.On(kSleep) && Near(b.Volume(), 0.4) && b.pauses.empty() && b.OwesNothing() && b.Idle());
}

// Somebody sets the clock back: the timer ends at the time it was to end.
TEST(TimersGoByTheClock) {
    Bench b;
    b.Start(kMute, 15);
    b.system->now -= 600;
    b.Minutes(16);
    CHECK(b.Muted() && b.On(kMute));
    b.Minutes(10);
    CHECK(!b.Muted() && !b.On(kMute));
}

// ---- exit, sign-off and crash

namespace {

// Everything there is to go through: the mute runs out, the volume falls, a program plays on.
void PlayThrough(Bench& b) {
    b.Play(L"music");
    b.PlayGame();
    b.system->Plug(kHeadset, 0.8f);
    b.Start(kMute, 5);
    b.Start(kSleep, 5);
}

}  // namespace

TEST(TimersGiveEverythingBackOnExit) {
    for (const double at : {0.0, 100.0, 299.0, 300.2, 310.0, 329.9, 330.5, 332.0, 340.0, 400.0}) {
        Bench b;
        PlayThrough(b);
        b.Pass(at);
        // The default device changes as SoundHUD exits, half of the time.
        if (static_cast<int>(at) % 20) b.system->MakeDefault(kHeadset), b.Pass(0);
        b.Exit();
        CHECK(!b.Muted() && Near(b.Volume(), 0.4) && !b.Muted(kHeadset) && Near(b.Volume(kHeadset), 0.8) && b.OwesNothing());
        // Only a sleep timer that has time left outlives SoundHUD.
        b.Restart();
        CHECK(!b.On(kMute) && b.On(kSleep) == (at < 300) && !b.Muted() && Near(b.Volume(), 0.4));
    }
}

TEST(TimersGiveEverythingBackAfterACrash) {
    for (double at = 1; at < 345; at += at < 299 || at > 336 ? 20 : 0.35) {
        Bench b;
        b.CheckRecords();
        PlayThrough(b);
        b.Pass(at);
        b.Kill();
        b.Restart();
        CHECK(!b.Muted() && Near(b.Volume(), 0.4) && b.OwesNothing() && !b.On(kMute) && b.On(kSleep) == (at < 300));
    }
}

// What somebody has changed between the crash and the next start stays as they put it.
TEST(TimersGiveBackNothingThatWasChangedSince) {
    Bench b;
    b.Start(kSleep, 5);
    b.Pass(300 + 20);
    b.Kill();
    (*b.system)[kSpeakers].volume = 0.6f;
    b.Restart();
    CHECK(Near(b.Volume(), 0.6) && b.OwesNothing() && b.Idle() && b.system->applies > 0);
    b.Start(kMute, 5);
    b.Kill();
    (*b.system)[kSpeakers].muted = false;
    const int applies = b.system->applies;
    b.Restart();
    CHECK(b.OwesNothing() && b.Idle() && b.system->applies == applies);
}

TEST(SleepTimerGoesOnWhenSoundHUDIsBack) {
    Bench b;
    b.Play(L"music");
    b.Start(kSleep, 30);
    b.Minutes(10);
    b.Restart();
    CHECK(b.On(kSleep) && Near(b.timers->Now(kSleep).left, 20 * 60 + 30, 1) && b.timers->Now(kSleep).length == 1830);
    b.Exit();
    b.system->Sleep(300);
    b.Restart();
    b.Minutes(16);
    CHECK(!b.On(kSleep) && b.pauses.size() == 1 && Near(b.Volume(), 0.4));
    // Run out while SoundHUD was not there: over.
    b.Start(kSleep, 5);
    b.Exit();
    b.system->Sleep(600);
    b.Restart();
    b.Minutes(2);
    CHECK(!b.On(kSleep) && b.pauses.size() == 1 && b.Idle() && b.File().find("ends") == std::string::npos);
}

TEST(TimersLeaveItToTheNextStartWhenTheAudioServiceHangs) {
    Bench b;
    b.Start(kMute, 15);
    b.system->dead = true;
    b.Exit();
    CHECK(b.Muted() && !b.OwesNothing());
    b.system->dead = false;
    b.Restart();
    CHECK(!b.Muted() && b.OwesNothing());
}

// The panel and the widget may outlive the sectors.
TEST(TimersDoNothingOnceSoundHUDExits) {
    Bench b;
    const std::shared_ptr<Timers> timers = b.timers;
    int told = 0;
    const std::shared_ptr<void> watch = timers->Watch([&] { ++told; });
    b.Start(kMute, 15);
    b.Exit();
    told = 0;
    timers->Start(kSleep, 5, nullptr);
    timers->SetMinutes(kMute, 90);
    timers->Stop(kMute, nullptr);
    CHECK(!timers->Now(kMute).on && !timers->Now(kSleep).on && !told && b.system->Alarms() == 0);
}

// ---- for whoever looks

TEST(TimersTellWhoLooksWhenTheTimeShownChanges) {
    Bench b;
    b.Start(kMute, 120);
    CHECK(b.system->Alarms() == 1);
    std::vector<std::wstring> seen;
    std::shared_ptr<void> watch = b.timers->Watch([&] { seen.push_back(Words(Shown(b.timers->Now(kMute).left))); });
    CHECK(b.system->Alarms() == 2);
    b.Minutes(10);
    // A ring of 240 steps moves every half minute of two hours, and the words change once a minute.
    CHECK(seen.size() >= 18 && seen.size() <= 21 && seen.back() == Words(Shown(110 * 60)));
    b.Minutes(109);
    seen.clear();
    b.Pass(59.5);
    CHECK(seen.size() >= 57 && seen.size() <= 62 && seen.back() == Words(Shown(1)));
    // Right at once when the computer wakes.
    b.Start(kMute, 60);
    seen.clear();
    b.system->Sleep(1800);
    CHECK(!seen.empty() && seen.back() == Words(Shown(1800)));
    watch.reset();
    CHECK(b.system->Alarms() == 1);
    const int rings = b.system->rings;
    b.Minutes(20);
    CHECK(b.system->rings == rings);
}

TEST(TimersTellWhoLooksWhenOneGoesOnOrOff) {
    Bench b;
    int told = 0;
    const std::shared_ptr<void> watch = b.timers->Watch([&] { ++told; });
    CHECK(b.system->Alarms() == 0);  // with nothing running, nothing to wait for
    b.Start(kSleep, 5);
    CHECK(told == 1);
    b.Stop(kSleep);
    CHECK(told == 2 && b.system->Alarms() == 0);
    b.timers->SetMinutes(kSleep, 45);
    CHECK(told == 3 && b.timers->Minutes(kSleep) == 45);
    b.timers->SetMinutes(kSleep, 46);  // not to be chosen
    CHECK(told == 3 && b.timers->Minutes(kSleep) == 45);
}

// ---- the sectors

TEST(TimerSectorsShowWhatTheyWillDo) {
    SpeakingIn english(Language::English);
    Bench b;
    SectorAction& mute = b.Sector(kMute);
    wheel::Item item = mute.Describe(kWindow);
    CHECK(item.label == L"Timed mute" && item.detail == L"15 min" && !item.on && item.glyph == kTimersGlyph);
    CHECK(b.Sector(kSleep).Describe(kWindow).label == L"Sleep timer" && b.Sector(kSleep).Describe(kWindow).detail == L"30 min");
    b.Sector(kSleep).Dismiss();
    mute.Run(kWindow);
    b.Minutes(1.2);
    item = mute.Describe(kWindow);
    CHECK(item.on && item.detail == L"14 min left");
    // While the wheel is held open, the time goes on.
    b.sectorsChanged = 0;
    b.Minutes(1);
    CHECK(b.sectorsChanged >= 1 && mute.Describe(kWindow).detail == L"13 min left");
    mute.Run(kWindow);
    b.Pass(0);
    CHECK(!b.Muted() && !mute.Describe(kWindow).on);
    mute.Dismiss();
    CHECK(b.Idle());
    SpeakingIn chinese(Language::Chinese);
    mute.Run(kWindow);
    b.Pass(0);
    CHECK(mute.Describe(kWindow).detail == L"剩余 15 分钟");
}

TEST(TimerSectorsAreScrolledThroughTheMinutes) {
    SpeakingIn english(Language::English);
    Bench b;
    SectorAction& mute = b.Sector(kMute);
    wheel::Center center;
    CHECK(!mute.Scroll(0, &center));
    CHECK(mute.Scroll(1, &center) && center.value == L"30" && center.caption == L"min");
    CHECK(mute.Scroll(0, &center) && center.value == L"30");
    CHECK(mute.Scroll(-3, &center) && center.value == L"5");
    CHECK(mute.Scroll(-1, &center) && center.value == L"5");
    CHECK(mute.Scroll(20, &center) && center.value == L"120");
    mute.Dismiss();
    CHECK(!mute.Scroll(0, &center) && b.timers->Minutes(kMute) == 15 && !b.On(kMute));
    CHECK(mute.Scroll(2, &center) && center.value == L"45");
    mute.Run(kWindow);
    b.Pass(0);
    CHECK(b.On(kMute) && b.timers->Now(kMute).length == 45 * 60);
    // While it runs, another length starts it anew, and releasing without one ends it.
    mute.Scroll(1, &center);
    CHECK(center.value == L"60");
    mute.Run(kWindow);
    CHECK(b.On(kMute) && b.timers->Now(kMute).length == 3600);
    mute.Run(kWindow);
    b.Pass(0);
    CHECK(!b.On(kMute));
    // The next time, also after a restart, it begins there.
    b.Restart();
    CHECK(b.Sector(kMute).Describe(kWindow).detail == L"60 min" && b.timers->Minutes(kSleep) == 30);
}

TEST(TheTimersAreFoundByTheirSectors) {
    Bench b;
    CHECK(TimersOf(*b.actions) == b.timers);
    CHECK(!TimersOf(Actions()));
}
