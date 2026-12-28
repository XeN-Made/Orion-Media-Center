// ORION Media Center - The letters a cover wears while its title has no picture.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
//   const std::string letters = orion::monogram("Moth and Lantern", *fonts.display.font); // "MA"

#pragma once

#include "gfx/font.hpp"

#include <string>
#include <string_view>

namespace hui::orion
{

// The initials of a name's first two words, in capitals. What stands in
// brackets behind a name ("(Disc 2)") is none of it. Letters of every script
// count, and those within a word do not start another, whatever their accents;
// neither does an apostrophe. A letter this face cannot draw is left out: a
// "?" would stand there for it.
std::string monogram(std::string_view name, const gfx::Font &face);

} // namespace hui::orion
