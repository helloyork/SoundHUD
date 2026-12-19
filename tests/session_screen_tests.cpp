// What Windows says when the screen is locked and when the session loses it, and whether something can be seen after that.
#include "core/session_screen.h"

#include <wtsapi32.h>

#include "check.h"

using namespace soundhud;

TEST(SessionScreenIsNotSeenWhileItIsLocked) {
    SessionScreen s;
    CHECK(s.Seen());
    CHECK(!s.Happened(WTS_SESSION_LOCK) && !s.Seen());
    CHECK(!s.Happened(WTS_SESSION_LOCK) && !s.Seen());
    CHECK(!s.Happened(WTS_SESSION_UNLOCK) && s.Seen());
    // Of no interest.
    CHECK(!s.Happened(WTS_SESSION_REMOTE_CONTROL) && s.Seen());
}

TEST(SessionScreenIsNotSeenWhileAnotherUserHasIt) {
    // Windows locks the session first, and unlocks it once the user is back, in either order.
    SessionScreen s;
    s.Happened(WTS_SESSION_LOCK);
    s.Happened(WTS_CONSOLE_DISCONNECT);
    CHECK(s.Happened(WTS_CONSOLE_CONNECT) && !s.Seen());
    s.Happened(WTS_SESSION_UNLOCK);
    CHECK(s.Seen());
    s.Happened(WTS_SESSION_LOCK);
    s.Happened(WTS_CONSOLE_DISCONNECT);
    s.Happened(WTS_SESSION_UNLOCK);
    CHECK(!s.Seen());
    CHECK(s.Happened(WTS_CONSOLE_CONNECT) && s.Seen());

    // A remote connection ends without a lock.
    s.Happened(WTS_REMOTE_DISCONNECT);
    CHECK(!s.Seen());
    CHECK(s.Happened(WTS_REMOTE_CONNECT) && s.Seen());
}

TEST(SessionScreenTakesWhatWindowsAnswers) {
    SessionScreen s;
    s.Is({.locked = true, .connected = true});
    CHECK(!s.Seen());
    s.Is({});  // it does not know: as before
    CHECK(!s.Seen());
    s.Is({.locked = false});
    CHECK(s.Seen());
    s.Is({.connected = false});
    CHECK(!s.Seen());
}
