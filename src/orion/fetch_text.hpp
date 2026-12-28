// ORION Media Center - What is being brought to the console, and from where, in words.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <string>

namespace hui::orion
{

// What a download (FileDownload, orion/romm.hpp) brings. The library lists a
// game of a network drive as it lists one of RomM's, and a game's save comes
// the same way too: with one sentence for all of them, a game off a drive
// came "from RomM", and a save was a game "downloaded".
enum class Fetch : std::uint8_t
{
    romm_game,
    drive_game, // from a network drive (orion/shares.hpp)
    romm_save,  // the game's save on RomM, before the game starts
    romm_state, // its save state there, for Continue
};

// A game's, by the address the library lists it with (Title::remote).
Fetch fetch_of(const std::string &remote);

// While it comes, for the note, the status line and Activity: "Downloading
// Moon Garden from RomM…" as it starts, then with how much has come (so_far),
// "Downloading Moon Garden from RomM  ·  12 MB". A save is small: it is
// named, not counted.
std::string fetching_text(Fetch what, const std::string &name, const std::string &so_far = {});

// Once it has ended: that it is here, or, with an error, that it is not and
// why.
std::string fetched_text(Fetch what, const std::string &name, const std::string &error);

// The games picked on RomM's screen, once the last of them has ended: how many
// are here. When some are not (missing), it says where each one's reason is
// kept, since a game's own note goes as soon as the next one starts. Empty for
// a game picked alone that did not come: its own note stays, and says why.
std::string picked_text(int here, int missing);

} // namespace hui::orion
