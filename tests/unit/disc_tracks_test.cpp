// ORION Media Center - Tests: a disc in several files is one game of the library.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/save_file.hpp"
#include "library/drive_games.hpp"
#include "library/emulators.hpp"
#include "library/game_set.hpp"
#include "library/library.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <unistd.h>

namespace hui
{
namespace
{

namespace fs = std::filesystem;
using Names = std::vector<std::string>;

constexpr const char *kPs1 = "Sony - PlayStation";
constexpr const char *kPs2 = "Sony - PlayStation 2";

// RetroArch with a core for PS1 discs, and one folder of them: the player's,
// or a network drive's.
class DiscTracks : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        const auto *test = ::testing::UnitTest::GetInstance()->current_test_info();
        root_ = fs::temp_directory_path() /
                ("orion-" + std::string(test->name()) + "-" + std::to_string(::getpid()));
        fs::remove_all(root_);
        fs::create_directories(root_ / "homebrew");
        fs::copy(fs::path(HUI_SOURCE_DIR) / "tests/fixtures/retroarch/homebrew", root_ / "homebrew",
                 fs::copy_options::recursive);
        library::ScanOptions options;
        options.roots = {(root_ / "homebrew").string()};
        titles_ = library::scan(options);
        ASSERT_EQ(titles_.size(), 1u);
        fs::remove_all(fs::path(titles_[0].path) / "content");
        core("swan", kPs1, "cue|gdi|ccd|mds|bin|img|iso|mdf|chd|m3u");
        fs::create_directories(folder());
    }
    void TearDown() override
    {
        fs::remove_all(root_);
    }

    std::string folder() const
    {
        return (root_ / "mnt/usb0/psx").string();
    }
    std::string at(const std::string &name) const
    {
        return (on_drive_ ? (root_ / "shares/s1/psx").string() : folder()) + "/" + name;
    }
    void core(const std::string &name, const char *system, const std::string &takes) const
    {
        const fs::path cores = fs::path(titles_[0].path) / "cores";
        std::ofstream(cores / (name + "_libretro.so")) << "core";
        std::ofstream(cores / (name + "_libretro.info"))
            << "corename = \"" + name + "\"\ndatabase = \"" + system +
                   "\"\nsupported_extensions = \"" + takes + "\"\n";
    }
    // The files there are, sheets with what they say.
    void put_texts(const std::vector<std::pair<std::string, std::string>> &files)
    {
        for (const auto &[name, text] : files)
        {
            files_.push_back(name);
            if (!on_drive_)
                std::ofstream(at(name)) << text;
        }
    }
    void put(const Names &files)
    {
        for (const std::string &name : files)
            put_texts({{name, "a disc"}});
    }
    void star(const std::string &name)
    {
        records_.kept.insert(library::rom_id(at(name)));
    }
    void hide(const std::string &name)
    {
        star(name);
        records_.hidden.insert(library::rom_id(at(name)));
    }

    // The games there are: the file each starts from, and what the player
    // knows it as where that is another file's title.
    Names found(bool every_version = false)
    {
        std::vector<library::GameFolder> folders;
        std::vector<library::RemoteGame> drive;
        if (on_drive_)
        {
            for (const std::string &name : files_)
            {
                library::RemoteGame game;
                game.system_folder = "psx";
                game.name = library::rom_display_name(name);
                game.path = at(name);
                game.remote = "smb://s1/psx/" + name;
                game.filtered = any_file_;
                drive.push_back(game);
            }
        }
        else
            folders = {{folder(), "", ""}};
        const std::string mnt = (root_ / "mnt").string();
        games_ =
            library::find_emulator_games(titles_, folders, "", every_version, {}, drive, true, mnt);
        library::keep_titles(&games_, records_, mnt);
        std::unordered_map<std::string, std::string> titles;
        for (const std::string &name : files_)
            titles[library::rom_id(at(name))] = name;
        Names lines;
        for (const library::Title &game : games_.roms)
        {
            const std::string name = game.path.substr(at("").size());
            EXPECT_EQ(game.rom, game.path);
            const std::string &known = titles[game.id];
            lines.push_back(name + (known == name ? "" : " as " + known) +
                            (records_.hidden.count(game.id) != 0 ? ", hidden" : ""));
        }
        std::sort(lines.begin(), lines.end());
        const library::System *tab =
            games_.emulator.systems.empty() ? nullptr : &games_.emulator.systems.front();
        EXPECT_EQ(tab == nullptr ? 0 : tab->games, static_cast<int>(lines.size()));
        EXPECT_EQ(games_.emulator.app("retroarch")->games, static_cast<int>(lines.size()));
        return lines;
    }

