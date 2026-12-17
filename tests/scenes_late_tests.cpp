// Programs that go along to another device with a scene, and come up there with what they had on the one before: with what
// the scene has given them, that is, and perhaps only once the scene is long gone.
#include "features/scenes.h"
#include "scenes_bench.h"

using namespace mixbar;
using Moment = ScenesAt::Moment;

namespace {

const std::pair<const wchar_t*, DWORD> kThree[] = {{kGame, 11}, {kMusic, 12}, {kChat, 13}};

// Windows has one volume and one mute for a program, wherever it plays.
struct Carrying : Bench {
    // Once they have been started again, programs take so many seconds to another device.
    explicit Carrying(double takes = 0) : takes_(takes) {
        for (const auto& [path, pid] : kThree) at.sessions->volumes[On(L"headphones", path)] = at.sessions->volumes[On(L"speakers", path)];
        at.carries = true;
        at.Exit();
        at.Start();
    }
    // Somebody has signed out and in again: the programs have been nowhere but on the device that plays now.
    void SignIn() {
        at.Exit();
        at.sessions->world.clear();
        at.comings.clear();
        at.takes = takes_;
        at.Start();
        for (const auto& [path, pid] : kThree) at.sessions->Play(path, pid, at.Output());
        at.Run();
    }
    // That with "night" on, and now it goes. The programs are on their way if that takes longer than a second.
    void OffAfterSignIn() {
        Go(L"night");
        at.Run(6);
        SignIn();
        Off();
    }
    bool Heard(const wchar_t* path) const { return at.Now().Loudness(path) > 0; }

private:
    const double takes_;
};

}  // namespace

// At once, while the device is still held at no volume, after that, and when the scene is long over. The scene is off at
// once all the same, and nobody listens once they are there.
TEST(AProgramThatArrivesWithWhatTheSceneHasGivenItIsAsBefore) {
    for (const double takes : {0.0, 0.3, 1.5, 4.0}) {
        Carrying b(takes);
        const Moment before = b.at.Now();
        b.Go(L"night");
        b.at.Run(6);
        b.SignIn();
        const Moment night = b.at.Now();
        b.at.noting = true;
        b.Off();
        CHECK(b.Said() == L"Night: Scene off, microphone unmuted" && b.at.Output() == L"speakers");
        if (takes > 1) {
            CHECK(b.at.comings.size() == 3 && !b.OwesNothing() && b.at.sessions->Subscribers() == 1 && b.at.system->Alarms() == 1);
            b.at.Run(takes - 0.5);
        }
        CHECK(b.at.comings.empty() && b.Of(12).device == L"speakers" && Same(before, b.at.Now()));
        CHECK(b.OwesNothing() && b.Listeners() == 0);
        // Once the device can be heard, nobody can do anything about one that comes later and was louder in the scene.
        if (takes < 0.6) CHECK(NeverLouder(b.at.moments, night, b.at.Now(), "late"));
    }
}

TEST(AProgramThatArrivesLateGetsTheVolumeOfTheScene) {
    for (const double takes : {0.0, 0.3, 1.5, 4.0}) {
        Carrying b(takes);
        const Moment before = b.at.Now();
        b.at.takes = takes;
        b.Go(L"night");
        b.at.Run(5);
        CHECK(b.Of(2).device == L"headphones" && Near(b.Of(2).volume, 0.3f) && b.Of(1).muted && Near(b.Of(3).volume, 0.8f));
        // From one scene to another, whose device they have not been on since they were started: the second one has no word
        // about the game, which is as before then.
        b.SignIn();
        b.Go(L"party");
        b.at.Run(5);
        CHECK(b.Of(12).device == L"speakers" && Near(b.Of(12).volume, 1.0f) && Near(b.Of(13).volume, 0.1f));
        CHECK(Near(b.Of(11).volume, 0.6f) && !b.Of(11).muted);
        b.Off();
        b.at.Run(5);
        CHECK(Same(before, b.at.Now()) && b.OwesNothing() && b.Listeners() == 0);
    }
}

// The headphones are pulled out, or somebody switches, while the scene is on.
TEST(WhoArrivesOnADeviceThatTheSceneHasNotChosenIsAsBeforeAfterIt) {
    for (const bool pulled : {true, false}) {
        Carrying b;
        const Moment before = b.at.Now();
        b.Go(L"night");
        b.SignIn();
        b.at.SwitchOutput(L"speakers");
        if (pulled) b.at.Unplug(L"headphones", L"speakers");
        CHECK(b.Of(12).device == L"speakers" && Near(b.Of(12).volume, 0.3f) && b.Of(11).muted);
        b.Off();
        for (const auto& [path, pid] : kThree)
            CHECK(Near(b.Of(pid).volume, before.volumes.at(On(L"speakers", path))) && !b.Of(pid).muted);
    }
}

