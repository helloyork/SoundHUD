// Everything at once that takes something from the sound and gives it back: scenes, Solo, A/B, the timed mute, the sleep
// timer, push to talk and the rules, on one made-up computer, begun and ended in any order, while programs and devices
// come and go and SoundHUD is closed, or killed, and started again, perhaps with the computer: then Windows may have given a
// microphone another id, under which it is muted as it was. In some of the stories a program takes its volume and its mute
// along to another device, and perhaps a while for that. In the end all of it is over, and everything is as it was before,
// but for what somebody has changed by hand.
//
// What happens is a list of steps that a number stands for. When the end is not as it should be, the list is cut down to
// the steps it needs, and those are printed. A longer run than the one that belongs to the tests:
//
//   set SOUNDHUD_TOGETHER=1000-20000
//   soundhud_tests.exe Together
#include <algorithm>
#include <cstdlib>
#include <memory>
#include <random>
#include <set>

#include "core/log.h"
#include "fake_keyboard.h"
#include "features/ab.h"
#include "scenes_bench.h"

using namespace soundhud;
using Moment = ScenesAt::Moment;

namespace {

constexpr uint32_t kTalkKey = VK_RCONTROL;
const wchar_t* const kPaths[] = {kGame, kMusic, kChat};
const wchar_t* const kDevices[] = {L"speakers", L"headphones"};
const wchar_t* const kMicrophones[] = {L"headset", L"desk"};  // the ids they have at first

enum class Do {
    SceneOn, SceneOff, Solo, SoloOff, Group, Switch, AbOff, MuteFor, MuteOff, Sleep, SleepOff, TalkKey, NoTalkKey, Press, Release,
    Time, Quit, Play, Unplug, PlugIn, Restart, Kill,
    // Somebody changes something himself.
    AppVolume, AppVolumeHere, AppMute, DeviceVolume, DeviceMute, Output, Input, MuteMicrophone, MicrophoneElsewhere,
    kCount
};
constexpr int kTemporary = static_cast<int>(Do::AppVolume);
const char* const kNames[] = {"SceneOn", "SceneOff", "Solo", "SoloOff", "Group", "Switch", "AbOff", "MuteFor", "MuteOff", "Sleep", "SleepOff",
                              "TalkKey", "NoTalkKey", "Press", "Release", "Time", "Quit", "Play", "Unplug", "PlugIn", "Restart", "Kill",
                              "AppVolume", "AppVolumeHere", "AppMute", "DeviceVolume", "DeviceMute", "Output", "Input", "MuteMicrophone",
                              "MicrophoneElsewhere"};
static_assert(std::size(kNames) == static_cast<size_t>(Do::kCount));

struct Step {
    Do what{};
    unsigned which = 0, how = 0;
    bool atOnce = false;  // the next one comes before this one has been carried out
};

// How the computer is at first, and what happens.
struct Story {
    unsigned world = 0;
    bool byHand = false;
    bool carries = false;  // see ScenesAt
    double takes = 0;
    std::vector<Step> steps;
};

Story Invent(unsigned seed, bool byHand) {
    std::mt19937 random(seed);
    const double takes[] = {0, 0.3, 2};
    Story story{static_cast<unsigned>(random()), byHand, seed % 3 == 0, takes[seed / 3 % 3], {}};
    const size_t length = 4 + random() % 16;
    while (story.steps.size() < length) {
        const Do what = static_cast<Do>(random() % (byHand ? static_cast<int>(Do::kCount) : kTemporary));
        // Devices come and go less often than people change their minds.
        if ((what == Do::Unplug || what == Do::Restart) && random() % 2) continue;
        // Solo and A/B go by the device that they have muted a program on.
        if (story.carries && (what == Do::Solo || what == Do::Switch)) continue;
        // And nobody sees with what a program comes where somebody changes the device at the very moment at which a scene goes,
        // or under one that was killed on its way.
        if (story.carries && (what == Do::Unplug || what == Do::Output)) {
            if (std::ranges::any_of(story.steps, [](const Step& s) { return s.what == Do::Kill; })) continue;
            if (!story.steps.empty()) story.steps.back().atOnce = false;
        }
        story.steps.push_back({what, static_cast<unsigned>(random() % 840), static_cast<unsigned>(random() % 840), random() % 4 == 0});
    }
    return story;
}

class Together {
public:
    explicit Together(const Story& story) : byHand_(story.byHand), random_(story.world) {
        for (const wchar_t* device : kDevices)
            for (const wchar_t* path : kPaths) {
                // No volume that a scene has, or just that.
                const bool same = random_() % 16 == 0;
                same_ |= same;
                at.sessions->volumes[On(device, path)] = same ? 0.1f * (1 + random_() % 8) : 0.015f + 0.01f * (10 + random_() % 85);
                at.sessions->remembered[On(device, path)] = random_() % 4 == 0;
                if (!story.carries || device == kDevices[0]) continue;
                at.sessions->volumes[On(device, path)] = at.sessions->volumes[On(kDevices[0], path)];
                at.sessions->remembered[On(device, path)] = at.sessions->remembered[On(kDevices[0], path)];
            }
        at.carries = story.carries;
        at.takes = story.takes;
        for (const wchar_t* path : kPaths) Play(path);
        at.mics->ByHand(L"desk", random_() % 2 == 0);
        at.mics->ByHand(L"headset", random_() % 4 == 0);
        at.system->all[L"speakers"].volume = Some(0.2f, 0.6f);
        at.system->all[L"headphones"].volume = Some(0.2f, 0.6f);

        json::Value scenes = json::Value::Array();
        for (const SoundScene& s : {Bench::Night(), Bench::Party(), Bench::Quiet()}) scenes = AddScene(scenes, s);
        settings.Set(L"scenes", scenes);
        AbGroups groups;
        groups.Put({L"music", kMusic}, AbGroup::A);
        groups.Put({L"chat", kChat}, AbGroup::B);
        groups.Write(&settings.Section(L"ab"));
        json::Value& rules = settings.Section(L"rules");
        if (random_() % 2) rules.Set(L"keepAppVolumes", true);
        if (random_() % 4 == 0) rules.Set(L"newAppVolume", 40);
        // Above what the devices are set to: what a rule takes is not given back.
        if (random_() % 2) {
            json::Value limits = json::Value::Object();
            limits.Set(L"speakers", 70);
            rules.Set(L"volumeLimits", std::move(limits));
        }
        at.noting = false;
        at.Start();
        Run(6);
        before = at.Now();
    }

