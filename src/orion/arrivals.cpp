// ORION Media Center - Arrivals: titles installed a moment ago, until the console has them.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/arrivals.hpp"

#include <algorithm>
#include <cstddef>

namespace hui::orion
{

void Arrivals::await(const std::string &id, float now)
{
    // Installed once more: its time starts again.
    if (!id.empty())
        std::erase_if(awaited_, [&](const Awaited &one) { return one.id == id; });
    awaited_.push_back({id, now});
    wait_ = kFirstLook;
    next_look_ = now + wait_;
}

bool Arrivals::look_due(float now)
{
    std::erase_if(awaited_, [now](const Awaited &one)
                  { return now - one.since > (one.id.empty() ? kAwaitedNameless : kAwaited); });
    if (awaited_.empty() || now < next_look_)
        return false;
    next_look_ = now + wait_;
    wait_ *= 2.0f;
    return true;
}

std::vector<std::string> Arrivals::listed(std::string_view titles)
{
    std::vector<std::string> arrived;
    for (std::size_t start = 0; start < titles.size() && !awaited_.empty();)
    {
        const std::size_t end = std::min(titles.find('\n', start), titles.size());
        const std::string_view line = titles.substr(start, end - start);
        const std::string_view id = line.substr(0, line.find('\t'));
        start = end + 1;
        const auto awaited = std::find_if(awaited_.begin(), awaited_.end(), [&](const Awaited &one)
                                          { return !one.id.empty() && one.id == id; });
        if (awaited == awaited_.end())
            continue;
        arrived.push_back(awaited->id);
        awaited_.erase(awaited);
    }
    return arrived;
}

bool Arrivals::awaited(std::string_view id) const
{
    return std::any_of(awaited_.begin(), awaited_.end(),
                       [&](const Awaited &one) { return !id.empty() && one.id == id; });
}

bool Arrivals::on_its_way(std::string_view id, float now) const
{
    return std::any_of(awaited_.begin(), awaited_.end(), [&](const Awaited &one)
                       { return !id.empty() && one.id == id && now - one.since < kStartWaits; });
}

} // namespace hui::orion
