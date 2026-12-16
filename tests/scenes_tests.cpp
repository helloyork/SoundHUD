// A scene comes and goes: in which order, what comes back, and what does not because somebody has changed it.
#include "features/scenes.h"

#include "scenes_bench.h"

using namespace mixbar;
using Moment = ScenesAt::Moment;

namespace {

// From which scene to which.
const std::pair<const wchar_t*, const wchar_t*> kWays[] = {{L"", L"night"},      {L"", L"party"},      {L"", L"quiet"},     {L"night", L""},
                                                           {L"party", L""},      {L"quiet", L""},      {L"night", L"party"}, {L"party", L"night"},
                                                           {L"night", L"quiet"}, {L"quiet", L"night"}, {L"party", L"quiet"}};

}  // namespace

TEST(ASceneTakesEverythingAndGivesItBack) {
    Bench b;
    const Moment before = b.at.Now();
    b.Go(L"night");
    CHECK(b.Said() == L"Night: Scene on" && b.notices.shown.back().window == kWindow && b.notices.shown.back().glyph == 0xF08C);
    CHECK(b.at.Output() == L"headphones" && b.at.Input() == L"desk");
    CHECK(Near((*b.at.system)[L"headphones"].volume, 0.4f) && Near((*b.at.system)[L"speakers"].volume, 0.5f));
    CHECK(b.at.mics->Muted(L"headset") && b.at.mics->Muted(L"desk"));
    CHECK(Near(b.Of(2).volume, 0.3f) && !b.Of(2).muted);
    CHECK(Near(b.Of(1).volume, 0.6f) && b.Of(1).muted);
    CHECK(Near(b.Of(3).volume, 0.8f) && !b.Of(3).muted);
    b.Off();
    CHECK(Same(before, b.at.Now()));
    CHECK(b.OwesNothing());
}

// Programs are muted and turned down before others are unmuted and turned up, and a device before programs move to it.
TEST(NothingIsLouderOnTheWayThanBeforeAndAfter) {
    for (const bool silent : {false, true})  // the chat was muted on the headphones, and so was the microphone
        for (const auto& [from, to] : kWays) {
            Bench b;
            if (silent) {
                b.at.sessions->remembered[On(L"headphones", kChat)] = true;
                b.MuteMicrophone(true);
            }
            if (*from) b.Go(from);
            const Moment first = b.at.Now();
            b.at.noting = true;
            b.Go(to);
            const Moment last = b.at.Now();
            CHECK(b.at.moments.size() > 2);
            CHECK(NeverLouder(b.at.moments, first, last, Narrow(from) + " to " + Narrow(to)));
        }
}

// The same while programs take their time to move, and while none ever does.
TEST(AProgramThatMovesLateIsNotHeardBeforeItsVolumeIsSet) {
    Bench b;
    const Moment first = b.at.Now();
    b.at.noting = true;
    b.GoAsFarAsSilence(L"night", L"headphones");
    // It is said at once, and not when the last of them is there.
    CHECK(b.Said() == L"Night: Scene on");
    for (audio::Session& s : b.at.sessions->world) s.active = false;
    for (const auto& [path, pid] : {std::pair{kGame, 1}, {kMusic, 2}, {kChat, 3}}) {
        b.at.sessions->Play(path, pid, L"headphones");
        b.at.moments.push_back(b.at.Now());
        b.at.Run(0.1);
    }
    b.at.silent = false;
    b.at.Run();
    CHECK(Near((*b.at.system)[L"headphones"].volume, 0.4f) && Near(b.Of(2).volume, 0.3f));
    CHECK(NeverLouder(b.at.moments, first, b.at.Now(), "late"));
    b.Off();

    // Nobody comes: the device does not stay silent.
    for (audio::Session& s : b.at.sessions->world) s.active = s.device == L"speakers";
    b.scenes().TurnOn(L"night", kWindow);
    b.at.Run(2);
    CHECK(Near((*b.at.system)[L"headphones"].volume, 0.4f) && b.scenes().On() == L"night");
}

