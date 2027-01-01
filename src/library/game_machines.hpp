// ORION Media Center - The consoles a PS5 title can be shown as a game of.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A game rebuilt for the PS5 is a PS5 title to the console and starts as one,
// but it was made for another: its player says which (a title's menu,
// Console…), and it has that one's case, disc or cartridge, and machine in the
// launch scene. That is Title::made_for, apart from Title::system, which says
// what a game for an emulator is played with.
//
//   if (const library::GameMachine *machine = library::game_machine(title.made_for))
//       item.shortcut = machine->name;

#pragma once

#include "library/library.hpp"

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace hui::library
{

struct GameMachine
{
    std::string_view system; // the libretro database name, as case_shape_of takes it
    std::string_view name;   // "GameCube"
    std::string_view maker;  // "Nintendo"; empty for those with few
};

// In the order they are offered, a maker's together.
std::span<const GameMachine> game_machines();
// The one of this system; null when it is none of them.
const GameMachine *game_machine(std::string_view system);
// The makers, in order; the empty one, for all others, last.
std::vector<std::string_view> machine_makers();

// The system a title looks like a game of: its own, or the one it was made
// for. Empty for one that looks like the PS5 or PS4 title it is.
const std::string &look_system(const Title &title);

// The consoles the player chose for titles (by title ID). A game for an
// emulator keeps its system's. Returns how many titles changed.
int apply_machines(Library &library, const TitleNotes &machines);

} // namespace hui::library