    fs::path root_;
    std::vector<library::Title> titles_;
    Names files_;
    bool on_drive_ = false; // the files are a network drive's
    bool any_file_ = true;  // which has files that are no games among them
    library::TitleRecords records_;
    library::EmulatorGames games_;
};

// Every file of a disc was a game: thirty tiles for a disc of thirty tracks.
// And of an image and its sheet the image was the one shown and started,
// without the disc's music.
TEST_F(DiscTracks, ADiscIsOneGame)
{
    put_texts({{"Fen.bin", "x"},
               {"Fen.cue", "FILE \"Fen.bin\" BINARY\n"},
               {"Glass.gdi", "2\n1 0 4 2352 track01.bin 0\n2 756 0 2352 track02.bin 0\n"},
               {"track01.bin", "x"},
               {"track02.bin", "x"},
               {"Moor (Track 1).bin", "x"},
               {"Moor (Track 2).bin", "x"},
               {"Moor.cue", "FILE \"Moor (Track 1).bin\" BINARY\n"},
               {"Reed.ccd", ""},
               {"Reed.img", "x"},
               {"Vale.chd", "x"},
               {"Kiln.bin", "x"}});
    const Names games = {"Fen.cue", "Glass.gdi", "Kiln.bin", "Moor.cue", "Reed.ccd", "Vale.chd"};
    EXPECT_EQ(found(), games);
    EXPECT_EQ(found(true), games); // each version of a game is not each file of it
    EXPECT_EQ(games_.known_as.at(library::rom_id(at("Fen.bin"))), library::rom_id(at("Fen.cue")));
    // On a network drive, whose sheets nobody has read.
    on_drive_ = true;
    EXPECT_EQ(found(), games);
    EXPECT_EQ(found(true), games);
    // On a RomM server that has them loose in its folder of the system: there
    // each file is a game of its own.
    any_file_ = false;
    EXPECT_EQ(found(), games);
    EXPECT_EQ(found(true), games);
}

// A game that is a folder on its server is the list ORION made of its files:
// one game, whether or not a core reads lists. What a core that reads none is
// given is a file of it.
TEST_F(DiscTracks, AFolderFromAServerIsOneGame)
{
    core("swan", kPs1, "cue|bin|chd"); // no lists
    library::GameSet set;
    set.starts = {"Vale/Vale (Disc 1).cue", "Vale/Vale (Disc 2).cue"};
    set.others = {"Vale/Vale (Disc 1).bin", "Vale/Vale (Disc 2).bin"};
    fs::create_directories(at("Vale"));
    for (const std::string &file : library::set_files(at("Vale.m3u"), set))
        ASSERT_EQ(save::write_atomic(file, "a disc"), "");
    put_texts({{"Vale.m3u", library::set_text(set)},
               {"Reed (Disc 1).chd", "a disc"},
               {"Reed.m3u", "Reed (Disc 1).chd\n"}}); // a list of the player's
    EXPECT_EQ(found(), (Names{"Reed (Disc 1).chd", "Vale.m3u"}));
    const auto vale = std::find_if(games_.roms.begin(), games_.roms.end(),
                                   [](const library::Title &game) { return game.name == "Vale"; });
    ASSERT_NE(vale, games_.roms.end());
    ASSERT_NE(vale->set, nullptr);
    EXPECT_EQ(vale->set->starts, set.starts);
    const std::vector<library::Player> players = library::players_for(games_.emulator, *vale);
    ASSERT_EQ(players.size(), 1u);
    EXPECT_EQ(players[0].rom, at("Vale/Vale (Disc 1).cue"));

    // With a core that reads lists, both are games.
    core("swan", kPs1, "cue|bin|chd|m3u");
    EXPECT_EQ(found(), (Names{"Reed (Disc 1).chd", "Reed.m3u", "Vale.m3u"}));
    for (const library::Title &game : games_.roms)
        EXPECT_EQ(game.set != nullptr, game.path == at("Vale.m3u")) << game.path;
}

