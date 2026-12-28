// ORION Media Center - Tests: one entry for a game on a drive, at the slot the drive is at.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/drive_games.hpp"
#include "library/emulators.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace hui
{
namespace
{

using library::DriveGames;
using Places = std::vector<std::size_t>;
using Paths = std::vector<std::string>;

// A game by RetroArch's path to it: inside an archive, the archive is its file.
library::Title listing(const std::string &rom)
{
    library::Title title;
    title.system = "Nintendo - Game Boy Advance";
    title.rom = rom;
    title.path = rom.substr(0, rom.find('#'));
    return title;
}

// What a search found: these games, each known by its path.
library::EmulatorGames search_of(const Paths &games)
{
    library::EmulatorGames found;
    for (const std::string &path : games)
    {
        found.roms.push_back(listing(path));
        found.roms.back().id = library::rom_id(path);
    }
    return found;
}

Paths paths_of(const std::vector<library::Title> &games)
{
    Paths paths;
    for (const library::Title &game : games)
        paths.push_back(game.rom);
    return paths;
}

// One game at every slot of the console, wherever the drive was when a
// playlist was made. A game that is not on a drive is none of these.
TEST(DriveGames, KnowsAGameAtEverySlot)
{
    DriveGames drives;
    drives.add(listing("/mnt/usb0/gba/Moss.gba"), 3);
    for (const char *path :
         {"/mnt/usb0/gba/Moss.gba", "/mnt/usb12/gba/Moss.gba", "/mnt/ext1/gba/Moss.gba"})
    {
        EXPECT_TRUE(drives.lists(listing(path), true)) << path;
        EXPECT_TRUE(drives.lists(listing(path), false)) << path;
        EXPECT_EQ(drives.of_file(listing(path)), Places{3}) << path;
    }
    drives.add(listing("/data/gba/Reef.gba"), 4);
    for (const char *path :
         {"/mnt/usb0/gba/Kiln.gba", "/mnt/usb0/Moss.gba", "/mnt/usb0", "/mnt/usb",
          "/data/gba/Moss.gba", "/data/gba/Reef.gba", "/gba/Moss.gba", ""})
    {
        EXPECT_FALSE(drives.lists(listing(path), true)) << path;
        EXPECT_TRUE(drives.of_file(listing(path)).empty()) << path;
    }
    // Listed again, a game stays where it was first.
    drives.add(listing("/mnt/usb1/gba/Moss.gba"), 5);
    EXPECT_EQ(drives.of_file(listing("/mnt/usb1/gba/Moss.gba")), Places{3});
}

// The games in one archive are one file, and each is a game of its own.
TEST(DriveGames, KnowsTheGamesOfAnArchiveApart)
{
    DriveGames drives;
    drives.add(listing("/mnt/usb0/gba/Set.zip#Moss.gba"), 0);
    drives.add(listing("/mnt/usb0/gba/Set.zip#Kiln.gba"), 1);
    for (const bool alone : {false, true})
    {
        EXPECT_TRUE(drives.lists(listing("/mnt/usb1/gba/Set.zip#Moss.gba"), alone));
        EXPECT_TRUE(drives.lists(listing("/mnt/usb1/gba/Set.zip#Kiln.gba"), alone));
        // Another one, also when it is all its playlist has of the archive.
        EXPECT_FALSE(drives.lists(listing("/mnt/usb1/gba/Set.zip#Reef.gba"), alone));
        // The archive as a whole is no game besides these.
        EXPECT_TRUE(drives.lists(listing("/mnt/usb1/gba/Set.zip"), alone));
    }
    // All of them are in the file, whichever of them it is asked for.
    for (const char *path : {"/mnt/usb1/gba/Set.zip", "/mnt/usb1/gba/Set.zip#Kiln.gba",
                             "/mnt/usb1/gba/Set.zip#Reef.gba"})
        EXPECT_EQ(drives.of_file(listing(path)), (Places{0, 1})) << path;
}

// An archive listed whole stands for the game in it. With more than one in
// it, each is listed.
TEST(DriveGames, TakesAnArchiveListedWholeForItsOnlyGame)
{
    DriveGames drives;
    drives.add(listing("/mnt/usb0/gba/Moss.zip"), 7);
    EXPECT_TRUE(drives.lists(listing("/mnt/usb1/gba/Moss.zip#Moss.gba"), true));
    EXPECT_FALSE(drives.lists(listing("/mnt/usb1/gba/Moss.zip#Moss.gba"), false));
    EXPECT_TRUE(drives.lists(listing("/mnt/usb1/gba/Moss.zip"), true));
    EXPECT_EQ(drives.of_file(listing("/mnt/usb1/gba/Moss.zip#Moss.gba")), Places{7});
}

// A drive that is not where a file was listed may be at any other slot of the
// console. A file that is not on a drive has nowhere else to be.
TEST(DriveGames, KnowsWhereElseADriveMayBe)
{
    const std::string file = "/roms/gba/Moss.gba";
    EXPECT_EQ(library::at_other_slots("/mnt/usb1" + file),
              (Paths{"/mnt/usb0" + file, "/mnt/usb2" + file, "/mnt/usb3" + file, "/mnt/usb4" + file,
                     "/mnt/usb5" + file, "/mnt/usb6" + file, "/mnt/usb7" + file, "/mnt/ext0" + file,
                     "/mnt/ext1" + file}));
    const Paths from_extended = library::at_other_slots("/mnt/ext0" + file);
    ASSERT_EQ(from_extended.size(), 9u);
    EXPECT_EQ(from_extended.front(), "/mnt/usb0" + file);
    EXPECT_EQ(from_extended.back(), "/mnt/ext1" + file);
    // Where a test has its drives.
    EXPECT_EQ(library::at_other_slots("/tmp/drives/usb0/Moss.gba", "/tmp/drives").front(),
              "/tmp/drives/usb1/Moss.gba");
    // The drive's own folder, too.
    const Paths drives = library::at_other_slots("/mnt/usb1");
    ASSERT_EQ(drives.size(), 9u);
    EXPECT_EQ(drives.front(), "/mnt/usb0");
    EXPECT_EQ(drives.back(), "/mnt/ext1");
    for (const char *path : {"/data/roms/gba/Moss.gba", "/mnt/disc/Moss.gba", "/mnt/usb",
                             "/mnt/usb/Moss.gba", "/mnt/usb0s/Moss.gba", "/mnt", ""})
        EXPECT_TRUE(library::at_other_slots(path).empty()) << path;
}

// The drive is at another slot now: a game is started from there, and is
// still the one of its archive that it was.
TEST(DriveGames, MovesAGameToTheSlotItsDriveIsAt)
{
    const auto moved = [](const std::string &from, const std::string &to)
    {
        library::Title game = listing(from);
        library::move_to_slot(&game, to);
        EXPECT_EQ(game.path, to);
        return game.rom;
    };
    EXPECT_EQ(moved("/mnt/usb0/Moss.gba", "/mnt/usb1/Moss.gba"), "/mnt/usb1/Moss.gba");
    EXPECT_EQ(moved("/mnt/usb0/Set.zip#Kiln.gba", "/mnt/usb1/Set.zip"),
              "/mnt/usb1/Set.zip#Kiln.gba");
    EXPECT_EQ(moved("/mnt/usb0/Set.zip", "/mnt/usb1/Set.zip"), "/mnt/usb1/Set.zip");
    // In its emulator's own folder, which moves with the emulator.
    library::Title own = listing("/app0/mine/Fen.gba");
    own.path = "/mnt/usb0/RetroArch/mine/Fen.gba";
    library::move_to_slot(&own, "/mnt/usb1/RetroArch/mine/Fen.gba");
    EXPECT_EQ(own.path, "/mnt/usb1/RetroArch/mine/Fen.gba");
    EXPECT_EQ(own.rom, "/app0/mine/Fen.gba");
    // From another file beside it: a disc's image, where its sheet is stale.
    EXPECT_EQ(moved("/mnt/usb0/psx/Fen.cue", "/mnt/usb0/psx/Fen.bin"), "/mnt/usb0/psx/Fen.bin");
    library::move_to_slot(&own, "/mnt/usb1/RetroArch/mine/Fen 2.gba");
    EXPECT_EQ(own.path, "/mnt/usb1/RetroArch/mine/Fen 2.gba");
    EXPECT_EQ(own.rom, "/app0/mine/Fen 2.gba");
}

// Where the player's folder is looked for. A port with no drive at it is an
// empty folder on a console.
TEST(DriveGames, KnowsWhereToLookForAFolder)
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "orion-folder-places";
    fs::remove_all(root);
    const std::string mnt = (root / "mnt").string();
    for (const char *folder : {"usb0", "usb1/roms", "usb2/roms", "usb3", "ext0/roms"})
        fs::create_directories(mnt + "/" + folder);
    std::ofstream(mnt + "/usb2/games") << "no folder";
    fs::create_directories(root / "data/empty");

    const auto there = [&mnt](const std::string &path)
    { return library::folder_is_there(mnt + "/" + path, mnt); };
    EXPECT_TRUE(there("usb1"));
    EXPECT_TRUE(there("usb1/roms")); // empty, and the player's own
    EXPECT_FALSE(there("usb0"));
    EXPECT_FALSE(there("usb7"));
    EXPECT_FALSE(there("usb2/games"));
    EXPECT_FALSE(there("usb0/roms"));
    EXPECT_TRUE(library::folder_is_there((root / "data/empty").string(), mnt));

    const auto places = [&mnt](const std::string &folder, Paths others = {})
    {
        for (std::string &other : others)
            other.insert(0, mnt + "/");
        Paths found = library::folder_places(mnt + "/" + folder, others, mnt);
        for (std::string &place : found)
            place.erase(0, mnt.size() + 1);
        return found;
    };
    EXPECT_EQ(places("usb1/roms"), Paths{"usb1/roms"});
    EXPECT_EQ(places("usb0/roms"), (Paths{"usb1/roms", "usb2/roms", "ext0/roms"}));
    EXPECT_EQ(places("usb0/roms", {"usb0/roms", "usb2/roms"}), (Paths{"usb1/roms", "ext0/roms"}));
    EXPECT_EQ(places("usb0"), (Paths{"usb1", "usb2", "ext0"}));
    // At no port: where it was, for when its drive is back.
    EXPECT_EQ(places("usb0/games"), Paths{"usb0/games"});
    EXPECT_EQ(places("usb0/roms", {"usb1/roms", "usb2/roms", "ext0/roms"}), Paths{"usb0/roms"});
    EXPECT_EQ(library::folder_places("/data/none", {}, mnt), Paths{"/data/none"});
    fs::remove_all(root);
}

// A folder on "the USB drive" is where the drive is, and is made there: it was
// made at the first port, whether a drive was in it or not. The extended storage
// is no USB drive: one that was chosen instead of the other was not used.
TEST(DriveGames, KeepsAFolderOnItsKindOfDrive)
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "orion-drive-folder";
    fs::remove_all(root);
    const std::string mnt = (root / "mnt").string();
    for (const char *slot : {"usb0", "usb1", "usb2", "usb3", "ext0", "ext1"})
        fs::create_directories(mnt + "/" + slot);
    // The slot it is at. empty: those with a drive that has nothing on it.
    const auto at = [&mnt](const std::string &chosen, const Paths &empty = {})
    {
        const std::string folder = library::drive_folder(
            mnt + "/" + chosen + "/ORION/art",
            [&](const std::string &slot) {
                return std::find(empty.begin(), empty.end(), slot.substr(mnt.size() + 1)) !=
                       empty.end();
            },
            mnt);
        EXPECT_TRUE(folder.ends_with("/ORION/art")) << folder;
        return folder.substr(mnt.size() + 1, 4);
    };
    EXPECT_EQ(at("usb0"), "usb0"); // no drive: where it was chosen
    EXPECT_EQ(at("usb0", {"usb2"}), "usb2");
    EXPECT_EQ(at("usb0", {"ext0"}), "usb0");
    fs::create_directories(mnt + "/usb3/roms");
    EXPECT_EQ(at("usb0"), "usb3");
    EXPECT_EQ(at("usb0", {"usb2"}), "usb2");
    EXPECT_EQ(at("usb0", {"usb0"}), "usb0"); // its own comes first
    EXPECT_EQ(at("usb1", {"usb0"}), "usb0");
    fs::create_directories(mnt + "/usb0/films");
    EXPECT_EQ(at("usb0"), "usb0");
    // It is on one of them, whatever else is there.
    fs::create_directories(mnt + "/usb3/ORION/art");
    EXPECT_EQ(at("usb0"), "usb3");
    fs::create_directories(mnt + "/usb0/ORION/art");
    EXPECT_EQ(at("usb0"), "usb0");
    EXPECT_EQ(at("usb3"), "usb3");
    EXPECT_EQ(at("usb1"), "usb0");
    // The extended storage has two places of its own.
    EXPECT_EQ(at("ext0"), "ext0");
    EXPECT_EQ(at("ext0", {"ext1"}), "ext1");
    fs::create_directories(mnt + "/ext1/homebrew");
    EXPECT_EQ(at("ext0"), "ext1");
    fs::create_directories(mnt + "/ext0/ORION/art");
    EXPECT_EQ(at("ext1"), "ext0");
    fs::remove_all(mnt + "/usb0");
    fs::remove_all(mnt + "/usb3");
    EXPECT_EQ(at("usb0"), "usb0");
    // One on the console's own storage is where it is.
    const auto everywhere = [](const std::string &) { return true; };
    EXPECT_EQ(library::drive_folder("/data/covers", everywhere, mnt), "/data/covers");
    fs::remove_all(root);
}