// Whenever Mixbar is killed on the way, the next one finds in state.json what it needs to bring back exactly what there
// was before the first scene. And nothing is loud in between.
TEST(KilledAtAnyMomentASceneCanStillBeUndone) {
    size_t kills = 0;
    for (const auto& [from, to] : kWays) {
        std::vector<Moment> moments;
        Moment before, first, last;
        {
            Bench b;
            before = b.at.Now();
            if (*from) b.Go(from);
            first = b.at.Now();
            b.at.noting = true;
            b.Go(to);
            last = b.at.Now();
            moments = b.at.moments;
            moments.push_back(last);
        }
        size_t n = 0;
        for (const Moment& m : moments) {
            const std::string what = Narrow(from) + " to " + Narrow(to) + ", killed at " + std::to_string(++n) + " of " + std::to_string(moments.size());
            Bench b;
            b.at.CrashedAt(m);
            b.at.noting = true;
            b.at.Start();
            const Moment started = b.at.Now();
            bool good = NeverLouder(b.at.moments, first, last, what + " and started");
            // For none, it had not begun, or was through.
            if (!b.scenes().On().empty()) {
                b.at.moments.clear();
                b.Off();
                good &= NeverLouder(b.at.moments, started, b.at.Now(), what + " and undone");
            }
            const std::string different = Differences(before, b.at.Now());
            if (!different.empty()) std::printf("    %s: %s\n", what.c_str(), different.c_str());
            CHECK(good && different.empty());
            CHECK(b.OwesNothing());
            ++kills;
        }
    }
    CHECK(kills > 100);
}

TEST(AfterSeveralScenesWhatComesBackIsFromBeforeTheFirst) {
    Bench b;
    const Moment before = b.at.Now();
    b.Go(L"night");
    const Moment night = b.at.Now();
    b.Go(L"party");
    CHECK(b.at.Output() == L"speakers" && Near((*b.at.system)[L"speakers"].volume, 0.9f) && Near(b.Of(2).volume, 1.0f));
    // What only the first one had is as before: its device has its own volume, and the game is heard.
    CHECK(Near((*b.at.system)[L"headphones"].volume, 0.8f) && !b.Of(1).muted && b.at.Input() == L"headset");
    b.Go(L"night");
    CHECK(Same(night, b.at.Now()));
    b.Go(L"quiet");
    b.Off();
    CHECK(Same(before, b.at.Now()));
    CHECK(b.OwesNothing());
}

// ---------------------------------------------------------------- what somebody changes meanwhile

TEST(WhatSomebodyHasChangedSinceStays) {
    struct Case {
        const char* what;
        std::function<void(Bench&)> change;
        std::function<bool(Bench&)> stays;
        std::function<void(Moment&)> otherwise = {};  // how it is after the scene, compared to before
    };
    const std::wstring music = On(L"headphones", kMusic), game = On(L"headphones", kGame);
    const Case cases[] = {
        {"the output device",
         [](Bench& b) {
             b.at.SwitchOutput(L"speakers");
             b.at.SwitchOutput(L"headphones");
             b.at.SwitchOutput(L"speakers");
         },
         [](Bench& b) { return b.at.Output() == L"speakers"; }},
        {"the volume of the device",
         [](Bench& b) {
             b.at.system->SetVolume(L"headphones", 0.55f);
             b.at.Run();
         },
         [](Bench& b) { return Near((*b.at.system)[L"headphones"].volume, 0.55f); }, [](Moment& m) { m.sounds[L"headphones"].volume = 0.55f; }},
        {"the volume of a program", [](Bench& b) { b.SetVolume(2, 0.45f); }, [=](Bench& b) { return Near(b.at.sessions->volumes[music], 0.45f); },
         [=](Moment& m) { m.volumes[music] = 0.45f; }},
        {"the mute of a program", [](Bench& b) { b.SetMuted(2, true); }, [=](Bench& b) { return b.at.sessions->remembered[music]; },
         [=](Moment& m) { m.muted[music] = true; }},
        {"a mute that the scene has made",
         [](Bench& b) {
             b.SetMuted(1, false);
             b.SetMuted(1, true);
         },
         [=](Bench& b) { return b.at.sessions->remembered[game]; }, [=](Moment& m) { m.muted[game] = true; }},
    };
    for (const bool restarted : {false, true})
        for (const Case& c : cases) {
            Bench b;
            Moment before = b.at.Now();
            b.Go(L"night");
            c.change(b);
            if (restarted) {
                b.at.CrashedAt(b.at.Now());
                b.at.Start();
                CHECK(b.scenes().On() == L"night");
            }
            b.Off();
            const bool stays = c.stays(b);
            if (c.otherwise) c.otherwise(before);
            const bool same = Same(before, b.at.Now());
            if (!stays || !same) std::printf("    %s%s\n", c.what, restarted ? ", and Mixbar has been started again" : "");
            CHECK(stays && same);
            CHECK(b.OwesNothing());
        }
}

