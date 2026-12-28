// ORION Media Center - Tests: a game copied off a network drive comes with all its files.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/share_copy.hpp"

#include "core/save_file.hpp"
#include "library/game_files.hpp"
#include "stand_in_console.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include <unistd.h>

namespace hui
{
namespace
{

namespace fs = std::filesystem;
using Names = std::vector<std::string>;

// A NAS with a folder of PS1 games, and what ORION brings from it.
class ShareCopy : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        const auto *test = ::testing::UnitTest::GetInstance()->current_test_info();
        root_ = fs::temp_directory_path() /
                ("orion-copy-" + std::string(test->name()) + "-" + std::to_string(::getpid()));
        fs::remove_all(root_);
        fs::create_directories(root_ / "nas/roms/psx");
        fs::create_directories(state());
        console_.add_drive("192.0.2.20", "games", (root_ / "nas").string());
        console_.set_drive_pace(
            [this](const std::string &path)
            {
                asked_.push_back(path);
                if (path == last_)
                    console_.remove_drive("192.0.2.20", "games");
            });
        orion::Share share;
        ASSERT_TRUE(orion::parse_share_address("\\\\192.0.2.20\\games\\roms", &share));
        orion::add_share(shares_, share);
        ASSERT_TRUE(orion::save_shares(state(), shares_));
    }
    void TearDown() override
    {
        fs::remove_all(root_);
    }

    std::string state() const
    {
        return (root_ / "state").string();
    }
    // The PS1 folder there, and ORION's own.
    fs::path nas() const
    {
        return root_ / "nas/roms/psx";
    }
    fs::path here() const
    {
        return root_ / "state/shares/s1/psx";
    }
    static void put(const fs::path &file, const std::string &text)
    {
        fs::create_directories(file.parent_path());
        ASSERT_EQ(save::write_atomic(file.string(), text), "");
    }
    static std::string text_of(const fs::path &file)
    {
        std::string text;
        return save::read_file(file.string(), &text) ? text : "(not there)";
    }
    // What the game's copy says: nothing when it worked.
    std::string copy(const std::string &name)
    {
        std::string error;
        asked_.clear();
        along_.whole = 0;
        const bool ok = orion::download_share_file(state(), "smb://s1/roms/psx/" + name,
                                                   (here() / name).string(), &along_, &error);
        EXPECT_EQ(ok, error.empty());
        EXPECT_EQ(along_.running, 0u);
        return error;
    }
    // Every file ORION has of the drive's, on its way or whole.
    Names files() const
    {
        Names names;
        if (fs::exists(here()))
        {
            for (const auto &entry : fs::recursive_directory_iterator(here()))
            {
                if (!entry.is_directory())
                    names.push_back(fs::relative(entry.path(), here()).string());
            }
        }
        std::sort(names.begin(), names.end());
        return names;
    }

    fs::path root_;
    testing::StandInConsole console_;
    std::vector<orion::Share> shares_;
    std::string last_; // the PC goes off after this file
    Names asked_;      // the files asked of it, in order
    orion::CameAlong along_;
};

TEST_F(ShareCopy, NamesWhatIsWrong)
{
    std::string error;
    EXPECT_FALSE(
        orion::download_share_file(state(), "http://x/y", state() + "/a", &along_, &error));
    EXPECT_EQ(error, "not a network drive's file");
    EXPECT_FALSE(
        orion::download_share_file(state(), "smb://s2/gba/a.gba", state() + "/a", &along_, &error));
    EXPECT_EQ(error, "that network drive is no longer set up");
    EXPECT_NE(copy("Fen.chd").find("STATUS_OBJECT_NAME_NOT_FOUND"), std::string::npos);
}

TEST_F(ShareCopy, AGameThatIsOneFileComesByItself)
{
    put(nas() / "Fen.chd", "a disc");
    put(nas() / "Fen.bin", "another");
    EXPECT_EQ(copy("Fen.chd"), "");
    EXPECT_EQ(files(), Names{"Fen.chd"});
    EXPECT_EQ(asked_, Names{"roms/psx/Fen.chd"});
    EXPECT_EQ(along_.whole, 0u);
    EXPECT_TRUE(orion::is_share_copy(state(), (here() / "Fen.chd").string()));
    EXPECT_FALSE(orion::is_share_copy(state(), (nas() / "Fen.chd").string()));
    EXPECT_FALSE(orion::is_share_copy("", "/shares/Fen.chd"));
}

