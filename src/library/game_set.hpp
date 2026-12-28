// ORION Media Center - A game that is a folder on its server: the list ORION keeps of its files.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace hui::library
{

// A game that RomM keeps as a folder comes as its files (orion/romm_copy.hpp),
// into a folder of its name, and ORION writes a list of them beside that:
// "Vale.m3u" beside "Vale/". The list is the game here. It is an .m3u of the
// game's discs, as RetroArch's cores read one. What goes with them is in it as
// remarks, which they pass over: so all of the game is deleted with it, and
// every emulator is given the file of it that it takes.
struct GameSet
{
    // From the list's own folder on ("Vale/Vale (Disc 1).cue").
    std::vector<std::string> starts; // the discs in order, or what else the game starts from
    std::vector<std::string> others; // the discs' tracks, and the rest
};

// The folder beside a list that its files are in: "Vale" for "/x/Vale.m3u".
// What an .m3u cannot hold of a name is an underscore there.
std::string set_folder(std::string_view list);
// A name as a list can hold it: no line's end in it, nor the bar that a line's
// file ends at, nor a PC's slash, nor a space at its end.
std::string set_name(std::string_view name);

// The text of such a list.
std::string set_text(const GameSet &set);
// What a list of this name says, text being what is in it. False for one that
// ORION did not write. Only what is in the game's own folder is taken from it.
bool parse_set(std::string_view list, std::string_view text, GameSet *set);
// The same from its file; null for any other file.
std::shared_ptr<const GameSet> read_set(const std::string &list);

// Every file of such a game, as it is on the drive: those it starts from first.
std::vector<std::string> set_files(const std::string &list, const GameSet &set);
// What a game is known by (its disc's ID): its file, or, set being what such a
// list says, the first of the files that it starts from.
std::string first_file(const std::string &file, const GameSet *set);
// Whether a server's game is such a one, going by where it comes from (the
// ZIP of its folder) and where it is kept: here or not yet.
bool is_folder_on_server(std::string_view file, std::string_view remote);

// What a program that takes the endings takes() says is given to start the
// game: the list where it reads lists and the game is on discs; else the first
// of the files that it takes. Empty where it takes none of them.
std::string set_start(const std::string &list, const GameSet &set,
                      const std::function<bool(const std::string &ending)> &takes);

} // namespace hui::library
