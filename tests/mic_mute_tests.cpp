// Muting the microphone for everybody: what is muted, what is opened again and what is left alone, with recording
// devices made up here. Those of the computer the tests run on are neither read nor touched.
#include "audio/mic_mute.h"

#include <algorithm>
#include <map>
#include <optional>

#include "audio/devices.h"
#include "audio/master_volume.h"
#include "check.h"
#include "fake_mics.h"
#include "posted.h"

using namespace soundhud;
using namespace soundhud::audio;
using Stage = MicHold::Stage;
using Ids = std::vector<std::wstring>;

namespace {

Mic Is(const wchar_t* id, bool muted, bool main = false) { return {id, main, muted}; }

// A MicMute over made-up devices, and the record somebody keeps for it.
struct Bench {
    UiThread ui;
    std::shared_ptr<FakeMics> mics = std::make_shared<FakeMics>();
    MicHold kept;
    int writes = 0;
    bool full = false;                // nothing can be kept
    std::function<void()> onKeep;     // when it is about to be
    std::unique_ptr<MicMute> mute;

    ~Bench() {
        mute.reset();
        CHECK(HandleUntil([&] { return Quiet(); }));
    }
    void Start() {
        mute = std::make_unique<MicMute>(kept, [this](const MicHold& hold) {
            if (onKeep) onKeep();
            if (full) return false;
            kept = hold;
            ++writes;
            return true;
        }, mics);
    }
    // Nothing is registered with the system.
    bool Quiet() {
        ui_thread::Post([] {});  // keeps the loop turning: letting go posts nothing itself
        return mics->Registered() == 0;
    }
    MicOutcome Set(bool muted) {
        std::optional<MicOutcome> said;
        mute->Set(muted, [&](MicOutcome o) { said = o; });
        CHECK(HandleUntil([&] { return said.has_value(); }));
        return said.value_or(MicOutcome::Refused);
    }
    // Until what has just happened to the devices has been seen: by looking for them again, and then here.
    template <typename F>
    bool Until(F done) {
        return HandleUntil([&] {
            ui_thread::Post([] {});
            return done();
        });
    }
};

}  // namespace

TEST(MicrophoneIsMutedOnlyWhenEveryOneIs) {
    CHECK(!AllMuted({}));  // there is nothing that could be
    CHECK(AllMuted({Is(L"a", true, true)}));
    CHECK(AllMuted({Is(L"a", true, true), Is(L"b", true)}));
    CHECK(!AllMuted({Is(L"a", true, true), Is(L"b", false)}));
}

TEST(MicMutePlans) {
    const std::vector<Mic> open = {Is(L"a", false, true), Is(L"b", false), Is(L"c", true), Is(L"d", true, true)};
    // All that are open are muted, and only they are SoundHUD's to open.
    MicPlan plan = PlanMute(open, {});
    CHECK((plan.mute == Ids{L"a", L"b"} && plan.open.empty() && plan.hold == MicHold{Stage::Muted, {L"a", L"b"}}));
    const std::vector<Mic> muted = {Is(L"a", true, true), Is(L"b", true), Is(L"c", true), Is(L"d", true, true)};
    CHECK((PlanMute(muted, plan.hold).mute.empty() && PlanMute(muted, plan.hold).hold == plan.hold));
    // Opening: the default ones, for calls as well, whoever muted them, and what SoundHUD muted. Never c.
    CHECK((PlanOpen(muted, plan.hold, true).open == Ids{L"a", L"b", L"d"}));
    CHECK((PlanOpen(muted, {}, true).open == Ids{L"a", L"d"}));
    // Giving back: only what SoundHUD muted.
    CHECK((PlanOpen(muted, plan.hold, false).open == Ids{L"a", L"b"}));
    CHECK((PlanOpen(muted, {}, false).open.empty()));
    // What has been opened is struck off; what was not there stays.
    CHECK((AfterOpening({Is(L"a", false, true)}, {Stage::Open, {L"a", L"b"}}) == MicHold{Stage::Open, {L"b"}}));
}

