// The rules at work: that they listen to nothing while they are off, what they do when they are on, and who wins when others
// want something else.
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "check.h"
#include "core/tr.h"
#include "fake_keyboard.h"
#include "features/solo.h"
#include "features/timers.h"
#include "posted.h"
#include "rules_at.h"

using namespace mixbar;
using audio::DeviceForm;
using rules::AppVolumes;
using rules::VolumeLimit;

namespace {

const std::wstring kPlayer = L"C:\\Programs\\Player\\player.exe", kGame = L"D:\\Games\\game.exe";

struct Computer {
    UiThread thread;
    Store settings, state;
    FakeNotices notices;
    FakeShell shell;
    FakeKeyboard keyboard;
    Services services{settings, state, notices, shell, [] {}, {}, keyboard.keys};
    RulesAt at{services};

    // The timers and Solo take nothing that they cannot write down, so there is a file.
    Computer() {
        wchar_t folder[MAX_PATH] = L"", name[MAX_PATH] = L"";
        GetTempPathW(MAX_PATH, folder);
        GetTempFileNameW(folder, L"mxr", 0, name);
        file = name;
        DeleteFileW(name);
        state.Load(file);
        at.system->Plug(L"speakers", 0.5f, true);
    }
    ~Computer() {
        state.Finish();
        DeleteFileW(file.c_str());
    }
    std::wstring file;
    explicit Computer(const char* set) : Computer() {
        const json::Value root = *json::Parse(set);
        for (const auto& [name, value] : root.Members()) settings.Set(name, value);
        at.Start();
        Settle();
    }
    // Everything that is under way arrives.
    void Settle(double seconds = 0) {
        for (int i = 0; i < 3; ++i) {
            Deliver();
            at.sessions->Pump();
            at.system->Pass(i == 1 ? seconds : 0);
        }
        Deliver();
    }
    static void Deliver() {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
    }
    // A program starts to play, as Windows has it.
    void Play(const std::wstring& path, DWORD pid) {
        FakeSessions::Session& s = at.sessions->Play(path, pid);
        s.identifier = L"{speakers}|\\Device\\HarddiskVolume3" + path.substr(2) + L"%b{00000000-0000-0000-0000-000000000000}";
        if (const auto v = at.sessions->volumes.find(s.identifier); v != at.sessions->volumes.end()) s.volume = v->second;
        at.sessions->Tell();
        Settle();
    }
    void Set(DWORD pid, float volume) {
        at.sessions->SetVolume(pid, volume);
        at.sessions->Tell();
        Settle();
    }
    void Quit(DWORD pid) {
        at.sessions->Quit(pid);
        at.sessions->Tell();
        Settle();
    }
    int AppPercent(DWORD pid) const { return static_cast<int>(std::lround(at.sessions->Volume(pid) * 100)); }
    int Percent(const std::wstring& device = L"speakers") { return static_cast<int>(std::lround((*at.system)[device].volume * 100)); }
    std::wstring Set(const wchar_t* name) {
        const std::string text = json::Dump(settings.Root()[L"rules"][name]);
        return std::wstring(text.begin(), text.end() - 1);
    }
    bool ListensToNothing() {
        return !at.system->Watched() && at.system->Alarms() == 0 && at.sessions->Subscribers() == 0 && at.players->Subscribers() == 0 &&
               at.outputs->Watchers() == 0 && !at.sleep && at.volume->Listeners() == 0 && keyboard.Tap(VK_VOLUME_UP);
    }
};

media::Player Plays(const std::wstring& id, media::Playback playback = media::Playback::Playing) {
    media::Player p;
    p.ref = {id};
    p.name = id;
    p.playback = playback;
    return p;
}

audio::OutputDevice Boxes() { return {L"s", L"Speakers", L"Realtek(R) Audio", DeviceForm::Speakers}; }
audio::OutputDevice Phones() { return {L"h", L"Headphones", L"WH-1000XM5", DeviceForm::Headphones}; }

}  // namespace