// The sheet came alone: 230 bytes that no emulator finds a disc in.
TEST_F(ShareCopy, ADiscComesWithItsTracks)
{
    put(nas() / "Fen.cue", "FILE \"Fen (Track 1).bin\" BINARY\nFILE \"cd\\Fen 2.wav\" WAVE\n");
    put(nas() / "Fen (Track 1).bin", "track one");
    put(nas() / "cd/Fen 2.wav", "music");
    put(nas() / "Moor.bin", "another game");
    EXPECT_EQ(copy("Fen.cue"), "");
    EXPECT_EQ(files(), (Names{"Fen (Track 1).bin", "Fen.cue", "cd/Fen 2.wav"}));
    EXPECT_EQ(text_of(here() / "Fen.cue"), text_of(nas() / "Fen.cue"));
    EXPECT_EQ(text_of(here() / "Fen (Track 1).bin"), "track one");
    EXPECT_EQ(text_of(here() / "cd/Fen 2.wav"), "music");
    EXPECT_EQ(along_.whole, 14u); // the tracks: the sheet is the download's own
}

TEST_F(ShareCopy, EverySheetBringsItsFiles)
{
    put(nas() / "Glass.gdi", "2\n1 0 4 2352 track01.bin 0\n2 756 0 2352 track02.raw 0\n");
    put(nas() / "track01.bin", "1");
    put(nas() / "track02.raw", "2");
    put(nas() / "Reed.ccd", "[CloneCD]");
    put(nas() / "Reed.img", "i");
    put(nas() / "Reed.sub", "s");
    put(nas() / "Vale.mds", "MEDIA DESCRIPTOR");
    put(nas() / "Vale.mdf", "v");
    for (const char *sheet : {"Glass.gdi", "Reed.ccd", "Vale.mds"})
        EXPECT_EQ(copy(sheet), "") << sheet;
    EXPECT_EQ(files(), (Names{"Glass.gdi", "Reed.ccd", "Reed.img", "Reed.sub", "Vale.mdf",
                              "Vale.mds", "track01.bin", "track02.raw"}));
}

// A list of discs, each a file or a sheet with tracks of its own.
TEST_F(ShareCopy, AListComesWithItsDiscs)
{
    put(nas() / "Fen.m3u", "Fen (Disc 1).cue\r\nFen (Disc 2).chd\r\nFen (Disc 1).cue\r\n");
    put(nas() / "Fen (Disc 1).cue", "FILE \"Fen (Disc 1).bin\" BINARY\n");
    put(nas() / "Fen (Disc 1).bin", "one");
    put(nas() / "Fen (Disc 2).chd", "two");
    EXPECT_EQ(copy("Fen.m3u"), "");
    EXPECT_EQ(files(),
              (Names{"Fen (Disc 1).bin", "Fen (Disc 1).cue", "Fen (Disc 2).chd", "Fen.m3u"}));
    EXPECT_EQ(asked_, (Names{"roms/psx/Fen.m3u", "roms/psx/Fen (Disc 1).cue",
                             "roms/psx/Fen (Disc 1).bin", "roms/psx/Fen (Disc 2).chd"}));
}

// Two discs that have their music in one file.
TEST_F(ShareCopy, WhatTwoDiscsShareComesOnce)
{
    put(nas() / "Fen.m3u", "Fen (Disc 1).cue\nFen (Disc 2).cue\n");
    for (const char *disc : {"Fen (Disc 1)", "Fen (Disc 2)"})
    {
        put(nas() / (std::string(disc) + ".cue"),
            "FILE \"" + std::string(disc) + ".bin\" BINARY\nFILE \"Fen.wav\" WAVE\n");
        put(nas() / (std::string(disc) + ".bin"), disc);
    }
    put(nas() / "Fen.wav", "music");
    EXPECT_EQ(copy("Fen.m3u"), "");
    EXPECT_EQ(std::count(asked_.begin(), asked_.end(), "roms/psx/Fen.wav"), 1);
    EXPECT_EQ(files().size(), 6u);
}

