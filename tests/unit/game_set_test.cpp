// ORION Media Center - Tests: the list ORION keeps of a game that is a folder on its server.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/game_set.hpp"

#include "core/save_file.hpp"
#include "library/game_files.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

namespace hui
{
namespace
{

using Names = std::vector<std::string>;

// A program that takes files of these endings.
std::function<bool(const std::string &)> taking(const Names &endings)
{
    return [endings](const std::string &ending)
    { return std::find(endings.begin(), endings.end(), ending) != endings.end(); };
}

library::GameSet two_discs()
{
    library::GameSet set;
    set.starts = {"Vale/Vale (Disc 1).cue", "Vale/Vale (Disc 2).cue"};
    set.others = {"Vale/Vale (Disc 1).bin", "Vale/Vale (Disc 2).bin", "Vale/Vale (Disc 1).sbi"};
    return set;
}

TEST(GameSet, IsAListOfDiscsThatOtherProgramsRead)
{
    const std::string text = library::set_text(two_discs());
    // As RetroArch's cores read it: a line a disc, and what begins with # is
    // passed over.
    Names discs;
    for (const library::NamedFile &named : library::files_named("Vale.m3u", text))
        discs.push_back(named.name);
    EXPECT_EQ(discs, (Names{"Vale/Vale (Disc 1).cue", "Vale/Vale (Disc 2).cue"}));
}

TEST(GameSet, SaysAllThatBelongsToTheGame)
{
    const library::GameSet written = two_discs();
    library::GameSet read;
    ASSERT_TRUE(library::parse_set("/x/psx/Vale.m3u", library::set_text(written), &read));
    EXPECT_EQ(read.starts, written.starts);
    EXPECT_EQ(read.others, written.others);
    EXPECT_EQ(library::set_files("/x/psx/Vale.m3u", read),
              (Names{"/x/psx/Vale/Vale (Disc 1).cue", "/x/psx/Vale/Vale (Disc 2).cue",
                     "/x/psx/Vale/Vale (Disc 1).bin", "/x/psx/Vale/Vale (Disc 2).bin",
                     "/x/psx/Vale/Vale (Disc 1).sbi"}));
}

// A player's own list of discs is a list of games, which stay when it goes.
TEST(GameSet, IsNoListOfThePlayers)
{
    library::GameSet read;
    EXPECT_FALSE(library::parse_set("Vale.m3u", "Vale/Vale (Disc 1).cue\n", &read));
    EXPECT_FALSE(
        library::parse_set("Vale.m3u", "# Discs of Vale\nVale/Vale (Disc 1).cue\n", &read));
    EXPECT_FALSE(library::parse_set("Vale.m3u", "", &read));
}

// All that such a list names is deleted with the game: a list that was
// changed by hand never names anything else.
TEST(GameSet, NamesNothingOutsideItsOwnFolder)
{
    library::GameSet set;
    set.starts = {"Vale/a.cue", "Other/b.cue", "../c.cue", "/mnt/usb0/d.cue", "Vale/../e.cue"};
    set.others = {"Vale/a.bin",       "Other/b.bin", "../../c.bin", "/mnt/usb0/d.bin",
                  "Vale/../../e.bin", "Vale",        "Vale/"};
    library::GameSet read;
    ASSERT_TRUE(library::parse_set("/x/psx/Vale.m3u", library::set_text(set), &read));
    EXPECT_EQ(read.starts, Names{"Vale/a.cue"});
    EXPECT_EQ(read.others, Names{"Vale/a.bin"});
    // The same list under another name is another game's: nothing is its own.
    EXPECT_FALSE(library::parse_set("/x/psx/Moor.m3u", library::set_text(set), &read));
}

// "#1 Runner" is a game and no remark; a bar ends a line's file, so none is
// in a name.
TEST(GameSet, HoldsNamesThatAListReadsOtherwise)
{
    EXPECT_EQ(library::set_folder("/x/#1 Runner.m3u"), "#1 Runner");
    EXPECT_EQ(library::set_folder("/x/A|B.m3u"), "A_B");
    EXPECT_EQ(library::set_folder("Vale v1.2.m3u"), "Vale v1.2");
    EXPECT_EQ(library::set_name("a|b\nc\td"), "a_b_c_d");
    EXPECT_EQ(library::set_name("a\\b/c d.cue"), "a_b/c d.cue");
    EXPECT_EQ(library::set_name("Vale.cue  "), "Vale.cue__");
    for (const char *game : {"#1 Runner", " Vale", "D: Vale", "Vale: D"})
    {
        SCOPED_TRACE(game);
        const std::string name = std::string(game) + "/" + game;
        library::GameSet set;
        set.starts = {name + ".cue"};
        set.others = {name + ".bin", name + ": notes"};
        library::GameSet read;
        ASSERT_TRUE(
            library::parse_set("/x/" + std::string(game) + ".m3u", library::set_text(set), &read));
        EXPECT_EQ(read.starts, set.starts);
        EXPECT_EQ(read.others, set.others);
    }
}

// RetroArch's cores change a game's discs from the list; what reads no lists
// is given the first disc it takes.
TEST(GameSet, GivesEachProgramWhatItTakes)
{
    const std::string list = "/x/psx/Vale.m3u";
    const library::GameSet discs = two_discs();
    EXPECT_EQ(library::set_start(list, discs, taking({"cue", "chd", "m3u"})), list);
    EXPECT_EQ(library::set_start(list, discs, taking({"cue", "chd"})),
              "/x/psx/Vale/Vale (Disc 1).cue");
    EXPECT_EQ(library::set_start(list, discs, taking({"bin"})), "/x/psx/Vale/Vale (Disc 1).bin");
    EXPECT_EQ(library::set_start(list, discs, taking({"iso"})), "");

    // One disc: by the list too, which has the game's name. Every dump of a
    // Dreamcast game is a "disc.gdi", and RetroArch names saves after the file.
    library::GameSet one;
    one.starts = {"Vale/disc.gdi"};
    one.others = {"Vale/track01.bin", "Vale/track02.raw"};
    EXPECT_EQ(library::set_start(list, one, taking({"gdi", "m3u"})), list);

    // A cartridge is no disc, whatever else its core reads.
    library::GameSet cartridge;
    cartridge.starts = {"Vale/Vale.md"};
    EXPECT_EQ(library::set_start(list, cartridge, taking({"md", "cue", "m3u"})),
              "/x/psx/Vale/Vale.md");
    cartridge.starts = {"Vale/Vale.bin"};
    EXPECT_EQ(library::set_start(list, cartridge, taking({"bin", "cue", "m3u"})),
              "/x/psx/Vale/Vale.bin");

    // One with its music beside it: the game is what the core takes of it.
    library::GameSet music;
    music.starts = {"Vale/Vale.msu"};
    music.others = {"Vale/Vale-1.pcm", "Vale/Vale.sfc"};
    EXPECT_EQ(library::set_start(list, music, taking({"smc", "sfc"})), "/x/psx/Vale/Vale.sfc");

    // Nobody unpacks what a list names.
    library::GameSet packed;
    packed.starts = {"Vale/Vale (Disc 1).zip", "Vale/Vale (Disc 2).zip"};
    EXPECT_EQ(library::set_start(list, packed, taking({"m3u", "zip"})),
              "/x/psx/Vale/Vale (Disc 1).zip");
    EXPECT_EQ(library::set_start(list, packed, taking({"m3u", "cue"})), "");
}

// What tells which game it is, a disc's own ID, is in the first of the files.
TEST(GameSet, IsKnownByItsFirstDisc)
{
    const library::GameSet discs = two_discs();
    EXPECT_EQ(library::first_file("/x/psx/Vale.m3u", &discs), "/x/psx/Vale/Vale (Disc 1).cue");
    EXPECT_EQ(library::first_file("/x/psx/Vale.m3u", nullptr), "/x/psx/Vale.m3u");
    EXPECT_EQ(library::first_file("/x/psx/Moor.chd", nullptr), "/x/psx/Moor.chd");

    const std::string zip = "http://nas:8080/api/roms/51/content/Vale.zip";
    EXPECT_TRUE(library::is_folder_on_server("/x/psx/Vale.m3u", zip));
    EXPECT_FALSE(library::is_folder_on_server("/x/psx/Vale.zip", zip)); // packed, or as 1.3 had it
    EXPECT_FALSE(library::is_folder_on_server("/x/psx/Vale.m3u",
                                              "http://nas:8080/api/roms/51/content/Vale.m3u"));
    EXPECT_FALSE(library::is_folder_on_server("/x/psx/Vale.m3u", "")); // the console's own
}

TEST(GameSet, IsAsLargeAsAllItsFiles)
{
    const std::string root = ::testing::TempDir() + "orion-game-set";
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root + "/Vale");
    const std::string list = root + "/Vale.m3u";
    const library::GameSet set = two_discs();
    for (const std::string &file : library::set_files(list, set))
        ASSERT_EQ(save::write_atomic(file, std::string(100, 'x')), "");
    const std::string text = library::set_text(set);
    ASSERT_EQ(save::write_atomic(list, text), "");
    EXPECT_EQ(library::game_bytes(list), text.size() + 500);

