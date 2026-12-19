// Keys that features listen to: what the state machine in the keyboard hook makes of every order of presses and releases,
// and who hears of it.
#include <windows.h>

#include <functional>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "check.h"
#include "fake_keyboard.h"

using soundhud::Keys;
using wheel::Event;

namespace {

using Presses = std::vector<std::pair<uint32_t, bool>>;  // a key, and whether it is a repeat

// What a key that is held says, one letter for each call: D down, U up.
struct Held {
    std::string said;
    Keys::Listening listening;
    Held(FakeKeyboard& k, uint32_t key) {
        listening = k.keys.Hold(key, [this](bool down) { said += down ? 'D' : 'U'; });
    }
};

struct Taken {
    Presses presses;
    Keys::Listening listening;
    Taken(FakeKeyboard& k, std::vector<uint32_t> keys) {
        listening = k.keys.Take(std::move(keys), [this](uint32_t key, bool repeat) { presses.push_back({key, repeat}); });
    }
};

struct Picked {
    std::vector<uint32_t> keys;
    Keys::Listening listening;
    explicit Picked(FakeKeyboard& k) {
        listening = k.keys.Pick([this](uint32_t key) { keys.push_back(key); });
        k.Deliver();
    }
    bool Waiting() const { return keys.empty(); }
    bool Only(uint32_t key) const { return keys == std::vector<uint32_t>{key}; }
};

// Nothing is left that the hook would have to look after, and the system counts no key as down.
bool AtRest(const FakeKeyboard& k) { return !k.tracker.NeedsChecks() && k.Down().empty(); }

const std::vector<uint32_t> kVolumeKeys{VK_VOLUME_UP, VK_VOLUME_DOWN, VK_VOLUME_MUTE};

}  // namespace

// ---- a key that is held

TEST(AHeldKeySaysDownOnceAndUpAndStillTypes) {
    FakeKeyboard k;
    Held h(k, 'V');
    CHECK(k.Press('V') && h.said == "D");
    for (int i = 0; i < 5; ++i) CHECK(k.Press('V'));  // the program in front gets every repeat
    CHECK(h.said == "D");
    CHECK(k.Release('V') && h.said == "DU");
    CHECK(k.Tap('V') && h.said == "DUDU");
    CHECK(k.Tap('B') && h.said == "DUDU");
    CHECK(AtRest(k));
}

TEST(AModifierByItselfCanBeHeldAndItsOtherSideIsAnotherKey) {
    FakeKeyboard k;
    Held right(k, VK_RCONTROL), caps(k, VK_CAPITAL);
    CHECK(k.Tap(VK_LCONTROL) && right.said.empty());
    CHECK(k.Press(VK_RCONTROL) && right.said == "D");
    CHECK(k.Tap('C'));  // Ctrl+C is Ctrl+C
    CHECK(right.said == "D" && caps.said.empty());
    CHECK(k.Release(VK_RCONTROL) && right.said == "DU");
    CHECK(k.Tap(VK_CAPITAL) && caps.said == "DU" && right.said == "DU");
}

TEST(AKeyThatIsDownAlreadyCountsFromItsNextPress) {
    FakeKeyboard k;
    k.Press('V');
    Held h(k, 'V');
    k.Press('V');
    k.Press('V');
    CHECK(h.said.empty() && k.Wait(500) == 0);  // and nothing watches over it
    k.Release('V');
    CHECK(h.said.empty());
    k.Tap('V');
    CHECK(h.said == "DU");
}

TEST(AReleaseTheHookNeverSeesEndsTheHoldByItself) {
    FakeKeyboard k;
    Held h(k, VK_RCONTROL);
    k.Press(VK_RCONTROL);
    CHECK(k.Wait(2000) == 40 && h.said == "D");  // checked while it is held, and no longer
    k.ReleaseUnseen(VK_RCONTROL);
    k.Wait(50);
    CHECK(h.said == "DU" && AtRest(k) && k.Wait(1000) == 0);
    // The next press is one, however soon, and so is the release that follows.
    k.Tap(VK_RCONTROL);
    CHECK(h.said == "DUDU" && AtRest(k));
}

