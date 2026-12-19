// The microphone for everybody who shows or changes it: muted by hand, muted until a key is held, and given back, with
// devices, keys and time made up here.
#include "features/microphone.h"

#include <optional>

#include "check.h"
#include "core/tr.h"
#include "fake_keyboard.h"
#include "fake_sessions.h"
#include "microphone_at.h"
#include "posted.h"

using namespace soundhud;
using namespace soundhud::audio;
using State = Microphone::State;
using Tone = ui::Notice::Tone;

namespace {

constexpr uint32_t kKey = VK_RCONTROL;

struct Bench {
    const UiThread ui;
    Store settings, state;
    FakeNotices notices;
    FakeShell shell;
    FakeKeyboard keyboard;
    Services services{.settings = settings, .state = state, .notices = notices, .shell = shell, .keys = keyboard.keys};
    MicrophoneAt at{services, state};
    std::shared_ptr<void> watch;
    int told = 0;

    ~Bench() {
        watch.reset();
        at.Exit();
        // Nothing stays registered with Windows.
        CHECK(LookUntil([&] { return at.mics->Registered() == 0; }));
        settings.Finish();
    }
    // SoundHUD runs, and somebody looks.
    void Start(uint32_t key = 0) {
        at.Start(key);
        Look();
    }
    void Look() {
        watch = at.microphone->Watch([this] { ++told; });
        CHECK(HandleUntil([&] { return at.Now() != State::Unknown; }));
    }
    bool Heard(const wchar_t* id = L"headset") { return at.Heard(id); }
    const ui::Notice Last() const { return notices.shown.empty() ? ui::Notice{} : notices.shown.back(); }
    bool Said(const wchar_t* text, Tone tone) const { return Last().text == text && Last().title == L"麦克风" && Last().tone == tone; }
    // A moment in which nothing is to happen.
    void Wait(double seconds) {
        HandlePosted();
        at.clock->Pass(seconds);
        HandlePosted();
    }
};

}  // namespace

TEST(MicrophoneIsMutedAndOpenedByHand) {
    Bench b;
    b.Start();
    CHECK(b.at.Now() == State::Open && b.Heard());
    b.at.microphone->Toggle(nullptr);
    CHECK(b.at.Now() == State::Muted && !b.Heard() && b.Said(L"已静音", Tone::Off));
    // It is in the file, and by whom.
    CHECK(b.at.File().find("\"stage\": \"muted\"") != std::string::npos && b.at.File().find("headset") != std::string::npos);
    CHECK(b.at.File().find("pushToTalk") == std::string::npos);
    b.at.microphone->Toggle(nullptr);
    CHECK(b.at.Now() == State::Open && b.Heard() && b.Said(L"已取消静音", Tone::Plain));
    CHECK(b.at.File().find("stage") == std::string::npos && b.at.File().find("headset") == std::string::npos);
    CHECK(b.told == 3 && b.notices.shown.size() == 2);
}

TEST(MicrophoneStaysMutedWhenSoundHUDExitsAndIsThereAtTheNextStart) {
    Bench b;
    b.Start();
    b.at.microphone->SetMuted(true);
    b.watch.reset();
    b.at.Exit();
    CHECK(!b.Heard());
    b.Start();
    CHECK(b.at.Now() == State::Muted && !b.Heard() && b.notices.shown.empty());
    b.at.microphone->SetMuted(false);
    CHECK(b.Heard());
}

TEST(MicrophoneMutesWithoutAnybodyLooking) {
    Bench b;
    b.at.Start();
    CHECK(b.at.mics->Registered() == 0 && b.at.Now() == State::Unknown);
    b.at.microphone->Toggle(nullptr);
    CHECK(HandleUntil([&] { return !b.notices.shown.empty(); }) && !b.Heard() && b.Said(L"已静音", Tone::Off));
    // Now it has to be known should somebody open it.
    b.at.mics->ByHand(L"headset", false);
    CHECK(HandleUntil([&] { return b.notices.shown.size() == 2; }) && b.Said(L"已取消静音", Tone::Plain) && b.Heard());
    CHECK(LookUntil([&] { return b.at.mics->Registered() == 0; }));
}