TEST(WhatSomebodyChangedWhileMixbarWasNotThereStays) {
    Bench b;
    Moment before = b.at.Now();
    b.Go(L"night");
    Moment now = b.at.Now();
    const std::wstring music = On(L"headphones", kMusic);
    for (audio::Session& s : now.world)
        if (s.identifier == music) s.volume = now.volumes[music] = 0.66f;
    now.sounds[L"headphones"].volume = 0.7f;
    b.at.CrashedAt(now);
    b.at.Start();
    CHECK(Near(b.Of(2).volume, 0.66f));  // and the scene does not take it again
    b.Off();
    before.volumes[music] = 0.66f;
    before.sounds[L"headphones"].volume = 0.7f;
    CHECK(Same(before, b.at.Now()));
}

// What was changed by hand while the first one was on is what there was before the second, as far as that changes it.
TEST(AnotherSceneTakesWhatSomebodyHasChangedAndGivesThatBack) {
    Bench b;
    b.Go(L"quiet");
    b.SetVolume(2, 0.5f);
    b.Go(L"party");
    CHECK(Near(b.Of(2).volume, 1.0f));
    b.Off();
    CHECK(Near(b.Of(2).volume, 0.5f) && Near(b.Of(3).volume, 0.5f));

    // A scene that has nothing for it leaves it alone.
    b.Go(L"quiet");
    b.SetMuted(3, false);
    b.SetVolume(3, 0.7f);
    b.Go(L"night");
    b.Off();
    CHECK(!b.at.sessions->remembered[On(L"speakers", kChat)] && Near(b.at.sessions->volumes[On(L"speakers", kChat)], 0.7f));
    CHECK(b.OwesNothing());
}

// ---------------------------------------------------------------- programs that come and go

TEST(AProgramThatStartsWhileASceneIsOnGetsItsVolumeThen) {
    Bench b;
    b.at.sessions->Quit(2);
    b.at.Run();
    b.Go(L"quiet");
    b.at.sessions->Play(kMusic, 20);
    b.at.Run();
    CHECK(Near(b.Of(20).volume, 0.2f));
    // Again: it has what Windows has remembered, which is the scene's. It is set all the same, since a rule may keep the
    // volumes of programs, and goes by what it is told.
    b.at.sessions->Quit(20);
    b.at.sessions->Play(kMusic, 21);
    int told = 0;
    b.at.changesSeen = [&](const std::vector<audio::Change>& changes) {
        for (const audio::Change& c : changes) told += c.volume && Near(*c.volume, 0.2f);
    };
    b.at.Run();
    b.at.changesSeen = nullptr;
    CHECK(Near(b.Of(21).volume, 0.2f) && told == 1);
    // A second window of it as well.
    b.at.sessions->Play(kMusic, 22);
    b.at.Run();
    b.Off();
    CHECK(Near(b.Of(21).volume, 0.9f) && Near(b.Of(22).volume, 0.9f));
    CHECK(b.OwesNothing());
}

// A program that is not running cannot be given anything back. Windows would start it as the scene had it, some day.
TEST(AProgramThatWasClosedWhileASceneWasOnIsAsBeforeWhenItStartsAgain) {
    for (const bool restarted : {false, true}) {
        Bench b;
        b.Go(L"quiet");
        b.at.sessions->Quit(2);
        b.at.sessions->Quit(3);
        b.at.Run();
        b.Off();
        CHECK(!b.OwesNothing() && b.at.sessions->Subscribers() == 1);
        if (restarted) {
            b.at.CrashedAt(b.at.Now());
            b.at.Start();
        }
        b.at.sessions->Play(kMusic, 20);
        b.at.Run();
        CHECK(Near(b.Of(20).volume, 0.9f) && b.at.sessions->Subscribers() == 1);
        CHECK(b.at.sessions->Play(kChat, 30).muted);
        b.at.Run();
        CHECK(!b.Of(30).muted && Near(b.Of(30).volume, 0.5f));
        CHECK(b.OwesNothing() && b.at.sessions->Subscribers() == 0);
    }
}