TEST(MicMutePlansForWhatOthersDo) {
    const MicHold held{Stage::Muted, {L"a"}};
    const Ids before = {L"a", L"c"};
    // A new one is muted too.
    MicPlan plan = PlanChange(before, {Is(L"a", true, true), Is(L"c", true), Is(L"n", false)}, held);
    CHECK((plan.mute == Ids{L"n"} && plan.hold == MicHold{Stage::Muted, {L"a", L"n"}}));
    // Unless it comes muted: then it is not SoundHUD's.
    plan = PlanChange(before, {Is(L"a", true, true), Is(L"c", true), Is(L"n", true)}, held);
    CHECK(plan.mute.empty() && plan.hold == held);
    // Away: still to be undone.
    CHECK(PlanChange(before, {Is(L"c", true)}, held).hold == held);
    // Somebody opens one, whichever: nothing is done to any, and new ones are left alone.
    plan = PlanChange(before, {Is(L"a", false, true), Is(L"c", true), Is(L"n", false)}, held);
    CHECK((plan.mute.empty() && plan.open.empty() && plan.hold == MicHold{Stage::Open, {}}) || plan.hold.stage == Stage::Broken);
    plan = PlanChange(before, {Is(L"a", true, true), Is(L"c", false), Is(L"n", false)}, held);
    CHECK((plan.mute.empty() && plan.open.empty() && plan.hold == MicHold{Stage::Broken, {L"a"}}));
    // After that, changes change nothing.
    plan = PlanChange({L"a", L"c", L"n"}, {Is(L"a", true, true), Is(L"c", true), Is(L"n", true), Is(L"m", false)}, plan.hold);
    CHECK((plan.mute.empty() && plan.open.empty() && plan.hold == MicHold{Stage::Broken, {L"a"}}));
    // Opened while it was away: it is opened when it comes back.
    plan = PlanChange({L"c"}, {Is(L"a", true), Is(L"c", true)}, {Stage::Open, {L"a"}});
    CHECK((plan.open == Ids{L"a"} && plan.mute.empty()));
}

TEST(MicMuteMutesAllAndGivesBackItsOwn) {
    Bench b;
    b.mics->Add(L"headset", true);
    b.mics->Add(L"webcam");
    b.mics->Add(L"line", false, true);  // muted by the user long ago
    b.onKeep = [&] { if (!b.writes) CHECK(!b.mics->Muted(L"headset") && !b.mics->Muted(L"webcam")); };  // first kept, then muted
    b.Start();
    CHECK(!b.mute->Known() && b.mics->finds == 0);  // nobody has asked for anything
    CHECK(b.Set(true) == MicOutcome::Done);
    CHECK(b.mics->Muted(L"headset") && b.mics->Muted(L"webcam") && b.mute->Muted());
    CHECK((b.kept == MicHold{Stage::Muted, {L"headset", L"webcam"}}) && b.writes == 1);
    CHECK(b.Set(false) == MicOutcome::Done);
    CHECK(!b.mics->Muted(L"headset") && !b.mics->Muted(L"webcam") && b.mics->Muted(L"line"));
    CHECK(b.kept.Nothing());
    CHECK(HandleUntil([&] { return b.Quiet(); }));  // with nothing to undo, nothing is listened to
}

// Muted by hand, and that is over since somebody else has opened one. A mute for now that comes and goes after that opens
// what it has muted itself, and only opening it by hand opens the rest.
TEST(MicMuteForNowOpensNothingThatWasMutedByHand) {
    Bench b;
    b.mics->Add(L"headset", true);
    b.mics->Add(L"webcam");
    b.Start();
    CHECK(b.Set(true) == MicOutcome::Done);
    b.mute->Own(true);
    CHECK((b.kept == MicHold{.stage = Stage::Muted, .byHand = {L"headset", L"webcam"}, .own = true}));
    const auto watch = b.mute->Watch([] {});
    b.mics->ByHand(L"headset", false);
    CHECK(b.Until([&] { return !b.mute->Muted(); }) && b.mics->Muted(L"webcam"));
    CHECK(b.Set(true) == MicOutcome::Done);
    CHECK((b.kept == MicHold{.stage = Stage::Muted, .muted = {L"headset"}, .byHand = {L"webcam"}}));
    b.mute->GiveBack();
    CHECK(!b.mics->Muted(L"headset") && b.mics->Muted(L"webcam"));
    CHECK(b.Set(true) == MicOutcome::Done && b.Set(false) == MicOutcome::Done);
    CHECK(!b.mics->Muted(L"headset") && !b.mics->Muted(L"webcam") && b.kept.Nothing());
}

// What somebody else had muted is open for a while, and is theirs again after that, whatever was muted meanwhile.
TEST(MicMuteReturnsWhatItHasLent) {
    Bench b;
    b.mics->Add(L"headset", true, true);
    b.mics->Add(L"webcam", false, true);
    b.Start();
    const auto watch = b.mute->Watch([] {});
    CHECK(b.Until([&] { return b.mute->Known(); }));
    b.onKeep = [&] { if (!b.writes) CHECK(b.mics->Muted(L"headset")); };  // first kept, then opened
    b.mute->Lend();
    CHECK(!b.mics->Muted(L"headset") && b.mics->Muted(L"webcam") && (b.kept == MicHold{.borrowed = {L"headset"}}));
    CHECK(b.Set(true) == MicOutcome::Done);
    b.mute->Return();
    CHECK((b.kept == MicHold{.stage = Stage::Muted}));
    // Somebody opens the other one; and one more mute for now comes and goes.
    b.mics->ByHand(L"webcam", false);
    CHECK(b.Until([&] { return !b.mute->Muted(); }));
    CHECK(b.Set(true) == MicOutcome::Done);
    b.mute->GiveBack();
    CHECK(b.mics->Muted(L"headset") && !b.mics->Muted(L"webcam") && b.kept.Nothing());
}

