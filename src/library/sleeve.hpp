// ORION Media Center - Sleeves: a case's full cover put together from its back, spine and front.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "library/case_shapes.hpp"
#include "library/icon.hpp"

#include <string>
#include <string_view>

namespace hui::library
{

// A sleeve laid flat (back, spine, front, left to right) at the case's own
// proportions (sleeve_parts finds its spine again), `height` pixels tall:
// what a source that keeps the three as separate pictures gives. Each is
// stretched over its part. A spine with no pixels is filled with the back's
// own colour, darkened. Empty when the back or the front has no pixels.
Image compose_sleeve(const Image &back, const Image &spine, const Image &front,
                     const CaseShape &shape, int height);

// The OPL Manager art database (a PS2 game's back and spine among it) names
// a game by its serial as the disc has it: "SLUS-21678" is "SLUS_216.78".
// Empty for anything that is not four letters and five digits.
std::string opl_art_id(std::string_view serial);
// Its picture of one kind for a PS2 game: "COV" the front, "COV2" the back,
// "LAB" the spine. Empty when the serial is not one.
// folder: the database's folder for the system, "PS2" or "PS1".
std::string opl_art_url(std::string_view serial, std::string_view kind,
                        std::string_view folder = "PS2");

} // namespace hui::library
