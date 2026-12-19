// Scenes beside Solo, the timers, the microphone and its key; the ends of SoundHUD; and how scenes are made and reached.
#include "features/scenes.h"
#include "scenes_bench.h"

using namespace soundhud;
using Moment = ScenesAt::Moment;

// ---------------------------------------------------------------- Solo

TEST(SoloLiesOnTopOfAScene) {
    Bench b;
    const Moment before = b.at.Now();
    b.Go(L"quiet");
    const Moment quiet = b.at.Now();
    b.at.solo->Start(kGame, kWindow);
    b.at.Run();
    CHECK(b.Of(2).muted && b.Of(3).muted);
    // What Solo mutes is nobody's change to the scene.
    b.at.solo->End(kWindow);
    b.at.Run();
    CHECK(Same(quiet, b.at.Now()));
    b.Off();
    CHECK(Same(before, b.at.Now()));
}

TEST(ASceneComesAndGoesUnderSolo) {
    for (const bool soloLast : {true, false}) {
        Bench b;
        const Moment before = b.at.Now();
        b.at.solo->Start(kGame, kWindow);
        b.at.Run();
        b.at.noting = true;
        b.Go(L"quiet");  // which mutes the chat, and leaves the music to be heard
        CHECK(b.Of(2).muted && b.Of(3).muted && Near(b.Of(2).volume, 0.2f) && !b.Of(1).muted);
        if (soloLast) {
            b.Off();
            CHECK(b.Of(2).muted && b.Of(3).muted && Near(b.Of(2).volume, 0.9f));
            // Nobody was heard in between whom Solo keeps silent.
            for (const Moment& m : b.at.moments) CHECK(m.Loudness(kMusic) == 0 && m.Loudness(kChat) == 0);
            b.at.solo->End(kWindow);
            b.at.Run();
        } else {
            b.at.solo->End(kWindow);
            b.at.Run();
            CHECK(!b.Of(2).muted && b.Of(3).muted);  // as the scene has it
            b.Off();
        }
        CHECK(Same(before, b.at.Now()));
        CHECK(b.OwesNothing() && b.at.File().find("\"session\"") == std::string::npos);
    }
}

// The scene has muted it, and then Solo comes: it belongs to those that are silent, and has its sound back when both are
// gone.
TEST(WhatASceneHasMutedStaysSilentAsLongAsSoloIsOn) {
    Bench b;
    const Moment before = b.at.Now();
    b.Go(L"quiet");
    b.at.solo->Start(kGame, kWindow);
    b.at.Run();
    b.Off();
    CHECK(b.Of(3).muted && Near(b.Of(3).volume, 0.5f) && !b.OwesNothing());
    b.at.solo->End(kWindow);
    b.at.Run();
    CHECK(Same(before, b.at.Now()) && b.OwesNothing() && b.at.sessions->Subscribers() == 0);
}

// Another scene comes under Solo and goes again, before anybody could be unmuted for it.
TEST(WhatTheSceneBeforeHasMutedComesBackAfterSolo) {
    for (const wchar_t* whom : {kGame, kChat}) {
        Bench b;
        const Moment before = b.at.Now();
        b.Go(L"quiet");
        b.at.solo->Start(whom, kWindow);
        b.at.Run();
        b.Go(L"party");
        b.Off();
        CHECK(b.Of(3).muted && !b.OwesNothing());
        b.at.solo->End(kWindow);
        b.at.Run();
        CHECK(Same(before, b.at.Now()) && b.OwesNothing() && b.at.sessions->Subscribers() == 0);
    }
}

// Somebody has muted them all but one, so Solo for that one has nothing to mute. They are to be silent all the same.
TEST(ASceneUnmutesNobodyBesideSolo) {
    Bench b;
    b.SetMuted(2, true);
    b.SetMuted(3, true);
    const Moment before = b.at.Now();
    b.at.solo->Start(kGame, kWindow);
    b.at.Run();
    b.at.noting = true;
    b.Go(L"party");
    CHECK(b.Of(2).muted && b.Of(3).muted && Near(b.Of(2).volume, 1.0f));
    for (const Moment& m : b.at.moments) CHECK(m.Loudness(kMusic) == 0 && m.Loudness(kChat) == 0);
    b.at.solo->End(kWindow);
    b.at.Run();
    CHECK(!b.Of(2).muted && !b.Of(3).muted);  // as the scene has it
    b.Off();
    CHECK(Same(before, b.at.Now()) && b.OwesNothing());
}

