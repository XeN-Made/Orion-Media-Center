// ORION Media Center - The games a search found no picture for, so that not every start asks again.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/tried_list.hpp"

#include "core/save_file.hpp"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <functional>
#include <string_view>

namespace hui::orion
{

namespace
{

constexpr std::size_t kMaxList = 8u << 20; // some two hundred thousand games
// A console's clock can be set back: a time a little ahead of now is still
// believed, one far ahead would keep its game out for as long.
constexpr std::int64_t kAhead = 24 * 3600;

// Every line whose time still holds: its ID, and the whole of it.
void each_kept(const std::string &text, std::int64_t now,
               const std::function<void(std::string_view id, std::string_view line)> &found)
{
    std::size_t start = 0;
    while (start < text.size())
    {
        const std::size_t end = std::min(text.find('\n', start), text.size());
        const std::string_view line = std::string_view(text).substr(start, end - start);
        start = end + 1;
        const std::size_t space = line.rfind(' ');
        if (space == std::string_view::npos || space == 0)
            continue;
        std::int64_t asked = 0;
        const char *const last = line.data() + line.size();
        const auto [stopped, problem] = std::from_chars(line.data() + space + 1, last, asked);
        if (problem == std::errc() && stopped == last && asked <= now + kAhead &&
            asked > now - kTriedFor)
            found(line.substr(0, space), line);
    }
}

} // namespace

std::unordered_set<std::string> read_tried(const std::string &path, std::int64_t now)
{
    std::unordered_set<std::string> ids;
    std::string text;
    if (save::read_file(path, &text, kMaxList))
        each_kept(text, now, [&](std::string_view id, std::string_view) { ids.emplace(id); });
    return ids;
}

std::string add_tried(const std::string &path, const std::vector<std::string> &ids,
                      std::int64_t now)
{
    std::string text;
    std::string kept;
    std::unordered_set<std::string> there;
    if (save::read_file(path, &text, kMaxList))
        each_kept(text, now,
                  [&](std::string_view id, std::string_view line)
                  {
                      if (there.emplace(id).second)
                          kept.append(line).append("\n");
                  });
    for (const std::string &id : ids)
    {
        if (!id.empty() && there.insert(id).second)
            kept += id + " " + std::to_string(now) + "\n";
    }
    return save::write_atomic(path, kept);
}

} // namespace hui::orion
