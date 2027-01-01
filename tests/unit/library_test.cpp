// ORION Media Center - Tests: reading the console library.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// tests/fixtures/library is laid out like a console's /data: invented titles
// in homebrew/ (folders, images and things that are not titles) and
// ShadowMountPlus's icon cache.

#include "core/save_file.hpp"
#include "library/favourites.hpp"
#include "library/library.hpp"
#include "library/game_machines.hpp"
#include "library/case_templates.hpp"
#include "library/case_shapes.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace hui
{
namespace
{

using library::Category;
using library::Platform;
using library::Source;
using library::Title;

std::string fixture()
{
    return std::string(HUI_SOURCE_DIR) + "/tests/fixtures/library";
}

std::vector<Title> scan_fixture(std::vector<std::string> exclude = {})
{
    library::ScanOptions options;
    options.roots = {fixture() + "/homebrew"};
    options.icon_cache = fixture() + "/icon-cache";
    options.exclude = std::move(exclude);
    return library::scan(options);
}

const Title *find(const std::vector<Title> &titles, const std::string &id)
{
    for (const Title &title : titles)
    {
        if (title.id == id)
            return &title;
    }
    return nullptr;
}
// The result points into the vector: keep it alive.
const Title *find(std::vector<Title> &&titles, const std::string &id) = delete;

// A PS5 game's folder, as one is installed: its metadata and its icon. Returns
// the folder.
std::string put_game(const std::string &folder, const std::string &id, const std::string &name)
{
    std::filesystem::create_directories(folder + "/sce_sys");
    EXPECT_EQ(save::write_atomic(folder + "/sce_sys/param.json",
                                 R"({"titleId": ")" + id +
                                     R"(", "contentVersion": "01.020.000", "localizedParameters": )"
                                     R"({"defaultLanguage": "en-US", "en-US": {"titleName": ")" +
                                     name + R"("}}})"),
              "");
    EXPECT_EQ(save::write_atomic(folder + "/sce_sys/icon0.png", "icon"), "");
    return folder;
}

TEST(Library, FindsEveryTitleSortedByName)
{
    const std::vector<Title> titles = scan_fixture();
    ASSERT_EQ(titles.size(), 7u);
    const char *expected[] = {"Ciel Ouvert",     "Glyph Garden", "Lantern Row",   "Pocket Cinema",
                              "Starfall Arcade", "Tidal Echo",   "Velvet Circuit"};
    for (std::size_t i = 0; i < titles.size(); ++i)
        EXPECT_EQ(titles[i].name, expected[i]) << i;
}

TEST(Library, ReadsFolderMetadata)
{
    const std::vector<Title> titles = scan_fixture();
    const Title *title = find(titles, "PPSA90101");
    ASSERT_NE(title, nullptr);
    EXPECT_EQ(title->version, "01.002.000");
    EXPECT_EQ(title->category, Category::game);
    EXPECT_EQ(title->platform, Platform::ps5);
    // The folder wins over the image of the same title next to it.
    EXPECT_EQ(title->source, Source::folder);
    EXPECT_EQ(title->path, fixture() + "/homebrew/PPSA90101");
    EXPECT_EQ(title->icon, fixture() + "/homebrew/PPSA90101/sce_sys/icon0.png");

    // The folder name does not matter, only its metadata.
    const Title *media = find(titles, "PPSA90102");
    ASSERT_NE(media, nullptr);
    EXPECT_EQ(media->category, Category::media);
    EXPECT_EQ(media->path, fixture() + "/homebrew/Pocket Cinema");
}

TEST(Library, PrefersTheDefaultLanguage)
{
    const std::vector<Title> titles = scan_fixture();
    const Title *title = find(titles, "PPSA90108");
    ASSERT_NE(title, nullptr);
    EXPECT_EQ(title->name, "Ciel Ouvert");
}

TEST(Library, ReadsPs4ParamSfo)
{
    const std::vector<Title> titles = scan_fixture();
    const Title *title = find(titles, "CUSA90106");
    ASSERT_NE(title, nullptr);
    EXPECT_EQ(title->name, "Lantern Row");
    EXPECT_EQ(title->version, "01.05");
    EXPECT_EQ(title->platform, Platform::ps4);
    EXPECT_EQ(title->category, Category::game);
    EXPECT_FALSE(title->icon.empty());
}

TEST(Library, NamesImagesAndTakesTheirIconFromTheCache)
{
    const std::vector<Title> titles = scan_fixture();
    const Title *tidal = find(titles, "PPSA90104");
    ASSERT_NE(tidal, nullptr);
    EXPECT_EQ(tidal->name, "Tidal Echo");
    EXPECT_EQ(tidal->source, Source::image);
    // The largest cached icon, even though a smaller one is newer.
    EXPECT_EQ(tidal->icon, fixture() + "/icon-cache/PPSA90104-256-900-1.png");

    const Title *velvet = find(titles, "PPSA90105");
    ASSERT_NE(velvet, nullptr);
    EXPECT_EQ(velvet->name, "Velvet Circuit");
    EXPECT_TRUE(velvet->icon.empty());
}

TEST(Library, FallsBackToTheIconCacheForFolders)
{
    const std::vector<Title> titles = scan_fixture();
    const Title *title = find(titles, "PPSA90103");
    ASSERT_NE(title, nullptr);
    EXPECT_EQ(title->icon, fixture() + "/icon-cache/PPSA90103-128-1000-1.png");
}

TEST(Library, LeavesOutExcludedTitles)
{
    const std::vector<Title> titles = scan_fixture({"PPSA90101", "PPSA90104"});
    EXPECT_EQ(titles.size(), 5u);
    EXPECT_EQ(find(titles, "PPSA90101"), nullptr);
    EXPECT_EQ(find(titles, "PPSA90104"), nullptr);
}

TEST(Library, MissingRootsGiveAnEmptyLibrary)
{
    library::ScanOptions options;
    options.roots = {fixture() + "/does-not-exist"};
    options.icon_cache = fixture() + "/also-missing";
    EXPECT_TRUE(library::scan(options).empty());
}

// ShadowMountPlus finds games in etaHEN/games folders and on the drives'
// roots too; ORION lists what it can mount.
TEST(Library, LooksWhereShadowMountPlusLooks)
{
    const library::ScanOptions options = library::console_defaults();
    const auto has = [&](const char *root)
    { return std::find(options.roots.begin(), options.roots.end(), root) != options.roots.end(); };
    EXPECT_TRUE(has("/data/homebrew"));
    EXPECT_TRUE(has("/data/etaHEN/games"));
    EXPECT_TRUE(has("/mnt/usb3/etaHEN/games"));
    EXPECT_TRUE(has("/mnt/ext1/homebrew"));
    EXPECT_TRUE(has("/mnt/usb0"));
    EXPECT_EQ(options.depth, 1);
}

TEST(Library, FollowsShadowMountPlusSettings)
{
    library::ScanOptions options = library::console_defaults();
    library::follow_shadowmount(&options,
                                "[config]\nversion = 2\n\n[scan]\ndepth = 2\n"
                                "path = /mnt/usb0/MyGames/\npath = relative/ignored\n"
                                "# path = /mnt/usb1/commented\n[web]\npath = /not/a/scan/root\n",
                                "/mnt/usb0/One/PPSA12345\n# a note\n\n  /data/two.ffpkg  \n");
    // Its paths replace the built-in ones, as they do for it.
    EXPECT_EQ(options.roots, (std::vector<std::string>{"/mnt/usb0/MyGames"}));
    EXPECT_EQ(options.depth, 2);
    EXPECT_EQ(options.titles,
              (std::vector<std::string>{"/mnt/usb0/One/PPSA12345", "/data/two.ffpkg"}));

    // The older file: scanpath= anywhere, recursive_scan for depth 2.
    library::ScanOptions old = library::console_defaults();
    library::follow_shadowmount(&old, "scanpath=/mnt/usb1/ps5\nrecursive_scan=1\n", "");
    EXPECT_EQ(old.roots, (std::vector<std::string>{"/mnt/usb1/ps5"}));
    EXPECT_EQ(old.depth, 2);

    // No paths of the player's: the built-in ones stay.
    library::ScanOptions none = library::console_defaults();
    library::follow_shadowmount(&none, "# scanpath=/data/homebrew\ndebug=1\n", "");
    EXPECT_EQ(none.roots, library::console_defaults().roots);
}

