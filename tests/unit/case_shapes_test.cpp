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
    EXPECT_FALSE(ps5.clear);
    game.platform = library::Platform::ps4;
    const library::CaseShape ps4 = library::case_shape(game);
    EXPECT_FLOAT_EQ(ps4.height, 170.0f);
    EXPECT_FALSE(ps4.clear);
    // Both are moulded in the same blue.
    EXPECT_EQ(ps4.plastic, ps5.plastic);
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
    // A Game Boy Advance game comes in a square box; its cartridge, wider
    // than tall and thin, is what the launch scene takes out of it.
    const library::CaseShape gba = library::case_shape_of("Nintendo - Game Boy Advance");
    EXPECT_EQ(gba.kind, library::CaseKind::box);
    EXPECT_FLOAT_EQ(gba.width, gba.height);
    const library::CaseShape cart = library::cartridge_of("Nintendo - Game Boy Advance");
    EXPECT_EQ(cart.kind, library::CaseKind::cartridge);
    EXPECT_GT(cart.width, cart.height);
    EXPECT_LT(cart.depth, 10.0f);
    EXPECT_NE(library::cartridge_of("Nintendo - Game Boy").kind, library::CaseKind::cartridge);
    // A DS case is wider than tall.
    const library::CaseShape ds = library::case_shape_of("Nintendo - Nintendo DS");
    EXPECT_GT(ds.width, ds.height);
    EXPECT_GT(ps1.width, ps1.height);
    EXPECT_GT(ps1.rim_spine, ps1.rim_open);
    // Anything else: a DVD case.
    const library::CaseShape other = library::case_shape_of("Atari - Jaguar");
    EXPECT_EQ(other.kind, library::CaseKind::keep_case);
    EXPECT_FLOAT_EQ(other.height, 190.0f);
}

TEST(CaseShapes, FindsTheSpineOfAFullCover)
{
    // A Wii case: 135 + 14 + 135 mm laid flat, the spine in the middle
    // (GameTDB's 1024-pixel covers have it at about 481 to 532).
    const library::SleeveParts wii =
        library::sleeve_parts(library::case_shape_of("Nintendo - Wii"));
    EXPECT_NEAR(wii.spine_from * 1024.0f, 481.0f, 6.0f);
    EXPECT_NEAR(wii.spine_to * 1024.0f, 532.0f, 6.0f);
    // A Switch case is thinner and narrower; the spine is still centred.
    const library::SleeveParts nx =
        library::sleeve_parts(library::case_shape_of("Nintendo - Switch"));
    EXPECT_FLOAT_EQ(nx.spine_from + nx.spine_to, 1.0f);
    EXPECT_NEAR((nx.spine_to - nx.spine_from) * 2454.0f, 117.0f, 6.0f);
}

TEST(CaseShapes, EverySleeveFitsOnItsCase)
{
    for (const char *system :
         {"Sony - PlayStation", "Sony - PlayStation 2", "Sony - PlayStation 3",
          "Sony - PlayStation Portable", "Sony - PlayStation Vita", "Nintendo - Switch",
          "Nintendo - Wii", "Nintendo - Wii U", "Nintendo - GameCube", "Nintendo - Nintendo DS",
          "Nintendo - Nintendo 3DS", "Nintendo - Nintendo 64", "Nintendo - Game Boy",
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
