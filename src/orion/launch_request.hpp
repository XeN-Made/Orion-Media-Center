// ORION Media Center - What the launch helper is asked to start, each emulator its own way.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// ORION does not start a title itself: it writes a request and sends the
// launch helper to the console's ELF loader (payload/launcher/main.c reads
// the request and describes every line of it). The first line is the title to
// start; for a game an emulator plays, that is the emulator. Then come the
// emulator's arguments, one a line, and the lines the helper carries out
// itself: @install puts a file ORION staged where the emulator reads it,
// @name is what the player calls it, @return brings ORION back when the game
// closes, @notify says so on the console, @record keeps how long it was
// played.
//
//   orion::LaunchWish wish;
//   wish.title_id = title.id;
//   wish.title_name = title.name;
//   wish.app = player.app; // nullptr for a console title
//   wish.rom = player.rom;
//   wish.state_dir = state_dir;
//   const std::string request = orion::launch_request(wish);
//
// What a wrong line costs is a game that does not start, on every console at
// once: the tests keep each emulator's request as its launcher reads it.
#pragma once

#include "library/library.hpp"

#include <string>
#include <vector>

namespace hui::orion
{

struct LaunchWish
{
    std::string title_id;   // the title asked for: a console title, or a game
    std::string title_name; // as the player knows it
    // The emulator that plays a game, and the game's file as that emulator
    // sees it. No emulator: a console title, started by its ID.
    const library::EmulatorApp *app = nullptr;
    std::string rom;
    // For one that is told the game by a note: what it says
    // (library::start_note). ORION has staged it (staged_note).
    std::string note;
    std::string state_dir;        // ORION's own folder, where it stages files
    bool return_on_close = false; // the player wants ORION back afterwards
    std::string self;             // ORION's own title ID; empty when not known
    std::string self_path;        // ORION's folder as the helper sees it, or empty
};

// The files ORION writes in its own folder for the helper to install: an
// emulator's launcher cannot read what ORION writes in the emulator's folder
// before it decides, and the notes' places are out of ORION's reach.
std::string staged_retroarch_args(const std::string &state_dir);
std::string staged_retroarch_test_run(const std::string &state_dir);
std::string staged_retroarch_continue(const std::string &state_dir);
std::string staged_note(const std::string &state_dir, const library::EmulatorApp &app);

// The request for this start.
std::string launch_request(const LaunchWish &wish);

// The files of these emulators that a start changed and that nobody put back,
// as the console went off before the game was closed: a line each for the
// helper, which ORION asks as it opens. Nothing, as a rule.
std::string put_back_request(const std::vector<library::EmulatorApp> &apps,
                             const std::string &state_dir);

} // namespace hui::orion