TEST(Library, ScansOneLevelDeeperAtDepthTwo)
{
    library::ScanOptions options;
    options.roots = {fixture()}; // its games are one folder down, in homebrew
    options.icon_cache = fixture() + "/icon-cache";
    EXPECT_TRUE(library::scan(options).empty());
    options.depth = 2;
    EXPECT_EQ(library::scan(options).size(), 7u);
}

TEST(Library, ListsSingleGamesWhereverTheyAre)
{
    library::ScanOptions options;
    options.icon_cache = fixture() + "/icon-cache";
    options.titles = {fixture() + "/homebrew/PPSA90103",
                      fixture() + "/homebrew/Velvet Circuit-PPSA90105-USA.ffpkg",
                      fixture() + "/homebrew/missing"};
    const std::vector<Title> titles = library::scan(options);
    ASSERT_EQ(titles.size(), 2u);
    EXPECT_NE(find(titles, "PPSA90103"), nullptr);
    const Title *image = find(titles, "PPSA90105");
    ASSERT_NE(image, nullptr);
    EXPECT_EQ(image->source, Source::image);
}

TEST(Library, ParsesImageNames)
{
    Title title;
    ASSERT_TRUE(library::parse_image_name("PPSA01234 - Some Title.ffpfsc", &title));
    EXPECT_EQ(title.id, "PPSA01234");
    EXPECT_EQ(title.name, "Some Title");
    EXPECT_EQ(title.source, Source::image);

    ASSERT_TRUE(library::parse_image_name("PPSA01234.FFPKG", &title));
    EXPECT_EQ(title.name, "PPSA01234");

    ASSERT_TRUE(library::parse_image_name("Some Title-CUSA01234-USA.exfat", &title));
    EXPECT_EQ(title.id, "CUSA01234");
    EXPECT_EQ(title.name, "Some Title");
    EXPECT_EQ(title.platform, Platform::ps4);

    // A release name: the group's tag goes, dots are spaces.
    ASSERT_TRUE(library::parse_image_name("[SPSX]-Planet.Zoo-PPSA18026-EUR-v01.009.002-EXFAT.exfat",
                                          &title));
    EXPECT_EQ(title.id, "PPSA18026");
    EXPECT_EQ(title.name, "Planet Zoo");
    ASSERT_TRUE(library::parse_image_name("Lantern_Row_(USA)-PPSA01234.ffpkg", &title));
    EXPECT_EQ(title.name, "Lantern Row");
    ASSERT_TRUE(library::parse_image_name("Mr. Quiet Bay - PPSA01234.ffpfsc", &title));
    EXPECT_EQ(title.name, "Mr. Quiet Bay"); // a name with spaces keeps its dots

    // The ID in brackets: they go with it.
    for (const char *file : {"Quiet Bay [PPSA01234].ffpkg", "Quiet Bay (PPSA01234).ffpkg",
                             "[PPSA01234] Quiet Bay.ffpkg", "(PPSA01234)-Quiet_Bay.ffpkg",
                             "Quiet.Bay.[PPSA01234][v1.02].ffpkg"})
    {
        ASSERT_TRUE(library::parse_image_name(file, &title)) << file;
        EXPECT_EQ(title.name, "Quiet Bay") << file;
    }

    // The letters of other scripts are letters: such a name was taken for none.
    ASSERT_TRUE(library::parse_image_name("PPSA01234 - Маяк.ffpkg", &title));
    EXPECT_EQ(title.name, "Маяк");
    ASSERT_TRUE(library::parse_image_name("Фарос_[PPSA01234].exfat", &title));
    EXPECT_EQ(title.name, "Фарос");
    ASSERT_TRUE(library::parse_image_name("PPSA01234 – ….ffpkg", &title));
    EXPECT_EQ(title.name, "PPSA01234") << "signs only";

    // A tag alone before the ID hides no name behind it.
    ASSERT_TRUE(library::parse_image_name("[SPSX]-PPSA01234-Quiet.Bay-EUR.exfat", &title));
    EXPECT_EQ(title.name, "Quiet Bay-EUR");
    ASSERT_TRUE(library::parse_image_name("(USA) PPSA01234 - Quiet Bay.exfat", &title));
    EXPECT_EQ(title.name, "Quiet Bay");

    // What tools write beside the ID says nothing of the game: the ID does,
    // and tells two of them apart.
    for (const char *file :
         {"PPSA01234-app0.ffpkg", "app0_PPSA01234.exfat", "PPSA01234_v1.02.exfat",
          "PPSA01234_01.000.000.ffpkg", "[SPSX]-PPSA01234-EUR-v01.009.002-EXFAT.exfat",
          "PPSA01234 (USA) [PS5].ffpkg", "PPSA01234_00-QUIETBAY00000001.ffpkg",
          "UP0001-PPSA01234_00-QUIETBAY00000001-A0100-V0100.ffpkg"})
    {
        ASSERT_TRUE(library::parse_image_name(file, &title)) << file;
        EXPECT_EQ(title.name, "PPSA01234") << file;
    }
    ASSERT_TRUE(library::parse_image_name("app0 - PPSA01234 - Quiet Bay.ffpkg", &title));
    EXPECT_EQ(title.name, "Quiet Bay");
    ASSERT_TRUE(
        library::parse_image_name("Quiet Bay [PPSA01234_00-QUIETBAY00000001].ffpkg", &title));
    EXPECT_EQ(title.name, "Quiet Bay");
    ASSERT_TRUE(library::parse_image_name("PPSA01234 - App of the Bay 2.ffpkg", &title));
    EXPECT_EQ(title.name, "App of the Bay 2") << "theirs and others";
    // Numbers name games too.
    ASSERT_TRUE(library::parse_image_name("PPSA01234 - 1942.ffpkg", &title));
    EXPECT_EQ(title.name, "1942");
    ASSERT_TRUE(library::parse_image_name("QT1999 - PPSA01234.ffpkg", &title));
    EXPECT_EQ(title.name, "QT1999");

    EXPECT_FALSE(library::parse_image_name("PPSA01234 - Some Title.zip", &title));
    EXPECT_FALSE(library::parse_image_name("no id here.ffpfsc", &title));
    EXPECT_FALSE(library::parse_image_name("XPPSA01234.ffpfsc", &title));
}

TEST(Library, RefusesMetadataWithoutAValidId)
{
    Title title;
    EXPECT_FALSE(library::read_param_json(R"({"titleId": "ppsa01234"})", &title));
    EXPECT_FALSE(library::read_param_json(R"(["PPSA01234"])", &title));
    EXPECT_FALSE(library::read_param_json("{", &title));
    EXPECT_FALSE(library::read_param_sfo("\0PSF", &title));
    EXPECT_FALSE(library::read_param_sfo(std::string(64, '\0'), &title));

    // A title without any name shows its ID.
    ASSERT_TRUE(library::read_param_json(R"({"titleId": "PPSA01234"})", &title));
    EXPECT_EQ(title.name, "PPSA01234");
}

std::string name_in_json(const std::string &languages)
{
    Title title;
    EXPECT_TRUE(library::read_param_json(
        R"({"titleId": "PPSA01234", "localizedParameters": {)" + languages + "}}", &title));
    return title.name;
}