// Copied for another game, or before: not again.
TEST_F(ShareCopy, WhatIsHereStays)
{
    put(nas() / "Fen.m3u", "Fen (Disc 1).cue\nFen (Disc 2).cue\n");
    for (const char *disc : {"Fen (Disc 1)", "Fen (Disc 2)"})
    {
        put(nas() / (std::string(disc) + ".cue"), "FILE \"" + std::string(disc) + ".bin\" BINARY");
        put(nas() / (std::string(disc) + ".bin"), "there");
    }
    put(here() / "Fen (Disc 1).bin", "here");
    EXPECT_EQ(copy("Fen (Disc 2).cue"), "");
    EXPECT_EQ(copy("Fen.m3u"), "");
    EXPECT_EQ(asked_, (Names{"roms/psx/Fen.m3u", "roms/psx/Fen (Disc 1).cue"}));
    EXPECT_EQ(files().size(), 5u);
    EXPECT_EQ(text_of(here() / "Fen (Disc 1).bin"), "here");
    // A list whose discs are here, and one of them without its tracks.
    fs::remove(here() / "Fen (Disc 2).bin");
    fs::remove(here() / "Fen.m3u");
    EXPECT_EQ(copy("Fen.m3u"), "");
    EXPECT_EQ(asked_, (Names{"roms/psx/Fen.m3u", "roms/psx/Fen (Disc 2).bin"}));
    EXPECT_EQ(files().size(), 5u);
}

// An image the player gave another name, the sheet still naming the old one.
TEST_F(ShareCopy, AnImageOfTheSheetsNameComesWhereItsFilesAreNotThere)
{
    put(nas() / "Fen.cue", "FILE \"FEN_USA.BIN\" BINARY\n");
    put(nas() / "Fen.img", "a disc");
    EXPECT_EQ(copy("Fen.cue"), "");
    EXPECT_EQ(files(), (Names{"Fen.cue", "Fen.img"}));
    EXPECT_EQ(library::image_beside((here() / "Fen.cue").string()), (here() / "Fen.img").string());
    // A sheet with nothing in it.
    put(nas() / "Moor.cue", "");
    put(nas() / "Moor.bin", "a disc");
    EXPECT_EQ(copy("Moor.cue"), "");
    EXPECT_EQ(files(), (Names{"Fen.cue", "Fen.img", "Moor.bin", "Moor.cue"}));
}

// One track of several is missing: the game comes, and the log says so.
TEST_F(ShareCopy, ATrackTheDriveDoesNotHaveIsPassedOver)
{
    put(nas() / "Fen.cue", "FILE \"Fen 1.bin\" BINARY\nFILE \"Fen 2.bin\" BINARY\n");
    put(nas() / "Fen 1.bin", "one");
    put(nas() / "Reed.ccd", "[CloneCD]");
    put(nas() / "Reed.img", "a disc without its .sub");
    EXPECT_EQ(copy("Fen.cue"), "");
    EXPECT_EQ(copy("Reed.ccd"), "");
    EXPECT_EQ(files(), (Names{"Fen 1.bin", "Fen.cue", "Reed.ccd", "Reed.img"}));
    const std::string log = text_of(root_ / "state/shares.txt");
    EXPECT_NE(log.find("copied roms/psx/Fen.cue, but the drive has no Fen 2.bin"),
              std::string::npos)
        << log;
    EXPECT_EQ(log.find("Reed"), std::string::npos) << log;
}