TEST(AReleaseLostRightAfterThePressIsFoundToo) {
    FakeKeyboard k;
    Held h(k, 'V');
    k.Press('V');
    k.ReleaseUnseen('V');
    // The system takes note of a press a moment after the hook has seen it, so the first look proves nothing.
    k.Wait(50);
    CHECK(h.said == "D");
    k.Wait(50);
    CHECK(h.said == "DU" && AtRest(k));
}

TEST(AKeyThatIsStillHeldAfterThePromptCountsAgain) {
    FakeKeyboard k;
    Held h(k, 'V');
    k.Press('V');
    k.Wait(200);
    k.ReleaseUnseen('V');  // another desktop has the keyboard: for the system everything is up
    k.Wait(100);
    CHECK(h.said == "DU");
    k.Press('V');  // back, and the finger never moved: it repeats
    CHECK(h.said == "DUD");
    k.Release('V');
    CHECK(h.said == "DUDU" && AtRest(k));
}

TEST(TwoFeaturesHoldTwoKeysAndOneKey) {
    FakeKeyboard k;
    Held a(k, 'V'), b(k, 'B');
    k.Press('V');
    k.Press('B');
    k.Release('V');
    CHECK(a.said == "DU" && b.said == "D");
    k.Release('B');
    CHECK(b.said == "DU" && AtRest(k));

    // The same key for both. Who comes while it is down waits for the next press, and who goes takes nothing along.
    const int before = k.requests;
    k.Press('V');
    {
        Held c(k, 'V');
        k.Release('V');
        CHECK(c.said.empty() && a.said == "DUDU");
        k.Press('V');
        CHECK(c.said == "D" && a.said == "DUDUD");
    }
    k.Release('V');
    CHECK(a.said == "DUDUDU" && k.requests == before);  // the hook was never troubled
}

TEST(WhoLetsGoOfAHoldIsNotCalledAgain) {
    FakeKeyboard k;
    Held h(k, 'V');
    k.Press('V');
    h.listening = nullptr;
    CHECK(h.said == "D" && !k.tracker.NeedsChecks());
    k.Release('V');
    k.Tap('V');
    CHECK(h.said == "D" && AtRest(k));
}

// A key is given up by one and held by another while the hook's news of it is on its way. The second must not hear of a
// press whose release belongs to the time before it.
TEST(NewsFromBeforeAHoldIsNotForIt) {
    FakeKeyboard k;
    auto first = std::make_unique<Held>(k, 'V');
    k.later = true;
    k.Press('V');
    first = nullptr;
    Held second(k, 'V');
    k.Deliver();
    CHECK(second.said.empty());
    k.Release('V');
    k.Deliver();
    CHECK(second.said.empty());
    k.Tap('V');
    k.Deliver();
    CHECK(second.said == "DU" && AtRest(k));

    // Two at once on the same key, with the press on its way: the second hears both halves of it.
    k.Press('V');
    Held third(k, 'V');
    k.Release('V');
    k.Deliver();
    CHECK(third.said == "DU" && second.said == "DUDU");
}

TEST(AHandlerMayEndWhateverItLikes) {
    FakeKeyboard k;
    std::string said;
    Keys::Listening a, b;
    a = k.keys.Hold('V', [&](bool down) {
        said += down ? 'A' : 'a';
        a = nullptr;  // itself
        b = nullptr;  // and the one that would be next
    });
    b = k.keys.Hold('V', [&](bool) { said += 'b'; });
    k.Tap('V');
    CHECK(said == "A" && AtRest(k));

    // From the handler of a pick, another pick, and a hold of the key that was picked while it is still down.
    std::vector<uint32_t> picked;
    Keys::Listening pick, again, hold;
    pick = k.keys.Pick([&](uint32_t key) {
        picked.push_back(key);
        hold = k.keys.Hold(key, [&](bool down) { said += down ? 'H' : 'h'; });
        again = k.keys.Pick([&](uint32_t next) { picked.push_back(next); });
        pick = nullptr;
    });
    said.clear();
    k.Press('G');
    k.Press('G');
    k.Release('G');
    CHECK(picked == std::vector<uint32_t>{'G'} && said.empty());
    k.Tap('H');
    CHECK((picked == std::vector<uint32_t>{'G', 'H'}));
    k.Tap('G');
    CHECK(said == "Hh" && AtRest(k));
}

