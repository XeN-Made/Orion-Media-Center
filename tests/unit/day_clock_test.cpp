// ORION Media Center - Tests: the time of day where the console stands.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/day_clock.hpp"

#include <gtest/gtest.h>

#include <optional>
#include <string>

namespace
{

using hui::clock_text;
using hui::day_clock;
using hui::DayClock;

// 15 January 2027, 00:00 by UTC.
constexpr std::int64_t kMidnight = 1799971200;
constexpr std::int64_t kHour = 3600;

std::string at(std::int64_t moment, int zone, bool summer = false, bool half_days = false)
{
    const std::optional<DayClock> clock = day_clock(moment, zone, summer, half_days);
    return clock ? clock_text(*clock) : "none";
}

TEST(DayClock, IsTheTimeWhereTheConsoleStands)
{
    ASSERT_EQ(kMidnight % (24 * kHour), 0);
    EXPECT_EQ(at(kMidnight, 0), "00:00");
    EXPECT_EQ(at(kMidnight + 20 * kHour + 7 * 60 + 59, 0), "20:07");
    // East of Greenwich it is later, west of it the evening before.
    EXPECT_EQ(at(kMidnight, 60), "01:00");
    EXPECT_EQ(at(kMidnight, -5 * 60), "19:00");
    // Some places are half an hour off, or three quarters.
    EXPECT_EQ(at(kMidnight, 5 * 60 + 30), "05:30");
    EXPECT_EQ(at(kMidnight, 5 * 60 + 45), "05:45");
    EXPECT_EQ(at(kMidnight, -(3 * 60 + 30)), "20:30");
    // In summer an hour more, over midnight too.
    EXPECT_EQ(at(kMidnight, 60, true), "02:00");
    EXPECT_EQ(at(kMidnight, -60, true), "00:00");
    EXPECT_EQ(at(kMidnight - 1, 0, true), "00:59");
    // The places the day ends last and begins first.
    EXPECT_EQ(at(kMidnight, -12 * 60), "12:00");
    EXPECT_EQ(at(kMidnight, 14 * 60), "14:00");
}

TEST(DayClock, WritesHalfDaysAsAClockOfTwelveHoursDoes)
{
    EXPECT_EQ(at(kMidnight, 0, false, true), "12:00 AM");
    EXPECT_EQ(at(kMidnight + 59 * 60, 0, false, true), "12:59 AM");
    EXPECT_EQ(at(kMidnight + kHour, 0, false, true), "1:00 AM");
    EXPECT_EQ(at(kMidnight + 11 * kHour + 59 * 60, 0, false, true), "11:59 AM");
    EXPECT_EQ(at(kMidnight + 12 * kHour, 0, false, true), "12:00 PM");
    EXPECT_EQ(at(kMidnight + 20 * kHour + 7 * 60, 0, false, true), "8:07 PM");
    EXPECT_EQ(at(kMidnight + 23 * kHour + 59 * 60, 0, false, true), "11:59 PM");
}

// What cannot be a time shows no clock at all.
TEST(DayClock, IsNoneRatherThanWrong)
{
    EXPECT_EQ(at(0, 0), "none");
    EXPECT_EQ(at(-kHour, 0), "none");
    EXPECT_EQ(at(1577836799, 0), "none"); // the last second of 2019
    EXPECT_EQ(at(1577836800, 0), "00:00");
    EXPECT_EQ(at(kMidnight, -12 * 60 - 1), "none");
    EXPECT_EQ(at(kMidnight, 14 * 60 + 1), "none");
    EXPECT_EQ(at(kMidnight, 2147483647), "none");
    EXPECT_EQ(at(kMidnight, -2147483647 - 1), "none");
}

} // namespace
