// Scenes beside the rules: the volumes that are kept for programs, the one for new programs, and the limit of a device.
#include "features/scenes.h"
#include "scenes_bench.h"

using namespace soundhud;
using Moment = ScenesAt::Moment;

namespace {

// The volumes of the three programs are kept.
struct Keeping : Bench {
    Keeping() {
        at.rules->KeepAppVolumes(true);
        at.Run(10);
    }
    void SetVolumeInSoundHUD(DWORD pid, float volume) {
        at.rules->ByHand()->Apply({{Of(pid).instance, {}, volume}});
        at.Run();
    }
    // What it gets when it starts by itself, some time later.
    float StartsWith(const wchar_t* path, DWORD pid, float remembered) {
        at.sessions->volumes[On(L"speakers", path)] = remembered;
        at.sessions->Play(path, pid);
        at.Run(10);
        const float volume = Of(pid).volume;
        at.sessions->Quit(pid);
        at.Run(1);
        return volume;
    }
};

}  // namespace

// What a scene sets is not learnt, however long it stands, and what is kept is what it was.
TEST(AVolumeOfASceneIsNotKeptForTheProgram) {
    Keeping b;
    const Moment before = b.at.Now();
    b.Go(L"quiet");
    b.at.Run(60);
    CHECK(Near(b.Of(2).volume, 0.2f) && Near(b.Of(3).volume, 0.4f));
    b.Off();
    CHECK(Same(before, b.at.Now()) && b.OwesNothing());
    b.at.sessions->Quit(2);
    b.at.Run();
    CHECK(Near(b.StartsWith(kMusic, 20, 1.0f), 0.9f));
}

// The rule sees it start and sets it to what is kept, or the scene does first: in the end it has what the scene has for it,
// and then what is kept.
TEST(ASceneWinsOverWhatIsKeptForAProgramThatStarts) {
    for (const float remembered : {0.2f, 0.9f, 1.0f}) {
        Keeping b;
        b.at.sessions->Quit(2);
        b.at.Run();
        b.Go(L"quiet");
        b.at.sessions->volumes[On(L"speakers", kMusic)] = remembered;
        b.at.sessions->Play(kMusic, 20);
        b.at.Run(10);
        CHECK(Near(b.Of(20).volume, 0.2f));
        // Once more while the scene is on, when Windows gives it the volume of the scene.
        b.at.sessions->Quit(20);
        b.at.Run();
        b.at.sessions->Play(kMusic, 21);
        b.at.Run(10);
        CHECK(Near(b.Of(21).volume, 0.2f));
        b.Off();
        CHECK(Near(b.Of(21).volume, 0.9f) && b.OwesNothing());
        b.at.Run(10);
        b.at.sessions->Quit(21);
        b.at.Run();
        CHECK(Near(b.StartsWith(kMusic, 22, 1.0f), 0.9f));
    }
}

TEST(AProgramThatStartsAgainAfterTheSceneHasWhatIsKept) {
    Keeping b;
    b.Go(L"quiet");
    b.at.sessions->Quit(2);
    b.at.Run();
    b.Off();
    CHECK(Near(b.StartsWith(kMusic, 20, 0.2f), 0.9f) && b.at.scenes->On().empty());
    CHECK(Near(b.StartsWith(kMusic, 21, 1.0f), 0.9f));
}

// A program that sets itself as it starts is held to the volume of the scene, and the rule would have held it to what is
// kept: so that is what it gets when the scene goes.
// The scene goes while the program is not there, and the rule gives it what is kept. Nothing is for now any more then.
TEST(NothingIsForNowOnceAProgramHasWhatIsKept) {
    Keeping b;
    const Moment before = b.at.Now();
    b.Go(L"party");
    CHECK(b.state.Root()[L"rules"].Find(L"forNow"));
    b.at.sessions->Quit(2);
    b.at.sessions->Quit(3);
    b.at.sessions->Tell();
    b.at.Run();
    b.Off();
    for (const auto& [path, pid] : {std::pair{kMusic, 20}, {kChat, 30}}) {
        b.at.sessions->Play(path, pid);
        b.at.sessions->Tell();
    }
    b.at.Run(10);
    CHECK(Same(before, b.at.Now()) && b.OwesNothing() && !b.state.Root()[L"rules"].Find(L"forNow"));
}