TEST(WhatIsGivenBackMayOutliveTheKeyboard) {
    Keys::Listening hold, take, pick;
    {
        FakeKeyboard k;
        hold = k.keys.Hold('V', [](bool) {});
        take = k.keys.Take(kVolumeKeys, [](uint32_t, bool) {});
        pick = k.keys.Pick([](uint32_t) {});
        CHECK(hold && take && pick);
        CHECK(!k.keys.Hold(0, [](bool) {}));  // no key
    }
    hold = take = pick = nullptr;
    // Where there is no keyboard at all.
    CHECK(!soundhud::NoKeys().Hold('V', [](bool) {}) && !soundhud::NoKeys().Pick([](uint32_t) {}));
}

// ---- held, and something else as well

TEST(AModifierOfTheWheelsChordCanBeHeldAndBothWork) {
    FakeKeyboard k;
    Held h(k, VK_LSHIFT), other(k, VK_RCONTROL);
    k.Press(VK_LWIN);
    CHECK(k.Press(VK_LSHIFT) && h.said == "D");
    CHECK(!k.Press('Z') && k.others == std::vector<Event>{Event::Open});
    k.Wait(300);
    CHECK(h.said == "D" && k.tracker.IsOpen());
    // So does one that is no part of it, while the wheel is open.
    CHECK(k.Tap(VK_RCONTROL) && other.said == "DU" && k.tracker.IsOpen());
    // Letting go of it ends the wheel and the hold, in one event.
    CHECK(k.Release(VK_LSHIFT) && h.said == "DU");
    CHECK((k.others == std::vector<Event>{Event::Open, Event::Commit}));
    CHECK(!k.Release('Z'));
    k.Release(VK_LWIN);
    CHECK(AtRest(k));
}

TEST(TheLetterOfTheWheelsChordIsHeldOnlyByItself) {
    FakeKeyboard k;
    Held h(k, 'Z');
    CHECK(k.Press('Z') && h.said == "D");  // it types a z, and holds
    k.Press(VK_LWIN);
    k.Press(VK_LSHIFT);
    CHECK(k.Press('Z') && !k.tracker.IsOpen());  // a repeat opens nothing
    k.Release('Z');
    CHECK(h.said == "DU");
    CHECK(!k.Press('Z') && k.tracker.IsOpen() && h.said == "DU");  // this one is the wheel's
    CHECK(!k.Release('Z') && h.said == "DU");
    k.Release(VK_LSHIFT);
    k.Release(VK_LWIN);
    CHECK(AtRest(k));
}

TEST(AKeyThatSteersIsHeldOnlyWhenItDoesNotSteer) {
    FakeKeyboard k;
    Held h(k, 'J');
    k.Press('J');
    k.Press(VK_LWIN);
    k.Press(VK_LSHIFT);
    k.Press('Z');
    CHECK(k.tracker.IsOpen() && k.Press('J') && h.said == "D");  // down before the wheel came: still the program's, and held
    CHECK(k.Release('J') && h.said == "DU");
    CHECK(!k.Press('J') && k.others.back() == Event::Steer && h.said == "DU");
    k.Release('Z');
    CHECK(!k.Release('J') && h.said == "DU");
}

TEST(AHotkeysPressIsNoHold) {
    FakeKeyboard k({{wheel::kModWin | wheel::kModShift, 'X'}});
    Held h(k, 'X');
    k.Press(VK_LWIN);
    k.Press(VK_LSHIFT);
    CHECK(!k.Press('X') && k.others == std::vector<Event>{Event::Hotkey});
    CHECK(!k.Release('X') && h.said.empty());
    k.Release(VK_LSHIFT);
    k.Release(VK_LWIN);
    k.Tap('X');
    CHECK(h.said == "DU");
}

// Programs that give keys another meaning have hooks too. What they keep from everybody else is no press here either: the
// system never counts the key as down, and asked about it would say that it has been let go of, again with every repeat.
TEST(APressThatAnotherProgramKeepsIsNone) {
    FakeKeyboard k;
    Held h(k, VK_CAPITAL);
    for (int i = 0; i < 4; ++i) {
        k.PressKeptByAnother(VK_CAPITAL);
        k.Wait(100);
    }
    k.Release(VK_CAPITAL);
    CHECK(h.said.empty() && AtRest(k));
    k.Tap(VK_CAPITAL);
    CHECK(h.said == "DU");
}