// A PS4 game's param.sfo with these strings.
std::string sfo(const std::vector<std::pair<std::string, std::string>> &strings)
{
    const auto little = [](std::size_t value, int bytes)
    {
        std::string out;
        for (int i = 0; i < bytes; ++i)
            out += static_cast<char>((value >> (8 * i)) & 0xFF);
        return out;
    };
    std::string entries;
    std::string keys;
    std::string data;
    for (const auto &[key, value] : strings)
    {
        entries += little(keys.size(), 2) + little(0x0204, 2) + little(value.size() + 1, 4) +
                   little(value.size() + 1, 4) + little(data.size(), 4);
        keys += key + '\0';
        data += value + '\0';
    }
    const std::size_t at = 20 + entries.size();
    return std::string("\0PSF", 4) + little(0x101, 4) + little(at, 4) +
           little(at + keys.size(), 4) + little(strings.size(), 4) + entries + keys + data;
}

std::string name_in_sfo(const std::vector<std::pair<std::string, std::string>> &names)
{
    std::vector<std::pair<std::string, std::string>> strings = names;
    strings.push_back({"TITLE_ID", "CUSA01234"});
    Title title;
    EXPECT_TRUE(library::read_param_sfo(sfo(strings), &title));
    EXPECT_EQ(title.id, "CUSA01234");
    return title.name;
}

// A Japanese edition names itself in Japanese first. ORION's faces have no
// such letters, so it was a row of question marks, with the English name in
// the same file.
TEST(Library, ShowsTheNameThatCanBeRead)
{
    EXPECT_EQ(name_in_json(R"("defaultLanguage": "ja-JP", "ja-JP": {"titleName": "星の庭"},)"
                           R"("de-DE": {"titleName": "Sterngarten"},)"
                           R"("en-US": {"titleName": "Star Garden"})"),
              "Star Garden");
    EXPECT_EQ(name_in_json(R"("defaultLanguage": "ja-JP", "ja-JP": {"titleName": "星の庭"},)"
                           R"("de-DE": {"titleName": "Sterngarten"},)"
                           R"("en-GB": {"titleName": "Star Garden"})"),
              "Star Garden");
    EXPECT_EQ(name_in_json(R"("defaultLanguage": "ja-JP", "ja-JP": {"titleName": "星の庭 2"},)"
                           R"("ko-KR": {"titleName": "별의 정원"},)"
                           R"("de-DE": {"titleName": "Sterngarten 2"})"),
              "Sterngarten 2");
    // Its own where no other can be read, and where that can.
    EXPECT_EQ(name_in_json(R"("defaultLanguage": "ja-JP", "ja-JP": {"titleName": "星の庭"},)"
                           R"("en-US": {"titleName": " "})"),
              "星の庭");
    EXPECT_EQ(name_in_json(R"("defaultLanguage": "hu-HU", "en-US": {"titleName": "Guard"},)"
                           R"("hu-HU": {"titleName": "Őrség Ⅱ"})"),
              "Őrség Ⅱ");
    // The same of a PS4 game's.
    EXPECT_EQ(name_in_sfo(
                  {{"TITLE", "星の庭"}, {"TITLE_04", "Sterngarten"}, {"TITLE_01", "Star Garden"}}),
              "Star Garden");
    EXPECT_EQ(name_in_sfo(
                  {{"TITLE", "星の庭"}, {"TITLE_04", "Sterngarten"}, {"TITLE_18", "Star Garden"}}),
              "Star Garden");
    EXPECT_EQ(
        name_in_sfo({{"TITLE", "星の庭"}, {"TITLE_09", "별의 정원"}, {"TITLE_04", "Sterngarten"}}),
        "Sterngarten");
    EXPECT_EQ(name_in_sfo({{"TITLE", "星の庭"}}), "星の庭");
    EXPECT_EQ(name_in_sfo({{"TITLE", "Sterngarten"}, {"TITLE_01", "Star Garden"}}), "Sterngarten");
}

// Some games' names are written in two lines.
TEST(Library, ANameIsOnOneLine)
{
    EXPECT_EQ(name_in_json(R"("en-US": {"titleName": " Harbour\n The Long\r\nNight "})"),
              "Harbour The Long Night");
    EXPECT_EQ(name_in_sfo({{"TITLE", "Harbour\nThe Long Night\n"}}), "Harbour The Long Night");
}

// The system knows a mounted image's own name, which is taken for that of its
// file; but not one that cannot be read for one that can.
TEST(Library, AnImageKeepsItsFilesNameWhereTheSystemsCannotBeRead)
{
    library::Library shelf;
    Title title;
    ASSERT_TRUE(library::parse_image_name("PPSA01234 - Star Garden 2.ffpkg", &title));
    shelf.titles = {title};
    title.name = "星の庭 2";
    library::merge_registered(shelf, library::registered_line(title), "/nowhere", "");
    EXPECT_EQ(shelf.titles.front().name, "Star Garden 2");
    title.name = "Звёздный сад";
    library::merge_registered(shelf, library::registered_line(title), "/nowhere", "");
    EXPECT_EQ(shelf.titles.front().name, title.name);
    shelf.titles.front().name = "星の庭";
    title.name = "星の庭 2";
    library::merge_registered(shelf, library::registered_line(title), "/nowhere", "");
    EXPECT_EQ(shelf.titles.front().name, title.name) << "neither can be read";
}

TEST(Library, ShelvesFollowTheMetadata)
{
    const std::vector<Title> titles = scan_fixture();
    const auto shelf = [&](const char *id) { return library::shelf_of(*find(titles, id)); };
    EXPECT_EQ(shelf("PPSA90101"), library::Shelf::games);    // DRM "standard"
    EXPECT_EQ(shelf("PPSA90108"), library::Shelf::homebrew); // DRM "free"
    EXPECT_EQ(shelf("PPSA90103"), library::Shelf::homebrew);
    EXPECT_EQ(shelf("PPSA90102"), library::Shelf::media); // the Media area wins
    EXPECT_EQ(shelf("CUSA90106"), library::Shelf::games); // PS4 titles are games
    EXPECT_EQ(shelf("PPSA90104"), library::Shelf::games); // so are images
    // A payload's tile with no DRM type and no retail ID is homebrew.
    Title tool;
    tool.id = "PSUP00001";
    tool.category = library::Category::app;
    EXPECT_EQ(library::shelf_of(tool), library::Shelf::homebrew);
    tool.category = library::Category::media;
    EXPECT_EQ(library::shelf_of(tool), library::Shelf::media); // the Media area still wins
    EXPECT_FALSE(find(titles, "PPSA90101")->homebrew);
    EXPECT_TRUE(find(titles, "PPSA90108")->homebrew);
    for (const Title &title : titles)
        EXPECT_GT(title.added, 0) << title.id;
}

// A game rebuilt to run on the console itself, as the homebrew stores install
// it: a title of its own in a homebrew folder, with the store's note beside its
// files, and with an ID no retail title has or one the store gave it.
TEST(Library, ListsWhatAStoreInstalled)
{
    const std::string dir = ::testing::TempDir() + "orion-stores";
    std::filesystem::remove_all(dir);
    for (const char *id : {"MOSS00001", "PPSA97001"})
    {
        const std::string folder = dir + "/homebrew/" + id;
        std::filesystem::create_directories(folder + "/sce_sys");
        ASSERT_EQ(save::write_atomic(folder + "/sce_sys/param.json",
                                     std::string(R"({"applicationCategoryType": 0, )") +
                                         R"("applicationDrmType": "free", "titleId": ")" + id +
                                         R"(", "localizedParameters": {"defaultLanguage": )" +
                                         R"("en-US", "en-US": {"titleName": "Moss )" + id +
                                         R"("}}})"),
                  "");
        ASSERT_EQ(save::write_atomic(folder + "/recompstore-install.json", R"({"app": "moss"})"),
                  "");
        ASSERT_EQ(save::write_atomic(folder + "/eboot.bin", "a program"), "");
    }
    library::ScanOptions options;
    options.roots = {dir + "/homebrew"};
    const std::vector<Title> titles = library::scan(options);
    ASSERT_EQ(titles.size(), 2u);
    for (const Title &title : titles)
    {
        EXPECT_EQ(title.name, "Moss " + title.id);
        EXPECT_EQ(title.path, dir + "/homebrew/" + title.id);
        EXPECT_EQ(library::shelf_of(title), library::Shelf::homebrew);
        EXPECT_TRUE(library::is_item_id(title.id)); // it can be a favourite, or moved
    }
    // Where they install: here, and in the same folder of every drive.
    const std::vector<std::string> roots = library::console_defaults().roots;
    for (const char *root : {"/data/homebrew", "/mnt/usb0/homebrew", "/mnt/usb7/homebrew",
                             "/mnt/ext0/homebrew", "/mnt/ext1/homebrew"})
        EXPECT_NE(std::find(roots.begin(), roots.end(), root), roots.end()) << root;
    std::filesystem::remove_all(dir);
}

