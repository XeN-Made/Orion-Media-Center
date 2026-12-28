// ORION Media Center - Tests: each system's game case, its size, plastic and kind.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/case_shapes.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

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
    EXPECT_GT(ps5.plastic & 0xff, (ps5.plastic >> 16 & 0xff) + 100);
    EXPECT_GT(ps5.plastic & 0xff, (ps5.plastic >> 8 & 0xff) + 100);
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
    for (const char *system : {"Sega - Dreamcast", "NEC - PC Engine SuperGrafx",
                               "NEC - PC Engine CD - TurboGrafx-CD", "SNK - Neo Geo CD"})
        EXPECT_EQ(library::case_shape_of(system).kind, library::CaseKind::jewel) << system;
    // A Game Boy Advance game comes in a square box.
    const library::CaseShape gba = library::case_shape_of("Nintendo - Game Boy Advance");
    EXPECT_EQ(gba.kind, library::CaseKind::box);
    EXPECT_FLOAT_EQ(gba.width, gba.height);
    // A DS case is wider than tall.
    const library::CaseShape ds = library::case_shape_of("Nintendo - Nintendo DS");
    EXPECT_GT(ds.width, ds.height);
    EXPECT_GT(ps1.width, ps1.height);
    EXPECT_GT(ps1.rim_spine, ps1.rim_open);
    // Anything else: a DVD case for a disc, a box for a cartridge.
    const library::CaseShape other = library::case_shape_of("Philips - CD-i");
    EXPECT_EQ(other.kind, library::CaseKind::keep_case);
    EXPECT_FLOAT_EQ(other.height, 190.0f);
    EXPECT_EQ(library::case_shape_of("Atari - Jaguar").kind, library::CaseKind::box);
}

// The plastic a system's cases are moulded in.
TEST(CaseShapes, ThePlasticIsTheSystemsOwn)
{
    struct Seen
    {
        const char *system;
        bool clear;
    };
    for (const Seen seen :
         {Seen{"Sony - PlayStation 2", false}, Seen{"Sony - PlayStation 3", true},
          Seen{"Sony - PlayStation Portable", true}, Seen{"Sony - PlayStation Vita", false},
          Seen{"Nintendo - Switch", true}, Seen{"Nintendo - Nintendo DS", false},
          Seen{"Nintendo - Wii", false}, Seen{"Microsoft - Xbox", false}})
    {
        SCOPED_TRACE(seen.system);
        EXPECT_EQ(library::case_shape_of(seen.system).clear, seen.clear);
    }
    const auto plastic = [](const char *system)
    {
        const std::uint32_t colour = library::case_shape_of(system).plastic;
        return std::array<int, 3>{static_cast<int>(colour >> 16 & 0xff),
                                  static_cast<int>(colour >> 8 & 0xff),
                                  static_cast<int>(colour & 0xff)};
    };
    // The Vita's are the blue of the PS4's; the Xboxes' are green.
    EXPECT_EQ(library::case_shape_of("Sony - PlayStation Vita").plastic,
              library::console_case_shape().plastic);
    for (const char *system : {"Microsoft - Xbox", "Microsoft - Xbox 360"})
    {
        SCOPED_TRACE(system);
        const auto [red, green, blue] = plastic(system);
        EXPECT_GT(green, red + 40);
        EXPECT_GT(green, blue + 40);
    }
    for (const char *system : {"Nintendo - Nintendo DS", "Nintendo - GameCube"})
        EXPECT_LT(plastic(system)[1], 40) << system; // black
    EXPECT_GT(plastic("Nintendo - Wii")[1], 220);    // white
}

