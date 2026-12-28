// ORION Media Center - Saves between RomM and RetroArch: which save, and where RetroArch keeps it.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "orion/romm.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace hui::orion
{

// RetroArch names a game's saves after its file, without the extension:
// "Moon Garden (USA).gba" saves as "Moon Garden (USA).srm" and "Moon Garden
// (USA).state1". Of a game inside an archive ("Set.zip#Moon Garden.gba") that
// is the file in it, whatever the archive is called.
std::string retroarch_stem(std::string_view rom);

// "mgba_libretro.so" as RomM names the emulator a save came from: "mgba".
std::string retroarch_core_key(std::string_view core_file);

// RomM's id for a game it lists, from the game's download address
// (".../api/roms/1234/content/..."); 0 when it is none.
long long romm_id_from_url(std::string_view url);

// RomM's games by their file names (lowercase), for a game the console has
// under the same name.
std::unordered_map<std::string, long long> romm_ids_by_file(const std::vector<RommGame> &games);

// The RetroArch core a game is played with, as its saves are told by.
struct SaveCore
{
    std::string file;   // "mednafen_psx_hw_libretro.so"
    std::string name;   // in RetroArch, and its folder of saves there: "Beetle PSX HW"
    std::string system; // the game's: "Sony - PlayStation"
};

// What a core puts behind a game's name for its save: ".srm" for most, ".dsv"
// for DeSmuME's. Empty for one that keeps none under that name alone.
std::string_view core_save_ending(const SaveCore &core);

// The newest save of a game that this core can read, one of its own before
// another's; nullptr when there is none. RomM keeps every file of a game as a
// save by itself, also its clock (.rtc) or the ZIP of a folder.
const RommSave *latest_romm_save(const std::vector<RommSave> &saves, long long rom_id,
                                 const SaveCore &core);
// The newest state of a game that this core made: another's does not load.
const RommSave *latest_romm_state(const std::vector<RommSave> &saves, long long rom_id,
                                  const SaveCore &core);

// Where a save's or a state's content is downloaded from.
std::string romm_save_content_url(const std::string &base, const RommSave &save);

// A save on its way to <target> is <target>.orion-new, and the one that was
// there before it <target>.orion-backup.
constexpr const char *kSaveComing = ".orion-new";
constexpr const char *kSaveBefore = ".orion-backup";

// When the console's own save was written (seconds since 1970); 0 when there
// is none. One that an ORION before 01.301 put aside, and was closed before
// the other came, is put back first: a game never starts without the save it
// had.
std::int64_t own_save_written(const std::string &target);

// Whether RomM's save came to that place before, or a newer one of RomM's did:
// ORION keeps which came last (<state_dir>/romm-brought.tsv). A console whose
// clock is behind dates its own saves before the one it took, and that one took
// the place of what was played since at every start.
bool came_before(const std::string &state_dir, const std::string &target, const RommSave &save);

struct PlacedSave
{
    std::string error; // why it could not take its place, with everything as it was
    // It is the very one that came last, which RomM only dates anew (it does
    // when it reads its folders again): the console's own stays.
    bool same = false;
};
// The save (or the state) that has come takes the place of the console's own,
// in the form the core of that place reads. The console's own is kept beside
// it; what came from RomM and was not played since is not, so that it does not
// push out what was.
PlacedSave put_save_in_place(const std::string &state_dir, const std::string &target,
                             const RommSave &save);

// A Nintendo DS save without the mark that DeSmuME writes behind it; any other
// bytes as they are.
std::string_view without_desmume_mark(std::string_view bytes);

// The newest of a game's save states in a folder (<stem>.state, .state1...,
// .state.auto), or empty. The pictures RetroArch can keep beside them
// (<stem>.state1.png) are none.
std::string newest_state(const std::string &folder, const std::string &stem);

} // namespace hui::orion