TEST(AProgramThatSetsItselfUnderASceneStillGetsWhatIsKept) {
    Keeping b;
    b.at.sessions->Quit(2);
    b.at.Run();
    b.Go(L"quiet");
    b.at.sessions->Play(kMusic, 20);
    b.at.Run(0.5);
    b.at.sessions->SetVolume(20, 1.0f);
    b.at.sessions->Tell();
    b.at.Run(10);
    CHECK(Near(b.Of(20).volume, 0.2f));
    b.Off();
    CHECK(Near(b.Of(20).volume, 0.9f));
}

TEST(ANewProgramThatStartsUnderASceneGetsTheVolumeForNewOnesAfterIt) {
    Bench b;
    b.at.sessions->Quit(2);
    b.at.rules->SetNewAppVolume(40);
    b.at.Run(10);
    b.Go(L"quiet");
    b.at.sessions->volumes.clear();
    audio::Session& s = b.at.sessions->Play(kMusic, 20);
    s.identifier = L"speakers|\\Device\\HarddiskVolume3\\Music\\music.exe%b{0}";  // as Windows writes it
    s.instance = s.identifier + L"|1%b20";
    b.at.Run(10);
    CHECK(Near(b.Of(20).volume, 0.2f));
    b.Off();
    CHECK(Near(b.Of(20).volume, 0.4f) && b.OwesNothing());
}

// Programs that go along to another device are sessions that start there, for the rules as well.
TEST(ASceneChangesTheDeviceWhileVolumesAreKept) {
    Keeping b;
    // On the headphones the music is kept at 70 %.
    b.at.SwitchOutput(L"headphones");
    b.at.Run(10);
    b.SetVolumeInSoundHUD(2, 0.7f);
    b.at.SwitchOutput(L"speakers");
    b.at.Run(10);
    const Moment before = b.at.Now();
    b.at.noting = true;
    b.Go(L"night");
    b.at.Run(10);
    CHECK(Near(b.Of(2).volume, 0.3f) && b.at.Output() == L"headphones");
    const Moment night = b.at.Now();
    CHECK(NeverLouder(b.at.moments, before, night, "night"));
    b.at.moments.clear();
    b.Off();
    b.at.Run(10);
    CHECK(NeverLouder(b.at.moments, night, b.at.Now(), "back"));
    CHECK(Same(before, b.at.Now()) && b.OwesNothing());
    b.at.SwitchOutput(L"headphones");
    b.at.Run(10);
    CHECK(Near(b.Of(2).volume, 0.7f));
}

// The same where Windows remembers another volume than the one that is kept, so that the rule and the scene both set it as
// it gets there.
TEST(WhatIsKeptOnTheOtherDeviceComesBackThere) {
    Keeping b;
    b.at.SwitchOutput(L"headphones");
    b.at.Run(10);
    b.SetVolumeInSoundHUD(2, 0.7f);
    b.at.SwitchOutput(L"speakers");
    b.at.Run(10);
    std::erase_if(b.at.sessions->world, [](const auto& s) { return s.device == L"headphones"; });
    b.at.sessions->volumes[On(L"headphones", kMusic)] = 1.0f;
    b.at.Run();
    b.Go(L"night");
    CHECK(Near(b.Of(2).volume, 0.3f));
    b.Off();
    CHECK(Near(b.at.sessions->volumes[On(L"headphones", kMusic)], 0.7f));
}

// What somebody changes while a scene is on is his, for the scene and for the rule.
TEST(WhatSomebodyChangesUnderASceneIsKept) {
    for (const bool inSoundHUD : {true, false}) {
        Keeping b;
        b.Go(L"quiet");
        b.at.Run(10);
        if (inSoundHUD) b.SetVolumeInSoundHUD(2, 0.6f);
        else b.SetVolume(2, 0.6f);
        b.at.Run(5);
        b.Off();
        CHECK(Near(b.Of(2).volume, 0.6f) && Near(b.Of(3).volume, 0.5f));
        b.at.sessions->Quit(2);
        b.at.Run();
        CHECK(Near(b.StartsWith(kMusic, 20, 1.0f), 0.6f));
    }
}

