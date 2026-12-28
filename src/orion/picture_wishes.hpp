// ORION Media Center - What the library's screen asks to be shown and copied.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "gfx/draw_list.hpp"
#include "library/library.hpp"

#include <string>
#include <vector>

namespace hui::orion
{

// The cells [first, last) of a grid that are in view or about to be: the
// focused cell's row, rows_before rows above it, and what comes within
// rows_after rows' worth of cells after the focus.
//
//   const orion::Cells near = orion::cells_near(grid.focus(), columns, grid.count(), 2, 5);
//   for (int i = near.first; i < near.last; ++i) ...
struct Cells
{
    int first = 0;
    int last = 0;
};
Cells cells_near(int focus, int columns, int count, int rows_before, int rows_after);

// A picture cropped from its middle to fill a tile of another shape (16:9 in
// a 7:5 tile loses a tenth at each side): the part of the texture to show,
// and the shape it is shown in. A picture narrower than the tile is shown
// whole, in its own shape.
struct TileCrop
{
    gfx::Rect uv = gfx::kFullUv;
    float aspect = 1.0f;
};
TileCrop crop_to_tile(int width, int height, float tile_aspect);

// The titles whose home-screen background is asked of the system: the ones
// that ship none in their own folder (disc images, mostly), unless the
// system said it has none either not long ago (<folder>/<ID>.none,
// orion::still_none). Games for emulators have none.
std::vector<std::string> backdrops_wanted(const std::vector<library::Title> &titles,
                                          const std::string &folder);

// The titles whose sharper icon is asked of the system: the ones shown from
// ShadowMountPlus's small copy, and every one with a copy in <folder> already
// (that is fetched again when the system's picture changed).
std::vector<std::string> icons_wanted(const std::vector<library::Title> &titles,
                                      const std::string &folder);

// The titles whose own music is asked of the system: the ones with none in
// their own folder, unless the system said it has none either not long ago
// (<folder>/<ID>.none).
std::vector<std::string> songs_wanted(const std::vector<library::Title> &titles,
                                      const std::string &folder);

// The picture a title's wide copy is made of: its own pic0.png, else the
// copy of the system's in backdrop_folder. Empty when it needs none made:
// there is one in wide_folder, there was nothing to make it of not long ago,
// or there is nothing now.
std::string wide_source(const library::Title &title, const std::string &wide_folder,
                        const std::string &backdrop_folder);

} // namespace hui::orion