// Games a list has at a port where they are not, and that are at another one:
// their own drive is there, or they were deleted and it has a copy of them.
TEST(DriveGames, TellsAnotherDriveFromACopyOfThisOne)
{
    const auto game = [](const std::string &path)
    {
        library::Title title = listing(path);
        title.id = "listed as " + path.substr(path.rfind('/') + 1);
        return title;
    };
    const auto at = [](const std::string &slot, const Paths &files)
    {
        Paths paths;
        for (const std::string &file : files)
            paths.push_back("/mnt/" + slot + "/" + file);
        return paths;
    };
    // All of these are listed at usb0. Some are there; the others were found
    // on a drive that has these files. Which of them are to start from there.
    const auto start =
        [&](const Paths &there, const Paths &elsewhere, const std::string &slot, const Paths &files)
    {
        library::SwappedDrives drives;
        for (const std::string &path : at("usb0", there))
            drives.there(path);
        for (const std::string &file : elsewhere)
            drives.elsewhere("/mnt/usb0/" + file, game("/mnt/" + slot + "/" + file), true);
        const Paths on_drive = at(slot, files);
        const auto has = [&on_drive](const std::string &path)
        { return std::find(on_drive.begin(), on_drive.end(), path) != on_drive.end(); };
        Paths games;
        for (const library::SwappedDrives::Game &one : drives.take(has))
            games.push_back(one.title.rom.substr(5));
        EXPECT_TRUE(drives.take(has).empty());
        return games;
    };
    // Nothing of what was listed is there: another drive is.
    EXPECT_EQ(start({}, {"gba/Moss.gba", "gba/Fen.gba"}, "usb1", {"gba/Moss.gba", "gba/Fen.gba"}),
              (Paths{"usb1/gba/Moss.gba", "usb1/gba/Fen.gba"}));
    // Two drives were listed at this port, one after the other. However many of
    // the first there are, the second's are not copies of them.
    EXPECT_EQ(
        start({"gba/A.gba", "gba/B.gba", "gba/C.gba"}, {"gba/Moss.gba"}, "ext0", {"gba/Moss.gba"}),
        Paths{"ext0/gba/Moss.gba"});
    // Not either when they have a game in common, and fewer than are missing.
    EXPECT_EQ(start({"gba/A.gba", "nds/B.nds"}, {"gba/Moss.gba", "gba/Fen.gba"}, "usb1",
                    {"gba/A.gba", "gba/Moss.gba", "gba/Fen.gba"}),
              (Paths{"usb1/gba/Moss.gba", "usb1/gba/Fen.gba"}));
    // A copy of the drive has the games that are still there too, in whichever
    // folder: Moss was deleted.
    EXPECT_EQ(
        start({"gba/A.gba", "nds/B.nds"}, {"gba/Moss.gba"}, "usb1", {"nds/B.nds", "gba/Moss.gba"}),
        Paths());

    // One that two lists name counts once, and each drive is told for itself.
    library::SwappedDrives drives;
    drives.there("/mnt/usb0/gba/A.gba");
    drives.there("/mnt/usb2/gba/B.gba"); // at a port no game is missing from
    drives.there("/data/gba/A.gba");     // on no drive
    drives.elsewhere("/mnt/usb0/gba/Moss.gba", game("/mnt/usb1/gba/Moss.gba"), true);
    drives.elsewhere("/mnt/usb0/gba/Moss.gba", game("/mnt/usb1/gba/Moss.gba"), true);
    drives.elsewhere("/mnt/usb0/gba/Set.zip", game("/mnt/usb3/gba/Set.zip#Reef.gba"), false);
    drives.elsewhere("/data/gba/Fen.gba", game("/mnt/usb1/gba/Fen.gba"), true);
    Paths asked;
    const std::vector<library::SwappedDrives::Game> games = drives.take(
        [&asked](const std::string &path)
        {
            asked.push_back(path);
            return path == "/mnt/usb1/gba/A.gba";
        });
    ASSERT_EQ(games.size(), 1u);
    EXPECT_EQ(games[0].title.rom, "/mnt/usb3/gba/Set.zip#Reef.gba");
    EXPECT_FALSE(games[0].alone);
    EXPECT_EQ(asked, (Paths{"/mnt/usb1/gba/A.gba", "/mnt/usb3/gba/A.gba"}));

    // Nothing is asked of the drives when every game is where it was listed.
    library::SwappedDrives home;
    home.there("/mnt/usb0/gba/A.gba");
    EXPECT_TRUE(home.take({}).empty());
}

