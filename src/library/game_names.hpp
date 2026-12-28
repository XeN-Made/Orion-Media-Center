// ORION Media Center - What a game's file name says: the game, its version, its disc.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// No-Intro, Redump, TOSEC and GoodTools name a file after its game and put
// what sets it apart from the game's other files behind that, in tags:
// "Quiet Bay (USA) (Disc 2).chd", "Comet Post (J) [T+Eng].gb".

#pragma once

#include "library/library.hpp"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace hui::library
{

// The game alone. "Comet Post (UE) (M3) [!].gba" -> "Comet Post";
// "3055 - Quiet Bay (U)(Kiln).nds" -> "Quiet Bay". A number in front that can
// be a year is the title's own ("1987 - Quiet Bay.nes"), but not on the systems
// whose sets are numbered like that.
std::string rom_display_name(std::string_view file, std::string_view system = {});

// Which of a game's discs, tapes or sides a file is (Title::rom, which names
// the file in an archive too): "disc2" for "Fen (Disc 2).chd",
// "Fen [Disc2of4].cue" and "Fen (CD2)/disc.gdi", "disc1side2" for
// "Fen (Disk 1 of 2 Side B).adf". Empty where nothing says.
std::string game_part(const std::string &rom);

// The tags that say so, as the name has them, when it is not the first one:
// "(Disc 2)". Empty for a first disc, and for a game that is one file.
std::string later_part(std::string_view name);

// Full ROM sets hold many files of one game: bad dumps ([b1]), overdumps
// ([o1]), hacks ([h1], (Hack)), pirates ([p1]), trainers ([t1]), fixes
// ([f1]), alternates ([a1]), translations ([T+Eng]), betas and demos, other
// regions. How good a file is by those marks, GoodTools' and No-Intro's:
// higher is better, a verified dump ([!]) from (USA) or (World) best.
int version_score(std::string_view file);

// Of the games launcher starts, one file per game (its system's tab and its
// name; each disc or side its own, game_part): the best by version_score, then
// the shorter name. Returns how many were left out.
int keep_best_versions(std::vector<Title> &roms, const std::string &launcher);

// Gives the games from `first` on names that tell them from the others on
// their system's tab. Where several have one name (a game's discs, and its
// versions when every one is shown) each says what its file does and the
// others' do not: "Quiet Bay (Disc 1)", "Comet Post (Europe)". A disc after the
// first says so where it is alone, too.
void tell_apart(std::vector<Title> *titles, std::size_t first = 0);

} // namespace hui::library