TEST(Library, FavouritesRoundTripAndIgnoreJunk)
{
    const std::string dir = ::testing::TempDir() + "orion-favourites";
    ASSERT_TRUE(save::ensure_directory(dir));
    std::remove((dir + "/favourites.json").c_str());
    EXPECT_TRUE(library::load_favourites(dir).empty());

    ASSERT_TRUE(library::save_favourites(dir, {"PPSA90101", "CUSA90106", "not an id"}));
    EXPECT_EQ(library::load_favourites(dir), (std::vector<std::string>{"PPSA90101", "CUSA90106"}));

    // A hand-edited file: duplicates, other keys and wrong types are ignored.
    ASSERT_TRUE(
        save::write_atomic(dir + "/favourites.json",
                           R"({"note": 1, "favourites": ["PPSA90101", 7, "PPSA90101", "x"]})")
            .empty());
    EXPECT_EQ(library::load_favourites(dir), (std::vector<std::string>{"PPSA90101"}));

    ASSERT_TRUE(save::write_atomic(dir + "/favourites.json", "{broken").empty());
    EXPECT_TRUE(library::load_favourites(dir).empty());
    EXPECT_FALSE(library::save_favourites("", {"PPSA90101"}));
}

TEST(Library, RecognisesTitleIds)
{
    EXPECT_TRUE(library::is_title_id("PPSA01234"));
    EXPECT_TRUE(library::is_title_id("CUSA99999"));
    EXPECT_FALSE(library::is_title_id("PPSA0123"));
    EXPECT_FALSE(library::is_title_id("PPSA012345"));
    EXPECT_FALSE(library::is_title_id("ppsa01234"));
    EXPECT_FALSE(library::is_title_id("PPS101234"));
}

// ELF programs in a payloads folder are Homebrew titles, named for their
// files, with a picture of the same name; anything else there is left out.
TEST(Library, ListsElfProgramsAsHomebrew)
{
    const std::string folder = ::testing::TempDir() + "orion-payloads";
    ASSERT_TRUE(save::ensure_directory(folder));
    ASSERT_TRUE(save::write_atomic(folder + "/Web_File_Manager.elf", "\x7f"
                                                                     "ELF")
                    .empty());
    ASSERT_TRUE(save::write_atomic(folder + "/Web_File_Manager.png", "png").empty());
    ASSERT_TRUE(save::write_atomic(folder + "/Uploader.ELF", "\x7f"
                                                             "ELF")
                    .empty());
    ASSERT_TRUE(save::write_atomic(folder + "/notes.txt", "not a program").empty());

    std::vector<library::Title> programs =
        library::scan_payloads({folder, folder, folder + "/missing"});
    ASSERT_EQ(programs.size(), 2u); // the same folder twice lists each once
    std::sort(programs.begin(), programs.end(),
              [](const library::Title &a, const library::Title &b) { return a.name < b.name; });
    EXPECT_EQ(programs[0].name, "Uploader");
    EXPECT_TRUE(programs[0].icon.empty());
    const library::Title &manager = programs[1];
    EXPECT_EQ(manager.name, "Web File Manager");
    EXPECT_EQ(manager.icon, folder + "/Web_File_Manager.png");
    EXPECT_EQ(manager.source, library::Source::payload);
    EXPECT_EQ(library::shelf_of(manager), library::Shelf::homebrew);
    EXPECT_TRUE(library::is_item_id(manager.id)); // it can be a favourite, or moved
    EXPECT_EQ(manager.id.rfind("elf-", 0), 0u);
    EXPECT_NE(programs[0].id, manager.id);
}

// The system's registered titles, through their cache: the ones the scan
// missed join as installed, with their saved icon; ORION itself, titles
// already listed and broken lines do not.
TEST(Library, MergesTheSystemsRegisteredTitles)
{
    library::Title installed;
    installed.id = "CUSA90160";
    installed.name = "Quiet\tBay";
    installed.platform = library::Platform::ps4;
    installed.category = library::Category::game;
    const std::string line = library::registered_line(installed);
    EXPECT_EQ(line, "CUSA90160\t1\t0\t0\tQuiet Bay\n");

    const std::string icons = ::testing::TempDir() + "hui-registered-icons";
    ASSERT_TRUE(save::ensure_directory(icons));
    ASSERT_TRUE(save::write_atomic(icons + "/CUSA90160.png", "png").empty());
    library::Library shelf;
    shelf.titles.resize(1);
    shelf.titles[0].id = "PPSA90161"; // already found by the scan
    const std::string cache = line + "PPSA90161\t0\t0\t0\tFound Already\n" +
                              "PPSA99061\t0\t0\t0\tORION\n" +
                              "PPSA90162\t0\t2\t1\tLantern Tools\n" + "not a line\n" +
                              "PPSA90163\t9\t0\t0\tBad Platform\n";
    EXPECT_EQ(library::merge_registered(shelf, cache, icons, "PPSA99061"), 2);
    ASSERT_EQ(shelf.titles.size(), 3u);
    EXPECT_EQ(shelf.titles[1].id, "CUSA90160");
    EXPECT_EQ(shelf.titles[1].name, "Quiet Bay");
    EXPECT_EQ(shelf.titles[1].platform, library::Platform::ps4);
    EXPECT_EQ(shelf.titles[1].source, library::Source::installed);
    EXPECT_EQ(shelf.titles[1].icon, icons + "/CUSA90160.png");
    EXPECT_EQ(shelf.titles[2].category, library::Category::app);
    EXPECT_TRUE(shelf.titles[2].homebrew);
    EXPECT_EQ(shelf.titles[2].icon, "");
    // Again: nothing new.
    EXPECT_EQ(library::merge_registered(shelf, cache, icons, "PPSA99061"), 0);

    // An image's name came from its file name: the system's takes its place,
    // or the one it came with when the player renamed it.
    library::Library images;
    images.titles.resize(2);
    images.titles[0].id = "PPSA18026";
    images.titles[0].name = "[SPSX]-Planet.Zoo";
    images.titles[0].source = library::Source::image;
    images.titles[1].id = "PPSA90164";
    images.titles[1].name = "My Name";
    images.titles[1].own_name = "From The File";
    images.titles[1].source = library::Source::image;
    EXPECT_EQ(library::merge_registered(
                  images, "PPSA18026\t0\t0\t0\tPlanet Zoo\nPPSA90164\t0\t0\t0\tHollow Coast\n",
                  icons, "PPSA99061"),
              2);
    EXPECT_EQ(images.titles[0].name, "Planet Zoo");
    EXPECT_EQ(images.titles[1].name, "My Name");
    EXPECT_EQ(images.titles[1].own_name, "Hollow Coast");
    // They have those names now.
    EXPECT_EQ(library::merge_registered(
                  images, "PPSA18026\t0\t0\t0\tPlanet Zoo\nPPSA90164\t0\t0\t0\tHollow Coast\n",
                  icons, "PPSA99061"),
              0);
}

