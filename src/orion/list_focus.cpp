// ORION Media Center - Where the focus goes when a list is laid out again.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/list_focus.hpp"

#include <algorithm>
#include <cstddef>
#include <unordered_map>

namespace hui::orion
{

int focus_again(const std::vector<std::string> &was, int focus,
                const std::vector<std::string_view> &now, bool same_list)
{
    if (focus < 0 || focus >= static_cast<int>(was.size()))
        return 0;
    const auto place = static_cast<std::size_t>(focus);
    const auto found = std::find(now.begin(), now.end(), std::string_view(was[place]));
    if (found != now.end())
        return static_cast<int>(found - now.begin());
    if (!same_list)
        return 0;
    // It left. Others may have left with it (every ticked one), thousands of
    // them: each is looked up, not searched for.
    std::unordered_map<std::string_view, int> places;
    places.reserve(now.size());
    for (std::size_t i = 0; i < now.size(); ++i)
        places.emplace(now[i], static_cast<int>(i));
    for (std::size_t after = place + 1; after < was.size(); ++after)
    {
        if (const auto at = places.find(was[after]); at != places.end())
            return at->second;
    }
    for (std::size_t before = place; before > 0; --before)
    {
        if (const auto at = places.find(was[before - 1]); at != places.end())
            return at->second;
    }
    return 0;
}

} // namespace hui::orion
