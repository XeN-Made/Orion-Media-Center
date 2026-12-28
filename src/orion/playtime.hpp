// ORION Media Center - ORION's play records: how long and how lately each game was played.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <unordered_map>

namespace hui::orion
{

// What is known of a game's play: what the launch helper saw of it started
// from ORION, and what the system counted (merge_system_play_time).
struct PlayRecord
{
    std::int64_t seconds = 0; // all sessions together
    std::int64_t last = 0;    // when the latest session ended (seconds since 1970); 0: not known
    int sessions = 0;         // those started from ORION: the system's count adds none

    // Played at all. A game only ever started from the home screen has the
    // system's time and no session of ORION's: it counts too.
    bool played() const
    {
        return sessions > 0 || seconds > 0;
    }
    bool operator==(const PlayRecord &) const = default;
};

// By item id: a title ID, or "rom-..." for a game for an emulator.
using PlayLog = std::map<std::string, PlayRecord>;

// play-log.txt, which the launch helper appends one line to per session:
// "<start> <end> <id>". Lines that do not read as one are skipped.
PlayLog read_play_log(std::string_view text);

// The system's own play time (system-playtime.txt, which payload/playtime
// writes from the console's database: "<title ID>\t<seconds>\t<last played>"
// a line, the date as "2026-10-12T13:44:10..."), merged into *log. It counts
// every session, those started from ORION too: a title takes the larger
// time and the later date.
void merge_system_play_time(std::string_view text, PlayLog *log);

// Sessions a game has under another ID than its own (library::keep_titles, its
// drive was at another port when it was played) are that game's: known_as
// gives the game's ID for each such one.
void join_play_records(const std::unordered_map<std::string, std::string> &known_as, PlayLog *log);

// "2026-10-12T13:44:10" or "2026-10-12 13:44:10", in UTC unless it says how
// far from it ("2026-10-12T15:44:10.123+02:00"), in seconds since 1970; 0
// when it does not read as one.
std::int64_t parse_date_time(std::string_view text);

// "Under a minute", "45 m", "3 h 20 m", "120 h".
std::string play_time_text(std::int64_t seconds);
// "just now" (within the hour), "5 hours ago", "a day ago", "3 days ago",
// "2 weeks ago", "5 months ago", "a year ago".
std::string ago_text(std::int64_t then, std::int64_t now);
// A title's line about its play: "Played 3 h 20 m, a day ago"; without the
// day where the system keeps none of it ("Played 3 h 20 m"); empty for a
// game never played.
std::string played_text(const PlayRecord &record, std::int64_t now);

} // namespace hui::orion