// Where one system's games were sold in different cases, the cover's shape
// says which this one is in.
TEST(CaseShapes, TheCoverSaysWhichOfASystemsCasesItIs)
{
    const auto kind = [](const char *system, float cover)
    { return library::case_shape_of(system, cover).kind; };
    const auto wide = [](const char *system, float cover)
    {
        const library::CaseShape shape = library::case_shape_of(system, cover);
        return shape.width / shape.height;
    };
    using library::CaseKind;
    // Tall American cases, and the jewel cases of Japan.
    for (const char *system : {"Sega - Saturn", "Sega - Mega-CD - Sega CD"})
    {
        SCOPED_TRACE(system);
        EXPECT_EQ(kind(system, 0.0f), CaseKind::keep_case); // no cover: America's
        EXPECT_EQ(kind(system, 0.6f), CaseKind::keep_case);
        EXPECT_EQ(kind(system, 0.71f), CaseKind::box); // the first ones, and Brazil's
        EXPECT_EQ(kind(system, 1.0f), CaseKind::jewel);
        EXPECT_EQ(kind(system, 1.17f), CaseKind::jewel); // scanned with its hinge
        EXPECT_EQ(kind(system, 1.31f), CaseKind::jewel); // and with both its spines
    }
    // Lying boxes, and standing ones in Japan.
    for (const char *system :
         {"Nintendo - Nintendo 64", "Nintendo - Super Nintendo Entertainment System"})
    {
        SCOPED_TRACE(system);
        EXPECT_GT(wide(system, 0.0f), 1.3f);
        EXPECT_GT(wide(system, 1.4f), 1.3f);
        EXPECT_LT(wide(system, 0.72f), 0.8f);
        EXPECT_LT(wide(system, 0.55f), 0.8f);
    }
    EXPECT_NEAR(wide("Nintendo - Game Boy", 0.73f), 0.73f, 0.02f);
    EXPECT_NEAR(wide("Nintendo - Game Boy Color", 0.86f), 0.86f, 0.02f);
    EXPECT_NEAR(wide("Nintendo - Game Boy Advance", 1.6f), 1.6f, 0.02f);
    EXPECT_NEAR(wide("Nintendo - Game Boy Advance", 1.0f), 1.0f, 0.02f);
    EXPECT_NEAR(wide("Sega - Game Gear", 0.73f), 0.73f, 0.02f);
    EXPECT_NEAR(wide("Sega - Game Gear", 0.875f), 0.875f, 0.02f);
    EXPECT_EQ(kind("NEC - PC Engine - TurboGrafx 16", 0.85f), CaseKind::box);
    EXPECT_EQ(kind("NEC - PC Engine - TurboGrafx 16", 1.0f), CaseKind::jewel);
    EXPECT_EQ(kind("The 3DO Company - 3DO", 0.53f), CaseKind::box);
    EXPECT_EQ(kind("The 3DO Company - 3DO", 1.17f), CaseKind::jewel);
    EXPECT_NEAR(wide("Commodore - 64", 1.0f), 1.0f, 0.02f);
    EXPECT_NEAR(wide("Commodore - 64", 0.66f), 0.66f, 0.02f);
    EXPECT_NEAR(wide("Commodore - 64", 0.8f), 0.8f, 0.02f);
    // The long boxes of the PlayStation's first year, and other discs that
    // were sold in cardboard. No cover: most of a system's came in the other.
    EXPECT_EQ(kind("Sony - PlayStation", 0.62f), CaseKind::keep_case);
    EXPECT_EQ(kind("Sony - PlayStation", 0.71f), CaseKind::box);
    EXPECT_EQ(kind("NEC - PC Engine CD - TurboGrafx-CD", 0.85f), CaseKind::box);
    EXPECT_EQ(kind("Commodore - CD32", 0.8f), CaseKind::box);
    EXPECT_EQ(kind("Commodore - CDTV", 0.8f), CaseKind::box);
    for (const char *system : {"Sony - PlayStation", "NEC - PC Engine CD - TurboGrafx-CD",
                               "Commodore - CD32", "Commodore - CDTV"})
    {
        for (const float cover : {0.0f, 0.97f, 1.0f, 1.17f, 1.8f})
            EXPECT_EQ(kind(system, cover), CaseKind::jewel) << system << ", " << cover;
    }
    // One case only: whatever the picture's shape.
    EXPECT_FLOAT_EQ(wide("Sony - PlayStation 2", 1.0f), 135.0f / 190.0f);

    // A title's own box art says it, once it has been read.
    library::Title rom;
    rom.system = "Sega - Saturn";
    EXPECT_EQ(library::case_shape(rom).kind, CaseKind::keep_case);
    rom.icon_width = 256;
    rom.icon_height = 253;
    EXPECT_EQ(library::case_shape(rom).kind, CaseKind::jewel);
    rom.icon_width = 166;
    EXPECT_EQ(library::case_shape(rom).kind, CaseKind::keep_case);
    // A console title's square icon says nothing of its case.
    library::Title game;
    game.icon_width = 256;
    game.icon_height = 256;
    EXPECT_FLOAT_EQ(library::case_shape(game).height, 170.0f);
}

