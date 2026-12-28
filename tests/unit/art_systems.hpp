// ORION Media Center - Tests: the systems the art server has pictures for, by its own list.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/save_file.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace hui::testing
{

// Every one of them, by its libretro name, and first the empty one: a title
// of the console's own. What ORION draws for a system is tested over all of
// them, so one that is added there is not forgotten here. (The list has the
// PS4 and the PS5 in it too, whose games ORION knows by their title.)
inline std::vector<std::string> art_systems()
{
    std::string text;
    EXPECT_TRUE(
        save::read_file(std::string(HUI_SOURCE_DIR) + "/tools/art-server/art_server.py", &text));
    std::vector<std::string> names = {""};
    const std::size_t from = text.find("\nSYSTEMS = {\n");
    const std::size_t end = text.find("\n}\n", from);
    EXPECT_NE(from, std::string::npos);
    EXPECT_NE(end, std::string::npos);
    const std::string mark = "\n    \"";
    for (std::size_t at = text.find(mark, from); at < end; at = text.find(mark, at + 1))
    {
        const std::size_t start = at + mark.size();
        const std::string name = text.substr(start, text.find('"', start) - start);
        if (name != "ps4" && name != "ps5")
            names.push_back(name);
    }
    EXPECT_GT(names.size(), 90u);
    return names;
}

} // namespace hui::testing