TEST(RulesThatAreOffListenToNothing) {
    Computer c("{}");
    CHECK(c.ListensToNothing());
    CHECK(c.at.readings == 0 && c.settings.Root().Members().empty() && c.state.Root().Members().empty());
    const rules::Rules& r = *c.at.rules;
    CHECK(!r.KeepsAppVolumes() && r.NewAppVolume() == AppVolumes::kAsIs && !r.PausesWhenUnplugged() && !r.TakesVolumeKeys());
    CHECK(r.Limit(L"speakers") == VolumeLimit::kNone);
}

TEST(EachRuleListensToWhatItNeedsAndToNothingOnceItIsOff) {
    Computer c("{}");
    rules::Rules& r = *c.at.rules;
    r.SetLimit(L"speakers", 60);
    c.Settle();
    CHECK(c.at.system->Watchers() == 1 && c.at.sessions->Subscribers() == 0 && c.at.outputs->Watchers() == 0);
    r.SetLimit(L"speakers", VolumeLimit::kNone);
    c.Settle();
    CHECK(c.ListensToNothing());

    r.KeepAppVolumes(true);
    r.SetNewAppVolume(30);
    c.Settle();
    CHECK(c.at.sessions->Subscribers() == 1 && !c.at.system->Watched());
    r.KeepAppVolumes(false);
    c.Settle();
    CHECK(c.at.sessions->Subscribers() == 1);
    r.SetNewAppVolume(AppVolumes::kAsIs);
    c.Settle();
    CHECK(c.ListensToNothing());

    r.PauseWhenUnplugged(true);
    CHECK(c.at.outputs->Watchers() == 1 && c.at.sleep && c.at.players->Subscribers() == 0);
    r.PauseWhenUnplugged(false);
    CHECK(c.ListensToNothing());
    CHECK(c.settings.Root()[L"rules"].Members().empty());
}

TEST(WithEveryRuleOnAndNothingHappeningNoTimeIsSpent) {
    Computer c(R"({"rules":{"volumeLimits":{"speakers":60},"keepAppVolumes":true,"newAppVolume":40,"pauseOnUnplug":true,"volumeKeys":true}})");
    c.Play(kPlayer, 10);
    c.Settle(60);
    CHECK(c.at.system->Alarms() == 0);
    const int rings = c.at.system->rings, applies = c.at.system->applies + c.at.sessions->applies;
    c.Settle(24 * 3600);
    CHECK(c.at.system->rings == rings && c.at.system->applies + c.at.sessions->applies == applies);
}

TEST(WhatIsSetIsInTheSettingsAndCountsAgainNextTime) {
    Computer c("{}");
    rules::Rules& r = *c.at.rules;
    r.SetLimit(L"speakers", 60);
    r.SetLimit(L"headphones", 30);
    r.KeepAppVolumes(true);
    r.SetNewAppVolume(45);
    r.PauseWhenUnplugged(true);
    CHECK(c.Set(L"newAppVolume") == L"45" && c.Set(L"keepAppVolumes") == L"true" && c.Set(L"pauseOnUnplug") == L"true");
    c.at.rules.reset();
    CHECK(c.ListensToNothing());
    rules::Rules& again = c.at.Start();
    CHECK(again.Limit(L"speakers") == 60 && again.Limit(L"headphones") == 30 && again.KeepsAppVolumes() && again.NewAppVolume() == 45);
    CHECK(again.PausesWhenUnplugged() && !again.TakesVolumeKeys());
}