// More shapes of cardboard boxes were made than the table has: covers cut to
// the nearest one lost up to half of themselves. A box is as its cover asks.
TEST(CaseShapes, ABoxTakesTheShapeOfItsCover)
{
    struct Seen
    {
        const char *system;
        float cover;
        float longest; // no longer than the longest side of the system's own
    };
    for (const Seen &seen :
         {Seen{"Nintendo - Nintendo Entertainment System", 1.37f, 178.0f},
          Seen{"Nintendo - Virtual Boy", 1.0f, 127.0f},
          Seen{"SNK - Neo Geo Pocket Color", 1.0f, 126.0f},
          Seen{"SNK - Neo Geo Pocket Color", 0.85f, 126.0f},
          Seen{"Bandai - WonderSwan", 0.82f, 120.0f}, Seen{"Bandai - WonderSwan", 0.73f, 120.0f},
          Seen{"The 3DO Company - 3DO", 0.71f, 190.0f}, Seen{"Nintendo - Game Boy", 0.86f, 127.0f},
          Seen{"Commodore - Amiga", 0.79f, 188.0f},
          Seen{"Nintendo - Family Computer Disk System", 0.65f, 99.0f},
          Seen{"Nintendo - Family Computer Disk System", 1.14f, 99.0f},
          Seen{"Amstrad - CPC", 0.62f, 188.0f}, Seen{"Amstrad - CPC", 1.02f, 188.0f},
          Seen{"Sinclair - ZX Spectrum", 0.6f, 188.0f},
          Seen{"Sinclair - ZX Spectrum", 1.69f, 188.0f}, Seen{"MAME", 1.4f, 188.0f},
          // Wider than America's wide box: as wide as that, and lower.
          Seen{"Nintendo - Super Nintendo Entertainment System", 1.65f, 178.0f}})
    {
        SCOPED_TRACE(std::string(seen.system) + ", " + std::to_string(seen.cover));
        const library::CaseShape box = library::case_shape_of(seen.system, seen.cover);
        EXPECT_EQ(box.kind, library::CaseKind::box);
        EXPECT_NEAR(box.width / box.height, seen.cover, seen.cover * 0.041f);
        EXPECT_LE(std::max(box.width, box.height), seen.longest);
        EXPECT_GE(std::max(box.width, box.height), seen.longest * 0.8f);
    }
    // One that is nearly right stays as it was made, whatever its scan lacks.
    for (const float cover : {0.69f, 0.7135f, 0.74f})
    {
        const library::CaseShape nes =
            library::case_shape_of("Nintendo - Nintendo Entertainment System", cover);
        EXPECT_FLOAT_EQ(nes.width, 127.0f) << cover;
        EXPECT_FLOAT_EQ(nes.height, 178.0f) << cover;
    }
    // A picture that is no cover at all makes no ribbon of its box.
    for (const float cover : {0.1f, 0.4f, 2.5f, 9.0f})
    {
        const library::CaseShape odd = library::case_shape_of("Sinclair - ZX Spectrum", cover);
        EXPECT_GE(odd.width / odd.height, 0.5f) << cover;
        EXPECT_LE(odd.width / odd.height, 1.801f) << cover;
        EXPECT_FLOAT_EQ(std::max(odd.width, odd.height), 188.0f) << cover;
    }
}

