// ORION Media Center - Tests: a search for games whose drive came up at another port than before.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/drive_games.hpp"
#include "library/emulators.hpp"
#include "library/library.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <unistd.h>

namespace hui
{
namespace
{

namespace fs = std::filesystem;
using Paths = std::vector<std::string>;

constexpr const char *kGba = "Nintendo - Game Boy Advance";
constexpr const char *kPs1 = "Sony - PlayStation";
constexpr const char *kPs2 = "Sony - PlayStation 2";
constexpr const char *kSlots[] = {"usb0", "usb1", "usb2", "usb3", "usb4",
                                  "usb5", "usb6", "usb7", "ext0", "ext1"};

// A console with RetroArch and a folder for each of its drive slots, empty but
// for what a test plugs in. Paths are given from there: "usb0/roms/Dune.gba".
class MovedDrives : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        const auto *test = ::testing::UnitTest::GetInstance()->current_test_info();
        root_ = fs::temp_directory_path() /
                ("orion-" + std::string(test->name()) + "-" + std::to_string(::getpid()));
        fs::remove_all(root_);
        for (const char *slot : kSlots)
            fs::create_directories(at(slot));
        fs::create_directories(root_ / "homebrew");
        fs::copy(fs::path(HUI_SOURCE_DIR) / "tests/fixtures/retroarch/homebrew", root_ / "homebrew",
                 fs::copy_options::recursive);
        library::ScanOptions options;
        options.roots = {(root_ / "homebrew").string()};
        titles_ = library::scan(options);
        ASSERT_EQ(titles_.size(), 1u);
        fs::remove_all(fs::path(titles_[0].path) / "content");
        fs::create_directories(fs::path(titles_[0].path) / "playlists");
    }
    void TearDown() override
    {
        fs::remove_all(root_);
    }