TEST(WhatASceneOwesToARemovedProgramIsForgotten) {
    Bench b;
    b.Go(L"quiet");
    b.at.sessions->Quit(2);
    b.Off();
    CHECK(!b.OwesNothing());
    b.at.uninstalled = kMusic;
    b.at.CrashedAt(b.at.Now());
    b.at.Start();
    CHECK(b.OwesNothing() && b.at.sessions->Subscribers() == 0);
}

// Players put their own volume back as they start, and so does a rule that keeps the volumes of programs. For a moment the
// scene is stronger; and what it is when the scene goes is what they have set.
TEST(AProgramThatSetsItselfAsItStartsGetsTheVolumeOfTheScene) {
    Bench b;
    b.at.sessions->Quit(2);
    b.Go(L"quiet");
    b.at.sessions->Play(kMusic, 20);
    b.at.Run(0.5);
    b.SetVolume(20, 0.75f);
    CHECK(Near(b.Of(20).volume, 0.2f));
    b.at.Run(4);
    b.Off();
    CHECK(Near(b.Of(20).volume, 0.75f));

    // Later it is somebody's wish.
    b.Go(L"quiet");
    b.at.sessions->Quit(20);
    b.at.sessions->Play(kMusic, 21);
    b.at.Run(4);
    b.SetVolume(21, 0.6f);
    CHECK(Near(b.Of(21).volume, 0.6f));
    // And stays that, also when the program starts again.
    b.at.sessions->Quit(21);
    b.at.sessions->Play(kMusic, 22);
    b.at.Run(4);
    CHECK(Near(b.Of(22).volume, 0.6f));
    b.Off();
    CHECK(Near(b.Of(22).volume, 0.6f));

    // One that does not give in has its way.
    b.Go(L"quiet");
    b.at.sessions->Quit(22);
    b.at.sessions->Play(kMusic, 23);
    for (int i = 0; i < 5; ++i) {
        b.at.Run(0.1);
        b.at.sessions->SetVolume(23, 0.8f);
    }
    b.at.Run();
    CHECK(Near(b.Of(23).volume, 0.8f));
}

TEST(ASceneLeavesOtherProgramsAlone) {
    Bench b;
    b.at.sessions->Play(L"C:\\other.exe", 9).volume = 0.35f;
    b.Go(L"quiet");
    CHECK(Near(b.Of(9).volume, 0.35f) && Near(b.Of(1).volume, 0.6f));
    b.at.sessions->Play(L"C:\\another.exe", 10).volume = 0.15f;
    b.at.Run();
    CHECK(Near(b.Of(10).volume, 0.15f));
    b.Off();
    CHECK(Near(b.Of(9).volume, 0.35f) && Near(b.Of(10).volume, 0.15f));
}

// ---------------------------------------------------------------- devices that are not there

TEST(ADeviceThatIsNotThereIsLeftOutAndSaid) {
    Bench b;
    b.at.Unplug(L"headphones", L"speakers");
    b.at.Run(Presence::kArriving);  // and nobody waits for them any more
    const Moment before = b.at.Now();
    b.Go(L"night");
    CHECK(b.Said() == L"Night: Scene on, WH-1000XM5 disconnected");
    CHECK(b.at.Output() == L"speakers" && Near((*b.at.system)[L"speakers"].volume, 0.5f));
    CHECK(Near(b.Of(2).volume, 0.3f) && b.Of(1).muted && b.at.Input() == L"desk");
    b.Off();
    CHECK(Same(before, b.at.Now()));
}

// Some devices come up only seconds after the user has signed in.
TEST(ADeviceThatIsMissingForAMomentIsWaitedFor) {
    for (const bool output : {true, false}) {
        Bench b;
        const Moment before = b.at.Now();
        b.Go(L"night");
        b.at.Exit();
        b.at.Start();
        FakeOutputs& devices = output ? *b.at.outputs : *b.at.inputs;
        const audio::DeviceList all = devices.devices;
        std::erase_if(devices.devices, [&](const auto& d) { return d.id == (output ? L"speakers" : L"headset"); });
        const size_t said = b.notices.shown.size();
        b.at.silent = true;  // Run does not wait for the end of it
        b.scenes().TurnOff(kWindow);
        b.at.Run(3);
        CHECK(b.scenes().OnItsWay() && b.notices.shown.size() == said && b.at.Output() == L"headphones" && b.at.Input() == L"desk");
        CHECK(b.at.microphone.microphone->Now() == Microphone::State::Muted && Near(b.Of(2).volume, 0.3f));
        devices.devices = all;
        b.at.silent = false;
        b.at.Run();
        CHECK(b.Said() == L"Night: Scene off, microphone unmuted");
        CHECK(Same(before, b.at.Now()) && b.OwesNothing() && b.Listeners() == 0);
    }
}