// A scan of all of a front has the shape of the print, as near as scans are
// cut (these are real ones'). Posters and icons have not.
TEST(CaseShapes, KnowsAScanOfAWholeFront)
{
    const auto whole = [](const char *system, float cover)
    { return library::shows_whole_front(library::case_shape_of(system, cover), cover); };
    for (const float cover : {0.854f, 0.859f, 0.864f, 0.871f})
        EXPECT_TRUE(whole("Sony - PlayStation 3", cover)) << cover;
    for (const float cover : {0.697f, 0.707f, 0.714f, 0.72f})
    {
        for (const char *system : {"Microsoft - Xbox", "Nintendo - GameCube", "Nintendo - Wii U"})
            EXPECT_TRUE(whole(system, cover)) << system << ", " << cover;
    }
    for (const float cover : {0.567f, 0.578f, 0.581f})
        EXPECT_TRUE(whole("Sony - PlayStation Portable", cover)) << cover;
    EXPECT_TRUE(whole("Nintendo - Switch", 0.6176f));
    EXPECT_TRUE(whole("Sony - PlayStation Vita", 0.788f));
    for (const char *system : {"Sony - PlayStation 3", "Microsoft - Xbox", "Nintendo - GameCube",
                               "Sony - PlayStation Portable", "Nintendo - Switch"})
    {
        for (const float cover : {0.0f, 0.667f, 0.75f, 1.0f, 1.4f})
            EXPECT_FALSE(whole(system, cover)) << system << ", " << cover;
    }
}

// Plastic ones were made in one size each. What a system is not known by
// came in the DVD case, or in a jewel case where its cover is a booklet.
TEST(CaseShapes, APlasticCaseKeepsItsSize)
{
    using library::CaseKind;
    const library::CaseShape fx = library::case_shape_of("NEC - PC-FX", 0.76f);
    EXPECT_EQ(fx.kind, CaseKind::keep_case);
    EXPECT_FLOAT_EQ(library::case_shape_of("NEC - PC-FX", 0.8f).width, fx.width);
    for (const float cover : {1.01f, 1.17f})
    {
        for (const char *system : {"NEC - PC-FX", "Philips - CD-i", "Commodore - CD32"})
            EXPECT_EQ(library::case_shape_of(system, cover).kind, CaseKind::jewel) << system;
    }
    EXPECT_EQ(library::case_shape_of("Philips - CD-i", 0.71f).kind, CaseKind::keep_case);
    EXPECT_EQ(library::case_shape_of("Philips - CD-i").kind, CaseKind::keep_case);
    // The hinge of America's tall cases stands beside the print, as a jewel
    // case's does; in Europe the print is on all of the front.
    const auto print = [](const library::CaseShape &shape)
    {
        return (shape.width - shape.rim_spine - shape.rim_open) /
               (shape.height - 2.0f * shape.rim_ends);
    };
    for (const char *system : {"Sega - Saturn", "Sega - Mega-CD - Sega CD", "Sony - PlayStation"})
    {
        SCOPED_TRACE(system);
        const library::CaseShape tall = library::case_shape_of(system, 0.6f);
        EXPECT_EQ(tall.kind, CaseKind::keep_case);
        EXPECT_TRUE(tall.hinged);
        EXPECT_NEAR(print(tall), 0.6f, 0.01f);
        EXPECT_FLOAT_EQ(tall.height, 208.0f);
        EXPECT_TRUE(library::case_shape_of(system, 1.0f).hinged);
        EXPECT_TRUE(library::case_shape_of(system).hinged);
        EXPECT_FALSE(library::case_shape_of(system, 0.71f).hinged); // a box
    }
    const library::CaseShape europe = library::case_shape_of("Sega - Saturn", 0.649f);
    EXPECT_EQ(europe.kind, CaseKind::keep_case);
    EXPECT_FALSE(europe.hinged);
    EXPECT_NEAR(print(europe), 0.649f, 0.005f);
    EXPECT_FLOAT_EQ(europe.height, 208.0f);
    // A sleeve is as large as the covers it holds: those of the PS3 lost a
    // fifteenth of their height, and the PSP's a twentieth.
    struct Sleeve
    {
        const char *system;
        float cover;
    };
    for (const Sleeve &seen :
         {Sleeve{"Sony - PlayStation 2", 0.708f}, Sleeve{"Sony - PlayStation 3", 0.868f},
          Sleeve{"Sony - PlayStation Portable", 0.578f}, Sleeve{"Sony - PlayStation Vita", 0.786f},
          Sleeve{"Nintendo - Wii", 0.706f}, Sleeve{"Nintendo - GameCube", 0.706f},
          Sleeve{"Nintendo - Nintendo DS", 1.11f}, Sleeve{"Nintendo - Nintendo 3DS", 1.13f},
          Sleeve{"Microsoft - Xbox", 0.707f}, Sleeve{"Sega - Mega Drive - Genesis", 0.71f}})
        EXPECT_NEAR(print(library::case_shape_of(seen.system)) / seen.cover, 1.0f, 0.02f)
            << seen.system;
    EXPECT_FALSE(library::console_case_shape().hinged);
    EXPECT_FALSE(library::case_shape_of("Sony - PlayStation 2").hinged);
    EXPECT_FALSE(library::case_shape_of("Sega - 32X").hinged);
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
    for (const char *system : {"Sony - PlayStation",
                               "Sony - PlayStation 2",
                               "Sony - PlayStation 3",
                               "Sony - PlayStation Portable",
                               "Sony - PlayStation Vita",
                               "Nintendo - Switch",
                               "Nintendo - Wii",
                               "Nintendo - Wii U",
                               "Nintendo - GameCube",
                               "Nintendo - Nintendo DS",
                               "Nintendo - Nintendo 3DS",
                               "Nintendo - Nintendo 64",
                               "Nintendo - Game Boy",
                               "Nintendo - Virtual Boy",
                               "Nintendo - Pokemon Mini",
                               "Nintendo - Family Computer Disk System",
                               "Microsoft - Xbox 360",
                               "Sega - Mega Drive - Genesis",
                               "Sega - Dreamcast",
                               "Sega - Saturn",
                               "Sega - Mega-CD - Sega CD",
                               "Sega - 32X",
                               "Sega - Game Gear",
                               "Sega - SG-1000",
                               "Sega - Naomi",
                               "NEC - PC Engine - TurboGrafx 16",
                               "NEC - PC Engine SuperGrafx",
                               "NEC - PC-FX",
                               "SNK - Neo Geo Pocket",
                               "SNK - Neo Geo Pocket Color",
                               "The 3DO Company - 3DO",
                               "Bandai - WonderSwan",
                               "Bandai - WonderSwan Color",
                               "Commodore - 64",
                               "Commodore - Amiga",
                               "FBNeo - Arcade Games",
                               "Atari - Lynx"})
    {
        const library::CaseShape shape = library::case_shape_of(system);
        SCOPED_TRACE(system);
        EXPECT_GT(shape.width - shape.rim_spine - shape.rim_open, shape.width * 0.6f);
        EXPECT_GT(shape.height - 2.0f * shape.rim_ends, shape.height * 0.9f);
        EXPECT_GT(shape.depth, 5.0f);
        EXPECT_LT(shape.corner * 2.0f, shape.depth);
    }
}

