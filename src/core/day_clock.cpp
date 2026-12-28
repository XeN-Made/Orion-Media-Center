// ORION Media Center - The time of day where the console stands.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/day_clock.hpp"

#include "core/i18n.hpp"

#include <cstdio>

namespace hui
{

std::optional<DayClock> day_clock(std::int64_t moment, int zone, bool summer, bool half_days)
{
    constexpr std::int64_t kNeverSet = 1577836800; // 2020 began: before the first PS5
    constexpr int kWest = -12 * 60;                // Baker Island
    constexpr int kEast = 14 * 60;                 // Kiritimati
    constexpr std::int64_t kDay = 24 * 60;
    if (moment < kNeverSet || zone < kWest || zone > kEast)
        return std::nullopt;
    const std::int64_t minutes = moment / 60 + zone + (summer ? 60 : 0);
    const int today = static_cast<int>(minutes % kDay);
    return DayClock{today / 60, today % 60, half_days};
}

std::string clock_text(const DayClock &clock)
{
    char text[16];
    if (!clock.half_days)
    {
        std::snprintf(text, sizeof(text), "%02d:%02d", clock.hour, clock.minute);
        return text;
    }
    const int hour = clock.hour % 12 == 0 ? 12 : clock.hour % 12;
    std::snprintf(text, sizeof(text), "%d:%02d", hour, clock.minute);
    return clock.hour < 12 ? i18n::trf("{0} AM", {text}) : i18n::trf("{0} PM", {text});
}

} // namespace hui
