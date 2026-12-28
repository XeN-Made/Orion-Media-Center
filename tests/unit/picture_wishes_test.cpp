// ORION Media Center - Tests: what the library's screen asks to be shown and copied.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/picture_wishes.hpp"

#include "core/save_file.hpp"
#include "orion/backdrop_copies.hpp"

#include <gtest/gtest.h>

#include <ctime>
#include <filesystem>
#include <string>
#include <unistd.h>
#include <utime.h>
#include <vector>

namespace hui
{
namespace
{

namespace fs = std::filesystem;

class PictureWishes : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        root_ = (fs::temp_directory_path() / ("hui-wishes-" + std::to_string(::getpid()))).string();
        fs::remove_all(root_);
        fs::create_directories(root_ + "/copies");
    }
    void TearDown() override
    {
        fs::remove_all(root_);
    }
    // A file with something in it, its folders made.
    std::string put(const std::string &file)
    {
        fs::create_directories(fs::path(file).parent_path());
        EXPECT_TRUE(save::write_atomic(file, "x").empty());
        return file;
    }
    // "The system has none", written so many seconds ago.
    void none(const std::string &id, std::time_t ago)
    {
        const std::string file = put(root_ + "/copies/" + id + ".none");
        utimbuf times = {};
        times.actime = times.modtime = std::time(nullptr) - ago;
        ASSERT_EQ(::utime(file.c_str(), &times), 0);
    }
    // A console title in a folder of its own under the root.
    library::Title app(const std::string &id, library::Source source = library::Source::folder)
    {
        library::Title title;
        title.id = id;
        title.name = id;
        title.source = source;
        title.path = root_ + "/apps/" + id;
        return title;
    }
    static library::Title game(const std::string &id)
    {
        library::Title title;
        title.id = id;
        title.system = "Handheld";
        title.path = "/roms/" + id + ".gba";
        return title;
    }

    std::string root_;
};

TEST(PictureWishesCells, AreTheFocusedRowTwoAboveAndWhatFollows)
{
    // Seven to a row, the focus on the first cell: five rows from the top.
    orion::Cells cells = orion::cells_near(0, 7, 100, 2, 5);
    EXPECT_EQ(cells.first, 0);
    EXPECT_EQ(cells.last, 35);
    // In the fourth row: from the start of the second, to five rows' worth
    // past the focus itself.
    cells = orion::cells_near(24, 7, 100, 2, 5);
    EXPECT_EQ(cells.first, 7);
    EXPECT_EQ(cells.last, 59);
    // At a row's end the rows above still start at their first cell, in a
    // grid of any width (eight to a row left one out, counted in sevens).
    cells = orion::cells_near(23, 8, 100, 2, 5);
    EXPECT_EQ(cells.first, 0);
    cells = orion::cells_near(31, 8, 100, 2, 5);
    EXPECT_EQ(cells.first, 8);
    EXPECT_EQ(cells.last, 71);
    // Never past the end, nor before the start.
    cells = orion::cells_near(95, 7, 100, 2, 5);
    EXPECT_EQ(cells.first, 77);
    EXPECT_EQ(cells.last, 100);
    cells = orion::cells_near(3, 7, 5, 2, 4);
    EXPECT_EQ(cells.first, 0);
    EXPECT_EQ(cells.last, 5);
}

TEST(PictureWishesCells, AnEmptyGridOrANarrowOneIsNoTrouble)
{
    orion::Cells cells = orion::cells_near(0, 7, 0, 2, 5);
    EXPECT_EQ(cells.first, 0);
    EXPECT_EQ(cells.last, 0);
    // No columns at all counts as one.
    cells = orion::cells_near(10, 0, 40, 2, 4);
    EXPECT_EQ(cells.first, 8);
    EXPECT_EQ(cells.last, 14);
    // A focus past the end names nothing.
    cells = orion::cells_near(50, 7, 10, 2, 5);
    EXPECT_GE(cells.last, cells.first);
    EXPECT_EQ(cells.last - cells.first, 0);
}

TEST(PictureWishesCrop, AWiderPictureLosesItsSidesEvenly)
{
    // 16:9 in a 7:5 tile.
    const orion::TileCrop crop = orion::crop_to_tile(1920, 1080, 1.4f);
    EXPECT_NEAR(crop.uv.w, 1.4f / (16.0f / 9.0f), 1e-5f);
    EXPECT_NEAR(crop.uv.x, (1.0f - crop.uv.w) * 0.5f, 1e-6f);
    EXPECT_NEAR(crop.uv.x + crop.uv.w + crop.uv.x, 1.0f, 1e-5f); // as much off each side
    EXPECT_FLOAT_EQ(crop.uv.y, 0.0f);
    EXPECT_FLOAT_EQ(crop.uv.h, 1.0f);
    EXPECT_FLOAT_EQ(crop.aspect, 1.4f); // it fills the tile
}

TEST(PictureWishesCrop, ANarrowerPictureIsShownWholeInItsOwnShape)
{
    const orion::TileCrop square = orion::crop_to_tile(512, 512, 1.4f);
    EXPECT_FLOAT_EQ(square.uv.x, 0.0f);
    EXPECT_FLOAT_EQ(square.uv.w, 1.0f);
    EXPECT_FLOAT_EQ(square.aspect, 1.0f);
    // Sizes that are none, and a tile of no shape, divide nothing by zero.
    const orion::TileCrop flat = orion::crop_to_tile(1024, 0, 1.4f);
    EXPECT_GT(flat.uv.w, 0.0f);
    EXPECT_FLOAT_EQ(flat.aspect, 1.4f);
    const orion::TileCrop thin = orion::crop_to_tile(1920, 1080, 0.0f);
    EXPECT_FLOAT_EQ(thin.aspect, 0.2f);
    EXPECT_GT(thin.uv.w, 0.0f);
}