    void Tell(const Step& step) {
        if (step.what == Do::Kill) {
            kill_ = step.how + 1;
            others_ = step.which;
            return;
        }
        if (kill_) {
            at.noting = true;
            at.moments.clear();
        }
        Carry(step);
        if (!kill_ && step.atOnce) return;
        Run();
        Say(kNames[static_cast<int>(step.what)]);
        if (kill_) {
            // At a moment in between, or just after it.
            at.noting = false;
            at.moments.push_back(at.Now());
            const Moment moment = at.moments[(kill_ - 1) % at.moments.size()];
            kill_ = 0;
            killed_ = true;
            at.CrashedAt(moment);
            GiveOtherIds(others_);
            at.Start();
            Run();
            Say("killed and started again");
        }
        Look();
    }

    // All of it ends, in this order or that; everybody is there again; and what was pulled out is back in place.
    void End() {
        kill_ = 0;
        Run();
        std::vector<Do> ends{Do::SceneOff, Do::SoloOff, Do::AbOff, Do::MuteOff, Do::SleepOff, Do::NoTalkKey};
        std::shuffle(ends.begin(), ends.end(), random_);
        const size_t exits = random_() % 12;
        for (size_t i = 0; i < ends.size(); ++i) {
            if (i == exits) Carry({.what = Do::Restart, .how = static_cast<unsigned>(exits)});
            Carry({ends[i]});
            if (random_() % 3) Run();
            Say(kNames[static_cast<int>(ends[i])]);
        }
        Run();
        for (const wchar_t* device : kDevices) PlugIn(device);
        for (const wchar_t* path : kPaths)
            if (!Running(path)) Play(path);
        Run(6);
        // Windows keeps the mutes and the volumes of a program for each device, and what is owed there can be given back only
        // where the program is heard.
        const std::wstring last = output_;
        at.SwitchOutput(last == L"speakers" ? L"headphones" : L"speakers");
        Run(6);
        at.SwitchOutput(last);
        Run(6);
        Say("and with everybody there again");
        if (renumbered_) {
            // SoundHUD waits for an id that it has muted for as long as that stays away. So each one is there once more, and the
            // first ones are in the end.
            CompareMicrophones(at.Now());
            for (size_t n = std::max(ids_[0].size(), ids_[1].size()); n-- > 0;) {
                at.Exit();
                for (size_t i = 0; i < std::size(ids_); ++i)
                    if (n < ids_[i].size()) GiveId(i, ids_[i][n]);
                at.Start();
                Run();
            }
            Run(6);
            Say("and with the ids of the microphones as before");
        }

        Compare(at.Now());
        std::string file;
        if (const std::optional<json::Value> all = json::Parse(at.File()))
            for (const auto& [section, kept] : all->Members())
                if (section != L"rules") file += json::Dump(kept);
        for (const char* owed : {"\"before\"", "\"on\"", "\"turning\"", "\"low\"", "\"session\"", "\"owed\""})
            if (file.find(owed) != std::string::npos) Wrong(std::string("state.json still has ") + owed);
        // Where they were muted to begin with, and something has opened them for a while, it is SoundHUD's mute in the end.
        const bool muted = std::all_of(before.microphones.begin(), before.microphones.end(), [](const auto& m) { return m.second; });
        const bool itsOwn = muted || Touched(L"microphones");
        if (!itsOwn && (file.find("\"stage\"") != std::string::npos || file.find("\"muteAgain\"") != std::string::npos))
            Wrong("state.json still has a mute of the microphone");
        // What is over costs nothing: the rules listen while they are on, and nobody else does.
        const json::Value& rules = settings.Root()[L"rules"];
        // Nobody can tell a volume that is for now from one that happens to be the same; and it is in the file a moment after
        // the volume itself. And where a program takes its volume along it can have lost that one on the way, while no rule was on
        // that would have seen it.
        const json::Value* forNow = state.Root()[L"rules"].Find(L"forNow");
        if (!byHand_ && !same_ && !killed_ && !at.carries && forNow) Wrong("state.json still has volumes for now: " + json::Dump(*forNow));
        const size_t sessions = rules[L"keepAppVolumes"].AsBool() || rules[L"newAppVolume"].AsInt() ? 1 : 0;
        if (!wrongs_.empty()) wrongs_ += file + "\n";
        if (at.sessions->Subscribers() != sessions) Wrong(std::to_string(at.sessions->Subscribers()) + " still listen to the programs");
        const size_t devices = rules.Find(L"volumeLimits") ? 1 : 0;
        if (at.system->Watchers() != devices) Wrong(std::to_string(at.system->Watchers()) + " still listen to the devices");
        if (at.system->Alarms()) Wrong(std::to_string(at.system->Alarms()) + " still wait for a time");
        if (!itsOwn && !LookUntil([&] { return !at.mics->Registered(); })) Wrong("somebody still listens to the microphones");
    }