    std::string at(const std::string &path) const
    {
        return (root_ / "mnt" / path).string();
    }
    void put(const Paths &files) const
    {
        for (const std::string &file : files)
        {
            fs::create_directories(fs::path(at(file)).parent_path());
            std::ofstream(at(file)) << "a game";
        }
    }
    // The drive at one slot is at another now; an empty folder stays behind.
    void move(const std::string &from, const std::string &to) const
    {
        ASSERT_TRUE(fs::is_empty(at(to))) << to;
        fs::remove(at(to));
        fs::rename(at(from), at(to));
        fs::create_directories(at(from));
    }
    void unplug(const std::string &slot) const
    {
        fs::remove_all(at(slot));
        fs::create_directories(at(slot));
    }
    // A folder has another name too, as on a drive, whose file system ignores
    // capitals: a link to it is that. numbered_apart: the file system does not
    // say that the two are one, so a copy.
    void also_as(const std::string &folder, const std::string &name,
                 bool numbered_apart = false) const
    {
        const fs::path other = fs::path(at(folder)).parent_path() / name;
        if (numbered_apart)
            fs::copy(at(folder), other);
        else
            fs::create_directory_symlink(fs::path(folder).filename(), other);
    }
    // One of RetroArch's playlists, named for its system.
    void lists(const std::string &system, const Paths &paths) const
    {
        std::string items;
        for (const std::string &path : paths)
        {
            const std::string file = path.substr(path.find_last_of("/#") + 1);
            items += (items.empty() ? "" : ", ") + std::string(R"({"path": ")") + at(path) +
                     R"(", "label": ")" + file.substr(0, file.rfind('.')) + R"(", "db_name": ")" +
                     system + R"(.lpl"})";
        }
        std::ofstream(fs::path(titles_[0].path) / "playlists" / (system + ".lpl"))
            << "{\"items\": [" + items + "]}";
    }
    // RetroArch itself on the drive at this slot, and a playlist of its own
    // that names files as it does, those in its folder under /app0.
    void retroarch_on(const std::string &slot)
    {
        const std::string own = at(slot + "/homebrew/PPSA90120");
        fs::create_directories(at(slot + "/homebrew"));
        fs::rename(titles_[0].path, own);
        titles_[0].path = own;
    }
    void playlist(const Paths &files) const
    {
        std::string items;
        for (const std::string &file : files)
            items += (items.empty() ? "" : ", ") + std::string(R"({"path": ")") + file +
                     R"(", "db_name": "gba.lpl"})";
        std::ofstream(fs::path(titles_[0].path) / "playlists/gba.lpl")
            << "{\"items\": [" + items + "]}";
    }
    library::GameFolder folder(const std::string &path, const std::string &system = "",
                               const std::string &emulator = "") const
    {
        return {at(path), system, emulator};
    }
    // Another emulator beside RetroArch, by the title ID it ships with.
    void install(const std::string &id, const std::string &name, const std::string &path)
    {
        library::Title title;
        title.id = id;
        title.name = name;
        title.path = path;
        title.source = library::Source::folder;
        titles_.push_back(title);
    }

    library::EmulatorGames search(bool every_version = false) const
    {
        const std::string mnt = (root_ / "mnt").string();
        library::EmulatorGames games =
            library::find_emulator_games(titles_, folders_, "", every_version, {}, {}, true, mnt);
        library::keep_titles(&games, records_, mnt);
        return games;
    }

    // What a search finds, a line for each game: the file it starts from, and
    // the slot its title is known from where that is another one ("as at
    // usb0"): the player's star is that title's. No game is there twice, and
    // the tabs and the emulators count what there is.
    Paths found(bool every_version = false) const
    {
        const library::EmulatorGames games = search(every_version);
        Paths lines;
        std::set<std::string> files;
        std::set<std::string> ids;
        std::map<std::string, int> tabs;
        std::map<std::string, int> launchers;
        for (const library::Title &rom : games.roms)
        {
            EXPECT_TRUE(files.insert(rom.rom).second) << rom.rom << " twice";
            EXPECT_TRUE(ids.insert(rom.id).second) << rom.rom << " has another's ID";
            ++tabs[library::shelf_system(rom.system)];
            ++launchers[rom.launcher];
            lines.push_back(line(rom));
        }
        EXPECT_EQ(games.emulator.systems.size(), tabs.size());
        for (const library::System &system : games.emulator.systems)
            EXPECT_EQ(system.games, tabs[system.name]) << system.name;
        for (const library::EmulatorApp &app : games.emulator.apps)
            EXPECT_EQ(app.games, launchers[app.title_id]) << app.name;
        std::sort(lines.begin(), lines.end());
        return lines;
    }
    std::string line(const library::Title &rom) const
    {
        const std::string file = rom.path.substr(at("").size());
        const std::size_t end = file.find('/');
        const std::string slot = file.substr(0, end);
        const std::string member(library::archive_member(rom.rom));
        const std::string text = file + member + (fs::exists(rom.path) ? "" : " (not there)");
        if (rom.rom.rfind("/app0/", 0) == 0)
            return text + (rom.id == library::rom_id(rom.rom) ? " as /app0" : " as ?");
        EXPECT_EQ(rom.rom, rom.path + member);
        for (const char *known : kSlots)
        {
            if (rom.id == library::rom_id(at(known + file.substr(end) + member)))
                return known == slot ? text : text + " as at " + known;
        }
        // By another name of its folder, at the top of the drive.
        for (const char *known : kSlots)
        {
            for (const char *name : {"/PSX", "/psx"})
            {
                const std::string place = known + (name + file.substr(file.find('/', end + 1)));
                if (rom.id == library::rom_id(at(place + member)))
                    return text + " as in " + known + name;
            }
        }
        return text + " as ?";
    }
    // The player stars a game as it is listed there.
    void star(const std::string &path)
    {
        records_.kept.insert(library::rom_id(at(path)));
    }
    // Or hides it, which is kept with everything else they set for a game.
    void hide(const std::string &path)
    {
        star(path);
        records_.hidden.insert(library::rom_id(at(path)));
    }
    // These files at a slot, their titles known from this one (none: the same).
    static Paths on(const std::string &slot, const Paths &files, const std::string &known = "")
    {
        Paths lines;
        for (const std::string &file : files)
        {
            std::string &line = lines.emplace_back(slot);
            line.append("/").append(file);
            if (!known.empty())
                line.append(" as at ").append(known);
        }
        return lines;
    }
    static Paths together(Paths first, const Paths &second)
    {
        first.insert(first.end(), second.begin(), second.end());
        std::sort(first.begin(), first.end());
        return first;
    }

    fs::path root_;
    std::vector<library::Title> titles_;
    std::vector<library::GameFolder> folders_; // the player's
    library::TitleRecords records_;
};

// A folder the player added in Settings kept the port its drive was at, and
// its games were gone when the drive came up at another. They start from there,
// and each is the title it was.
TEST_F(MovedDrives, APlayersFolderGoesWithItsDrive)
{
    const Paths games = {"roms/gba/Dune.gba", "roms/gba/Set.zip", "roms/nds/Fen.nds"};
    for (const auto &[added, now] : {std::pair<std::string, std::string>{"usb0", "usb1"},
                                     {"usb1", "usb0"},
                                     {"usb2", "ext0"},
                                     {"ext1", "usb7"}})
    {
        SCOPED_TRACE(added + " to " + now);
        put(on(added, games));
        folders_ = {folder(added + "/roms")};
        EXPECT_EQ(found(), on(added, games));
        move(added, now);
        EXPECT_EQ(found(), on(now, games, added));
        EXPECT_EQ(found(true), on(now, games, added)); // every version shows
        move(now, added);
        EXPECT_EQ(found(), on(added, games));
        unplug(added);
        EXPECT_EQ(found(), Paths());
    }
}