// The system's background is asked for the titles that ship none.
TEST_F(PictureWishes, BackgroundsAreAskedForTitlesThatShipNone)
{
    std::vector<library::Title> titles = {app("PPSA90001"),
                                          app("PPSA90002"),
                                          app("PPSA90003"),
                                          app("PPSA90004"),
                                          app("PPSA90005"),
                                          game("marsh"),
                                          app("PPSA90006", library::Source::installed),
                                          app("elf-0123", library::Source::payload)};
    put(titles[0].path + "/sce_sys/pic0.png");
    put(titles[1].path + "/sce_sys/pic1.png");
    none("PPSA90004", 60);                     // the system had none a minute ago
    none("PPSA90005", 13 * 60 * 60);           // and none yesterday: asked again
    put(titles[6].path + "/sce_sys/pic0.png"); // not a folder ORION reads pictures from
    EXPECT_EQ(orion::backdrops_wanted(titles, root_ + "/copies"),
              (std::vector<std::string>{"PPSA90003", "PPSA90005", "PPSA90006"}));
    // An answer that old is gone, so the next "none" is dated anew.
    EXPECT_FALSE(fs::exists(root_ + "/copies/PPSA90005.none"));
    EXPECT_TRUE(fs::exists(root_ + "/copies/PPSA90004.none"));
    EXPECT_TRUE(orion::backdrops_wanted({}, root_ + "/copies").empty());
}

// The sharper icon is asked for titles shown from the small copy, and for
// the ones copied before (the system's may have changed).
TEST_F(PictureWishes, IconsAreAskedForSmallCopiesAndForCopiesMadeBefore)
{
    std::vector<library::Title> titles = {app("PPSA90001"), app("PPSA90002"), app("PPSA90003"),
                                          app("PPSA90004"), app("PPSA90005"), game("marsh")};
    titles[0].icon = "/data/shadowmount/icon-cache/PPSA90001.png";
    titles[1].icon = titles[1].path + "/sce_sys/icon0.png"; // its own, sharp already
    titles[2].icon = root_ + "/copies/PPSA90003.png";
    put(root_ + "/copies/PPSA90003.png");
    titles[3].icon = "/data/shadowmount/icon-cache/PPSA90004.png";
    none("PPSA90004", 60);
    titles[4].icon = "/data/shadowmount/icon-cache/PPSA90005.png";
    none("PPSA90005", 13 * 60 * 60);
    titles[5].icon = "/data/shadowmount/icon-cache/marsh.png"; // a game has box art, not this
    EXPECT_EQ(orion::icons_wanted(titles, root_ + "/copies"),
              (std::vector<std::string>{"PPSA90001", "PPSA90003", "PPSA90005"}));
    // "None" not long ago holds for a title with a copy too.
    put(root_ + "/copies/PPSA90004.png");
    EXPECT_EQ(orion::icons_wanted(titles, root_ + "/copies"),
              (std::vector<std::string>{"PPSA90001", "PPSA90003", "PPSA90005"}));
}

// A title's own music is asked for where its folder has none: not of games
// for emulators, nor of programs for the ELF loader.
TEST_F(PictureWishes, SongsAreAskedForTitlesThatShipNone)
{
    const std::vector<library::Title> titles = {app("PPSA90001"),
                                                app("PPSA90002"),
                                                app("PPSA90003", library::Source::image),
                                                app("PPSA90004", library::Source::installed),
                                                app("PPSA90005", library::Source::installed),
                                                game("marsh"),
                                                app("elf-0123", library::Source::payload)};
    put(titles[0].path + "/sce_sys/snd0.at9");
    put(root_ + "/copies/PPSA90003.at9"); // copied before: the system's may have changed
    none("PPSA90004", 60);
    none("PPSA90005", 13 * 60 * 60);
    EXPECT_EQ(orion::songs_wanted(titles, root_ + "/copies"),
              (std::vector<std::string>{"PPSA90002", "PPSA90003", "PPSA90005"}));
}

// A wide copy is made of the title's own picture, else of the system's.
TEST_F(PictureWishes, AWideCopyIsMadeOfItsOwnPictureElseTheSystems)
{
    const std::string wide = root_ + "/copies";
    const std::string backdrops = root_ + "/backdrops";
    const library::Title title = app("PPSA90001");
    EXPECT_EQ(orion::wide_source(title, wide, backdrops), ""); // nothing to make it of
    const std::string copy = put(backdrops + "/PPSA90001.png");
    EXPECT_EQ(orion::wide_source(title, wide, backdrops), copy);
    const std::string own = put(title.path + "/sce_sys/pic0.png");
    EXPECT_EQ(orion::wide_source(title, wide, backdrops), own);
    // Made already, or nothing to make it of not long ago: none is asked.
    none("PPSA90001", 60);
    EXPECT_EQ(orion::wide_source(title, wide, backdrops), "");
    none("PPSA90001", 13 * 60 * 60);
    EXPECT_EQ(orion::wide_source(title, wide, backdrops), own);
    put(wide + "/PPSA90001.tga");
    EXPECT_EQ(orion::wide_source(title, wide, backdrops), "");
}

} // namespace
} // namespace hui