    const std::string& Wrongs() const { return wrongs_; }
    const std::string& Told() const { return told_; }

private:
    float Some(float least, float most) { return least + (most - least) * static_cast<float>(random_() % 1000) / 1000; }

    DWORD Running(const wchar_t* path) const {
        for (const audio::Session& s : at.sessions->world)
            if (s.path == path && s.active) return s.pid;
        for (const ScenesAt::Coming& c : at.comings)
            if (c.was.path == path) return c.was.pid;
        return 0;
    }
    audio::Session* Of(const wchar_t* path) {
        for (audio::Session& s : at.sessions->world)
            if (s.path == path && s.active && s.device == at.system->current) return &s;
        return nullptr;
    }
    void Play(const wchar_t* path) {
        at.sessions->Play(path, ++pid_, at.system->current);
        at.sessions->Tell();
    }
    bool There(const std::wstring& device) const {
        return std::find(at.system->plugged.begin(), at.system->plugged.end(), device) != at.system->plugged.end();
    }
    void PlugIn(const wchar_t* device) {
        if (There(device)) return;
        const bool speakers = device == std::wstring(L"speakers");
        at.PlugIn({device, speakers ? L"Speakers" : L"Headphones", speakers ? L"Realtek(R) Audio" : L"WH-1000XM5",
                   speakers ? audio::DeviceForm::Speakers : audio::DeviceForm::Headphones});
    }

