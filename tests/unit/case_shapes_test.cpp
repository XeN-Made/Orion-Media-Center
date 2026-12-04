// ORION Media Center - Tests: each system's game case, its size, plastic and kind.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/case_shapes.hpp"

#include <gtest/gtest.h>

namespace hui
{
namespace
{

TEST(CaseShapes, ConsoleTitlesComeInBluRayCases)
{
    library::Title game;
    game.platform = library::Platform::ps5;
    const library::CaseShape ps5 = library::case_shape(game);
    EXPECT_EQ(ps5.kind, library::CaseKind::keep_case);
    EXPECT_FLOAT_EQ(ps5.height, 170.0f);
    EXPECT_TRUE(ps5.clear);
    game.platform = library::Platform::ps4;
    const library::CaseShape ps4 = library::case_shape(game);
    EXPECT_FLOAT_EQ(ps4.height, 170.0f);
    EXPECT_FALSE(ps4.clear);
    EXPECT_NE(ps4.plastic, ps5.plastic);
}

TEST(CaseShapes, EachSystemHasItsOwn)
{
    library::Title rom;
    rom.system = "Nintendo - Switch";
    const library::CaseShape sw = library::case_shape(rom);
    EXPECT_FLOAT_EQ(sw.width, 105.0f);
    EXPECT_LT(sw.depth, 14.0f);
    // A DS case is short and nearly square; a SNES box is wider than tall.
    EXPECT_LT(library::case_shape_of("Nintendo - Nintendo DS").height, 140.0f);
    const library::CaseShape snes =
        library::case_shape_of("Nintendo - Super Nintendo Entertainment System");
    EXPECT_EQ(snes.kind, library::CaseKind::box);
    EXPECT_GT(snes.width, snes.height);
    EXPECT_FLOAT_EQ(snes.rim_ends, 0.0f);
    // CD systems: a jewel case with its hinge strip.
    const library::CaseShape ps1 = library::case_shape_of("Sony - PlayStation");
    EXPECT_EQ(ps1.kind, library::CaseKind::jewel);
    EXPECT_GT(ps1.width, ps1.height);
    EXPECT_GT(ps1.rim_spine, ps1.rim_open);
    // Anything else: a DVD case.
    const library::CaseShape other = library::case_shape_of("Atari - Jaguar");
    EXPECT_EQ(other.kind, library::CaseKind::keep_case);
    EXPECT_FLOAT_EQ(other.height, 190.0f);
}

TEST(CaseShapes, EverySleeveFitsOnItsCase)
{
    for (const char *system :
         {"Sony - PlayStation", "Sony - PlayStation 2", "Sony - PlayStation 3",
          "Sony - PlayStation Portable", "Sony - PlayStation Vita", "Nintendo - Switch",
          "Nintendo - Wii", "Nintendo - Wii U", "Nintendo - GameCube", "Nintendo - Nintendo DS",
          "Nintendo - Nintendo 3DS", "Nintendo - Nintendo 64", "Nintendo - Game Boy Advance",
          "Microsoft - Xbox 360", "Sega - Mega Drive - Genesis", "Sega - Dreamcast"})
    {
        const library::CaseShape shape = library::case_shape_of(system);
        SCOPED_TRACE(system);
        EXPECT_GT(shape.width - shape.rim_spine - shape.rim_open, shape.width * 0.6f);
        EXPECT_GT(shape.height - 2.0f * shape.rim_ends, shape.height * 0.9f);
        EXPECT_GT(shape.depth, 5.0f);
        EXPECT_LT(shape.corner * 2.0f, shape.depth);
    }
}

} // namespace
} // namespace hui