// One system's folder, as the player told ORION, and written with a slash.
TEST_F(MovedDrives, OneSystemsFolderGoesWithItsDriveToo)
{
    put({"usb0/mine/Dune.gba", "usb0/mine/notes.txt", "usb0/gba/Reef.gba"});
    folders_ = {folder("usb0/mine/", kGba), folder("usb0/gba")};
    EXPECT_EQ(found(), on("usb0", {"gba/Reef.gba", "mine/Dune.gba"}));
    move("usb0", "usb3");
    EXPECT_EQ(found(), on("usb3", {"gba/Reef.gba", "mine/Dune.gba"}, "usb0"));
}

// RetroArch lists some of the folder's games. From the old port, they are the
// same titles. From where the drive is now, the titles that have been shown for
// them since stay, and only the others are the folder's.
TEST_F(MovedDrives, AFoldersGamesAreNotListedTwice)
{
    const Paths both = {"roms/gba/Dune.gba", "roms/gba/Reef.gba"};
    put(on("usb0", both));
    folders_ = {folder("usb0/roms")};
    lists(kGba, {"usb0/roms/gba/Dune.gba"});
    EXPECT_EQ(found(), on("usb0", both));
    move("usb0", "usb1");
    for (const bool every_version : {false, true})
    {
        EXPECT_EQ(found(every_version), on("usb1", both, "usb0"));
        lists(kGba, {"usb1/roms/gba/Dune.gba"});
        EXPECT_EQ(found(every_version),
                  (Paths{"usb1/roms/gba/Dune.gba", "usb1/roms/gba/Reef.gba as at usb0"}));
        lists(kGba, {"usb0/roms/gba/Dune.gba", "usb1/roms/gba/Dune.gba"});
        EXPECT_EQ(found(every_version), on("usb1", both, "usb0"));
        // As another system's: the tab it had stays, and no empty one is made.
        lists("Nintendo - Nintendo DS", {"usb0/roms/gba/Dune.gba", "usb0/roms/gba/Reef.gba"});
        lists(kGba, {});
        EXPECT_EQ(found(every_version), on("usb1", both, "usb0"));
        lists("Nintendo - Nintendo DS", {});
        lists(kGba, {"usb0/roms/gba/Dune.gba"});
    }
}

// Another drive may have a folder of that name, with no games in it or with
// games of its own: the player's are looked for at every port.
TEST_F(MovedDrives, AFolderIsLookedForAtEveryPort)
{
    folders_ = {folder("usb0/games")};
    put({"usb1/games/Some Disc/data.bin", "usb2/games/gba/Dune.gba"});
    EXPECT_EQ(found(), on("usb2", {"games/gba/Dune.gba"}, "usb0"));
    put({"usb1/games/gba/Reef.gba"});
    EXPECT_EQ(found(),
              (Paths{"usb1/games/gba/Reef.gba as at usb0", "usb2/games/gba/Dune.gba as at usb0"}));
    // The same game on both is one.
    put({"usb1/games/gba/Dune.gba"});
    EXPECT_EQ(found(true), on("usb1", {"games/gba/Dune.gba", "games/gba/Reef.gba"}, "usb0"));
}

// A folder the player added at the other port as well is looked through for
// itself, wherever in the list it is, and its games stay the titles they were.
TEST_F(MovedDrives, AFolderAddedAtBothPortsKeepsItsTitles)
{
    put({"usb1/roms/gba/Dune.gba", "usb1/roms/nds/Fen.nds"});
    folders_ = {folder("usb0/roms"), folder("usb1/roms/")};
    EXPECT_EQ(found(), on("usb1", {"roms/gba/Dune.gba", "roms/nds/Fen.nds"}));
    // One of the folders in it: the rest goes with the folder that was moved.
    folders_ = {folder("usb0/roms"), folder("usb1/roms/gba")};
    EXPECT_EQ(found(), (Paths{"usb1/roms/gba/Dune.gba", "usb1/roms/nds/Fen.nds as at usb0"}));
}