    void GiveId(size_t which, const std::wstring& to) {
        const std::wstring from = std::exchange(microphones_[which], to);
        if (from == to) return;
        at.RenumberMicrophone(from, to);
        auto was = before.microphones.extract(from);
        was.key() = to;
        before.microphones.insert(std::move(was));
        for (audio::InputDevice& d : before.inputs)
            if (d.id == from) d.id = to;
    }
    // To one of the microphones, the other, both or none: a new one, or the first one again.
    void GiveOtherIds(unsigned how) {
        // Once somebody else has opened one, SoundHUD does not look out for devices that come. So it does not take one for its own
        // that has another id then, and that one stays muted.
        if (how & 3 && state.Root()[L"microphone"][L"stage"].AsString() == L"broken") Touch(L"microphones", true);
        for (size_t i = 0; i < std::size(ids_); ++i) {
            if (!(how >> i & 1)) continue;
            if (how >> 2 & 1) GiveId(i, ids_[i].front());
            else GiveId(i, ids_[i].emplace_back(kMicrophones[i] + std::to_wstring(++renumbered_)));
        }
    }

    // What was different from before at this moment, for whoever reads a failure.
    void Say(const std::string& when) {
        const std::string away = Differences(before, at.Now());
        told_ += "      " + when + (away.empty() ? std::string(": as before") : ": " + away) + "\n";
    }

    // What was asked for is done, also where that is in the background: so a story goes the same way each time.
    void Run(double seconds = 1) {
        at.Run(seconds);
        const auto known = std::make_shared<bool>(false);
        at.microphone.microphone->WhenKnown([known] { *known = true; });
        at.Until([&] { return *known; });
        at.Run(0.05);
    }

    void Carry(const Step& step) {
        const wchar_t* path = kPaths[step.which % 3];
        const float volume = static_cast<float>(5 + step.how % 60) / 100;
        const bool yes = step.how % 2 == 0;
        switch (step.what) {
        case Do::SceneOn: {
            const wchar_t* const ids[] = {L"night", L"party", L"quiet"};
            at.scenes->TurnOn(ids[step.which % 3], kWindow);
            break;
        }
        case Do::SceneOff: at.scenes->TurnOff(kWindow); break;
        case Do::Solo: at.solo->Start(path, kWindow); break;
        case Do::SoloOff: at.solo->End(kWindow); break;
        case Do::Group:
            at.ab->Put({path + 3, path}, step.how % 3 == 0 ? std::nullopt : std::optional(step.how % 3 == 1 ? AbGroup::A : AbGroup::B));
            break;
        case Do::Switch: at.ab->SwitchTo(yes ? AbGroup::A : AbGroup::B, kWindow); break;
        case Do::AbOff: at.ab->TurnOff(kWindow); break;
        case Do::MuteFor: at.timers->Start(TimerKind::Mute, kTimerMinutes[step.which % 2], kWindow); break;
        case Do::MuteOff: at.timers->Stop(TimerKind::Mute, kWindow); break;
        case Do::Sleep: at.timers->Start(TimerKind::Sleep, kTimerMinutes[step.which % 2], kWindow); break;
        case Do::SleepOff: at.timers->Stop(TimerKind::Sleep, kWindow); break;
        case Do::TalkKey: at.microphone.microphone->SetTalkKey(kTalkKey); break;
        case Do::NoTalkKey: at.microphone.microphone->SetTalkKey(0); break;
        case Do::Press: keyboard.Press(kTalkKey); break;
        case Do::Release: keyboard.Release(kTalkKey); break;
        case Do::Time: {
            const double times[] = {0.3, 10, 35, 60 * 4.7, 60 * 10};
            // Whoever plays on and cannot be paused is heard at the end of the sleep timer.
            for (audio::Session& s : at.sessions->world) s.peak = yes && !s.system ? 0.5f : 0.0f;
            at.system->Pass(times[step.which % 5]);
            break;
        }
        case Do::Quit:
            if (const DWORD pid = Running(path)) at.sessions->Quit(pid);
            break;
        case Do::Play:
            if (!Running(path)) Play(path);
            break;
        case Do::Unplug: {
            const std::wstring device = kDevices[step.which % 2], other = kDevices[1 - step.which % 2];
            if (!There(device) || !There(other)) break;
            // Whoever plays there goes over to the other one.
            at.SwitchOutput(other);
            at.Unplug(device, other);
            break;
        }
        case Do::PlugIn: PlugIn(kDevices[step.which % 2]); break;
        case Do::Restart:
            Run();
            at.Exit();
            if (!kill_) GiveOtherIds(step.how);  // else SoundHUD does not get this far, and the ids are others after it was killed
            at.Start();
            break;
        case Do::AppVolume:
            Run(6);  // what it changes as it starts is the program's own doing, for the scenes and the rules
            if (audio::Session* s = Of(path)) {
                TouchApp(path, L" volume", volume);
                at.sessions->volumes[s->identifier] = s->volume = volume;
                at.sessions->Tell();
            }
            break;
        case Do::AppVolumeHere:
            if (const audio::Session* s = Of(path)) {
                TouchApp(path, L" volume", volume);
                at.rules->ByHand()->Apply({{s->instance, {}, volume}});
            }
            break;
        case Do::AppMute:
            Run(6);
            if (audio::Session* s = Of(path)) {
                TouchApp(path, L" muted", yes);
                at.sessions->remembered[s->identifier] = s->muted = yes;
                at.sessions->Tell();
            }
            break;
        case Do::DeviceVolume:
            Touch(at.system->current + L" volume", volume);
            at.system->SetVolume(at.system->current, volume);
            break;
        case Do::DeviceMute:
            Touch(at.system->current + L" muted", yes);
            at.system->SetMuted(at.system->current, yes);
            break;
        case Do::Output:
            if (There(kDevices[step.which % 2])) at.SwitchOutput(output_ = kDevices[step.which % 2]);
            break;
        case Do::Input: at.inputs->MakeDefault(microphones_[step.which % 2]); break;
        case Do::MuteMicrophone:
            Touch(L"microphones", yes);
            at.microphone.microphone->SetMuted(yes);
            break;
        case Do::MicrophoneElsewhere:
            Touch(L"microphones", yes);
            at.mics->ByHand(microphones_[step.which % 2].c_str(), yes);
            break;
        case Do::Kill:
        case Do::kCount: break;
        }
    }