    const auto read = library::read_set(list);
    ASSERT_NE(read, nullptr);
    EXPECT_EQ(read->starts, set.starts);
    EXPECT_EQ(library::read_set(root + "/Moor.m3u"), nullptr); // not there
    EXPECT_EQ(library::read_set(library::set_files(list, set).front()), nullptr);

    // What goes with it is what ORION fetched, as far as it is there still; a
    // list of the player's own names games that stay.
    std::filesystem::remove(root + "/Vale/Vale (Disc 1).sbi");
    std::vector<std::string> its = library::set_files(list, set);
    its.pop_back();
    EXPECT_EQ(library::companion_files(list), its);
    EXPECT_EQ(library::copied_with(list), its);
    const std::string own = root + "/Own.m3u";
    ASSERT_EQ(save::write_atomic(own, "Vale/Vale (Disc 1).cue\nVale/Vale (Disc 2).cue\n"), "");
    EXPECT_EQ(library::companion_files(own), Names());
    ASSERT_EQ(save::write_atomic(root + "/Vale/Vale (Disc 1).sbi", "x"), "");

    // Deleted with all of it: the folder of its files goes when it is empty.
    ASSERT_EQ(save::write_atomic(root + "/Vale/notes of mine.txt", "mine"), "");
    const library::Erased erased = library::erase_game(list, library::set_files(list, *read));
    EXPECT_EQ(erased.failed, "");
    EXPECT_EQ(erased.files, 6);
    EXPECT_TRUE(std::filesystem::exists(root + "/Vale/notes of mine.txt"));
    EXPECT_FALSE(std::filesystem::exists(list));
    std::filesystem::remove(root + "/Vale/notes of mine.txt");
    ASSERT_EQ(save::write_atomic(root + "/Vale/last.bin", "x"), "");
    ASSERT_EQ(save::write_atomic(list, "x"), "");
    EXPECT_EQ(library::erase_game(list, {root + "/Vale/last.bin"}).files, 2);
    EXPECT_FALSE(std::filesystem::exists(root + "/Vale"));
    EXPECT_TRUE(std::filesystem::exists(root)); // the game's own folder stays
    std::filesystem::remove_all(root);
}

} // namespace
} // namespace hui