// The 0 of the numeric keypad goes down as that, and comes up as Insert when Shift has been pressed in between. The system
// then says for good that Num 0 is down, so only the key itself can tell.
TEST(AKeyThatComesUpAsAnotherIsUp) {
    constexpr uint32_t kNum0 = 0x52, kInsert = 0x152;
    FakeKeyboard k;
    Held h(k, VK_NUMPAD0);
    k.Press(VK_NUMPAD0, kNum0);
    k.Press(VK_LSHIFT, 0x2A);
    CHECK(h.said == "D");
    k.Release(VK_INSERT, kNum0);
    CHECK(h.said == "DU" && !k.tracker.NeedsChecks());
    k.Release(VK_LSHIFT, 0x2A);

    // The other Insert is a key of its own.
    k.Press(VK_NUMPAD0, kNum0);
    k.Press(VK_INSERT, kInsert);
    k.Release(VK_INSERT, kInsert);
    CHECK(h.said == "DUD");
    k.Release(VK_NUMPAD0, kNum0);
    CHECK(h.said == "DUDU");

    // Another layout in the window that came to the front: the same key is another letter from one repeat to the next.
    Held v(k, 'V');
    k.Press('V', 0x2F);
    k.Press('K', 0x2F);
    CHECK(v.said == "D");
    k.Release('K', 0x2F);
    CHECK(v.said == "DU" && !k.tracker.NeedsChecks());
    // After that it is a K.
    Held other(k, 'K');
    k.Press('K', 0x2F);
    k.Release('K', 0x2F);
    CHECK(other.said == "DU" && v.said == "DU");
}

TEST(AltGrIsNotTheLeftCtrlThatWindowsAddsToIt) {
    constexpr uint32_t kMadeUp = 0x21D;
    FakeKeyboard k;
    Held ctrl(k, VK_LCONTROL), alt(k, VK_RMENU);
    k.Press(VK_LCONTROL, kMadeUp);
    k.Press(VK_RMENU, 0x138);
    CHECK(ctrl.said.empty() && alt.said == "D");
    k.Release(VK_LCONTROL, kMadeUp);
    k.Release(VK_RMENU, 0x138);
    CHECK(ctrl.said.empty() && alt.said == "DU");
    Picked p(k);
    k.Press(VK_LCONTROL, kMadeUp);
    CHECK(p.Waiting());
    k.Press(VK_RMENU, 0x138);
    CHECK(p.Only(VK_RMENU));
}

// ---- keys that are taken

TEST(TakenKeysReachNobodyElseAndSayEveryPressAndRepeat) {
    FakeKeyboard k;
    Taken t(k, kVolumeKeys);
    CHECK(!k.Press(VK_VOLUME_UP) && !k.Press(VK_VOLUME_UP) && !k.Press(VK_VOLUME_UP) && !k.Release(VK_VOLUME_UP));
    CHECK((t.presses == Presses{{VK_VOLUME_UP, false}, {VK_VOLUME_UP, true}, {VK_VOLUME_UP, true}}));
    t.presses.clear();
    CHECK(!k.Tap(VK_VOLUME_MUTE) && !k.Tap(VK_VOLUME_MUTE));
    CHECK((t.presses == Presses{{VK_VOLUME_MUTE, false}, {VK_VOLUME_MUTE, false}}));
    CHECK(k.Tap(VK_MEDIA_NEXT_TRACK) && t.presses.size() == 2);
    CHECK(AtRest(k) && k.Wait(1000) == 0);
    // Also with modifiers, and while the wheel is open.
    k.Press(VK_LWIN);
    k.Press(VK_LSHIFT);
    CHECK(!k.Tap(VK_VOLUME_DOWN) && t.presses.size() == 3);
    k.Press('Z');
    CHECK(k.tracker.IsOpen() && !k.Tap(VK_VOLUME_DOWN) && t.presses.size() == 4);
    CHECK(k.tracker.IsOpen());
}