TEST(ADeviceIsGoneWhenItDoesNotComeBack) {
    Bench b;
    b.Go(L"night");
    std::erase_if(b.at.outputs->devices, [](const auto& d) { return d.id == L"speakers"; });
    b.at.silent = true;
    b.scenes().TurnOff(kWindow);
    b.at.Run(Presence::kReturns - 1);
    CHECK(b.scenes().OnItsWay() && b.at.Output() == L"headphones");
    // Meanwhile it is wanted back on: nothing has been changed, and nothing is to be. And off again, for good.
    b.scenes().TurnOn(L"night", kWindow);
    CHECK(!b.scenes().OnItsWay() && b.scenes().On() == L"night");
    b.at.Run(Presence::kReturns + 1);
    CHECK(b.Said() == L"Night: Scene on" && b.scenes().On() == L"night");
    b.at.silent = false;
    b.scenes().TurnOff(kWindow);
    b.at.Run(Presence::kReturns + 1);
    CHECK(!b.scenes().OnItsWay() && b.Said() == L"Night: Scene off, microphone unmuted, Realtek(R) Audio disconnected");
}

namespace {

// Windows gives a device another id. Nothing it has on file for programs is about that one.
void Renumber(ScenesAt& at, const std::wstring& from, const std::wstring& to) {
    for (audio::DeviceList* list : {&at.outputs->devices, &at.inputs->devices})
        for (audio::Device& d : *list)
            if (d.id == from) d.id = to;
    const bool plays = at.system->current == from;
    const float volume = (*at.system)[from].volume;
    at.system->Unplug(from);
    at.system->all.erase(from);
    at.system->Plug(to, volume, plays);
}

}  // namespace

// After a restart of the computer. Every device there is has another id, and the programs start anew on them.
TEST(ADeviceWithAnotherIdIsStillTheSame) {
    Bench b;
    b.Go(L"night");
    b.at.Exit();
    Renumber(b.at, L"speakers", L"speakers'");
    Renumber(b.at, L"headphones", L"headphones'");
    b.at.sessions->world.clear();
    for (const auto& [path, pid] : {std::pair{kGame, 11}, {kMusic, 12}, {kChat, 13}}) b.at.sessions->Play(path, pid, L"headphones'");
    CHECK(Near(b.Of(12).volume, 1) && !b.Of(11).muted);
    b.at.Start();

    // The programs have what the scene wants, as before.
    CHECK(b.scenes().On() == L"night" && Near(b.Of(12).volume, 0.3f) && Near(b.Of(13).volume, 0.8f) && b.Of(11).muted);
    const double began = b.at.system->Awake();
    b.Off();
    CHECK(b.at.system->Awake() - began < Presence::kReturns);  // it has not waited for the old one
    CHECK(b.Said() == L"Night: Scene off, microphone unmuted" && b.at.Output() == L"speakers'" && b.at.Input() == L"headset");
    CHECK(Near((*b.at.system)[L"speakers'"].volume, 0.5f) && Near((*b.at.system)[L"headphones'"].volume, 0.8f));
    // On the headphones they had been so before the scene.
    for (const audio::Session& s : b.at.sessions->world)
        if (s.device == L"headphones'") CHECK(Near(s.volume, s.pid == 13 ? 0.2f : 1.0f) && !s.muted);
    CHECK(b.OwesNothing() && b.Listeners() == 0);

    // The scene in settings.json has the old id, and still means these headphones.
    b.Go(L"night");
    CHECK(b.Said() == L"Night: Scene on" && b.at.Output() == L"headphones'" && Near((*b.at.system)[L"headphones'"].volume, 0.4f));
    b.Off();
    CHECK(b.at.Output() == L"speakers'" && b.OwesNothing());
}