// A folder that is there is the one the player chose: such a folder on another
// drive is not looked through besides.
TEST_F(MovedDrives, AFolderThatIsThereIsTheOnlyOne)
{
    put({"usb0/roms/gba/Dune.gba", "usb1/roms/gba/Reef.gba"});
    folders_ = {folder("usb0/roms")};
    EXPECT_EQ(found(), on("usb0", {"roms/gba/Dune.gba"}));
    // Not on a drive: it is nowhere else.
    folders_ = {{(root_ / "data/roms").string(), "", ""}};
    EXPECT_EQ(found(), Paths());
}

// A whole drive as the player's folder. The console keeps an empty folder for a
// port with no drive at it, which is not that drive.
TEST_F(MovedDrives, AWholeDriveIsFollowedToo)
{
    put({"usb0/gba/Dune.gba", "usb0/Reef.gba"});
    folders_ = {folder("usb0")};
    EXPECT_EQ(found(), on("usb0", {"gba/Dune.gba"}));
    move("usb0", "usb1");
    EXPECT_EQ(found(), on("usb1", {"gba/Dune.gba"}, "usb0"));
    folders_ = {folder("usb0", kGba)};
    EXPECT_EQ(found(), on("usb1", {"Reef.gba"}, "usb0"));
}

// The same for a playlist's games that are in no folder of the drive: with the
// drive out they looked deleted, for the folder they were in is there, empty.
TEST_F(MovedDrives, GamesInNoFolderOfTheirDriveAreFollowedToo)
{
    put({"usb0/Dune.gba"});
    lists(kGba, {"usb0/Dune.gba", "usb0/Gone.gba"});
    EXPECT_EQ(found(), Paths{"usb0/Dune.gba"});
    move("usb0", "usb1");
    EXPECT_EQ(found(), (Paths{"usb0/Gone.gba (not there)", "usb1/Dune.gba as at usb0"}));
    unplug("usb1");
    EXPECT_EQ(found(), (Paths{"usb0/Dune.gba (not there)", "usb0/Gone.gba (not there)"}));
}

// The other emulators' folders: a disc image, a game that is a folder, and one
// that is a program in a folder.
TEST_F(MovedDrives, EveryEmulatorsFolderGoesWithItsDrive)
{
    install("PPSA99203", "PS5SX2", (root_ / "homebrew/PPSA99203").string());
    install("PPSA99303", "PS5SX3", (root_ / "homebrew/PPSA99303").string());
    install("PPSA50011", "PS5X360", (root_ / "homebrew/PPSA50011").string());
    const Paths games = {"discs/Kiln.iso", "shelf/Reef/PS3_GAME/PARAM.SFO",
                         "xenon/Moss/default.xex"};
    put(on("usb1", games));
    folders_ = {folder("usb1/discs", "", "ps5sx2"), folder("usb1/shelf", "", "ps5sx3"),
                folder("usb1/xenon", "", "ps5x360"), folder("usb1/none", "", "porpoise")};
    EXPECT_EQ(found(), on("usb1", games));
    move("usb1", "ext0");
    EXPECT_EQ(found(), on("ext0", games, "usb1"));
}

// The folders the emulators look through by themselves, on a drive that is at
// another port: the games are found there, and those the player starred are the
// titles they were. They were all new ones, without their stars, names and tabs.
TEST_F(MovedDrives, AStarStaysOnTheGamesOfAnEmulatorsOwnFolder)
{
    install("PPSA99203", "PS5SX2", (root_ / "homebrew/PPSA99203").string());
    install("PPSA99303", "PS5SX3", (root_ / "homebrew/PPSA99303").string());
    install("PPSA50011", "PS5X360", (root_ / "homebrew/PPSA50011").string());
    install("PPSA99248", "PSwanStation", (root_ / "homebrew/PPSA99248").string());
    const Paths starred = {"PCSX2/games/Kiln.iso", "PS3/Reef/PS3_GAME/PARAM.SFO", "psx/Fen.chd",
                           "xbox360/Moss/default.xex"};
    const Paths others = {"PS2/Dune.iso", "PS3/Vale/PS3_GAME/PARAM.SFO", "psx/Glen.chd",
                          "xbox360/Tarn/default.xex"};
    put(on("usb0", starred));
    put(on("usb0", others));
    EXPECT_EQ(found(), together(on("usb0", starred), on("usb0", others)));
    for (const std::string &game : starred)
        star("usb0/" + game);
    EXPECT_EQ(found(), together(on("usb0", starred), on("usb0", others)));
    move("usb0", "usb1");
    EXPECT_EQ(found(), together(on("usb1", starred, "usb0"), on("usb1", others)));
    // A star given at this port goes back with the drive.
    star("usb1/" + others[0]);
    move("usb1", "usb0");
    EXPECT_EQ(found(), together(on("usb0", starred),
                                {"usb0/PS2/Dune.iso as at usb1", "usb0/PS3/Vale/PS3_GAME/PARAM.SFO",
                                 "usb0/psx/Glen.chd", "usb0/xbox360/Tarn/default.xex"}));
    move("usb0", "ext0");
    EXPECT_EQ(found().size(), 8u);
}