// The titles of games that are listed by these paths, once the player's
// records were looked at: each by the path that its ID was made from. played
// gets what else the play records know them as, the same way.
Paths titles_of(const Paths &games, const Paths &kept, const Paths &played = {},
                std::map<std::string, std::string> *played_as = nullptr)
{
    Paths every = games;
    library::TitleRecords records;
    for (const std::string &path : kept)
    {
        records.kept.insert(library::rom_id(path));
        every.push_back(path);
    }
    for (const std::string &path : played)
    {
        records.played.insert(library::rom_id(path));
        every.push_back(path);
    }
    const auto path_of = [&every](const std::string &id)
    {
        const auto at = std::find_if(every.begin(), every.end(), [&id](const std::string &path)
                                     { return library::rom_id(path) == id; });
        return at == every.end() ? "none of these: " + id : *at;
    };
    library::EmulatorGames found = search_of(games);
    library::keep_titles(&found, records);
    Paths titles;
    for (std::size_t i = 0; i < found.roms.size(); ++i)
    {
        EXPECT_EQ(found.roms[i].rom, games[i]); // it starts from where it is
        titles.push_back(path_of(found.roms[i].id));
    }
    const auto &same = found.known_as;
    if (played_as != nullptr)
    {
        for (const auto &[id, game] : same)
            played_as->emplace(path_of(id), path_of(game));
    }
    else
        EXPECT_TRUE(same.empty());
    return titles;
}

