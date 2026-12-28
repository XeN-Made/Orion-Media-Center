// ORION Media Center - Tests: how a game's start went on screen, for the start-up log.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/start_times.hpp"

#include <gtest/gtest.h>

namespace
{

using hui::orion::StartTimes;

TEST(StartTimes, SaysWhenThePictureCameAndCountsTheFrames)
{
    StartTimes start;
    EXPECT_FALSE(start.any());
    // The shelf: no game is being started, however long a frame takes.
    EXPECT_FALSE(start.frame("", false, 90'000));
    EXPECT_FALSE(start.any());

    EXPECT_TRUE(start.frame("grey", false, 16'000));
    EXPECT_TRUE(start.any());
    EXPECT_EQ(start.line(), "game start: the picture of grey did not come, 1 frames in 16 ms");
    EXPECT_FALSE(start.frame("grey", false, 16'000)); // no longer than the one before
    EXPECT_TRUE(start.frame("grey", true, 21'000));
    EXPECT_FALSE(start.frame("grey", true, 17'000));
    EXPECT_EQ(start.line(), "game start: the picture of grey came after 53 ms, 4 frames in 70 ms");
}

// One start's times are not the next one's, also of the same machine.
TEST(StartTimes, BeginsAnewWithEachStart)
{
    StartTimes start;
    start.frame("grey", true, 50'000);
    EXPECT_FALSE(start.frame("", false, 16'000));
    // Kept for whoever writes it once the start is over.
    EXPECT_TRUE(start.any());
    EXPECT_EQ(start.line(), "game start: the picture of grey came after 50 ms, 1 frames in 50 ms");
    EXPECT_TRUE(start.frame("grey", false, 16'000));
    EXPECT_EQ(start.line(), "game start: the picture of grey did not come, 1 frames in 16 ms");
}

} // namespace