TEST(MicMuteOpensTheDefaultWhoeverMutedIt) {
    Bench b;
    b.mics->Add(L"headset", true, true);
    b.mics->Add(L"webcam", false, true);
    b.Start();
    bool told = false;
    const auto watch = b.mute->Watch([&] { told = true; });
    CHECK(HandleUntil([&] { return told; }));
    CHECK(b.mute->Known() && b.mute->Muted() && b.mute->Hold().Nothing());  // muted, by somebody else
    CHECK(b.Set(false) == MicOutcome::Done);
    CHECK(!b.mics->Muted(L"headset") && b.mics->Muted(L"webcam") && !b.mute->Muted() && b.writes == 0);
}

TEST(MicMuteCatchesWhatIsPluggedIn) {
    Bench b;
    b.mics->Add(L"headset", true);
    b.Start();
    CHECK(b.Set(true) == MicOutcome::Done);
    b.mics->Add(L"usb");
    CHECK(b.Until([&] { return b.mics->Muted(L"usb"); }));
    CHECK(b.Until([&] { return (b.kept == MicHold{Stage::Muted, {L"headset", L"usb"}}); }));
    // It goes, and SoundHUD opens the microphone meanwhile. When it comes back it is opened, and then nobody listens any more.
    b.mics->Plug(L"usb", false);
    CHECK(b.Until([&] { return b.mute->Mics().size() == 1; }));
    CHECK(b.Set(false) == MicOutcome::Done);
    CHECK(!b.mics->Muted(L"headset") && b.mics->Muted(L"usb") && (b.kept == MicHold{Stage::Open, {L"usb"}}));
    CHECK(b.mics->Registered() > 0);
    b.mics->Plug(L"usb", true);
    CHECK(b.Until([&] { return !b.mics->Muted(L"usb"); }));
    CHECK(b.kept.Nothing());
    CHECK(HandleUntil([&] { return b.Quiet(); }));
    // Without a mute, new ones are none of our business.
    b.mics->Add(L"another");
    HandlePosted();
    CHECK(!b.mics->Muted(L"another"));
}

TEST(MicMuteGoesAndComesBackDuringTheMute) {
    Bench b;
    b.mics->Add(L"headset", true);
    b.mics->Add(L"webcam");
    b.Start();
    CHECK(b.Set(true) == MicOutcome::Done);
    b.mics->Plug(L"webcam", false);
    CHECK(b.Until([&] { return b.mute->Mics().size() == 1; }));
    // A driver that forgets: it is muted again, and is still SoundHUD's to open.
    b.mics->all[L"webcam"].volume->muted = false;
    b.mics->Plug(L"webcam", true);
    CHECK(b.Until([&] { return b.mics->Muted(L"webcam"); }));
    CHECK(b.mute->Muted() && b.mute->Hold().muted.size() == 2);
    // The last one goes: nothing is muted, as there is nothing, but the next one will be.
    b.mics->Plug(L"webcam", false);
    b.mics->Plug(L"headset", false);
    CHECK(b.Until([&] { return b.mute->Mics().empty(); }));
    CHECK(!b.mute->Muted() && b.mute->Hold().stage == Stage::Muted);
    b.mics->Add(L"new", true);
    CHECK(b.Until([&] { return b.mics->Muted(L"new"); }));
    CHECK(b.Set(false) == MicOutcome::Done);
    CHECK((b.kept == MicHold{Stage::Open, {L"headset", L"webcam"}}));
    b.mics->Plug(L"webcam", true);
    b.mics->Plug(L"headset", true);
    CHECK(b.Until([&] { return !b.mics->Muted(L"headset") && !b.mics->Muted(L"webcam"); }));
}

TEST(MicMuteIsOverWhenSomebodyElseOpensOne) {
    Bench b;
    b.mics->Add(L"headset", true);
    b.mics->Add(L"webcam");
    b.Start();
    CHECK(b.Set(true) == MicOutcome::Done);
    b.mics->ByHand(L"webcam", false);
    CHECK(b.Until([&] { return b.mute->Hold().stage == Stage::Broken; }));
    // The headset stays as it is, and what comes now is left alone.
    CHECK(b.mics->Muted(L"headset") && !b.mute->Muted() && (b.kept == MicHold{Stage::Broken, {L"headset"}}));
    b.mics->Add(L"usb");
    HandlePosted();
    CHECK(!b.mics->Muted(L"usb") && b.mics->Muted(L"headset") && !b.mics->Muted(L"webcam"));
    // Muting again takes them all, opening gives them all back.
    CHECK(b.Set(true) == MicOutcome::Done && b.mics->Muted(L"usb") && b.mics->Muted(L"webcam"));
    CHECK(b.Set(false) == MicOutcome::Done);
    CHECK(!b.mics->Muted(L"headset") && !b.mics->Muted(L"webcam") && !b.mics->Muted(L"usb") && b.kept.Nothing());
}

