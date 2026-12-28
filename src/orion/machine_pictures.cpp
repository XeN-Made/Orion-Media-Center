// ORION Media Center - Machine pictures: which machine plays a system's games.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/machine_pictures.hpp"

#include "library/medium_shapes.hpp"

namespace hui::orion
{

namespace
{

struct Known
{
    std::string_view system; // the name, or how it begins
    std::string_view key;
};

// By the libretro database's names. The first that fits: "Nintendo - Wii U"
// stands before "Nintendo - Wii", which it also begins with.
constexpr Known kKnown[] = {
    {"Nintendo - Nintendo Entertainment System", "nes"},
    {"Nintendo - Family Computer Disk System", "famicomdisk"},
    {"Nintendo - Super Nintendo Entertainment System", "snes"},
    {"Nintendo - Satellaview", "snes"},
    {"Nintendo - Sufami Turbo", "snes"},
    {"Nintendo - Nintendo 64", "n64"},
    {"Nintendo - GameCube", "gamecube"},
    {"Nintendo - Wii U", "wiiu"},
    {"Nintendo - Wii", "wii"},
    {"Nintendo - Switch 2", "switch2"},
    {"Nintendo - Switch", "switch"},
    {"Nintendo - Game Boy Advance", "gba"},
    {"Nintendo - e-Reader", "gba"},
    {"Nintendo - Game Boy Color", "gbc"},
    {"Nintendo - Game Boy", "gameboy"},
    {"Nintendo - Virtual Boy", "virtualboy"},
    {"Nintendo - Pokemon Mini", "pokemini"},
    {"Nintendo - Nintendo DS", "ds"},
    {"Nintendo - Nintendo 3DS", "n3ds"},
    {"Nintendo - New Nintendo 3DS", "n3ds"},
    {"Handheld Electronic Game", "gamewatch"},
    {"Sony - PlayStation Portable", "psp"},
    {"Sony - PlayStation Vita", "vita"},
    {"Sony - PlayStation 2", "ps2"},
    {"Sony - PlayStation 3", "ps3"},
    {"Sony - PlayStation 4", "ps4"},
    {"Sony - PlayStation", "ps1"},
    {"Microsoft - Xbox 360", "xbox360"},
    {"Microsoft - Xbox", "xbox"},
    {"Microsoft - MSX", "msx"},
    {"Sega - SG-1000", "sg1000"},
    {"Sega - Master System - Mark III", "mastersystem"},
    {"Sega - Game Gear", "gamegear"},
    {"Sega - Mega Drive - Genesis", "genesis"},
    {"Sega - Mega-CD - Sega CD", "segacd"},
    {"Sega - 32X", "s32x"},
    {"Sega - Saturn", "saturn"},
    {"Sega - Dreamcast", "dreamcast"},
    {"Sega - Naomi", "arcade"},
    {"Sega - ST-V", "arcade"},
    {"NEC - PC Engine CD - TurboGrafx-CD", "pcduo"},
    {"NEC - PC Engine SuperGrafx", "pcengine"},
    {"NEC - PC Engine - TurboGrafx 16", "turbografx"},
    {"NEC - PC-FX", "pcfx"},
    {"SNK - Neo Geo Pocket", "ngpc"},
    {"SNK - Neo Geo CD", "neogeocd"},
    {"SNK - Neo Geo", "neogeo"},
    {"FBNeo - Arcade Games", "arcade"},
    {"MAME", "arcade"},
    {"Atomiswave", "arcade"},
    {"The 3DO Company - 3DO", "threedo"},
    {"Bandai - WonderSwan", "wonderswan"},
    {"Commodore - Amiga", "amiga"},
    {"Commodore - CD32", "cd32"},
    {"Commodore - CDTV", "cdtv"},
    {"Commodore - ", "c64"}, // and its sisters, which were made to look like it
    {"Atari - 2600", "atari2600"},
    {"Atari - 5200", "atari5200"},
    {"Atari - 7800", "atari7800"},
    {"Atari - Jaguar CD", "anydisc"},
    {"Atari - Jaguar", "jaguar"},
    {"Atari - Lynx", "lynx"},
    {"Atari - ST", "atarist"},
    {"Sinclair - ZX", "spectrum"},
    {"Amstrad - CPC", "cpc"},
    {"Sharp - X68000", "x68000"},
    {"Coleco - ColecoVision", "coleco"},
    {"Mattel - Intellivision", "intellivision"},
    {"Magnavox - Odyssey2", "odyssey2"},
    {"Philips - Videopac", "odyssey2"},
    {"Philips - CD-i", "cdi"},
    {"GCE - Vectrex", "vectrex"},
    {"Fairchild - Channel F", "channelf"},
    {"Watara - Supervision", "supervision"},
    {"Epoch - Super Cassette Vision", "scv"},
};

// Handhelds without a picture of their own.
constexpr std::string_view kHandhelds[] = {
    "GamePark",
    "Tiger - Game.com",
    "Welback - Mega Duck",
    "Bit Corporation - Gamate",
    "Hartung - Game Master",
    "Mobile",
    "Arduboy",
    "Handheld",
};

} // namespace

const MachinePicture *machine_picture(std::string_view key)
{
    for (const MachinePicture &machine : machine_pictures())
    {
        if (machine.key == key)
            return &machine;
    }
    return nullptr;
}

std::string_view machine_of(std::string_view system)
{
    if (system.empty())
        return "ps5";
    for (const Known &known : kKnown)
    {
        if (system.starts_with(known.system))
            return known.key;
    }
    for (const std::string_view handheld : kHandhelds)
    {
        if (system.starts_with(handheld))
            return "anyhandheld";
    }
    switch (library::medium_shape_of(system).kind)
    {
    case library::MediumKind::disc:
        return "anydisc";
    case library::MediumKind::disk:
        return "pc";
    case library::MediumKind::board:
        return "arcade";
    default:
        return "anyconsole";
    }
}

} // namespace hui::orion