TEST(MicrophoneThatIsNotThereIsSaid) {
    Bench b;
    b.at.mics->Plug(L"headset", false);
    b.Start();
    CHECK(b.at.Now() == State::None);
    b.at.microphone->Toggle(nullptr);
    CHECK(b.Last().title == L"无麦克风" && b.Last().tone == Tone::Quiet && b.notices.shown.size() == 1);
    b.at.mics->Plug(L"headset", true);
    CHECK(b.at.Until(State::Open) && b.Heard());
}

TEST(MicrophoneIsNotMutedWhenThatCannotBeWrittenDown) {
    Bench b;
    b.Start();
    b.state.Save();
    {
        std::ofstream(b.at.Path(), std::ios::app) << " ";
        const HANDLE locked = CreateFileW(b.at.Path().c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        CHECK(locked != INVALID_HANDLE_VALUE);
        b.at.microphone->Toggle(nullptr);
        CHECK(b.at.Now() == State::Open && b.Heard() && b.Said(L"静音失败", Tone::Quiet));
        CloseHandle(locked);
    }
    b.at.microphone->Toggle(nullptr);
    CHECK(b.at.Now() == State::Muted && !b.Heard());
}

TEST(MicrophoneSector) {
    Bench b;
    b.at.Start();
    int asked = 0;
    b.services.sectorsChanged = [&] { ++asked; };
    SectorAction& sector = b.at.Sector();
    CHECK(sector.Describe(nullptr).label == L"静音麦克风");
    CHECK(HandleUntil([&] { return asked > 0; }) && !sector.Describe(nullptr).on);
    sector.Run(nullptr);
    CHECK(!b.Heard() && b.Said(L"已静音", Tone::Off));
    const wheel::Item muted = sector.Describe(nullptr);
    CHECK(muted.on && muted.label == L"取消静音");
    sector.Dismiss();
    sector.Run(nullptr);
    CHECK(b.Heard());
    {
        const SpeakingIn english(Language::English);
        CHECK(sector.Describe(nullptr).label == L"Mute mic");
    }
    sector.Dismiss();
}

// ---------------------------------------------------------------- push to talk

TEST(PushToTalkOpensWhileTheKeyIsHeldAndALittleLonger) {
    Bench b;
    b.Start(kKey);
    CHECK(b.at.Until(State::Waiting) && !b.Heard());
    CHECK(b.at.File().find("\"pushToTalk\": true") != std::string::npos);
    b.keyboard.Press(kKey);
    CHECK(b.at.Now() == State::Talking && b.Heard());
    b.keyboard.Release(kKey);
    CHECK(b.at.Now() == State::Talking && b.Heard());
    b.Wait(0.19);
    CHECK(b.Heard());
    b.Wait(0.02);
    CHECK(b.at.Now() == State::Waiting && !b.Heard());
    // Pressed again before the end: nothing is cut off.
    b.keyboard.Press(kKey);
    b.keyboard.Release(kKey);
    b.Wait(0.1);
    b.keyboard.Press(kKey);
    b.Wait(1);
    CHECK(b.Heard());
    b.keyboard.Release(kKey);
    b.Wait(0.21);
    CHECK(!b.Heard() && b.notices.shown.empty());
}

TEST(PushToTalkGivesBackWhatItMuted) {
    Bench b;
    b.at.mics->Add(L"desk", false, true);  // muted by somebody before
    b.Start(kKey);
    CHECK(b.at.Until(State::Waiting) && !b.Heard());
    b.watch.reset();
    b.at.Exit();
    CHECK(b.Heard() && !b.Heard(L"desk") && b.at.File().find("headset") == std::string::npos);
}

TEST(PushToTalkWithTheKeyHeldWhenSoundHUDEnds) {
    for (const bool mutedBefore : {false, true}) {
        Bench b;
        (*b.at.mics)[L"headset"].muted = mutedBefore;
        b.Start(kKey);
        CHECK(b.at.Until(State::Waiting));
        b.keyboard.Press(kKey);
        CHECK(b.Heard());
        b.watch.reset();
        b.at.Exit();
        CHECK(b.Heard() == !mutedBefore);  // as it was
        b.keyboard.Release(kKey);
        b.Wait(1);
        CHECK(b.Heard() == !mutedBefore);
    }
}

// SoundHUD is killed, held or not, and starts again: with the same key, with another, or with none, because push to talk has
// been switched off in settings.json meanwhile or what is written there is no key.
TEST(PushToTalkAfterSoundHUDWasKilled) {
    enum class Next { SameKey, OtherKey, Off, NoKey };
    for (const bool mutedBefore : {false, true})
        for (const bool held : {false, true})
            for (const Next next : {Next::SameKey, Next::OtherKey, Next::Off, Next::NoKey}) {
                Bench b;
                (*b.at.mics)[L"headset"].muted = mutedBefore;
                b.Start(kKey);
                CHECK(b.at.Until(State::Waiting));
                if (held) b.keyboard.Press(kKey);
                b.watch.reset();
                b.at.Crash();
                // In between it is as it was at that moment, and nobody says so. What is owed is written down.
                CHECK(b.Heard() == held && b.at.File().find("pushToTalk") != std::string::npos);
                CHECK((b.at.File().find("devices") != std::string::npos) == !mutedBefore);
                CHECK((b.at.File().find("muteAgain") != std::string::npos) == (mutedBefore && held));
                if (held) b.keyboard.Release(kKey);
                b.notices.shown.clear();

                if (next == Next::OtherKey) WriteTalkKey(b.settings, 'V');
                if (next == Next::Off) WriteTalkKey(b.settings, 0);
                if (next == Next::NoKey) b.settings.Section(L"mic").Set(L"pushToTalk", L"volumeup");
                b.Start();
                if (next == Next::SameKey || next == Next::OtherKey) {
                    const uint32_t key = next == Next::SameKey ? kKey : 'V';
                    CHECK(b.at.Until(State::Waiting) && !b.Heard() && b.notices.shown.empty());
                    b.keyboard.Press(key);
                    CHECK(b.Heard());
                    b.keyboard.Release(key);
                    b.Wait(0.21);
                    CHECK(!b.Heard());
                    b.watch.reset();
                    b.at.Exit();
                } else {
                    CHECK(b.at.Until(mutedBefore ? State::Muted : State::Open));
                    HandlePosted();
                    std::erase_if(b.notices.shown, [](const ui::Notice& n) { return n.title != L"麦克风"; });  // what is no key is said as well
                    if (held == mutedBefore) CHECK(b.notices.shown.size() == 1 && (mutedBefore ? b.Said(L"已静音", Tone::Off) : b.Said(L"已取消静音", Tone::Plain)));
                    else CHECK(b.notices.shown.empty());
                }
                // As it was before push to talk, with nothing left to do.
                CHECK(b.Heard() == !mutedBefore && b.at.File().find("headset") == std::string::npos);
            }
}

// The first start after the kill mutes it without writing anything, so it does so with a full disk too.
TEST(PushToTalkMutesAgainAfterAKillWhenNothingCanBeWritten) {
    Bench b;
    b.Start(kKey);
    CHECK(b.at.Until(State::Waiting));
    b.keyboard.Press(kKey);
    b.watch.reset();
    b.at.Crash();
    b.keyboard.Release(kKey);
    CHECK(b.Heard());
    const HANDLE locked = CreateFileW(b.at.Path().c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(locked != INVALID_HANDLE_VALUE);
    b.Start();
    CHECK(b.at.Until(State::Waiting) && !b.Heard() && b.notices.shown.empty());
    CloseHandle(locked);
}

// The device is unplugged while the key is held, SoundHUD is killed, and the device comes back later.
TEST(PushToTalkAfterAKillWithTheDeviceGone) {
    for (const bool keyStays : {false, true}) {
        Bench b;
        b.at.mics->Add(L"desk", false, true);
        b.Start(kKey);
        CHECK(b.at.Until(State::Waiting));
        b.keyboard.Press(kKey);
        b.watch.reset();
        b.at.Crash();
        b.keyboard.Release(kKey);
        b.at.mics->Plug(L"headset", false);
        if (!keyStays) WriteTalkKey(b.settings, 0);
        b.Start();
        b.at.mics->Plug(L"headset", true);
        if (keyStays) CHECK(b.at.Until(State::Waiting) && LookUntil([&] { return !b.Heard(); }));
        else CHECK(LookUntil([&] { return b.at.microphone->Now() == State::Open && b.at.File().find("headset") == std::string::npos; }) && b.Heard());
        CHECK(!b.Heard(L"desk"));
    }
}

// The computer starts again, and Windows gives the devices other ids, under which they are as they were.
TEST(MicrophoneHasAnotherIdAfterARestart) {
    enum class Case { ByHand, ByHandWithoutNames, KeyHeld, KeyNotHeld };
    for (const Case which : {Case::ByHand, Case::ByHandWithoutNames, Case::KeyHeld, Case::KeyNotHeld}) {
        Bench b;
        const bool key = which == Case::KeyHeld || which == Case::KeyNotHeld;
        b.at.mics->Add(L"headset", true, key, L"WH-1000XM5");  // muted by the user, and opened by the key
        b.at.mics->Add(L"desk", false, false, L"Realtek(R) Audio");
        b.Start(key ? kKey : 0);
        if (key) CHECK(b.at.Until(State::Waiting));
        else b.at.microphone->SetMuted(true);
        if (which == Case::KeyHeld) b.keyboard.Press(kKey);
        CHECK(b.Heard(L"desk") == (which == Case::KeyHeld));
        b.watch.reset();
        b.at.Crash();
        if (which == Case::KeyHeld) b.keyboard.Release(kKey);
        CHECK(b.at.File().find("\"desk\": \"Realtek(R) Audio\"") != std::string::npos);
        // As it was kept before there were names.
        if (which == Case::ByHandWithoutNames)
            b.state.Section(L"microphone") = *json::Parse(R"({"stage":"muted","byHand":["desk","headset"],"mutedByHand":true})");
        b.at.mics->Renumber(L"headset", L"headset'");
        b.at.mics->Renumber(L"desk", L"desk'");
        if (key) WriteTalkKey(b.settings, 0);
        b.Start();
        if (!key) {
            CHECK(b.at.Now() == State::Muted);
            b.at.microphone->SetMuted(false);
        }
        // Opening it by hand opens the default one in any case. Without names, the other one is somebody else's.
        CHECK(LookUntil([&] { return b.Heard(L"headset'") == !key && b.Heard(L"desk'") == (which != Case::ByHandWithoutNames); }));
    }
}

// One that the user had muted is opened by the key only after it has been written down that it has to be muted again.
TEST(PushToTalkDoesNotOpenWhatItCouldNotMuteAgain) {
    Bench b;
    (*b.at.mics)[L"headset"].muted = true;
    b.Start(kKey);
    CHECK(b.at.Until(State::Waiting));
    b.state.Section(L"x").Set(L"y", 1);
    b.state.Save();
    const HANDLE locked = CreateFileW(b.at.Path().c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(locked != INVALID_HANDLE_VALUE);
    b.keyboard.Press(kKey);
    CHECK(!b.Heard() && b.at.Now() == State::Waiting && b.Said(L"取消静音失败", Tone::Quiet));
    b.keyboard.Release(kKey);
    b.Wait(0.21);
    CloseHandle(locked);
    b.keyboard.Press(kKey);
    CHECK(b.Heard() && b.at.Now() == State::Talking);
    b.keyboard.Release(kKey);
    b.Wait(0.21);
    CHECK(!b.Heard());
}

TEST(PushToTalkIsSwitchedOnAndOff) {
    Bench b;
    b.Start();
    CHECK(b.Heard() && b.keyboard.requests == 0);
    b.at.microphone->SetTalkKey(kKey);
    CHECK(b.at.Now() == State::Waiting && !b.Heard());
    b.keyboard.Press(kKey);
    CHECK(b.Heard());
    // Off while the key is held: as it was before.
    b.at.microphone->SetTalkKey(0);
    CHECK(b.at.Now() == State::Open && b.Heard() && b.at.microphone->TalkKey() == 0);
    b.keyboard.Release(kKey);
    b.Wait(1);
    CHECK(b.Heard() && b.at.File().find("headset") == std::string::npos);
    b.keyboard.Press(kKey);
    b.keyboard.Release(kKey);
    CHECK(b.at.Now() == State::Open);
}

TEST(PushToTalkWithAnotherKeyWhileTheFirstIsHeld) {
    Bench b;
    b.Start(kKey);
    CHECK(b.at.Until(State::Waiting));
    b.keyboard.Press(kKey);
    CHECK(b.Heard());
    b.at.microphone->SetTalkKey('V');
    CHECK(b.at.Now() == State::Waiting && !b.Heard());
    b.keyboard.Release(kKey);
    b.Wait(1);
    CHECK(!b.Heard());
    b.keyboard.Press('V');
    CHECK(b.Heard());
    b.keyboard.Release('V');
    b.Wait(0.21);
    CHECK(!b.Heard());
}

TEST(PushToTalkRefusesTheVolumeKeys) {
    Bench b;
    b.Start();
    for (const uint32_t key : {VK_VOLUME_UP, VK_VOLUME_DOWN, VK_VOLUME_MUTE}) {
        CHECK(!PushToTalk::CanBe(key));
        b.at.microphone->SetTalkKey(key);
        CHECK(b.at.microphone->TalkKey() == 0 && b.at.Now() == State::Open);
    }
    // Nor from the file, where it is said.
    b.settings.Section(L"mic").Set(L"pushToTalk", L"volumeup");
    b.watch.reset();
    b.at.Exit();
    b.Start();
    HandlePosted();
    CHECK(b.at.Now() == State::Open && b.Heard() && b.Last().title.find(L"volumeup") != std::wstring::npos);
}

TEST(MutingByHandWinsOverTheKey) {
    Bench b;
    b.Start(kKey);
    CHECK(b.at.Until(State::Waiting));
    b.at.microphone->Toggle(nullptr);
    CHECK(b.at.Now() == State::Muted && b.Said(L"已静音", Tone::Off));
    b.keyboard.Press(kKey);
    CHECK(!b.Heard() && b.at.Now() == State::Muted && b.notices.shown.size() == 2 && b.Said(L"已静音", Tone::Off));  // once
    b.keyboard.Release(kKey);
    b.Wait(0.3);
    b.keyboard.Press(kKey);
    CHECK(!b.Heard() && b.notices.shown.size() == 2);
    // Taken back with the key held: that is what the key is for.
    b.at.microphone->Toggle(nullptr);
    CHECK(b.at.Now() == State::Talking && b.Heard() && b.Said(L"按住说话", Tone::Plain));
    // And by hand in the middle of it: at once.
    b.at.microphone->Toggle(nullptr);
    CHECK(b.at.Now() == State::Muted && !b.Heard());
    b.keyboard.Release(kKey);
    b.Wait(1);
    CHECK(!b.Heard());
    // Whose mute it is outlasts SoundHUD.
    b.watch.reset();
    b.at.Exit();
    CHECK(!b.Heard());
    b.Start();
    CHECK(b.at.Now() == State::Muted);
    b.keyboard.Press(kKey);
    CHECK(!b.Heard());
    b.keyboard.Release(kKey);
    // Without push to talk it is an ordinary mute.
    b.at.microphone->SetTalkKey(0);
    CHECK(b.at.Now() == State::Muted && !b.Heard());
    b.at.microphone->Toggle(nullptr);
    CHECK(b.at.Now() == State::Open && b.Heard());
}

TEST(PushToTalkOfAMicrophoneThatWasMutedByHand) {
    Bench b;
    b.Start();
    b.at.microphone->SetMuted(true);
    b.at.microphone->SetTalkKey(kKey);
    CHECK(b.at.Now() == State::Muted);  // it stays what it is until that is taken back
    b.keyboard.Press(kKey);
    CHECK(!b.Heard());
    b.keyboard.Release(kKey);
    b.Wait(0.3);
    b.at.microphone->SetMuted(false);
    CHECK(b.at.Now() == State::Waiting && !b.Heard());
    b.keyboard.Press(kKey);
    CHECK(b.Heard());
    b.keyboard.Release(kKey);
    b.Wait(0.3);
    b.at.microphone->SetTalkKey(0);
    CHECK(b.at.Now() == State::Open && b.Heard());  // as before it was muted at all
}

TEST(PushToTalkWhenSomebodyElseOpensTheMicrophone) {
    Bench b;
    b.Start(kKey);
    CHECK(b.at.Until(State::Waiting));
    b.at.mics->ByHand(L"headset", false);
    // Not fought over, but shown, and said.
    CHECK(b.at.Until(State::Open) && b.Heard() && b.Said(L"已取消静音", Tone::Plain));
    b.keyboard.Press(kKey);
    CHECK(b.Heard());
    b.keyboard.Release(kKey);
    b.Wait(0.21);
    CHECK(b.at.Now() == State::Waiting && !b.Heard());
    // And the button mutes it by hand.
    b.at.mics->ByHand(L"headset", false);
    CHECK(b.at.Until(State::Open));
    b.at.microphone->Toggle(nullptr);
    CHECK(b.at.Now() == State::Muted && !b.Heard());
}

TEST(PushToTalkWhenSomebodyElseMutesWhileTheKeyIsHeld) {
    Bench b;
    b.Start(kKey);
    CHECK(b.at.Until(State::Waiting));
    b.keyboard.Press(kKey);
    b.at.mics->ByHand(L"headset", true);
    CHECK(b.at.Until(State::Waiting) && !b.Heard());  // it is not opened against them
    b.Wait(1);
    CHECK(!b.Heard());
    b.keyboard.Release(kKey);
    b.Wait(0.3);
    b.keyboard.Press(kKey);
    CHECK(b.Heard());
}

TEST(PushToTalkWithAnotherDeviceWhileTheKeyIsHeld) {
    Bench b;
    b.at.mics->Add(L"desk");
    b.Start(kKey);
    CHECK(b.at.Until(State::Waiting) && !b.Heard() && !b.Heard(L"desk"));
    b.keyboard.Press(kKey);
    CHECK(b.Heard() && b.Heard(L"desk"));
    b.keyboard.Release(kKey);
    b.Wait(0.3);
    // One that was muted before is only opened while it is the default one.
    b.at.microphone->SetTalkKey(0);
    (*b.at.mics)[L"desk"].SetMute(TRUE, &kSomebodyElse);
    HandlePosted();
    b.at.microphone->SetTalkKey(kKey);
    b.keyboard.Press(kKey);
    CHECK(b.Heard() && !b.Heard(L"desk"));
    // The headset is unplugged while somebody speaks, and Windows goes on with the other.
    b.at.mics->all.at(L"desk").main = true;
    b.at.mics->Plug(L"headset", false);
    CHECK(LookUntil([&] { return b.Heard(L"desk"); }));
    CHECK(b.at.Now() == State::Talking);
    b.keyboard.Release(kKey);
    b.Wait(0.21);
    CHECK(!b.Heard(L"desk") && b.at.Now() == State::Waiting);
    // One that comes is muted as well, also the headset as it comes back.
    (*b.at.mics)[L"headset"].muted = false;
    b.at.mics->Plug(L"headset", true);
    CHECK(LookUntil([&] { return !b.Heard(); }));
    b.watch.reset();
    b.at.Exit();
    CHECK(b.Heard() && !b.Heard(L"desk"));
}

TEST(PushToTalkThatCannotBeWrittenDownIsSaidEachTime) {
    Bench b;
    b.Start();
    b.state.Section(L"x").Set(L"y", 1);
    b.state.Save();
    const HANDLE locked = CreateFileW(b.at.Path().c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    b.at.microphone->SetTalkKey(kKey);
    // It is open, it says so, and whoever lets go of the key and believes it muted hears that it is not.
    CHECK(b.at.Now() == State::Open && b.Heard() && b.Said(L"静音失败", Tone::Quiet) && b.notices.shown.size() == 1);
    b.keyboard.Press(kKey);
    b.keyboard.Release(kKey);
    b.Wait(0.3);
    CHECK(b.Heard() && b.at.Now() == State::Open && b.notices.shown.size() == 2);
    CloseHandle(locked);
    b.keyboard.Press(kKey);
    b.keyboard.Release(kKey);
    b.Wait(0.3);
    CHECK(!b.Heard() && b.at.Now() == State::Waiting && b.notices.shown.size() == 2);
}

TEST(PushToTalkWhereTheReleaseCannotBeSeen) {
    Bench b;
    b.Start(kKey);
    CHECK(b.at.Until(State::Waiting));
    b.keyboard.Press(kKey);
    b.keyboard.ReleaseUnseen(kKey);  // Windows is locked while it is held
    b.keyboard.Wait(150);
    b.Wait(0.21);
    CHECK(!b.Heard() && b.at.Now() == State::Waiting);
}

TEST(PushToTalkWithAKeyThatIsPressedBeforeTheDevicesAreKnown) {
    Bench b;
    b.at.Start(kKey);
    b.keyboard.Press(kKey);
    CHECK(b.at.Until(State::Talking) && b.Heard());
    b.keyboard.Release(kKey);
    b.Wait(0.21);
    CHECK(!b.Heard());
}

TEST(WithoutPushToTalkNothingIsAskedOfTheKeyboardOrOfWindows) {
    Bench b;
    b.at.Start();
    HandlePosted();
    CHECK(b.keyboard.requests == 0 && b.at.mics->Registered() == 0 && b.at.mics->finds == 0 && b.at.clock->Alarms() == 0);
    b.at.microphone->SetTalkKey(kKey);
    CHECK(b.at.Until(State::Waiting) && b.keyboard.requests == 1);
    b.at.microphone->SetTalkKey(0);
    CHECK(LookUntil([&] { return b.at.mics->Registered() == 0; }));
    CHECK(b.keyboard.requests == 2 && b.at.clock->Alarms() == 0 && b.Heard());
}

TEST(InputSectorGoesThroughTheRecordingDevices) {
    Bench b;
    const auto input = [](const wchar_t* id, const wchar_t* adapter) {
        return InputDevice{id, L"Microphone", adapter, DeviceForm::Microphone, 0};
    };
    b.at.inputs->Set({input(L"a", L"Realtek(R) Audio"), input(L"b", L"WH-1000XM5"), input(L"c", L"Webcam")}, L"a");
    b.settings.Section(L"input").At(L"skip").Append(L"c");
    b.at.Start();
    SectorAction& sector = *b.at.actions.Find(L"input");
    CHECK(sector.Describe(nullptr).label == L"输入设备" && sector.Describe(nullptr).glyph == kMicGlyph);
    sector.Run(nullptr);
    HandlePosted();
    CHECK(b.at.inputs->switchedTo == std::vector<std::wstring>{L"b"} && b.Last().title == L"WH-1000XM5");
    sector.Run(nullptr);  // not c
    HandlePosted();
    CHECK(b.at.inputs->switchedTo.back() == L"a");
    b.at.inputs->Set({}, L"");
    sector.Run(nullptr);
    HandlePosted();
    CHECK(b.Last().title == L"无麦克风" && b.Last().tone == Tone::Quiet);
}
