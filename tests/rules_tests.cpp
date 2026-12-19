// The rules at work: that they listen to nothing while they are off, what they do when they are on, and who wins when others
// want something else.
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "check.h"
#include "core/tr.h"
#include "fake_keyboard.h"
#include "features/solo.h"
#include "features/timers.h"
#include "posted.h"
#include "rules_at.h"

using namespace soundhud;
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
    CHECK(c.at.system->Watchers() == 1 && c.at.sessions->Subscribers() == 0 && c.at.outputs->Watchers() == 1);  // with their names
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

TEST(TheLimitGoesAlongWithADeviceThatGetsAnotherId) {
    Computer c(R"({"rules":{"volumeLimits":{"h":50,"what":"loud","b":170}}})");
    c.at.system->Plug(L"h", 0.4f, true);
    c.at.outputs->Set({Boxes(), Phones()}, L"h");
    c.Settle();
    // The name is there as soon as the device has been seen, and what is not understood stays.
    CHECK(c.Set(L"volumeLimits") == LR"({
  "what": "loud",
  "b": 170,
  "h": {
    "percent": 50,
    "name": "WH-1000XM5"
  }
})");
    c.at.rules.reset();

    // It comes back at another socket, as loud as Windows sets a device it has not met. Which of the two lists is first is
    // not known.
    for (const bool namesFirst : {true, false}) {
        const std::wstring before = namesFirst ? L"h" : L"h2", after = namesFirst ? L"h2" : L"h3";
        c.at.Start();
        c.at.outputs->Set({Boxes(), Phones()}, L"s");
        c.Settle();
        audio::OutputDevice again = Phones();
        again.id = after;
        c.at.system->Unplug(before);
        c.at.outputs->Set({Boxes()}, L"s");
        c.Settle();
        int told = 0;
        const std::shared_ptr<void> watch = c.at.rules->WatchLimits([&] { ++told; });
        if (namesFirst) c.at.outputs->Set({Boxes(), again}, after);
        c.at.system->Plug(after, 1.0f, true);
        c.Settle();
        if (!namesFirst) c.at.outputs->Set({Boxes(), again}, after);
        c.Settle();
        CHECK(told == 1 && c.Percent(after) == 50 && c.at.rules->Limit(after) == 50 && c.at.rules->Limit(before) == 50);
        const json::Value& limits = c.settings.Root()[L"rules"][L"volumeLimits"];
        CHECK(limits.Members().size() == (namesFirst ? 4 : 5) && limits[before][L"percent"].AsInt() == 50 && limits[before][L"name"].AsString() == L"WH-1000XM5");
        CHECK(limits[after][L"percent"].AsInt() == 50 && limits[after][L"name"].AsString() == L"WH-1000XM5");
        // The user's choice goes for all of them, so that the next id does not bring back an old one.
        c.at.rules->SetLimit(after, 60);
        const json::Value& chosen = c.settings.Root()[L"rules"][L"volumeLimits"];
        CHECK(chosen[before][L"percent"].AsInt() == 60 && chosen[after][L"percent"].AsInt() == 60);
        c.at.rules->SetLimit(after, 50);
        c.at.rules.reset();
    }

    // Without a limit nothing is left of the three ids, only what is not understood.
    c.at.Start();
    audio::OutputDevice last = Phones();
    last.id = L"h3";
    c.at.outputs->Set({Boxes(), last}, L"h3");
    c.Settle();
    c.at.rules->SetLimit(L"h3", VolumeLimit::kNone);
    c.Settle();
    CHECK(c.Set(L"volumeLimits") == LR"({
  "what": "loud",
  "b": 170
})");
}

