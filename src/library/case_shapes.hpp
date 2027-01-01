// ORION Media Center - Case shapes: each system's game case as it is made, in millimetres.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "library/library.hpp"

#include <cstdint>
#include <span>
#include <string_view>

namespace hui::library
{

// How a system's games are packed.
enum class CaseKind : std::uint8_t
{
    keep_case, // a moulded case, the printed sleeve under a clear film round it
    jewel,     // a CD jewel case: a clear lid over a tray, hinged at the spine
    box,       // a printed cardboard box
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
    // Its lid's hinge stands on the front, beside the print: rim_spine is as
    // wide as that. Its back has none.
    bool hinged = false;
};

// The case a title comes in: the PS5's and PS4's Blu-ray cases for console
// titles, else its system's (by the libretro database name) that its cover
// was printed for. Homebrew and media take a PS5-sized case.
CaseShape case_shape(const Title &title);
// Whether its picture is box art, printed for the front of such a case, and not
// the square one a console title has on the home screen. A title shown as a game
// of another console has one once the player gave it one.
bool shows_box_art(const Title &title);
// The Blu-ray case a console title of the PS5's own stands in (what
// case_shape gives for one).
CaseShape console_case_shape();

// The case of a libretro system (its database name, "Sony - PlayStation 2").
// Some systems' games were sold in one case in North America and in another
// in Japan or Europe (a Saturn game in a tall one, or a jewel case): cover,
// the width of its box art over its height, says which this is. 0, for a
// game without one: the North American case. A system that is not known has
// a DVD case or a jewel case, or a box when its games are not on discs. A
// cardboard box is as wide and as tall as its cover asks for: there were more
// shapes of them than anyone has listed.
CaseShape case_shape_of(std::string_view system, float cover = 0.0f);

// The case a shelf of these games is laid out for, in millimetres: as tall as
// the tallest there, which all of them have their scale from, and as wide as
// the widest, which says how far apart they stand. A few of a system's that
// stand out do not count: one long box among a hundred PlayStation games made
// the other cases a third smaller. A game whose cover has not been loaded yet
// is taken to be in a case like those of its system that are known, or a shelf
// of Japanese games would stand as small as if one were in America's tall case.
struct ShelfCase
{
    float width = 0.0f;
    float height = 0.0f;
};
ShelfCase shelf_case(std::span<const Title *const> shelf);

// Whether a cover of this shape (width over height) is a scan of all that is
// printed on the front of such a case, its console's name with it.
bool shows_whole_front(const CaseShape &shape, float cover);

// Whether a picture of this shape (width over height) can fill a place of that
// one. A back or a whole sleeve that was scanned from another case cannot: on
// a tall one a jewel case's would be drawn out to almost twice its height.
bool suits(float picture, float place);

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