    // What somebody has set it to himself. It may be that in the end, or what it was before: while something of SoundHUD's lies
    // on top, the features say themselves which. With nothing on top it is that, whatever comes afterwards.
    void Touch(const std::wstring& what, float value) { touched_[what].insert(value); }
    // Where the program takes that along, it may be so on the other device as well.
    void TouchApp(const wchar_t* path, const wchar_t* what, float value) {
        for (const wchar_t* device : kDevices)
            if (at.carries || device == at.system->current) Touch(On(device, path) + what, value);
    }
    bool Touched(const std::wstring& what) const { return touched_.count(what) != 0; }

    // While it is on, it is.
    void Look() {
        if (byHand_) return;
        for (const audio::Session& s : at.sessions->world) {
            if (s.device != at.system->current || !s.active) continue;
            const std::optional<AbGroup> active = at.ab->Active(), group = at.ab->Groups().Of(s.program);
            const std::string name = Narrow(s.name);
            if (at.solo->On() && !at.solo->Heard(s) && !s.muted) Wrong(name + " is heard beside Solo");
            if (active && group && group != active && !s.muted) Wrong(name + " of the silent group is heard");
            if (active && group == active && !at.solo->On() && at.scenes->On().empty() && !before.muted.at(s.identifier) && s.muted)
                Wrong(name + " of the group that is on is silent");
        }
        if (at.timers->Now(TimerKind::Mute).on && !at.system->all[at.system->current].muted) Wrong("the device is heard during a timed mute");
        if (at.microphone.microphone->TalkKey() && at.microphone.microphone->Now() != soundhud::Microphone::State::Talking)
            for (const auto& [id, muted] : at.Now().microphones)
                if (!muted) Wrong("microphone " + Narrow(id) + " is open without the key");
    }