TEST(TheLimitSetByHandHasTheNameAtOnce) {
    Computer c("{}");
    c.at.rules->SetLimit(L"s", 70);
    c.Settle();
    c.at.outputs->Set({Boxes(), Phones()}, L"s");
    c.at.rules->SetLimit(L"h", 30);
    const json::Value& limits = c.settings.Root()[L"rules"][L"volumeLimits"];
    CHECK(limits[L"s"][L"name"].AsString() == L"Realtek(R) Audio" && limits[L"h"][L"name"].AsString() == L"WH-1000XM5");
    c.at.rules->SetLimit(L"s", VolumeLimit::kNone);
    c.at.rules->SetLimit(L"h", VolumeLimit::kNone);
    CHECK(c.settings.Root()[L"rules"].Members().empty() && c.ListensToNothing());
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

TEST(KeptVolumesOutliveSoundHUDHoweverItEnds) {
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

TEST(AVolumeSetInSoundHUDIsKeptAtOnce) {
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

// ---- volumes for now

namespace {

// Somebody who sets the volumes of programs for a while and gives them back, as a scene does: those that are there and those
// that start, also when a program has the volume already.
class Meanwhile {
public:
    Meanwhile(Computer& c, std::map<std::wstring, float> volumes) : c_(c), volumes_(std::move(volumes)) {}
    // It hears of programs from here on: before the rules do or after them, as they were there first.
    void Listen() {
        listening_ = c_.at.sessions->Subscribe([this](const audio::Listing& list) { Look(list); });
        c_.Settle();
    }
    void End() {
        on_ = false;
        Look(c_.at.sessions->List());
        c_.Settle();
    }
    std::map<std::wstring, float> before;  // by path

private:
    void Look(const audio::Listing& list) {
        if (!c_.at.rules) return;
        std::vector<audio::Change> changes;
        for (const audio::Session& s : list.sessions) {
            if (on_ && volumes_.contains(s.path) && seen_.insert(s.instance).second) {
                if (!before.contains(s.path)) before[s.path] = c_.at.rules->AtStart(s).value_or(s.volume);
                changes.push_back({.instance = s.instance, .volume = volumes_[s.path]});
            } else if (const auto b = before.find(s.path); !on_ && b != before.end()) {
                // What somebody has changed since stays.
                if (std::lround(s.volume * 100) == std::lround(volumes_[s.path] * 100)) changes.push_back({.instance = s.instance, .volume = b->second});
                before.erase(b);
            }
        }
        if (!changes.empty()) c_.at.rules->ForNow()->Apply(std::move(changes));
    }

    Computer& c_;
    std::map<std::wstring, float> volumes_;
    std::set<std::wstring> seen_;
    bool on_ = true;
    std::unique_ptr<audio::Subscription> listening_;
};

// The percentage that is kept for the only program there is one for; 0 for none.
int Kept(Computer& c) {
    const auto& all = c.state.Root()[L"rules"][L"volumes"].Items();
    CHECK(all.size() < 2);
    return all.empty() ? 0 : static_cast<int>(std::lround(all.front()[L"volume"].AsNumber() * 100));
}
size_t ForNow(Computer& c) { return c.state.Root()[L"rules"][L"forNow"].Items().size(); }

constexpr char kKeeps[] = R"({"rules":{"keepAppVolumes":true}})";

// The player is kept at 40 % and has started long ago.
void KeepForty(Computer& c) {
    c.Play(kPlayer, 10);
    c.Settle(10);
    c.Set(10, 0.4f);
    c.Settle(3);
    CHECK(Kept(c) == 40);
}

}  // namespace

TEST(AProgramThatEndsWithAVolumeForNowComesBackWithItsOwn) {
    Computer c(kKeeps);
    KeepForty(c);
    c.at.rules->ForNow()->Apply({{.instance = c.at.sessions->world[0].instance, .volume = 0.8f}});
    c.Settle(60);
    CHECK(c.AppPercent(10) == 80 && Kept(c) == 40 && ForNow(c) == 1);
    c.Quit(10);
    // Windows gives it the 80 % again. Nobody sets it for now any more, and nobody has given anything back either.
    c.Play(kPlayer, 11);
    CHECK(c.AppPercent(11) == 40);
    c.Settle(60);
    CHECK(c.AppPercent(11) == 40 && Kept(c) == 40);
}

TEST(WhatWindowsRemembersOfAVolumeForNowIsNotLearnt) {
    Computer c(kKeeps);
    Meanwhile scene(c, {{kPlayer, 0.6f}});
    c.Play(kPlayer, 10);
    c.Settle(10);
    scene.Listen();
    CHECK(c.AppPercent(10) == 60);
    c.Settle(60);
    c.Quit(10);
    // It is over while the program is not there. The program starts with what Windows has, and gets back what it had.
    scene.End();
    c.Play(kPlayer, 11);
    CHECK(c.AppPercent(11) == 100);
    c.Settle(60);
    CHECK(Kept(c) == 0 && ForNow(c) == 0);
    // And if nobody gives it back, that is still no wish of anybody's.
    c.at.rules->ForNow()->Apply({{.instance = c.at.sessions->world[0].instance, .volume = 0.6f}});
    c.Settle(10);
    c.Quit(11);
    c.Play(kPlayer, 12);
    c.Settle(60);
    CHECK(c.AppPercent(12) == 60 && Kept(c) == 0 && ForNow(c) == 1);
    c.Set(12, 0.5f);
    c.Settle(3);
    CHECK(Kept(c) == 50 && ForNow(c) == 0);
}

TEST(AProgramThatStartsGetsWhatItIsSetToForNow) {
    // Whoever hears of the program first, and whatever the rules would have set it to.
    for (const bool rulesFirst : {true, false})
        for (const char* set : {kKeeps, R"({"rules":{"newAppVolume":30}})", R"({"rules":{"keepAppVolumes":true,"newAppVolume":30}})"}) {
            Computer c;
            Meanwhile scene(c, {{kPlayer, 0.8f}});
            const json::Value root = *json::Parse(set);
            for (const auto& [name, value] : root.Members()) c.settings.Set(name, value);
            const bool keeps = c.settings.Root()[L"rules"][L"keepAppVolumes"].AsBool(), fresh = c.settings.Root()[L"rules"].Find(L"newAppVolume") != nullptr;
            if (!rulesFirst) scene.Listen();
            c.at.Start();
            c.Settle();
            if (rulesFirst) scene.Listen();

            c.Play(kPlayer, 10);
            CHECK(c.AppPercent(10) == 80);
            const int applies = c.at.sessions->applies;
            CHECK(applies <= 2);  // no fight: at most the one after the other
            c.Settle(1);
            // The program has its own idea in its first seconds. That is the business of whoever has set it.
            c.Set(10, 1.0f);
            CHECK(c.AppPercent(10) == 100 && c.at.sessions->applies == applies);
            c.Set(10, 0.8f);
            c.Settle(60);
            CHECK(c.AppPercent(10) == 80 && c.at.sessions->applies == applies);
            CHECK(Kept(c) == (keeps && fresh ? 30 : 0));
            scene.End();
            CHECK(c.AppPercent(10) == (fresh ? 30 : 100) && ForNow(c) == 0);
            c.Settle(60);
            CHECK(Kept(c) == (keeps && fresh ? 30 : 0));
        }
}

TEST(AProgramThatIsKeptStartsWhileAVolumeForNowIsMeantForIt) {
    for (const bool rulesFirst : {true, false}) {
        Computer c(kKeeps);
        KeepForty(c);
        c.Quit(10);
        c.at.rules.reset();
        Meanwhile scene(c, {{kPlayer, 0.8f}});
        if (!rulesFirst) scene.Listen();
        c.at.Start();
        c.Settle();
        if (rulesFirst) scene.Listen();
        // Windows has 40 % the first time, and the 80 % of now the second time.
        for (const DWORD pid : {11, 12}) {
            c.Play(kPlayer, pid);
            CHECK(c.AppPercent(pid) == 80);
            c.Settle(60);
            CHECK(c.AppPercent(pid) == 80 && Kept(c) == 40 && scene.before[kPlayer] == 0.4f);
            if (pid == 11) c.Quit(11);
        }
        scene.End();
        CHECK(c.AppPercent(12) == 40 && ForNow(c) == 0);
        c.Settle(60);
        CHECK(Kept(c) == 40);
    }
}

TEST(OnceItIsGivenBackTheProgramIsLikeAnyOther) {
    Computer c(kKeeps);
    KeepForty(c);
    {
        Meanwhile scene(c, {{kPlayer, 0.8f}});
        scene.Listen();
        c.Settle(60);
        c.Quit(10);
        scene.End();
        // It starts when all is over, gets its own volume back, and then resets itself as it does each time.
        c.Play(kPlayer, 11);
        CHECK(c.AppPercent(11) == 40 && ForNow(c) == 0);
        c.Settle(0.5);
        c.Set(11, 1.0f);
        CHECK(c.AppPercent(11) == 40);
    }
    c.Settle(10);
    c.Set(11, 0.55f);
    c.Settle(3);
    CHECK(c.AppPercent(11) == 55 && Kept(c) == 55);
}

// Several sessions of one program are set and given back in one go, perhaps not all to the same volume.
TEST(AVolumeForNowIsGivenBackToAllSessionsOfAProgram) {
    for (const char* set : {"{}", kKeeps}) {
        for (const float second : {1.0f, 0.5f}) {
            Computer c(set);
            c.Play(kPlayer, 10);
            c.Play(kPlayer, 11);
            c.Settle(10);
            const std::shared_ptr<audio::Sessions> door = c.at.rules->ForNow();
            const std::wstring a = c.at.sessions->world[0].instance, b = c.at.sessions->world[1].instance;
            c.at.sessions->world[1].volume = second;
            c.Settle(1);
            door->Apply({{.instance = a, .volume = 0.6f}, {.instance = b, .volume = 0.6f * second}});
            c.Settle(60);
            CHECK(ForNow(c) == 1);
            door->Apply({{.instance = a, .volume = 1.0f}, {.instance = b, .volume = second}});
            c.Settle(60);
            CHECK(ForNow(c) == 0 && Kept(c) == (second < 1 && set == kKeeps ? 50 : 0));
        }
    }
}

TEST(WhatSomebodyChangesWhileAVolumeIsForNowIsLearnt) {
    const auto lend = [](Computer& c, float volume) {
        c.at.rules->ForNow()->Apply({{.instance = c.at.sessions->world[0].instance, .volume = volume}});
        c.Settle();
    };
    // In Windows.
    Computer c(kKeeps);
    KeepForty(c);
    lend(c, 0.8f);
    c.Settle(20);
    c.Set(10, 0.7f);
    CHECK(Kept(c) == 40);  // it may be on the way to somewhere
    c.Settle(3);
    CHECK(c.AppPercent(10) == 70 && Kept(c) == 70 && ForNow(c) == 0);
    c.Quit(10);
    c.Play(kPlayer, 11);
    CHECK(c.AppPercent(11) == 70);
    // In SoundHUD.
    lend(c, 0.8f);
    c.at.rules->ByHand()->Apply({{.instance = c.at.sessions->world[0].instance, .volume = 0.2f}});
    c.Settle();
    CHECK(c.AppPercent(11) == 20 && Kept(c) == 20 && ForNow(c) == 0);
    c.Settle(10);
    // A moment before another one for now, which comes before the first has stood for long; and one after the other.
    c.Set(11, 0.5f);
    lend(c, 0.8f);
    lend(c, 0.9f);
    c.Settle(20);
    CHECK(c.AppPercent(11) == 90 && Kept(c) == 50 && ForNow(c) == 1);
    lend(c, 0.5f);
    CHECK(Kept(c) == 50 && ForNow(c) == 0);
}

TEST(KeepAppVolumesIsSwitchedOnWhileAVolumeIsForNow) {
    Computer c("{}");
    Meanwhile scene(c, {{kPlayer, 0.6f}, {kGame, 0.6f}});
    c.Play(kPlayer, 10);
    c.Set(10, 0.3f);
    c.Play(kGame, 20);
    scene.Listen();
    CHECK(c.AppPercent(10) == 60 && ForNow(c) == 2 && c.at.sessions->reads == 1);
    c.Set(20, 0.7f);  // somebody likes the game louder, and no rule is there to see it
    c.at.rules->KeepAppVolumes(true);
    c.Settle(60);
    CHECK(Kept(c) == 70 && ForNow(c) == 1);
    // SoundHUD starts again, with the rule on.
    c.at.rules.reset();
    c.Quit(20);
    c.at.Start();
    c.Settle(60);
    CHECK(c.AppPercent(10) == 60 && Kept(c) == 70 && ForNow(c) == 1);
    // Off and on again: what is for now is still known, and then given back.
    c.at.rules->KeepAppVolumes(false);
    c.at.rules->KeepAppVolumes(true);
    c.Settle(60);
    CHECK(Kept(c) == 0 && ForNow(c) == 1);
    scene.End();
    CHECK(c.AppPercent(10) == 30 && ForNow(c) == 0);
    c.Settle(60);
    CHECK(Kept(c) == 0);
    c.Set(10, 0.35f);
    c.Settle(3);
    CHECK(Kept(c) == 35);
}

TEST(VolumesForNowNeedNoRuleAndNoListener) {
    Computer c("{}");
    c.Play(kPlayer, 10);
    const std::shared_ptr<audio::Sessions> door = c.at.rules->ForNow();
    const std::wstring instance = c.at.sessions->world[0].instance;
    door->Apply({{.instance = instance, .volume = 0.6f}});
    c.Settle();
    CHECK(c.AppPercent(10) == 60 && ForNow(c) == 1 && c.ListensToNothing());
    CHECK(!c.at.rules->AtStart(c.at.sessions->world[0]));
    // On the way out, when there is no time to look at what was there.
    CHECK(door->ApplyAndWait({{.instance = instance, .volume = 1.0f}}, 100));
    c.Settle();
    CHECK(c.AppPercent(10) == 100 && ForNow(c) == 0);
    // A mute is no volume, a session that is gone is nothing, and the door may outlive the rules.
    door->Apply({{.instance = instance, .muted = true}, {.instance = L"gone", .volume = 0.5f}});
    c.Settle();
    CHECK(c.at.sessions->Muted(10) && ForNow(c) == 0);
    door->Apply({{.instance = instance, .volume = 0.5f}});
    c.at.rules.reset();
    c.Settle();
    CHECK(c.AppPercent(10) == 50);
    door->Apply({{.instance = instance, .volume = 0.7f}});
    c.Settle();
    CHECK(c.AppPercent(10) == 70);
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
    // What is heard while the rule is off is not new later, and what it knows outlives SoundHUD.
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
    c.at.outputs->MakeDefault(L"s");  // by SoundHUD or in Windows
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
    CHECK(c.settings.Root().Members().empty());  // none of it is SoundHUD's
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