// What it comes with is something else: that is its own, or somebody has set it meanwhile. And what somebody sets as soon
// as it is there stays, though it be what the scene had.
TEST(AProgramThatArrivesWithAnythingElseKeepsThat) {
    Carrying b(2);
    b.OffAfterSignIn();
    CHECK(b.at.comings.size() == 3);
    for (ScenesAt::Coming& c : b.at.comings) {
        if (c.was.pid == 11) c.was.muted = false;  // at 60 %, as in the scene
        if (c.was.pid == 12) c.was.volume = 0.45f;
        if (c.was.pid == 13) c.was.muted = true;
    }
    b.at.Run(2);
    CHECK(b.at.comings.empty() && Near(b.Of(12).volume, 0.45f) && !b.Of(11).muted && Near(b.Of(13).volume, 0.8f) && b.Of(13).muted);
    CHECK(b.OwesNothing() && b.Listeners() == 0);

    Carrying c(2);
    c.OffAfterSignIn();
    c.at.Run(2);
    CHECK(Near(c.Of(12).volume, 0.9f));
    c.SetVolume(12, 0.3f);
    c.at.Run(6);
    CHECK(Near(c.Of(12).volume, 0.3f) && c.OwesNothing());
}

// One that has been there since it was started is where it was, whatever that is.
TEST(AProgramThatComesBackToItsOwnVolumeKeepsIt) {
    for (const bool switched : {false, true}) {  // by somebody, and only then the scene goes
        Carrying b;
        b.SetVolume(2, 0.3f);  // as in the scene
        b.at.SwitchOutput(L"headphones");
        b.SetVolume(2, 0.95f);
        b.at.SwitchOutput(L"speakers");
        b.Go(L"night");
        if (switched) b.at.SwitchOutput(L"speakers");
        b.Off();
        b.at.Run(6);
        CHECK(Near(b.Of(2).volume, 0.3f) && Near(b.at.sessions->volumes[On(L"headphones", kMusic)], 0.95f));
    }
}

// It was closed while the scene was on, and is started on the other device long after it.
TEST(AProgramThatStartsOnTheOtherDeviceWithWhatTheSceneHasGivenItIsAsBefore) {
    Carrying b;
    b.Go(L"night");
    b.SignIn();
    b.at.sessions->Quit(12);
    b.at.sessions->Quit(13);
    b.at.Run();
    b.Off();
    b.at.Run(60);
    b.at.sessions->volumes[On(L"speakers", kMusic)] = 0.3f;
    b.at.sessions->volumes[On(L"speakers", kChat)] = 0.7f;  // somebody has seen to that since
    b.at.sessions->Play(kMusic, 20);
    b.at.sessions->Play(kChat, 30);
    b.at.Run();
    CHECK(Near(b.Of(20).volume, 0.9f) && Near(b.Of(30).volume, 0.7f));
}

// It is no longer there, or stays where it is: after some seconds nobody waits for it.
TEST(NobodyWaitsForLongForAProgramThatDoesNotArrive) {
    for (const bool quits : {true, false}) {
        Carrying b(SceneApps::kComes + 60);
        b.OffAfterSignIn();
        CHECK(!b.OwesNothing() && b.at.sessions->Subscribers() == 1);
        if (quits)
            for (const auto& [path, pid] : kThree) b.at.sessions->Quit(pid);
        b.at.Run(SceneApps::kComes - 2);
        CHECK(!b.OwesNothing() && b.at.sessions->Subscribers() == 1 && b.at.system->Alarms() == 1);
        b.at.Run(2);
        CHECK(b.OwesNothing() && b.Listeners() == 0);
        const int applies = b.at.sessions->applies;
        b.at.Run(70);
        CHECK(b.at.sessions->applies == applies && b.at.comings.empty());
    }
}

// Back on before they have arrived, and off again: they have been on the one device and the other by then.
TEST(ASceneGoesOnAndOffWhileProgramsAreOnTheirWay) {
    for (const double takes : {0.3, 1.5, 3.0}) {
        Carrying b(takes);
        const Moment before = b.at.Now();
        b.OffAfterSignIn();
        b.Go(L"night");
        b.Off();
        b.Go(L"party");
        b.Go(L"night");
        b.Off();
        b.at.Run(10);
        CHECK(Same(before, b.at.Now()) && b.OwesNothing() && b.Listeners() == 0);
    }
}