// A game installed while ORION runs joins from where it was put, and nothing
// else is looked through for it.
TEST(Library, AGameInstalledWhileItRunsJoins)
{
    namespace fs = std::filesystem;
    const std::string dir = ::testing::TempDir() + "orion-joins";
    fs::remove_all(dir);
    const auto put = [&](const char *folder, const char *id, const char *name)
    { return put_game(dir + "/" + folder, id, name); };
    library::Library shelf;
    shelf.self_id = "PPSA99061";
    shelf.titles = scan_fixture();
    const std::size_t before = shelf.titles.size();

    // A folder, an image, and two that are nothing: a folder that is no game
    // and a path that is not there. ORION itself is not listed.
    const std::string moon = put("Moon Garden", "PPSA90150", "Moon Garden");
    const std::string image = dir + "/PPSA90151 - Tidal Echo.ffpkg";
    ASSERT_EQ(save::write_atomic(image, "an image"), "");
    fs::create_directories(dir + "/notes");
    fs::create_directories(dir + "/cache");
    ASSERT_EQ(save::write_atomic(dir + "/cache/PPSA90151-128-1000-1.png", "icon"), "");
    EXPECT_EQ(library::add_titles(shelf,
                                  {moon, image, dir + "/notes", dir + "/nowhere",
                                   put("ORION", "PPSA99061", "ORION")},
                                  dir + "/cache"),
              (std::vector<std::string>{"PPSA90150", "PPSA90151"}));
    ASSERT_EQ(shelf.titles.size(), before + 2);
    const Title *joined = find(shelf.titles, "PPSA90150");
    ASSERT_NE(joined, nullptr);
    EXPECT_EQ(joined->name, "Moon Garden");
    EXPECT_EQ(joined->path, moon);
    EXPECT_EQ(joined->version, "01.020.000");
    EXPECT_EQ(joined->icon, moon + "/sce_sys/icon0.png");
    EXPECT_GT(joined->added, 0);
    const Title *mounted = find(shelf.titles, "PPSA90151");
    ASSERT_NE(mounted, nullptr);
    EXPECT_EQ(mounted->source, library::Source::image);
    EXPECT_EQ(mounted->name, "Tidal Echo");
    EXPECT_EQ(mounted->icon, dir + "/cache/PPSA90151-128-1000-1.png");

    // Once more, and as a copy somewhere else: the one listed is there.
    EXPECT_TRUE(library::add_titles(shelf, {moon, put("Moon Again", "PPSA90150", "Moon Again")}, "")
                    .empty());
    EXPECT_EQ(find(shelf.titles, "PPSA90150")->path, moon);
    EXPECT_EQ(find(shelf.titles, "PPSA90150")->name, "Moon Garden");

    EXPECT_EQ(library::title_id_at(moon), "PPSA90150");
    EXPECT_EQ(library::title_id_at(image), "PPSA90151");
    EXPECT_EQ(library::title_id_at(dir + "/notes"), "");
    EXPECT_EQ(library::title_id_at(dir + "/nowhere"), "");
    fs::remove_all(dir);
}

// One the library lists already takes the new place when what it had is gone:
// deleted on this visit, or the system's, whose files ORION never saw. What
// the player calls it and the picture they chose for it stay.
TEST(Library, AGameInstalledAgainIsListedWhereItIsNow)
{
    namespace fs = std::filesystem;
    const std::string dir = ::testing::TempDir() + "orion-again";
    fs::remove_all(dir);
    const auto put = [&](const char *folder, const char *id, const char *name)
    { return put_game(dir + "/" + folder, id, name); };
    library::Library shelf;
    shelf.titles.resize(4);
    Title &renamed = shelf.titles[0]; // renamed by the player, with a picture of theirs
    renamed.id = "PPSA90150";
    renamed.name = "My Moon";
    renamed.own_name = "Moon";
    renamed.path = dir + "/gone";
    renamed.icon = dir + "/mine.png";
    renamed.own_icon = dir + "/gone/sce_sys/icon0.png";
    renamed.version = "01.000.000";
    renamed.texture = 7;
    Title &installed = shelf.titles[1]; // the system's
    installed.id = "PPSA90151";
    installed.name = "Tidal Echo";
    installed.source = library::Source::installed;
    Title &imaged = shelf.titles[2]; // the system's too, and now an image
    imaged.id = "PPSA90152";
    imaged.name = "Paper Kites";
    imaged.source = library::Source::installed;
    Title &pictured = shelf.titles[3]; // and with the picture ORION keeps of it, a sharper one
    pictured.id = "PPSA90153";
    pictured.name = "Quiet Bay";
    pictured.source = library::Source::installed;
    pictured.icon = dir + "/icons/PPSA90153.png";
    fs::create_directories(dir + "/icons");
    ASSERT_EQ(save::write_atomic(pictured.icon, "the home screen's"), "");
    const std::string moon = put("Moon Garden", "PPSA90150", "Moon Garden");
    const std::string tide = put("Tidal Echo", "PPSA90151", "Tidal Echo II");
    const std::string kites = dir + "/PPSA90152 - ppr.kites.v1.ffpkg";
    ASSERT_EQ(save::write_atomic(kites, "an image"), "");
    const std::string bay = put("Quiet Bay", "PPSA90153", "Quiet Bay");
    EXPECT_EQ(library::add_titles(shelf, {moon, tide, kites, bay}, "").size(), 4u);
    ASSERT_EQ(shelf.titles.size(), 4u);
    EXPECT_EQ(shelf.titles[0].name, "My Moon");
    EXPECT_EQ(shelf.titles[0].own_name, "Moon Garden");
    EXPECT_EQ(shelf.titles[0].path, moon);
    EXPECT_EQ(shelf.titles[0].icon, dir + "/mine.png");
    EXPECT_EQ(shelf.titles[0].own_icon, moon + "/sce_sys/icon0.png");
    EXPECT_EQ(shelf.titles[0].version, "01.020.000");
    EXPECT_EQ(shelf.titles[0].texture, 7u);
    EXPECT_EQ(shelf.titles[1].name, "Tidal Echo II");
    EXPECT_EQ(shelf.titles[1].source, library::Source::folder);
    EXPECT_EQ(shelf.titles[1].path, tide);
    EXPECT_EQ(shelf.titles[1].icon, tide + "/sce_sys/icon0.png");
    // The system's own name for it, not what its file is called.
    EXPECT_EQ(shelf.titles[2].name, "Paper Kites");
    EXPECT_EQ(shelf.titles[2].source, library::Source::image);
    EXPECT_EQ(shelf.titles[2].path, kites);
    EXPECT_EQ(shelf.titles[3].path, bay);
    EXPECT_EQ(shelf.titles[3].icon, dir + "/icons/PPSA90153.png");
    fs::remove_all(dir);
}

// The picture ORION keeps of a title (the home screen's, sharper than the one
// ShadowMountPlus has) is shown for it, and lies under one the player chose.
TEST(Library, TheSavedIconIsTheOneATitleCameWith)
{
    namespace fs = std::filesystem;
    const std::string dir = ::testing::TempDir() + "orion-saved-icons";
    fs::remove_all(dir);
    fs::create_directories(dir);
    library::Library shelf;
    shelf.titles.resize(4);
    shelf.titles[0].id = "PPSA90150";
    shelf.titles[0].icon = "/data/shadowmount/icon-cache/PPSA90150.png";
    shelf.titles[1].id = "PPSA90151";
    shelf.titles[1].icon = "/data/orion/custom-art/PPSA90151.png";
    shelf.titles[1].own_icon = "-";   // it came with none
    shelf.titles[2].id = "PPSA90152"; // none was kept of it
    shelf.titles[2].icon = "/data/homebrew/PPSA90152/sce_sys/icon0.png";
    shelf.titles[3].id = "rom-0000000000aa";
    shelf.titles[3].system = "Nintendo - Game Boy Advance";
    for (const char *id : {"PPSA90150", "PPSA90151", "rom-0000000000aa"})
        ASSERT_EQ(save::write_atomic(dir + "/" + id + ".png", "icon"), "");
    EXPECT_EQ(library::prefer_saved_icons(shelf, dir), 2);
    EXPECT_EQ(shelf.titles[0].icon, dir + "/PPSA90150.png");
    EXPECT_EQ(shelf.titles[1].icon, "/data/orion/custom-art/PPSA90151.png");
    EXPECT_EQ(shelf.titles[1].own_icon, dir + "/PPSA90151.png");
    EXPECT_EQ(shelf.titles[2].icon, "/data/homebrew/PPSA90152/sce_sys/icon0.png");
    EXPECT_EQ(shelf.titles[3].icon, "");
    EXPECT_EQ(library::prefer_saved_icons(shelf, dir), 0); // they are shown now
    fs::remove_all(dir);
}

