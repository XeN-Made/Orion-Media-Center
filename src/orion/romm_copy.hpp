// ORION Media Center - A game fetched from a RomM server, with all the files it is kept as.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "library/game_set.hpp"
#include "orion/file_download.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace hui::orion
{

// Fetches what a RomM server keeps to `path`, by its address there: a game
// (romm_content_url, romm_game_path), a save or a save state. Blocking.
//
// A game that is a folder there comes as the files that make it up, one after
// another, and ORION writes a list of them (library/game_set.hpp). The server
// also packs such a folder into one ZIP, which is how it came once: but of an
// archive RetroArch unpacks one file for a core, so a disc had no tracks and a
// game no second disc, and no other emulator opened it. It still comes so
// where the server cannot give the files by themselves, and for a PC's games,
// whose core takes the whole of them packed.
//
// A sheet, or a list of discs, that is a game of its own there brings what it
// names: each of those is one there too, found by its name in what the last
// sync listed.
//
// All of a game is here or nothing of it (set_copy.hpp). along counts the
// bytes that come beside `path` itself.
bool download_romm_file(const std::string &state_dir, const std::string &url,
                        const std::vector<std::string> &headers, const std::string &path,
                        std::size_t limit, CameAlong *along, std::string *error);

// A file of a game that is a folder, as the server lists it.
struct RommFile
{
    long long id = 0; // 0: an older server, which only names them
    std::string name; // from the game's folder on ("Vale (Disc 1).cue", "dlc/More.nsp")
    std::uint64_t size = 0;
    std::string category; // "game", "manual", "update", ...; empty where it says none
};

// The files of a game, from its own page there (GET /api/roms/<id>). Not the
// ones that are gone from its drive, nor one whose name leads out of the
// game's folder. False where the page lists none.
bool parse_romm_files(std::string_view json, std::vector<RommFile> *files);

// Those of them that are the game: not its manual, its pictures and its
// songs, and not the updates and add-ons beside it, unless there is nothing
// else. A game kept unpacked (a Wii U game's folders) is every file of it.
std::vector<RommFile> romm_own_files(const std::vector<RommFile> &files);

// What a game of these files starts from, by their names: its discs in order,
// each by its sheet where it has one, or the cartridge, or the program of one
// that is kept unpacked. game is what its folder is called, system the folder
// that is in ("psx"); read() gives the text of a sheet or a list of discs. It
// starts from nothing where that cannot be told.
library::GameSet romm_set(const std::vector<RommFile> &files, const std::string &game,
                          const std::string &system,
                          const std::function<std::string(const std::string &name)> &read);

} // namespace hui::orion
