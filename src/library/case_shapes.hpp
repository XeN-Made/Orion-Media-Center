// ORION Media Center - Case shapes: each system's game case as it is made, in millimetres.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "library/library.hpp"

#include <cstdint>

namespace hui::library
{

// How a system's games are packed.
enum class CaseKind : std::uint8_t
{
    keep_case, // a moulded case, the printed sleeve under a clear film round it
    jewel,     // a CD jewel case: a clear lid over a tray, hinged at the spine
    box,       // a printed cardboard box
    cartridge, // a bare cartridge: moulded plastic, a label let into its front
};

// A game's case as it stands on a shelf: its size (front width, height and
// spine depth, in millimetres: the usual retail sizes, rounded), the
// plastic's colour where it shows, and how much of the front the sleeve
// leaves to the plastic.
struct CaseShape
{
    CaseKind kind = CaseKind::keep_case;
    float width = 135.0f;
    float height = 190.0f;
    float depth = 14.0f;
    std::uint32_t plastic = 0x14161b; // the moulding (a box: unused)
    bool clear = false;               // clear plastic: what is behind it shows
    float corner = 3.0f;              // the radius of its front's corners
    // The plastic round the sleeve on the front: at its spine side, at its
    // opening side, and at its top and bottom.
    float rim_spine = 1.0f;
    float rim_open = 2.0f;
    float rim_ends = 3.0f;
};

// The case a title comes in: the PS5's and PS4's Blu-ray cases for console
// titles, else its system's (by the libretro database name), else a DVD
// case. Homebrew and media take a PS5-sized case.
CaseShape case_shape(const Title &title);
// The Blu-ray case a console title of the PS5's own stands in (what
// case_shape gives for one).
CaseShape console_case_shape();

// The case of a libretro system (its database name, "Sony - PlayStation 2").
CaseShape case_shape_of(std::string_view system);

// The cartridge inside a system's box, where ORION can draw it as it is
// made (kind cartridge); any other kind: it has no such drawing.
CaseShape cartridge_of(std::string_view system);

// Where a full cover (the sleeve laid flat: back, spine, front, as GameTDB
// and XboxUnity keep them and a scanner sees one) changes from back to spine
// and from spine to front, as fractions of its width. The spine is in the
// middle at the case's own depth: GameTDB draws the faces of some systems
// wider than they are (a DS front), never the spine.
struct SleeveParts
{
    float spine_from = 0.47f;
    float spine_to = 0.53f;
};
SleeveParts sleeve_parts(const CaseShape &shape);

} // namespace hui::library
