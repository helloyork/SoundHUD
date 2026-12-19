// What the volume keys do while they are SoundHUD's.
#include <windows.h>

#include "check.h"
#include "rules/volume_keys.h"

using namespace soundhud::rules;

namespace {

KeyChange Up(int percent, bool muted = false, int limit = 100, bool fine = false) {
    return ChangeFor({VK_VOLUME_UP, false, fine}, percent, muted, limit);
}
KeyChange Down(int percent, bool muted = false, bool fine = false) { return ChangeFor({VK_VOLUME_DOWN, false, fine}, percent, muted, 100); }

}  // namespace

TEST(AVolumeKeyGoesByTwoPercentAndByOneWithShift) {
    CHECK(Up(40).percent == 42 && Down(40).percent == 38);
    CHECK(Up(40, false, 100, true).percent == 41 && Down(40, false, true).percent == 39);
    CHECK(Up(99).percent == 100 && Down(1).percent == 0);
    CHECK(!Up(100).percent && !Down(0).percent);
}

TEST(TheKeysStopAtTheLimit) {
    CHECK(Up(58, false, 60).percent == 60 && Up(59, false, 60).percent == 60);
    CHECK(!Up(60, false, 60).percent);
    CHECK(Down(60).percent == 58);
}

TEST(TurningItUpMakesItHeardAgainAndTurningItDownDoesNot) {
    CHECK(Up(40, true).percent == 42 && Up(40, true).muted == false);
    CHECK(Up(60, true, 60).muted == false && !Up(60, true, 60).percent);
    CHECK(Down(40, true).percent == 38 && !Down(40, true).muted);
    CHECK(!Up(40).muted);
}

TEST(TheMuteKeyAnswersToThePressAlone) {
    CHECK(ChangeFor({VK_VOLUME_MUTE, false}, 40, false, 100).muted == true);
    CHECK(ChangeFor({VK_VOLUME_MUTE, false}, 40, true, 100).muted == false);
    const KeyChange held = ChangeFor({VK_VOLUME_MUTE, true}, 40, true, 100);
    CHECK(!held.muted && !held.percent);
}