// It counts as a wish then, and the scene is made of it: but what was there before the scene comes back with the next wish.
TEST(AfterAnUpdateWhatWasBeforeTheSceneIsKeptAgain) {
    for (const bool restarted : {false, true}) {
        for (const bool another : {false, true}) {
            Keeping b;
            b.Go(L"quiet");
            b.at.Run(10);
            b.SetVolumeInSoundHUD(2, 0.6f);
            b.at.Run(5);
            b.scenes().Update(L"quiet");
            b.at.Run();
            CHECK(Near(*b.scenes().Find(L"quiet")->apps->front().volume, 0.6f) || Near(*b.scenes().Find(L"quiet")->apps->back().volume, 0.6f));
            if (restarted) {
                b.at.CrashedAt(b.at.Now());
                b.at.Start();
                b.at.Run(5);
            }
            if (another) {
                b.Go(L"party");
                b.at.Run(10);
            }
            b.Off();
            b.at.Run(5);
            CHECK(Near(b.Of(2).volume, 0.9f) && b.OwesNothing());
            b.at.sessions->Quit(2);
            b.at.Run();
            CHECK(Near(b.StartsWith(kMusic, 20, 1.0f), 0.9f));
        }
    }
}

// Whatever moment SoundHUD is killed at, no volume of a scene is kept as if somebody had wanted it.
TEST(KilledUnderASceneNothingOfItIsKept) {
    std::vector<Moment> moments;
    {
        Keeping b;
        b.at.noting = true;
        b.Go(L"quiet");
        b.at.Run(5);
        moments = b.at.moments;
        moments.push_back(b.at.Now());
    }
    CHECK(moments.size() > 4);
    for (const Moment& m : moments) {
        Keeping b;
        b.at.CrashedAt(m);
        b.at.Start();
        b.at.Run(10);
        b.Off();
        b.at.Run(5);
        CHECK(Near(b.Of(2).volume, 0.9f) && Near(b.Of(3).volume, 0.5f));
        b.at.sessions->Quit(2);
        b.at.Run();
        CHECK(Near(b.StartsWith(kMusic, 20, 1.0f), 0.9f));
    }
}

// The limit is above every scene. What it has turned down is nobody's change.
TEST(TheLimitOfADeviceIsAboveAScene) {
    Bench b;
    const Moment before = b.at.Now();
    b.at.rules->SetLimit(L"speakers", 70);
    b.at.Run();
    b.at.noting = true;
    b.Go(L"party");
    b.at.Run(10);
    for (const Moment& m : b.at.moments) CHECK(m.sounds.at(L"speakers").volume < 0.704f);
    CHECK(Near((*b.at.system)[L"speakers"].volume, 0.7f));
    b.at.rules->SetLimit(L"speakers", 60);
    b.at.Run(10);
    CHECK(Near((*b.at.system)[L"speakers"].volume, 0.6f));
    b.Off();
    b.at.Run(10);
    CHECK(Same(before, b.at.Now()) && b.OwesNothing());
}

// A limit that came while the scene was on, below what was there before.
TEST(AVolumeThatComesBackStopsAtTheLimit) {
    Bench b;
    b.Go(L"night");
    b.at.rules->SetLimit(L"speakers", 30);
    b.at.Run(10);
    b.at.noting = true;
    b.Off();
    b.at.Run(10);
    for (const Moment& m : b.at.moments) CHECK(m.sounds.at(L"speakers").volume < 0.504f);
    CHECK(Near((*b.at.system)[L"speakers"].volume, 0.3f) && b.at.Output() == L"speakers" && b.OwesNothing());
}

// The rules listen for themselves; a scene adds nothing when it has gone.
TEST(RulesThatAreOnDoNotKeepAScenesListeners) {
    Keeping b;
    const size_t before = b.Listeners();
    b.Go(L"night");
    b.at.Run(10);
    b.Off();
    b.at.Run(10);
    CHECK(b.at.Until([&] { return b.Listeners() <= before; }));
}