// The same for a microphone that the scene has muted: Windows has it muted under the other id as well.
TEST(AMicrophoneWithAnotherIdIsOpenedWhenTheSceneIsOver) {
    Bench b;
    b.at.mics->Add(L"camera", false, false, L"HD Webcam");
    b.at.mics->Add(L"line", false, true, L"USB Audio");  // that somebody has muted
    b.at.Run();
    b.Go(L"night");
    CHECK(b.at.mics->Muted(L"headset") && b.at.mics->Muted(L"desk") && b.at.mics->Muted(L"camera"));
    b.at.Exit();
    b.at.RenumberMicrophone(L"camera", L"camera'");
    b.at.RenumberMicrophone(L"line", L"line'");
    b.at.Start();
    CHECK(b.scenes().On() == L"night" && b.at.mics->Muted(L"camera'"));
    b.Off();
    CHECK(!b.at.mics->Muted(L"headset") && !b.at.mics->Muted(L"desk") && !b.at.mics->Muted(L"camera'") && b.at.mics->Muted(L"line'"));
}

// What is owed to headphones that were pulled out is theirs at another socket too, though no scene is on any more.
TEST(WhatIsOwedToADeviceIsGivenToItUnderAnotherId) {
    Bench b;
    b.Go(L"night");
    const audio::Device headphones = *std::ranges::find(b.at.outputs->devices, L"headphones", &audio::Device::id);
    b.at.Unplug(L"headphones", L"speakers");
    b.Off();
    CHECK(!b.OwesNothing() && b.at.system->Watchers() == 1 && b.at.outputs->Watchers() == 1);
    audio::Device again = headphones;
    again.id = L"another", again.adapter = L"2- WH-1000XM5", again.roles = 0;
    b.at.system->Plug(L"another", 0.4f);
    b.at.PlugIn(again);
    CHECK(Near((*b.at.system)[L"another"].volume, 0.8f));
}

// A list without names, from before there were any: it goes by the ids alone, and gets the names as soon as the devices
// are there.
TEST(ARecordWithoutNamesGoesByIds) {
    Bench b;
    b.Go(L"night");
    CHECK(b.at.File().find("\"name\": \"WH-1000XM5\"") != std::string::npos);
    SceneDevices devices;
    devices.Load(*json::Parse(R"({ "volumes": [ { "device": "headphones", "before": 0.8, "set": 0.4 } ] })"));
    const audio::OutputList other{{L"new", L"Headphones", L"WH-1000XM5"}};
    CHECK(!devices.FollowOutputs(other));
    CHECK(!devices.FollowOutputs(b.at.outputs->devices) && devices.FollowOutputs(other));
    json::Value saved;
    devices.Save(&saved);
    CHECK(saved[L"volumes"].Items().at(0)[L"device"].AsString() == L"new" && saved[L"volumes"].Items().at(0)[L"name"].AsString() == L"WH-1000XM5");
}

// Nobody waits for headphones that are in a drawer.
TEST(ADeviceThatHasLongBeenGoneIsNotWaitedFor) {
    Presence p(100);
    const audio::DeviceList both{{L"a", L"", L""}, {L"b", L"", L""}}, one{{L"a", L"", L""}};
    CHECK(p.Wait(L"c", 101) == Presence::kReturns && p.Wait({}, 101) == 0);
    CHECK(p.Wait(L"c", 100 + Presence::kArriving) == 0);
    p.Look(both, 300, true);
    CHECK(p.Wait(L"b", 1000) == 0);  // it is there
    p.Look(one, 1000, true);         // until now
    CHECK(p.Wait(L"a", 1003) == 0 && p.Wait(L"b", 1003) == Presence::kReturns - 3 && p.Wait(L"b", 1000 + Presence::kReturns) == 0);
    p.Look(one, 1100, true);
    CHECK(p.Wait(L"b", 1100) == 0);
    // Nobody has followed the devices since: when it went is not known, but it was long before the start of this.
    p.Look(both, 1200, false);
    p.Look(one, 2000, false);
    CHECK(p.Wait(L"b", 2000) == 0);

    Bench b;
    b.at.Unplug(L"headphones", L"speakers");
    b.at.Run(Presence::kArriving);
    b.at.silent = true;
    b.scenes().TurnOn(L"night", kWindow);
    const double began = b.at.system->Awake();
    CHECK(b.at.Until([&] { return !b.scenes().OnItsWay(); }) && b.at.system->Awake() == began);  // in no time at all
    CHECK(b.Said() == L"Night: Scene on, WH-1000XM5 disconnected");
}