TEST(MicMuteTellsEverybodyWhoWatches) {
    Bench b;
    b.mics->Add(L"headset", true);
    b.Start();
    int one = 0, two = 0;
    auto first = b.mute->Watch([&] { ++one; });
    auto second = b.mute->Watch([&] { ++two; });
    CHECK(HandleUntil([&] { return one == 1 && two == 1; }));
    b.mics->ByHand(L"headset", true);
    CHECK(HandleUntil([&] { return one == 2 && two == 2; }));
    CHECK(b.mute->Muted() && b.writes == 0);
    // Programs that turn the level up and down all the time are not news.
    for (int i = 0; i < 100; ++i) (*b.mics)[L"headset"].Change(i / 100.0f, kSomebodyElse);
    HandlePosted();
    CHECK(one == 2);
    // One that comes late hears how things are, and what we do ourselves is told at once.
    int three = 0;
    auto third = b.mute->Watch([&] { ++three; });
    HandlePosted();
    CHECK(three == 1 && one == 2);
    b.mute->Set(false);
    CHECK(!b.mics->Muted(L"headset") && one == 3 && two == 3 && three == 2);
    second.reset();
    b.mics->ByHand(L"headset", true);
    CHECK(HandleUntil([&] { return one == 4; }));
    CHECK(two == 3);
    first.reset();
    third.reset();
    CHECK(HandleUntil([&] { return b.Quiet(); }));
    CHECK(!b.mute->Known());
}

TEST(MicMuteTalk) {
    Bench b;
    b.mics->Add(L"headset", true);
    b.mics->Add(L"calls", true, true);  // the user had muted it
    b.mics->Add(L"webcam", false, true);
    b.Start();
    b.mute->Talk(true);  // nothing is known yet
    CHECK(!b.mute->Talking());
    CHECK(b.Set(true) == MicOutcome::Done);
    const int writes = b.writes;
    for (int i = 0; i < 3; ++i) {
        b.mute->Talk(true);
        CHECK(b.mute->Talking() && !b.mics->Muted(L"headset") && !b.mics->Muted(L"calls") && b.mics->Muted(L"webcam"));
        HandlePosted();
        CHECK(b.mute->Hold().stage == Stage::Muted);  // it is not over
        b.mute->Talk(false);
        CHECK(!b.mute->Talking() && b.mute->Muted());
    }
    // Written once: that the one somebody had muted is to be muted again.
    CHECK(b.writes == writes + 1 && (b.kept == MicHold{Stage::Muted, {L"headset"}, {L"calls"}}));
    // Muted by hand while the key is held; letting go of it then changes nothing.
    b.mute->Talk(true);
    CHECK(b.Set(true) == MicOutcome::Done && b.mute->Muted() && !b.mute->Talking());
    b.mute->Talk(false);
    CHECK(b.mute->Muted() && (b.kept == MicHold{Stage::Muted, {L"headset"}, {L"calls"}}));
    // One plugged in while the key is held is muted with the others.
    b.mute->Talk(true);
    b.mics->Add(L"usb");
    CHECK(b.Until([&] { return b.mute->Mics().size() == 4; }));
    CHECK(!b.mics->Muted(L"usb"));
    b.mute->Talk(false);
    CHECK(b.mics->Muted(L"usb") && (b.kept == MicHold{Stage::Muted, {L"headset", L"usb"}, {L"calls"}}));
    // The end of it, with the key held: everything as it was at the beginning.
    b.mute->Talk(true);
    b.mute->GiveBack();
    CHECK(!b.mics->Muted(L"headset") && !b.mics->Muted(L"usb") && b.mics->Muted(L"calls") && b.mics->Muted(L"webcam"));
    CHECK(b.kept.Nothing() && !b.mute->Talking());
    // Without a mute there is nothing to talk through.
    bool told = false;
    const auto watch = b.mute->Watch([&] { told = true; });
    CHECK(HandleUntil([&] { return told; }));
    b.mute->Talk(true);
    CHECK(!b.mute->Talking() && b.mics->Muted(L"calls"));
}

TEST(MicMuteTalkEndsWithTheKeyEvenIfNothingCanBeKept) {
    Bench b;
    b.mics->Add(L"headset", true);
    b.mics->Add(L"calls", true, true);  // the user had muted it
    b.Start();
    CHECK(b.Set(true) == MicOutcome::Done);
    b.mute->Talk(true);
    b.mics->Add(L"usb");
    CHECK(b.Until([&] { return b.mute->Mics().size() == 3; }));
    b.full = true;
    b.mute->Talk(false);
    // The new one is open, as it was not muted from here; those that the key had opened are not.
    CHECK(!b.mute->Talking() && b.mics->Muted(L"headset") && b.mics->Muted(L"calls") && !b.mics->Muted(L"usb"));
    CHECK((b.kept == MicHold{Stage::Muted, {L"headset"}, {L"calls"}}));
    b.full = false;
    b.mute->GiveBack();
    CHECK(!b.mics->Muted(L"headset") && b.mics->Muted(L"calls"));
}