// A drive's file system ignores capitals: a PSX folder is one PSwanStation finds
// by itself, as psx, and RetroArch's list and a folder added in Settings have it
// by its name. Each game in it was there twice.
TEST_F(MovedDrives, AFolderWithTwoNamesHasItsGamesOnce)
{
    install("PPSA99248", "PSwanStation", (root_ / "homebrew/PPSA99248").string());
    const Paths large = {"PSX/Fen.chd", "PSX/Glen (Europe).chd", "PSX/Glen (USA).chd"};
    const Paths small = {"psx/Fen.chd", "psx/Glen (Europe).chd", "psx/Glen (USA).chd"};
    for (const bool numbered_apart : {false, true})
    {
        SCOPED_TRACE(numbered_apart ? "two numbers" : "one number");
        unplug("usb1");
        put(on("usb0", large));
        also_as("usb0/PSX", "psx", numbered_apart);
        EXPECT_EQ(found(), on("usb0", small));
        // Settings lists the folder once as well.
        EXPECT_EQ(search().emulator.app("psswanstation")->folders, Paths{at("usb0/psx")});
        for (const char *emulator : {"psswanstation", ""})
        {
            folders_ = {folder("usb0/PSX", "", emulator)};
            EXPECT_EQ(found(), on("usb0", small)) << emulator;
        }
        folders_.clear();
        // RetroArch's games come first. Of the versions of one it has the best,
        // and the others are not PSwanStation's instead.
        lists(kPs1, on("usb0", large));
        EXPECT_EQ(found(), on("usb0", {"PSX/Fen.chd", "PSX/Glen (USA).chd"}));
        EXPECT_EQ(found(true), on("usb0", large));
        // At another port, too, where RetroArch does not list it from.
        move("usb0", "usb1");
        EXPECT_EQ(found(true).size(), 3u);
        lists(kPs1, {});
    }
}

// What the player has of either title is the game's, at every port.
TEST_F(MovedDrives, AStarStaysOnAGameThatWasThereTwice)
{
    install("PPSA99248", "PSwanStation", (root_ / "homebrew/PPSA99248").string());
    put({"usb0/PSX/Fen.chd", "usb0/PSX/Glen.chd", "usb0/PSX/Reef.chd"});
    also_as("usb0/PSX", "psx");
    lists(kPs1, {"usb0/PSX/Fen.chd", "usb0/PSX/Glen.chd", "usb0/PSX/Reef.chd"});
    star("usb0/psx/Fen.chd");
    star("usb0/PSX/Glen.chd");
    EXPECT_EQ(found(),
              (Paths{"usb0/PSX/Fen.chd as in usb0/psx", "usb0/PSX/Glen.chd", "usb0/PSX/Reef.chd"}));
    move("usb0", "usb1");
    EXPECT_EQ(found(), (Paths{"usb1/PSX/Fen.chd as in usb0/psx", "usb1/PSX/Glen.chd as at usb0",
                              "usb1/PSX/Reef.chd as at usb0"}));
    // The folder added at this port besides, and a star given here: the games
    // are listed from it now, not from RetroArch's port, and have their stars.
    folders_ = {folder("usb1/PSX", "", "psswanstation")};
    star("usb1/PSX/Reef.chd");
    EXPECT_EQ(found(), (Paths{"usb1/psx/Fen.chd as at usb0", "usb1/psx/Glen.chd as in usb0/PSX",
                              "usb1/psx/Reef.chd as in usb1/PSX"}));
}

