// ORION Media Center - How long a title was played, as the launch helper counts it.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// From when the title came to the front until it closed, by the clock on the
// wall. Rest mode stops the title and the helper alike while that clock goes
// on: a game left open overnight would have been played for the night. The
// helper looks at the clock ten times a second, so a step far longer than
// that is no play: the console rested, or its clock was set.
//
//   session_t played;
//   session_begin(&played, time(NULL));
//   ... each time round: session_look(&played, time(NULL));
//   ... at the end:      time(NULL) - played.from

#pragma once

#ifdef __cplusplus
extern "C"
{
#endif

#define SESSION_GAP_S 8 // what the rest-mode watcher takes for a rest as well

    typedef struct session
    {
        long long from; // when it began, later by all the time that was no play
        long long last; // the clock when it was last looked at
    } session_t;

    void session_begin(session_t *session, long long now);
    void session_look(session_t *session, long long now);

#ifdef __cplusplus
}
#endif