// One long box among many PlayStation games made every other case on their
// shelf a third smaller: a few that stand out are drawn smaller themselves.
TEST(CaseShapes, AFewTallCasesDoNotSetAShelfsScale)
{
    const auto game = [](const char *system, int width, int height)
    {
        library::Title title;
        title.system = system;
        title.icon_width = width;
        title.icon_height = height;
        return title;
    };
    const auto shelf = [](const std::vector<library::Title> &titles)
    {
        std::vector<const library::Title *> on;
        for (const library::Title &title : titles)
            on.push_back(&title);
        return library::shelf_case(on).height;
    };
    const library::Title jewel = game("Sony - PlayStation", 500, 500);
    const library::Title tall = game("Sony - PlayStation", 310, 500);
    const library::Title bare = game("Sony - PlayStation", 0, 0);
    EXPECT_FLOAT_EQ(shelf({}), 0.0f);
    EXPECT_FLOAT_EQ(shelf({jewel}), 125.0f);
    EXPECT_FLOAT_EQ(shelf({tall}), 208.0f);
    std::vector<library::Title> many(20, jewel);
    many[7] = many[19] = tall;
    EXPECT_FLOAT_EQ(shelf(many), 125.0f);
    // As many as one in six do, wherever they stand.
    many[0] = many[3] = tall;
    EXPECT_FLOAT_EQ(shelf(many), 208.0f);
    // On a short shelf each one counts.
    EXPECT_FLOAT_EQ(shelf({jewel, jewel, tall, jewel}), 208.0f);
    // It is not counted by the shelf, but by the system: two DVD cases among
    // a hundred jewel cases are not a few that stand out.
    many.assign(100, jewel);
    many[50] = game("Sony - PlayStation 2", 355, 500);
    EXPECT_FLOAT_EQ(shelf(many), 190.0f);
    many[80] = library::Title{};
    EXPECT_FLOAT_EQ(shelf(many), 190.0f);
    many[50] = jewel;
    EXPECT_FLOAT_EQ(shelf(many), 170.0f); // the console title's
    // One whose cover is not here yet is as the others of its system are.
    const library::Title japans = game("Sega - Saturn", 500, 500);
    const library::Title unseen = game("Sega - Saturn", 0, 0);
    EXPECT_FLOAT_EQ(shelf({unseen, japans, unseen}), 125.0f);
    EXPECT_FLOAT_EQ(shelf({unseen, unseen}), 208.0f);
    EXPECT_FLOAT_EQ(shelf({japans, bare, unseen, bare}), 125.0f);
}