// ORION 1.3 fetched such a game as the server's archive of its folder, or, of
// a folder with one file in it, that file under the folder's name. Fetched
// again it is the same game to the player.
TEST_F(DiscTracks, AFolderFromAServerIsTheGameItWas)
{
    library::GameSet set;
    set.starts = {"Vale/Vale.cue"};
    fs::create_directories(at("Vale"));
    ASSERT_EQ(save::write_atomic(at("Vale/Vale.cue"), "a disc"), "");
    put_texts({{"Vale.m3u", library::set_text(set)}, {"Moor.m3u", "Moor (Disc 1).chd\n"}});
    files_.insert(files_.end(), {"Vale.zip", "Vale", "Moor.zip"}); // known by these once
    star("Moor.zip");
    for (const char *was : {"Vale.zip", "Vale"})
    {
        SCOPED_TRACE(was);
        records_.kept.clear();
        star(was);
        EXPECT_EQ(found(), (Names{"Moor.m3u", "Vale.m3u as " + std::string(was)}));
    }
    // Not here yet: the server says that it is one.
    records_.kept.clear();
    star("Fen.zip");
    star("Kiln.zip");
    library::EmulatorGames games;
    for (const char *name : {"Fen", "Kiln"})
    {
        library::Title &game = games.roms.emplace_back();
        game.id = library::rom_id(at(std::string(name) + ".m3u"));
        game.path = game.rom = at(std::string(name) + ".m3u");
        game.system = kPs1;
        game.remote = std::string("http://nas:8080/api/roms/5/content/") + name +
                      (std::string(name) == "Fen" ? ".zip" : ".m3u");
    }
    library::keep_titles(&games, records_, (root_ / "mnt").string());
    EXPECT_EQ(games.roms[0].id, library::rom_id(at("Fen.zip")));
    EXPECT_EQ(games.roms[1].id, library::rom_id(at("Kiln.m3u"))); // a list lying loose there
}

// A list and the discs it names were three tiles, all of them "Vale".
TEST_F(DiscTracks, DiscsSayWhichOneTheyAre)
{
    put(Names{"Moor (Europe).chd", "Moor (USA).chd", "Reed (Disc 1).chd", "Reed (Disc 2).chd",
              "Vale (Disc 1).chd", "Vale (Disc 2).chd", "Vale.m3u"});
    const auto names = [this](bool every_version)
    {
        found(every_version);
        library::Library library;
        EXPECT_EQ(library::take_emulator_games(library, std::move(games_)),
                  static_cast<int>(library.titles.size()));
        Names shown;
        for (const library::Title &title : library.titles)
            shown.push_back(title.name);
        std::sort(shown.begin(), shown.end());
        return shown;
    };
    for (const bool drive : {false, true})
    {
        SCOPED_TRACE(drive ? "on a network drive" : "here");
        on_drive_ = drive;
        EXPECT_EQ(names(false), (Names{"Moor", "Reed (Disc 1)", "Reed (Disc 2)", "Vale",
                                       "Vale (Disc 1)", "Vale (Disc 2)"}));
        EXPECT_EQ(names(true), (Names{"Moor (Europe)", "Moor (USA)", "Reed (Disc 1)",
                                      "Reed (Disc 2)", "Vale", "Vale (Disc 1)", "Vale (Disc 2)"}));
    }
}