TEST(SettingsThatMakeNoSenseAreRulesThatAreOff) {
    Computer c(R"({"rules":{"volumeLimits":{"speakers":"loud","a":-3,"b":170,"c":2},"keepAppVolumes":3,"newAppVolume":0,"pauseOnUnplug":"yes","volumeKeys":null}})");
    const rules::Rules& r = *c.at.rules;
    CHECK(r.Limit(L"speakers") == 100 && r.Limit(L"a") == 100 && r.Limit(L"b") == 100 && r.Limit(L"c") == VolumeLimit::kLeast);
    CHECK(!r.KeepsAppVolumes() && r.NewAppVolume() == 100 && !r.PausesWhenUnplugged() && !r.TakesVolumeKeys());
}

// ---------------------------------------------------------------- the limit

TEST(TheLimitHoldsOnEveryDeviceThatHasOneAndComesWithIt) {
    Computer c(R"({"rules":{"volumeLimits":{"speakers":60,"headphones":30}}})");
    c.at.system->SetVolume(L"speakers", 1.0f);
    c.Settle();
    CHECK(c.Percent() == 60);
    c.at.system->Plug(L"headphones", 0.9f, true);  // as loud as it was when it was last here
    c.Settle();
    CHECK(c.Percent(L"headphones") == 30);
    c.at.system->Unplug(L"headphones");
    c.Settle();
    (*c.at.system)[L"headphones"].volume = 0.8f;
    c.at.system->Plug(L"headphones");
    c.Settle(0.1);
    CHECK(c.Percent(L"headphones") == 30 && c.notices.shown.empty());
}

TEST(AProgramThatKeepsTurningTheDeviceUpIsToldOfOnce) {
    Computer c(R"({"rules":{"volumeLimits":{"speakers":60}}})");
    for (int i = 0; i < 3000; ++i) {
        c.at.system->SetVolume(L"speakers", 1.0f);
        c.at.system->Pass(0.01);
    }
    CHECK(c.at.system->applies < 220);
    CHECK(c.notices.shown.size() == 1 && c.notices.shown[0].title == Tr(Str::VolumeLimit) && c.notices.shown[0].text == Tr(Str::KeepsBeingTurnedUp));
    c.at.system->Pass(11);
    CHECK(c.Percent() == 60 && c.at.system->Alarms() == 0);
}

TEST(SwitchedOffInTheMiddleOfThatNothingIsLeftOfTheLimit) {
    Computer c(R"({"rules":{"volumeLimits":{"speakers":60}}})");
    for (int i = 0; i < 1000; ++i) {
        c.at.system->SetVolume(L"speakers", 1.0f);
        c.at.system->Pass(0.01);
    }
    CHECK(c.at.system->Alarms() == 1);
    c.at.rules->SetLimit(L"speakers", VolumeLimit::kNone);
    CHECK(c.ListensToNothing());
    c.at.system->Pass(60);
    CHECK(c.Percent() == 100);
}

TEST(TheSleepTimerAndTheLimit) {
    Computer c(R"({"rules":{"volumeLimits":{"speakers":80}}})");
    Actions actions;
    const auto timers = RegisterTimers(c.services, actions, {c.at.system, c.at.players, c.at.sessions});
    c.at.players->Set({});
    c.at.system->SetVolume(L"speakers", 0.7f);
    c.Settle();
    timers->Start(TimerKind::Sleep, 5, nullptr);
    c.at.system->Pass(5 * 60 + 15);
    CHECK(timers->Now(TimerKind::Sleep).on && c.Percent() < 60 && c.Percent() > 5);  // it is falling
    // The limit comes down meanwhile, below what the timer will give back but above what there is now.
    const int there = c.Percent();
    c.at.rules->SetLimit(L"speakers", 65);
    c.Settle();
    CHECK(c.Percent() <= there && timers->Now(TimerKind::Sleep).on);
    c.at.system->Pass(16);
    c.at.players->Set({});
    for (int i = 0; i < 100; ++i) c.Settle(0.1);
    CHECK(!timers->Now(TimerKind::Sleep).on);
    CHECK(c.Percent() == 65);  // not the 70 from before
    timers->Close();
}