// A game an emulator finds on a drive by itself was another title at every
// port. It is the one the player starred, named or moved to a tab.
TEST(DriveGames, AGameStaysTheTitleThePlayerKnows)
{
    const std::string star = "/mnt/usb0/PS2/Kiln.iso";
    for (const char *now : {"/mnt/usb0/PS2/Kiln.iso", "/mnt/usb1/PS2/Kiln.iso",
                            "/mnt/usb7/PS2/Kiln.iso", "/mnt/ext0/PS2/Kiln.iso"})
        EXPECT_EQ(titles_of({now}, {star}), Paths{star}) << now;
    EXPECT_EQ(titles_of({star}, {"/mnt/ext1/PS2/Kiln.iso"}), Paths{"/mnt/ext1/PS2/Kiln.iso"});
    // One the player has nothing of is the title it is listed as, and so is
    // one with something of its own here: that is what they see at this port.
    EXPECT_EQ(titles_of({"/mnt/usb1/PS2/Reef.iso"}, {star}), Paths{"/mnt/usb1/PS2/Reef.iso"});
    EXPECT_EQ(titles_of({"/mnt/usb1/PS2/Kiln.iso"}, {star, "/mnt/usb1/PS2/Kiln.iso"}),
              Paths{"/mnt/usb1/PS2/Kiln.iso"});
    // A game of an archive is that one, not its neighbour or the whole of it.
    EXPECT_EQ(titles_of({"/mnt/usb1/gba/Set.zip#Moss.gba", "/mnt/usb1/gba/Set.zip#Fen.gba"},
                        {"/mnt/usb0/gba/Set.zip#Moss.gba", "/mnt/usb0/gba/Set.zip"}),
              (Paths{"/mnt/usb0/gba/Set.zip#Moss.gba", "/mnt/usb1/gba/Set.zip#Fen.gba"}));
    // The same name in another folder, or on no drive, is another game.
    for (const char *other : {"/mnt/usb1/PCSX2/games/Kiln.iso", "/data/PS2/Kiln.iso",
                              "/app0/games/Kiln.iso", "/mnt/usb1/ps2/Kiln.iso"})
        EXPECT_EQ(titles_of({other}, {star}), Paths{other}) << other;
}

