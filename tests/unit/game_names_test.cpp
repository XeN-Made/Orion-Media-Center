// ORION Media Center - Tests: what a game's file name says (its name, its versions, its discs).
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/emulators.hpp"
#include "library/game_names.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace hui
{
namespace
{

using Names = std::vector<std::string>;

constexpr const char *kPs1 = "Sony - PlayStation";

library::Title game(const std::string &file, const std::string &system = kPs1)
{
    library::Title title;
    title.rom = "/mnt/usb1/games/" + file;
    title.path = title.rom.substr(0, title.rom.find('#')); // the archive
    title.id = library::rom_id(title.rom);
    title.name = library::rom_display_name(file.substr(file.find_last_of("/#") + 1));
    title.system = system;
    title.launcher = "RA";
    title.source = library::Source::image;
    return title;
}

std::vector<library::Title> games(const Names &files)
{
    std::vector<library::Title> titles;
    for (const std::string &file : files)
        titles.push_back(game(file));
    return titles;
}

// What the files' games are called side by side.
Names told_apart(const Names &files)
{
    std::vector<library::Title> titles = games(files);
    library::tell_apart(&titles);
    Names names;
    for (const library::Title &title : titles)
        names.push_back(title.name);
    return names;
}

TEST(GameNames, ATagSaysWhichDiscOrSideAFileIs)
{
    const std::pair<const char *, const char *> kSaid[] = {
        {"Fen (USA) (Disc 2).chd", "disc2"},
        {"Fen (Disc 2) (USA).chd", "disc2"},
        {"Fen [Disc2of4].cue", "disc2"},
        {"Fen (Disk 2 of 3)[cr].adf", "disc2"},
        {"Fen (CD2).bin", "disc2"},
        {"Fen (cd 02).bin", "disc2"},
        {"Fen (DVD 1).iso", "disc1"},
        {"Fen (Disc B).chd", "disc2"},
        {"Fen (Side B).fds", "side2"},
        {"Fen (Disk 1 of 2 Side B).adf", "disc1side2"},
        {"Fen (Disc 1) (Side A).adf", "disc1side1"},
        {"Fen (Tape 2 Side 1).tap", "tape2side1"},
        {"Fen (Part 2 of 2).tap", "part2"},
        {"Fen (Disc 2) (Bonus).chd", "disc2"},
        {"Fen (Disc 2)/disc.gdi", "disc2"}, // the file says nothing
        {"Fen (USA) (CD2)/Fen.cue", "disc2"},
        {"Moor.zip#Fen (Disc 2).cue", "disc2"},
        // Tags of other things, and names that only look like it.
        {"Fen.chd", ""},
        {"Fen (USA).chd", ""},
        {"Fen (Disc).chd", ""},
        {"Fen (Disc 0).chd", ""},
        {"Fen (Disc 27).chd", ""},
        {"Fen (CD32).lha", ""}, // a machine
        {"Fen (CD-ROM).cue", ""},
        {"Fen (Side Pocket).chd", ""},
        {"Fen (Rev 2).chd", ""},
        {"Fen (v2).chd", ""},
        {"Fen (Demo 2).chd", ""},
        {"Fen Disc 2.chd", ""}, // that is its name
        {"(Disc 2).chd", ""},
        {"Rock (Disc 2)/Fen.chd", ""}, // a folder of other games
    };
    for (const auto &[file, part] : kSaid)
        EXPECT_EQ(library::game_part(std::string("/psx/") + file), part) << file;
    EXPECT_EQ(library::later_part("Fen (USA) (Disc 2)"), "(Disc 2)");
    EXPECT_EQ(library::later_part("Fen (Disc 1) (Side B)"), "(Disc 1) (Side B)");
    EXPECT_EQ(library::later_part("Fen (Disc 1) (Side A)"), "");
    EXPECT_EQ(library::later_part("Fen (USA)"), "");
}

// "[Disc1of2]" and "(CD1)" were not known for discs, so that of such a game
// one was listed and the others were taken for versions of it.
TEST(GameNames, DiscsAreNoVersionsOfEachOther)
{
    const auto kept = [](const Names &files)
    {
        std::vector<library::Title> titles = games(files);
        library::keep_best_versions(titles, "RA");
        Names names;
        for (const library::Title &title : titles)
            names.push_back(title.rom.substr(title.rom.rfind('/') + 1));
        return names;
    };
    for (const Names &files : {Names{"Fen (Disc 1).chd", "Fen (Disc 2).chd"},
                               Names{"Fen [Disc1of2].cue", "Fen [Disc2of2].cue"},
                               Names{"Fen (CD1).bin", "Fen (CD2).bin", "Fen.m3u"},
                               Names{"Fen (Side A).fds", "Fen (Side B).fds"},
                               Names{"All.zip#Fen (Disc 1).cue", "All.zip#Fen (Disc 2).cue"},
                               Names{"Fen (Disk 1 Side A).adf", "Fen (Disk 1 Side B).adf"}})
        EXPECT_EQ(kept(files), files);
    // And each disc is there once.
    EXPECT_EQ(kept({"Fen (Europe) (Disc 1).chd", "Fen (USA) (Disc 1).chd", "Fen (USA) (Disc 2).chd",
                    "Fen (Japan) (Disc 2 of 2).chd"}),
              (Names{"Fen (USA) (Disc 1).chd", "Fen (USA) (Disc 2).chd"}));
}

// Three tiles, all of them "Vale": nobody could tell which starts the game.
TEST(GameNames, GamesOfOneNameSayWhatTellsThemApart)
{
    // A list, and its discs.
    EXPECT_EQ(told_apart({"Vale.m3u", "Vale (Disc 1).chd", "Vale (Disc 2).chd"}),
              (Names{"Vale", "Vale (Disc 1)", "Vale (Disc 2)"}));
    // What all of them have says nothing.
    EXPECT_EQ(told_apart({"Reed (USA) (Disc 1).chd", "Reed (USA) (Disc 2).chd"}),
              (Names{"Reed (Disc 1)", "Reed (Disc 2)"}));
    // Every version of a game, each with as little as it takes.
    EXPECT_EQ(
        told_apart({"Moor (USA).chd", "Moor (Europe) (En,Fr,De).chd", "Moor (Japan) [T+Eng].chd"}),
        (Names{"Moor (USA)", "Moor (Europe)", "Moor (Japan)"}));
    EXPECT_EQ(told_apart({"Moor (U) [!].bin", "Moor (U) [b1].bin", "MOOR (E) [!].bin"}),
              (Names{"Moor (U) [!]", "Moor (U) [b1]", "MOOR (E)"}));
    EXPECT_EQ(told_apart({"Moor (Europe).chd", "Moor (Europe) (Rev 1).chd"}),
              (Names{"Moor", "Moor (Rev 1)"}));
    // A disc after the first, whatever else is there.
    EXPECT_EQ(told_apart({"Fen (USA) (Disc 2).chd", "Moor (Side B).fds", "Reed (Disc 1).chd"}),
              (Names{"Fen (Disc 2)", "Moor (Side B)", "Reed"}));
    EXPECT_EQ(told_apart({"Fen (USA) (Disc 1).chd", "Fen (Europe) (Disc 2).chd"}),
              (Names{"Fen (USA)", "Fen (Europe) (Disc 2)"}));
    EXPECT_EQ(told_apart({"All.zip#Fen (Disc 1).cue", "All.zip#Fen (Disc 2).cue"}),
              (Names{"Fen (Disc 1)", "Fen (Disc 2)"}));
    // By its folder, where the file has no tags of its own.
    EXPECT_EQ(told_apart({"Glass (Disc 1)/Glass.gdi", "Glass (Disc 2)/Glass.gdi"}),
              (Names{"Glass (Disc 1)", "Glass (Disc 2)"}));
    // Nothing says anything, and nothing that says something: a checksum.
    EXPECT_EQ(told_apart({"Kiln.chd", "Kiln.iso", "Kiln [0100AAAA00000000].iso"}),
              (Names{"Kiln", "Kiln", "Kiln"}));
    EXPECT_EQ(told_apart({}), Names());
}

TEST(GameNames, OnlyTheGamesOfOneTabAreToldApart)
{
    std::vector<library::Title> titles = {
        game("Fen (USA).gb", "Nintendo - Game Boy"),
        game("Fen (Europe).gbc", "Nintendo - Game Boy Color"), // on the same tab
        game("Fen (Japan).sfc", "Nintendo - Super Nintendo Entertainment System"),
        game("Fen (Korea).chd"),
    };
    titles.back().system.clear(); // the console's own
    titles.back().rom.clear();
    library::tell_apart(&titles);
    EXPECT_EQ(titles[0].name, "Fen (USA)");
    EXPECT_EQ(titles[1].name, "Fen (Europe)");
    EXPECT_EQ(titles[2].name, "Fen");
    EXPECT_EQ(titles[3].name, "Fen");
}

// A game that joins a library whose games have their names, and some of the
// player's own.
TEST(GameNames, AGameThatJoinsIsToldFromThoseThatAreThere)
{
    std::vector<library::Title> titles =
        games({"Fen (USA) (Disc 1).chd", "Fen (USA) (Disc 3).chd", "Moor (USA).chd"});
    library::tell_apart(&titles);
    titles[1].own_name = std::exchange(titles[1].name, "The third");
    titles[2].own_name = std::exchange(titles[2].name, "My moor");
    const std::size_t first = titles.size();
    for (library::Title &title : games({"Fen (USA) (Disc 2).chd", "Moor (Europe).chd"}))
        titles.push_back(std::move(title));
    for (int again = 0; again < 2; ++again) // the same however often
    {
        library::tell_apart(&titles, first);
        EXPECT_EQ(titles[0].name, "Fen (Disc 1)");
        EXPECT_EQ(titles[1].name, "The third");
        EXPECT_EQ(titles[2].name, "My moor");
        EXPECT_EQ(titles[3].name, "Fen (Disc 2)");
        EXPECT_EQ(titles[4].name, "Moor (Europe)");
    }
    // A name of the game's own that its folder has as well stays.
    std::vector<library::Title> own = games({"Kiln (Moth's Cut)/disc.iso"});
    own[0].name = "Kiln (Moth's Cut)";
    library::tell_apart(&own);
    EXPECT_EQ(own[0].name, "Kiln (Moth's Cut)");
}

} // namespace
} // namespace hui