// One of the two may be hidden, to have the game there once. The other stays in
// the emulator it was in, and on its system's tab, which is only its own here.
TEST_F(MovedDrives, AGameHiddenByOneOfItsNamesIsStillThere)
{
    install("PPSA99248", "PSwanStation", (root_ / "homebrew/PPSA99248").string());
    const auto the_one = [this]() -> std::string
    {
        EXPECT_EQ(found().size(), 1u);
        const library::EmulatorGames games = search();
        const library::Title &game = games.roms.at(0);
        const library::EmulatorApp *app = games.emulator.app_of(game);
        return game.system + " in " + (app != nullptr ? app->name : "nothing") +
               (records_.hidden.count(game.id) != 0 ? ", hidden" : "") +
               (fs::exists(game.path) ? "" : ", not there");
    };
    for (const bool numbered_apart : {false, true})
    {
        SCOPED_TRACE(numbered_apart ? "two numbers" : "one number");
        unplug("usb1");
        records_ = {};
        put({"usb0/PSX/Fen.chd"});
        also_as("usb0/PSX", "psx", numbered_apart);
        lists(kPs2, {"usb0/PSX/Fen.chd"});
        EXPECT_EQ(the_one(), "Sony - PlayStation 2 in RetroArch");
        hide("usb0/PSX/Fen.chd");
        EXPECT_EQ(the_one(), "Sony - PlayStation in PSwanStation");
        move("usb0", "usb1");
        EXPECT_EQ(the_one(), "Sony - PlayStation in PSwanStation");
        // Hidden by both, it is hidden at every port.
        hide("usb0/psx/Fen.chd");
        EXPECT_NE(the_one().find(", hidden"), std::string::npos) << the_one();
        move("usb1", "usb0");
        EXPECT_EQ(the_one(), "Sony - PlayStation 2 in RetroArch, hidden");
        unplug("usb0");
    }
}

// Both may be from lists made at another port: the one that is not hidden
// starts from where the drive is, whichever is read first.
TEST_F(MovedDrives, AGameListedByTwoNamesStartsFromTheNewPort)
{
    put({"usb0/PSX/Fen.chd"});
    also_as("usb0/PSX", "psx");
    lists(kPs1, {"usb0/PSX/Fen.chd"});
    lists(kPs2, {"usb0/psx/Fen.chd"});
    hide("usb0/PSX/Fen.chd");
    EXPECT_EQ(found(), Paths{"usb0/psx/Fen.chd"});
    move("usb0", "usb1");
    EXPECT_EQ(found(), Paths{"usb1/psx/Fen.chd as at usb0"});
    records_ = {};
    hide("usb0/psx/Fen.chd");
    EXPECT_EQ(found(), Paths{"usb1/psx/Fen.chd as in usb0/PSX"});
    EXPECT_EQ(search().roms.at(0).system, kPs1);
    move("usb1", "usb0");
    EXPECT_EQ(found(), Paths{"usb0/PSX/Fen.chd"});
}

// A system is there for its games: one whose last game is another system's by
// now, as it is listed from the port its drive is at, has no tab of its own.
TEST_F(MovedDrives, ASystemWithoutAGameHasNoTab)
{
    put({"usb1/gba/Dune.gba"});
    lists(kPs2, {"usb0/gba/Dune.gba"});
    EXPECT_EQ(found(), Paths{"usb1/gba/Dune.gba as at usb0"});
    folders_ = {folder("usb1/gba")};
    EXPECT_EQ(found(), Paths{"usb1/gba/Dune.gba"});
    EXPECT_EQ(search().emulator.systems.at(0).name, kGba);
}

// RetroArch looked through the drive again at another port: its playlist has
// the games from there. A star is on the title it was given to.
TEST_F(MovedDrives, AStarStaysWhenAPlaylistIsMadeAgain)
{
    const Paths games = {"gba/Moss.gba", "gba/Fen.gba"};
    put(on("usb1", games));
    lists(kGba, on("usb0", games));
    star("usb0/gba/Moss.gba");
    EXPECT_EQ(found(), on("usb1", {"gba/Fen.gba", "gba/Moss.gba"}, "usb0"));
    lists(kGba, on("usb1", games));
    EXPECT_EQ(found(), (Paths{"usb1/gba/Fen.gba", "usb1/gba/Moss.gba as at usb0"}));
}

// An emulator on the drive itself knows the games in its own folder by /app0,
// at whichever port the drive is.
TEST_F(MovedDrives, AGameInItsEmulatorsFolderIsTheSameAtEveryPort)
{
    put({"usb0/homebrew/PPSA99203/iso/Kiln.iso"});
    folders_ = {folder("usb0/homebrew/PPSA99203/iso", "", "ps5sx2")};
    install("PPSA99203", "PS5SX2", at("usb0/homebrew/PPSA99203"));
    EXPECT_EQ(found(), Paths{"usb0/homebrew/PPSA99203/iso/Kiln.iso as /app0"});
    move("usb0", "usb1");
    titles_.back().path = at("usb1/homebrew/PPSA99203");
    EXPECT_EQ(found(), Paths{"usb1/homebrew/PPSA99203/iso/Kiln.iso as /app0"});
}

