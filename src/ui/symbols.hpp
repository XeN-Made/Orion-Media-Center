// ORION Media Center - Symbols in one colour, drawn from shapes: search, settings, play, more.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "gfx/draw_list.hpp"

#include <cstdint>

namespace hui::ui
{

// What the small pictures on buttons and in fields say. Like the controller's
// glyphs (ui/glyphs.hpp) they are shapes: sharp at any size, and in whatever
// colour the theme writes in.
enum class Symbol : std::uint8_t
{
    search,   // a magnifier
    settings, // a gear
    play,     // a triangle that points right
    more,     // three dots in a row
};

// How large a magnifier is, measured by its lens: this many times the radius.
inline constexpr float kMagnifierBox = 2.6725f;

// Draws a symbol as large as the box allows (it is square: the shorter side),
// in its middle. Their strokes lie over one another: an ink that lets the page
// through would show it there. Mix it with the page's colour instead. Among
// words that have a soft edge (DrawList::push_text_halo()) it has one too.
//
//   more.icon = [](ui::Canvas &canvas, const gfx::Rect &box, gfx::Color ink, float, float)
//   { ui::draw_symbol(canvas.list, ui::Symbol::more, box, ink); };
void draw_symbol(gfx::DrawList &list, Symbol symbol, const gfx::Rect &box, gfx::Color ink);

} // namespace hui::ui
