// ORION Media Center - The time of day where the console stands, and how a clock writes it.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace hui
{

// The time of day, as the clock on the wall has it.
struct DayClock
{
    int hour = 0; // 0 to 23
    int minute = 0;
    bool half_days = false; // written "8:07 PM", not "20:07"
};

// Of a moment (seconds since 1970, by UTC) where clocks are `zone` minutes
// ahead of UTC in winter, and an hour more in `summer`. Nothing when that can
// be no time: a zone no place on earth has, or a clock that was never set (a
// console that has been without power starts in 1970). No clock is better
// than a wrong one.
std::optional<DayClock> day_clock(std::int64_t moment, int zone, bool summer, bool half_days);

// "20:07", or "8:07 PM" in the player's language.
std::string clock_text(const DayClock &clock);

} // namespace hui