TEST(TheTimedMuteAndTheLimitDoNotTouchEachOther) {
    Computer c(R"({"rules":{"volumeLimits":{"speakers":60}}})");
    Actions actions;
    const auto timers = RegisterTimers(c.services, actions, {c.at.system, c.at.players, c.at.sessions});
    timers->Start(TimerKind::Mute, 5, nullptr);
    c.Settle();
    CHECK((*c.at.system)[L"speakers"].muted);
    c.at.system->SetVolume(L"speakers", 0.9f);
    c.Settle();
    CHECK(c.Percent() == 60 && (*c.at.system)[L"speakers"].muted && timers->Now(TimerKind::Mute).on);
    c.at.system->Pass(301);
    CHECK(c.Percent() == 60 && !(*c.at.system)[L"speakers"].muted);
    timers->Close();
}

// ---------------------------------------------------------------- what programs are set to

TEST(KeptVolumesOutliveMixbarHoweverItEnds) {
    Computer c(R"({"rules":{"keepAppVolumes":true}})");
    c.Play(kPlayer, 10);
    c.Settle(10);
    c.Set(10, 0.4f);
    c.Settle(3);
    CHECK(c.state.Root()[L"rules"][L"volumes"].Items().size() == 1);
    c.at.rules.reset();
    // While it is gone the program starts again and does what it likes.
    c.Quit(10);
    c.Play(kPlayer, 11);
    c.Set(11, 1.0f);
    c.at.Start();
    c.Settle(10);
    CHECK(c.AppPercent(11) == 100);  // nobody knows who did that
    c.Quit(11);
    c.Play(kPlayer, 12);
    CHECK(c.AppPercent(12) == 40);
    c.at.rules->KeepAppVolumes(false);
    CHECK(!c.state.Root()[L"rules"].Find(L"volumes"));
}

TEST(AVolumeSetInMixbarIsKeptAtOnce) {
    Computer c(R"({"rules":{"keepAppVolumes":true}})");
    c.Play(kPlayer, 10);
    const std::shared_ptr<audio::Sessions> hand = c.at.rules->ByHand();
    hand->Apply({{.instance = c.at.sessions->world[0].instance, .volume = 0.6f}});
    c.Settle();
    CHECK(c.AppPercent(10) == 60 && c.state.Root()[L"rules"][L"volumes"].Items().size() == 1);
    c.Set(10, 1.0f);  // the program, in its first seconds
    CHECK(c.AppPercent(10) == 60);
    // A mute is no volume.
    hand->Apply({{.instance = c.at.sessions->world[0].instance, .muted = true}});
    c.Settle();
    CHECK(c.at.sessions->Muted(10) && c.AppPercent(10) == 60);
    // The panel may have it longer than there are rules.
    c.at.rules.reset();
    hand->Apply({{.instance = c.at.sessions->world[0].instance, .volume = 0.3f}});
    c.Settle();
    CHECK(c.AppPercent(10) == 30);
}

TEST(SoloMutesAndTheRulesSetTheVolumeOfTheSameProgram) {
    Computer c(R"({"rules":{"keepAppVolumes":true,"newAppVolume":30}})");
    {
        Actions actions;
        const auto solo = RegisterSolo(c.services, actions, c.at.sessions, [](const std::wstring&) { return true; });
        c.Play(kPlayer, 10);
        c.Settle(10);
        solo->Start(kPlayer, nullptr);
        c.Settle();
        c.Play(kGame, 20);
        c.Settle(1);
        CHECK(c.at.sessions->Muted(20) && c.AppPercent(20) == 30 && !c.at.sessions->Muted(10));
        solo->End(nullptr);
        c.Settle(1);
        CHECK(!c.at.sessions->Muted(20) && c.AppPercent(20) == 30);
    }
}