// Two drives with the same folders hold two games. The title is the one's that
// is listed as it, and the first one's when neither is.
TEST(DriveGames, ATitleIsOneGames)
{
    const Paths both = {"/mnt/usb1/PS2/Kiln.iso", "/mnt/usb2/PS2/Kiln.iso"};
    EXPECT_EQ(titles_of(both, {"/mnt/usb2/PS2/Kiln.iso"}), both);
    EXPECT_EQ(titles_of(both, {"/mnt/usb0/PS2/Kiln.iso"}),
              (Paths{"/mnt/usb0/PS2/Kiln.iso", "/mnt/usb2/PS2/Kiln.iso"}));
    // Something kept at two other ports: one of them it is, always the same.
    EXPECT_EQ(titles_of({"/mnt/usb3/PS2/Kiln.iso"}, {both[1], both[0]}), Paths{both[0]});
}

// PS5SX3 has a list of its own, with its folder on a drive in capitals or
// not; ORION looks for it in capitals. It is one folder.
TEST(DriveGames, APs3FolderIsTheSameInCapitals)
{
    const std::string small = "/mnt/usb0/ps3/Reef/PS3_GAME/PARAM.SFO";
    const std::string large = "/mnt/usb0/PS3/Reef/PS3_GAME/PARAM.SFO";
    const std::string moved = "/mnt/usb1/PS3/Reef/PS3_GAME/PARAM.SFO";
    EXPECT_EQ(titles_of({moved}, {small}), Paths{small});
    EXPECT_EQ(titles_of({moved}, {large}), Paths{large});
    // Listed the one way before PS5SX3 had seen it and the other way since.
    EXPECT_EQ(titles_of({small}, {large}), Paths{large});
    EXPECT_EQ(titles_of({large}, {small}), Paths{small});
    // Only that folder, at the top of the drive.
    EXPECT_EQ(titles_of({"/mnt/usb0/a/PS3/Reef.iso"}, {"/mnt/usb0/a/ps3/Reef.iso"}),
              Paths{"/mnt/usb0/a/PS3/Reef.iso"});
}

