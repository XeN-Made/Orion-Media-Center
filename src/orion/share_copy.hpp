// ORION Media Center - A game copied off a network drive, with all the files it is kept as.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "orion/file_download.hpp"
#include "orion/shares.hpp"

#include <string>
#include <vector>

namespace hui::orion
{

// Copies "smb://<id>/<path>" (share_remote_games) to `path`, signing in as
// the share's settings say. Blocking.
//
// A disc kept as a sheet and its tracks comes whole, and so do the discs an
// .m3u lists: what the file names, out of its folder on the drive and into its
// folder here, all at once (set_copy.hpp). (It used to come alone: a few
// hundred bytes that start nothing.) along counts the bytes of the others.
bool download_share_file(const std::string &state_dir, const std::string &url,
                         const std::string &path, CameAlong *along, std::string *error);

// Whether a game's file is such a copy.
bool is_share_copy(const std::string &state_dir, const std::string &file);

// The sheets and the lists that ORION 1.3 copied without the files they name,
// from the network drives and, with romm (a server is set up), from RomM.
// While one is here its game counts as copied, and it starts nothing. Without
// it the game is on its drive again, and comes whole the next time it is
// started. How many there were.
int remove_lone_sheets(const std::string &state_dir, const std::vector<Share> &shares,
                       bool romm = false);

} // namespace hui::orion