TEST(WindowsIsAskedForTheProgramsItKnowsBeforeAnyCanBeNew) {
    Computer c("{}");
    c.at.heard = {L"\\games\\game.exe"};
    c.at.rules->SetNewAppVolume(30);
    CHECK(c.at.readings == 1 && c.at.sessions->Subscribers() == 0);  // its answer is on the way
    c.Settle();
    CHECK(c.at.sessions->Subscribers() == 1);
    c.Play(kGame, 20);
    c.Play(kPlayer, 10);
    CHECK(c.AppPercent(20) == 100 && c.AppPercent(10) == 30);
    // Another value is no new beginning.
    c.at.rules->SetNewAppVolume(50);
    c.Settle();
    CHECK(c.at.readings == 1);
    c.Play(L"C:\\new.exe", 30);
    CHECK(c.AppPercent(30) == 50 && c.AppPercent(10) == 30);
    // What is heard while the rule is off is not new later, and what it knows outlives Mixbar.
    c.at.rules->SetNewAppVolume(AppVolumes::kAsIs);
    c.at.heard.push_back(L"\\meanwhile.exe");
    c.at.rules->SetNewAppVolume(30);
    c.Settle();
    c.Play(L"C:\\meanwhile.exe", 40);
    CHECK(c.at.readings == 2 && c.AppPercent(40) == 100);
    c.at.rules.reset();
    c.Quit(30);
    c.at.heard.clear();  // a Windows that has no such list
    c.at.sessions->volumes.clear();
    c.at.Start();
    c.Settle();
    c.Play(L"C:\\new.exe", 31);
    CHECK(c.AppPercent(31) == 100);
}

TEST(ARuleThatIsSwitchedOffWhileAProgramStartsLeavesItAsItIs) {
    Computer c(R"({"rules":{"newAppVolume":30}})");
    c.Play(kGame, 20);
    CHECK(c.AppPercent(20) == 30);
    c.at.rules->SetNewAppVolume(AppVolumes::kAsIs);
    c.Set(20, 1.0f);
    c.Settle(10);
    CHECK(c.AppPercent(20) == 100 && c.at.sessions->Subscribers() == 0);
    // And before Windows has answered.
    c.at.rules->SetNewAppVolume(30);
    c.at.rules->SetNewAppVolume(AppVolumes::kAsIs);
    c.Settle();
    CHECK(c.ListensToNothing());
}

// ---------------------------------------------------------------- headphones

TEST(WhatPlaysIsPausedWhenTheHeadphonesAreUnplugged) {
    Computer c(R"({"rules":{"pauseOnUnplug":true}})");
    c.at.outputs->Set({Phones(), Boxes()}, L"h");
    c.at.outputs->Set({Boxes()}, L"s");
    CHECK(c.at.players->Subscribers() == 1);
    c.at.players->Set({.players = {Plays(L"Music"), Plays(L"Paused", media::Playback::Paused), Plays(L"Video")}});
    CHECK(c.at.players->sent.size() == 2 && c.at.players->sent[0].player->id == L"Music" && c.at.players->sent[1].player->id == L"Video");
    for (const auto& s : c.at.players->sent) CHECK(s.command == media::Command::Pause);
    c.at.players->sent[0].done({media::Outcome::Kind::Done});
    CHECK(c.notices.shown.empty());
    c.at.players->sent[1].done({media::Outcome::Kind::Refused});
    CHECK(c.notices.shown.size() == 1 && c.notices.shown[0].title == L"WH-1000XM5" && c.notices.shown[0].text == Tr(Str::PlaybackPaused));
    CHECK(c.at.players->Subscribers() == 0 && c.at.system->Alarms() == 0);
    // Plugged in again, nothing starts by itself.
    c.at.outputs->Set({Phones(), Boxes()}, L"h");
    c.Settle(60);
    CHECK(c.at.players->sent.size() == 2 && c.notices.shown.size() == 1);
}

