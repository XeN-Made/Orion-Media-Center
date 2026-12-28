// ORION Media Center - Tests: what each system's games are on, their size and their labels.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/medium_shapes.hpp"

#include "art_systems.hpp"

#include <gtest/gtest.h>

#include <vector>

namespace hui
{
namespace
{

using library::medium_shape_of;
using library::MediumKind;
using library::MediumShape;

TEST(MediumShapes, EachSystemsGamesAreOnWhatTheyWereSoldOn)
{
    // A console title of the PS5's own, and the systems of discs.
    for (const char *system :
         {"", "Sony - PlayStation", "Sony - PlayStation 2", "Sony - PlayStation 3",
          "Nintendo - Wii", "Nintendo - Wii U", "Microsoft - Xbox", "Microsoft - Xbox 360",
          "Sega - Mega-CD - Sega CD", "Sega - Saturn", "Sega - Dreamcast",
          "NEC - PC Engine CD - TurboGrafx-CD", "NEC - PC-FX", "SNK - Neo Geo CD",
          "The 3DO Company - 3DO"})
    {
        const MediumShape shape = medium_shape_of(system);
        EXPECT_EQ(shape.kind, MediumKind::disc) << system;
        EXPECT_FLOAT_EQ(shape.width, 120.0f) << system;
        EXPECT_FLOAT_EQ(shape.height, 120.0f) << system;
    }
    // The GameCube's are smaller, the PSP's in a shell.
    EXPECT_EQ(medium_shape_of("Nintendo - GameCube").kind, MediumKind::disc);
    EXPECT_FLOAT_EQ(medium_shape_of("Nintendo - GameCube").width, 80.0f);
    EXPECT_EQ(medium_shape_of("Sony - PlayStation Portable").kind, MediumKind::umd);
    for (const char *system : {"Sony - PlayStation Vita", "Nintendo - Switch",
                               "Nintendo - Nintendo DS", "Nintendo - Nintendo 3DS",
                               "NEC - PC Engine - TurboGrafx 16", "NEC - PC Engine SuperGrafx"})
        EXPECT_EQ(medium_shape_of(system).kind, MediumKind::card) << system;
    for (const char *system :
         {"Nintendo - Nintendo Entertainment System",
          "Nintendo - Super Nintendo Entertainment System", "Nintendo - Nintendo 64",
          "Nintendo - Game Boy", "Nintendo - Game Boy Color", "Nintendo - Game Boy Advance",
          "Nintendo - Virtual Boy", "Nintendo - Pokemon Mini", "Sega - Mega Drive - Genesis",
          "Sega - 32X", "Sega - Master System - Mark III", "Sega - SG-1000", "Sega - Game Gear",
          "Sega - Naomi", "SNK - Neo Geo Pocket", "SNK - Neo Geo Pocket Color",
          "Bandai - WonderSwan", "Bandai - WonderSwan Color"})
        EXPECT_EQ(medium_shape_of(system).kind, MediumKind::cartridge) << system;
    EXPECT_EQ(medium_shape_of("Nintendo - Family Computer Disk System").kind,
              MediumKind::quick_disk);
    EXPECT_EQ(medium_shape_of("Commodore - 64").kind, MediumKind::soft_disk);
    EXPECT_EQ(medium_shape_of("Commodore - Amiga").kind, MediumKind::disk);
    EXPECT_EQ(medium_shape_of("Sinclair - ZX Spectrum").kind, MediumKind::tape);
    EXPECT_EQ(medium_shape_of("FBNeo - Arcade Games").kind, MediumKind::board);
    EXPECT_EQ(medium_shape_of("MAME").kind, MediumKind::board);

    // Their proportions tell them apart: the NES's stands tall, the Super
    // NES's and the Game Boy Advance's lie wide.
    const auto wide = [](const char *system)
    {
        const MediumShape shape = medium_shape_of(system);
        return shape.width > shape.height;
    };
    EXPECT_FALSE(wide("Nintendo - Nintendo Entertainment System"));
    EXPECT_TRUE(wide("Nintendo - Super Nintendo Entertainment System"));
    EXPECT_FALSE(wide("Nintendo - Game Boy"));
    EXPECT_TRUE(wide("Nintendo - Game Boy Advance"));
    // The Game Boy's is pale, the Game Boy Color's dark.
    EXPECT_NE(medium_shape_of("Nintendo - Game Boy").plastic,
              medium_shape_of("Nintendo - Game Boy Color").plastic);
}

TEST(MediumShapes, ASystemNotKnownHasACartridgeOrADisc)
{
    EXPECT_EQ(medium_shape_of("Something - Else").kind, MediumKind::cartridge);
    EXPECT_EQ(medium_shape_of("Philips - CD-i").kind, MediumKind::disc);
    EXPECT_EQ(medium_shape_of("Sony - PlayStation 9").kind, MediumKind::disc);
}

TEST(MediumShapes, EveryLabelLiesOnItsShell)
{
    std::vector<std::string> systems = testing::art_systems();
    systems.emplace_back("Nintendo - Switch 2");
    systems.emplace_back("Something - Else");
    for (const std::string &system : systems)
    {
        SCOPED_TRACE(system);
        const MediumShape shape = medium_shape_of(system);
        // What it is, is written on the front of a disc: it has no label.
        if (shape.kind == MediumKind::disc)
            continue;
        EXPECT_GE(shape.width, 20.0f);
        EXPECT_LE(shape.width, 160.0f);
        EXPECT_GE(shape.height, 25.0f);
        EXPECT_LE(shape.height, 190.0f); // the Neo Geo's
        EXPECT_GT(shape.depth, 1.0f);
        EXPECT_LT(shape.depth, 35.0f);
        EXPECT_GT(shape.label.x, 0.0f);
        EXPECT_GT(shape.label.y, 0.0f);
        EXPECT_LT(shape.label.x + shape.label.w, 1.0f);
        EXPECT_LE(shape.label.y + shape.label.h, 1.0f);
        EXPECT_GT(shape.label.w, 0.3f);
        EXPECT_GT(shape.label.h, 0.2f);
        EXPECT_LT(shape.corner * 2.0f, shape.height);
    }
}

// Seen from the side as it goes in, each is as thick as the real one.
TEST(MediumShapes, EachIsAsThickAsItIs)
{
    const auto depth = [](const char *system) { return medium_shape_of(system).depth; };
    EXPECT_FLOAT_EQ(depth(""), 1.2f);
    EXPECT_FLOAT_EQ(depth("Nintendo - GameCube"), 1.2f);
    EXPECT_LT(depth("Commodore - 64"), depth("Commodore - Amiga"));
    EXPECT_LT(depth("Nintendo - Switch"), depth("Nintendo - Game Boy"));
    EXPECT_LT(depth("Nintendo - Game Boy"), depth("Nintendo - Nintendo 64"));
    EXPECT_LT(depth("Nintendo - Nintendo 64"), depth("SNK - Neo Geo"));
}

// The next model of a machine takes what the first one took, and a computer
// nobody listed has a disk, not a cartridge.
TEST(MediumShapes, ARelatedSystemTakesItsFamilys)
{
    const auto alike = [](const char *one, const char *other)
    {
        const MediumShape a = medium_shape_of(one);
        const MediumShape b = medium_shape_of(other);
        return a.kind == b.kind && a.width == b.width && a.height == b.height &&
               a.plastic == b.plastic;
    };
    EXPECT_TRUE(alike("Nintendo - Nintendo DSi", "Nintendo - Nintendo DS"));
    EXPECT_TRUE(alike("Microsoft - MSX2", "Microsoft - MSX"));
    EXPECT_TRUE(alike("Sega - Naomi 2", "Sega - Naomi"));
    EXPECT_TRUE(alike("Commodore - VIC-20", "Commodore - PET"));
    EXPECT_EQ(medium_shape_of("Commodore - VIC-20").kind, MediumKind::soft_disk);
    EXPECT_EQ(medium_shape_of("NEC - PC-98").kind, MediumKind::disk);
    // The longest name counts: the Game Boy Color is a Game Boy too, and the
    // Switch 2's card is not the first one's.
    EXPECT_FALSE(alike("Nintendo - Game Boy Color", "Nintendo - Game Boy"));
    EXPECT_FALSE(alike("Nintendo - Switch 2", "Nintendo - Switch"));
    EXPECT_TRUE(alike("Nintendo - Game Boy Advance (Video)", "Nintendo - Game Boy Advance"));
    // One with a CD in its name has a disc, whatever family it is of.
    EXPECT_EQ(medium_shape_of("Commodore - CD32").kind, MediumKind::disc);
    EXPECT_EQ(medium_shape_of("Atari - Jaguar CD").kind, MediumKind::disc);
    EXPECT_EQ(medium_shape_of("Atari - Jaguar").kind, MediumKind::cartridge);
}

// A disc's picture is as wide as it is tall, or it is one of something else.
TEST(MediumShapes, OnlyASquarePictureIsADiscs)
{
    using hui::library::can_be_medium;
    for (const char *disc : {"", "Sony - PlayStation", "Nintendo - GameCube"})
    {
        EXPECT_TRUE(can_be_medium(medium_shape_of(disc), 1.0f));
        EXPECT_TRUE(can_be_medium(medium_shape_of(disc), 1.006f));
        EXPECT_TRUE(can_be_medium(medium_shape_of(disc), 0.97f));
        EXPECT_FALSE(can_be_medium(medium_shape_of(disc), 357.0f / 512.0f));
        EXPECT_FALSE(can_be_medium(medium_shape_of(disc), 1.4f));
        EXPECT_FALSE(can_be_medium(medium_shape_of(disc), 0.0f));
    }
    for (const char *other : {"Nintendo - Super Nintendo Entertainment System",
                              "Sony - PlayStation Portable", "Nintendo - Switch"})
    {
        EXPECT_TRUE(can_be_medium(medium_shape_of(other), 1.4f));
        EXPECT_TRUE(can_be_medium(medium_shape_of(other), 0.7f));
    }
}

// The shapes of the catalogues' pictures: a 5.25-inch disk's is 0.99 wide for
// its height, a 3.5-inch one's 0.96, a Famicom disk's 0.84, a cassette's 1.61.
TEST(MediumShapes, OnlyWhatADriveTakesGoesIntoIt)
{
    using hui::library::goes_in;
    constexpr float kSoft = 0.992f;
    constexpr float kHard = 0.955f;
    constexpr float kQuick = 0.84f;
    constexpr float kTape = 1.613f;
    struct Drive
    {
        const char *system;
        float takes;
        std::vector<float> refuses;
    };
    const std::vector<Drive> drives = {
        {"Commodore - 64", kSoft, {kQuick, kTape, 1.25f, 2.1f}}, // a cartridge, two disks
        {"Commodore - Amiga", kHard, {kTape, 0.7f, 2.0f}},
        {"DOS", kHard, {kTape, 0.7f}},
        {"Nintendo - Family Computer Disk System", kQuick, {1.42f, kTape}},
        {"Amstrad - CPC", 0.8f, {kSoft, kHard, kTape}},
        {"Sinclair - ZX Spectrum", kTape, {0.8f, kSoft}},
    };
    for (const Drive &drive : drives)
    {
        const MediumShape shape = medium_shape_of(drive.system);
        EXPECT_TRUE(goes_in(shape, drive.takes, false)) << drive.system;
        EXPECT_TRUE(goes_in(shape, shape.width / shape.height, false)) << drive.system;
        EXPECT_FALSE(goes_in(shape, 1.0f, true)) << drive.system << ": a CD";
        EXPECT_FALSE(goes_in(shape, 0.0f, false)) << drive.system;
        for (const float other : drive.refuses)
            EXPECT_FALSE(goes_in(shape, other, false)) << drive.system << ": " << other;
    }
    // The shells of cartridges differ from region to region; none is a CD.
    for (const char *system : {"Nintendo - Nintendo Entertainment System", "Microsoft - MSX",
                               "NEC - PC Engine - TurboGrafx 16"})
    {
        EXPECT_TRUE(goes_in(medium_shape_of(system), 1.54f, false)) << system;
        EXPECT_TRUE(goes_in(medium_shape_of(system), 0.7f, false)) << system;
        EXPECT_FALSE(goes_in(medium_shape_of(system), 1.0f, true)) << system;
    }
    // A disc is round, or its picture is square; a UMD's is cut out round too.
    for (const bool round : {false, true})
    {
        EXPECT_TRUE(goes_in(medium_shape_of("Sony - PlayStation"), 1.0f, round));
        EXPECT_FALSE(goes_in(medium_shape_of("Sony - PlayStation"), 0.7f, round));
        EXPECT_TRUE(goes_in(medium_shape_of("Sony - PlayStation Portable"), 1.01f, round));
    }
}

// What goes into a machine's front lies down for it; what is pushed into its
// top stays upright.
TEST(MediumShapes, DiscsAndDisksLieDown)
{
    EXPECT_TRUE(medium_shape_of("").lies_down());
    EXPECT_TRUE(medium_shape_of("Commodore - 64").lies_down());
    EXPECT_TRUE(medium_shape_of("Commodore - Amiga").lies_down());
    EXPECT_TRUE(medium_shape_of("Nintendo - Family Computer Disk System").lies_down());
    EXPECT_FALSE(medium_shape_of("Nintendo - Nintendo 64").lies_down());
    EXPECT_FALSE(medium_shape_of("Sony - PlayStation Portable").lies_down());
    EXPECT_FALSE(medium_shape_of("NEC - PC Engine - TurboGrafx 16").lies_down());
    EXPECT_FALSE(medium_shape_of("Sinclair - ZX Spectrum").lies_down());
    EXPECT_FALSE(medium_shape_of("FBNeo - Arcade Games").lies_down());
}

} // namespace
} // namespace hui
