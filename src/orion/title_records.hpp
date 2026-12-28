// ORION Media Center - The games the player has something of: stars, names, tabs, play records.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "library/drive_games.hpp"

#include <string>

namespace hui::orion
{

// The games for emulators that the player's files in state_dir name by ID,
// for library::keep_titles: the settings and the favourites, and their own
// pictures, music and case scans, which are named after the title they are
// for. The play records are ORION's (app_dir) and those beside the settings.
//
// The files are gone over for IDs, not read for what they say of them: a
// setting that is added counts without being named here. Only which games are
// hidden is read.
library::TitleRecords read_title_records(const std::string &state_dir,
                                         const std::string &app_dir = "/app0");

} // namespace hui::orion