// ORION listed the games of a PS3 folder twice, once by each name, and the
// player may have hidden one of the two. The one they see is no such title. A
// game that is hidden is hidden at every port.
TEST(DriveGames, AHiddenTitleHidesNoOther)
{
    const auto title_of = [](const std::string &path, const std::string &hidden)
    {
        library::EmulatorGames found = search_of({path});
        library::TitleRecords records;
        records.kept = records.hidden = {library::rom_id(hidden)};
        library::keep_titles(&found, records);
        return found.roms.at(0).id;
    };
    const std::string large = "/mnt/usb0/PS3/Reef/PS3_GAME/PARAM.SFO";
    const std::string small = "/mnt/usb0/ps3/Reef/PS3_GAME/PARAM.SFO";
    const std::string moved = "/mnt/usb1/PS3/Reef/PS3_GAME/PARAM.SFO";
    EXPECT_EQ(title_of(large, small), library::rom_id(large));
    EXPECT_EQ(title_of(moved, small), library::rom_id(moved));
    EXPECT_EQ(title_of(moved, large), library::rom_id(large));
}

// A drive's file system ignores capitals. Other folders are what they are
// called.
TEST(DriveGames, CapitalsDoNotCountOnADrive)
{
    EXPECT_EQ(library::path_key("/mnt/usb0/PSX/Fen (USA).chd"), "/mnt/usb0/psx/fen (usa).chd");
    EXPECT_EQ(library::path_key("/mnt/ext1/PlayStation"), "/mnt/ext1/playstation");
    EXPECT_EQ(library::path_key("/play/usb7/PSX", "/play"), "/play/usb7/psx");
    for (const char *other : {"/data/PSX/Fen.chd", "/app0/Games/Fen.chd", "/mnt/usb/PSX", ""})
        EXPECT_EQ(library::path_key(other), other);
}