TEST(NobodyIsToldAnythingWhenNothingPlays) {
    Computer c(R"({"rules":{"pauseOnUnplug":true}})");
    c.at.outputs->Set({Phones(), Boxes()}, L"h");
    c.at.outputs->Set({Boxes()}, L"s");
    c.at.players->Set({.players = {Plays(L"Paused", media::Playback::Paused)}});
    CHECK(c.at.players->sent.empty() && c.notices.shown.empty() && c.at.players->Subscribers() == 0);
}

TEST(SwitchingTheDeviceOrSleepingPausesNothing) {
    Computer c(R"({"rules":{"pauseOnUnplug":true}})");
    c.at.outputs->Set({Phones(), Boxes()}, L"h");
    c.at.outputs->MakeDefault(L"s");  // by Mixbar or in Windows
    c.at.outputs->Tell();
    c.at.system->Pass(5);
    c.at.outputs->Set({Boxes()}, L"s");
    CHECK(c.at.players->Subscribers() == 0);
    c.at.outputs->Set({Phones(), Boxes()}, L"h");
    c.at.sleep(false);
    c.at.system->Sleep(3600);
    c.at.sleep(true);
    c.at.outputs->Set({Boxes()}, L"s");
    CHECK(c.at.players->Subscribers() == 0);
    c.at.system->Pass(rules::Unplugged::kWaking);
    c.at.outputs->Set({Phones(), Boxes()}, L"h");
    c.at.outputs->Set({Boxes()}, L"s");
    CHECK(c.at.players->Subscribers() == 1);
}

TEST(APlayerThatDoesNotAnswerIsNotWaitedForForever) {
    Computer c(R"({"rules":{"pauseOnUnplug":true}})");
    c.at.outputs->Set({Phones(), Boxes()}, L"h");
    c.at.outputs->Set({Boxes()}, L"s");
    c.at.players->Set({.players = {Plays(L"Music"), Plays(L"Hangs")}});
    c.at.players->sent[0].done({media::Outcome::Kind::Done});
    c.at.system->Pass(6);
    CHECK(c.notices.shown.size() == 1 && c.at.players->Subscribers() == 0 && c.at.system->Alarms() == 0);
    c.at.players->sent[1].done({media::Outcome::Kind::Done});  // much later
    CHECK(c.notices.shown.size() == 1);
}

TEST(SwitchedOffBeforeThePlayersAreKnownNothingIsPaused) {
    Computer c(R"({"rules":{"pauseOnUnplug":true}})");
    c.at.outputs->Set({Phones(), Boxes()}, L"h");
    c.at.outputs->Set({Boxes()}, L"s");
    c.at.rules->PauseWhenUnplugged(false);
    c.at.players->Set({.players = {Plays(L"Music")}});
    CHECK(c.at.players->sent.empty() && c.ListensToNothing());
}

// ---------------------------------------------------------------- notifications

TEST(TheSoundsOfNotificationsAreReadAndSwitchedWhereWindowsKeepsThem) {
    Computer c("{}");
    c.at.sounds = {{{L"mail"}, L"Mail", L"", true}, {{L"chat", L"chat.tray"}, L"Chat", L"", false}};
    std::vector<rules::AppSound> got;
    c.at.rules->ReadSounds([&](std::vector<rules::AppSound> all) { got = std::move(all); });
    c.Settle();
    CHECK(got == c.at.sounds);
    int worked = -1;
    c.at.rules->SwitchSound(got[1], true, [&](bool done) { worked = done; });
    c.Settle();
    CHECK(worked == 1 && c.at.sounds[1].on && c.at.switched.size() == 1);
    c.at.refusesSounds = true;
    c.at.rules->SwitchSound(got[0], false, [&](bool done) { worked = done; });
    c.Settle();
    CHECK(worked == 0);
    CHECK(c.settings.Root().Members().empty());  // none of it is Mixbar's
}

// ---------------------------------------------------------------- the volume keys