// SoundHUD is killed at any moment: Solo ends then, and the scene does not.
TEST(KilledWhileASceneComesUnderSolo) {
    for (const wchar_t* to : {L"quiet", L""}) {
        std::vector<Moment> moments;
        Moment before;
        {
            Bench b;
            before = b.at.Now();
            b.at.solo->Start(kGame, kWindow);
            b.at.Run();
            if (!*to) b.Go(L"quiet");
            b.at.noting = true;
            b.Go(to);
            moments = b.at.moments;
            moments.push_back(b.at.Now());
        }
        for (const Moment& m : moments) {
            Bench b;
            b.at.CrashedAt(m);
            b.at.Start();
            if (!b.scenes().On().empty()) b.Off();
            CHECK(Same(before, b.at.Now()));
            CHECK(b.OwesNothing());
        }
    }
}

// On the other device nobody has been muted yet.
TEST(NobodyIsHeardBesideSoloWhileASceneChangesTheDevice) {
    Bench b;
    b.at.solo->Start(kGame, kWindow);
    b.at.Run();
    const Moment first = b.at.Now();
    b.at.noting = true;
    b.Go(L"night");
    CHECK(NeverLouder(b.at.moments, first, b.at.Now(), "solo"));
    for (const Moment& m : b.at.moments) CHECK(m.Loudness(kMusic) == 0 && m.Loudness(kChat) == 0);
}

// ---------------------------------------------------------------- A/B

namespace {

// The music is in A and the chat in B; the game is in neither.
struct AbBeside : Bench {
    AbBeside() {
        at.ab->Put({L"music", kMusic}, AbGroup::A);
        at.ab->Put({L"chat", kChat}, AbGroup::B);
    }
    void Hear(AbGroup group) {
        at.ab->SwitchTo(group, kWindow);
        at.Run();
        CHECK(at.ab->Active() == group);
    }
    void AbOff() {
        at.ab->TurnOff(kWindow);
        at.Run();
        CHECK(!at.ab->Active());
        for (const audio::Session& s : at.sessions->world) CHECK(!at.solo->Silenced(s));  // nobody is, as soon as it is over
    }
    bool AllOver() const { return OwesNothing() && at.File().find("\"session\"") == std::string::npos; }
};

}  // namespace

// Nobody of the silent group is heard because of a scene, and whoever is in the other group is, whatever the scene says:
// "quiet" mutes the chat. Afterwards everything is as before, whichever of the two has gone first.
TEST(ASceneComesAndGoesUnderAb) {
    for (const wchar_t* scene : {L"quiet", L"night", L"party"}) {
        for (const AbGroup group : {AbGroup::A, AbGroup::B}) {
            for (const bool abLast : {true, false}) {
                AbBeside b;
                const Moment before = b.at.Now();
                b.Hear(group);
                b.at.noting = true;
                b.Go(scene);
                const bool music = group == AbGroup::A;
                CHECK(b.at.Now().Loudness(music ? kMusic : kChat) > 0);
                if (abLast) b.Off();
                for (const Moment& m : b.at.moments) CHECK(m.Loudness(music ? kChat : kMusic) == 0);
                b.at.noting = false;
                b.AbOff();
                if (!abLast) {
                    const Moment with = b.at.Now();
                    CHECK(b.Of(3).muted == (std::wstring(scene) == L"quiet"));
                    b.Off();
                    b.Go(scene);
                    CHECK(Same(with, b.at.Now()));  // as it is without A/B
                    b.Off();
                }
                CHECK(Same(before, b.at.Now()) && b.AllOver());
                CHECK(b.at.sessions->Subscribers() == 0);
            }
        }
    }
}