TEST(WhatWasDownBeforeItWasTakenIsLetGoOfProperly) {
    FakeKeyboard k;
    CHECK(k.Press(VK_VOLUME_UP));
    Taken t(k, kVolumeKeys);
    CHECK(k.Press(VK_VOLUME_UP));    // Windows had the press, so it gets the repeats
    CHECK(k.Release(VK_VOLUME_UP));  // and the release
    CHECK(t.presses.empty() && k.Down().empty());
    CHECK(!k.Tap(VK_VOLUME_UP) && t.presses.size() == 1);
}

TEST(TakenKeysAreGivenBackAfterThePressThatIsGoingOn) {
    FakeKeyboard k;
    {
        Taken t(k, kVolumeKeys);
        k.Press(VK_VOLUME_UP);
    }
    CHECK(!k.Press(VK_VOLUME_UP) && !k.Release(VK_VOLUME_UP));  // not half a press for Windows
    CHECK(k.Tap(VK_VOLUME_UP) && k.Tap(VK_VOLUME_DOWN) && AtRest(k));

    // Taken again in the middle of it: the old press is nobody's, the next one counts.
    auto first = std::make_unique<Taken>(k, kVolumeKeys);
    k.Press(VK_VOLUME_UP);
    first = nullptr;
    Taken second(k, kVolumeKeys);
    CHECK(!k.Press(VK_VOLUME_UP) && !k.Release(VK_VOLUME_UP) && second.presses.empty());
    CHECK(!k.Tap(VK_VOLUME_UP) && (second.presses == Presses{{VK_VOLUME_UP, false}}));
}

TEST(ATakenKeyWhoseReleaseWasLostIsNotStuck) {
    FakeKeyboard k;
    Taken t(k, kVolumeKeys);
    k.Press(VK_VOLUME_MUTE);
    k.Wait(3000);  // let go of in a prompt
    k.Press(VK_VOLUME_MUTE);
    CHECK((t.presses == Presses{{VK_VOLUME_MUTE, false}, {VK_VOLUME_MUTE, false}}));  // a press, not a repeat
    // And when it is given back meanwhile, the next press is Windows'.
    t.listening = nullptr;
    k.Wait(3000);
    CHECK(k.Tap(VK_VOLUME_MUTE));
}

TEST(AKeyTakenTwiceIsTheLastOnes) {
    FakeKeyboard k;
    Taken first(k, kVolumeKeys);
    {
        Taken second(k, {VK_VOLUME_MUTE});
        k.Tap(VK_VOLUME_MUTE);
        k.Tap(VK_VOLUME_UP);
        CHECK(second.presses.size() == 1 && (first.presses == Presses{{VK_VOLUME_UP, false}}));
        k.Press(VK_VOLUME_MUTE);
    }
    k.Press(VK_VOLUME_MUTE);  // a repeat of what the other one had
    k.Release(VK_VOLUME_MUTE);
    CHECK(first.presses.size() == 1);
    CHECK(!k.Tap(VK_VOLUME_MUTE) && first.presses.size() == 2);
}

TEST(ATakenKeyIsNotHeld) {
    FakeKeyboard k;
    Held h(k, VK_VOLUME_MUTE);
    {
        Taken t(k, kVolumeKeys);
        CHECK(!k.Tap(VK_VOLUME_MUTE) && t.presses.size() == 1 && h.said.empty());
    }
    CHECK(k.Tap(VK_VOLUME_MUTE) && h.said == "DU");
    // Taken in the middle of being held: the hold ends with the release, as ever.
    k.Press(VK_VOLUME_MUTE);
    Taken t(k, kVolumeKeys);
    k.Press(VK_VOLUME_MUTE);
    CHECK(k.Release(VK_VOLUME_MUTE) && h.said == "DUDU" && t.presses.empty() && AtRest(k));
}