// RetroArch's list has a folder by the name it has on the drive, and an
// emulator that looks for it by itself by the name it asked for: each game in
// it was there twice. The first title stays.
TEST(DriveGames, AFileOnADriveIsListedOnce)
{
    library::EmulatorGames games = search_of(
        {"/mnt/usb0/PSX/Fen.chd", "/data/PSX/Fen.chd", "/mnt/usb0/GBA/Set.zip#Moss.gba",
         "/mnt/usb0/psx/Fen.chd", "/mnt/usb0/psx/Glen.chd", "/data/psx/Fen.chd",
         "/mnt/usb1/psx/Fen.chd", "/mnt/usb0/gba/Set.zip#Moss.gba",
         "/mnt/usb0/gba/Set.zip#Kiln.gba", "/mnt/usb0/Psx/FEN.chd", "/mnt/usb0/gba/Set.zip"});
    // One in its emulator's folder on the drive is /app0 to it, and stays so.
    library::Title own = listing("/app0/games/Reef.chd");
    own.path = "/mnt/usb0/homebrew/PPSA99248/games/Reef.chd";
    games.roms.push_back(own);
    games.roms.push_back(listing(own.path));
    EXPECT_EQ(library::take_doubles(&games), 3);
    EXPECT_EQ(paths_of(games.roms),
              (Paths{"/mnt/usb0/PSX/Fen.chd", "/data/PSX/Fen.chd", "/mnt/usb0/GBA/Set.zip#Moss.gba",
                     "/mnt/usb0/psx/Glen.chd", "/data/psx/Fen.chd", "/mnt/usb1/psx/Fen.chd",
                     "/mnt/usb0/gba/Set.zip#Kiln.gba", "/mnt/usb0/gba/Set.zip",
                     "/app0/games/Reef.chd", own.path}));
    ASSERT_EQ(games.doubles.size(), 2u);
    EXPECT_EQ(paths_of(games.doubles.at(library::rom_id("/mnt/usb0/PSX/Fen.chd"))),
              (Paths{"/mnt/usb0/psx/Fen.chd", "/mnt/usb0/Psx/FEN.chd"}));
    EXPECT_EQ(paths_of(games.doubles.at(library::rom_id("/mnt/usb0/GBA/Set.zip#Moss.gba"))),
              Paths{"/mnt/usb0/gba/Set.zip#Moss.gba"});
    EXPECT_EQ(library::take_doubles(&games), 0); // each is there once now
    EXPECT_EQ(games.roms.size(), 10u);
    // A list from another port, whose drive is found at the one where the file
    // has two titles already: they are all the first one's.
    games = search_of({"/mnt/usb0/Psx/Fen.chd", "/mnt/usb1/psx/Fen.chd", "/mnt/usb1/PSX/Fen.chd"});
    EXPECT_EQ(library::take_doubles(&games), 1);
    library::move_to_slot(&games.roms[0], "/mnt/usb1/Psx/Fen.chd");
    EXPECT_EQ(library::take_doubles(&games), 1);
    ASSERT_EQ(games.doubles.size(), 1u);
    EXPECT_EQ(paths_of(games.doubles.at(library::rom_id("/mnt/usb0/Psx/Fen.chd"))),
              (Paths{"/mnt/usb1/psx/Fen.chd", "/mnt/usb1/PSX/Fen.chd"}));
}