// A scene has muted the chat, and then A/B takes that over: the chat is heard with its group, and that is nobody's wish
// against the scene. The scene goes while the chat is heard, while it is silent, and after A/B.
TEST(AMuteOfASceneIsTakenOverByAbForAWhile) {
    for (const int goes : {0, 1, 2}) {
        AbBeside b;
        const Moment before = b.at.Now();
        b.Go(L"quiet");
        const Moment quiet = b.at.Now();
        CHECK(b.Of(3).muted);
        b.Hear(AbGroup::B);
        CHECK(!b.Of(3).muted && b.Of(2).muted);
        b.Hear(AbGroup::A);
        if (goes == 1) b.Off();
        CHECK(b.Of(3).muted && !b.Of(2).muted);
        b.Hear(AbGroup::B);
        if (goes == 0) b.Off();
        CHECK(!b.Of(3).muted && b.Of(2).muted);
        b.AbOff();
        if (goes == 2) {
            CHECK(Same(quiet, b.at.Now()));
            b.Off();
        }
        CHECK(Same(before, b.at.Now()) && b.AllOver());
    }
}

// The same where nobody is silent, because nobody of the other group runs: then a scene does not wait for anything.
TEST(AMuteOfASceneUnderAbWithNobodySilent) {
    AbBeside b;
    b.at.ab->Put({L"music", kMusic}, std::nullopt);
    b.at.ab->Put({L"other", L"C:\\other.exe"}, AbGroup::A);
    const Moment before = b.at.Now();
    b.Go(L"quiet");
    b.Hear(AbGroup::B);
    CHECK(!b.Of(3).muted);
    b.Off();
    CHECK(!b.Of(3).muted);
    b.Go(L"quiet");
    CHECK(!b.Of(3).muted);
    b.AbOff();
    CHECK(b.Of(3).muted);
    b.Off();
    CHECK(Same(before, b.at.Now()) && b.AllOver());
}

// Muted by the scene, unmuted by A/B, and then gone, until both are over.
TEST(WhoStartsAgainAfterASceneAndAbIsAsBefore) {
    for (const bool sceneFirst : {true, false}) {
        AbBeside b;
        const Moment before = b.at.Now();
        if (sceneFirst) b.Go(L"quiet");
        b.Hear(AbGroup::B);
        if (!sceneFirst) b.Go(L"quiet");
        b.at.sessions->Quit(3);
        b.at.sessions->Tell();
        b.at.Run();
        b.AbOff();
        b.Off();
        b.at.sessions->Play(kChat, 4);
        b.at.sessions->Tell();
        b.at.Run();
        CHECK(Same(before, b.at.Now()) && b.AllOver() && b.at.sessions->Subscribers() == 0);
    }
}

// The scene hears of the sounds on another device before A/B does, and is to unmute somebody there.
TEST(NobodyOfTheSilentGroupIsHeardOnAnotherDevice) {
    AbBeside b;
    b.at.sessions->remembered[On(L"headphones", kMusic)] = true;
    b.Go(L"party");
    b.Hear(AbGroup::B);
    b.at.SwitchOutput(L"headphones");
    CHECK(b.Of(2).device == L"headphones" && b.Of(2).muted && !b.Of(3).muted);
    b.Off();
    CHECK(b.Of(2).muted);
    b.AbOff();
    CHECK(b.Of(2).muted && b.AllOver());
}

// SoundHUD is killed at any moment: A/B ends then, and the scene does not.
TEST(KilledWhileASceneAndAbAreOn) {
    std::vector<Moment> moments;
    Moment before;
    {
        AbBeside b;
        before = b.at.Now();
        b.at.noting = true;
        b.Go(L"quiet");
        b.Hear(AbGroup::B);
        b.Hear(AbGroup::A);
        b.Hear(AbGroup::B);
        b.Off();
        b.Go(L"quiet");
        b.AbOff();
        moments = b.at.moments;
    }
    CHECK(moments.size() > 10);
    for (const Moment& m : moments) {
        AbBeside b;
        b.at.CrashedAt(m);
        b.at.Start();
        if (!b.scenes().On().empty()) b.Off();
        CHECK(Same(before, b.at.Now()) && b.AllOver());
    }
}

// ---------------------------------------------------------------- the timers