TEST_F(ShareCopy, ASheetWithoutADiscIsNotCopied)
{
    put(nas() / "Fen.cue", "FILE \"Fen 1.bin\" BINARY\nFILE \"Fen 2.bin\" BINARY\n");
    EXPECT_EQ(copy("Fen.cue"), "Fen 1.bin: No such file or directory");
    put(nas() / "Reed.ccd", "[CloneCD]");
    put(nas() / "Reed.sub", "not a disc by itself");
    EXPECT_EQ(copy("Reed.ccd"), "Reed.img: No such file or directory");
    put(nas() / "Moor.cue", "");
    EXPECT_EQ(copy("Moor.cue"), "Moor.cue: No such file or directory");
    put(nas() / "Fen.m3u", "Fen.cue\nFen (Disc 2).cue\n");
    EXPECT_EQ(copy("Fen.m3u"), "Fen.cue: No such file or directory");
    EXPECT_EQ(files(), Names{});
    // One disc of the two has its tracks: the other's sheet is not kept.
    put(nas() / "Fen (Disc 2).cue", "FILE \"Fen (Disc 2).bin\" BINARY\n");
    put(nas() / "Fen (Disc 2).bin", "two");
    EXPECT_EQ(copy("Fen.m3u"), "");
    EXPECT_EQ(files(), (Names{"Fen (Disc 2).bin", "Fen (Disc 2).cue", "Fen.m3u"}));
    // Nor is what else there is of such a disc.
    put(nas() / "Reed.m3u", "Reed.ccd\nReed (Disc 2).chd\n");
    put(nas() / "Reed (Disc 2).chd", "two");
    EXPECT_EQ(copy("Reed.m3u"), "");
    EXPECT_EQ(asked_, (Names{"roms/psx/Reed.m3u", "roms/psx/Reed.ccd", "roms/psx/Reed.img",
                             "roms/psx/Reed.sub", "roms/psx/Reed (Disc 2).chd"}));
    EXPECT_EQ(files(), (Names{"Fen (Disc 2).bin", "Fen (Disc 2).cue", "Fen.m3u",
                              "Reed (Disc 2).chd", "Reed.m3u"}));
}

// Nothing outside the sheet's own folder is asked for, or written to.
TEST_F(ShareCopy, NamesThatLeadElsewhereAreNotFollowed)
{
    put(nas() / "Fen.m3u", "../Up.chd\n/roms/Top.chd\nFen... What.chd\n");
    put(nas() / "Fen... What.chd", "a disc");
    put(root_ / "nas/roms/Up.chd", "up");
    put(root_ / "nas/roms/Top.chd", "top");
    EXPECT_EQ(copy("Fen.m3u"), "");
    EXPECT_EQ(asked_, (Names{"roms/psx/Fen.m3u", "roms/psx/Fen... What.chd"}));
    EXPECT_FALSE(fs::exists(root_ / "state/shares/s1/Up.chd"));
    put(nas() / "Moor.m3u", "../Up.chd\n");
    EXPECT_EQ(copy("Moor.m3u"), "../Up.chd: No such file or directory");
}

// A list of games is no game: it would bring all of them along.
TEST_F(ShareCopy, AListOfGamesIsNotCopied)
{
    std::string games;
    for (int i = 0; i < 99; ++i)
    {
        games += "Disc " + std::to_string(i) + ".chd\n";
        put(nas() / ("Disc " + std::to_string(i) + ".chd"), "x");
    }
    put(nas() / "Many.m3u", games);
    put(nas() / "All.m3u", games + "One more.chd\n");
    EXPECT_EQ(copy("All.m3u"), "too many files");
    EXPECT_EQ(asked_, Names{"roms/psx/All.m3u"});
    EXPECT_EQ(files(), Names{});
    EXPECT_EQ(copy("Many.m3u"), "");
    EXPECT_EQ(files().size(), 100u);
}