TEST(MicMuteKeepsWhatTheKeyOpensBeforeItIsOpen) {
    Bench b;
    b.mics->Add(L"headset", true);
    b.mics->Add(L"calls", true, true);  // the user had muted it
    b.Start();
    CHECK(b.Set(true) == MicOutcome::Done);
    b.full = true;
    b.mute->Talk(true);  // what was muted from here is in what is kept, the other one is not
    CHECK(!b.mics->Muted(L"headset") && b.mics->Muted(L"calls"));
    b.mute->Talk(false);
    CHECK(b.mics->Muted(L"headset"));
    b.full = false;
    int asked = 0;
    b.onKeep = [&] {
        ++asked;
        CHECK(b.mics->Muted(L"calls") && b.mics->Muted(L"headset"));
    };
    b.mute->Talk(true);
    CHECK(asked == 1 && !b.mics->Muted(L"calls") && !b.mics->Muted(L"headset"));
    b.onKeep = {};
    // Opened by hand as well, while it waits for the key: then that is how the user wants it.
    b.mute->Talk(false);
    b.mics->ByHand(L"calls", false);
    CHECK(b.Until([&] { return b.kept.stage == Stage::Broken; }) && b.kept.lent.empty());
    b.mute->GiveBack();
    CHECK(b.Until([&] { return b.kept.Nothing(); }) && !b.mics->Muted(L"calls") && !b.mics->Muted(L"headset"));
}

TEST(MicMuteAfterSoundHUDWasKilledWhileTheKeyWasHeld) {
    enum class Next { MutesAgain, MutesAgainAndCannotWrite, GivesBack, GivesBackAndCannotWrite, GivesBackLater };
    for (const Next next : {Next::MutesAgain, Next::MutesAgainAndCannotWrite, Next::GivesBack, Next::GivesBackAndCannotWrite, Next::GivesBackLater}) {
        Bench b;
        b.mics->Add(L"headset", true);
        b.mics->Add(L"calls", true, true);  // the user had muted it
        b.mics->Add(L"webcam", false, true);
        b.Start();
        CHECK(b.Set(true) == MicOutcome::Done);
        b.mute->Talk(true);
        b.mute.reset();
        CHECK(HandleUntil([&] { return b.Quiet(); }));
        // Open, and nobody there to say so. But this is written down:
        CHECK(!b.mics->Muted(L"headset") && !b.mics->Muted(L"calls") && (b.kept == MicHold{Stage::Muted, {L"headset"}, {L"calls"}}));

        if (next == Next::GivesBackLater) b.mics->Plug(L"calls", false);
        b.full = next == Next::MutesAgainAndCannotWrite || next == Next::GivesBackAndCannotWrite;
        b.Start();
        const auto watch = b.mute->Watch([] {});
        if (next == Next::MutesAgain || next == Next::MutesAgainAndCannotWrite) {
            // Nothing has to be written for that, so it does not matter whether that can be.
            CHECK(b.Set(true) == MicOutcome::Done && b.mute->Muted() && b.mics->Muted(L"headset") && b.mics->Muted(L"calls"));
            CHECK((b.kept == MicHold{Stage::Muted, {L"headset"}, {L"calls"}}));
            b.full = false;
            b.mute->GiveBack();
        } else {
            std::optional<MicOutcome> said;
            b.mute->GiveBack([&](MicOutcome o) { said = o; });
            CHECK(b.Until([&] { return said.has_value(); }) && said == MicOutcome::Done);
            CHECK(!AllMuted(b.mute->AsFound()));
        }
        if (next == Next::GivesBackLater) {
            CHECK((b.kept == MicHold{Stage::Open, {}, {L"calls"}}));
            b.mics->Plug(L"calls", true);
            CHECK(b.Until([&] { return b.mics->Muted(L"calls"); }));
        }
        CHECK(!b.mics->Muted(L"headset") && b.mics->Muted(L"calls") && b.mics->Muted(L"webcam"));  // as before it all
        CHECK(b.mute->Hold().Nothing() && (b.full || b.kept.Nothing()));
    }
}