TEST(ATimedMuteGoesOnThroughAScene) {
    Bench b;
    const Moment before = b.at.Now();
    b.at.timers->Start(TimerKind::Mute, 5, kWindow);
    b.at.Run();
    CHECK((*b.at.system)[L"speakers"].muted);
    b.at.noting = true;
    b.Go(L"night");
    CHECK(b.at.timers->Now(TimerKind::Mute).on && (*b.at.system)[L"headphones"].muted && !(*b.at.system)[L"speakers"].muted);
    b.Off();
    CHECK(b.at.timers->Now(TimerKind::Mute).on && (*b.at.system)[L"speakers"].muted);
    for (const Moment& m : b.at.moments)
        for (const wchar_t* path : {kGame, kMusic, kChat}) CHECK(m.Loudness(path) == 0);
    b.at.timers->Stop(TimerKind::Mute, kWindow);
    b.at.Run();
    CHECK(Same(before, b.at.Now()));
}

// The volume of the moment is on its way to nothing, and nobody has set it. It is also what the timer gives back.
TEST(ASceneWhileTheSleepTimerFadesCountsWithTheVolumeFromBefore) {
    for (const bool comes : {true, false}) {
        Bench b;
        if (!comes) b.Go(L"party");
        b.at.timers->Start(TimerKind::Sleep, 5, kWindow);
        b.at.Run(5 * 60 + 10);  // it takes half a minute
        const float now = (*b.at.system)[L"speakers"].volume;
        CHECK(now > 0.01f && now < (comes ? 0.45f : 0.85f));
        b.at.noting = true;
        if (comes) b.Go(L"party");
        else b.Off();
        // It does not become loud now, with somebody half asleep, and the timer goes on.
        for (const Moment& m : b.at.moments) CHECK(m.sounds.at(L"speakers").volume < now + 0.004f);
        CHECK(b.at.timers->Now(TimerKind::Sleep).on);
        for (audio::Session& s : b.at.sessions->world) s.active = false;  // nobody plays on
        b.at.Run(60);
        CHECK(!b.at.timers->Now(TimerKind::Sleep).on);
        CHECK(Near((*b.at.system)[L"speakers"].volume, comes ? 0.9f : 0.5f));
        if (comes) b.Off();
        CHECK(Near((*b.at.system)[L"speakers"].volume, 0.5f));
    }
}

// ---------------------------------------------------------------- the microphone

TEST(AMicrophoneMutedByHandStaysMuted) {
    Bench b;
    // Muted before: the scene has nothing to take.
    b.MuteMicrophone(true);
    b.Go(L"night");
    b.Off();
    CHECK(b.at.mics->Muted(L"headset") && b.at.mics->Muted(L"desk"));
    // Opened and muted again while the scene is on: whoever did that means it.
    b.MuteMicrophone(false);
    b.Go(L"night");
    b.MuteMicrophone(false);
    b.MuteMicrophone(true);
    b.Off();
    CHECK(b.at.mics->Muted(L"headset"));
    // Opened, and left open.
    b.MuteMicrophone(false);
    b.Go(L"night");
    b.MuteMicrophone(false);
    b.Off();
    CHECK(!b.at.mics->Muted(L"headset"));
}

// A program, or Windows, opens the one it needs. The other one is open again after the scene, as it was; unless somebody has
// muted them since.
TEST(AMicrophoneOpenedElsewhereUnderASceneLeavesNoOtherMuted) {
    for (const bool mutedSince : {false, true}) {
        Bench b;
        b.Go(L"night");
        CHECK(b.at.mics->Muted(L"headset") && b.at.mics->Muted(L"desk"));
        b.at.mics->ByHand(L"headset", false);
        b.at.Run();
        CHECK(!b.at.mics->Muted(L"headset") && b.at.mics->Muted(L"desk"));
        if (mutedSince) b.MuteMicrophone(true);
        b.Off();
        CHECK(b.at.mics->Muted(L"headset") == mutedSince && b.at.mics->Muted(L"desk") == mutedSince);
        CHECK(b.OwesNothing() && (b.at.File().find("\"stage\"") != std::string::npos) == mutedSince);
    }
}

