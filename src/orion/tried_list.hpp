// ORION Media Center - The games a search found no picture for, so that not every start asks again.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <string>
#include <unordered_set>
#include <vector>

namespace hui::orion
{

// A list in a file, a game a line: its title ID and when it was asked for
// (seconds since 1970).
//
//   rom-5f2a9c0b1d3e4f60 1766779200
//
// "No picture" does not hold for ever, the places that keep them gain some
// every day: a game is asked for again after kTriedFor. A line without its
// time is an older ORION's and is not believed: it wrote down every game a
// place had no answer for, also when that place was only out of reach.
constexpr std::int64_t kTriedFor = 30LL * 24 * 3600;

// The games in the list that need not be asked for again yet.
std::unordered_set<std::string> read_tried(const std::string &path, std::int64_t now);
// Adds these games, and leaves out the ones that are due again. Empty when
// it worked, else why not (save::write_atomic).
std::string add_tried(const std::string &path, const std::vector<std::string> &ids,
                      std::int64_t now);

} // namespace hui::orion
