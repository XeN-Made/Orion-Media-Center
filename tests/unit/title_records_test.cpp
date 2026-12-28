// ORION Media Center - Tests: the games the player has something of, read from what ORION keeps.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/title_records.hpp"

#include "library/favourites.hpp"
#include "orion/prefs.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_set>

#include <unistd.h>

namespace hui
{
namespace
{

namespace fs = std::filesystem;
using Ids = std::unordered_set<std::string>;

class TitleRecords : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        root_ = fs::temp_directory_path() / ("orion-title-records-" + std::to_string(::getpid()));
        fs::remove_all(root_);
        state_ = (root_ / "data/orion").string();
        app_ = (root_ / "app0").string();
        fs::create_directories(state_);
        fs::create_directories(app_);
    }
    void TearDown() override
    {
        fs::remove_all(root_);
    }
    static void put(const std::string &path, const std::string &text)
    {
        fs::create_directories(fs::path(path).parent_path());
        std::ofstream(path) << text;
    }
    library::TitleRecords read() const
    {
        return orion::read_title_records(state_, app_);
    }

    fs::path root_;
    std::string state_;
    std::string app_;
};

// Everything the player can set for a game counts, in whichever way ORION
// keeps it. A console's title is the same everywhere, so it is not asked for.
TEST_F(TitleRecords, EverythingThePlayerSetsForAGameCounts)
{
    orion::LibraryPrefs prefs;
    const std::string rpgs = prefs.add_tab("RPGs").id;
    const std::string mine = prefs.add_label("MINE", 0xff112233u, 0xffffffffu).id;
    prefs.set_title_name("rom-000000000001", "Moss");
    prefs.set_title_label("rom-000000000002", mine);
    ASSERT_TRUE(prefs.set_title_hidden("rom-000000000003", true));
    ASSERT_TRUE(prefs.place("rom-000000000004", rpgs));
    ASSERT_TRUE(prefs.copy_to("rom-000000000005", rpgs));
    prefs.set_game_player("rom-000000000006", "ps5sx2");
    prefs.set_title_order("all", {"PPSA90101", "rom-000000000007"});
    ASSERT_TRUE(orion::save_prefs(state_, prefs));
    ASSERT_TRUE(library::save_favourites(state_, {"PPSA90102", "rom-000000000008"}));
    put(state_ + "/custom-art/rom-000000000009.png", "a picture");
    put(state_ + "/hover-music/rom-00000000000a.ogg", "a song");
    put(state_ + "/case-scans/rom-00000000000b.jpg", "a scan");
    const library::TitleRecords records = read();
    EXPECT_EQ(records.kept,
              (Ids{"rom-000000000001", "rom-000000000002", "rom-000000000003", "rom-000000000004",
                   "rom-000000000005", "rom-000000000006", "rom-000000000007", "rom-000000000008",
                   "rom-000000000009", "rom-00000000000a", "rom-00000000000b"}));
    EXPECT_EQ(records.hidden, Ids{"rom-000000000003"});
    EXPECT_TRUE(records.played.empty());
}

// A game that was only played is one the records know, not one the player
// set anything for.
TEST_F(TitleRecords, TheGamesThatWerePlayedAreApart)
{
    put(app_ + "/play-log.txt", "1000 4600 rom-0123456789ab\n5000 5900 PPSA90101\n");
    put(state_ + "/play-log.txt", "7000 7300 rom-ba9876543210");
    const library::TitleRecords records = read();
    EXPECT_TRUE(records.kept.empty());
    EXPECT_EQ(records.played, (Ids{"rom-0123456789ab", "rom-ba9876543210"}));
}

// Only what is an ID: a name may begin like one, and a file may be cut short.
TEST_F(TitleRecords, OnlyWholeIdsCount)
{
    put(state_ + "/library.json", R"({"title_names": {"CUSA00001": "rom-hack: rom-rom-00000000)"
                                  R"(000c", "rom-00000000000G": "x"}, "tabs": "rom-0000)");
    EXPECT_EQ(read().kept, Ids{"rom-00000000000c"});
    EXPECT_TRUE(read().hidden.empty());
    put(state_ + "/library.json", R"({"hidden_titles": ["CUSA00001", 7, "rom-00000000000d"]})");
    EXPECT_EQ(read().hidden, Ids{"rom-00000000000d"});
    // Nothing kept at all, as on the first start, or with nowhere to keep it.
    fs::remove(state_ + "/library.json");
    EXPECT_TRUE(read().kept.empty());
    const library::TitleRecords none = orion::read_title_records("", "");
    EXPECT_TRUE(none.kept.empty());
    EXPECT_TRUE(none.played.empty());
}

} // namespace
} // namespace hui
