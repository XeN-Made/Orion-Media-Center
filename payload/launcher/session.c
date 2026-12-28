// ORION Media Center - Launch helper: a play session without the console's rests.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "session.h"

void session_begin(session_t *session, long long now)
{
    session->from = now;
    session->last = now;
}

void session_look(session_t *session, long long now)
{
    const long long step = now - session->last;
    if (step < 0 || step >= SESSION_GAP_S)
        session->from += step;
    session->last = now;
}