    void Check(const std::wstring& what, float was, float is) {
        if (Near(was, is)) return;
        if (const auto t = touched_.find(what); t != touched_.end())
            for (const float value : t->second)
                if (Near(value, is)) return;
        Wrong(Narrow(what) + " is " + std::to_string(is) + " and was " + std::to_string(was));
    }
    void CompareMicrophones(const Moment& now) {
        for (const auto& [id, muted] : before.microphones) Check(L"microphones", muted, now.microphones.at(id));
    }
    void Compare(const Moment& now) {
        for (const wchar_t* device : kDevices) {
            for (const wchar_t* path : kPaths) {
                const std::wstring id = On(device, path);
                Check(id + L" volume", before.volumes.at(id), now.volumes.at(id));
                Check(id + L" muted", before.muted.at(id), now.muted.at(id));
            }
            Check(std::wstring(device) + L" volume", before.sounds.at(device).volume, now.sounds.at(device).volume);
            Check(std::wstring(device) + L" muted", before.sounds.at(device).muted, now.sounds.at(device).muted);
        }
        CompareMicrophones(now);
    }
    void Wrong(const std::string& what) { wrongs_ += "      " + what + "\n"; }

    UiThread ui_;
    Store settings, state;
    FakeNotices notices;
    SeenShell shell;
    FakeKeyboard keyboard;
    Services services{.settings = settings, .state = state, .notices = notices, .shell = shell, .keys = keyboard.keys};
    ScenesAt at{services, state};
    const SpeakingIn english_{Language::English};
    const bool byHand_;
    std::mt19937 random_;
    DWORD pid_ = 100;
    unsigned kill_ = 0;        // the next step is the last one of this SoundHUD
    unsigned others_ = 0;      // and which microphones have another id at the next start
    unsigned renumbered_ = 0;  // how many ids have been made up
    std::wstring microphones_[std::size(kMicrophones)] = {kMicrophones[0], kMicrophones[1]};
    std::vector<std::wstring> ids_[std::size(kMicrophones)] = {{kMicrophones[0]}, {kMicrophones[1]}};  // all that each has had
    bool killed_ = false, same_ = false;
    std::wstring output_ = L"speakers";
    Moment before;
    std::map<std::wstring, std::set<float>> touched_;
    std::string wrongs_, told_;
};

std::string WhatIsWrong(const Story& story, std::string* told = nullptr) {
    Together together(story);
    for (const Step& step : story.steps) together.Tell(step);
    together.End();
    if (told) *told = together.Told();
    return together.Wrongs();
}

// The same with as few steps as it takes.
Story Shortest(Story story) {
    for (bool shorter = true; shorter;) {
        shorter = false;
        for (size_t i = story.steps.size(); i-- > 0;) {
            Story without = story;
            without.steps.erase(without.steps.begin() + static_cast<ptrdiff_t>(i));
            if (WhatIsWrong(without).empty()) continue;
            story = std::move(without);
            shorter = true;
        }
    }
    return story;
}

void TellStories(bool byHand) {
    unsigned first = 1, count = 60;
    char wanted[64] = {};
    size_t length = 0;
    if (getenv_s(&length, wanted, "SOUNDHUD_TOGETHER") == 0 && length) sscanf_s(wanted, "%u-%u", &first, &count), count = count - first + 1;
    int wrong = 0;
    for (unsigned seed = first; seed < first + count && wrong < 3; ++seed) {
        const Story story = Invent(seed, byHand);
        const std::string atFirst = WhatIsWrong(story);
        if (atFirst.empty()) continue;
        ++wrong;
        CHECK(!"everything is as before");
        const Story least = Shortest(story);
        std::printf("    number %u, %s%s:\n", seed, byHand ? "with changes by hand" : "without changes by hand",
                    story.carries ? Narrow(Fmt(L", volumes go along in %.1f s", story.takes)).c_str() : "");
        for (const Step& s : least.steps)
            std::printf("      %s %u %u%s\n", kNames[static_cast<int>(s.what)], s.which, s.how, s.atOnce ? ", and at once" : "");
        std::string told;
        const std::string wrongs = WhatIsWrong(least, &told);
        std::printf("    after each\n%s    in the end\n%s", told.c_str(), wrongs.c_str());
        if (wrongs.empty()) std::printf("    not every time, though: the first time it was\n%s", atFirst.c_str());
    }
}

}  // namespace

TEST(TogetherNothingIsLeftOfAnything) { TellStories(false); }
TEST(TogetherOnlyWhatSomebodyHasChangedIsLeft) { TellStories(true); }