// How far apart a shelf's cases stand goes by its widest, by the same rule.
TEST(CaseShapes, AShelfIsAsWideAsItsWidestCase)
{
    const auto shelf = [](const std::vector<library::Title> &titles)
    {
        std::vector<const library::Title *> on;
        for (const library::Title &title : titles)
            on.push_back(&title);
        return library::shelf_case(on);
    };
    EXPECT_FLOAT_EQ(shelf({}).width, 0.0f);
    library::Title jewel;
    jewel.system = "Sony - PlayStation";
    jewel.icon_width = jewel.icon_height = 500;
    EXPECT_FLOAT_EQ(shelf({jewel}).width, 142.0f);
    // A console title's own case is taller and not as wide.
    const library::CaseShape console = library::console_case_shape();
    EXPECT_FLOAT_EQ(shelf({library::Title{}}).width, console.width);
    const library::ShelfCase both = shelf({jewel, library::Title{}});
    EXPECT_FLOAT_EQ(both.width, 142.0f);
    EXPECT_FLOAT_EQ(both.height, console.height);
    // One wide box among many tall ones is one that stands out.
    library::Title tall;
    tall.system = "Sony - PlayStation 2";
    tall.icon_width = 355;
    tall.icon_height = 500;
    const float usual = shelf({tall}).width;
    library::Title wide = tall;
    wide.system = "Nintendo - Super Nintendo Entertainment System";
    wide.icon_width = 700;
    EXPECT_GT(shelf({wide}).width, usual + 30.0f);
    library::Title narrow = wide;
    narrow.icon_width = 355;
    const float beside = shelf({narrow}).width;
    std::vector<library::Title> many(20, narrow);
    many[4] = wide;
    EXPECT_FLOAT_EQ(shelf(many).width, beside);
    many[5] = many[6] = many[7] = wide;
    EXPECT_FLOAT_EQ(shelf(many).width, shelf({wide}).width);
}

// A back or a whole sleeve of another case is told by its shape.
TEST(CaseShapes, APictureOfAnotherShapeDoesNotSuit)
{
    EXPECT_TRUE(library::suits(1.0f, 1.0f));
    EXPECT_TRUE(library::suits(0.868f, 135.0f / 170.0f)); // a PS3 game's back
    EXPECT_TRUE(library::suits(1.0f, 142.0f / 125.0f));   // a PS1 game's, cut square
    EXPECT_TRUE(library::suits(1.2f, 142.0f / 125.0f));
    EXPECT_FALSE(library::suits(1.12f, 140.0f / 208.0f));
    EXPECT_FALSE(library::suits(140.0f / 208.0f, 1.12f));
    EXPECT_FALSE(library::suits(1.0f, 135.0f / 190.0f));
    // A whole sleeve: a jewel case's, and America's tall one's.
    EXPECT_FALSE(library::suits(294.0f / 125.0f, 299.0f / 208.0f));
}

} // namespace
} // namespace hui