// Another drive with the same folders is at the port RetroArch listed its games
// at: they looked deleted, and were gone. They start from where their drive is.
TEST_F(MovedDrives, AnotherDriveIsWhereThePlaylistsGamesWere)
{
    const Paths games = {"roms/gba/Dune.gba", "roms/gba/Reef.gba", "roms/gba/Set.zip#Kiln.gba",
                         "roms/gba/Set.zip#Moss.gba"};
    put({"usb0/roms/gba/Dune.gba", "usb0/roms/gba/Reef.gba", "usb0/roms/gba/Set.zip"});
    lists(kGba, together(on("usb0", games), {"usb0/roms/gba/Gone.gba"}));
    EXPECT_EQ(found(), on("usb0", games));
    move("usb0", "usb1");
    put({"usb0/roms/gba/Other.gba", "usb2/roms/gba/Fen.gba"});
    for (const bool every_version : {false, true})
    {
        EXPECT_EQ(found(every_version), on("usb1", games, "usb0"));
        // Two lists name them: they are there once.
        lists("Favourites", {"usb0/roms/gba/Reef.gba"});
        EXPECT_EQ(found(every_version), on("usb1", games, "usb0"));
        lists("Favourites", {});
        // The other drive's own folder is the player's too: its games join.
        folders_ = {folder("usb0/roms")};
        EXPECT_EQ(found(every_version),
                  together(on("usb1", games, "usb0"), {"usb0/roms/gba/Other.gba"}));
        folders_.clear();
    }
}

// RetroArch on a drive, too: its own folder is /app0 at any port, so a game that
// is gone from it was deleted, whatever another drive has at that path.
TEST_F(MovedDrives, AGameDeletedFromRetroArchsFolderIsGone)
{
    retroarch_on("usb0");
    put({"usb0/homebrew/PPSA90120/mine/Fen.gba", "usb0/homebrew/PPSA90120/mine/Kiln.gba",
         "usb0/roms/gba/Other.gba", "usb1/roms/gba/Dune.gba", "usb1/roms/gba/Reef.gba",
         "usb1/homebrew/PPSA90120/mine/Moss.gba"});
    playlist({at("usb0/roms/gba/Dune.gba"), "/app0/mine/Fen.gba", "/app0/mine/Kiln.gba",
              "/app0/mine/Moss.gba"});
    EXPECT_EQ(found(), (Paths{"usb0/homebrew/PPSA90120/mine/Fen.gba as /app0",
                              "usb0/homebrew/PPSA90120/mine/Kiln.gba as /app0",
                              "usb1/roms/gba/Dune.gba as at usb0"}));
}

// Listed from where they are now as well, by RetroArch or by a folder the
// player added since: the titles that have been shown for them stay.
TEST_F(MovedDrives, AGameListedFromBothPortsStaysTheTitleItIs)
{
    const Paths both = {"roms/gba/Dune.gba", "roms/gba/Reef.gba"};
    put(together(on("usb1", both), {"usb0/roms/gba/Other.gba"}));
    lists(kGba, together(on("usb0", both), {"usb1/roms/gba/Dune.gba"}));
    for (const bool every_version : {false, true})
        EXPECT_EQ(found(every_version),
                  (Paths{"usb1/roms/gba/Dune.gba", "usb1/roms/gba/Reef.gba as at usb0"}));
    folders_ = {folder("usb1/roms")};
    EXPECT_EQ(found(), on("usb1", both));
}

// Two drives that were at the same port when RetroArch listed them, one after
// the other. With both plugged in, each game starts from its own, also one that
// both have; however many there are on the one that is at that port now.
TEST_F(MovedDrives, TwoDrivesListedAtOnePortAreBothFound)
{
    put({"usb0/gba/Dune.gba", "usb0/gba/Reef.gba", "usb0/gba/Kiln.gba", "usb0/nds/Fen.nds",
         "usb1/gba/Moss.gba", "usb1/gba/Lamp.gba", "usb1/gba/Dune.gba"});
    lists(kGba, on("usb0", {"gba/Dune.gba", "gba/Kiln.gba", "gba/Lamp.gba", "gba/Moss.gba",
                            "gba/Reef.gba"}));
    lists("Nintendo - Nintendo DS", {"usb0/nds/Fen.nds"});
    const Paths first = on("usb0", {"gba/Dune.gba", "gba/Kiln.gba", "gba/Reef.gba", "nds/Fen.nds"});
    EXPECT_EQ(found(), together(first, on("usb1", {"gba/Lamp.gba", "gba/Moss.gba"}, "usb0")));
    // A copy of the first drive besides, with a game that was deleted from it.
    put(on("usb2", {"gba/Dune.gba", "gba/Reef.gba", "gba/Kiln.gba", "gba/Gone.gba"}));
    lists("Favourites", {"usb0/gba/Gone.gba"});
    EXPECT_EQ(found(), together(first, on("usb1", {"gba/Lamp.gba", "gba/Moss.gba"}, "usb0")));
}