// What stays of a file with two titles, RetroArch's in PSX/ and PSwanStation's
// in psx/, and what else it is known as: "PSX in RetroArch, also psx". The
// titles the player starred, hid or played are given by those folders.
std::string one_of_two(const Paths &starred, const Paths &hid, const Paths &played = {},
                       library::Title *left = nullptr)
{
    const auto id_of = [](const std::string &folder)
    { return library::rom_id("/mnt/usb0/" + folder + "/Fen.chd"); };
    library::EmulatorGames games = search_of({"/mnt/usb0/PSX/Fen.chd", "/mnt/usb0/psx/Fen.chd"});
    games.roms[0].launcher = "RetroArch";
    games.roms[1].launcher = "PSwanStation";
    games.roms[1].icon = "cover.png";
    games.roms[1].serial = "SCUS-90000";
    EXPECT_EQ(library::take_doubles(&games), 1);
    library::TitleRecords records;
    for (const std::string &folder : starred)
        records.kept.insert(id_of(folder));
    for (const std::string &folder : hid)
    {
        records.kept.insert(id_of(folder));
        records.hidden.insert(id_of(folder));
    }
    for (const std::string &folder : played)
        records.played.insert(id_of(folder));
    library::keep_titles(&games, records);
    EXPECT_TRUE(games.doubles.empty());
    if (games.roms.size() != 1)
        return "not one";
    if (left != nullptr)
        *left = games.roms[0];
    const auto name = [&](const std::string &id) -> std::string {
        return id == id_of("PSX") ? "PSX" : id == id_of("psx") ? "psx" : id;
    };
    std::string text = name(games.roms[0].id) + " in " + games.roms[0].launcher;
    for (const auto &[id, game] : games.known_as)
        text += (game == games.roms[0].id ? ", also " : ", not ") + name(id);
    return text;
}

TEST(DriveGames, AFileWithTwoTitlesHasWhatThePlayerHasOfBoth)
{
    EXPECT_EQ(one_of_two({}, {}), "PSX in RetroArch, also psx");
    EXPECT_EQ(one_of_two({"PSX"}, {}), "PSX in RetroArch, also psx");
    EXPECT_EQ(one_of_two({"psx"}, {}), "psx in RetroArch, also PSX");
    EXPECT_EQ(one_of_two({"PSX", "psx"}, {}), "PSX in RetroArch, also psx");
    // The play of both is the game's, whichever title it is.
    EXPECT_EQ(one_of_two({}, {}, {"PSX", "psx"}), "PSX in RetroArch, also psx");
    EXPECT_EQ(one_of_two({"psx"}, {}, {"PSX", "psx"}), "psx in RetroArch, also PSX");
    // The other title's cover, where the first has none.
    library::Title left;
    one_of_two({}, {}, {}, &left);
    EXPECT_EQ(left.icon, "cover.png");
    EXPECT_EQ(left.serial, "SCUS-90000");
}

// Being there twice, one of the two may have been hidden. The other is what
// the player sees and plays: it stays, and starts where it did.
TEST(DriveGames, OfTwoTitlesTheOneThePlayerSeesStays)
{
    EXPECT_EQ(one_of_two({}, {"psx"}), "PSX in RetroArch, also psx");
    EXPECT_EQ(one_of_two({}, {"PSX"}), "psx in PSwanStation, also PSX");
    // A star on the hidden one is no reason to hide the other either.
    EXPECT_EQ(one_of_two({"psx"}, {"psx"}), "PSX in RetroArch, also psx");
    EXPECT_EQ(one_of_two({"PSX"}, {"PSX"}), "psx in PSwanStation, also PSX");
    // Hidden by both names, the game is hidden.
    EXPECT_EQ(one_of_two({}, {"PSX", "psx"}), "PSX in RetroArch, also psx");
}

// What was played at one port and at another is play of one game, whichever
// title it is.
TEST(DriveGames, PlayAtEveryPortIsTheGames)
{
    using Same = std::map<std::string, std::string>;
    const std::string first = "/mnt/usb0/PS2/Kiln.iso";
    const std::string second = "/mnt/usb1/PS2/Kiln.iso";
    Same same;
    // Starred at the one and played at both: the starred one it is.
    EXPECT_EQ(titles_of({second}, {first}, {first, second}, &same), Paths{first});
    EXPECT_EQ(same, (Same{{second, first}}));
    // Only played, here and there: it stays what it is.
    same.clear();
    EXPECT_EQ(titles_of({second}, {}, {first, "/mnt/ext0/PS2/Kiln.iso", second}, &same),
              Paths{second});
    EXPECT_EQ(same, (Same{{first, second}, {"/mnt/ext0/PS2/Kiln.iso", second}}));
    // Kept at both and played at the other: this port's, with all of the play.
    same.clear();
    EXPECT_EQ(titles_of({second}, {first, second}, {first}, &same), Paths{second});
    EXPECT_EQ(same, (Same{{first, second}}));
    // Two drives are two games, and a game that is gone is no other.
    same.clear();
    titles_of({first, second}, {}, {first, second, "/mnt/usb0/PS2/Reef.iso"}, &same);
    EXPECT_TRUE(same.empty());
}

} // namespace
} // namespace hui