// Windows takes another one when the headphones are pulled out: that is nobody's choice, and what was before comes back.
TEST(ADeviceThatGoesWhileASceneIsOnIsNobodysChoice) {
    Bench b;
    b.at.outputs->devices.push_back({L"display", L"Display", L"Display Audio", audio::DeviceForm::Display});
    b.at.system->Plug(L"display", 0.6f);
    b.Go(L"night");
    b.at.Unplug(L"headphones", L"display");
    CHECK(b.at.Output() == L"display");
    b.Off();
    CHECK(b.at.Output() == L"speakers" && b.at.Input() == L"headset");
    // What was taken from the headphones waits for them.
    CHECK(!b.OwesNothing() && b.at.system->Watchers() == 1);
    CHECK(Near((*b.at.system)[L"headphones"].volume, 0.4f));
    b.at.PlugIn({L"headphones", L"Headphones", L"WH-1000XM5", audio::DeviceForm::Headphones});
    CHECK(Near((*b.at.system)[L"headphones"].volume, 0.8f));
    CHECK(b.at.system->Watchers() == 0);
}

TEST(TheDeviceFromBeforeTheSceneIsGone) {
    Bench b;
    b.Go(L"night");
    b.at.Unplug(L"speakers", L"headphones");
    b.at.Run(Presence::kArriving);
    b.Off();
    CHECK(b.Said() == L"Night: Scene off, microphone unmuted, Realtek(R) Audio disconnected");
    CHECK(b.at.Output() == L"headphones" && b.at.Input() == L"headset" && Near((*b.at.system)[L"headphones"].volume, 0.8f));
}

// It could not be turned down, so it would be loud at once.
TEST(ADeviceThatCannotBeTurnedDownDoesNotGetToPlay) {
    Bench b;
    b.at.system->refuses = true;
    b.Go(L"night");
    CHECK(b.at.Output() == L"speakers" && b.Said() == L"Night: Scene on, couldn't switch to WH-1000XM5");
    CHECK(b.at.Input() == L"desk" && Near(b.Of(2).volume, 0.3f));
    b.at.system->refuses = false;
    b.Off();
    CHECK(b.at.Output() == L"speakers" && Near((*b.at.system)[L"headphones"].volume, 0.8f) && Near(b.Of(2).volume, 0.9f));
    CHECK(b.OwesNothing());
}

TEST(ASwitchThatWindowsRefusesIsSaid) {
    Bench b;
    const Moment before = b.at.Now();
    b.at.outputs->refuse = true;
    b.Go(L"night");
    CHECK(b.at.Output() == L"speakers" && b.Said() == L"Night: Scene on, couldn't switch to WH-1000XM5");
    CHECK(Near(b.Of(2).volume, 0.3f));
    b.Off();
    CHECK(Same(before, b.at.Now()) && b.OwesNothing());
}

TEST(TheDeviceForCallsIsSwitchedByItself) {
    Bench b;
    SoundScene s{.id = L"calls", .icon = &Icon(L"meeting")};
    s.output = SoundScene::Defaults{{L"speakers", L"Realtek(R) Audio"}, L"headphones"};
    b.settings.Set(L"scenes", AddScene(b.settings.Root()[L"scenes"], s));
    b.Go(L"calls");
    CHECK(DefaultsIn(b.at.outputs->devices) == (Defaults{L"speakers", L"headphones"}));
    b.Off();
    CHECK(DefaultsIn(b.at.outputs->devices) == (Defaults{L"speakers", L"speakers"}));
}

// A rule may keep a device from getting louder than somebody can bear. It is above every scene, and what it has turned down
// is not taken for somebody's change.
TEST(ADeviceIsNotSetAboveItsLimit) {
    Bench b;
    const Moment before = b.at.Now();
    b.at.limits[L"speakers"] = 0.7f;
    b.Go(L"party");
    CHECK(Near((*b.at.system)[L"speakers"].volume, 0.7f));
    // It is lowered while the scene is on.
    b.at.limits[L"speakers"] = 0.6f;
    b.at.system->SetVolume(L"speakers", 0.6f);
    b.at.Run();
    b.Off();
    CHECK(Same(before, b.at.Now()));
}