// What the player gave the title that was shown is the game's.
TEST_F(DiscTracks, AStarOnTheImageIsTheGames)
{
    for (const bool drive : {false, true})
    {
        SCOPED_TRACE(drive ? "on a network drive" : "here");
        on_drive_ = drive;
        files_.clear();
        records_ = {};
        put(Names{"Fen.bin", "Fen.cue", "Moor (Track 1).bin", "Moor (Track 2).bin", "Moor.cue"});
        star("Fen.bin");
        EXPECT_EQ(found(), (Names{"Fen.cue as Fen.bin", "Moor.cue"}));
        EXPECT_EQ(games_.known_as.at(library::rom_id(at("Fen.cue"))),
                  library::rom_id(at("Fen.bin")));
        // The sheet's own is the one that counts.
        star("Fen.cue");
        EXPECT_EQ(found(), (Names{"Fen.cue", "Moor.cue"}));
        EXPECT_EQ(found(true), (Names{"Fen.cue", "Moor.cue"}));
    }
    // A track's, where every file had a tile.
    on_drive_ = false;
    star("Moor (Track 2).bin");
    EXPECT_EQ(found(true), (Names{"Fen.cue", "Moor.cue as Moor (Track 2).bin"}));
    EXPECT_EQ(found(), (Names{"Fen.cue", "Moor.cue as Moor (Track 2).bin"}));
}

// A drive knows no capitals, so a folder found by two names has every file
// listed twice, and the player's star may be on the second title of the image.
TEST_F(DiscTracks, AStarOnTheImagesOtherTitleIsTheGames)
{
    put(Names{"Fen.bin", "Fen.cue"});
    const std::string again = (root_ / "mnt/usb0/PSX").string();
    fs::create_directory_symlink("psx", again); // on this PC they are two
    const std::string known = library::rom_id(again + "/Fen.bin");
    records_.kept.insert(known);
    for (const bool every_version : {false, true})
    {
        const std::string mnt = (root_ / "mnt").string();
        library::EmulatorGames games = library::find_emulator_games(
            titles_, {{folder(), "", ""}, {again, "", ""}}, "", every_version, {}, {}, true, mnt);
        library::keep_titles(&games, records_, mnt);
        ASSERT_EQ(games.roms.size(), 1u);
        EXPECT_EQ(fs::path(games.roms[0].path).filename(), "Fen.cue");
        EXPECT_EQ(games.roms[0].id, known);
    }
}

// A game the player hid stays hidden, and one they hid a second tile of does
// not go.
TEST_F(DiscTracks, AHiddenGameStaysHidden)
{
    put(Names{"Fen.bin", "Fen.cue"});
    // Shown once, the image was the game.
    hide("Fen.bin");
    EXPECT_EQ(found(), Names{"Fen.cue as Fen.bin, hidden"});
    // With a tile for every file they hid one of two.
    EXPECT_EQ(found(true), Names{"Fen.cue"});
    records_ = {};
    hide("Fen.cue");
    EXPECT_EQ(found(true), Names{"Fen.cue as Fen.bin"});
    EXPECT_EQ(found(), Names{"Fen.cue as Fen.bin"}); // the image was the one tile
    hide("Fen.bin");
    EXPECT_EQ(found(true), Names{"Fen.cue, hidden"});
    EXPECT_EQ(found(), Names{"Fen.cue, hidden"});
}

// Of several tracks the sheet was the game that was shown.
TEST_F(DiscTracks, ASheetHiddenByItselfStaysHidden)
{
    put(Names{"Moor (Track 1).bin", "Moor (Track 2).bin", "Moor.cue"});
    hide("Moor.cue");
    EXPECT_EQ(found(), Names{"Moor.cue, hidden"});
    // With a tile for every file the tracks' were still there.
    EXPECT_EQ(found(true), Names{"Moor.cue as Moor (Track 1).bin"});
    records_ = {};
    hide("Moor (Track 1).bin");
    EXPECT_EQ(found(), Names{"Moor.cue"});
    EXPECT_EQ(found(true), Names{"Moor.cue"});
}