// Somebody has muted them all. One scene opens the default one for a while; then a program opens the other one, and a scene
// that mutes comes and goes. The default one is still muted: nobody but the first scene has ever opened it.
TEST(WhatASceneHasOpenedForAWhileIsNotOpenedByTheNext) {
    Bench b;
    b.at.mics->ByHand(L"headset", true);
    b.at.mics->ByHand(L"desk", true);
    b.Go(L"party");
    CHECK(!b.at.mics->Muted(L"headset") && b.at.mics->Muted(L"desk"));
    b.Off();
    CHECK(b.at.mics->Muted(L"headset") && b.at.mics->Muted(L"desk"));
    b.at.mics->ByHand(L"desk", false);
    b.at.Run();
    b.Go(L"night");
    CHECK(b.at.mics->Muted(L"headset") && b.at.mics->Muted(L"desk"));
    b.Off();
    CHECK(b.at.mics->Muted(L"headset") && !b.at.mics->Muted(L"desk"));
}

// Only a scene that somebody has told to opens a microphone that was muted, and it says so.
TEST(ASceneThatOpensTheMicrophoneSaysSo) {
    Bench b;
    b.MuteMicrophone(true);
    b.Go(L"quiet");
    CHECK(b.at.mics->Muted(L"headset") && b.Said() == L"Work: Scene on");
    b.Go(L"party");
    CHECK(!b.at.mics->Muted(L"headset") && b.Said() == L"Party: Scene on, microphone unmuted");
    b.Off();
    CHECK(b.at.mics->Muted(L"headset") && b.Said() == L"Party: Scene off");
    // One that has muted it says so when it is open again.
    b.MuteMicrophone(false);
    b.Go(L"night");
    b.Off();
    CHECK(!b.at.mics->Muted(L"headset") && b.Said() == L"Night: Scene off, microphone unmuted");
}

// Somebody mutes it while a scene has it open: it stays muted, also when another comes that has no word about it.
TEST(WhoMutesTheMicrophoneWhileASceneHasItOpenWins) {
    Bench b;
    b.Go(L"party");
    b.MuteMicrophone(true);
    b.Go(L"quiet");
    CHECK(b.at.mics->Muted(L"headset"));
    b.Off();
    CHECK(b.at.mics->Muted(L"headset"));
}

// Push to talk is switched off under such a scene, with the key held: that is nobody's mute.
TEST(TheEndOfPushToTalkIsNoMuteForAScene) {
    Bench b;
    b.at.mics->ByHand(L"headset", true);
    b.at.mics->ByHand(L"desk", true);
    b.Go(L"party");
    CHECK(!b.at.mics->Muted(L"headset"));
    b.at.microphone.microphone->SetTalkKey(VK_RCONTROL);
    b.at.Run();
    b.keyboard.Press(VK_RCONTROL);
    b.at.Run();
    CHECK(b.at.microphone.microphone->Now() == Microphone::State::Talking);
    b.at.microphone.microphone->SetTalkKey(0);
    b.at.Run();
    CHECK(!b.at.mics->Muted(L"headset"));
    b.Off();
    CHECK(b.at.mics->Muted(L"headset") && b.at.mics->Muted(L"desk"));
}

TEST(PushToTalkGoesOnAfterAScene) {
    Bench b;
    b.at.microphone.microphone->SetTalkKey('T');
    b.at.Run();
    CHECK(LookUntil([&] { return b.at.microphone.microphone->Now() == Microphone::State::Waiting; }));
    b.Go(L"night");
    CHECK(b.at.microphone.microphone->Now() == Microphone::State::Muted);
    b.Off();
    CHECK(b.at.microphone.microphone->Now() == Microphone::State::Waiting && b.at.mics->Muted(L"headset"));
    // It is not open, so nothing says that it is.
    CHECK(b.Said() == L"Night: Scene off");
    // Muted by hand on top of push to talk, and a scene that opens it: it waits for the key then.
    b.at.microphone.microphone->SetMuted(true);
    b.at.Run();
    b.Go(L"party");
    CHECK(b.at.microphone.microphone->Now() == Microphone::State::Waiting && b.at.mics->Muted(L"headset"));
    b.Off();
    CHECK(b.at.microphone.microphone->Now() == Microphone::State::Muted);
}

// ---------------------------------------------------------------- what cannot be kept, and the ends of SoundHUD

