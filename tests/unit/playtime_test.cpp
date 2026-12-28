// ORION Media Center - Tests: ORION's play records.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/playtime.hpp"

#include <gtest/gtest.h>

namespace hui
{
namespace
{

TEST(Playtime, AddsUpSessionsPerGame)
{
    const orion::PlayLog log = orion::read_play_log("1000 4600 PPSA02343\n"
                                                    "5000 5900 PPSA02343\n"
                                                    "7000 7300 rom-0123456789ab\n"
                                                    "garbage line\n"
                                                    "9000 8000 PPSA02343\n" // ends before it starts
                                                    "1 2 not-an-id\n"
                                                    "100 200 PPSA99505"); // no newline at the end
    ASSERT_EQ(log.size(), 3u);
    EXPECT_EQ(log.at("PPSA02343").seconds, 4500);
    EXPECT_EQ(log.at("PPSA02343").last, 5900);
    EXPECT_EQ(log.at("PPSA02343").sessions, 2);
    EXPECT_EQ(log.at("rom-0123456789ab").seconds, 300);
    EXPECT_EQ(log.at("PPSA99505").sessions, 1);
}

// A game played with its drive at one port and at another has its sessions
// under two IDs: together they are its play, the later day included.
TEST(Playtime, AGamesPlayAtTwoPortsIsAddedUp)
{
    orion::PlayLog log = orion::read_play_log("1000 4600 rom-000000000001\n"
                                              "5000 5900 rom-000000000002\n"
                                              "7000 7300 rom-000000000003\n"
                                              "8000 8010 rom-000000000004\n");
    orion::join_play_records({{"rom-000000000001", "rom-000000000002"}, // played there before,
                              {"rom-000000000003", "rom-000000000005"}, // and only there;
                              {"rom-000000000006", "rom-000000000004"}, // nowhere else at all
                              {"rom-000000000004", "rom-000000000004"}},
                             &log);
    ASSERT_EQ(log.size(), 3u);
    EXPECT_EQ(log.at("rom-000000000002").seconds, 4500);
    EXPECT_EQ(log.at("rom-000000000002").last, 5900);
    EXPECT_EQ(log.at("rom-000000000002").sessions, 2);
    EXPECT_EQ(log.at("rom-000000000005").seconds, 300);
    EXPECT_EQ(log.at("rom-000000000005").last, 7300);
    EXPECT_EQ(log.at("rom-000000000004").sessions, 1);
}

// The system's time counts every session, ORION's own too: the larger time
// and the later date win.
TEST(Playtime, TakesTheSystemsOwnPlayTime)
{
    EXPECT_EQ(orion::parse_date_time("1970-01-01T00:00:00"), 0);
    EXPECT_EQ(orion::parse_date_time("2026-10-12T13:44:10.000Z"), 1791812650);
    EXPECT_EQ(orion::parse_date_time("2000-02-29 12:00:00"), 951825600);
    EXPECT_EQ(orion::parse_date_time("yesterday"), 0);
    EXPECT_EQ(orion::parse_date_time("2026-13-01T00:00:00"), 0);

    orion::PlayLog log = orion::read_play_log("1000 4600 PPSA02343\n");
    orion::merge_system_play_time("PPSA02343\t9000\t2026-10-12T13:44:10\n"
                                  "CUSA00001\t60\t\n"                   // no date
                                  "PPSA02344\t0\t2026-10-12T13:44:10\n" // never played
                                  "rom-0123456789ab\t100\t\n"           // not the system's
                                  "garbage\n"
                                  "PPSA99505\t120\t2026-10-01T00:00:00",
                                  &log);
    ASSERT_EQ(log.size(), 3u);
    EXPECT_EQ(log.at("PPSA02343").seconds, 9000);
    EXPECT_EQ(log.at("PPSA02343").last, 1791812650);
    EXPECT_EQ(log.at("PPSA02343").sessions, 1);
    EXPECT_EQ(log.at("CUSA00001").seconds, 60);
    EXPECT_EQ(log.at("CUSA00001").last, 0);
    EXPECT_EQ(log.at("CUSA00001").sessions, 0); // ORION never started it
    EXPECT_EQ(log.at("PPSA99505").seconds, 120);

    // ORION's own record stays when it is the larger.
    orion::merge_system_play_time("PPSA02343\t10\t1970-01-01T00:00:00\n", &log);
    EXPECT_EQ(log.at("PPSA02343").seconds, 9000);
}

// A game only ever started from the home screen has no session of ORION's:
// what the system counted makes it played all the same, with the day where
// the system keeps one.
TEST(Playtime, WhatTheSystemCountedIsPlayedToo)
{
    const std::int64_t now = 100 * 86400;
    EXPECT_FALSE(orion::PlayRecord().played());
    EXPECT_EQ(orion::played_text(orion::PlayRecord(), now), "");

    orion::PlayLog log;
    orion::merge_system_play_time("PPSA02343\t12000\t1970-04-10T00:00:00\n"
                                  "CUSA00001\t1800\t\n",
                                  &log);
    const orion::PlayRecord &dated = log.at("PPSA02343");
    EXPECT_EQ(dated.sessions, 0);
    EXPECT_TRUE(dated.played());
    EXPECT_EQ(orion::played_text(dated, now), "Played 3 h 20 m, a day ago");
    // No day of it: the time alone, not the years since 1970.
    const orion::PlayRecord &undated = log.at("CUSA00001");
    EXPECT_TRUE(undated.played());
    EXPECT_EQ(orion::played_text(undated, now), "Played 30 m");

    // One ORION started: the same line.
    const orion::PlayLog own = orion::read_play_log("8552000 8553600 PPSA02343\n");
    EXPECT_TRUE(own.at("PPSA02343").played());
    EXPECT_EQ(orion::played_text(own.at("PPSA02343"), now), "Played 26 m, a day ago");
}

// "Played Under a minute, just now" had a capital in mid-sentence.
TEST(Playtime, AGlanceAtAGameIsASentenceToo)
{
    const std::int64_t now = 100 * 86400;
    orion::PlayRecord record;
    record.sessions = 1;
    record.seconds = 20;
    ASSERT_TRUE(record.played());
    EXPECT_EQ(orion::played_text(record, now), "Played under a minute");
    record.last = now - 40;
    EXPECT_EQ(orion::played_text(record, now), "Played under a minute, just now");
    record.seconds = 60;
    EXPECT_EQ(orion::played_text(record, now), "Played 1 m, just now");
}

TEST(Playtime, ReadsATimeWithItsPlaceInTheWorld)
{
    const std::int64_t noon = orion::parse_date_time("2026-10-12T12:00:00");
    ASSERT_NE(noon, 0);
    for (const char *same :
         {"2026-10-12T12:00:00Z", "2026-10-12 12:00:00.123456", "2026-10-12T12:00:00.5Z",
          "2026-10-12T14:00:00+02:00", "2026-10-12T14:00:00.250+0200", "2026-10-12T06:30:00-05:30",
          "2026-10-13T02:00:00.1+14:00", "2026-10-12T12:00:00+", "2026-10-12T12:00:00+99:00",
          "2026-10-12T12:00:00.", "2026-10-12T12:00:00+0a:00", "2026-10-12T12:00:00 local"})
        EXPECT_EQ(orion::parse_date_time(same), noon) << same;
}

TEST(Playtime, SaysHowLongAndHowLately)
{
    EXPECT_EQ(orion::play_time_text(30), "Under a minute");
    EXPECT_EQ(orion::play_time_text(45 * 60), "45 m");
    EXPECT_EQ(orion::play_time_text(3 * 3600 + 20 * 60), "3 h 20 m");
    EXPECT_EQ(orion::play_time_text(2 * 3600), "2 h");
    EXPECT_EQ(orion::play_time_text(150 * 3600 + 59), "150 h");
    const std::int64_t now = 100 * 86400;
    EXPECT_EQ(orion::ago_text(now, now), "just now");
    EXPECT_EQ(orion::ago_text(now + 60, now), "just now"); // a clock that was set back
    EXPECT_EQ(orion::ago_text(now - 3599, now), "just now");
    EXPECT_EQ(orion::ago_text(now - 3600, now), "an hour ago");
    // Last evening, seen the morning after.
    EXPECT_EQ(orion::ago_text(now - 14 * 3600, now), "14 hours ago");
    EXPECT_EQ(orion::ago_text(now - 86399, now), "23 hours ago");
    EXPECT_EQ(orion::ago_text(now - 86400, now), "a day ago");
    EXPECT_EQ(orion::ago_text(now - 2 * 86400 + 1, now), "a day ago");
    EXPECT_EQ(orion::ago_text(now - 2 * 86400, now), "2 days ago");
    EXPECT_EQ(orion::ago_text(now - 3 * 86400, now), "3 days ago");
    EXPECT_EQ(orion::ago_text(now - 21 * 86400, now), "3 weeks ago");
    EXPECT_EQ(orion::ago_text(now - 90 * 86400, now), "3 months ago");
    EXPECT_EQ(orion::ago_text(0, 800 * 86400), "2 years ago");
}

} // namespace
} // namespace hui