TEST(MicMuteGoesOnAfterARestart) {
    Bench b;
    b.mics->Add(L"headset", true);
    b.mics->Add(L"webcam");
    b.Start();
    CHECK(b.Set(true) == MicOutcome::Done);
    // SoundHUD ends, or crashes: they stay muted. The next one goes on with the mute.
    b.mute.reset();
    CHECK(HandleUntil([&] { return b.Quiet(); }));
    CHECK(b.mics->Muted(L"headset") && b.mics->Muted(L"webcam"));
    b.Start();
    CHECK(b.Until([&] { return b.mute->Known(); }));
    CHECK(b.mute->Muted() && b.mute->Hold().stage == Stage::Muted);
    b.mics->Add(L"usb");
    CHECK(b.Until([&] { return b.mics->Muted(L"usb"); }));
    CHECK(b.Set(false) == MicOutcome::Done && !b.mics->Muted(L"usb") && !b.mics->Muted(L"webcam"));

    // This time somebody opens one in between. Nothing is muted behind their back, whatever else is there now.
    CHECK(b.Set(true) == MicOutcome::Done);
    b.mute.reset();
    b.mics->ByHand(L"headset", false);
    b.mics->Add(L"new");
    b.Start();
    CHECK(b.Until([&] { return b.kept.stage == Stage::Broken; }));
    CHECK(!b.mics->Muted(L"headset") && !b.mics->Muted(L"new") && b.mics->Muted(L"webcam"));
    b.mute->GiveBack();
    CHECK(b.Until([&] { return b.kept.Nothing(); }));
    CHECK(!b.mics->Muted(L"webcam") && !b.mics->Muted(L"usb"));
}

namespace {

using Names = std::map<std::wstring, std::wstring>;
constexpr wchar_t kX[] = L"WH-1000XM5", kDesk[] = L"Realtek(R) Audio";

MicHold Found(const Names& there, const MicHold& hold) { return Recognise(there, hold); }

// SoundHUD ends, or is killed: what is kept is the same. `meanwhile` happens, and the next one has had its first look, perhaps
// with the order to give everything back.
template <typename F>
void StartAgain(Bench& b, F meanwhile, bool giveBack = false) {
    b.mute.reset();
    CHECK(HandleUntil([&] { return b.Quiet(); }));
    meanwhile();
    b.Start();
    if (giveBack) b.mute->GiveBack();
    const auto watch = b.mute->Watch([] {});
    CHECK(b.Until([&] { return b.mute->Known(); }));
}

}  // namespace

// Which devices are taken for others that have gone.
TEST(MicMuteRecognises) {
    // In whichever list the old one is. It stays there, and stands for no other one after that.
    for (const auto list : {&MicHold::muted, &MicHold::lent, &MicHold::byHand, &MicHold::borrowed}) {
        MicHold hold{.stage = Stage::Muted, .known = {{L"1", kX}, {L"2", kDesk}}};
        hold.*list = {L"1"};
        MicHold then = hold;
        then.*list = {L"1", L"1'"};
        then.known[L"1"].clear();
        CHECK(Found({{L"1'", kX}, {L"2", kDesk}}, hold) == then);
        then.known[L"1'"] = kX;
        CHECK(Found({{L"1''", kDesk}}, then) == then && Found({{L"2", kDesk}, {L"1", kX}}, then) == then);
    }
    const MicHold both{.stage = Stage::Muted, .muted = {L"1", L"2"}, .known = {{L"1", kX}, {L"2", kDesk}}};
    CHECK((Found({{L"1'", kX}, {L"2'", kDesk}}, both).muted == Ids{L"1", L"2", L"2'", L"1'"}));

    // Two that are called the same are there, and one of them is a stranger.
    const MicHold one{.stage = Stage::Muted, .muted = {L"1"}, .known = {{L"1", kX}}};
    CHECK(Found({{L"1'", kX}, {L"2'", kX}}, one) == one);
    // Two of a kind that SoundHUD has muted both, so it does not matter which is which, nor whether both are there.
    const MicHold twins{.stage = Stage::Muted, .muted = {L"1", L"2"}, .known = {{L"1", kX}, {L"2", kX}}};
    CHECK(Found({{L"1'", kX}, {L"2'", kX}}, twins).muted.size() == 4 && Found({{L"1'", kX}}, twins).muted.size() == 3);

    // Of these, somebody else has muted one. Whichever is there, under that id or yet another one: it is left alone.
    const MicHold theirs{.stage = Stage::Muted, .muted = {L"1"}, .known = {{L"1", kX}, {L"2", kX}}};
    for (const Names& there : {Names{{L"2", kX}}, Names{{L"2'", kX}}, Names{{L"1'", kX}, {L"2'", kX}}}) CHECK(Found(there, theirs) == theirs);
    CHECK((Found({{L"1'", kX}, {L"2", kX}}, theirs).muted == Ids{L"1", L"1'"}));  // that one is there, so this is the other
    // One of them is open only because the key was held, or because of a scene: in the end, what may be that one is muted.
    for (const auto list : {&MicHold::lent, &MicHold::borrowed}) {
        MicHold hold = theirs;
        hold.*list = {L"2"};
        const MicHold then = Found({{L"1'", kX}, {L"2'", kX}}, hold);
        CHECK(then.muted == Ids{L"1"} && (then.*list == Ids{L"2", L"1'", L"2'"}));
    }

    // With the mute over, SoundHUD did not look out for devices that come: this may be one that was muted since.
    MicHold over = one;
    over.stage = Stage::Broken;
    CHECK(Found({{L"1'", kX}}, over) == over);
    over.stage = Stage::Open;
    CHECK(Found({{L"1'", kX}}, over).muted.size() == 2);  // it did wait for this one
    // Kept by a SoundHUD that knew no names.
    const MicHold old{.stage = Stage::Muted, .muted = {L"1"}};
    CHECK(Found({{L"1'", kX}}, old) == old && Found({{L"1'", L""}}, one) == one);
}