// The player's names for titles: applied over the names they came with, and
// an empty one gives the title its own back.
TEST(Library, AppliesThePlayersNamesForTitles)
{
    library::Library shelf;
    shelf.titles.resize(2);
    shelf.titles[0].id = "PPSA90180";
    shelf.titles[0].name = "Quiet Bay";
    shelf.titles[1].id = "rom-0000000000aa";
    shelf.titles[1].name = "Moon Garden";
    EXPECT_EQ(library::apply_names(shelf, {{"PPSA90180", "Bay"}, {"CUSA00000", "Nobody"}}), 1);
    EXPECT_EQ(shelf.titles[0].name, "Bay");
    EXPECT_EQ(shelf.titles[0].own_name, "Quiet Bay");
    EXPECT_EQ(library::apply_names(shelf, {{"PPSA90180", "Bay"}}), 0); // already so
    EXPECT_EQ(library::apply_names(shelf, {{"PPSA90180", ""}}), 1);
    EXPECT_EQ(shelf.titles[0].name, "Quiet Bay");
    EXPECT_EQ(shelf.titles[1].name, "Moon Garden");
}

// Issue #21: a free game taken for homebrew becomes a game when labelled
// GAME (its Kind, its shelf), homebrew when labelled HOMEBREW, and its own
// kind again when the label goes. Emulated games keep their system's.
TEST(Library, BuiltInLabelsSetTheKind)
{
    library::Library shelf;
    shelf.titles.resize(3);
    shelf.titles[0].id = "PPSA90180";
    shelf.titles[0].homebrew = true;
    shelf.titles[0].category = library::Category::app;
    shelf.titles[1].id = "PPSA90181";
    shelf.titles[2].id = "rom-0000000000aa";
    shelf.titles[2].system = "Nintendo - Game Boy Advance";
    ASSERT_EQ(library::shelf_of(shelf.titles[0]), library::Shelf::homebrew);

    library::TitleNotes labels({{"PPSA90180", "ps5"},
                                {"PPSA90181", "homebrew"},
                                {"rom-0000000000aa", "homebrew"},
                                {"PPSA99999", "ps5"}});
    EXPECT_EQ(library::apply_kinds(shelf, labels), 2);
    EXPECT_FALSE(shelf.titles[0].homebrew);
    EXPECT_EQ(shelf.titles[0].category, library::Category::game);
    EXPECT_EQ(library::shelf_of(shelf.titles[0]), library::Shelf::games);
    EXPECT_TRUE(shelf.titles[1].homebrew);
    EXPECT_EQ(library::shelf_of(shelf.titles[1]), library::Shelf::homebrew);
    EXPECT_FALSE(shelf.titles[2].homebrew);
    EXPECT_EQ(library::apply_kinds(shelf, labels), 0); // already so

    // A label of the player's own is no kind: both are themselves again.
    labels.set({"PPSA90180"}, "l1");
    labels.set({"PPSA90181"}, "");
    EXPECT_EQ(library::apply_kinds(shelf, labels), 2);
    EXPECT_TRUE(shelf.titles[0].homebrew);
    EXPECT_EQ(shelf.titles[0].category, library::Category::app);
    EXPECT_FALSE(shelf.titles[1].homebrew);
    EXPECT_EQ(shelf.titles[1].category, library::Category::game);
}

// A rebuilt game looks like one of the console it was made for, and is a PS5
// title in every other way.
TEST(Library, TitlesAreMadeForWhatThePlayerSays)
{
    library::Library shelf;
    shelf.titles.resize(2);
    library::Title &port = shelf.titles[0];
    port.id = "PPSA90180";
    port.icon_width = port.icon_height = 512;
    shelf.titles[1].id = "rom-0000000000aa";
    shelf.titles[1].system = "Nintendo - Game Boy Advance";
    shelf.titles[1].rom = "a.gba";
    library::TitleNotes machines(
        {{"PPSA90180", "Nintendo - Nintendo 64"}, {"rom-0000000000aa", "Nintendo - Nintendo 64"}});
    const std::string own = library::case_key(port);
    EXPECT_EQ(library::apply_machines(shelf, machines), 1);
    EXPECT_EQ(library::apply_machines(shelf, machines), 0); // already so
    EXPECT_FALSE(port.is_rom());
    EXPECT_EQ(library::shelf_of(port), library::Shelf::games);
    EXPECT_EQ(library::look_system(port), "Nintendo - Nintendo 64");
    EXPECT_EQ(library::look_system(shelf.titles[1]), "Nintendo - Game Boy Advance");
    EXPECT_EQ(library::case_key(port), "n64");
    // Its square picture is not the front of its box: that is the usual one.
    const library::CaseShape usual = library::case_shape_of("Nintendo - Nintendo 64");
    EXPECT_FALSE(library::shows_box_art(port));
    EXPECT_FLOAT_EQ(library::case_shape(port).width, usual.width);
    EXPECT_FLOAT_EQ(library::case_shape(port).height, usual.height);
    // The player's own square one is not either; an upright scan is.
    port.own_icon = port.icon = "a.png";
    EXPECT_FALSE(library::shows_box_art(port));
    port.icon_height = 720;
    EXPECT_TRUE(library::shows_box_art(port));
    EXPECT_LT(library::case_shape(port).width, library::case_shape(port).height);
    // One ORION does not know is none.
    machines.set({"PPSA90180"}, "Nobody - Nothing");
    EXPECT_EQ(library::apply_machines(shelf, machines), 1);
    EXPECT_EQ(library::case_key(port), own);
}

TEST(Library, ShowsThePlayersOwnPictures)
{
    const std::string folder = ::testing::TempDir() + "orion-custom-art";
    std::remove((folder + "/PPSA90180.png").c_str());
    std::remove((folder + "/Moon Garden!.JPG").c_str());
    ASSERT_TRUE(save::ensure_directory(folder));
    ASSERT_TRUE(save::write_atomic(folder + "/PPSA90180.png", "png").empty());
    ASSERT_TRUE(save::write_atomic(folder + "/Moon Garden!.JPG", "jpg").empty()); // folded
    ASSERT_TRUE(save::write_atomic(folder + "/notes.txt", "not a picture").empty());

    library::Library shelf;
    shelf.titles.resize(3);
    shelf.titles[0].id = "PPSA90180";
    shelf.titles[0].name = "Quiet Bay";
    shelf.titles[0].icon = "/data/homebrew/PPSA90180/sce_sys/icon0.png";
    shelf.titles[1].id = "rom-0000000000aa";
    shelf.titles[1].name = "moon garden";
    shelf.titles[2].id = "PPSA90181";
    shelf.titles[2].name = "Paper Kites";
    shelf.titles[2].icon = "kites.png";

    const std::vector<std::string> changed = library::apply_custom_art(shelf, folder);
    EXPECT_EQ(changed, (std::vector<std::string>{"PPSA90180", "rom-0000000000aa"}));
    EXPECT_EQ(shelf.titles[0].icon, folder + "/PPSA90180.png");
    EXPECT_EQ(shelf.titles[0].own_icon, "/data/homebrew/PPSA90180/sce_sys/icon0.png");
    EXPECT_EQ(shelf.titles[1].icon, folder + "/Moon Garden!.JPG");
    EXPECT_EQ(shelf.titles[2].icon, "kites.png");
    EXPECT_TRUE(library::apply_custom_art(shelf, folder).empty()); // nothing new

    // Its file gone, a title has its own picture back, or none if it had none.
    std::remove((folder + "/PPSA90180.png").c_str());
    std::remove((folder + "/Moon Garden!.JPG").c_str());
    EXPECT_EQ(library::apply_custom_art(shelf, folder).size(), 2u);
    EXPECT_EQ(shelf.titles[0].icon, "/data/homebrew/PPSA90180/sce_sys/icon0.png");
    EXPECT_TRUE(shelf.titles[0].own_icon.empty());
    EXPECT_EQ(shelf.titles[1].icon, "");
}