namespace {

// The device is found in the background, and until then the keys do nothing. The first that does something is taken back.
void FindDevice(Computer& c) {
    CHECK(HandleUntil([&] {
        c.keyboard.Tap(VK_VOLUME_UP);
        return !c.notices.shown.empty();
    }));
    c.at.volume->level = 0.5f;
    c.notices.shown.clear();
}
int Level(const Computer& c) { return static_cast<int>(std::lround(c.at.volume->level * 100)); }

}  // namespace

TEST(TheVolumeKeysAreTakenAndTheNoticeSaysHowLoudItIs) {
    Computer c("{}");
    CHECK(c.keyboard.Tap(VK_VOLUME_UP));
    c.at.rules->TakeVolumeKeys(true);
    FindDevice(c);
    CHECK(!c.keyboard.Tap(VK_VOLUME_UP) && Level(c) == 52);
    CHECK(!c.keyboard.Tap(VK_VOLUME_DOWN) && Level(c) == 50);
    c.at.shift = true;
    c.keyboard.Tap(VK_VOLUME_DOWN);
    c.at.shift = false;
    CHECK(Level(c) == 49 && c.notices.shown.size() == 3);
    const ui::Notice& n = c.notices.shown.back();
    CHECK(n.title == L"Realtek(R) Audio" && n.level && n.level->percent == 49 && n.level->most == 100 && n.tone == ui::Notice::Tone::Plain);
    c.keyboard.Press(VK_VOLUME_MUTE);
    for (int i = 0; i < 10; ++i) c.keyboard.Press(VK_VOLUME_MUTE);
    c.keyboard.Release(VK_VOLUME_MUTE);
    CHECK(c.at.volume->muted && c.notices.shown.size() == 4 && c.notices.shown.back().tone == ui::Notice::Tone::Off);
    c.keyboard.Tap(VK_VOLUME_UP);
    CHECK(!c.at.volume->muted && Level(c) == 51 && c.notices.shown.back().tone == ui::Notice::Tone::Plain);
    c.at.rules->TakeVolumeKeys(false);
    CHECK(c.keyboard.Tap(VK_VOLUME_UP) && c.keyboard.Tap(VK_VOLUME_MUTE) && Level(c) == 51);
}

TEST(AHeldVolumeKeyStopsAtTheLimit) {
    Computer c(R"({"rules":{"volumeLimits":{"speakers":71},"volumeKeys":true}})");
    FindDevice(c);
    for (int i = 0; i < 40; ++i) c.keyboard.Press(VK_VOLUME_UP);
    c.keyboard.Release(VK_VOLUME_UP);
    CHECK(Level(c) == 71 && c.notices.shown.size() == 40);
    CHECK(c.notices.shown.back().level->percent == 71 && c.notices.shown.back().level->most == 71);
}

TEST(TheRuleIsSwitchedOffWhileAVolumeKeyIsHeld) {
    Computer c(R"({"rules":{"volumeKeys":true}})");
    FindDevice(c);
    c.keyboard.Press(VK_VOLUME_UP);
    c.at.rules->TakeVolumeKeys(false);
    CHECK(!c.keyboard.Press(VK_VOLUME_UP) && !c.keyboard.Release(VK_VOLUME_UP));  // nobody's, up to its release
    // The device is let go of in the background.
    CHECK(HandleUntil([&] {
        ui_thread::Post([] {});
        return c.at.volume->Listeners() == 0;
    }));
    CHECK(Level(c) == 52 && c.keyboard.Tap(VK_VOLUME_UP) && c.ListensToNothing());
}

TEST(WithoutAnOutputDeviceTheVolumeKeysSaySo) {
    Computer c;
    c.at.endpoint = {};
    c.at.Start();
    c.at.rules->TakeVolumeKeys(true);
    CHECK(HandleUntil([&] {
        c.keyboard.Tap(VK_VOLUME_UP);
        return !c.notices.shown.empty();
    }));
    CHECK(c.notices.shown.size() == 1 && c.notices.shown[0].title == Tr(Str::NoOutputDevices) && !c.notices.shown[0].level);
}