// An emulator that takes the image and not its sheet is given the image.
TEST_F(DiscTracks, AnImageStaysWhereItsSheetStartsNothing)
{
    core("arc", kPs1, "cue|bin|mdf|img");
    for (const bool drive : {false, true})
    {
        SCOPED_TRACE(drive ? "on a network drive" : "here");
        on_drive_ = drive;
        files_.clear();
        put(Names{"Fen.mdf", "Fen.mds", "Moor.bin", "Moor.cue", "Reed.ccd", "Reed.img"});
        EXPECT_EQ(found(true), (Names{"Fen.mdf", "Fen.mds", "Moor.cue", "Reed.ccd", "Reed.img"}));
    }
    // No core takes the sheet at all.
    core("arc", kPs1, "bin|mdf|img");
    core("swan", kPs1, "bin|chd");
    for (const bool drive : {false, true})
    {
        on_drive_ = drive;
        EXPECT_EQ(found(true), (Names{"Fen.mdf", "Moor.bin", "Reed.img"}));
    }
}

TEST_F(DiscTracks, AnEmulatorOfItsOwnIsAskedToo)
{
    library::Title app;
    app.id = "PPSA02929";
    app.name = "PS5SX2";
    app.path = (root_ / "homebrew/PPSA02929").string();
    app.source = library::Source::folder;
    ASSERT_EQ(library::emulator_key(app), "ps5sx2");
    core("two", kPs2, "iso|bin|cue");
    const auto discs = [&]()
    {
        library::EmulatorGames games = library::find_emulator_games(
            titles_, {{folder(), kPs2, ""}}, "", true, {}, {}, true, (root_ / "mnt").string());
        Names names;
        for (const library::Title &game : games.roms)
            names.push_back(game.path.substr(at("").size()));
        std::sort(names.begin(), names.end());
        return names;
    };
    put(Names{"Fen.cue", "Fen.iso", "Moor.bin", "Moor.cue"});
    EXPECT_EQ(discs(), (Names{"Fen.cue", "Moor.cue"}));
    titles_.push_back(app); // takes the .iso, and neither of the others
    EXPECT_EQ(discs(), (Names{"Fen.cue", "Fen.iso", "Moor.cue"}));
}

// A drive's list ends after so many games, and tracks are none of them.
TEST_F(DiscTracks, TracksTakeNoGamesPlaceInADrivesList)
{
    on_drive_ = true;
    Names files;
    for (int i = 0; i < 3100; ++i)
    {
        const std::string name = "Game " + std::to_string(i);
        for (const char *ending : {".bin", ".cue", " (Track 2).bin"})
            files.push_back(name + ending);
    }
    put(files);
    EXPECT_EQ(found().size(), 3100u);
    EXPECT_EQ(found(true).size(), 3100u);
}

// What was copied from a drive before, an image without its sheet, is a game
// the console has. It does not go with a sheet that is not here.
TEST_F(DiscTracks, AFileHereIsNoTrackOfADiscOnADrive)
{
    on_drive_ = true;
    put(Names{"Fen.bin", "Fen.cue", "Moor.bin", "Moor.cue"});
    fs::create_directories(fs::path(at("")).parent_path());
    std::ofstream(at("Fen.bin")) << "a disc";
    std::vector<library::GameFolder> folders = {{(root_ / "shares/s1").string(), "", ""}};
    std::vector<library::RemoteGame> drive;
    for (const std::string &name : files_)
    {
        library::RemoteGame game;
        game.system_folder = "psx";
        game.name = library::rom_display_name(name);
        game.path = at(name);
        game.remote = "smb://s1/psx/" + name;
        game.filtered = true;
        drive.push_back(game);
    }
    for (const bool missing_only : {false, true})
    {
        const library::EmulatorGames games = library::find_emulator_games(
            titles_, folders, "", true, {}, drive, missing_only, (root_ / "mnt").string());
        std::set<std::string> lines;
        for (const library::Title &game : games.roms)
            lines.insert(game.path.substr(at("").size()) + (game.remote.empty() ? "" : " there"));
        // With all of a drive's games listed the sheet has none of its own files left there.
        EXPECT_EQ(lines, missing_only ? (std::set<std::string>{"Fen.bin", "Moor.cue there"})
                                      : (std::set<std::string>{"Fen.bin", "Fen.cue there",
                                                               "Moor.cue there"}));
    }
}

} // namespace
} // namespace hui