// A case's full cover: the player's scan first, then one downloaded for a
// game; a title with neither has none.
TEST(Library, FindsFullCoversScannedAndDownloaded)
{
    const std::string scans = ::testing::TempDir() + "orion-case-scans";
    const std::string art = ::testing::TempDir() + "orion-full-art";
    const std::string ds = art + "/full/Nintendo - Nintendo DS";
    std::remove((scans + "/Quiet Bay.png").c_str());
    std::remove((ds + "/Starfall (USA).png").c_str());
    std::remove((ds + "/Moon Garden (USA).png").c_str());
    ASSERT_TRUE(save::ensure_directory(scans));
    ASSERT_TRUE(save::ensure_directory(art));
    ASSERT_TRUE(save::ensure_directory(art + "/full"));
    ASSERT_TRUE(save::ensure_directory(ds));
    ASSERT_TRUE(save::write_atomic(scans + "/Quiet Bay.png", "scan").empty());
    ASSERT_TRUE(save::write_atomic(scans + "/Moon Garden.png", "scan").empty());
    ASSERT_TRUE(save::write_atomic(ds + "/Starfall (USA).png", "full").empty());
    ASSERT_TRUE(save::write_atomic(ds + "/Moon Garden (USA).png", "full").empty());

    library::Library shelf;
    shelf.titles.resize(4);
    shelf.titles[0].id = "PPSA90180";
    shelf.titles[0].name = "Quiet Bay";
    shelf.titles[1].id = "rom-0000000000a1";
    shelf.titles[1].name = "Starfall";
    shelf.titles[1].system = "Nintendo - Nintendo DS";
    shelf.titles[1].rom = "/data/roms/ds/Starfall (USA).nds";
    shelf.titles[2].id = "rom-0000000000a2";
    shelf.titles[2].name = "Moon Garden";
    shelf.titles[2].system = "Nintendo - Nintendo DS";
    shelf.titles[2].rom = "/data/roms/ds/Moon Garden (USA).nds";
    shelf.titles[3].id = "PPSA90181";
    shelf.titles[3].name = "Paper Kites";

    EXPECT_EQ(library::attach_full_covers(shelf, scans, art).size(), 3u);
    EXPECT_EQ(shelf.titles[0].full_cover, scans + "/Quiet Bay.png");
    EXPECT_EQ(shelf.titles[1].full_cover, ds + "/Starfall (USA).png");
    EXPECT_EQ(shelf.titles[2].full_cover, scans + "/Moon Garden.png"); // the player's first
    EXPECT_EQ(shelf.titles[3].full_cover, "");
    EXPECT_TRUE(library::attach_full_covers(shelf, scans, art).empty()); // nothing new

    std::remove((scans + "/Moon Garden.png").c_str());
    EXPECT_EQ(library::attach_full_covers(shelf, scans, art),
              std::vector<std::string>{"rom-0000000000a2"});
    EXPECT_EQ(shelf.titles[2].full_cover, ds + "/Moon Garden (USA).png");
}

// The player keeps box art in another folder now. The pictures copied there are
// the ones on the shelf: they stay, and only where their files are is new.
TEST(Library, KeepsThePicturesAsTheirFolderChanges)
{
    const std::string scans = ::testing::TempDir() + "orion-moved-scans";
    const std::string before = ::testing::TempDir() + "orion-moved-from";
    const std::string after = ::testing::TempDir() + "orion-moved-to";
    const std::string system = "Nintendo - Nintendo DS";
    for (const std::string &folder : {scans, before, after})
    {
        ASSERT_TRUE(save::ensure_directory(folder));
        ASSERT_TRUE(save::ensure_directory(folder + "/full"));
        ASSERT_TRUE(save::ensure_directory(folder + "/full/" + system));
    }
    const std::string file = "/full/" + system + "/Starfall.png";
    for (const std::string &folder : {before, after})
        ASSERT_TRUE(save::write_atomic(folder + file, "full").empty());
    std::remove((scans + "/Starfall.png").c_str());

    library::Library shelf;
    Title starfall;
    starfall.id = "rom-0000000000a1";
    starfall.name = "Starfall";
    starfall.system = system;
    starfall.rom = "/data/roms/ds/Starfall.nds";
    starfall.icon = before + "/" + system + "/Starfall.png";
    starfall.texture = 10;
    starfall.icon_width = 190;
    starfall.sharp_texture = 11;
    shelf.titles.push_back(starfall);
    ASSERT_EQ(library::attach_full_covers(shelf, scans, before).size(), 1u);
    shelf.titles[0].full_texture = 12;

    // The scan that follows the last of the copies.
    std::vector<Title> held = library::take_rom_pictures(shelf);
    starfall.icon = after + "/" + system + "/Starfall.png";
    starfall.texture = starfall.sharp_texture = 0;
    starfall.icon_width = 0;
    shelf.titles = {starfall};
    EXPECT_TRUE(library::return_rom_pictures(shelf, held).empty()); // nothing to free
    EXPECT_TRUE(library::attach_full_covers(shelf, scans, after).empty());
    EXPECT_EQ(shelf.titles[0].icon, after + "/" + system + "/Starfall.png");
    EXPECT_EQ(shelf.titles[0].texture, 10u);
    EXPECT_EQ(shelf.titles[0].icon_width, 190);
    EXPECT_EQ(shelf.titles[0].sharp_texture, 11u);
    EXPECT_EQ(shelf.titles[0].full_texture, 12u);
    EXPECT_EQ(shelf.titles[0].full_cover, after + file);

    // A scan of the player's own is another picture, whatever it is called.
    ASSERT_TRUE(save::write_atomic(scans + "/Starfall.png", "scan").empty());
    EXPECT_EQ(library::attach_full_covers(shelf, scans, after),
              std::vector<std::string>{starfall.id});
    EXPECT_EQ(shelf.titles[0].full_cover, scans + "/Starfall.png");
    std::remove((scans + "/Starfall.png").c_str());
}

// A search for the games goes over the covers' folder as its last step. One that
// came after that was missing from its game until ORION was next opened.
TEST(Library, ACoverThatCameDuringASearchIsNotLost)
{
    library::Library shelf;
    for (const char *id : {"without", "with", "tried", "other"})
    {
        shelf.titles.emplace_back();
        shelf.titles.back().id = id;
    }
    shelf.titles[1].icon = "/the emulator's own.png";
    library::add_icons(shelf, {{"without", "/first.png"},
                               {"with", "/art.png"},
                               {"tried", "/pick.png", true},
                               {"without", "/anew.png"},
                               {"gone", "/gone.png"}});
    EXPECT_EQ(shelf.titles[0].icon, "/anew.png");
    EXPECT_EQ(shelf.titles[1].icon, "/the emulator's own.png");
    EXPECT_EQ(shelf.titles[2].icon, "");
    EXPECT_EQ(shelf.titles[3].icon, "");
}

