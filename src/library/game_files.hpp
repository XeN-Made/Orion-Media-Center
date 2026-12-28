// ORION Media Center - A game's files: a sheet with its tracks, a list of discs, a whole folder.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace hui::library
{

// Most games are one file. A disc dumped track by track is several: its
// tracks, and a sheet (.cue, .gdi) that says how they make up the disc. A
// .ccd goes with the .img and the .sub of its name, an .mds with its .mdf. An
// emulator is given the sheet and finds the others beside it: so the sheet is
// the game, and what it names is no game of its own and goes wherever the
// game goes.
//
// An .m3u lists the discs of one game, and is a game beside them: RetroArch
// names a save after the file it was started with, so what was saved from
// "Vale (Disc 1).chd" is not found by starting "Vale.m3u". Each of the discs
// stays a game of its own.

// A sheet is a few lines of text: no more of one is read.
inline constexpr std::size_t kSheetLimit = 64u << 10;

// Whether a game's file is a disc's sheet: a .cue, .gdi, .ccd or .mds.
bool is_sheet(std::string_view file);
// Whether a game's file names others that the game is in (a disc's sheet, an
// .m3u): how large it is takes reading that file.
bool in_several_files(std::string_view file);

// A file that a sheet or a list names, from its own folder on, as it is
// spelled there but for the "/" between folders.
struct NamedFile
{
    std::string name;
    bool needed = true; // not: the disc plays without it (a .sub)
};
// What a sheet or a list names, text being what is in it (a .ccd and an .mds
// go with what has their own name). A path on the PC it was made on gives
// the name at its end, as the emulators read it. None for any other file.
std::vector<NamedFile> files_named(std::string_view file, std::string_view text);
// Whether such a name is a file in that folder or one below it, and not
// somewhere else ("/mnt/usb0/a.bin", "../a.bin").
bool stays_below(std::string_view name);

// Which files of a folder are part of a disc whose sheet is there too: for
// each of the names the place of its sheet, or -1. fits(file, sheet), by
// their places, can refuse one (an emulator that takes the image only).
//
// The names tell it for nearly every set: an image has its sheet's name
// ("Quiet Bay.bin"), a track the name and a number ("Quiet Bay (Track
// 2).bin"). What they do not explain is looked for in the sheets that have no
// file by then, read(name) being a sheet's text; only in those, since each
// takes a hard disk a moment. With no way to read them (a network drive, of
// which ORION has the names) a track goes with such a sheet where the two are
// of a game of one name, or where it has no other name ("track02.raw").
std::vector<int>
sheets_of_tracks(const std::vector<std::string> &names,
                 const std::function<bool(std::size_t file, std::size_t sheet)> &fits,
                 const std::function<std::string(const std::string &sheet)> &read = {});

// The other files of a game whose file is a sheet: a .cue's and a .gdi's
// tracks (the sheet names them), a .ccd's .img and .sub, an .mds's .mdf. The
// sheet is a few hundred bytes; these are the disc. Only regular files in
// the sheet's own folder, by the name the sheet gives: one named with
// folders is somewhere else (but for a path on the PC the sheet was made
// on, of which the name is used), and one another sheet in the folder names
// too is that game's as well. The image of a sheet that names another one
// (image_beside) goes with it. Empty for any other file.
std::vector<std::string> companion_files(const std::string &file);
// All that came with a game which ORION copied off a network drive itself
// (orion/share_copy.hpp), the files that are named first at the front: what
// its sheet names, in folders below it too, and of a list the discs with all
// that is theirs. (The discs of a list the player keeps are games of their
// own and stay when it goes.) Not what another sheet or list there names.
std::vector<std::string> copied_with(const std::string &file);
// A disc's image often gets a name of the player's while the sheet beside it
// goes on naming the old one, which no emulator finds. The image that has
// the .cue's own name then: what the game starts from. Empty where the sheet
// has its files, and where there is no such image.
std::string image_beside(const std::string &sheet);

// The folder a game is, where it is one and its file only what starts it: a
// PS3 disc's (<game>/PS3_GAME/PARAM.SFO), an unpacked Wii U game's
// (<game>/code/<name>.rpx) or one kept as its title.tmd and what that lists,
// an unpacked Switch 2 game's (<game>/exefs/main, or <game>/base/exefs/main),
// an extracted Xbox 360 game's (default.xex), and the title ID folder of a
// digital one (<title ID>/00007000/<package>, or 000D0000). Empty for every
// other game.
std::string game_folder(const std::string &file);
// How large a game is, by its files: its own, with the tracks or images a
// sheet names, or every disc of an .m3u. 0 where that says nothing: the file
// is not here, or the game is a folder, which takes a walk through all of it.
std::uint64_t game_bytes(const std::string &file);

// The folders a file was in, from its own up to `top` (which stays, and ends
// in a slash), as far as they are empty: they are removed, up to the first
// that is not. No file goes with them.
void remove_empty_folders(const std::string &file, const std::string &top);

// Erases a game's file, with its companions: those first, from the last on, so
// a game that could not be erased whole is still listed and can be removed
// again. Only regular files, and the folders below the game's own that this
// left empty.
struct Erased
{
    int files = 0;      // how many are gone
    std::string failed; // the one that could not be erased; empty when all are
    int error = 0;      // its errno
};
Erased erase_game(const std::string &file, const std::vector<std::string> &companions);

} // namespace hui::library