TEST(TheWheelAndTheHotkeysComeBeforeAKeyThatIsTaken) {
    FakeKeyboard k({{wheel::kModWin | wheel::kModShift, 'X'}});
    Taken t(k, {'Z', 'X', 'K', VK_LSHIFT});
    k.Press(VK_LWIN);
    CHECK(k.Press(VK_LSHIFT));  // a modifier is never taken
    CHECK(!k.Tap('X') && k.others == std::vector<Event>{Event::Hotkey});
    CHECK(!k.Press('Z') && k.tracker.IsOpen());
    CHECK(!k.Tap('K') && k.others.back() == Event::Steer);
    k.Release('Z');
    k.Release(VK_LSHIFT);
    k.Release(VK_LWIN);
    CHECK(t.presses.empty());
    CHECK(!k.Tap('Z') && !k.Tap('X') && !k.Tap('K') && t.presses.size() == 3);
}

// ---- "press a key"

TEST(ThePickedKeyDoesNothingElse) {
    FakeKeyboard k;
    Held h(k, 'V');
    Taken t(k, kVolumeKeys);
    for (const uint32_t key : std::vector<uint32_t>{'V', VK_RCONTROL, VK_CAPITAL, VK_LWIN, VK_VOLUME_UP, VK_F13}) {
        Picked p(k);
        CHECK(!k.Press(key) && p.Only(key));
        CHECK(!k.Press(key) && !k.Press(key) && !k.Release(key) && p.Only(key));
        CHECK(AtRest(k) && k.tracker.HeldMods() == 0);
    }
    CHECK(h.said.empty() && t.presses.empty() && k.others.empty());
    CHECK(k.Tap('V') && h.said == "DU");  // the next press is what it always was
}

TEST(EscMeansNoKeyAndClosesNothing) {
    FakeKeyboard k;
    k.tracker.TakeEscape(true);  // the overlay is open
    Picked p(k);
    CHECK(!k.Tap(VK_ESCAPE) && p.Only(0) && k.others.empty());
    CHECK(!k.Tap(VK_ESCAPE) && k.others == std::vector<Event>{Event::Escape});
}

TEST(AClickOrTenSecondsEndAPick) {
    FakeKeyboard k;
    Picked clicked(k);
    k.Wait(300);
    CHECK(clicked.Waiting());
    k.Click();
    k.Wait(50);
    CHECK(clicked.Only(0) && AtRest(k) && k.Tap('A'));
    Picked late(k);
    k.Wait(9900);
    CHECK(late.Waiting());
    k.Wait(200);
    CHECK(late.Only(0) && AtRest(k) && k.Tap('A') && late.keys.size() == 1);
}

TEST(TheClickThatBeginsAPickDoesNotEndIt) {
    wheel::ChordTracker t({wheel::kModWin, 'Z'});
    CHECK(t.Pick(1000, true));  // the button is still down
    CHECK(t.CheckPick(1050, true) == Event::None);
    CHECK(t.CheckPick(1100, false) == Event::None);
    CHECK(t.CheckPick(1150, true) == Event::Picked && !t.Picking());
    // The clock goes round after 49 days.
    CHECK(t.Pick(0xFFFFFF00u, false) && t.CheckPick(0x100, false) == Event::None);
    CHECK(t.CheckPick(0xFFFFFF00u + 10000, false) == Event::Picked);
}

TEST(APickWhileTheWheelIsOpenIsRefused) {
    FakeKeyboard k;
    k.Press(VK_LWIN);
    k.Press(VK_LSHIFT);
    k.Press('Z');
    Picked p(k);
    CHECK(p.Only(0) && k.tracker.IsOpen() && !k.tracker.Picking());
    CHECK(!k.Press('K') && k.others.back() == Event::Steer);
    CHECK(!k.Release('Z') && k.others.back() == Event::Commit);
}

TEST(APickWithTheModifiersDownDoesNotOpenTheWheel) {
    FakeKeyboard k;
    k.Press(VK_LWIN);
    k.Press(VK_LSHIFT);
    Picked p(k);
    CHECK(!k.Press('Z') && p.Only('Z') && !k.tracker.IsOpen());
    CHECK(!k.Release('Z'));
    CHECK(!k.Press('Z') && k.tracker.IsOpen());  // now it does
}