TEST(MicMuteOpensWhatHasAnotherIdAfterARestart) {
    enum class Kind { ForNow, ByHand, KilledWithTheKeyHeld };
    for (const Kind kind : {Kind::ForNow, Kind::ByHand, Kind::KilledWithTheKeyHeld}) {
        Bench b;
        b.mics->Add(L"headset", true, kind == Kind::KilledWithTheKeyHeld, kX);  // then it was the user who had muted it
        b.mics->Add(L"desk", false, false, kDesk);
        b.mics->Add(L"line", false, true, L"USB Audio");
        b.Start();
        CHECK(b.Set(true) == MicOutcome::Done);
        if (kind == Kind::ByHand) b.mute->Own(true);
        const auto watch = b.mute->Watch([] {});
        if (kind == Kind::KilledWithTheKeyHeld) b.mute->Talk(true);
        const bool killed = kind == Kind::KilledWithTheKeyHeld;
        StartAgain(b, [&] {
            for (const wchar_t* id : {L"headset", L"desk", L"line"}) b.mics->Renumber(id, id + std::wstring(L"'"));
        }, killed);
        if (!killed) {
            CHECK(b.mute->Muted() && b.kept.stage == Stage::Muted);
            b.mute->GiveBack();
        }
        CHECK(b.Until([&] { return b.kept.stage == Stage::Open; }));
        if (kind == Kind::ByHand) {
            CHECK(b.mics->Muted(L"headset'") && b.mics->Muted(L"desk'"));
            CHECK(b.Set(false) == MicOutcome::Done);
        }
        CHECK(b.mics->Muted(L"headset'") == killed && !b.mics->Muted(L"desk'") && b.mics->Muted(L"line'"));

        // They get their old ids back, and then it is over. What is muted meanwhile is the user's.
        if (kind == Kind::ForNow) b.mics->ByHand(L"desk'", true);
        CHECK(b.Until([&] { return b.kept.Nothing() == (kind == Kind::ForNow); }));
        StartAgain(b, [&] { b.mics->Renumber(L"headset'", L"headset"); });
        CHECK(b.Until([&] { return b.mics->Muted(L"headset") == killed; }));
        StartAgain(b, [&] { b.mics->Renumber(L"desk'", L"desk''"); });
        CHECK(b.mics->Muted(L"desk''") == (kind == Kind::ForNow));
        StartAgain(b, [&] { b.mics->Renumber(L"desk''", L"desk"); });
        CHECK(b.Until([&] { return b.kept.Nothing() && b.kept.known.empty(); }) && b.mics->Muted(L"desk") == (kind == Kind::ForNow));
    }
}

// The one thing that must not happen: that SoundHUD opens a microphone which somebody else has muted.
TEST(MicMuteNeverTakesOneForItsOwnThatSomebodyElseHasMuted) {
    enum class Case { TheOtherIsThereAlone, AndHasAnotherIdToo, CameWhileSoundHUDRan, CannotBeKept };
    for (const Case which : {Case::TheOtherIsThereAlone, Case::AndHasAnotherIdToo, Case::CameWhileSoundHUDRan, Case::CannotBeKept}) {
        Bench b;
        b.mics->Add(L"desk", true, false, kDesk);
        b.mics->Add(L"headset", false, false, kX);
        const bool later = which == Case::CameWhileSoundHUDRan;
        if (!later && which != Case::CannotBeKept) b.mics->Add(L"other", false, true, kX);
        b.Start();
        CHECK(b.Set(true) == MicOutcome::Done);
        if (later) {
            b.mics->Plug(L"headset", false);
            CHECK(b.Until([&] { return b.mute->Mics().size() == 1; }));
            b.mics->Add(L"other", false, true, kX);
            CHECK(b.Until([&] { return b.mute->Mics().size() == 2; }));
        }
        StartAgain(b, [&] {
            if (which == Case::CannotBeKept) {
                // It may be found, but could be muted by the user once it is open, with nobody to know of that at the next start.
                b.mics->Renumber(L"headset", L"other");
                b.full = true;
            } else {
                b.mics->Plug(L"headset", false);
            }
            if (which == Case::AndHasAnotherIdToo) b.mics->Renumber(L"other", L"another");
        });
        b.mute->GiveBack();
        CHECK(b.Until([&] { return !b.mics->Muted(L"desk"); }));
        CHECK(b.mics->Muted(which == Case::AndHasAnotherIdToo ? L"another" : L"other"));
        // The one it has muted is opened when it comes back.
        if (which != Case::CannotBeKept) {
            b.mics->Plug(L"headset", true);
            CHECK(b.Until([&] { return !b.mics->Muted(L"headset"); }) && b.Until([&] { return b.kept.Nothing(); }));
            CHECK(b.mics->Muted(which == Case::AndHasAnotherIdToo ? L"another" : L"other"));
        }
        b.full = false;
    }
}