// A game that was deleted does not come back from a drive that is a copy of the
// one it was on.
TEST_F(MovedDrives, ADeletedGameDoesNotComeBackFromABackup)
{
    const Paths games = {"gba/Dune.gba", "gba/Fen.gba", "gba/Reef.gba", "nds/Moss.nds"};
    put(together(on("usb0", games), on("usb1", games)));
    lists(kGba, on("usb0", {games[0], games[1], games[2]}));
    lists("Nintendo - Nintendo DS", on("usb0", {games[3]}));
    EXPECT_EQ(found(), on("usb0", games));
    fs::remove(at("usb0/gba/Fen.gba"));
    EXPECT_EQ(found(), on("usb0", {games[0], games[2], games[3]}));
    // The only one of a folder: the rest of the drive says the same.
    fs::remove(at("usb0/nds/Moss.nds"));
    EXPECT_EQ(found(), on("usb0", {games[0], games[2]}));
}

// RetroArch is on that drive, with games in its own folder, and in its backup:
// they tell a copy as the others do.
TEST_F(MovedDrives, RetroArchsOwnGamesTellABackupToo)
{
    retroarch_on("usb0");
    put({"usb0/homebrew/PPSA90120/mine/Fen.gba", "usb0/homebrew/PPSA90120/mine/Kiln.gba",
         "usb0/roms/gba/Other.gba", "usb1/roms/gba/Dune.gba"});
    playlist({at("usb0/roms/gba/Dune.gba"), "/app0/mine/Fen.gba", "/app0/mine/Kiln.gba"});
    const Paths own = {"usb0/homebrew/PPSA90120/mine/Fen.gba as /app0",
                       "usb0/homebrew/PPSA90120/mine/Kiln.gba as /app0"};
    // Another drive with Dune on it is where the list had it.
    EXPECT_EQ(found(), together(own, {"usb1/roms/gba/Dune.gba as at usb0"}));
    // One with a copy of RetroArch, too, is the backup: Dune was deleted.
    put({"usb1/homebrew/PPSA90120/mine/Fen.gba", "usb1/homebrew/PPSA90120/mine/Kiln.gba"});
    EXPECT_EQ(found(), own);
}

// PS5-ECAM's own list is read as RetroArch's are.
TEST_F(MovedDrives, FindsTheGamesOfPs5EcamsListOnTheirDrive)
{
    put({"usb1/switch/Dune.xci", "usb1/switch/Reef.nsp", "usb0/switch/Other.xci",
         "usb2/switch/Fen.xci"}); // it is on usb2 itself: its own folder is /app0
    library::EmulatorApp ecam;
    ecam.key = "ecam";
    ecam.title_id = "PPSA99360";
    ecam.root = at("usb2");
    library::Emulator emulator;
    emulator.apps.push_back(ecam);
    const auto item = [&](const std::string &path)
    { return R"({"name": "A game", "path": ")" + path + R"("})"; };
    const std::string text =
        R"({"switch": [)" + item(at("usb0/switch/Dune.xci")) + ", " +
        item(at("usb0/switch/Reef.nsp")) + ", " + item(at("usb0/switch/Gone.xci")) + ", " +
        item(at("usb2/switch/Fen.xci")) + ", " + item("/app0/switch/Dune.xci") + "]}";
    const std::string mnt = (root_ / "mnt").string();
    std::vector<library::Title> roms;
    library::SwappedDrives swapped(mnt);
    EXPECT_EQ(library::read_ecam_library(emulator, text, "/nowhere", &roms, mnt, &swapped), 1);
    ASSERT_EQ(roms.size(), 1u);
    EXPECT_EQ(line(roms[0]), "usb2/switch/Fen.xci");
    const std::vector<library::SwappedDrives::Game> games =
        swapped.take([](const std::string &file) { return fs::exists(file); });
    ASSERT_EQ(games.size(), 2u);
    EXPECT_EQ(line(games[0].title), "usb1/switch/Dune.xci as at usb0");
    EXPECT_EQ(line(games[1].title), "usb1/switch/Reef.nsp as at usb0");
    EXPECT_EQ(games[0].title.launcher, "PPSA99360");
    EXPECT_EQ(games[0].title.name, "A game");
    EXPECT_TRUE(games[0].alone);
}

} // namespace
} // namespace hui
