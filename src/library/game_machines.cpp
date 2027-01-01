// ORION Media Center - The consoles a PS5 title can be shown as a game of.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/game_machines.hpp"

#include <algorithm>

namespace hui::library
{

namespace
{

constexpr GameMachine kMachines[] = {
    {"Nintendo - Nintendo Entertainment System", "NES", "Nintendo"},
    {"Nintendo - Super Nintendo Entertainment System", "Super NES", "Nintendo"},
    {"Nintendo - Nintendo 64", "Nintendo 64", "Nintendo"},
    {"Nintendo - GameCube", "GameCube", "Nintendo"},
    {"Nintendo - Wii", "Wii", "Nintendo"},
    {"Nintendo - Wii U", "Wii U", "Nintendo"},
    {"Nintendo - Switch", "Switch", "Nintendo"},
    {"Nintendo - Switch 2", "Switch 2", "Nintendo"},
    {"Nintendo - Game Boy", "Game Boy", "Nintendo"},
    {"Nintendo - Game Boy Color", "Game Boy Color", "Nintendo"},
    {"Nintendo - Game Boy Advance", "Game Boy Advance", "Nintendo"},
    {"Nintendo - Nintendo DS", "Nintendo DS", "Nintendo"},
    {"Nintendo - Nintendo 3DS", "Nintendo 3DS", "Nintendo"},
    {"Nintendo - Virtual Boy", "Virtual Boy", "Nintendo"},
    {"Nintendo - Family Computer Disk System", "Famicom Disk System", "Nintendo"},
    {"Nintendo - Pokemon Mini", "Pokemon Mini", "Nintendo"},
    {"Sony - PlayStation", "PlayStation", "Sony"},
    {"Sony - PlayStation 2", "PlayStation 2", "Sony"},
    {"Sony - PlayStation 3", "PlayStation 3", "Sony"},
    {"Sony - PlayStation Portable", "PSP", "Sony"},
    {"Sony - PlayStation Vita", "PS Vita", "Sony"},
    {"Microsoft - Xbox", "Xbox", "Microsoft"},
    {"Microsoft - Xbox 360", "Xbox 360", "Microsoft"},
    {"Microsoft - MSX", "MSX", "Microsoft"},
    {"Sega - Mega Drive - Genesis", "Mega Drive / Genesis", "Sega"},
    {"Sega - Saturn", "Saturn", "Sega"},
    {"Sega - Dreamcast", "Dreamcast", "Sega"},
    {"Sega - Mega-CD - Sega CD", "Mega-CD / Sega CD", "Sega"},
    {"Sega - 32X", "32X", "Sega"},
    {"Sega - Master System - Mark III", "Master System", "Sega"},
    {"Sega - Game Gear", "Game Gear", "Sega"},
    {"Sega - SG-1000", "SG-1000", "Sega"},
    {"Atari - 2600", "Atari 2600", "Atari"},
    {"Atari - 5200", "Atari 5200", "Atari"},
    {"Atari - 7800", "Atari 7800", "Atari"},
    {"Atari - Jaguar", "Jaguar", "Atari"},
    {"Atari - Lynx", "Lynx", "Atari"},
    {"Atari - ST", "Atari ST", "Atari"},
    {"NEC - PC Engine - TurboGrafx 16", "PC Engine / TurboGrafx-16", "NEC"},
    {"NEC - PC Engine CD - TurboGrafx-CD", "PC Engine CD", "NEC"},
    {"NEC - PC Engine SuperGrafx", "SuperGrafx", "NEC"},
    {"NEC - PC-FX", "PC-FX", "NEC"},
    {"SNK - Neo Geo", "Neo Geo", "SNK"},
    {"SNK - Neo Geo CD", "Neo Geo CD", "SNK"},
    {"SNK - Neo Geo Pocket Color", "Neo Geo Pocket Color", "SNK"},
    {"Commodore - 64", "Commodore 64", "Commodore"},
    {"Commodore - Amiga", "Amiga", "Commodore"},
    {"Commodore - CD32", "Amiga CD32", "Commodore"},
    {"FBNeo - Arcade Games", "Arcade", ""},
    {"The 3DO Company - 3DO", "3DO", ""},
    {"Philips - CD-i", "CD-i", ""},
    {"Bandai - WonderSwan Color", "WonderSwan Color", ""},
    {"Coleco - ColecoVision", "ColecoVision", ""},
    {"Mattel - Intellivision", "Intellivision", ""},
    {"GCE - Vectrex", "Vectrex", ""},
    {"Sinclair - ZX Spectrum", "ZX Spectrum", ""},
    {"Amstrad - CPC", "Amstrad CPC", ""},
    {"Sharp - X68000", "X68000", ""},
};

} // namespace

std::span<const GameMachine> game_machines()
{
    return kMachines;
}

const GameMachine *game_machine(std::string_view system)
{
    const auto *const found =
        std::find_if(std::begin(kMachines), std::end(kMachines),
                     [system](const GameMachine &machine) { return machine.system == system; });
    return found == std::end(kMachines) ? nullptr : found;
}

std::vector<std::string_view> machine_makers()
{
    std::vector<std::string_view> makers;
    for (const GameMachine &machine : kMachines)
    {
        if (makers.empty() || makers.back() != machine.maker)
            makers.push_back(machine.maker);
    }
    return makers;
}

const std::string &look_system(const Title &title)
{
    return title.is_rom() ? title.system : title.made_for;
}

int apply_machines(Library &library, const TitleNotes &machines)
{
    int changed = 0;
    for (Title &title : library.titles)
    {
        if (title.is_rom())
            continue;
        const std::string &chosen = machines.of(title.id);
        const std::string wanted = game_machine(chosen) != nullptr ? chosen : std::string();
        if (title.made_for == wanted)
            continue;
        title.made_for = wanted;
        ++changed;
    }
    return changed;
}

} // namespace hui::library