// The PC goes off in the middle: nothing is left that looks like a game, and
// the next try brings all of it.
TEST_F(ShareCopy, ADriveThatGoesAwayLeavesNothing)
{
    put(nas() / "Fen.m3u", "Fen (Disc 1).cue\nFen (Disc 2).chd\n");
    put(nas() / "Fen (Disc 1).cue",
        "FILE \"Fen (Track 1).bin\" BINARY\nFILE \"Fen (Track 2).bin\" BINARY\n");
    put(nas() / "Fen (Track 1).bin", "one");
    put(nas() / "Fen (Track 2).bin", "two");
    put(nas() / "Fen (Disc 2).chd", "disc two");
    for (const char *last : {"roms/psx/Fen.m3u", "roms/psx/Fen (Disc 1).cue",
                             "roms/psx/Fen (Track 1).bin", "roms/psx/Fen (Track 2).bin"})
    {
        last_ = last;
        EXPECT_NE(copy("Fen.m3u"), "") << last;
        EXPECT_EQ(asked_.back(), last);
        EXPECT_EQ(files(), Names{}) << last;
        console_.add_drive("192.0.2.20", "games", (root_ / "nas").string());
    }
    last_.clear();
    EXPECT_EQ(copy("Fen.m3u"), "");
    EXPECT_EQ(files().size(), 5u);
}

// A track that cannot be given its name: none of the others stays either.
TEST_F(ShareCopy, WhatCannotBePutInPlaceIsRemoved)
{
    put(nas() / "Fen.cue", "FILE \"Fen 1.bin\" BINARY\nFILE \"Fen 2.bin\" BINARY\n");
    put(nas() / "Fen 1.bin", "one");
    put(nas() / "Fen 2.bin", "two");
    put(here() / "Fen 1.bin/in the way.txt", "a folder of the track's name");
    EXPECT_NE(copy("Fen.cue").find("cannot rename the download"), std::string::npos);
    EXPECT_EQ(files(), Names{"Fen 1.bin/in the way.txt"});
}

// ORION 1.3 copied the sheet and nothing else. As long as that is here the
// game counts as copied.
TEST_F(ShareCopy, SheetsThatCameAloneAreRemoved)
{
    put(here() / "Lone.cue", "FILE \"Lone.bin\" BINARY\n");
    put(here() / "Lone.m3u", "Lone.cue\n");
    put(here() / "Glass.gdi", "1\n1 0 4 2352 track01.bin 0\n");
    put(here() / "Whole.cue", "FILE \"Whole.bin\" BINARY\n");
    put(here() / "Whole.bin", "a disc");
    put(here() / "Renamed.cue", "FILE \"old.bin\" BINARY\n");
    put(here() / "Renamed.bin", "a disc");
    put(here() / "Half.m3u", "Half (Disc 1).chd\nHalf (Disc 2).chd\n");
    put(here() / "Half (Disc 2).chd", "a disc");
    put(here() / "Plain.chd", "a disc");
    // A drive the player removed, and what is none of ORION's copies.
    put(root_ / "state/shares/s9/psx/Lone.cue", "FILE \"Lone.bin\" BINARY\n");
    put(root_ / "state/shares/s1/Lone.cue", "FILE \"Lone.bin\" BINARY\n");
    put(root_ / "state/romm/games/psx/Lone.cue", "FILE \"Lone.bin\" BINARY\n");
    const Names kept = {"Half (Disc 2).chd", "Half.m3u",  "Plain.chd", "Renamed.bin",
                        "Renamed.cue",       "Whole.bin", "Whole.cue"};
    EXPECT_EQ(orion::remove_lone_sheets(state(), shares_), 3);
    EXPECT_EQ(files(), kept);
    EXPECT_EQ(orion::remove_lone_sheets(state(), shares_), 0);
    EXPECT_EQ(files(), kept);
    for (const char *file : {"shares/s9/psx", "shares/s1", "romm/games/psx"})
        EXPECT_TRUE(fs::exists(root_ / "state" / file / "Lone.cue")) << file;

    // RomM's the same way, while its server is set up. The files of a game
    // that is a folder there are none of them.
    put(root_ / "state/romm/games/psx/Vale/Lone.cue", "FILE \"Lone.bin\" BINARY\n");
    EXPECT_EQ(orion::remove_lone_sheets(state(), shares_, true), 1);
    EXPECT_FALSE(fs::exists(root_ / "state/romm/games/psx/Lone.cue"));
    EXPECT_TRUE(fs::exists(root_ / "state/romm/games/psx/Vale/Lone.cue"));
    EXPECT_EQ(files(), kept);
}

} // namespace
} // namespace hui