TEST(ASceneTakesNothingThatCannotBeWrittenDown) {
    Bench b;
    const Moment before = b.at.Now();
    // state.json is somebody else's alone.
    wchar_t folder[MAX_PATH], path[MAX_PATH];
    GetTempPathW(MAX_PATH, folder);
    GetTempFileNameW(folder, L"mxl", 0, path);
    const HANDLE held = CreateFileW(path, GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    b.state.Load(path, 0);
    b.scenes().TurnOn(L"night", kWindow);
    b.at.Run();
    CHECK(b.scenes().On().empty() && b.Said() == L"Night: Couldn't turn on");
    CHECK(Same(before, b.at.Now()));
    CloseHandle(held);
    DeleteFileW(path);
}

TEST(ASceneStaysOnWhenSoundHUDExits) {
    Bench b;
    const Moment before = b.at.Now();
    b.Go(L"night");
    const Moment night = b.at.Now();
    b.at.Exit();
    // The microphone too: whoever asked for that knows of it.
    CHECK(Same(night, b.at.Now()));
    b.at.Start();
    CHECK(b.scenes().On() == L"night" && Same(night, b.at.Now()));
    b.Off();
    CHECK(Same(before, b.at.Now()) && b.OwesNothing());
}

// Windows signs off in the middle, or SoundHUD is told to exit: no device stays at no volume.
TEST(ExitingOnTheWayLeavesNoDeviceSilent) {
    Bench b;
    const Moment before = b.at.Now();
    b.GoAsFarAsSilence(L"night", L"headphones");
    b.at.Exit();
    b.at.silent = false;
    CHECK(Near((*b.at.system)[L"headphones"].volume, 0.4f));
    b.at.Start();
    CHECK(b.scenes().On() == L"night" && b.at.Output() == L"headphones");
    b.Off();
    CHECK(Same(before, b.at.Now()) && b.OwesNothing());
}

TEST(TheLastSceneAskedForWins) {
    Bench b;
    const Moment before = b.at.Now();
    b.scenes().TurnOn(L"night", kWindow);
    CHECK(b.scenes().On() == L"night");  // it is shown at once
    b.scenes().TurnOn(L"party", kWindow);
    b.scenes().TurnOn(L"quiet", kWindow);
    CHECK(b.scenes().On() == L"quiet");
    b.at.Run(3);
    CHECK(b.scenes().On() == L"quiet" && Near(b.Of(2).volume, 0.2f) && b.at.Output() == L"speakers");
    b.scenes().TurnOff(kWindow);
    b.scenes().TurnOn(L"night", kWindow);
    b.scenes().TurnOff(kWindow);
    b.at.Run(3);
    CHECK(b.scenes().On().empty() && Same(before, b.at.Now()) && b.OwesNothing());
}

// ---------------------------------------------------------------- nothing while nothing is on

// A scene that finds everything as it has it.
TEST(ASceneThatChangesNothingLeavesNothingBehind) {
    Bench b;
    b.SetVolume(2, 0.2f);
    b.SetVolume(3, 0.4f);
    b.SetMuted(3, true);
    b.Go(L"quiet");
    b.Off();
    CHECK(b.OwesNothing() && b.at.sessions->Subscribers() == 0);
}

TEST(WithoutASceneNothingIsListenedTo) {
    Bench b;
    CHECK(b.at.Until([&] { return b.Listeners() == 0; }) && b.at.File().empty());
    b.Go(L"quiet");
    // Programs that start, and which device plays.
    CHECK(b.at.sessions->Subscribers() == 1 && b.at.outputs->Watchers() == 1);
    CHECK(b.at.Until([&] { return b.Listeners() == 2; }));
    b.Go(L"night");
    CHECK(b.at.sessions->Subscribers() == 1 && b.at.outputs->Watchers() == 1 && b.at.inputs->Watchers() == 1);
    CHECK(b.at.system->Watchers() == 0 && b.at.system->Alarms() == 0 && b.at.mics->Registered() > 0);
    const int applies = b.at.sessions->applies, reads = b.at.sessions->reads, rings = b.at.system->rings;
    b.at.Run(30);
    CHECK(b.at.sessions->applies == applies && b.at.sessions->reads == reads && b.at.system->rings == rings);
    b.Off();
    CHECK(b.at.Until([&] { return b.Listeners() == 0; }));
    CHECK(b.at.File().find("\"last\": \"night\"") != std::string::npos);
}

// ---------------------------------------------------------------- making them

TEST(ASceneIsMadeOfTheMoment) {
    Bench b;
    int told = 0;
    const auto watch = b.scenes().Watch([&] { ++told; });
    b.scenes().Add(Icon(L"game"));
    CHECK(b.at.Until([&] { return b.scenes().Find(L"game").has_value(); }));
    CHECK(told == 1);
    const std::vector<SoundScene> all = b.scenes().All();
    CHECK(all.size() == 4 && all[3].id == L"game" && all[3].Label() == L"Game");
    CHECK(WordsFor(all[3]) == L"Realtek(R) Audio 50%, WH-1000XM5, 3 apps");
    CHECK(!all[3].muted && b.scenes().On().empty());
    // Everything is as the scene has it, so nothing happens; and still it is on, and can be updated.
    const Moment before = b.at.Now();
    b.Go(L"game");
    CHECK(Same(before, b.at.Now()));
    b.SetVolume(2, 0.4f);
    b.at.SwitchOutput(L"headphones");
    b.scenes().Update(L"game");
    CHECK(b.at.Until([&] { return WordsFor(*b.scenes().Find(L"game")) == L"WH-1000XM5 80%, WH-1000XM5, 3 apps"; }));
    // Everything is the scene's now, and goes back with it.
    b.Off();
    CHECK(b.at.Output() == L"speakers" && Near(b.Of(2).volume, 0.9f));
    CHECK(Same(before, b.at.Now()));
}

TEST(TheMicrophoneIsInASceneOnlyWhenItIsMutedOrAskedFor) {
    Bench b;
    b.MuteMicrophone(true);
    b.scenes().Add(Icon(L"movie"));
    b.at.Run();
    CHECK(b.at.Until([&] { return b.scenes().Find(L"movie").has_value(); }) && b.scenes().Find(L"movie")->muted == true);
    b.MuteMicrophone(false);
    b.scenes().AddPart(L"quiet", ScenePart::Microphone);
    b.at.Run();
    CHECK(b.at.Until([&] { return b.scenes().Find(L"quiet")->muted.has_value(); }) && b.scenes().Find(L"quiet")->muted == false);
    CHECK(json::Dump(b.settings.Root()).find("\"microphone\": \"open\"") != std::string::npos);
}

TEST(PartsOfASceneComeAndGo) {
    Bench b;
    const SoundScene night = *b.scenes().Find(L"night");
    b.Go(L"night");
    b.scenes().RemovePart(L"night", ScenePart::Output);
    b.scenes().RemovePart(L"night", ScenePart::Apps);
    CHECK(!b.scenes().Find(L"night")->output && !b.scenes().Find(L"night")->apps && b.scenes().Find(L"night")->volume);
    // Back as it was, for whoever has touched the switch by mistake.
    b.scenes().PutBack(L"night", night, ScenePart::Apps);
    CHECK(b.scenes().Find(L"night")->apps == night.apps);
    // What it took as it came on goes back all the same.
    b.Off();
    CHECK(b.at.Output() == L"speakers" && Near(b.at.sessions->volumes[On(L"headphones", kMusic)], 1.0f));
    b.Go(L"night");
    CHECK(b.at.Output() == L"speakers" && Near((*b.at.system)[L"headphones"].volume, 0.4f));
    b.Off();

    b.scenes().AddPart(L"quiet", ScenePart::Volume);
    b.at.Run();
    CHECK(b.scenes().Find(L"quiet")->volume->volume == 0.5f);
    b.scenes().SetIcon(L"quiet", Icon(L"night"));
    CHECK(b.scenes().Find(L"quiet")->Label() == L"Night 2");
}

TEST(RemovingTheSceneThatIsOnTakesItOff) {
    Bench b;
    const Moment before = b.at.Now();
    b.Go(L"party");
    b.scenes().Remove(L"party", kWindow);
    CHECK(b.scenes().All().size() == 2 && b.scenes().On().empty());
    b.at.Run();
    CHECK(Same(before, b.at.Now()) && b.scenes().Last() == L"night");
}

// Somebody has taken it out of settings.json while it was on. It is still on, and can be taken off.
TEST(ASceneThatIsNotInSettingsAnyMoreCanStillBeUndone) {
    Bench b;
    const Moment before = b.at.Now();
    b.Go(L"party");
    b.settings.Set(L"scenes", RemoveScene(b.settings.Root()[L"scenes"], 1));
    b.at.CrashedAt(b.at.Now());
    b.at.Start();
    const std::vector<SoundScene> all = b.scenes().All();
    CHECK(all.size() == 3 && all.back().id == L"party" && all.back().Label() == L"Party" && b.scenes().On() == L"party");
    // Nothing that is done to it lands on another one.
    const std::string settings = json::Dump(b.settings.Root());
    b.scenes().RemovePart(L"party", ScenePart::Apps);
    b.scenes().SetIcon(L"party", Icon(L"game"));
    CHECK(json::Dump(b.settings.Root()) == settings);
    b.Off();
    CHECK(Same(before, b.at.Now()) && b.scenes().All().size() == 2);
}

// ---------------------------------------------------------------- the sectors

TEST(TheSectorOfTheScenesTurnsTheLastOneOnAndOff) {
    Bench b;
    SectorAction& sector = b.at.Sector();
    wheel::Item item = sector.Describe(kWindow);
    CHECK(item.label == L"Scene" && item.detail == L"Night" && item.glyph == 0xF08C && !item.on);
    sector.Run(kWindow);
    b.at.Run();
    CHECK(sector.Describe(kWindow).on && b.scenes().On() == L"night");
    sector.Run(kWindow);
    b.at.Run();
    CHECK(b.scenes().On().empty());

    // Towards the user goes down the list.
    wheel::Center center;
    CHECK(!sector.Scroll(0, &center));
    CHECK(sector.Scroll(-1, &center) && center.value == L"2/3" && center.caption == L"Party");
    CHECK(sector.Scroll(-1, &center) && center.value == L"3/3" && center.caption == L"Work");
    CHECK(sector.Scroll(-1, &center) && center.value == L"1/3" && sector.Scroll(2, &center) && center.caption == L"Party");
    sector.Run(kWindow);
    b.at.Run();
    CHECK(b.scenes().On() == L"party" && sector.Describe(kWindow).detail == L"Party");
    // Going back to the one that is on leaves it on.
    CHECK(sector.Scroll(1, &center) && sector.Scroll(-1, &center) && center.caption == L"Party");
    sector.Run(kWindow);
    b.at.Run();
    CHECK(b.scenes().On() == L"party");
    CHECK(sector.Scroll(1, &center));
    sector.Dismiss();
    CHECK(!sector.Scroll(0, &center));
    sector.Run(kWindow);
    b.at.Run();
    CHECK(b.scenes().On().empty());

    // The last one is the last one, also after a restart.
    b.at.CrashedAt(b.at.Now());
    b.at.Start();
    CHECK(b.at.Sector().Describe(kWindow).detail == L"Party");
}

TEST(ASectorForOneScene) {
    Bench b;
    SectorAction& sector = b.at.Sector(L"scene.party");
    CHECK(sector.Describe(kWindow).label == L"Party" && !sector.Describe(kWindow).on);
    sector.Run(kWindow);
    b.at.Run();
    CHECK(sector.Describe(kWindow).on && b.scenes().On() == L"party");
    b.at.Sector(L"scene.night").Run(kWindow);
    b.at.Run();
    CHECK(b.scenes().On() == L"night");
    b.at.Sector(L"scene.night").Run(kWindow);
    b.at.Run();
    CHECK(b.scenes().On().empty());
    CHECK(!b.at.actions.Find(L"scene.other"));
    b.scenes().Remove(L"party", kWindow);
    sector.Run(kWindow);
    CHECK(sector.Describe(kWindow).label == L"scene.party");
}

TEST(WithoutAnySceneTheSectorOpensThePanel) {
    Bench b;
    b.settings.Set(L"scenes", json::Value::Array());
    SectorAction& sector = b.at.Sector();
    CHECK(sector.Describe(kWindow).label == L"Add scene" && sector.Describe(kWindow).glyph == 0xE710);
    wheel::Center center;
    CHECK(!sector.Scroll(1, &center));
    sector.Run(kWindow);
    CHECK(b.shell.shown == L"scenes");
}