TEST(AKeyThatWasDownBeforeThePickIsNoAnswer) {
    FakeKeyboard k;
    Held h(k, VK_RCONTROL);
    k.Press(VK_RCONTROL);
    Picked p(k);
    CHECK(k.Press(VK_RCONTROL) && p.Waiting());
    CHECK(k.Release(VK_RCONTROL) && p.Waiting() && h.said == "DU");  // its program, and who holds it, get the release
    CHECK(!k.Press(VK_RCONTROL) && p.Only(VK_RCONTROL) && h.said == "DU");
}

TEST(WhatIsNoKeyIsNoAnswer) {
    FakeKeyboard k;
    Picked p(k);
    CHECK(k.Tap(VK_PACKET) && k.Tap(0xE8) && k.Tap(0xFF) && p.Waiting());
    CHECK(!k.Tap('A') && p.Only('A'));
}

TEST(OnlyOnePickAtATime) {
    FakeKeyboard k;
    Picked first(k);
    Picked second(k);
    CHECK(first.Only(0) && second.Waiting());
    first.listening = nullptr;  // long over, and not the end of the other
    CHECK(!k.Tap('A') && second.Only('A') && first.Only(0));
}

TEST(APickThatIsLetGoOfTakesNoKey) {
    FakeKeyboard k;
    Picked p(k);
    p.listening = nullptr;
    CHECK(AtRest(k) && k.Tap('A') && p.Waiting());
    // The answer was on its way: the next pick is not answered by it.
    k.later = true;
    Picked gone(k);
    k.Press(VK_ESCAPE);
    gone.listening = nullptr;
    Picked next(k);
    CHECK(gone.Waiting() && next.Waiting());
    k.Release(VK_ESCAPE);
    k.Tap('B');
    k.Deliver();
    CHECK(next.Only('B'));
}

// A picked modifier is down without the system knowing, so what it says about it does not count.
TEST(APickedModifierStaysPickedUntilItIsUp) {
    FakeKeyboard k;
    Picked p(k);
    k.Press(VK_LSHIFT);
    k.tracker.SyncModifier(VK_LSHIFT, false);
    CHECK(!k.Press(VK_LSHIFT) && !k.Release(VK_LSHIFT) && p.Only(VK_LSHIFT));
    CHECK(k.Press(VK_LSHIFT) && k.tracker.HeldMods() == wheel::kModShift);
}

// ---- nothing asked

TEST(WithoutARequestAKeyIsNobodysBusiness) {
    FakeKeyboard k;
    for (uint32_t key = VK_BACK; key < 0xFF; ++key)
        CHECK(k.Press(key) && k.Press(key) && !k.tracker.NeedsChecks() && k.Release(key));
    CHECK(k.others.empty() && k.requests == 0 && k.Wait(5000) == 0);
}

// Presses, releases, lost releases, requests and their ends in any order: whatever happens, a hold says down and up in
// turn, and in the end, with all fingers up, no key is down for a feature, for the hook or for the system, and every key
// types.
TEST(NoOrderOfThingsLeavesAKeyStuck) {
    uint32_t random = 12345;
    const auto any = [&random](size_t n) {
        random = random * 1664525 + 1013904223;
        return static_cast<size_t>(random >> 16) % n;
    };
    const std::vector<uint32_t> keys{'Z', 'V', VK_LSHIFT, VK_LWIN, VK_RCONTROL, VK_VOLUME_UP, 'J', VK_ESCAPE};
    const int before = check::Failures();
    for (int round = 0; round < 3000 && check::Failures() == before; ++round) {
        FakeKeyboard k;
        k.later = any(2) == 0;
        std::vector<std::unique_ptr<Held>> holds;
        std::vector<std::unique_ptr<Taken>> takes;
        std::vector<std::unique_ptr<Picked>> picks;
        std::set<uint32_t> fingers;
        const auto letGoOfOne = [&any](auto& all) {
            if (!all.empty()) all.erase(all.begin() + static_cast<ptrdiff_t>(any(all.size())));
        };
        for (int step = 0; step < 40; ++step) {
            const uint32_t key = keys[any(keys.size())];
            switch (any(15)) {
            case 0:
            case 1:
            case 2:
            case 3:
                k.Press(key);
                fingers.insert(key);
                break;
            case 4:
            case 5:
            case 6:
                if (fingers.erase(key)) k.Release(key);
                break;
            case 7:
                if (fingers.erase(key)) k.ReleaseUnseen(key);
                break;
            case 8: holds.push_back(std::make_unique<Held>(k, key)); break;
            case 9: takes.push_back(std::make_unique<Taken>(k, std::vector<uint32_t>{key, VK_VOLUME_UP})); break;
            case 10: picks.push_back(std::make_unique<Picked>(k)); break;
            case 11:
                if (any(2)) letGoOfOne(holds);
                else if (any(2)) letGoOfOne(takes);
                else letGoOfOne(picks);
                break;
            case 12: k.Click(); break;
            case 13: k.Wait(static_cast<uint32_t>(any(8) * 50)); break;
            case 14: k.Deliver(); break;
            }
        }
        for (const uint32_t key : fingers) k.Release(key);
        // As the hook does while the wheel is open.
        for (const uint32_t key : {VK_LSHIFT, VK_LWIN, VK_RCONTROL}) k.tracker.SyncModifier(key, k.Down().contains(key));
        k.tracker.CheckHeld();
        k.Wait(11000);
        k.Deliver();
        for (const auto& h : holds) {
            CHECK(h->said.size() % 2 == 0);
            for (size_t i = 0; i < h->said.size(); ++i) CHECK(h->said[i] == (i % 2 ? 'U' : 'D'));
        }
        for (const auto& p : picks) CHECK(p->keys.size() == 1);
        CHECK(AtRest(k));
        holds.clear();
        takes.clear();
        picks.clear();
        k.others.clear();
        for (const uint32_t key : keys) CHECK(k.Tap(key));
        CHECK(AtRest(k) && k.others.empty());
        if (check::Failures() != before) std::printf("    in round %d\n", round);
    }
}

