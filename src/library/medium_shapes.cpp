// ORION Media Center - Medium shapes: what each system's games are on, in millimetres.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/medium_shapes.hpp"

#include <algorithm>
#include <iterator>

namespace hui::library
{

namespace
{

using Label = MediumShape::Label;

MediumShape disc(float across = 120.0f)
{
    MediumShape shape;
    shape.width = across;
    shape.height = across;
    return shape;
}

// How thick each kind is, unless a system's own says otherwise.
float usual_depth(MediumKind kind)
{
    switch (kind)
    {
    case MediumKind::disc:
        return 1.2f;
    case MediumKind::umd:
        return 4.2f;
    case MediumKind::cartridge:
        return 17.0f;
    case MediumKind::card:
        return 3.4f;
    case MediumKind::disk:
        return 3.3f;
    case MediumKind::soft_disk:
        return 1.6f;
    case MediumKind::quick_disk:
        return 4.0f;
    case MediumKind::tape:
        return 12.0f;
    case MediumKind::board:
        return 22.0f;
    }
    return 1.2f;
}

MediumShape made(MediumKind kind, float width, float height, std::uint32_t plastic, float corner,
                 const Label &label, Moulding moulding = Moulding::plain, float depth = 0.0f)
{
    MediumShape shape;
    shape.kind = kind;
    shape.depth = depth > 0.0f ? depth : usual_depth(kind);
    shape.moulding = moulding;
    shape.width = width;
    shape.height = height;
    shape.plastic = plastic;
    shape.corner = corner;
    shape.label = label;
    return shape;
}

struct Known
{
    std::string_view system;
    MediumShape shape;
};

} // namespace

MediumShape medium_shape_of(std::string_view system)
{
    constexpr MediumKind kCartridge = MediumKind::cartridge;
    constexpr MediumKind kCard = MediumKind::card;
    // As sold in North America where that differs, else in Japan.
    static const Known kKnown[] = {
        {"Nintendo - GameCube", disc(80.0f)},
        {"Sony - PlayStation Portable",
         made(MediumKind::umd, 65.0f, 64.0f, 0xd6d9df, 4.0f, {0.08f, 0.08f, 0.84f, 0.84f})},
        {"Sony - PlayStation Vita",
         made(kCard, 22.0f, 31.0f, 0x17181c, 1.6f, {0.08f, 0.08f, 0.84f, 0.7f})},
        {"Nintendo - Switch",
         made(kCard, 21.0f, 31.0f, 0x1b1c20, 1.4f, {0.08f, 0.07f, 0.84f, 0.71f})},
        {"Nintendo - Switch 2",
         made(kCard, 21.0f, 31.0f, 0xa81f2a, 1.4f, {0.08f, 0.07f, 0.84f, 0.71f})},
        {"Nintendo - Nintendo DS",
         made(kCard, 33.0f, 35.0f, 0x34363c, 1.6f, {0.08f, 0.07f, 0.84f, 0.67f})},
        {"Nintendo - Nintendo 3DS",
         made(kCard, 33.0f, 35.0f, 0xdadce1, 1.6f, {0.08f, 0.07f, 0.84f, 0.67f})},
        {"Nintendo - Nintendo Entertainment System",
         made(kCartridge, 120.0f, 133.0f, 0xa3a3a8, 2.0f, {0.37f, 0.05f, 0.47f, 0.66f},
              Moulding::ribbed_left)},
        {"Nintendo - Family Computer Disk System",
         made(MediumKind::quick_disk, 76.0f, 90.0f, 0xe3b62f, 2.0f, {0.09f, 0.6f, 0.82f, 0.32f})},
        {"Nintendo - Super Nintendo Entertainment System",
         made(kCartridge, 136.0f, 88.0f, 0xc3c2cb, 4.0f, {0.2f, 0.09f, 0.6f, 0.58f},
              Moulding::ribbed, 20.0f)},
        {"Nintendo - Nintendo 64", made(kCartridge, 116.0f, 75.0f, 0x85868c, 18.0f,
                                        {0.25f, 0.13f, 0.5f, 0.64f}, Moulding::shoulders, 19.0f)},
        {"Nintendo - Game Boy", made(kCartridge, 57.0f, 65.0f, 0xb0afb4, 2.0f,
                                     {0.12f, 0.29f, 0.76f, 0.58f}, Moulding::name_above, 7.6f)},
        {"Nintendo - Game Boy Color",
         made(kCartridge, 57.0f, 65.0f, 0x33343a, 2.0f, {0.12f, 0.29f, 0.76f, 0.58f},
              Moulding::name_above, 7.6f)},
        {"Nintendo - Game Boy Advance",
         made(kCartridge, 57.5f, 35.5f, 0x4a4d53, 2.0f, {0.065f, 0.105f, 0.87f, 0.67f},
              Moulding::name_below, 7.6f)},
        {"Nintendo - Virtual Boy", made(kCartridge, 68.0f, 65.0f, 0x1f2025, 3.0f,
                                        {0.12f, 0.19f, 0.76f, 0.56f}, Moulding::lip, 7.0f)},
        {"Nintendo - Pokemon Mini", made(kCartridge, 30.0f, 29.5f, 0xc7cbd3, 3.0f,
                                         {0.12f, 0.2f, 0.76f, 0.58f}, Moulding::lip, 6.0f)},
        {"Sega - Mega Drive - Genesis", made(kCartridge, 114.0f, 77.0f, 0x1d1e23, 9.0f,
                                             {0.13f, 0.08f, 0.74f, 0.6f}, Moulding::shoulders)},
        {"Sega - 32X", made(kCartridge, 114.0f, 75.0f, 0x1d1e23, 5.0f, {0.13f, 0.1f, 0.74f, 0.58f},
                            Moulding::ribbed)},
        {"Sega - Master System - Mark III", made(kCartridge, 108.0f, 73.0f, 0x1b1c20, 2.0f,
                                                 {0.13f, 0.09f, 0.74f, 0.54f}, Moulding::ribbed)},
        {"Sega - SG-1000", made(kCartridge, 108.0f, 125.0f, 0x202126, 3.0f,
                                {0.08f, 0.4f, 0.84f, 0.48f}, Moulding::lip)},
        {"Sega - Game Gear", made(kCartridge, 67.0f, 68.0f, 0x1d1e23, 4.0f,
                                  {0.12f, 0.2f, 0.76f, 0.6f}, Moulding::lip, 9.0f)},
        {"Sega - Naomi", made(kCartridge, 150.0f, 105.0f, 0x44474f, 3.0f,
                              {0.14f, 0.12f, 0.72f, 0.56f}, Moulding::ribbed, 32.0f)},
        {"NEC - PC Engine - TurboGrafx 16",
         made(kCard, 54.0f, 85.0f, 0xe9eaee, 3.0f, {0.05f, 0.31f, 0.9f, 0.66f})},
        {"NEC - PC Engine SuperGrafx",
         made(kCard, 54.0f, 85.0f, 0xe9eaee, 3.0f, {0.05f, 0.31f, 0.9f, 0.66f})},
        {"NEC - PC-FX", disc()},
        {"SNK - Neo Geo Pocket", made(kCartridge, 46.0f, 42.0f, 0x2b2d33, 3.0f,
                                      {0.11f, 0.18f, 0.78f, 0.56f}, Moulding::lip, 6.5f)},
        {"SNK - Neo Geo Pocket Color", made(kCartridge, 46.0f, 42.0f, 0x2b2d33, 3.0f,
                                            {0.11f, 0.18f, 0.78f, 0.56f}, Moulding::lip, 6.5f)},
        {"Bandai - WonderSwan", made(kCartridge, 64.0f, 39.0f, 0x6b7080, 2.0f,
                                     {0.1f, 0.11f, 0.8f, 0.58f}, Moulding::name_below, 6.0f)},
        {"Bandai - WonderSwan Color", made(kCartridge, 64.0f, 39.0f, 0x4f5464, 2.0f,
                                           {0.1f, 0.11f, 0.8f, 0.58f}, Moulding::name_below, 6.0f)},
        {"The 3DO Company - 3DO", disc()},
        {"Sega - Saturn", disc()},
        {"Sega - Dreamcast", disc()},
        {"Commodore - 64",
         made(MediumKind::soft_disk, 133.0f, 133.0f, 0x17181c, 1.5f, {0.06f, 0.05f, 0.7f, 0.22f})},
        {"Commodore - Amiga",
         made(MediumKind::disk, 90.0f, 94.0f, 0x2c3a5e, 2.5f, {0.09f, 0.42f, 0.82f, 0.58f})},
        {"Atari - ST",
         made(MediumKind::disk, 90.0f, 94.0f, 0x3a3d45, 2.5f, {0.09f, 0.42f, 0.82f, 0.58f})},
        {"DOS", made(MediumKind::disk, 90.0f, 94.0f, 0x26282e, 2.5f, {0.09f, 0.42f, 0.82f, 0.58f})},
        {"ScummVM",
         made(MediumKind::disk, 90.0f, 94.0f, 0x26282e, 2.5f, {0.09f, 0.42f, 0.82f, 0.58f})},
        {"Sinclair - ZX Spectrum",
         made(MediumKind::tape, 100.0f, 64.0f, 0x24262c, 3.0f, {0.07f, 0.08f, 0.86f, 0.62f})},
        // A three-inch disk: a hub in its middle, like the one above.
        {"Amstrad - CPC",
         made(MediumKind::quick_disk, 80.0f, 100.0f, 0x33353c, 2.5f, {0.09f, 0.6f, 0.82f, 0.32f})},
        {"Atari - 2600", made(kCartridge, 82.0f, 98.0f, 0x1d1e22, 2.0f, {0.1f, 0.1f, 0.8f, 0.6f},
                              Moulding::lip, 19.0f)},
        {"Atari - 5200", made(kCartridge, 104.0f, 114.0f, 0x1c1d21, 3.0f, {0.1f, 0.1f, 0.8f, 0.6f},
                              Moulding::lip, 24.0f)},
        {"Atari - 7800", made(kCartridge, 82.0f, 98.0f, 0x1c1d21, 2.0f, {0.1f, 0.1f, 0.8f, 0.6f},
                              Moulding::lip, 19.0f)},
        {"Atari - Jaguar", made(kCartridge, 108.0f, 92.0f, 0x1f2024, 15.0f,
                                {0.14f, 0.2f, 0.72f, 0.56f}, Moulding::shoulders, 19.0f)},
        {"Atari - Lynx", made(kCard, 54.0f, 56.0f, 0x2a2c31, 3.0f, {0.08f, 0.14f, 0.84f, 0.76f})},
        {"FBNeo - Arcade Games",
         made(MediumKind::board, 150.0f, 112.0f, 0x1c6b41, 2.0f, {0.36f, 0.14f, 0.4f, 0.42f})},
        {"MAME",
         made(MediumKind::board, 150.0f, 112.0f, 0x1c6b41, 2.0f, {0.36f, 0.14f, 0.4f, 0.42f})},
        {"SNK - Neo Geo", made(kCartridge, 146.0f, 188.0f, 0x1b1c20, 4.0f,
                               {0.09f, 0.08f, 0.82f, 0.6f}, Moulding::plain, 32.0f)},
        {"Coleco - ColecoVision", made(kCartridge, 92.0f, 74.0f, 0x1d1e22, 2.0f,
                                       {0.09f, 0.1f, 0.82f, 0.56f}, Moulding::plain, 19.0f)},
        {"Mattel - Intellivision", made(kCartridge, 82.0f, 70.0f, 0x1d1e22, 2.0f,
                                        {0.1f, 0.1f, 0.8f, 0.56f}, Moulding::plain, 16.0f)},
        {"Magnavox - Odyssey2", made(kCartridge, 72.0f, 120.0f, 0x1d1e22, 3.0f,
                                     {0.1f, 0.3f, 0.8f, 0.52f}, Moulding::lip, 20.0f)},
        {"Philips - Videopac", made(kCartridge, 72.0f, 120.0f, 0x1d1e22, 3.0f,
                                    {0.1f, 0.3f, 0.8f, 0.52f}, Moulding::lip, 20.0f)},
        {"GCE - Vectrex", made(kCartridge, 74.0f, 72.0f, 0x1d1e22, 2.0f, {0.1f, 0.1f, 0.8f, 0.56f},
                               Moulding::plain, 14.0f)},
        // Yellow, and as large as the tapes cars played then.
        {"Fairchild - Channel F", made(kCartridge, 102.0f, 128.0f, 0xd3a42c, 3.0f,
                                       {0.09f, 0.1f, 0.82f, 0.6f}, Moulding::lip, 21.0f)},
        {"Epoch - Super Cassette Vision", made(kCartridge, 108.0f, 84.0f, 0xd6d5cf, 3.0f,
                                               {0.1f, 0.12f, 0.8f, 0.56f}, Moulding::plain)},
        {"Watara - Supervision", made(kCartridge, 56.0f, 52.0f, 0xc6c8cc, 2.0f,
                                      {0.1f, 0.14f, 0.8f, 0.6f}, Moulding::lip, 6.0f)},
        {"Microsoft - MSX", made(kCartridge, 108.0f, 68.0f, 0x1d1e22, 2.0f,
                                 {0.09f, 0.1f, 0.82f, 0.56f}, Moulding::plain)},
        {"Fujitsu - FM Towns", disc()},
    };
    // Others by how their names begin: computers whose games came on disks,
    // and small machines whose cartridges are as small.
    static const MediumShape kSoftDisk =
        made(MediumKind::soft_disk, 133.0f, 133.0f, 0x17181c, 1.5f, {0.06f, 0.05f, 0.7f, 0.22f});
    static const MediumShape kDisk =
        made(MediumKind::disk, 90.0f, 94.0f, 0x26282e, 2.5f, {0.09f, 0.42f, 0.82f, 0.58f});
    static const MediumShape kSmall = made(kCartridge, 52.0f, 56.0f, 0x33353b, 2.5f,
                                           {0.1f, 0.16f, 0.8f, 0.58f}, Moulding::lip, 6.0f);
    static const Known kFamilies[] = {
        {"Commodore - ", kSoftDisk},
        {"Sharp - X68000", kSoftDisk},
        {"Atari - 8-bit", kDisk},
        {"NEC - PC-8", kDisk},
        {"NEC - PC-9", kDisk},
        {"Sharp - X1", kDisk},
        {"Thomson", kDisk},
        {"Acorn", kDisk},
        {"Apple", kDisk},
        {"DOOM", kDisk},
        {"Quake", kDisk},
        {"Wolfenstein", kDisk},
        {"Handheld Electronic Game", kSmall},
        {"GamePark", kSmall},
        {"Tiger - Game.com", kSmall},
        {"Welback - Mega Duck", kSmall},
        {"Bit Corporation - Gamate", kSmall},
        {"Hartung - Game Master", kSmall},
        {"Mobile", kSmall},
        {"Arduboy", kSmall},
    };
    if (system.empty())
        return disc();
    for (const Known &known : kKnown)
    {
        if (known.system == system)
            return known.shape;
    }
    for (const std::string_view part : {"PlayStation", "Wii", "Xbox", "CD"})
    {
        if (system.find(part) != std::string_view::npos)
            return disc();
    }
    const Known *family = nullptr; // the longest name it begins with
    const auto look = [&](const Known &known)
    {
        if (system.starts_with(known.system) &&
            (family == nullptr || known.system.size() > family->system.size()))
            family = &known;
    };
    std::for_each(std::begin(kKnown), std::end(kKnown), look);
    std::for_each(std::begin(kFamilies), std::end(kFamilies), look);
    if (family != nullptr)
        return family->shape;
    return made(kCartridge, 100.0f, 72.0f, 0x55585f, 3.0f, {0.13f, 0.1f, 0.74f, 0.58f});
}

bool can_be_medium(const MediumShape &shape, float aspect)
{
    return shape.kind != MediumKind::disc || (aspect > 0.95f && aspect < 1.05f);
}

bool goes_in(const MediumShape &shape, float aspect, bool round)
{
    switch (shape.kind)
    {
    case MediumKind::disk:
    case MediumKind::soft_disk:
    case MediumKind::quick_disk:
    case MediumKind::tape:
    {
        // Every one of a kind is of one size. Between the closest two, a
        // three-inch disk and a 3.5-inch one, lies a fifth.
        const float unlike = aspect * shape.height / shape.width;
        return !round && unlike > 0.85f && unlike < 1.15f;
    }
    case MediumKind::cartridge:
    case MediumKind::card:
        return !round;
    default:
        return can_be_medium(shape, aspect);
    }
}

} // namespace hui::library