// Killed after it was written down and before the last one was muted: nobody can tell that from one that somebody has opened.
TEST(MicMuteKilledWhileItMutesAndWithOtherIdsThen) {
    Bench b;
    b.mics->Add(L"headset", true, false, kX);
    b.mics->Add(L"desk", false, false, kDesk);
    b.Start();
    CHECK(b.Set(true) == MicOutcome::Done);
    StartAgain(b, [&] {
        (*b.mics)[L"desk"].muted = false;
        b.mics->Renumber(L"headset", L"headset'");
        b.mics->Renumber(L"desk", L"desk'");
    });
    CHECK(b.kept.stage == Stage::Broken && b.mics->Muted(L"headset'") && !b.mics->Muted(L"desk'"));
    b.mute->GiveBack();
    CHECK(b.Until([&] { return !b.mics->Muted(L"headset'"); }) && !b.mics->Muted(L"desk'"));
}

TEST(MicMuteDoesNothingItCannotKeep) {
    Bench b;
    b.mics->Add(L"headset", true);
    b.Start();
    b.full = true;
    CHECK(b.Set(true) == MicOutcome::NotKept);
    CHECK(!b.mics->Muted(L"headset") && b.mute->Hold().Nothing());
    b.full = false;
    CHECK(b.Set(true) == MicOutcome::Done);
    // Opening needs no room on the disk.
    b.full = true;
    CHECK(b.Set(false) == MicOutcome::Done);
    CHECK(!b.mics->Muted(L"headset") && b.mute->Hold().Nothing());
}

TEST(MicMuteWithoutAMicrophone) {
    Bench b;
    b.Start();
    CHECK(b.Set(false) == MicOutcome::NoMicrophone);
    CHECK(b.Set(true) == MicOutcome::NoMicrophone);
    b.mics->Add(L"headset", true);
    CHECK(b.Until([&] { return b.mics->Muted(L"headset"); }));
}

TEST(MicMuteMayBeDestroyedByWhatItCalls) {
    Bench b;
    b.mics->Add(L"headset", true);
    b.Start();
    bool done = false;
    b.mute->Set(true, [&](MicOutcome) {
        b.mute.reset();
        done = true;
    });
    b.mute->Set(false, [&](MicOutcome) { CHECK(false); });
    CHECK(HandleUntil([&] { return done; }));
    CHECK(HandleUntil([&] { return b.Quiet(); }));
    CHECK(b.mics->Muted(L"headset"));
    b.Start();
    auto watch = std::make_shared<std::shared_ptr<void>>();
    *watch = b.mute->Watch([&b, watch] {
        b.mute.reset();
        watch->reset();
    });
    CHECK(HandleUntil([&] { return !b.mute; }));
}

// ---------------------------------------------------------------- one device

TEST(InputVolumeNeverOpensAMutedMicrophone) {
    const Microsoft::WRL::ComPtr<FakeVolume> device = Microsoft::WRL::Make<FakeVolume>();
    device->muted = true;
    InputVolume volume([device] { return VolumeEndpoint{device, L"Fake"}; });
    CHECK(volume.Acquire() && volume.Percent() == 50 && volume.Muted());
    CHECK(volume.Step(5) && volume.Set(80) && volume.Percent() == 80);
    CHECK(volume.Muted());
    CHECK(volume.SetMuted(false) && !volume.Muted());
    CHECK(volume.Adjustable());
    device->fixed = true;
    CHECK(!volume.Adjustable());
}

TEST(DevicesForRecordingHaveNamesAndFormsOfTheirOwn) {
    const InputDevice headset{L"1", L"Microphone", L"2- WH-1000XM5", DeviceForm::Headset};
    const InputDevice camera{L"2", L"Microphone", L"HD Webcam", DeviceForm::Microphone};
    const InputList all = {headset, camera};
    CHECK(InputName(headset, all) == L"WH-1000XM5" && LabelInput(camera, all).kind == L"Microphone");
    // Not the picture of a loudspeaker.
    for (const DeviceForm f : {DeviceForm::Microphone, DeviceForm::LineIn, DeviceForm::OtherInput}) CHECK(Glyph(f) != Glyph(DeviceForm::Speakers));
}
