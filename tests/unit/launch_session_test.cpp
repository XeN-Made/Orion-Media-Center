// ORION Media Center - Tests: a play session as the launch helper counts it.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../payload/launcher/session.h"

#include <gtest/gtest.h>

namespace
{

// The clock from `from` for `seconds`, looked at every second of them.
long long play(session_t *session, long long from, long long seconds)
{
    for (long long at = from; at <= from + seconds; ++at)
        session_look(session, at);
    return from + seconds;
}

TEST(LaunchSession, IsAsLongAsTheTitleWasOpen)
{
    session_t session;
    session_begin(&session, 1000);
    EXPECT_EQ(play(&session, 1000, 3600) - session.from, 3600);
    // Looked at late, on a busy console, it is play all the same.
    session_look(&session, 4600 + SESSION_GAP_S - 1);
    EXPECT_EQ(session.last - session.from, 3600 + SESSION_GAP_S - 1);
}

// An hour, a night in rest mode, another hour: two hours.
TEST(LaunchSession, ARestIsNotPlayed)
{
    session_t session;
    session_begin(&session, 5000);
    const long long evening = play(&session, 5000, 3600);
    const long long morning = play(&session, evening + 9 * 3600, 3600);
    EXPECT_EQ(morning - session.from, 2 * 3600);
    // And a second one.
    const long long later = play(&session, morning + 120, 60);
    EXPECT_EQ(later - session.from, 2 * 3600 + 60);
}

// The clock is set while it is open, forward or back.
TEST(LaunchSession, AClockThatIsSetChangesNothing)
{
    session_t session;
    session_begin(&session, 100000);
    const long long before = play(&session, 100000, 600);
    const long long behind = play(&session, before - 86400, 600);
    EXPECT_EQ(behind - session.from, 1200);
    const long long ahead = play(&session, behind + 7200, 600);
    EXPECT_EQ(ahead - session.from, 1800);
}

} // namespace