// Mixbar is killed while they are on their way, at any moment; and the next one is there before them, or after.
TEST(KilledWhileProgramsAreOnTheirWay) {
    for (const double takes : {0.0, 0.3, 1.5}) {
        std::vector<Moment> moments;
        Moment before;
        {
            Carrying b(takes);
            before = b.at.Now();
            b.Go(L"night");
            b.at.Run(6);
            b.SignIn();
            b.at.noting = true;
            b.Off();
            for (int i = 0; i < 20; ++i) {
                b.at.moments.push_back(b.at.Now());
                b.at.Run(0.05);
            }
            moments = b.at.moments;
        }
        for (const Moment& m : moments)
            for (const bool signedOut : {false, true}) {
                Carrying b(takes);
                b.at.takes = takes;
                b.at.CrashedAt(m);
                if (signedOut) {
                    // They have arrived without Mixbar, and that is what they start with the next time, whenever that is.
                    for (const ScenesAt::Coming& c : b.at.comings) {
                        b.at.sessions->volumes[On(L"speakers", c.was.path.c_str())] = c.was.volume;
                        b.at.sessions->remembered[On(L"speakers", c.was.path.c_str())] = c.was.muted;
                    }
                    b.at.comings.clear();
                    b.at.sessions->world.clear();
                }
                b.at.Start();
                if (signedOut) {
                    b.at.Run(60);
                    for (const auto& [path, pid] : kThree) b.at.sessions->Play(path, pid + 10, b.at.Output());
                    b.at.Run();
                }
                if (!b.scenes().On().empty()) b.Off();
                b.at.Run(6);
                // What is owed on the other device as well is given back there.
                b.at.SwitchOutput(L"headphones");
                b.at.Run(3);
                b.at.SwitchOutput(L"speakers");
                b.at.Run(3);
                CHECK(Same(before, b.at.Now()) && b.OwesNothing());
            }
    }
}

// The scene has muted the game, and Solo is on for the music, or A/B for its group: nobody else is heard because of a scene
// that goes, and the volumes are as before. What the scene has muted is heard again after Solo.
TEST(NobodyIsHeardBesideSoloWhoArrivesLate) {
    for (const bool solo : {true, false})
        for (const double takes : {0.0, 0.3, 1.5}) {
            Carrying b(takes);
            b.at.ab->Put({L"music", kMusic}, AbGroup::A);
            b.at.ab->Put({L"chat", kChat}, AbGroup::B);
            b.Go(L"night");
            b.SignIn();
            if (solo) b.at.solo->Start(kMusic, kWindow);
            else b.at.ab->SwitchTo(AbGroup::A, kWindow);
            b.at.Run();
            CHECK(b.Heard(kMusic) && !b.Heard(kChat));
            b.at.noting = true;
            b.Off();
            b.at.Run(3);
            CHECK(b.at.comings.empty() && Near(b.Of(11).volume, 0.6f) && Near(b.Of(12).volume, 0.9f) && Near(b.Of(13).volume, 0.5f));
            for (const Moment& m : b.at.moments) CHECK(m.Loudness(kChat) == 0 && (!solo || m.Loudness(kGame) == 0));
            if (!solo) continue;
            CHECK(!b.OwesNothing());
            b.at.solo->End(kWindow);
            b.at.Run();
            CHECK(b.Heard(kGame) && b.OwesNothing());
        }
}

// The rule that keeps the volumes of programs: what one has before the scene is kept for it, and nothing of the scene's.
TEST(WhatIsKeptForAProgramIsWhatItHadBeforeItArrived) {
    for (const double takes : {0.0, 1.5}) {
        Carrying b(takes);
        b.at.rules->KeepAppVolumes(true);
        b.at.Run(10);
        b.OffAfterSignIn();
        b.at.Run(20);
        CHECK(Near(b.Of(12).volume, 0.9f) && b.OwesNothing());
        CHECK(b.at.File().find("music.exe\",\n        \"volume\": 0.3") == std::string::npos);  // neither as a wish nor for now
        b.at.sessions->Quit(12);
        b.at.Run();
        b.at.sessions->volumes[On(L"speakers", kMusic)] = 1.0f;
        b.at.sessions->Play(kMusic, 20);
        b.at.Run(10);
        CHECK(Near(b.Of(20).volume, 0.9f));
    }
}