// Every launch goes over the copies of the home screen's pictures: only what
// changed is loaded again. Under a picture of the player's, the one the title
// came with changes (Pictures::icons_downloaded).
TEST(Library, ReloadsOnlyTheIconsACopyingRunChanged)
{
    const std::string folder = ::testing::TempDir() + "orion-icons-to-reload";
    ASSERT_TRUE(save::ensure_directory(folder));
    std::remove((folder + "/PPSA90005.png").c_str());
    library::Library shelf;
    const auto add = [&](const std::string &id, const std::string &icon, bool copy)
    {
        library::Title title;
        title.id = id;
        title.name = id;
        title.icon = icon;
        shelf.titles.push_back(title);
        if (copy)
            EXPECT_TRUE(save::write_atomic(folder + "/" + id + ".png", "png").empty());
    };
    add("PPSA90001", folder + "/PPSA90001.png", true); // shown from its copy, unchanged
    add("PPSA90002", folder + "/PPSA90002.png", true); // copied again
    add("PPSA90003", "/icon-cache/PPSA90003-128.png",
        true);                                           // first copy, still shows the small one
    add("PPSA90004", "/custom-art/PPSA90004.png", true); // the player's picture
    shelf.titles.back().own_icon = folder + "/PPSA90004.png";
    add("PPSA90005", "/icon-cache/PPSA90005-128.png", false); // the system had none
    add("PPSA90006", "/icon-cache/PPSA90006-128.png", true);  // not in this run
    add("PPSA90007", "/custom-art/PPSA90007.png", true);      // the player's, over the small one
    shelf.titles.back().own_icon = "/icon-cache/PPSA90007-128.png";
    const std::vector<std::string> ids = {"PPSA90001", "PPSA90002", "PPSA90003",
                                          "PPSA90004", "PPSA90005", "PPSA90007"};
    EXPECT_EQ(library::icons_to_reload(shelf, ids, {"PPSA90002", "PPSA90003", "PPSA90004"}, folder),
              (std::vector<std::string>{"PPSA90002", "PPSA90003", "PPSA90004", "PPSA90007"}));
    // Nothing copied, as on most launches: covers already right stay.
    EXPECT_EQ(library::icons_to_reload(shelf, ids, {}, folder),
              (std::vector<std::string>{"PPSA90003", "PPSA90007"}));
}

// A scan for emulators drops the games and lists them afresh. What they
// held in graphics memory goes back to the ones still there, and the rest
// comes back to be freed: none of it may be lost with the old records.
TEST(Library, HandsAGamesPicturesAcrossAScan)
{
    const auto game = [](const std::string &id, const std::string &icon)
    {
        Title title;
        title.id = id;
        title.name = id;
        title.system = "Nintendo - Game Boy Advance";
        title.icon = icon;
        return title;
    };
    library::Library shelf;
    Title console; // not a game: the scan leaves it alone
    console.id = "PPSA90001";
    console.texture = 1;
    shelf.titles.push_back(console);
    Title stays = game("gba:stays", "/art/stays.png");
    stays.texture = 10;
    stays.icon_width = 190;
    stays.icon_height = 256;
    stays.edge_colour = 0x204080;
    stays.edge_known = true;
    stays.side_strip = true;
    stays.sharp_texture = 11;
    stays.sharp_width = 760;
    stays.sharp_height = 1024;
    stays.full_cover = "/art/full/stays.png";
    stays.full_texture = 12;
    stays.full_width = 1600;
    stays.full_height = 1000;
    stays.wide_texture = 13;
    stays.wide_width = 512;
    stays.wide_height = 288;
    shelf.titles.push_back(stays);
    Title repainted = game("gba:repainted", "/art/old.png"); // its picture is another file now
    repainted.texture = 20;
    repainted.sharp_texture = 21;
    repainted.full_cover = "/art/full/repainted.png";
    repainted.full_texture = 22;
    shelf.titles.push_back(repainted);
    Title gone = game("gba:gone", "/art/gone.png");
    gone.texture = 30;
    gone.full_texture = 31;
    shelf.titles.push_back(gone);
    Title sharp_only = game("gba:sharp", "/art/sharp.png"); // no small cover uploaded yet
    sharp_only.sharp_texture = 40;
    shelf.titles.push_back(sharp_only);
    shelf.titles.push_back(game("gba:bare", "/art/bare.png")); // holds nothing

    std::vector<Title> held = library::take_rom_pictures(shelf);
    ASSERT_EQ(held.size(), 4u);
    // The scan: every game dropped, then listed afresh.
    std::erase_if(shelf.titles, [](const Title &title) { return title.is_rom(); });
    shelf.titles.push_back(game("gba:stays", "/art/stays.png"));
    shelf.titles.push_back(game("gba:repainted", "/art/new.png"));
    shelf.titles.push_back(game("gba:sharp", "/art/sharp.png"));
    shelf.titles.push_back(game("gba:new", "/art/new-game.png"));
    std::vector<std::uint32_t> freed = library::return_rom_pictures(shelf, held);
    std::sort(freed.begin(), freed.end());

    const auto find = [&](const std::string &id) -> const Title &
    {
        return *std::find_if(shelf.titles.begin(), shelf.titles.end(),
                             [&](const Title &title) { return title.id == id; });
    };
    const Title &kept = find("gba:stays");
    EXPECT_EQ(kept.texture, 10u);
    EXPECT_EQ(kept.icon_width, 190);
    EXPECT_EQ(kept.icon_height, 256);
    EXPECT_EQ(kept.edge_colour, 0x204080u); // its case's spine keeps its colour
    EXPECT_TRUE(kept.edge_known);
    EXPECT_TRUE(kept.side_strip);
    EXPECT_EQ(kept.sharp_texture, 11u);
    EXPECT_EQ(kept.sharp_height, 1024);
    EXPECT_EQ(kept.full_texture, 12u);
    EXPECT_EQ(kept.full_cover, "/art/full/stays.png");
    EXPECT_EQ(kept.full_width, 1600);
    EXPECT_EQ(kept.wide_texture, 13u);
    EXPECT_EQ(kept.wide_width, 512);
    // Another picture: the cover and its sharp copy are of the old file.
    const Title &other = find("gba:repainted");
    EXPECT_EQ(other.icon, "/art/new.png");
    EXPECT_EQ(other.texture, 0u);
    EXPECT_EQ(other.sharp_texture, 0u);
    EXPECT_FALSE(other.edge_known);
    EXPECT_EQ(other.full_texture, 22u);
    EXPECT_EQ(find("gba:sharp").sharp_texture, 40u);
    EXPECT_EQ(find("gba:new").texture, 0u);
    EXPECT_EQ(find("PPSA90001").texture, 1u);
    // What nobody took back: the repainted cover and its sharp copy, and
    // all the game that is gone held.
    EXPECT_EQ(freed, (std::vector<std::uint32_t>{20, 21, 30, 31}));
    // Taken once: a second hand-over has nothing left to give or to free.
    EXPECT_TRUE(library::return_rom_pictures(shelf, held).empty());
}

// A game whose picture the scan did not find again keeps the one it showed.
TEST(Library, AGameWithNoPictureFoundKeepsTheOneItHad)
{
    library::Library shelf;
    Title old;
    old.id = "gba:quiet";
    old.system = "Nintendo - Game Boy Advance";
    old.icon = "/art/quiet.png";
    old.texture = 7;
    shelf.titles.push_back(old);
    std::vector<Title> held = library::take_rom_pictures(shelf);
    shelf.titles.clear();
    Title fresh;
    fresh.id = "gba:quiet";
    fresh.system = "Nintendo - Game Boy Advance";
    shelf.titles.push_back(fresh);
    EXPECT_TRUE(library::return_rom_pictures(shelf, held).empty());
    EXPECT_EQ(shelf.titles[0].icon, "/art/quiet.png");
    EXPECT_EQ(shelf.titles[0].texture, 7u);
}

} // namespace
} // namespace hui
