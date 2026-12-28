// ORION Media Center - Medium shapes: what each system's games are on, in millimetres.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <string_view>

namespace hui::library
{

// What a game is on.
enum class MediumKind : std::uint8_t
{
    disc,       // an optical disc, its printed side up
    umd,        // the PSP's: a small disc in a shell, round at its top
    cartridge,  // a plastic shell with a label let into its front
    card,       // a flat card, its label across most of it
    disk,       // a 3.5-inch disk: a metal shutter at its top
    soft_disk,  // a 5.25-inch disk: its hub and a slot show through its sleeve
    quick_disk, // a Famicom Disk System card: a hub, a slot, its label below
    tape,       // a compact cassette: two reels behind a window
    board,      // an arcade game: a circuit board and its chips
};

// How a cartridge's front is moulded: what tells one system's from another's
// before its label is read.
enum class Moulding : std::uint8_t
{
    plain,       // a step along its foot
    ribbed_left, // a ribbed column left of its label, and a narrower foot
    ribbed,      // ribs down both sides of its label
    shoulders,   // round shoulders, a groove down each side
    name_above,  // the system's name pressed in over its label, a corner cut
    name_below,  // the system's name on a raised grip along its foot
    lip,         // a raised lip along its top
};

// A disc, a cartridge or a card as it is made: its size (width and height as
// its label is read, in millimetres, rounded), its plastic, and where its
// label is.
struct MediumShape
{
    MediumKind kind = MediumKind::disc;
    Moulding moulding = Moulding::plain;
    float width = 120.0f;
    float height = 120.0f;
    std::uint32_t plastic = 0x2a2c31;
    float corner = 2.0f; // the radius of its corners, in millimetres
    float depth = 1.2f;  // how thick it is, in millimetres
    // The label, as fractions of its width and height from its top left.
    struct Label
    {
        float x = 0.1f;
        float y = 0.1f;
        float w = 0.8f;
        float h = 0.6f;
    };
    Label label;

    // A disc or a disk lies down to go into a machine's front; anything
    // else goes in upright.
    bool lies_down() const
    {
        return kind == MediumKind::disc || kind == MediumKind::disk ||
               kind == MediumKind::soft_disk || kind == MediumKind::quick_disk;
    }
};

// What a system's games are on, by the libretro database name; an empty name
// is a console title of the PS5's own, which is on a disc. A system that is
// not known has a disc when its name speaks of CDs, else what the system has
// whose name its own begins with (a DSi's is a DS's), else a plain cartridge.
MediumShape medium_shape_of(std::string_view system);

// Whether a picture (its width over its height, with nothing clear around
// it) can be one of such a medium. A disc is as wide as it is tall: what some
// catalogues have for a game sold in a shop's card, without a disc, is that
// card, and it would be pressed into the disc's round. The shells of
// cartridges differ between regions, and their pictures are drawn as they are.
bool can_be_medium(const MediumShape &shape, float aspect);
// Whether one that looks like this picture goes into the machine that takes
// such a medium. The catalogues have one picture of a computer's game, of the
// edition somebody photographed, and that may be a cassette or a CD where the
// machine has a disk drive. round: it was cut out round (round_cut).
bool goes_in(const MediumShape &shape, float aspect, bool round);

} // namespace hui::library
