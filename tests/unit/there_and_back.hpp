// ORION Media Center - Tests: a player steps through the choices of a row and back again.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <gtest/gtest.h>

#include <functional>
#include <string>

namespace hui::testing
{

// The row in focus, to its first choice and back, then to its last and back:
// as many steps each way. All is as it was, or whoever only looks loses
// something. step(1, false) is one to the right; held, Left stays in the rows
// where one has no choices. Returns how many steps there were.
inline int there_and_back(const std::function<void(int way, bool held)> &step,
                          const std::function<std::string()> &state, const std::string &where)
{
    const std::string before = state();
    step(-1, true);
    if (state() != before)
        step(1, false);
    else
    {
        step(1, false);
        if (state() == before)
            return 0; // nothing to choose
        step(-1, false);
    }
    EXPECT_EQ(state(), before) << where << ", one step and back";
    int all = 0;
    for (const int way : {-1, 1})
    {
        std::string now = before;
        int steps = 0;
        for (; steps < 60; ++steps)
        {
            step(way, false);
            const std::string next = state();
            if (next == now)
                break;
            now = next;
        }
        for (int i = 0; i < steps; ++i)
            step(-way, false);
        EXPECT_EQ(state(), before) << where << ", " << steps << " steps to the "
                                   << (way < 0 ? "left" : "right") << " and back";
        all += steps;
    }
    return all;
}

} // namespace hui::testing