// ---- SoundHUD hangs

TEST(TakenKeysAreTheSystemsAgainWhileSoundHUDHangs) {
    FakeKeyboard k;
    Taken t(k, kVolumeKeys);
    CHECK(!k.Tap(VK_VOLUME_UP) && t.presses.size() == 1);
    k.later = true;  // nobody gets to anything any more
    CHECK(!k.Press(VK_VOLUME_UP));  // this one is lost
    for (int ms = 0; ms < 480; ms += 30) {
        k.time += 20;
        CHECK(!k.Press(VK_VOLUME_UP));
    }
    k.time += 30;
    CHECK(k.Press(VK_VOLUME_UP) && k.Press(VK_VOLUME_UP));  // held on, it works as without SoundHUD
    CHECK(k.Release(VK_VOLUME_UP) && k.Down().empty());
    CHECK(k.Tap(VK_VOLUME_MUTE) && k.Tap(VK_VOLUME_DOWN) && k.Tap('A'));
    const size_t before = t.presses.size();
    // It goes on. What it was told before it hung still counts, and the next press is its own.
    k.later = false;
    k.Deliver();
    CHECK(t.presses.size() > before);
    CHECK(!k.Tap(VK_VOLUME_UP) && t.presses.back() == std::pair(uint32_t(VK_VOLUME_UP), false) && AtRest(k));
}

TEST(AKeyThatPassedWhileSoundHUDHungIsTheSystemsUpToItsRelease) {
    FakeKeyboard k;
    Taken t(k, kVolumeKeys);
    k.later = true;
    CHECK(!k.Tap(VK_VOLUME_DOWN));
    k.time += 600;
    CHECK(k.Press(VK_VOLUME_UP));
    k.later = false;
    k.Deliver();
    const size_t before = t.presses.size();
    CHECK(k.Press(VK_VOLUME_UP) && k.Release(VK_VOLUME_UP) && t.presses.size() == before);
    CHECK(!k.Tap(VK_VOLUME_UP) && t.presses.size() == before + 1);
}

TEST(ASoundHUDThatIsOnlyBusyKeepsItsKeys) {
    FakeKeyboard k;
    Taken t(k, kVolumeKeys);
    k.later = true;
    CHECK(!k.Tap(VK_VOLUME_UP));
    k.time += 400;
    CHECK(!k.Tap(VK_VOLUME_UP));
    k.Deliver();
    k.time += 10000;
    CHECK(!k.Tap(VK_VOLUME_UP));
    k.Deliver();
    CHECK(t.presses.size() == 3);
}
