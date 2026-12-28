// ORION Media Center - Tests: RetroArch's cores and content as library entries.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// tests/fixtures/retroarch is an invented RetroArch folder: three cores, two
// systems with games, one system with no core and one with only a file no
// core takes. Starfall Racer has RetroArch box art, Moon Garden an ES-DE
// cover, Comet Post none.

#include "core/save_file.hpp"
#include "core/zip.hpp"
#include "library/emulators.hpp"
#include "library/game_set.hpp"
#include "library/library.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <tuple>
#include <utility>

namespace hui
{
namespace
{

library::Title retroarch()
{
    library::ScanOptions options;
    options.roots = {std::string(HUI_SOURCE_DIR) + "/tests/fixtures/retroarch/homebrew"};
    const std::vector<library::Title> titles = library::scan(options);
    EXPECT_EQ(titles.size(), 1u);
    return titles.empty() ? library::Title() : titles.front();
}

// A playlist of these paths as RetroArch writes one, each game named by its file.
std::string playlist_of(const std::vector<std::string> &paths)
{
    std::string items;
    for (const std::string &path : paths)
        items += (items.empty() ? "" : ", ") + std::string(R"({"path": ")") + path +
                 R"(", "label": ")" + path.substr(path.find_last_of("/#") + 1) +
                 R"(", "db_name": "gba.lpl"})";
    return "{\"items\": [" + items + "]}";
}

// The tabs and the emulators' counts after games left or changed emulators: a
// system with a game has its tab, in its place, and one with none has no tab.
TEST(Emulators, TheTabsFollowTheGames)
{
    library::EmulatorGames games;
    for (const char *id : {"PPSA99201", "PPSA99202"})
        games.emulator.apps.emplace_back().title_id = id;
    const auto add = [&games](const char *system, int app)
    {
        library::Title &rom = games.roms.emplace_back();
        rom.system = system;
        rom.launcher = games.emulator.apps[static_cast<std::size_t>(app)].title_id;
    };
    const auto counts = [&games]()
    {
        library::count_games(&games);
        std::string text;
        for (const library::System &system : games.emulator.systems)
            text += system.short_name + " " + std::to_string(system.games) + ", ";
        return text + std::to_string(games.emulator.apps[0].games) + " and " +
               std::to_string(games.emulator.apps[1].games);
    };
    EXPECT_EQ(counts(), "0 and 0");
    add("Sony - PlayStation 2", 0);
    add("Nintendo - Game Boy Advance", 0);
    add("Nintendo - Game Boy Advance", 1);
    EXPECT_EQ(counts(), "GBA 2, PS2 1, 2 and 1");
    EXPECT_EQ(counts(), "GBA 2, PS2 1, 2 and 1");
    games.roms.erase(games.roms.begin());
    add("Nintendo - Nintendo DS", 1);
    EXPECT_EQ(counts(), "DS 1, GBA 2, 1 and 2");
}

TEST(Emulators, ListsEachRealFolderOnce)
{
    // On an exFAT drive ps1 and PS1 are one folder; a link stands in for that
    // here, where the filesystem keeps case.
    const std::filesystem::path drive = std::filesystem::temp_directory_path() / "orion-one-folder";
    std::filesystem::remove_all(drive);
    std::filesystem::create_directories(drive / "ps1");
    std::filesystem::create_directories(drive / "psx");
    std::filesystem::create_directory_symlink(drive / "ps1", drive / "PS1");
    const std::vector<std::string> kept = library::distinct_folders(
        {(drive / "ps1").string(), (drive / "PS1").string(), (drive / "psx").string(),
         (drive / "missing").string(), (drive / "ps1").string()});
    ASSERT_EQ(kept.size(), 2u);
    EXPECT_EQ(kept[0], (drive / "ps1").string());
    EXPECT_EQ(kept[1], (drive / "psx").string());
    std::filesystem::remove_all(drive);
}

TEST(Emulators, FindsRetroArchByNameAndCores)
{
    const library::Title title = retroarch();
    EXPECT_EQ(title.id, "PPSA90120");
    EXPECT_TRUE(library::is_retroarch(title));
    library::Title other = title;
    other.name = "Starfall Arcade";
    EXPECT_FALSE(library::is_retroarch(other));
}

TEST(Emulators, TurnsContentFoldersIntoSystemsAndGames)
{
    std::vector<library::Title> roms;
    const library::Emulator emulator = library::scan_retroarch(retroarch(), &roms);
    ASSERT_EQ(emulator.apps.size(), 1u);
    EXPECT_EQ(emulator.apps.front().key, "retroarch");
    EXPECT_EQ(emulator.apps.front().title_id, "PPSA90120");
    EXPECT_EQ(emulator.cores.size(), 3u);
    ASSERT_EQ(emulator.systems.size(), 2u); // Saturn and Game Boy have no games
    const library::System &ds = emulator.systems[0];
    const library::System &gba = emulator.systems[1];
    EXPECT_EQ(ds.short_name, "DS");
    EXPECT_EQ(ds.games, 1);
    EXPECT_EQ(gba.short_name, "GBA");
    EXPECT_EQ(gba.games, 2);
    EXPECT_EQ(gba.cores.size(), 2u); // mGBA and VBA Next both play it

    ASSERT_EQ(roms.size(), 3u);
    const library::Title *starfall = nullptr;
    for (const library::Title &rom : roms)
    {
        EXPECT_TRUE(rom.is_rom());
        EXPECT_TRUE(library::is_item_id(rom.id)) << rom.id;
        EXPECT_EQ(rom.launcher, "PPSA90120");
        EXPECT_EQ(rom.rom.rfind("/app0/content/", 0), 0u) << rom.rom;
        if (rom.name == "Starfall Racer")
            starfall = &rom;
    }
    ASSERT_NE(starfall, nullptr);
    EXPECT_EQ(starfall->system, "Nintendo - Game Boy Advance");
    EXPECT_EQ(starfall->rom, "/app0/content/Nintendo - Game Boy Advance/Starfall Racer (USA).gba");
    // The same file always gets the same ID.
    EXPECT_EQ(starfall->id, library::rom_id(starfall->rom));
}

// content/gba beside content/Nintendo - Game Boy Advance: one system, both
// folders' games on it.
TEST(Emulators, ShortContentFoldersJoinTheirSystem)
{
    const std::filesystem::path root =
        std::filesystem::temp_directory_path() / "orion-short-folder";
    std::filesystem::remove_all(root);
    std::filesystem::copy(std::string(HUI_SOURCE_DIR) + "/tests/fixtures/retroarch/homebrew", root,
                          std::filesystem::copy_options::recursive);
    const std::filesystem::path gba = root / "PPSA90120" / "content" / "gba";
    std::filesystem::create_directories(gba);
    std::ofstream(gba / "Paper Kite (USA).gba") << "rom";
    library::ScanOptions options;
    options.roots = {root.string()};
    const std::vector<library::Title> titles = library::scan(options);
    ASSERT_EQ(titles.size(), 1u);
    std::vector<library::Title> roms;
    const library::Emulator emulator = library::scan_retroarch(titles.front(), &roms);
    ASSERT_EQ(emulator.systems.size(), 2u);
    EXPECT_EQ(emulator.systems[1].short_name, "GBA");
    EXPECT_EQ(emulator.systems[1].games, 3);
    const auto kite = std::find_if(roms.begin(), roms.end(), [](const library::Title &rom)
                                   { return rom.name == "Paper Kite"; });
    ASSERT_NE(kite, roms.end());
    EXPECT_EQ(kite->system, "Nintendo - Game Boy Advance");
    EXPECT_EQ(kite->rom, "/app0/content/gba/Paper Kite (USA).gba");
    std::filesystem::remove_all(root);
}

TEST(Emulators, ListsWhatRetroArchsPlaylistsList)
{
    std::vector<library::Title> roms;
    library::Emulator emulator = library::scan_retroarch(retroarch(), &roms);
    const std::size_t before = roms.size();
    // A manual scan of a drive's folder, as RetroArch writes one: the
    // playlist's name says the system.
    const std::string gba = R"json({
      "version": "1.5",
      "default_core_path": "/app0/cores/mgba_libretro.so",
      "scan_content_dir": "/mnt/usb0/roms/gba",
      "items": [
        {"path": "/mnt/usb0/roms/gba/Super Mario Bros. 3 (U) [!].gba", "label": "Super Mario Bros. 3 (U) [!]",
         "core_path": "DETECT", "core_name": "DETECT", "db_name": "gba.lpl"},
        {"path": "/mnt/usb0/roms/gba/Rune Song.zip#Rune Song.gba", "label": "",
         "core_path": "DETECT", "core_name": "DETECT", "db_name": "gba.lpl"},
        {"path": "/app0/content/Nintendo - Game Boy Advance/Starfall Racer (USA).gba",
         "label": "Starfall Racer (USA)", "db_name": "gba.lpl"}
      ]})json";
    EXPECT_EQ(library::read_retroarch_playlist(emulator, gba, "gba.lpl", &roms),
              2); // one was listed
    // A playlist named for nothing: the entry's database, else the default core.
    const std::string mixed = R"json({
      "default_core_path": "/app0/cores/mgba_libretro.so",
      "items": [
        {"path": "/data/roms/Paper Moon.nds", "label": "Paper Moon (E)",
         "db_name": "Nintendo - Nintendo DS.lpl"},
        {"path": "/data/roms/Lantern.gba", "label": "Lantern", "db_name": "Favourites.lpl"}
      ]})json";
    EXPECT_EQ(library::read_retroarch_playlist(emulator, mixed, "Favourites.lpl", &roms), 2);
    EXPECT_EQ(library::read_retroarch_playlist(emulator, "not json", "x.lpl", &roms), 0);
    // The folder it scanned is one of RetroArch's own, once, when it is a
    // path from the top: nothing else says where it is.
    for (const char *folder : {"/mnt/usb0/roms/gba", "roms/gba", ""})
        library::read_retroarch_playlist(
            emulator, std::string(R"({"items": [], "scan_content_dir": ")") + folder + "\"}",
            "gba.lpl", &roms);
    const std::vector<std::string> &folders = emulator.app("retroarch")->folders;
    EXPECT_EQ(std::count(folders.begin(), folders.end(), "/mnt/usb0/roms/gba"), 1);
    EXPECT_EQ(std::count(folders.begin(), folders.end(), "roms/gba"), 0);
    EXPECT_EQ(std::count(folders.begin(), folders.end(), ""), 0);
    // A file deleted from a folder that is there is left out; its neighbour,
    // still there, stays (the folder is listed once for both).
    const std::string here = std::string(HUI_SOURCE_DIR) + "/tests/fixtures/music";
    const std::string gone =
        R"json({"items": [{"path": ")json" + here +
        R"json(/no-such-game.gba", "label": "Gone", "db_name": "gba.lpl"},
        {"path": ")json" +
        here + R"json(/game_net.ogg", "label": "Still Here", "db_name": "gba.lpl"}]})json";
    EXPECT_EQ(library::read_retroarch_playlist(emulator, gone, "gba.lpl", &roms), 1);
    ASSERT_EQ(roms.size(), before + 5u);

    const auto find = [&](const std::string &name) -> const library::Title *
    {
        for (const library::Title &rom : roms)
        {
            if (rom.name == name)
                return &rom;
        }
        return nullptr;
    };
    const library::Title *mario = find("Super Mario Bros. 3");
    ASSERT_NE(mario, nullptr);
    EXPECT_EQ(mario->system, "Nintendo - Game Boy Advance");
    EXPECT_EQ(mario->rom, "/mnt/usb0/roms/gba/Super Mario Bros. 3 (U) [!].gba");
    EXPECT_EQ(mario->launcher, "PPSA90120");
    const library::Title *rune = find("Rune Song");
    ASSERT_NE(rune, nullptr);
    EXPECT_EQ(rune->rom, "/mnt/usb0/roms/gba/Rune Song.zip#Rune Song.gba");
    EXPECT_EQ(rune->path, "/mnt/usb0/roms/gba/Rune Song.zip");
    ASSERT_NE(find("Paper Moon"), nullptr);
    EXPECT_EQ(find("Paper Moon")->system, "Nintendo - Nintendo DS");
    ASSERT_NE(find("Lantern"), nullptr);
    EXPECT_EQ(find("Lantern")->system, "Nintendo - Game Boy Advance");
    EXPECT_EQ(emulator.apps.front().games, 5);
    EXPECT_EQ(emulator.apps.front().folders.back(), "/mnt/usb0/roms/gba");
}

// What another program calls a game may be in letters ORION cannot show. Its
// file's name is taken then, unless that is no better.
TEST(Emulators, TakesTheFilesNameWhereTheListsCannotBeRead)
{
    std::vector<library::Title> roms;
    library::Emulator emulator = library::scan_retroarch(retroarch(), &roms);
    roms.clear();
    const std::string playlist = R"json({"items": [
        {"path": "/mnt/usb7/gba/Star Garden (Japan).gba", "label": "星の庭 (Japan)", "db_name": "gba.lpl"},
        {"path": "/mnt/usb7/gba/庭.gba", "label": "星の庭 2", "db_name": "gba.lpl"}]})json";
    EXPECT_EQ(library::read_retroarch_playlist(emulator, playlist, "gba.lpl", &roms), 2);
    library::EmulatorApp ecam;
    ecam.key = "ecam";
    ecam.name = "PS5-ECAM";
    ecam.title_id = "PPSA90140";
    emulator.apps.push_back(ecam);
    const std::string list = R"json({"switch": [
        {"name": "星の庭 3", "path": "/mnt/usb7/switch/Star Garden 3 (Japan).xci"},
        {"name": "星の庭 4", "path": "/mnt/usb7/switch/庭.xci"}]})json";
    EXPECT_EQ(library::read_ecam_library(emulator, list, "/nowhere", &roms), 2);
    std::vector<std::string> names;
    for (const library::Title &rom : roms)
        names.push_back(rom.name);
    EXPECT_EQ(names,
              (std::vector<std::string>{"Star Garden", "星の庭 2", "Star Garden 3", "星の庭 4"}));
}

// Every installed emulator that can play a game, each seeing the file where
// it does: /app0 is an app's own folder.
TEST(Emulators, ListsEveryWayToPlayAGame)
{
    library::Emulator emulator;
    library::EmulatorApp retroarch;
    retroarch.key = "retroarch";
    retroarch.name = "RetroArch";
    retroarch.title_id = "PPSA90120";
    retroarch.root = "/data/homebrew/PPSA90120";
    emulator.apps.push_back(retroarch);
    library::EmulatorApp porpoise;
    porpoise.key = "porpoise";
    porpoise.name = "Porpoise";
    porpoise.title_id = "PPSA90130";
    porpoise.root = "/data/homebrew/PPSA90130";
    emulator.apps.push_back(porpoise);
    library::Core dolphin;
    dolphin.file = "dolphin_libretro.so";
    dolphin.name = "Dolphin";
    dolphin.databases = {"Nintendo - GameCube", "Nintendo - Wii"};
    library::Core snes9x;
    snes9x.file = "snes9x_libretro.so";
    snes9x.name = "Snes9x";
    snes9x.databases = {"Nintendo - Super Nintendo Entertainment System"};
    emulator.cores = {dolphin, snes9x};

    library::Title disc;
    disc.id = "rom-000000000001";
    disc.system = "Nintendo - GameCube";
    disc.path = "/data/homebrew/PPSA90130/porpoise/games/Quiet Bay.rvz";
    disc.rom = "/app0/porpoise/games/Quiet Bay.rvz";
    disc.launcher = "PPSA90130";
    const std::vector<library::Player> players = library::players_for(emulator, disc);
    ASSERT_EQ(players.size(), 2u);
    EXPECT_EQ(players[0].key, "retroarch:dolphin_libretro.so");
    EXPECT_EQ(players[0].label, "RetroArch · Dolphin");
    EXPECT_EQ(players[0].core, "dolphin_libretro.so");
    // Porpoise's folder is not RetroArch's: RetroArch sees the full path.
    EXPECT_EQ(players[0].rom, disc.path);
    EXPECT_EQ(players[1].key, "porpoise");
    EXPECT_EQ(players[1].rom, disc.rom); // as Porpoise found it

    library::Title cart;
    cart.id = "rom-000000000002";
    cart.system = "Nintendo - Super Nintendo Entertainment System";
    cart.path = "/mnt/usb0/roms/snes/Lantern.sfc";
    cart.rom = cart.path;
    cart.launcher = "PPSA90120";
    ASSERT_EQ(library::players_for(emulator, cart).size(), 1u);
    EXPECT_EQ(library::players_for(emulator, cart)[0].key, "retroarch:snes9x_libretro.so");
    // A console title has none.
    library::Title console;
    console.id = "PPSA90101";
    EXPECT_TRUE(library::players_for(emulator, console).empty());
}

// PS5SX2 is handed a game through its disc helper's note, which it reads
// after its jailbreak: the full path even for a game in its own folder.
TEST(Emulators, PS5SX2IsHandedTheGameByItsFullPath)
{
    library::Emulator emulator;
    library::EmulatorApp sx2;
    sx2.key = "ps5sx2";
    sx2.name = "PS5SX2";
    sx2.title_id = "PPSA90131";
    sx2.root = "/data/homebrew/PPSA90131";
    emulator.apps.push_back(sx2);

    library::Title disc;
    disc.id = "rom-000000000003";
    disc.system = "Sony - PlayStation 2";
    disc.path = "/data/homebrew/PPSA90131/games/Paper Tiger (USA).iso";
    disc.rom = "/app0/games/Paper Tiger (USA).iso";
    disc.launcher = "PPSA90131";
    const std::vector<library::Player> players = library::players_for(emulator, disc);
    ASSERT_EQ(players.size(), 1u);
    EXPECT_EQ(players[0].label, "PS5SX2");
    EXPECT_EQ(players[0].rom, disc.path);
    EXPECT_EQ(library::note_file(sx2), "/data/PCSX2/logs/disc-launch.txt");
    EXPECT_EQ(library::start_note(sx2, disc, players[0].rom), disc.path + "\n");
    // A name on two lines names no file.
    EXPECT_EQ(library::start_note(sx2, disc, "/data/PCSX2/games/Paper\nTiger.iso"), "");
    EXPECT_EQ(library::start_note(sx2, disc, ""), "");
}

// A game that is a folder on its server is a list of its files here: each
// program is given the file of it that it takes.
TEST(Emulators, GivesEachEmulatorItsFileOfAFolder)
{
    library::Emulator emulator;
    for (const char *key : {"retroarch", "psswanstation", "ps5sx2", "porpoise"})
    {
        library::EmulatorApp &app = emulator.apps.emplace_back();
        app.key = key;
        app.title_id = std::string("ID-") + key;
        app.root = std::string("/data/homebrew/") + key;
    }
    const auto core = [&emulator](const char *file, const std::vector<std::string> &takes)
    {
        library::Core &one = emulator.cores.emplace_back();
        one.file = one.name = file;
        one.databases = {"Sony - PlayStation"};
        one.extensions = takes;
    };
    core("lists", {"cue", "m3u"});
    core("sheets", {"cue"});
    core("others", {"chd"});
    library::GameSet set;
    set.starts = {"Vale/Vale (Disc 1).cue", "Vale/Vale (Disc 2).cue"};
    set.others = {"Vale/Vale (Disc 1).bin", "Vale/Vale (Disc 2).bin"};
    const std::string folder = "/data/orion/romm/games/psx/";
    library::Title game;
    game.id = "rom-1";
    game.system = "Sony - PlayStation";
    game.path = game.rom = folder + "Vale.m3u";
    game.launcher = "ID-retroarch";
    game.set = std::make_shared<const library::GameSet>(set);
    // Each way to play it, and what it is given, from the folder on.
    const auto ways = [&]()
    {
        std::vector<std::string> lines;
        for (const library::Player &player : library::players_for(emulator, game))
        {
            EXPECT_EQ(player.rom.rfind(folder, 0), 0u) << player.rom;
            lines.push_back(player.key + ": " + player.rom.substr(folder.size()));
        }
        return lines;
    };
    using Lines = std::vector<std::string>;
    EXPECT_EQ(ways(),
              (Lines{"retroarch:lists: Vale.m3u", "retroarch:sheets: Vale/Vale (Disc 1).cue",
                     "retroarch:others: Vale/Vale (Disc 1).cue", // and says that it cannot
                     "psswanstation: Vale/Vale (Disc 1).cue"}));
    // As it came once, or as the server packs it: RetroArch unpacks that.
    game.set = std::make_shared<const library::GameSet>(library::GameSet{{"Vale/Vale.zip"}, {}});
    EXPECT_EQ(ways(), (Lines{"retroarch:lists: Vale/Vale.zip", "retroarch:sheets: Vale/Vale.zip",
                             "retroarch:others: Vale/Vale.zip"}));
    // The two beside each other: the packed one is every core's.
    game.set = std::make_shared<const library::GameSet>(
        library::GameSet{{"Vale/Vale.rom"}, {"Vale/Vale.zip"}});
    EXPECT_EQ(ways(), (Lines{"retroarch:lists: Vale/Vale.zip", "retroarch:sheets: Vale/Vale.zip",
                             "retroarch:others: Vale/Vale.zip"}));
    // Which files there are is not known before they are here.
    game.set = nullptr;
    game.remote = "http://nas:8080/api/roms/51/content/Vale.zip";
    EXPECT_EQ(ways(), (Lines{"retroarch:lists: Vale.m3u", "retroarch:sheets: Vale.m3u",
                             "retroarch:others: Vale.m3u", "psswanstation: Vale.m3u"}));
    // A list of the player's is what it is: PSwanStation reads none.
    game.remote.clear();
    EXPECT_EQ(ways(), (Lines{"retroarch:lists: Vale.m3u", "retroarch:sheets: Vale.m3u",
                             "retroarch:others: Vale.m3u"}));

    game.system = "Sony - PlayStation 2";
    game.set = std::make_shared<const library::GameSet>(
        library::GameSet{{"Vale/Vale.iso"}, {"Vale/Vale.srm"}});
    EXPECT_EQ(ways(), Lines{"ps5sx2: Vale/Vale.iso"});
    game.system = "Nintendo - GameCube";
    EXPECT_EQ(ways(), Lines{"porpoise: Vale/Vale.iso"});
    game.set = std::make_shared<const library::GameSet>(library::GameSet{{"Vale/Vale.bin"}, {}});
    EXPECT_EQ(ways(), Lines()); // nothing in it for Porpoise

    // A digital Xbox 360 game is a file without an ending, its data beside it.
    emulator.apps.front().key = "ps5x360";
    game.system = "Microsoft - Xbox 360";
    game.set = std::make_shared<const library::GameSet>(
        library::GameSet{{"Vale/584109AA/000D0000/AB12"}, {"Vale/584109AA/readme.xex"}});
    EXPECT_EQ(ways(), Lines{"ps5x360: Vale/584109AA/000D0000/AB12"});
}

// What a server or a network drive has was RetroArch's, whatever its system: a
// PS2 game was "no core plays PS2" though PS5SX2 was there to play it.
TEST(Emulators, AServersGameStartsInTheEmulatorThatPlaysIt)
{
    std::vector<library::Title> roms;
    library::Emulator emulator = library::scan_retroarch(retroarch(), &roms);
    roms.clear();
    std::vector<library::RemoteGame> games(2);
    games[0].system_folder = "ps2";
    games[0].name = "Paper Tiger";
    games[0].path = "/data/orion/romm/games/ps2/Paper Tiger.iso";
    games[0].remote = "http://nas:8080/api/roms/10/content/Paper%20Tiger.iso";
    games[1].system_folder = "gba";
    games[1].name = "Moon Garden";
    games[1].path = "/data/orion/romm/games/gba/Moon Garden.gba";
    games[1].remote = "http://nas:8080/api/roms/11/content/Moon%20Garden.gba";
    ASSERT_EQ(library::add_remote_games(emulator, games, &roms, false), 2);
    library::Title &tiger = roms[roms[0].name == "Paper Tiger" ? 0 : 1];
    const library::Title &moon = roms[roms[0].name == "Paper Tiger" ? 1 : 0];
    const auto app = [&](const library::Title &game)
    {
        const library::EmulatorApp *usual = library::usual_app(emulator, game);
        return usual == nullptr ? std::string("none") : usual->key;
    };
    // Nothing plays it: RetroArch says so.
    EXPECT_EQ(app(tiger), "retroarch");
    library::EmulatorApp sx2;
    sx2.key = "ps5sx2";
    sx2.name = "PS5SX2";
    sx2.title_id = "PPSA90131";
    sx2.root = "/data/homebrew/PPSA90131";
    emulator.apps.push_back(sx2);
    EXPECT_EQ(app(tiger), "ps5sx2");
    const library::Player player = library::usual_player(emulator, tiger, "");
    EXPECT_EQ(player.key, "ps5sx2");
    EXPECT_EQ(player.label, "PS5SX2");
    EXPECT_EQ(player.rom, games[0].path);
    ASSERT_NE(player.app, nullptr);
    EXPECT_EQ(player.app->title_id, "PPSA90131");

    // RetroArch where it has a core for the system, with the core it is told.
    EXPECT_EQ(app(moon), "retroarch");
    const library::Player usual = library::usual_player(emulator, moon, "mgba_libretro.so");
    EXPECT_EQ(usual.key, "retroarch:mgba_libretro.so");
    EXPECT_EQ(usual.core, "mgba_libretro.so");
    EXPECT_EQ(usual.rom, games[1].path);
    for (library::System &system : emulator.systems)
    {
        if (system.name == tiger.system)
            system.cores = {"tiger_libretro.so"};
    }
    EXPECT_EQ(app(tiger), "retroarch");

    // Without RetroArch it is still a game that PS5SX2 plays.
    tiger.launcher.clear();
    emulator.apps.erase(emulator.apps.begin());
    EXPECT_EQ(app(tiger), "ps5sx2");
    EXPECT_EQ(library::usual_player(emulator, tiger, "").rom, games[0].path);
    EXPECT_EQ(app(moon), "none");
    EXPECT_EQ(library::usual_player(emulator, moon, "").app, nullptr);
    // One that PS5SX2 found itself is started as it was found.
    tiger.launcher = "PPSA90131";
    tiger.rom = "/app0/games/Paper Tiger.iso";
    EXPECT_EQ(app(tiger), "ps5sx2");
    EXPECT_EQ(library::usual_player(emulator, tiger, "").rom, tiger.rom);
}

TEST(Emulators, ReadsCoreInfo)
{
    library::Core core;
    ASSERT_TRUE(
        library::read_core_info("display_name = \"Nintendo - Game Boy Advance (mGBA)\"\n"
                                "supported_extensions = \"gb|GBC|gba\"\n"
                                "corename = \"mGBA\"\n"
                                "database = \"Nintendo - Game Boy|Nintendo - Game Boy Advance\"\n",
                                "mgba_libretro.so", &core));
    EXPECT_EQ(core.name, "mGBA");
    EXPECT_EQ(core.file, "mgba_libretro.so");
    ASSERT_EQ(core.databases.size(), 2u);
    EXPECT_EQ(core.databases[1], "Nintendo - Game Boy Advance");
    EXPECT_EQ(core.extensions, (std::vector<std::string>{"gb", "gbc", "gba"}));
    EXPECT_FALSE(library::read_core_info("corename = \"Nothing\"\n", "x.so", &core));
}

TEST(Emulators, FindsBoxArtWhereRetroArchAndEsDeKeepIt)
{
    const library::Title title = retroarch();
    std::vector<library::Title> roms;
    library::scan_retroarch(title, &roms);
    ASSERT_EQ(roms.size(), 3u);
    const auto icon_of = [&](const std::string &name)
    {
        for (const library::Title &rom : roms)
        {
            if (rom.name == name)
                return rom.icon;
        }
        return std::string("missing");
    };
    // No ORION art folder: RetroArch's thumbnails, its PS5 library folder,
    // then ES-DE's covers.
    EXPECT_EQ(library::attach_rom_art(roms, title.path, ""), 3);
    EXPECT_EQ(icon_of("Starfall Racer"),
              title.path +
                  "/thumbnails/Nintendo - Game Boy Advance/Named_Boxarts/Starfall Racer (USA).png");
    EXPECT_EQ(icon_of("Moon Garden"),
              title.path + "/es-de/ES-DE/downloaded_media/nds/covers/Moon Garden (Japan).png");
    EXPECT_EQ(icon_of("Comet Post"),
              title.path +
                  "/library/Nintendo - Game Boy Advance/Comet Post (Europe) (En,Fr,De) [!].png");

    // ES-DE's other folder for the same machine, and a JPEG, as one of its
    // sources sends them.
    library::Title engine;
    engine.system = "Sega - Mega Drive - Genesis";
    engine.rom = "/app0/content/md/Iron Valley (Europe).md";
    const std::vector<std::string> covers = library::esde_media(title.path, engine, "covers");
    EXPECT_EQ(covers.front(), title.path + "/es-de/ES-DE/downloaded_media/genesis/covers/"
                                           "Iron Valley (Europe).png");
    const std::filesystem::path scraped =
        title.path + "/es-de/ES-DE/downloaded_media/megadrive/covers/Iron Valley (Europe).jpg";
    EXPECT_NE(std::find(covers.begin(), covers.end(), scraped.string()), covers.end());
    std::filesystem::create_directories(scraped.parent_path());
    std::filesystem::copy_file(
        title.path +
            "/thumbnails/Nintendo - Game Boy Advance/Named_Boxarts/Starfall Racer (USA).png",
        scraped, std::filesystem::copy_options::overwrite_existing);
    std::vector<library::Title> engines = {engine};
    EXPECT_EQ(library::attach_rom_art(engines, title.path, ""), 1);
    EXPECT_EQ(engines[0].icon, scraped.string());
    engine.system = "Nobody - Lantern";
    EXPECT_TRUE(library::esde_media(title.path, engine, "covers").empty());

    // ORION's own folder comes first, named after the ROM file itself.
    const std::filesystem::path art = std::filesystem::temp_directory_path() / "hui-emulators-art";
    std::filesystem::remove_all(art);
    const std::filesystem::path mine =
        art / "Nintendo - Game Boy Advance" / "Comet Post (Europe) (En,Fr,De) [!].png";
    std::filesystem::create_directories(mine.parent_path());
    std::filesystem::copy_file(
        title.path +
            "/thumbnails/Nintendo - Game Boy Advance/Named_Boxarts/Starfall Racer (USA).png",
        mine);
    for (library::Title &rom : roms)
        rom.icon.clear();
    EXPECT_EQ(library::attach_rom_art(roms, title.path, art.string()), 3);
    EXPECT_EQ(icon_of("Comet Post"), mine.string());
    std::filesystem::remove_all(art);
}

TEST(Emulators, TellsRetroArchsLauncherWhichGame)
{
    // One argument per line, spaces and all: the launcher splits on lines.
    EXPECT_EQ(library::retroarch_args(
                  "mgba_libretro.so",
                  "/app0/content/Nintendo - Game Boy Advance/007 - Nightfire (UE) (M3) [!].gba",
                  "1792457611-42"),
              "# ORION 1792457611-42: this start only\n-L\n"
              "/app0/cores/mgba_libretro.so\n"
              "/app0/content/Nintendo - Game Boy Advance/007 - Nightfire (UE) (M3) [!].gba\n");
    // Continue: a config of its own for this start, before the game.
    EXPECT_EQ(library::retroarch_args("mgba_libretro.so", "/mnt/usb0/gba/a.gba", "1-2",
                                      "/app0/orion-continue.cfg"),
              "# ORION 1-2: this start only\n-L\n/app0/cores/mgba_libretro.so\n"
              "--appendconfig\n/app0/orion-continue.cfg\n/mnt/usb0/gba/a.gba\n");
}

// A network drive's files are games only where a core of their system takes
// them, as in a local folder: notes and pictures beside the games stay out.
TEST(Emulators, ListsOnlyTheFilesACoreTakesFromANetworkDrive)
{
    const library::Title title = retroarch();
    std::vector<library::Title> roms;
    library::Emulator emulator = library::scan_retroarch(title, &roms);
    const std::size_t before = roms.size();
    std::vector<library::RemoteGame> games(3);
    for (library::RemoteGame &game : games)
    {
        game.system_folder = "gba";
        game.filtered = true;
    }
    games[0].name = "Moon Garden";
    games[0].path = "/data/orion/shares/s1/gba/Moon Garden.gba";
    games[1].name = "Read me";
    games[1].path = "/data/orion/shares/s1/gba/Read me.txt";
    games[2].name = "Zipped";
    games[2].path = "/data/orion/shares/s1/gba/Zipped.zip";
    EXPECT_EQ(library::add_remote_games(emulator, games, &roms, false), 2);
    ASSERT_EQ(roms.size(), before + 2);
    for (std::size_t i = before; i < roms.size(); ++i)
        EXPECT_NE(roms[i].name, "Read me");
}

// So where the console has no game of the system yet, and where the system
// shares another's tab: every file there was a game, notes and pictures too.
TEST(Emulators, ADrivesNotesAreNoGamesWhereItsSystemIsNew)
{
    const auto listed =
        [](const char *folder, const std::vector<std::string> &files, bool any_games_here)
    {
        const library::Title title = retroarch();
        std::vector<library::Title> roms;
        library::Emulator emulator = library::scan_retroarch(title, &roms);
        if (!any_games_here)
            emulator.systems.clear();
        roms.clear();
        std::vector<library::RemoteGame> games;
        for (const std::string &file : files)
        {
            library::RemoteGame game;
            game.system_folder = folder;
            game.name = file;
            game.path = std::string("/data/orion/shares/s1/") + folder + "/" + file;
            game.filtered = true;
            games.push_back(game);
        }
        library::add_remote_games(emulator, games, &roms, false);
        std::string names;
        for (const library::Title &rom : roms)
            names += rom.path.substr(rom.path.rfind('/') + 1) + " ";
        return names;
    };
    for (const bool here : {true, false})
    {
        EXPECT_EQ(listed("gba", {"Moon.gba", "Read me.txt", "Moon.zip", "Moon.jpg", "Notes"}, here),
                  "Moon.gba Moon.zip ");
        EXPECT_EQ(listed("gb", {"Fen.gb", "Fen.txt", "Fen.gbc"}, here), "Fen.gb Fen.gbc ");
        // No core plays it yet: which files are games cannot be told.
        EXPECT_EQ(listed("saturn", {"Vale.cue", "Vale.txt"}, here), "Vale.cue Vale.txt ");
    }
}

// They are called what local files would be. Which system one is for says
// whether the number in front is its release's or a year.
TEST(Emulators, ADrivesGamesAreCalledWhatLocalOnesAre)
{
    library::Emulator emulator;
    std::vector<library::Title> roms;
    std::vector<library::RemoteGame> games;
    for (const char *file : {"nds/1987 - Quiet Bay (E).nds", "nes/1987 - Quiet Bay (Japan).nes",
                             "nes/0987 - Comet Post.nes"})
    {
        library::RemoteGame game;
        game.system_folder = std::string(file).substr(0, 3);
        game.path = std::string("/data/orion/shares/s1/") + file;
        game.filtered = true;
        games.push_back(game);
    }
    games.push_back(games.back());
    games.back().path += ".zip"; // a server says itself what its games are called
    games.back().name = "1234 - Its own";
    games.back().filtered = false;
    ASSERT_EQ(library::add_remote_games(emulator, games, &roms, false), 4);
    std::vector<std::string> names;
    for (const library::Title &rom : roms)
        names.push_back(rom.name);
    std::sort(names.begin(), names.end());
    EXPECT_EQ(names, (std::vector<std::string>{"1234 - Its own", "1987 - Quiet Bay", "Comet Post",
                                               "Quiet Bay"}));
}

// A game just downloaded joins a library already scanned as the console's
// own; one listed already (a RomM game in its list) is not added twice.
TEST(Emulators, AddsDownloadedGamesWithoutAScan)
{
    library::Library lib;
    lib.titles.push_back(retroarch());
    std::vector<library::Title> roms;
    lib.emulator = library::scan_retroarch(lib.titles.front(), &roms);
    for (library::Title &rom : roms)
        lib.titles.push_back(rom);
    const std::size_t before = lib.titles.size();
    const int games_before = lib.emulator.app("retroarch")->games;
    std::vector<library::RemoteGame> games(2);
    games[0].system_folder = "gba";
    games[0].name = "Moon Garden";
    games[0].path = "/data/orion/romm/games/gba/Moon Garden (USA).gba";
    games[1].system_folder = "gba";
    games[1].name = "Listed";
    games[1].path = roms.front().rom; // the library has it
    EXPECT_EQ(library::add_downloaded_games(lib, games, ""), 1);
    ASSERT_EQ(lib.titles.size(), before + 1);
    const library::Title &moon = lib.titles.back();
    EXPECT_EQ(moon.system, "Nintendo - Game Boy Advance");
    EXPECT_EQ(moon.name, "Moon Garden");
    EXPECT_TRUE(moon.remote.empty()); // the console's own now
    EXPECT_EQ(lib.emulator.app("retroarch")->games, games_before + 1);
    EXPECT_EQ(library::add_downloaded_games(lib, games, ""), 0); // listed now
    // By its file: its ID may be the one it had by an earlier path.
    lib.titles.back().id = "rom-as-it-was";
    EXPECT_EQ(library::add_downloaded_games(lib, games, ""), 0);

    // One that is a folder on the server joins with all of its files.
    const std::filesystem::path root = std::filesystem::temp_directory_path() / "orion-downloaded";
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root / "gba/Vale");
    library::GameSet set;
    set.starts = {"Vale/Vale.gba"};
    std::ofstream(root / "gba/Vale.m3u") << library::set_text(set);
    std::ofstream(root / "gba/Vale/Vale.gba") << "a game";
    games.resize(1);
    games[0].name = "Vale";
    games[0].path = (root / "gba/Vale.m3u").string();
    EXPECT_EQ(library::add_downloaded_games(lib, games, ""), 1);
    ASSERT_NE(lib.titles.back().set, nullptr);
    EXPECT_EQ(lib.titles.back().set->starts, set.starts);
    std::filesystem::remove_all(root);

    // Two that would have one name say at once what tells them apart.
    games.resize(2, games[0]);
    for (const int disc : {1, 2})
    {
        library::RemoteGame &game = games[static_cast<std::size_t>(disc) - 1];
        game.name = "Reed";
        game.path = "/data/orion/shares/s1/gba/Reed (Disc " + std::to_string(disc) + ").gba";
    }
    EXPECT_EQ(library::add_downloaded_games(lib, games, ""), 2);
    std::vector<std::string> names = {lib.titles[lib.titles.size() - 2].name,
                                      lib.titles.back().name};
    std::sort(names.begin(), names.end());
    EXPECT_EQ(names, (std::vector<std::string>{"Reed (Disc 1)", "Reed (Disc 2)"}));
}

// Games kept on a server join their systems' tabs before they are on the
// console, play in RetroArch, and a file listed already is not listed twice.
TEST(Emulators, ListsServerGamesOnTheirSystems)
{
    const library::Title title = retroarch();
    std::vector<library::Title> roms;
    library::Emulator emulator = library::scan_retroarch(title, &roms);
    const std::size_t before = roms.size();
    std::vector<library::RemoteGame> games(3);
    games[0].system_folder = "gba";
    games[0].name = "Moon Garden";
    games[0].path = "/data/orion/romm/games/gba/Moon Garden (USA).gba";
    games[0].remote = "http://nas:3000/api/roms/10/content/Moon%20Garden%20%28USA%29.gba";
    games[0].icon = "/data/orion/romm/covers/10.png";
    games[0].cover = "http://nas:3000/assets/romm/resources/10.png";
    games[1].system_folder = "not-a-system";
    games[1].name = "Nowhere";
    games[1].path = "/data/orion/romm/games/x/y.bin";
    games[2] = games[0]; // the same file again
    EXPECT_EQ(library::add_remote_games(emulator, games, &roms, false), 1);
    ASSERT_EQ(roms.size(), before + 1);
    const library::Title &moon = roms.back();
    EXPECT_EQ(moon.system, "Nintendo - Game Boy Advance");
    EXPECT_EQ(moon.name, "Moon Garden");
    EXPECT_EQ(moon.rom, games[0].path);
    EXPECT_EQ(moon.remote, games[0].remote);
    // No picture yet: an emulator's art is looked for first (attach_rom_art),
    // the server's cover is for the downloader when there is none.
    EXPECT_EQ(moon.icon, "");
    EXPECT_EQ(moon.remote_cover, games[0].cover);
    EXPECT_EQ(moon.launcher, title.id);
    EXPECT_TRUE(moon.is_rom());
    const std::vector<library::Player> players = library::players_for(emulator, moon);
    ASSERT_FALSE(players.empty());
    EXPECT_EQ(players[0].rom, games[0].path); // RetroArch reads it where it lands

    // Only the ones the console lacks: a game it has by the same file, or by
    // the same name on the same system, is left out.
    roms.resize(before);
    library::Emulator again = library::scan_retroarch(title, &roms);
    ASSERT_EQ(roms.size(), before);
    const library::Title &mine = roms.front(); // one of RetroArch's own games
    std::vector<library::RemoteGame> server(3);
    const std::string folder = mine.system == "Nintendo - Nintendo DS" ? "nds" : "gba";
    server[0].system_folder = folder; // the same file
    server[0].name = "Another Name";
    server[0].path =
        "/data/orion/romm/games/" + folder + "/" + mine.path.substr(mine.path.rfind('/') + 1);
    server[1].system_folder = folder; // the same name
    server[1].name = mine.name;
    server[1].path = "/data/orion/romm/games/" + folder + "/Other File.bin";
    server[2].system_folder = folder; // one it lacks
    server[2].name = "Brand New";
    server[2].path = "/data/orion/romm/games/" + folder + "/Brand New.bin";
    EXPECT_EQ(library::add_remote_games(again, server, &roms, true), 1);
    EXPECT_EQ(roms.back().name, "Brand New");
    EXPECT_EQ(library::add_remote_games(again, server, &roms, false), 2); // all: the other two

    // A file of the same name is the same game on any system: a playlist that
    // mixes systems may have put the console's copy under another one.
    std::vector<library::Title> mixed(1);
    mixed[0].system = "Nintendo - Game Boy Advance";
    mixed[0].path = "/mnt/usb0/psp/101-in-1 Megamix [NPEH00068] [PSP].zip";
    mixed[0].name = "101-in-1 Megamix [NPEH00068] [PSP]";
    const library::OwnedGames owned(mixed);
    EXPECT_TRUE(owned.has("Sony - PlayStation Portable",
                          "/data/orion/romm/games/psp/101-in-1 Megamix [NPEH00068] [PSP].zip",
                          "101 in 1 Megamix"));
    EXPECT_FALSE(owned.has("Sony - PlayStation Portable",
                           "/data/orion/romm/games/psp/101-in-1 Megamix [NPUH10088] [PSP].zip",
                           "101 in 1 Megamix"));
    // One that is a folder on the server: the console may have the folder, or
    // an archive of it, or the list ORION makes of its files.
    mixed[0].name = "Something Else";
    for (const auto &[here, there, has] :
         {std::tuple("Vale", "Vale.m3u", true), std::tuple("Vale", "Vale.zip", true),
          std::tuple("Vale.m3u", "Vale.m3u", true), std::tuple("Vale", "Vale.gba", false)})
    {
        mixed[0].path = std::string("/mnt/usb0/gba/") + here;
        EXPECT_EQ(library::OwnedGames(mixed).has("Nintendo - Game Boy Advance",
                                                 std::string("/elsewhere/") + there, "Vale"),
                  has)
            << here << " and " << there;
    }
    mixed[0].name = "101-in-1 Megamix [NPEH00068] [PSP]";
    // One that was deleted and is listed until the next scan is not owned.
    mixed[0].id = "rom-1";
    for (const char *deleted : {"rom-1", "rom-2"})
        EXPECT_EQ(library::OwnedGames(mixed, {deleted})
                      .has("Nintendo - Game Boy Advance", "/elsewhere.zip", mixed[0].name),
                  deleted != mixed[0].id);

    // Names in another script are names too: every one written in Japanese was
    // the same game as every other. One of signs alone tells nothing.
    std::vector<library::Title> gardens(2);
    gardens[0].system = gardens[1].system = "Nintendo - Game Boy Advance";
    gardens[0].path = "/mnt/usb0/gba/a.gba";
    gardens[0].name = "星の庭";
    gardens[1].path = "/mnt/usb0/gba/b.gba";
    gardens[1].name = "!!!";
    const library::OwnedGames stars(gardens);
    EXPECT_TRUE(stars.has("Nintendo - Game Boy Advance", "/elsewhere.zip", "星の庭 (Japan)"));
    EXPECT_FALSE(stars.has("Nintendo - Game Boy Advance", "/elsewhere.zip", "月の庭"));
    EXPECT_FALSE(stars.has("Nintendo - Game Boy Advance", "/elsewhere.zip", "???"));

    // A server's copy never hides the console's own (one version per game).
    std::vector<library::Title> versions(2);
    for (library::Title &rom : versions)
    {
        rom.system = "Nintendo - Game Boy Advance";
        rom.name = "Moon Garden";
        rom.launcher = title.id;
    }
    versions[0].path = "/mnt/usb0/gba/Moon Garden (Europe) (Rev 1).gba"; // the console's
    versions[1].path = "/data/orion/romm/games/gba/Moon Garden (USA) [!].gba";
    versions[1].remote = "http://nas:3000/api/roms/1/content/x.gba";
    EXPECT_EQ(library::keep_best_versions(versions, title.id), 1);
    ASSERT_EQ(versions.size(), 1u);
    EXPECT_TRUE(versions[0].remote.empty());
}

// One drive mounted at another slot from one start to the next: a
// playlist made at each lists its games once per slot. One copy, the one
// whose folder is there now; and the folder RetroArch scanned is one of its own.
TEST(Emulators, ListsAGameOnceAcrossDriveSlots)
{
    const library::Title title = retroarch();
    std::vector<library::Title> roms;
    library::Emulator emulator = library::scan_retroarch(title, &roms);
    const std::size_t before = roms.size();
    for (const char *slot : {"usb7", "usb6"})
        library::read_retroarch_playlist(
            emulator,
            std::string(R"({"scan_content_dir": "/mnt/)") + slot +
                R"(", "items": [{"path": "/mnt/)" + slot +
                R"(/gba/Lunar Lift (USA).gba", "label": "Lunar Lift", "core_path": "DETECT"}]})",
            std::string(slot) + ".lpl", &roms);
    EXPECT_EQ(roms.size(), before + 1); // one copy
    const library::EmulatorApp *retroarch = emulator.app("retroarch");
    ASSERT_NE(retroarch, nullptr);
    for (const char *folder : {"/mnt/usb7", "/mnt/usb6"})
        EXPECT_NE(std::find(retroarch->folders.begin(), retroarch->folders.end(), folder),
                  retroarch->folders.end())
            << folder;
}

// The games in one archive are one file on the drive, and ORION took them for
// one game listed at several slots: only the first was listed.
TEST(Emulators, ListsEveryGameOfAnArchiveOnADrive)
{
    std::vector<library::Title> roms;
    library::Emulator emulator = library::scan_retroarch(retroarch(), &roms);
    // How many games a playlist of these paths adds.
    const auto adds = [&](const std::vector<std::string> &paths)
    { return library::read_retroarch_playlist(emulator, playlist_of(paths), "gba.lpl", &roms); };
    const std::string set = "/gba/Set.zip";
    EXPECT_EQ(adds({"/mnt/usb7" + set + "#Moss.gba", "/mnt/usb7" + set + "#Kiln.gba",
                    "/mnt/usb7" + set + "#Reef.gba"}),
              3);
    ASSERT_GE(roms.size(), 3u);
    const library::Title &kiln = roms[roms.size() - 3];
    EXPECT_EQ(kiln.name, "Kiln.gba"); // as the playlist labels it
    EXPECT_EQ(kiln.rom, "/mnt/usb7/gba/Set.zip#Kiln.gba");
    EXPECT_EQ(kiln.path, "/mnt/usb7/gba/Set.zip");
    // The drive at another slot: the same three, and one RetroArch found since.
    EXPECT_EQ(adds({"/mnt/usb6" + set + "#Moss.gba", "/mnt/usb6" + set + "#Kiln.gba",
                    "/mnt/usb6" + set + "#Reef.gba"}),
              0);
    EXPECT_EQ(adds({"/mnt/usb6" + set + "#Dune.gba"}), 1);
    // One playlist made at both slots.
    EXPECT_EQ(adds({"/mnt/usb7/gba/Fen.zip#Fen.gba", "/mnt/usb7/gba/Fen.zip#Bog.gba",
                    "/mnt/usb6/gba/Fen.zip#Fen.gba", "/mnt/usb6/gba/Fen.zip#Bog.gba"}),
              2);
    // The archive as a whole is no game besides the ones in it.
    EXPECT_EQ(adds({"/mnt/usb6" + set}), 0);
    // Listed whole first, an archive is the one game in it...
    EXPECT_EQ(adds({"/mnt/usb7/gba/Lamp.zip"}), 1);
    EXPECT_EQ(adds({"/mnt/usb7/gba/Lamp.zip#Lamp.gba"}), 0);
    EXPECT_EQ(adds({"/mnt/usb7/gba/Lamp.zip#Lamp.gba", "/mnt/usb7/gba/Lamp.zip#Lamp.gba"}), 0);
    // ...unless the playlist knows more of them.
    EXPECT_EQ(adds({"/mnt/usb7/gba/Pair.zip"}), 1);
    EXPECT_EQ(adds({"/mnt/usb7/gba/Pair.zip#Ash.gba", "/mnt/usb7/gba/Pair.zip#Elm.gba"}), 2);
}

// A drive is at another slot than when a playlist was made: what is listed of
// a file is where that file is now, whichever way round the playlists come.
TEST(Emulators, FollowsADriveToTheSlotItIsAt)
{
    const std::filesystem::path mnt = std::filesystem::temp_directory_path() / "orion-drive-slots";
    std::filesystem::remove_all(mnt);
    for (const char *file :
         {"usb1/gba/Dune.gba", "usb1/gba/Lamp.zip", "usb1/gba/Set.zip", "usb3/gba/Dune.gba"})
    {
        std::filesystem::create_directories((mnt / file).parent_path());
        std::ofstream(mnt / file) << "a game";
    }
    // What two playlists list between them, as "usb1/gba/Dune.gba".
    using Paths = std::vector<std::string>;
    const auto listed = [&mnt](const Paths &first, const Paths &second)
    {
        library::Emulator emulator;
        emulator.apps.emplace_back().key = "retroarch";
        std::vector<library::Title> roms;
        const std::string root = mnt.string() + "/";
        for (Paths paths : {first, second})
        {
            for (std::string &path : paths)
                path.insert(0, root);
            library::read_retroarch_playlist(emulator, playlist_of(paths), "gba.lpl", &roms,
                                             mnt.string());
        }
        Paths games;
        for (const library::Title &rom : roms)
        {
            EXPECT_EQ(rom.path, rom.rom.substr(0, rom.rom.find('#')));
            games.push_back(rom.rom.substr(root.size()));
        }
        std::sort(games.begin(), games.end());
        return games;
    };
    EXPECT_EQ(listed({"usb0/gba/Dune.gba"}, {"usb1/gba/Dune.gba"}), Paths{"usb1/gba/Dune.gba"});
    EXPECT_EQ(listed({"usb1/gba/Dune.gba"}, {"ext0/gba/Dune.gba"}), Paths{"usb1/gba/Dune.gba"});
    // One playlist made at both, after another's games.
    EXPECT_EQ(listed({"usb1/gba/Lamp.zip"}, {"usb0/gba/Dune.gba", "usb1/gba/Dune.gba"}),
              (Paths{"usb1/gba/Dune.gba", "usb1/gba/Lamp.zip"}));
    // At both, on two drives with the same folders: where it was listed first.
    EXPECT_EQ(listed({"usb1/gba/Dune.gba"}, {"usb3/gba/Dune.gba"}), Paths{"usb1/gba/Dune.gba"});
    // At neither: the same.
    EXPECT_EQ(listed({"usb2/gba/Moss.gba"}, {"usb0/gba/Moss.gba"}), Paths{"usb2/gba/Moss.gba"});
    // Every game of an archive, also when only one of them, or the archive as
    // a whole, was listed from the new slot.
    const Paths old = {"usb0/gba/Set.zip#Kiln.gba", "usb0/gba/Set.zip#Reef.gba"};
    const Paths now = {"usb1/gba/Set.zip#Kiln.gba", "usb1/gba/Set.zip#Reef.gba"};
    EXPECT_EQ(listed(old, now), now);
    EXPECT_EQ(listed(now, old), now);
    EXPECT_EQ(listed(old, {"usb1/gba/Set.zip"}), now);
    EXPECT_EQ(listed(old, {now[1]}), now);
    EXPECT_EQ(listed({old[0]}, {now[1]}), now);
    // The archive's own entry too, with the games in it or as the only one.
    EXPECT_EQ(listed({"usb0/gba/Set.zip"}, now), (Paths{"usb1/gba/Set.zip", now[0], now[1]}));
    EXPECT_EQ(listed({"usb0/gba/Lamp.zip"}, {"usb1/gba/Lamp.zip#Lamp.gba"}),
              Paths{"usb1/gba/Lamp.zip"});
    std::filesystem::remove_all(mnt);
}

// A game that was listed while its drive was at another slot starts from
// where its file is now, and is the same title: the player's star for it is
// kept by the title's ID.
TEST(Emulators, StartsGamesFromTheSlotTheirDriveIsAtNow)
{
    const std::filesystem::path mnt = std::filesystem::temp_directory_path() / "orion-drive-moved";
    std::filesystem::remove_all(mnt);
    for (const char *file : {"usb1/gba/Dune.gba", "usb1/gba/Set.zip", "usb3/gba/Dune.gba",
                             "usb3/gba/Reef.gba", "ext0/ds/Fen.nds"})
    {
        std::filesystem::create_directories((mnt / file).parent_path());
        std::ofstream(mnt / file) << "a game";
    }
    using Paths = std::vector<std::string>;
    // What the games of these paths are afterwards: each title that is left,
    // known by the path it had, and where it starts from if that is another.
    const auto follow = [&mnt](const Paths &paths)
    {
        const std::string root = mnt.string() + "/";
        std::vector<library::Title> roms;
        for (const std::string &path : paths)
        {
            library::Title &rom = roms.emplace_back();
            rom.id = path;
            rom.rom = root + path;
            rom.path = rom.rom.substr(0, rom.rom.find('#'));
        }
        const int left = library::follow_drives(roms, mnt.string());
        EXPECT_EQ(roms.size() + static_cast<std::size_t>(left), paths.size());
        Paths games;
        for (const library::Title &rom : roms)
        {
            EXPECT_EQ(rom.path, rom.rom.substr(0, rom.rom.find('#')));
            const std::string now = rom.rom.substr(root.size());
            games.push_back(rom.id + (now == rom.id ? "" : " now " + now));
        }
        return games;
    };
    // At the first slot that has it, and in the order they were in.
    EXPECT_EQ(
        follow({"usb0/gba/Reef.gba", "ext1/gba/Dune.gba", "usb0/ds/Fen.nds"}),
        (Paths{"usb0/gba/Reef.gba now usb3/gba/Reef.gba", "ext1/gba/Dune.gba now usb1/gba/Dune.gba",
               "usb0/ds/Fen.nds now ext0/ds/Fen.nds"}));
    // The games of an archive go with it, and stay the games they are.
    EXPECT_EQ(
        follow({"usb0/gba/Set.zip#Kiln.gba", "usb0/gba/Set.zip", "usb0/gba/Set.zip#Moss.gba"}),
        (Paths{"usb0/gba/Set.zip#Kiln.gba now usb1/gba/Set.zip#Kiln.gba",
               "usb0/gba/Set.zip now usb1/gba/Set.zip",
               "usb0/gba/Set.zip#Moss.gba now usb1/gba/Set.zip#Moss.gba"}));
    // One that is where it was listed stays there, whatever else is plugged
    // in; one at no slot waits for its drive, also when another drive has a
    // folder of that name. So does one that is not on a drive.
    const Paths same = {"usb3/gba/Dune.gba", "usb1/gba/Dune.gba", "usb0/gba/Moss.gba",
                        "usb0/snes/Lamp.sfc", "disc/gba/Dune.gba"};
    EXPECT_EQ(follow(same), same);
    // Listed from there too, by a scan of the folder it is in: one title, the
    // one that was right already, wherever in the list it is.
    EXPECT_EQ(follow({"usb0/gba/Dune.gba", "usb1/gba/Dune.gba"}), Paths{"usb1/gba/Dune.gba"});
    EXPECT_EQ(follow({"usb1/gba/Dune.gba", "usb0/gba/Dune.gba"}), Paths{"usb1/gba/Dune.gba"});
    // Listed from two slots it is no longer at: one title too.
    EXPECT_EQ(follow({"usb0/gba/Reef.gba", "usb2/gba/Reef.gba"}),
              Paths{"usb0/gba/Reef.gba now usb3/gba/Reef.gba"});
    std::filesystem::remove_all(mnt);
}

// RetroArch lists its games from the slot the drive was at when it found them.
// A whole search, wherever the drive is by now: its games start, each is there
// once, and the tabs count what there is.
TEST(Emulators, ASearchFollowsADriveThatWasMoved)
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "orion-search-moved";
    fs::remove_all(root);
    fs::create_directories(root);
    fs::copy(fs::path(HUI_SOURCE_DIR) / "tests/fixtures/retroarch/homebrew", root / "homebrew",
             fs::copy_options::recursive);
    library::ScanOptions options;
    options.roots = {(root / "homebrew").string()};
    const std::vector<library::Title> titles = library::scan(options);
    ASSERT_EQ(titles.size(), 1u);
    fs::remove_all(fs::path(titles[0].path) / "content");
    fs::remove_all(fs::path(titles[0].path) / "playlists");
    fs::create_directories(fs::path(titles[0].path) / "playlists");
    const fs::path mnt = root / "mnt";
    const auto listed_at = [&](const std::string &slot)
    {
        const std::string gba = (mnt / slot / "roms/gba").string();
        std::ofstream(fs::path(titles[0].path) / "playlists/gba.lpl") << playlist_of(
            {gba + "/Dune.gba", gba + "/Set.zip#Kiln.gba", gba + "/Set.zip#Moss.gba"});
    };
    const auto plug_in = [&](const std::string &slot)
    {
        fs::remove_all(mnt);
        fs::create_directories(mnt / slot / "roms/gba");
        for (const char *file : {"Dune.gba", "Set.zip"})
            std::ofstream(mnt / slot / "roms/gba" / file) << "a game";
    };
    // The games a search finds with the player's folder at this slot (none:
    // RetroArch's list alone), and that the counts say so.
    const auto search = [&](const std::string &folder, bool every_version = false)
    {
        std::vector<library::GameFolder> folders;
        if (!folder.empty())
            folders.push_back({(mnt / folder / "roms").string(), "", ""});
        const library::EmulatorGames found = library::find_emulator_games(
            titles, folders, "", every_version, {}, {}, true, mnt.string());
        std::vector<std::string> games;
        for (const library::Title &rom : found.roms)
        {
            const std::string file = rom.rom.substr(0, library::archive_end(rom.rom));
            games.push_back(rom.rom.substr(mnt.string().size() + 1) +
                            (fs::exists(file) ? "" : " (not there)"));
        }
        std::sort(games.begin(), games.end());
        EXPECT_EQ(found.emulator.apps.at(0).games, static_cast<int>(games.size()));
        EXPECT_EQ(found.emulator.systems.at(0).games, static_cast<int>(games.size()));
        return games;
    };
    const auto at = [](const std::string &slot, const std::vector<std::string> &files)
    {
        std::vector<std::string> games;
        for (const std::string &file : files)
            games.push_back(slot + "/roms/gba/" + file);
        return games;
    };
    const std::vector<std::string> played = {"Dune.gba", "Set.zip#Kiln.gba", "Set.zip#Moss.gba"};
    // The folder's scan lists the archive besides, as it does in every folder.
    const std::vector<std::string> scanned = {"Dune.gba", "Set.zip", "Set.zip#Kiln.gba",
                                              "Set.zip#Moss.gba"};
    for (const auto &[listed, plugged] : {std::pair<std::string, std::string>{"usb0", "usb1"},
                                          {"usb1", "usb0"},
                                          {"usb0", "ext0"},
                                          {"usb1", "usb1"}})
    {
        SCOPED_TRACE(listed + " to " + plugged);
        listed_at(listed);
        plug_in(plugged);
        EXPECT_EQ(search(""), at(plugged, played));
        EXPECT_EQ(search(plugged), at(plugged, scanned));
        EXPECT_EQ(search(plugged, true), at(plugged, scanned)); // every version shows
    }
    // Not plugged in: they stay listed, for when it is.
    listed_at("usb0");
    fs::remove_all(mnt);
    std::vector<std::string> away = at("usb0", played);
    for (std::string &game : away)
        game += " (not there)";
    EXPECT_EQ(search(""), away);
    fs::remove_all(root);
}

// RetroArch's path to a game inside an archive is the archive's, a '#', and
// the file in it. Any other '#' is part of a name.
TEST(Emulators, TellsWhereAnArchiveEndsInAPath)
{
    const auto file = [](std::string_view path)
    { return std::string(path.substr(0, library::archive_end(path))); };
    EXPECT_EQ(file("/mnt/usb0/gba/Moss.zip#Moss.gba"), "/mnt/usb0/gba/Moss.zip");
    EXPECT_EQ(file("/mnt/usb0/psx/MOSS.7Z#discs/Moss.cue"), "/mnt/usb0/psx/MOSS.7Z");
    // Names with a '#' of their own: a folder's, the archive's, the file's.
    EXPECT_EQ(file("/gba/#/Set #1.zip#Moss #3.gba"), "/gba/#/Set #1.zip");
    for (const std::string archive : {"a.zip", "a.7z", "a.apk", "a.rar", "a.zst", "a.bz2"})
        EXPECT_EQ(file(archive + "#b"), archive);
    for (const std::string whole :
         {"/gba/Paper Kite #2.gba", "/gba/#/10 Lanterns.gba", "/gba/Set #1.zip", "/gba/Moss.gba#2",
          "/gba/Unzip#2.gba", "/gba/Moss.zip2#a", ".zip#a", ".7z#a", "#", ""})
    {
        EXPECT_EQ(file(whole), whole);
        EXPECT_EQ(library::archive_member(whole), "");
    }
    EXPECT_EQ(library::archive_member("/gba/Set #1.zip#Moss #3.gba"), "#Moss #3.gba");
}

// Games in one archive go together when one is deleted; a game listed twice
// is one game, and another file's games are no matter of it.
TEST(Emulators, TellsWhichGamesAreInOneArchive)
{
    const auto game = [](const std::string &path, const std::string &rom)
    {
        library::Title title;
        title.system = "Nintendo - Game Boy Advance";
        title.path = path;
        title.rom = rom;
        return title;
    };
    const std::string set = "/data/homebrew/PPSA90120/content/gba/Set.zip";
    const library::Title moss = game(set, "/app0/content/gba/Set.zip#Moss.gba");
    const library::Title kiln = game(set, set + "#Kiln.gba");
    EXPECT_TRUE(library::is_archive_mate(kiln, moss));
    EXPECT_TRUE(library::is_archive_mate(moss, kiln));
    // The archive as a whole has both in it, and is no game in it.
    const library::Title whole = game(set, set);
    EXPECT_TRUE(library::is_archive_mate(moss, whole));
    EXPECT_FALSE(library::is_archive_mate(whole, moss));
    // The same game listed twice, in an archive and as a file of its own.
    EXPECT_FALSE(library::is_archive_mate(game(set, set + "#Moss.gba"), moss));
    EXPECT_FALSE(library::is_archive_mate(game("/data/a.gba", "/data/a.gba"),
                                          game("/data/a.gba", "/app0/a.gba")));
    // One of the same name on a drive is another archive.
    const std::string copy = "/mnt/usb0/Set.zip";
    EXPECT_FALSE(library::is_archive_mate(game(copy, copy + "#Kiln.gba"), moss));
}

// A game with a '#' in its name was taken for one inside an archive, and not
// listed: there is no file "Paper Kite ". One in a folder with a '#' in its
// name was listed as a folder, and of several on a drive only the first.
TEST(Emulators, ListsGamesWithAHashInTheirNames)
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "hui-hash";
    fs::remove_all(root);
    const std::string here = (root / "gba").string();
    const std::string drive = "/mnt/usb7/roms/gba"; // not plugged in
    struct Game
    {
        std::string path; // as RetroArch writes it
        std::string file; // the one on the drive
        std::string name;
    };
    const std::vector<Game> games = {
        {here + "/Paper Kite #2.gba", here + "/Paper Kite #2.gba", "Paper Kite #2"},
        {here + "/#/10 Lanterns.gba", here + "/#/10 Lanterns.gba", "10 Lanterns"},
        {here + "/Set #1.zip#Moss #3.gba", here + "/Set #1.zip", "Set #1"},
        {drive + "/#/3 Harbors.gba", drive + "/#/3 Harbors.gba", "3 Harbors"},
        {drive + "/#/9 Comets.gba", drive + "/#/9 Comets.gba", "9 Comets"},
    };
    std::string items;
    for (const Game &game : games)
    {
        if (game.file.rfind(here, 0) == 0)
        {
            fs::create_directories(fs::path(game.file).parent_path());
            std::ofstream(game.file) << "a game";
        }
        items += (items.empty() ? "" : ", ") + std::string(R"({"path": ")") + game.path +
                 R"(", "label": "", "db_name": "gba.lpl"})";
    }
    std::vector<library::Title> roms;
    library::Emulator emulator = library::scan_retroarch(retroarch(), &roms);
    EXPECT_EQ(library::read_retroarch_playlist(emulator, "{\"items\": [" + items + "]}", "gba.lpl",
                                               &roms),
              5);
    for (const Game &game : games)
    {
        const auto found = std::find_if(roms.begin(), roms.end(), [&](const library::Title &rom)
                                        { return rom.rom == game.path; });
        ASSERT_NE(found, roms.end()) << game.path;
        EXPECT_EQ(found->path, game.file);
        EXPECT_EQ(found->name, game.name);
        EXPECT_EQ(found->system, "Nintendo - Game Boy Advance");
    }
    fs::remove_all(root);
}

// A playlist of several systems ("usb0.lpl", cores left to "DETECT") names
// no system for its games: the game's folder does.
// RetroArch's scan finds a disc in its database and calls it what that says,
// whatever its file is called. Of two such discs one was left out.
TEST(Emulators, APlaylistsLabelSaysWhichDiscAFileIs)
{
    std::vector<library::Title> roms;
    library::Emulator emulator = library::scan_retroarch(retroarch(), &roms);
    roms.clear();
    library::read_retroarch_playlist(emulator, R"json({"items": [
          {"path": "/mnt/usb0/psx/qb-1.bin", "label": "Quiet Bay (USA) (Disc 1)"},
          {"path": "/mnt/usb0/psx/qb-2.bin", "label": "Quiet Bay (USA) (Disc 2)"},
          {"path": "/mnt/usb0/psx/Fen (Disc 2).bin", "label": "Fen (Disc 2)"},
          {"path": "/mnt/usb0/psx/disc.cue", "label": "disc"},
          {"path": "/mnt/usb0/Glass (Europe) (Disc 2)/disc.gdi", "label": "disc"},
          {"path": "/mnt/usb0/Moth Harbour/EBOOT.PBP", "label": "Moth's Harbour"}]})json",
                                     "Sony - PlayStation.lpl", &roms);
    library::keep_best_versions(roms, "PPSA90120");
    library::tell_apart(&roms);
    std::vector<std::string> names;
    for (const library::Title &rom : roms)
        names.push_back(rom.name);
    std::sort(names.begin(), names.end());
    EXPECT_EQ(names, (std::vector<std::string>{"Fen (Disc 2)", "Glass (Disc 2)", "Moth's Harbour",
                                               "Quiet Bay", "Quiet Bay (Disc 2)", "disc"}));
}

TEST(Emulators, TellsAPlaylistGamesSystemByItsFolder)
{
    const library::Title title = retroarch();
    std::vector<library::Title> roms;
    library::Emulator emulator = library::scan_retroarch(title, &roms);
    const std::size_t before = roms.size();
    library::read_retroarch_playlist(
        emulator,
        R"({"items": [{"path": "/mnt/usb0/gba/Lunar Lift (USA).zip", "label": "Lunar Lift",
                       "core_path": "DETECT", "core_name": "DETECT", "db_name": "usb0.lpl"}]})",
        "usb0.lpl", &roms);
    ASSERT_EQ(roms.size(), before + 1);
    EXPECT_EQ(roms.back().system, "Nintendo - Game Boy Advance");
}

TEST(Emulators, ReadsThePlayersOwnRomFolders)
{
    const library::Title title = retroarch();
    std::vector<library::Title> roms;
    library::Emulator emulator = library::scan_retroarch(title, &roms);
    const std::size_t content = roms.size(); // RetroArch's own: two GBA games, one DS game

    // An ES-DE style folder of system folders on a "drive".
    const std::filesystem::path drive = std::filesystem::temp_directory_path() / "hui-rom-drive";
    std::filesystem::remove_all(drive);
    const auto touch = [](const std::filesystem::path &file)
    {
        std::filesystem::create_directories(file.parent_path());
        std::ofstream(file) << "x";
    };
    touch(drive / "roms/gba/Lunar Lift (USA).gba");
    touch(drive / "roms/gba/notes.txt");             // no core takes .txt
    touch(drive / "roms/gba/Zipped Zone (USA).zip"); // RetroArch unpacks it for mGBA
    touch(drive / "roms/nds/Paper Moon (Europe).nds");
    touch(drive / "roms/unknown-system/whatever.bin"); // not a system: ignored
    EXPECT_EQ(library::scan_rom_folder(emulator, (drive / "roms").string(), "", &roms), 3);
    ASSERT_EQ(roms.size(), content + 3);
    const library::Title &lunar = roms[content];
    EXPECT_EQ(lunar.name, "Lunar Lift");
    EXPECT_EQ(lunar.system, "Nintendo - Game Boy Advance");
    // RetroArch reads it where it is: the same path, not one in its own folder.
    EXPECT_EQ(lunar.rom, (drive / "roms/gba/Lunar Lift (USA).gba").string());
    EXPECT_EQ(lunar.launcher, title.id);
    for (const library::System &system : emulator.systems)
    {
        if (system.short_name == "GBA")
            EXPECT_EQ(system.games, 4);
    }
    EXPECT_EQ(roms[content + 1].name, "Zipped Zone");

    // The same folder again adds nothing; a single system's folder by its
    // short name works too, and a system can be named outright.
    EXPECT_EQ(library::scan_rom_folder(emulator, (drive / "roms").string(), "", &roms), 0);
    touch(drive / "more/Starfall 2 (USA).gba");
    EXPECT_EQ(library::scan_rom_folder(emulator, (drive / "more").string(),
                                       "Nintendo - Game Boy Advance", &roms),
              1);
    EXPECT_EQ(library::system_of_folder("GBA", emulator), "Nintendo - Game Boy Advance");
    EXPECT_EQ(library::system_of_folder("nds", emulator), "Nintendo - Nintendo DS");
    EXPECT_EQ(library::system_of_folder("Nintendo - Nintendo DS", emulator),
              "Nintendo - Nintendo DS");
    EXPECT_EQ(library::system_of_folder("photos", emulator), "");
    // The same machine under its other names: ES-DE's for other parts of the
    // world, and RomM's.
    for (const char *folder : {"genesis", "megadrive", "MegaDriveJP", "genesis-slash-megadrive"})
        EXPECT_EQ(library::system_of_folder(folder, emulator), "Sega - Mega Drive - Genesis")
            << folder;
    for (const char *folder : {"snes", "sfc", "snesna", "sfam"})
        EXPECT_EQ(library::system_of_folder(folder, emulator),
                  "Nintendo - Super Nintendo Entertainment System")
            << folder;
    EXPECT_EQ(library::system_of_folder("pcenginecd", emulator),
              "NEC - PC Engine CD - TurboGrafx-CD");
    EXPECT_EQ(library::system_of_folder("tg16", emulator), "NEC - PC Engine - TurboGrafx 16");
    // A part of such a name is none, and nothing is nobody's.
    for (const char *folder : {"mega", "drive", "sfc snesna", " ", ""})
        EXPECT_EQ(library::system_of_folder(folder, emulator), "") << folder;
    // One that only a core knows, by its full name; capitals aside, as above.
    library::Core core;
    core.databases = {"Nobody - Pocket Lantern", "Nobody - Lantern"};
    emulator.cores.push_back(core);
    EXPECT_EQ(library::system_of_folder("nobody - LANTERN", emulator), "Nobody - Lantern");
    EXPECT_EQ(library::system_of_folder("Lantern", emulator), "");
    std::filesystem::remove_all(drive);
}

// A game in a folder of its own is often called as every other one is there:
// its pictures go by the folder's name. Kept as "disc.png", the first one's
// cover was every such game's.
TEST(Emulators, KeepsPicturesByTheFolderWhereTheFileIsCalledLikeAnyOther)
{
    for (const char *file :
         {"disc.gdi", "Disc.cue", "game.iso", "GAME.CHD", "image.cdi", "EBOOT.PBP", "default.xex",
          "default.xbe", "title.tmd", "PS3_GAME/PARAM.SFO", "code/lantern.rpx"})
        EXPECT_EQ(library::art_stem("/mnt/usb0/roms/Moon Garden (USA)/" + std::string(file)),
                  "Moon Garden (USA)")
            << file;
    // Its own name, wherever it is one.
    for (const char *file : {"Moon Garden.iso", "disco.gdi", "game.sfc", "default.zip", "title.bin",
                             "eboot.elf", "moon.rpx"})
        EXPECT_EQ(library::art_stem("/mnt/usb0/roms/Shelf/" + std::string(file)),
                  std::string(file).substr(0, std::string(file).rfind('.')))
            << file;
    // Nothing above it: what there is of a name stays.
    EXPECT_EQ(library::art_stem("disc.gdi"), "disc");
    EXPECT_EQ(library::art_stem("/disc.gdi"), "disc");
    EXPECT_EQ(library::art_stem("Shelf/disc.gdi"), "Shelf");
    EXPECT_EQ(library::art_stem("PARAM.SFO"), "PARAM");
    EXPECT_EQ(library::art_stem(""), "");

    const auto looked_for = [](const char *rom, const char *name)
    {
        library::Title game;
        game.rom = rom;
        game.name = name;
        return library::art_file_name(game);
    };
    EXPECT_EQ(looked_for("/mnt/usb0/roms/snes/Moon Garden (USA).sfc", "Moon Garden"),
              "Moon Garden (USA).sfc");
    // The folder's name says the region too.
    EXPECT_EQ(looked_for("/mnt/usb0/roms/Moon Garden (Japan)/disc.gdi", "Moon Garden"),
              "Moon Garden (Japan).gdi");
    // A folder called something else: by the name the game is shown by, but
    // not by the one every such file has.
    EXPECT_EQ(looked_for("/mnt/usb0/ps3/BLUS90001/PS3_GAME/PARAM.SFO", "Tidal Echo"),
              "Tidal Echo.sfo");
    EXPECT_EQ(looked_for("/mnt/usb0/psp/Tidal Echo/EBOOT.PBP", "EBOOT"), "Tidal Echo.pbp");
    EXPECT_EQ(looked_for("/mnt/usb0/xbox360/Harbor Lights/default.xex", "Harbor Lights"),
              "Harbor Lights.xex");
}

TEST(Emulators, NamesThumbnailsAsRetroArchDoes)
{
    EXPECT_EQ(library::thumbnail_name("Ratchet & Clank: Going Commando (USA)"),
              "Ratchet _ Clank_ Going Commando (USA)");
    EXPECT_EQ(library::thumbnail_name("Plain (Europe)"), "Plain (Europe)");
    EXPECT_EQ(library::esde_system_name("Nintendo - Nintendo DS"), "nds");
    EXPECT_EQ(library::esde_system_name("Atari - Lynx"), "");
}

TEST(Emulators, CleansNamesAndShortensSystems)
{
    EXPECT_EQ(library::rom_display_name("007 - Nightfire (UE) (M3) [!].gba"), "007 - Nightfire");
    EXPECT_EQ(library::rom_display_name("Comet Post (Europe) (En,Fr,De).gba"), "Comet Post");
    EXPECT_EQ(library::rom_display_name("Plain.nds"), "Plain");
    EXPECT_EQ(library::rom_display_name("3055 - Chrono Trigger (U)(XenoPhobia).nds"),
              "Chrono Trigger");
    EXPECT_EQ(library::rom_display_name("1942 (Japan).nes"), "1942"); // a title, not a number
    // Nor is a year in front of one. The handhelds' sets were numbered past
    // those.
    EXPECT_EQ(library::rom_display_name("1987 - Quiet Bay (Japan).sgx"), "1987 - Quiet Bay");
    EXPECT_EQ(library::rom_display_name("1869 - Comet Post.adf", "Commodore - Amiga"),
              "1869 - Comet Post");
    EXPECT_EQ(library::rom_display_name("2010 - Comet Post.a26"), "2010 - Comet Post");
    EXPECT_EQ(library::rom_display_name("1500 - Quiet Bay.sfc"), "1500 - Quiet Bay");
    for (const char *number : {"0987", "1499", "2100"})
        EXPECT_EQ(library::rom_display_name(std::string(number) + " - Quiet Bay.sfc"), "Quiet Bay");
    for (const char *handheld : {"Nintendo - Game Boy Advance", "Nintendo - Nintendo DS",
                                 "Nintendo - Nintendo 3DS", "Sony - PlayStation Portable"})
        EXPECT_EQ(library::rom_display_name("1987 - Quiet Bay (E).zip", handheld), "Quiet Bay");
    EXPECT_EQ(library::rom_display_name("(Only Tags).iso"), "(Only Tags)");
    EXPECT_EQ(library::short_system_name("Nintendo - Game Boy Advance"), "GBA");
    EXPECT_EQ(library::short_system_name("Sony - PlayStation 2"), "PS2");
    EXPECT_EQ(library::short_system_name("Atari - Lynx"), "Lynx");
    EXPECT_EQ(library::short_system_name("ScummVM"), "ScummVM");
    EXPECT_TRUE(library::is_item_id("rom-0123456789ab"));
    EXPECT_FALSE(library::is_item_id("rom-0123456789aB"));
    EXPECT_FALSE(library::is_item_id("rom-123"));
}

// A GameCube or Wii disc header at `at` in a kilobyte of zeros.
std::string disc_head(std::size_t at, const std::string &id, const std::string &title, bool wii)
{
    std::string head(1024, '\0');
    head.replace(at, id.size(), id);
    const std::size_t magic = at + (wii ? 0x18 : 0x1c);
    const char gamecube_magic[] = {'\xC2', '\x33', '\x9F', '\x3D'};
    const char wii_magic[] = {'\x5D', '\x1C', '\x9E', '\xA3'};
    head.replace(magic, 4, wii ? wii_magic : gamecube_magic, 4);
    head.replace(at + 0x20, title.size(), title);
    return head;
}

TEST(Emulators, ReadsNintendoDiscHeaders)
{
    library::Disc disc;
    ASSERT_TRUE(library::read_nintendo_disc(disc_head(0, "GQBE01", "Quiet Bay", false), &disc));
    EXPECT_EQ(disc.id, "GQBE01");
    EXPECT_EQ(disc.title, "Quiet Bay");
    EXPECT_EQ(disc.system, "Nintendo - GameCube");

    // RVZ (and WIA) keep a copy of the header at 0x58.
    std::string rvz = disc_head(0x58, "RLNP01", "Lantern Night", true);
    rvz.replace(0, 4, std::string("RVZ\x01", 4));
    ASSERT_TRUE(library::read_nintendo_disc(rvz, &disc));
    EXPECT_EQ(disc.id, "RLNP01");
    EXPECT_EQ(disc.title, "Lantern Night");
    EXPECT_EQ(disc.system, "Nintendo - Wii");

    // GCZ says which console only; WBFS holds Wii discs.
    std::string gcz(64, '\0');
    gcz.replace(0, 4, std::string("\x01\xC0\x0B\xB1", 4));
    ASSERT_TRUE(library::read_nintendo_disc(gcz, &disc));
    EXPECT_EQ(disc.system, "Nintendo - GameCube");
    EXPECT_TRUE(disc.id.empty());
    gcz[4] = 1;
    ASSERT_TRUE(library::read_nintendo_disc(gcz, &disc));
    EXPECT_EQ(disc.system, "Nintendo - Wii");
    ASSERT_TRUE(library::read_nintendo_disc(std::string("WBFS") + std::string(64, '\0'), &disc));
    EXPECT_EQ(disc.system, "Nintendo - Wii");

    // A PS2 disc (ISO 9660) is none of them.
    EXPECT_FALSE(library::read_nintendo_disc(std::string(1024, '\0'), &disc));
    EXPECT_FALSE(library::read_nintendo_disc("", &disc));
}

TEST(Emulators, PorpoiseTakesItsGameAsItsTilesGiveIt)
{
    EXPECT_EQ(library::porpoise_arguments("PPSA90130", "/data/games/Quiet Bay.rvz", false),
              "PPSA90130\n--rom\n/data/games/Quiet Bay.rvz\n");
    EXPECT_EQ(library::porpoise_arguments("PPSA90130", "/app0/porpoise/games/a.iso", true),
              "PPSA90130\n--rom\n/app0/porpoise/games/a.iso\n--exit-after-game\n");
}

library::Title app_title(const std::string &id, const std::string &name, const std::string &path)
{
    library::Title title;
    title.id = id;
    title.name = name;
    title.path = path;
    title.source = library::Source::folder;
    return title;
}

void write_file(const std::filesystem::path &path, const std::string &bytes)
{
    std::filesystem::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << bytes;
}

void put_big32(std::string &bytes, std::size_t at, std::uint32_t value)
{
    for (int i = 0; i < 4; ++i)
        bytes[at + i] = static_cast<char>((value >> (24 - 8 * i)) & 0xff);
}

void put_little(std::string &bytes, std::size_t at, std::uint32_t value, int size)
{
    for (int i = 0; i < size; ++i)
        bytes[at + i] = static_cast<char>((value >> (8 * i)) & 0xff);
}

// The start of an Xbox 360 executable: its XEX2 header with two optional
// headers, the second the execution info (at 0x40) holding the title ID.
std::string xex(std::uint32_t title_id)
{
    std::string bytes(0x60, '\0');
    bytes.replace(0, 4, "XEX2");
    put_big32(bytes, 20, 2);
    put_big32(bytes, 24, 0x000183ffu);
    put_big32(bytes, 28, 0x1234);
    put_big32(bytes, 32, 0x00040006u);
    put_big32(bytes, 36, 0x40);
    put_big32(bytes, 0x40 + 12, title_id);
    return bytes;
}

// An Xbox disc's game partition (XDVDFS): the volume descriptor in sector
// 32, the root folder in sector 33 (an entry "media" whose right subtree is
// default.xex), the executable in sector 34.
std::string xbox_disc(std::uint32_t title_id)
{
    const std::string head = xex(title_id);
    std::string disc(34 * 2048 + head.size(), '\0');
    disc.replace(32 * 2048, 20, "MICROSOFT*XBOX*MEDIA");
    put_little(disc, 32 * 2048 + 20, 33, 4);
    put_little(disc, 32 * 2048 + 24, 2048, 4);
    const std::size_t folder = 33 * 2048;
    put_little(disc, folder + 2, 8, 2); // right: 8 steps of 4 bytes on
    disc[folder + 12] = 0x10;
    disc[folder + 13] = 5;
    disc.replace(folder + 14, 5, "media");
    put_little(disc, folder + 32 + 4, 34, 4);
    put_little(disc, folder + 32 + 8, static_cast<std::uint32_t>(head.size()), 4);
    disc[folder + 32 + 12] = 0x20;
    disc[folder + 32 + 13] = 11;
    disc.replace(folder + 32 + 14, 11, "DEFAULT.XEX");
    disc.replace(34 * 2048, head.size(), head);
    return disc;
}

TEST(Emulators, FindsPorpoiseAndPs5sx2AndTheirGames)
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "hui-emulators-test";
    fs::remove_all(root);
    const fs::path porpoise = root / "PPSA90130";
    const fs::path ps5sx2 = root / "PPSA90131";
    fs::create_directories(ps5sx2);
    write_file(porpoise / "porpoise/games/Quiet Bay (Europe).iso",
               disc_head(0, "GQBP01", "Quiet Bay (USA)", false));
    std::string rvz = disc_head(0x58, "RLNP01", "Lantern Night", true);
    rvz.replace(0, 4, std::string("RVZ\x01", 4));
    write_file(porpoise / "porpoise/games/wii/lantern.rvz", rvz);
    write_file(porpoise / "porpoise/games/notes.txt", "not a disc");
    write_file(porpoise / "porpoise/games/gba/Starfall.iso", disc_head(0, "GSFE01", "X", false));
    // The player's own folder for PS5SX2, beside a GameCube disc it must not take.
    write_file(root / "drive/PS2/Paper Tiger (USA).iso", std::string(1024, '\0'));
    write_file(root / "drive/PS2/Cube.iso", disc_head(0, "GCBE01", "Cube", false));
    write_file(root / "drive/PS2/Tower.chd", "chd");

    const std::vector<library::Title> titles = {
        app_title("PPSA90130", "Porpoise (DolphinPS5)", porpoise.string()),
        app_title("PPSA90131", "PS5SX2", ps5sx2.string()),
        app_title("PPSA90132", "Starfall Arcade", (root / "other").string()),
    };
    EXPECT_EQ(library::emulator_key(titles[0]), "porpoise");
    EXPECT_EQ(library::emulator_key(titles[1]), "ps5sx2");
    EXPECT_EQ(library::emulator_key(titles[2]), "");

    std::vector<library::Title> roms;
    const library::Emulator emulator =
        library::scan_emulators(titles, {{(root / "drive/PS2").string(), "", "ps5sx2"}}, &roms);
    ASSERT_EQ(emulator.apps.size(), 2u);
    const library::EmulatorApp *dolphin = emulator.app("porpoise");
    const library::EmulatorApp *sx2 = emulator.app("ps5sx2");
    ASSERT_NE(dolphin, nullptr);
    ASSERT_NE(sx2, nullptr);
    EXPECT_TRUE(dolphin->starts_games);
    EXPECT_TRUE(sx2->starts_games);
    EXPECT_EQ(dolphin->games, 2); // the gba folder is another system's
    EXPECT_EQ(sx2->games, 2);     // the GameCube disc is Porpoise's kind
    ASSERT_FALSE(dolphin->folders.empty());
    EXPECT_EQ(dolphin->folders.front(), (porpoise / "porpoise/games").string());

    std::vector<std::string> systems;
    for (const library::System &system : emulator.systems)
        systems.push_back(system.short_name);
    EXPECT_EQ(systems, (std::vector<std::string>{"NGC", "PS2", "Wii"}));

    const library::Title *quiet = nullptr;
    const library::Title *lantern = nullptr;
    const library::Title *paper = nullptr;
    for (const library::Title &rom : roms)
    {
        if (rom.name == "Quiet Bay")
            quiet = &rom;
        if (rom.name == "Lantern Night")
            lantern = &rom;
        if (rom.name == "Paper Tiger")
            paper = &rom;
    }
    ASSERT_NE(quiet, nullptr);
    ASSERT_NE(lantern, nullptr);
    ASSERT_NE(paper, nullptr);
    // Porpoise's own folder is /app0 to it; names come from the discs.
    EXPECT_EQ(quiet->rom, "/app0/porpoise/games/Quiet Bay (Europe).iso");
    EXPECT_EQ(quiet->system, "Nintendo - GameCube");
    EXPECT_EQ(quiet->launcher, "PPSA90130");
    EXPECT_EQ(lantern->system, "Nintendo - Wii");
    EXPECT_EQ(paper->system, "Sony - PlayStation 2");
    EXPECT_EQ(paper->launcher, "PPSA90131");
    EXPECT_EQ(paper->rom, (root / "drive/PS2/Paper Tiger (USA).iso").string());
    EXPECT_EQ(emulator.app_of(*paper), sx2);

    // Scanning again into a library replaces the games, never doubles them.
    library::Library library;
    library.titles = titles;
    EXPECT_EQ(library::add_emulator_games(library, {}, (root / "art").string()), 2);
    EXPECT_EQ(library::add_emulator_games(library, {}, (root / "art").string()), 2);
    EXPECT_EQ(library.titles.size(), titles.size() + 2u);

    // The search and the hand-over apart (a thread of its own runs the
    // first) come to the same. The search leaves the library as it is, and
    // passes over the games the one before it found.
    library::Library apart;
    apart.titles = library.titles;
    library::EmulatorGames found =
        library::find_emulator_games(apart.titles, {}, (root / "art").string());
    EXPECT_EQ(found.roms.size(), 2u);
    EXPECT_EQ(found.emulator.apps.size(), 2u);
    EXPECT_EQ(apart.titles.size(), titles.size() + 2u);
    EXPECT_TRUE(apart.emulator.apps.empty());
    found.known_as = {{"rom-000000000001", found.roms[0].id}};
    const auto known_as = found.known_as;
    EXPECT_EQ(library::take_emulator_games(apart, std::move(found)), 2);
    EXPECT_EQ(apart.known_as, known_as);
    ASSERT_EQ(apart.titles.size(), library.titles.size());
    for (std::size_t i = 0; i < apart.titles.size(); ++i)
    {
        EXPECT_EQ(apart.titles[i].id, library.titles[i].id);
        EXPECT_EQ(apart.titles[i].rom, library.titles[i].rom);
        EXPECT_EQ(apart.titles[i].launcher, library.titles[i].launcher);
    }
    ASSERT_EQ(apart.emulator.apps.size(), 2u);
    EXPECT_EQ(apart.emulator.apps[0].games, library.emulator.apps[0].games);
    EXPECT_EQ(apart.emulator.apps[1].games, library.emulator.apps[1].games);
    // Nothing found takes the games of the search before out again.
    EXPECT_EQ(library::take_emulator_games(apart, library::EmulatorGames()), 0);
    EXPECT_EQ(apart.titles.size(), titles.size());
    EXPECT_TRUE(apart.emulator.apps.empty());
    EXPECT_TRUE(apart.known_as.empty());
    fs::remove_all(root);
}

// PS5SX2's and Porpoise's own covers: a PS2 game by the serial PS5SX2 noted
// for its file, a GameCube disc by the ID in its header. A game that has a
// picture keeps it.
TEST(Emulators, UsesTheCoversTheEmulatorsDownloaded)
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "hui-emulator-covers";
    fs::remove_all(root);
    write_file(root / "PCSX2/covers/SLUS-21678.jpg", "jpeg");
    write_file(root / "porpoise/covers/GQBP01.png", "png");
    const fs::path ps2 = root / "roms/Budokai (USA).iso";
    const fs::path cube = root / "roms/Quiet Bay.iso";
    write_file(ps2, std::string(1024, '\0'));
    write_file(cube, disc_head(0, "GQBP01", "Quiet Bay", false));
    write_file(root / "PCSX2/chd-serials.txt",
               ps2.string() +
                   "\t3020816384\t1792304888\tSLUS-21678\n/elsewhere.iso\t1\t2\tSLES-00000\n");

    std::vector<library::Title> roms(3);
    roms[0].system = "Sony - PlayStation 2";
    roms[0].path = ps2.string();
    roms[1].system = "Nintendo - GameCube";
    roms[1].path = cube.string();
    roms[2].system = "Sony - PlayStation 2";
    roms[2].path = (root / "roms/Unknown.iso").string();
    roms[2].icon = "/kept.png";
    EXPECT_EQ(library::attach_emulator_covers(roms, (root / "PCSX2").string(),
                                              (root / "porpoise").string()),
              2);
    EXPECT_EQ(roms[0].icon, (root / "PCSX2/covers/SLUS-21678.jpg").string());
    EXPECT_EQ(roms[1].icon, (root / "porpoise/covers/GQBP01.png").string());
    EXPECT_EQ(roms[2].icon, "/kept.png");
    // With a cache a disc's header is read once: the ID is still known when
    // the disc can no longer be read.
    const std::string cache = (root / "disc-ids.tsv").string();
    roms[1].icon.clear();
    library::attach_emulator_covers(roms, (root / "PCSX2").string(), (root / "porpoise").string(),
                                    cache);
    EXPECT_TRUE(fs::exists(cache));
    fs::remove(cube);
    roms[1].icon.clear();
    library::attach_emulator_covers(roms, (root / "PCSX2").string(), (root / "porpoise").string(),
                                    cache);
    EXPECT_EQ(roms[1].icon, (root / "porpoise/covers/GQBP01.png").string());
    fs::remove_all(root);
}

// A disc image with one file in its root folder, SYSTEM.CNF, as a
// PlayStation disc has it: `sector` bytes a sector, the data `data` bytes in.
std::string ps1_image(std::size_t sector, std::size_t data, const std::string &boot)
{
    std::string image(sector * 24, '\0');
    const auto at = [&](std::size_t lba) { return lba * sector + data; };
    const auto le32 = [&](std::size_t where, std::uint32_t value)
    {
        for (std::size_t i = 0; i < 4; ++i)
            image[where + i] = static_cast<char>(value >> (8 * i));
    };
    image.replace(at(16) + 1, 5, "CD001");
    le32(at(16) + 158, 22);   // the root folder's sector
    le32(at(16) + 166, 2048); // and its size
    // The folder: itself, then SYSTEM.CNF in sector 23.
    std::size_t record = at(22);
    image[record] = 34;
    image[record + 32] = 1;
    record += 34;
    const std::string name = "SYSTEM.CNF;1";
    image[record] = static_cast<char>(33 + name.size());
    le32(record + 2, 23);
    image[record + 32] = static_cast<char>(name.size());
    image.replace(record + 33, name.size(), name);
    image.replace(at(23), boot.size(), boot);
    return image;
}

// A PlayStation disc's serial comes from the disc: SYSTEM.CNF in a raw image
// of either sector size, through a .cue, or a .pbp's header. What cannot be
// read says none.
TEST(Emulators, ReadsAPlayStationDiscsSerial)
{
    EXPECT_EQ(library::ps1_serial_in("BOOT = cdrom:\\SCUS_941.63;1\r\nTCB = 4"), "SCUS-94163");
    EXPECT_EQ(library::ps1_serial_in("BOOT=cdrom:SLES_028.65;1"), "SLES-02865");
    EXPECT_EQ(library::ps1_serial_in(std::string("DISC_ID\0SLUS00594\0", 18)), "SLUS-00594");
    EXPECT_EQ(library::ps1_serial_in("BOOT = cdrom:\\MAIN.EXE;1"), "");
    EXPECT_EQ(library::ps1_serial_in("SLUS_0059"), "");
    EXPECT_EQ(library::ps1_serial_in(""), "");

    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "hui-ps1-serial";
    fs::remove_all(root);
    fs::create_directories(root);
    const std::string boot = "BOOT = cdrom:\\SLUS_005.94;1\r\n";
    write_file(root / "raw.bin", ps1_image(2352, 24, boot));
    write_file(root / "plain.iso", ps1_image(2048, 0, boot));
    write_file(root / "mode1.bin", ps1_image(2352, 16, boot));
    write_file(root / "Quiet Bay.cue",
               "FILE \"C:\\dumps\\raw.bin\" BINARY\r\n  TRACK 01 MODE2/2352\r\n");
    write_file(root / "eboot.pbp", std::string("\0PBP", 4) + std::string(60, '\0') + "SLUS00594");
    write_file(root / "noise.bin", std::string(2352 * 24, 'x'));
    write_file(root / "packed.chd", ps1_image(2352, 24, boot));
    EXPECT_EQ(library::read_ps1_serial((root / "raw.bin").string()), "SLUS-00594");
    EXPECT_EQ(library::read_ps1_serial((root / "plain.iso").string()), "SLUS-00594");
    EXPECT_EQ(library::read_ps1_serial((root / "mode1.bin").string()), "SLUS-00594");
    EXPECT_EQ(library::read_ps1_serial((root / "Quiet Bay.cue").string()), "SLUS-00594");
    EXPECT_EQ(library::read_ps1_serial((root / "eboot.pbp").string()), "SLUS-00594");
    EXPECT_EQ(library::read_ps1_serial((root / "noise.bin").string()), "");
    EXPECT_EQ(library::read_ps1_serial((root / "packed.chd").string()), "");
    EXPECT_EQ(library::read_ps1_serial((root / "missing.bin").string()), "");

    // The scan gives a PlayStation game its serial, and a GameCube disc its
    // ID, whether or not it has box art; a game on a server is not read.
    write_file(root / "cube.iso", disc_head(0, "GQBP01", "Quiet Bay", false));
    std::vector<library::Title> roms(3);
    roms[0].system = "Sony - PlayStation";
    roms[0].rom = roms[0].path = (root / "Quiet Bay.cue").string();
    roms[0].icon = "/kept.png";
    roms[1].system = "Nintendo - GameCube";
    roms[1].rom = roms[1].path = (root / "cube.iso").string();
    roms[1].icon = "/kept.png";
    roms[2].system = "Sony - PlayStation";
    roms[2].rom = roms[2].path = (root / "raw.bin").string();
    roms[2].remote = "https://games.example/raw.bin";
    const std::string cache = (root / "disc-ids.tsv").string();
    library::attach_emulator_covers(roms, (root / "PCSX2").string(), (root / "porpoise").string(),
                                    cache);
    EXPECT_EQ(roms[0].serial, "SLUS-00594");
    EXPECT_EQ(roms[1].serial, "GQBP01");
    EXPECT_EQ(roms[2].serial, "");
    EXPECT_EQ(roms[0].icon, "/kept.png");
    // Read once: the serial is still known when the disc is gone.
    fs::remove(root / "raw.bin");
    roms[0].serial.clear();
    library::attach_emulator_covers(roms, (root / "PCSX2").string(), (root / "porpoise").string(),
                                    cache);
    EXPECT_EQ(roms[0].serial, "SLUS-00594");
    // Of a game that is a folder on its server the first disc says it.
    fs::create_directories(root / "Vale");
    write_file(root / "Vale/disc.bin", ps1_image(2352, 24, boot));
    library::GameSet set;
    set.starts = {"Vale/disc.bin", "Vale/other.bin"};
    write_file(root / "Vale.m3u", library::set_text(set));
    roms.resize(1);
    roms[0].serial.clear();
    roms[0].rom = roms[0].path = (root / "Vale.m3u").string();
    roms[0].set = library::read_set(roms[0].path);
    library::attach_emulator_covers(roms, (root / "PCSX2").string(), (root / "porpoise").string(),
                                    cache);
    EXPECT_EQ(roms[0].serial, "SLUS-00594");
    fs::remove_all(root);
}

// A DS game's code is in its header, a 3DS game's in its product code, in
// a card image behind the card's own header. Other files say none.
TEST(Emulators, ReadsAHandheldGamesCode)
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "hui-handheld-code";
    fs::remove_all(root);
    fs::create_directories(root);
    std::string ds(0x200, '\0');
    ds.replace(0, 9, "QUIET BAY");
    ds.replace(0x0c, 4, "AQBE");
    std::string part(0x200, '\0');
    part.replace(0x100, 4, "NCCH");
    part.replace(0x150, 10, "CTR-P-BQBP");
    std::string card(0x4000, '\0');
    card.replace(0x100, 4, "NCSD");
    card[0x120] = 0x20; // the first part starts at 0x20 units of 512 bytes
    write_file(root / "Quiet Bay.nds", ds);
    write_file(root / "Quiet Bay.3ds", card + part);
    write_file(root / "Quiet Bay.cxi", part);
    write_file(root / "noise.nds", std::string(0x200, 'x'));
    write_file(root / "noise.3ds", std::string(0x4200, 'x'));
    write_file(root / "short.nds", "QUIET");
    // Zipped by itself, stored and deflated (the start of a real deflate
    // stream of such a header: enough for its first bytes).
    write_file(root / "Quiet Bay.zip", hui::zip_files({{"Quiet Bay.nds", ds}}));
    const unsigned char deflated[] = {0x0b, 0x0c, 0xf5, 0x74, 0x0d, 0x51, 0x70, 0x72, 0x8c, 0x64,
                                      0x60, 0x60, 0x70, 0x0c, 0x74, 0x72, 0x65, 0x40, 0x03, 0x0f,
                                      0x9e, 0xbf, 0xfb, 0xca, 0xc8, 0xc1, 0x2f, 0x26, 0xab, 0xa2,
                                      0x6d, 0x64, 0xe9, 0xe0, 0xee, 0x17, 0x1a, 0x93, 0x9c, 0x55,
                                      0x58, 0x51, 0xdf, 0xd6, 0x3b, 0x65, 0xf6, 0xa2};
    std::string packed("PK\x03\x04", 4);
    packed += std::string(4, '\0');
    packed += std::string("\x08\0", 2); // deflated
    packed += std::string(16, '\0');
    packed += std::string("\x05\0\0\0", 4); // its name's length, no extra field
    packed += "a.nds";
    packed.append(reinterpret_cast<const char *>(deflated), sizeof(deflated));
    write_file(root / "Packed.zip", packed);
    write_file(root / "noise.zip", std::string(0x200, 'x'));
    EXPECT_EQ(library::read_handheld_code((root / "Quiet Bay.nds").string()), "AQBE");
    EXPECT_EQ(library::read_handheld_code((root / "Quiet Bay.3ds").string()), "BQBP");
    EXPECT_EQ(library::read_handheld_code((root / "Quiet Bay.cxi").string()), "BQBP");
    EXPECT_EQ(library::read_handheld_code((root / "noise.nds").string()), "");
    EXPECT_EQ(library::read_handheld_code((root / "noise.3ds").string()), "");
    EXPECT_EQ(library::read_handheld_code((root / "short.nds").string()), "");
    EXPECT_EQ(library::read_handheld_code((root / "Quiet Bay.zip").string()), "AQBE");
    EXPECT_EQ(library::read_handheld_code((root / "Packed.zip").string()), "AQBE");
    EXPECT_EQ(library::read_handheld_code((root / "noise.zip").string()), "");
    EXPECT_EQ(library::read_handheld_code((root / "missing.nds").string()), "");

    // The scan gives a DS game its code, box art or not; one its emulator
    // named a code for keeps that.
    std::vector<library::Title> roms(2);
    roms[0].system = "Nintendo - Nintendo DS";
    roms[0].rom = roms[0].path = (root / "Quiet Bay.nds").string();
    roms[0].icon = "/kept.png";
    roms[1].system = "Nintendo - Nintendo 3DS";
    roms[1].rom = roms[1].path = (root / "Quiet Bay.3ds").string();
    roms[1].serial = "CQBJ";
    library::attach_emulator_covers(roms, (root / "PCSX2").string(), (root / "porpoise").string(),
                                    (root / "disc-ids.tsv").string());
    EXPECT_EQ(roms[0].serial, "AQBE");
    EXPECT_EQ(roms[1].serial, "CQBJ");
    // A file an earlier version read nothing from (an empty ID kept) is
    // read once more; one that says nothing is then marked and left alone.
    std::vector<library::Title> again(2);
    again[0].system = "Nintendo - Nintendo DS";
    again[0].rom = again[0].path = (root / "Packed.zip").string();
    again[1].system = "Nintendo - Nintendo DS";
    again[1].rom = again[1].path = (root / "noise.zip").string();
    const std::string kept = (root / "old-ids.tsv").string();
    write_file(kept, again[0].path + "\t\n" + again[1].path + "\t\n");
    library::attach_emulator_covers(again, (root / "PCSX2").string(), (root / "porpoise").string(),
                                    kept);
    EXPECT_EQ(again[0].serial, "AQBE");
    EXPECT_EQ(again[1].serial, "");
    std::string list;
    ASSERT_TRUE(hui::save::read_file(kept, &list, 1u << 16));
    EXPECT_NE(list.find("Packed.zip\tAQBE\n"), std::string::npos);
    EXPECT_NE(list.find("noise.zip\tnone\n"), std::string::npos);
    fs::remove_all(root);
}

// A disc's ID was noted as none for good when ORION started once without its
// drive: neither the back of its case nor its disc's picture came after that.
TEST(Emulators, ReadsADiscOnceItsDriveIsThere)
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "hui-ids-of-a-drive";
    fs::remove_all(root);
    fs::create_directories(root / "drive");
    const std::string disc = (root / "drive/Cinder Atlas.bin").string();
    const std::string kept = (root / "disc-ids.txt").string();
    // The game's ID, with the list as it is and what the list has afterwards.
    const auto found = [&]()
    {
        std::vector<library::Title> games(1);
        games[0].system = "Sony - PlayStation";
        games[0].rom = games[0].path = disc;
        library::attach_emulator_covers(games, (root / "PCSX2").string(),
                                        (root / "porpoise").string(), kept);
        std::string list;
        hui::save::read_file(kept, &list, 1u << 16);
        const std::size_t tab = list.find('\t');
        return games[0].serial + (tab == std::string::npos ? " (not kept)" : list.substr(tab));
    };
    EXPECT_EQ(found(), " (not kept)"); // its drive is not plugged in
    write_file(disc, ps1_image(2352, 24, "BOOT = cdrom:\\SLUS_005.94;1\r\n"));
    EXPECT_EQ(found(), "SLUS-00594\tSLUS-00594\n");
    // And without the drive, it is known from the last time.
    fs::remove(disc);
    EXPECT_EQ(found(), "SLUS-00594\tSLUS-00594\n");
    // Earlier versions kept "-" for a disc that was not there.
    write_file(kept, disc + "\t-\n");
    EXPECT_EQ(found(), "\t-\n"); // nothing was read: the list is as it was
    write_file(disc, ps1_image(2352, 24, "BOOT = cdrom:\\SLUS_005.94;1\r\n"));
    EXPECT_EQ(found(), "SLUS-00594\tSLUS-00594\n");
    // One that says nothing is read no more.
    write_file(disc, "not a disc");
    write_file(kept, "");
    EXPECT_EQ(found(), "\tnone\n");
    write_file(disc, ps1_image(2352, 24, "BOOT = cdrom:\\SLUS_005.94;1\r\n"));
    EXPECT_EQ(found(), "\tnone\n");
    // One that is not there is not kept as such a one with what is read of
    // another meanwhile.
    fs::remove_all(root);
    fs::create_directories(root / "drive");
    const std::string other = (root / "Moss Engine.bin").string();
    write_file(other, ps1_image(2352, 24, "BOOT = cdrom:\\SLUS_005.95;1\r\n"));
    std::vector<library::Title> games(2);
    for (library::Title &game : games)
    {
        game.system = "Sony - PlayStation";
        game.rom = game.path = &game == games.data() ? disc : other;
    }
    library::attach_emulator_covers(games, (root / "PCSX2").string(), (root / "porpoise").string(),
                                    kept);
    std::string list;
    EXPECT_TRUE(hui::save::read_file(kept, &list, 1u << 16));
    EXPECT_EQ(list, other + "\tSLUS-00595\n");
    fs::remove_all(root);
}

// A Wii U game in a folder says its ID in meta/meta.xml; a PS2 disc image
// names its program by its serial, as a PlayStation's does.
TEST(Emulators, ReadsAWiiUAndAPlayStation2GamesId)
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "hui-wiiu-ps2-id";
    fs::remove_all(root);
    fs::create_directories(root / "Quiet Bay" / "code");
    fs::create_directories(root / "Quiet Bay" / "meta");
    fs::create_directories(root / "Bare" / "code");
    write_file(root / "Quiet Bay" / "code" / "bay.rpx", "x");
    write_file(root / "Quiet Bay" / "meta" / "meta.xml",
               "<menu><product_code type=\"string\" length=\"32\">WUP-P-AQBE</product_code>"
               "<company_code type=\"string\" length=\"8\">0001</company_code></menu>");
    write_file(root / "Bare" / "code" / "bare.rpx", "x");
    write_file(root / "loose.rpx", "x");
    const std::string game = (root / "Quiet Bay" / "code" / "bay.rpx").string();
    EXPECT_EQ(library::read_wiiu_id(game), "AQBE01");
    EXPECT_EQ(library::read_wiiu_id((root / "Bare" / "code" / "bare.rpx").string()), "");
    EXPECT_EQ(library::read_wiiu_id((root / "loose.rpx").string()), "");
    EXPECT_EQ(library::read_wiiu_id((root / "Quiet Bay" / "meta" / "meta.xml").string()), "");

    write_file(root / "Moon Garden.iso", ps1_image(2048, 0, "BOOT2 = cdrom0:\\SLUS_203.12;1\r\n"));
    std::vector<library::Title> roms(3);
    roms[0].system = "Nintendo - Wii U";
    roms[0].rom = roms[0].path = game;
    roms[0].icon = "/kept.png";
    roms[1].system = "Sony - PlayStation 2";
    roms[1].rom = roms[1].path = (root / "Moon Garden.iso").string();
    roms[2].system = "Sony - PlayStation 2";
    roms[2].rom = roms[2].path = (root / "Moon Garden.iso").string();
    roms[2].serial = "SLES-50001"; // its emulator's word stands
    library::attach_emulator_covers(roms, (root / "PCSX2").string(), (root / "porpoise").string(),
                                    (root / "disc-ids.tsv").string());
    EXPECT_EQ(roms[0].serial, "AQBE01");
    EXPECT_EQ(roms[1].serial, "SLUS-20312");
    EXPECT_EQ(roms[2].serial, "SLES-50001");
    fs::remove_all(root);
}

// A full ROM set's many files of one game show as one, the best: a verified
// dump from the USA over bad dumps, hacks, trainers and translations; discs
// stay apart, and another emulator's games are left alone.
TEST(Emulators, KeepsTheBestVersionOfEachGame)
{
    EXPECT_GT(library::version_score("Lantern Night (U) [!].gb"),
              library::version_score("Lantern Night (U) [b1].gb"));
    EXPECT_GT(library::version_score("Lantern Night (U).gb"),
              library::version_score("Lantern Night (U) [h1].gb"));
    EXPECT_GT(library::version_score("Lantern Night (USA).gb"),
              library::version_score("Lantern Night (Japan).gb"));
    EXPECT_GT(library::version_score("Lantern Night (J) [T+Eng].gb"),
              library::version_score("Lantern Night (J) [b2].gb"));
    EXPECT_GT(library::version_score("Lantern Night (Europe) (Rev 1).gb"),
              library::version_score("Lantern Night (Europe) (Beta).gb"));

    const auto rom = [](const std::string &file, const std::string &name, const char *system,
                        const std::string &launcher)
    {
        library::Title title;
        title.path = "/mnt/usb1/gbc/" + file;
        title.rom = title.path;
        title.id = library::rom_id(title.path);
        title.name = name;
        title.system = system;
        title.launcher = launcher;
        title.source = library::Source::image;
        return title;
    };
    constexpr const char *kGb = "Nintendo - Game Boy";
    constexpr const char *kGbc = "Nintendo - Game Boy Color";
    constexpr const char *kPs1 = "Sony - PlayStation";
    std::vector<library::Title> roms = {
        rom("Comet Post (U) [C][b1].gbc", "Comet Post", kGbc, "RA"),
        rom("Comet Post (U) [C][!].gbc", "Comet Post", kGbc, "RA"),
        rom("Comet Post (U) [C][t1].gbc", "Comet Post", kGbc, "RA"),
        rom("Comet Post (J) [T+Eng].gb", "Comet Post", kGb, "RA"), // the same tab
        rom("Quiet Bay (USA) (Disc 1).chd", "Quiet Bay", kPs1, "RA"),
        rom("Quiet Bay (USA) (Disc 2).chd", "Quiet Bay", kPs1, "RA"),
        rom("Paper Moon (U) [b1].gb", "Paper Moon", kGb, "OTHER"),
        rom("Paper Moon (U) [!].gb", "Paper Moon", kGb, "OTHER"),
    };
    EXPECT_EQ(library::keep_best_versions(roms, "RA"), 3);
    ASSERT_EQ(roms.size(), 5u);
    EXPECT_EQ(roms[0].path, "/mnt/usb1/gbc/Comet Post (U) [C][!].gbc");
    EXPECT_EQ(roms[1].name, "Quiet Bay");
    EXPECT_EQ(roms[2].name, "Quiet Bay"); // two discs, both kept
    EXPECT_EQ(roms[3].launcher, "OTHER"); // not RetroArch's: both kept
    EXPECT_EQ(roms[4].launcher, "OTHER");
    EXPECT_EQ(library::keep_best_versions(roms, ""), 0);
}

// PSwanStation's PS1 discs (the first disc of a game on several, a .cue and
// not its .bin) with its covers by file name; ProsperoEden's Switch games and
// its covers by title. Both start games themselves; ProsperoEden is offered
// before PS5-ECAM for a Switch game.
TEST(Emulators, ListsPSwanStationAndProsperoEdenGames)
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "hui-swan-eden";
    fs::remove_all(root);
    const fs::path swan_root = root / "PPSA90170";
    const fs::path games = swan_root / "games";
    write_file(games / "Quiet Bay (USA) (Disc 1).chd", "chd");
    write_file(games / "Quiet Bay (USA) (Disc 2).chd", "chd");
    write_file(games / "Paper Tower (USA).cue", "cue");
    write_file(games / "Paper Tower (USA).bin", "bin");
    write_file(games / "Kiln Road (Europe)/disc.cue", "cue"); // its folder has its name
    write_file(games / "notes.txt", "not a game");
    write_file(swan_root / "covers/Paper Tower (USA).png", "png");
    const fs::path switch_games = root / "switch";
    write_file(switch_games / "Moon Garden [0100AAAA00000000][v0][US].xci", "xci");
    write_file(switch_games / "readme.txt", "no");
    // Its update and add-ons are installed, not played (by ID, by tag, by folder).
    write_file(switch_games / "Moon Garden [0100AAAA00000800][v65536].nsp", "nsp");
    write_file(switch_games / "Moon Garden Seeds [0100AAAA00001001][v0].nsp", "nsp");
    write_file(switch_games / "Moon Garden [DLC] Night Pack.nsp", "nsp");
    write_file(switch_games / "dlc/Moon Garden Extra [0100AAAA00000000].nsp", "nsp");
    const fs::path eden_data = root / "prosperoeden";
    write_file(eden_data / "covers/0a1b2c3d.name", "Moon Garden");
    write_file(eden_data / "covers/0a1b2c3d.tga", "tga");
    write_file(eden_data / "covers/ffffffff.name", "No Picture Here");

    const std::vector<library::Title> titles = {
        app_title("PPSA90170", "PSSwanStation", swan_root.string()),
        app_title("PPSA90171", "ProsperoEden", (root / "PPSA90171").string()),
        app_title("PPSA90172", "PS5-ECAM", (root / "PPSA90172").string()),
    };
    EXPECT_EQ(library::emulator_key(titles[0]), "psswanstation");
    EXPECT_EQ(library::emulator_key(titles[1]), "eden");

    std::vector<library::Title> roms;
    library::Emulator emulator = library::scan_emulators(titles, {}, &roms);
    const library::EmulatorApp *swan = emulator.app("psswanstation");
    ASSERT_NE(swan, nullptr);
    EXPECT_TRUE(swan->starts_games);
    EXPECT_EQ(swan->games, 3);
    ASSERT_EQ(roms.size(), 3u);
    EXPECT_EQ(roms[0].name, "Paper Tower");
    EXPECT_EQ(roms[0].system, "Sony - PlayStation");
    EXPECT_EQ(roms[0].rom, "/app0/games/Paper Tower (USA).cue"); // its folder is /app0 to it
    EXPECT_EQ(roms[0].icon, (swan_root / "covers/Paper Tower (USA).png").string());
    EXPECT_EQ(roms[1].name, "Quiet Bay");
    EXPECT_EQ(roms[1].launcher, "PPSA90170");
    EXPECT_EQ(roms[2].name, "Kiln Road");

    // ProsperoEden's games, from a folder of the player's, with its covers.
    const auto covers = library::eden_covers(eden_data.string());
    ASSERT_EQ(covers.size(), 1u);
    EXPECT_EQ(covers.begin()->second, (eden_data / "covers/0a1b2c3d.tga").string());
    EXPECT_EQ(library::scan_game_folder(emulator, {switch_games.string(), "", "eden"}, &roms), 1);
    ASSERT_EQ(roms.size(), 4u);
    EXPECT_EQ(roms[3].name, "Moon Garden");
    EXPECT_EQ(roms[3].system, "Nintendo - Switch");
    const std::vector<library::Player> players = library::players_for(emulator, roms[3]);
    ASSERT_EQ(players.size(), 2u);
    EXPECT_EQ(players[0].key, "eden");
    EXPECT_EQ(players[1].key, "ecam");
    // A Switch folder is no PS1 folder.
    EXPECT_EQ(
        library::scan_game_folder(emulator, {switch_games.string(), "", "psswanstation"}, &roms),
        0);
    fs::remove_all(root);
}

// PS5X360's Xbox 360 games: a folder per extracted game (default.xex, named
// for the folder, its cover.jpg) and disc images (a picture of the same name
// beside one). It is handed the game as its first argument.
TEST(Emulators, ListsPS5X360Games)
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "hui-x360";
    fs::remove_all(root);
    const fs::path x360_root = root / "PPSA50011";
    const fs::path roms = x360_root / "assets/roms";
    write_file(roms / "Harbor Lights/default.xex", xex(0x454107d9u));
    write_file(roms / "Harbor Lights/cover.jpg", "jpg");
    write_file(roms / "Iron Valley/game.iso", "iso");
    // An XGD2 disc: its game partition starts 0xFD90000 bytes in (a sparse
    // file, so the test writes a few kilobytes, not 265 MB).
    {
        const std::string partition = xbox_disc(0x4d5307e6u);
        const fs::path disc = roms / "Night Relay (USA).iso";
        write_file(disc, "");
        fs::resize_file(disc, 0xFD90000u + partition.size());
        std::fstream out(disc, std::ios::binary | std::ios::in | std::ios::out);
        out.seekp(0xFD90000);
        out << partition;
    }
    write_file(roms / "Night Relay (USA).png", "png");
    write_file(roms / "Empty Folder/readme.txt", "no");
    write_file(roms / "README.txt", "no");

    const std::vector<library::Title> titles = {
        app_title("PPSA50011", "PS5X360", x360_root.string()),
    };
    EXPECT_EQ(library::emulator_key(titles[0]), "ps5x360");

    std::vector<library::Title> found;
    library::Emulator emulator = library::scan_emulators(titles, {}, &found);
    const library::EmulatorApp *x360 = emulator.app("ps5x360");
    ASSERT_NE(x360, nullptr);
    EXPECT_TRUE(x360->starts_games);
    EXPECT_EQ(x360->games, 3);
    ASSERT_EQ(found.size(), 3u);
    EXPECT_EQ(found[0].name, "Harbor Lights");
    EXPECT_EQ(found[0].system, "Microsoft - Xbox 360");
    EXPECT_EQ(found[0].rom, "/app0/assets/roms/Harbor Lights/default.xex");
    EXPECT_EQ(found[0].icon, (roms / "Harbor Lights/cover.jpg").string());
    // The title IDs XboxUnity knows their covers by, from default.xex, read
    // only when a cover is wanted.
    EXPECT_EQ(found[0].serial, "");
    EXPECT_EQ(library::cover_id(found[0]), "454107D9");
    // The top folder's games, then those in its folders.
    EXPECT_EQ(found[1].name, "Night Relay");
    EXPECT_EQ(found[1].icon, (roms / "Night Relay (USA).png").string());
    EXPECT_EQ(library::cover_id(found[1]), "4D5307E6");
    EXPECT_EQ(found[2].name, "Iron Valley");
    EXPECT_EQ(library::cover_id(found[2]), ""); // not a disc it can read
    // Box art is kept by the game's folder where every file is called alike.
    EXPECT_EQ(library::art_stem("/app0/assets/roms/Harbor Lights/default.xex"), "Harbor Lights");
    EXPECT_EQ(library::art_stem("/mnt/usb0/xbox360/Iron Valley/game.iso"), "Iron Valley");
    EXPECT_EQ(library::art_stem("/mnt/usb0/wiiu/Quiet Bay/title.tmd"), "Quiet Bay");
    EXPECT_EQ(library::art_stem("/mnt/usb0/xbox360/Night Relay (USA).iso"), "Night Relay (USA)");
    EXPECT_EQ(library::art_stem("/mnt/usb0/roms/snes/game.sfc"),
              "game"); // other systems keep theirs
    EXPECT_EQ(found[2].launcher, "PPSA50011");

    const std::vector<library::Player> players = library::players_for(emulator, found[0]);
    ASSERT_EQ(players.size(), 1u);
    EXPECT_EQ(players[0].key, "ps5x360");
    // The game first: PS5X360 took a title ID there for the game to boot.
    EXPECT_EQ(library::game_arguments(players[0].rom),
              "/app0/assets/roms/Harbor Lights/default.xex\n");
    EXPECT_EQ(library::xex_title_id("XEX2"), "");
    EXPECT_EQ(library::xex_title_id(xex(0)), "");
    fs::remove_all(root);
}

// A PS3 game's PARAM.SFO with its two strings: TITLE and TITLE_ID.
std::string ps3_sfo(const std::string &id, const std::string &title)
{
    const std::string keys = std::string("TITLE\0TITLE_ID\0\0", 16);
    std::string bytes(20 + 32, '\0');
    bytes.replace(0, 4, std::string("\0PSF", 4));
    put_little(bytes, 8, 52, 4);  // the key table
    put_little(bytes, 12, 68, 4); // the data table
    put_little(bytes, 16, 2, 4);
    // TITLE: key 0, a string of up to 64 bytes at 0.
    put_little(bytes, 20 + 2, 0x0204, 2);
    put_little(bytes, 20 + 4, static_cast<std::uint32_t>(title.size() + 1), 4);
    put_little(bytes, 20 + 8, 64, 4);
    // TITLE_ID: key 6, 16 bytes at 64.
    put_little(bytes, 36, 6, 2);
    put_little(bytes, 36 + 2, 0x0204, 2);
    put_little(bytes, 36 + 4, static_cast<std::uint32_t>(id.size() + 1), 4);
    put_little(bytes, 36 + 8, 16, 4);
    put_little(bytes, 36 + 12, 64, 4);
    std::string data(80, '\0');
    data.replace(0, title.size(), title);
    data.replace(64, id.size(), id);
    return bytes + keys + data;
}

// A disc image of 2048 bytes a sector with one file, in a folder of its root as
// a PS3 disc has its PARAM.SFO. The root folder's list is `sectors` long, the
// file's folder named at its end, and a folder named "Beyond" after that.
std::string ps3_image(const std::string &folder, const std::string &file, const std::string &bytes,
                      std::uint32_t sectors = 1)
{
    const std::size_t inner = 21 + sectors;
    std::string image((inner + 1) * 2048, '\0');
    const auto record =
        [&](std::size_t at, const std::string &name, std::size_t sector, std::size_t size)
    {
        image[at] = static_cast<char>(33 + name.size() + (name.size() % 2 == 0 ? 1 : 0));
        for (std::size_t i = 0; i < 4; ++i)
        {
            image[at + 2 + i] = static_cast<char>(sector >> (8 * i));
            image[at + 10 + i] = static_cast<char>(size >> (8 * i));
        }
        image[at + 32] = static_cast<char>(name.size());
        image.replace(at + 33, name.size(), name);
        return at + static_cast<unsigned char>(image[at]);
    };
    image.replace(16 * 2048 + 1, 5, "CD001");
    record(16 * 2048 + 156, std::string(1, '\0'), 20, std::size_t{2048} * sectors);
    for (std::size_t i = 0; i + 1 < sectors; ++i)
        record((20 + i) * 2048, "FILL" + std::to_string(i), inner, 1);
    record(record((19 + sectors) * 2048, std::string(1, '\0'), 20, 2048), folder, inner, 2048);
    record((20 + sectors) * 2048, "BEYOND", inner, 2048);
    record(record(inner * 2048, std::string(1, '\1'), 20, 2048), file, inner + 1, bytes.size());
    return image + bytes;
}

// A PS3 disc image says its serial, in the PARAM.SFO of its PS3_GAME folder.
TEST(Emulators, ReadsAPS3DiscImagesSerial)
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "hui-ps3-serial";
    fs::remove_all(root);
    const std::string sfo = ps3_sfo("BLUS99011", "Amber Vault");
    const auto serial = [&](const std::string &bytes, const char *name = "disc.iso")
    {
        write_file(root / name, bytes);
        return library::read_ps3_serial((root / name).string());
    };
    EXPECT_EQ(serial(ps3_image("PS3_GAME", "PARAM.SFO", sfo)), "BLUS99011");
    // As some tools write it, and in a root folder of three sectors.
    EXPECT_EQ(serial(ps3_image("ps3_game", "param.sfo;1", sfo, 3), "disc.ISO"), "BLUS99011");
    // One that is longer than a sector.
    EXPECT_EQ(serial(ps3_image("PS3_GAME", "PARAM.SFO", sfo + std::string(5000, 'x'))),
              "BLUS99011");
    EXPECT_EQ(serial(ps3_image("PS3_UPDATE", "PARAM.SFO", sfo)), "");
    EXPECT_EQ(serial(ps3_image("PS3_GAME", "ICON0.PNG", sfo)), "");
    EXPECT_EQ(serial(ps3_image("PS3_GAME", "PARAM.SFO", "not one")), "");
    EXPECT_EQ(serial(ps1_image(2352, 24, "BOOT = cdrom:\\SLUS_005.94;1\r\n")), "");
    EXPECT_EQ(serial("short"), "");
    EXPECT_EQ(serial(ps3_image("PS3_GAME", "PARAM.SFO", sfo), "disc.bin"), "");
    EXPECT_EQ(library::read_ps3_serial((root / "missing.iso").string()), "");
    // A name in the sector after the folder's own is not in the folder.
    EXPECT_EQ(
        serial(ps3_image("PS3_UPDATE", "PARAM.SFO", sfo).replace(21 * 2048 + 33, 6, "PS3_GA")), "");
    fs::remove_all(root);
}

// A drive's "games" holds any console's discs, and PS5SX3 looks in it: only
// the PS3's are its games. Every .iso there was listed as one. And what PS5SX3
// is told to start one: its name, its serial, its title and the folder it is
// in, as PS5SX3 spells that.
TEST(Emulators, TellsPS5SX3WhichGameToStart)
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "hui-ps5sx3-games";
    fs::remove_all(root);
    const fs::path title = root / "data/homebrew/PPSA99303";
    const fs::path data = title / "rpcs3";
    const fs::path mnt = root / "mnt";
    const std::string mounts = mnt.string();
    write_file(title / "PS5SX3Helper.elf", "elf");
    const std::string sfo = ps3_sfo("BLUS99011", "Amber Vault");
    write_file(mnt / "usb0/GAMES/Amber Vault (USA).iso", ps3_image("PS3_GAME", "PARAM.SFO", sfo));
    write_file(mnt / "usb0/GAMES/Moss Engine.iso", ps3_image("SYSTEM", "SYSTEM.CNF", "BOOT2"));
    write_file(mnt / "usb0/GAMES/Quiet Bay.iso", "not a disc");
    write_file(mnt / "usb0/GAMES/Fen/PS3_GAME/PARAM.SFO", ps3_sfo("BLES99012", "Fen"));
    write_file(mnt / "usb0/GAMES/ps2/Cinder Atlas.iso", "not a disc");
    // In a folder of the PS3's alone, each is.
    write_file(mnt / "usb0/PS3ISO/Harbor.iso", "encrypted");
    write_file(mnt / "usb4/PS3/Reef/PS3_GAME/PARAM.SFO", ps3_sfo("BLES99013", "Reef"));
    // One folder by two names, as on a drive that ignores case.
    write_file(mnt / "usb1/PS3/Vale/PS3_GAME/PARAM.SFO", ps3_sfo("BLES99014", "Vale\nII"));
    fs::create_directory_symlink(mnt / "usb1/PS3", mnt / "usb1/ps3");
    write_file(data / "games/Glass.ISO", "iso");
    write_file(data / "games/Kiln.Iso", "iso");
    // PS5SX3 lists every folder it takes, the drive's too, and the player's.
    const fs::path shelf = root / "shelf";
    write_file(shelf / "Paper Tiger.iso", "iso");
    write_file(shelf / "deeper/Night Relay.iso", "iso");
    write_file(data / "config/disc-game-folders.txt",
               "folder=" + (mnt / "usb0/GAMES").string() + "\nfolder=" + shelf.string() + "/\n");

    const std::vector<library::Title> titles = {app_title("PPSA99303", "PS5SX3", title.string())};
    std::vector<library::Title> found;
    library::Emulator emulator = library::scan_emulators(titles, {}, &found, mounts);
    ASSERT_NE(emulator.app("ps5sx3"), nullptr);
    std::vector<std::string> names;
    for (const library::Title &game : found)
        names.push_back(game.name);
    std::sort(names.begin(), names.end());
    EXPECT_EQ(names, (std::vector<std::string>{"Amber Vault", "Fen", "Glass", "Harbor", "Kiln",
                                               "Night Relay", "Paper Tiger", "Reef", "Vale II"}));
    // Before its first run it has no folder for the note: it only opens.
    const library::EmulatorApp *app = emulator.app("ps5sx3");
    EXPECT_FALSE(app->starts_games);
    EXPECT_EQ(library::start_note(*app, found.front(), found.front().path, mounts), "");
    fs::create_directories(data / "logs");
    found.clear();
    emulator = library::scan_emulators(titles, {}, &found, mounts);
    app = emulator.app("ps5sx3");
    ASSERT_NE(app, nullptr);
    EXPECT_TRUE(app->starts_games);
    EXPECT_EQ(library::note_file(*app), (data / "logs/disc-launch.txt").string());
    library::attach_emulator_covers(found, "", "", "");
    const auto note = [&](const std::string &name) -> std::string
    {
        for (const library::Title &game : found)
        {
            if (game.name != name)
                continue;
            const std::vector<library::Player> players = library::players_for(emulator, game);
            EXPECT_EQ(players.size(), 1u) << name;
            return players.empty() ? "no player"
                                   : library::start_note(*app, game, players[0].rom, mounts);
        }
        return "not listed";
    };
    EXPECT_EQ(note("Amber Vault"),
              "Amber Vault (USA).iso\nBLUS99011\nAmber Vault\n" + mounts + "/usb0/GAMES\n");
    EXPECT_EQ(note("Fen"), "Fen\nBLES99012\nFen\n" + mounts + "/usb0/GAMES\n");
    EXPECT_EQ(note("Reef"), "Reef\nBLES99013\nReef\n" + mounts + "/usb4/PS3\n");
    // By the name PS5SX3 has for that folder, the first of the two.
    EXPECT_EQ(note("Vale II"), "Vale\nBLES99014\nVale II\n" + mounts + "/usb1/ps3\n");
    EXPECT_EQ(note("Glass"), "Glass.ISO\n\nGlass\n\n"); // its own folder needs no name
    EXPECT_EQ(note("Paper Tiger"), "Paper Tiger.iso\n\nPaper Tiger\n" + shelf.string() + "\n");
    // What it takes from its shelf alone: a folder deeper than its own, and an
    // ending in other letters.
    EXPECT_EQ(note("Night Relay"), "");
    EXPECT_EQ(note("Kiln"), "");
    library::Title game;
    game.name = "Odd";
    for (const char *path : {"/data/games/a\\b.iso", "/data/games/..iso", "/data/games/gone.iso",
                             "/data/games/two\nlines.iso", "gone.iso", ""})
        EXPECT_EQ(library::start_note(*app, game, path, mounts), "") << path;
    game.name = std::string(1100, 'x'); // more than it reads
    EXPECT_EQ(library::start_note(*app, game, (shelf / "Paper Tiger.iso").string(), mounts), "");
    fs::remove_all(root);
}

// Where PS5SX3 keeps its games and settings: beside its program, on a drive it
// was moved to, at whatever slot that is now, or where a file of the player's
// says.
TEST(Emulators, FindsPS5SX3sDataWhereItWasMoved)
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "hui-ps5sx3-data";
    fs::remove_all(root);
    const fs::path title = root / "data/homebrew/PPSA99303";
    const fs::path mnt = root / "mnt";
    write_file(title / "PS5SX3Helper.elf", "elf");
    const auto data_of = [&](const fs::path &at)
    {
        std::vector<library::Title> found;
        const library::Emulator emulator = library::scan_emulators(
            {app_title("PPSA99303", "PS5SX3", at.string())}, {}, &found, mnt.string());
        const library::EmulatorApp *app = emulator.app("ps5sx3");
        return app == nullptr ? std::string("not found") : app->data;
    };
    const std::string beside = (title / "rpcs3").string();
    EXPECT_EQ(data_of(title), beside); // not run yet
    write_file(title / "rpcs3-location.txt", "where=console\n");
    EXPECT_EQ(data_of(title), beside);
    const fs::path moved = mnt / "usb0/PS5SX3";
    const std::string pointer = "where=" + (moved / "rpcs3").string() + "/\nid=4f1c\n";
    write_file(title / "rpcs3-location.txt", pointer);
    EXPECT_EQ(data_of(title), beside); // its drive is not plugged in
    write_file(moved / "rpcs3/config/games.yml", "");
    write_file(moved / "ps5sx3-data.txt", "id=4f1c\n");
    EXPECT_EQ(data_of(title), (moved / "rpcs3").string());
    // The drive is at another slot, and another player's is at that one.
    fs::rename(mnt / "usb0", mnt / "usb5");
    EXPECT_EQ(data_of(title), (mnt / "usb5/PS5SX3/rpcs3").string());
    write_file(mnt / "usb2/PS5SX3/ps5sx3-data.txt", "id=77aa\n");
    fs::create_directories(mnt / "usb2/PS5SX3/rpcs3");
    EXPECT_EQ(data_of(title), (mnt / "usb5/PS5SX3/rpcs3").string());
    write_file(mnt / "usb5/PS5SX3/ps5sx3-data.txt", "id=0000\n");
    EXPECT_EQ(data_of(title), beside);
    // Installed anywhere else, it does not look for a drive's.
    const fs::path other = mnt / "usb3/homebrew/PPSA99303";
    write_file(other / "PS5SX3Helper.elf", "elf");
    write_file(other / "rpcs3-location.txt", pointer);
    fs::create_directories(moved / "rpcs3");
    EXPECT_EQ(data_of(other), (other / "rpcs3").string());
    // The player's word goes before all.
    write_file(title / "rpcs3-root.txt", "/app0/my ps3/\r\n");
    EXPECT_EQ(data_of(title), (title / "my ps3").string());
    write_file(title / "rpcs3-root.txt", (root / "far").string() + "\n");
    EXPECT_EQ(data_of(title), (root / "far").string());
    write_file(title / "rpcs3-root.txt", "nonsense\n");
    EXPECT_EQ(data_of(title), (moved / "rpcs3").string());
    fs::remove_all(root);
}

// The Switch 2's games in Mariachii's folders: packages, programs, and games
// kept unpacked. A folder there is one game with its updates and add-ons.
TEST(Emulators, ListsMariachiisGames)
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "hui-mariachii";
    fs::remove_all(root);
    const fs::path mnt = root / "mnt";
    const fs::path roms = mnt / "usb0/mariachii/roms";
    write_file(roms / "Glass Harbor [0400ABCD12345000].nup", "package");
    write_file(roms / "Glass Harbor [0400ABCD12345800][v65536].nup", "its update");
    write_file(roms / "Paper Kite.nro", "program");
    write_file(roms / "Quiet Bay.xci", "a card's image, which it does not take");
    write_file(roms / "Iron Valley v1.2/exefs/main", "program");
    write_file(roms / "Iron Valley v1.2/exefs/main.npdm", "");
    write_file(roms / "Iron Valley v1.2/icon.png", "picture");
    write_file(roms / "Night Relay/update 3.nup", "small");
    write_file(roms / "Night Relay/the game.nup", "larger than the others");
    write_file(roms / "Night Relay/more.nro", "a program longer than any of the packages");
    write_file(roms / "Reef/two.nro", "program");
    write_file(roms / "Reef/one.nro", "program");
    write_file(roms / "Fen/base.nup", "package");
    write_file(roms / "Fen/cover.jpg", "picture");
    write_file(roms / "updates/Fen update.nup", "an update");
    write_file(roms / "dlc/exefs/main", "an add-on");
    write_file(roms / "Switch/Cinder Atlas.nro", "the first Switch's");
    write_file(roms / "switch-2/One.nup", "package");
    write_file(roms / "switch-2/Two.nup", "package");
    // A folder of the player's holds any number of games.
    const fs::path own = root / "my games";
    write_file(own / "Amber/Vault.nup", "package");
    write_file(own / "Amber/Moss.nup", "package");

    const std::vector<library::Title> titles = {
        app_title("PPSA99021", "Mariachii", (root / "PPSA99021").string())};
    std::vector<library::Title> found;
    const library::Emulator emulator =
        library::scan_emulators(titles, {{own.string(), "", "mariachii"}}, &found, mnt.string());
    const library::EmulatorApp *app = emulator.app("mariachii");
    ASSERT_NE(app, nullptr);
    EXPECT_TRUE(app->starts_games);
    std::vector<std::string> list;
    for (const library::Title &game : found)
    {
        EXPECT_EQ(game.system, "Nintendo - Switch 2") << game.path;
        EXPECT_EQ(game.launcher, "PPSA99021") << game.path;
        list.push_back(game.name + ": " + fs::path(game.path).filename().string());
    }
    std::sort(list.begin(), list.end());
    EXPECT_EQ(list, (std::vector<std::string>{
                        "Fen: base.nup", "Glass Harbor: Glass Harbor [0400ABCD12345000].nup",
                        "Iron Valley v1.2: main", "Moss: Moss.nup", "Night Relay: the game.nup",
                        "One: One.nup", "Paper Kite: Paper Kite.nro", "Reef: one.nro",
                        "Two: Two.nup", "Vault: Vault.nup"}));
    EXPECT_EQ(app->games, static_cast<int>(found.size()));
    ASSERT_EQ(emulator.systems.size(), 1u);
    EXPECT_EQ(emulator.systems[0].short_name, "Switch 2");

    // It is told a game by its file, and an unpacked one by its folder.
    EXPECT_EQ(library::note_file(*app), "/data/mariachii/launch.txt");
    for (const library::Title &game : found)
    {
        const std::vector<library::Player> players = library::players_for(emulator, game);
        ASSERT_EQ(players.size(), 1u) << game.path;
        EXPECT_EQ(players[0].label, "Mariachii");
        const bool unpacked = game.name == "Iron Valley v1.2";
        EXPECT_EQ(library::start_note(*app, game, players[0].rom),
                  (unpacked ? (roms / "Iron Valley v1.2").string() : game.path) + "\n");
        EXPECT_EQ(game.icon, unpacked             ? (roms / "Iron Valley v1.2/icon.png").string()
                             : game.name == "Fen" ? (roms / "Fen/cover.jpg").string()
                                                  : "");
    }
    // One in the app's own folder, by where that is on the console. And never an
    // empty note, by which Mariachii starts whatever was played last.
    const library::Title game;
    EXPECT_EQ(library::start_note(*app, game, "/app0/roms/Fen.nup"),
              (root / "PPSA99021/roms/Fen.nup").string() + "\n");
    EXPECT_EQ(library::start_note(*app, game, "/exefs/main"), "");
    EXPECT_EQ(library::start_note(*app, game, ""), "");
    EXPECT_EQ(library::start_note(*app, game, "/data/" + std::string(505, 'x')),
              "/data/" + std::string(505, 'x') + "\n");
    EXPECT_EQ(library::start_note(*app, game, "/data/" + std::string(506, 'x')), "");
    fs::remove_all(root);
}

// EglantinePS5 plays the Switch's games and the Switch 2's: a package is always
// the second's, and of the other dumps the title ID tells, or the folder.
TEST(Emulators, TellsEglantinePS5sGamesOfTwoSystemsApart)
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "hui-eglantine";
    fs::remove_all(root);
    write_file(root / "roms/Fen [0100ABCD12345000].nsp", "Switch");
    write_file(root / "roms/Reef [0400ABCD12346000][v0].xci", "Switch 2");
    write_file(root / "roms/Reef [0400ABCD12346800].nsp", "its update");
    write_file(root / "roms/Vale.nup", "Switch 2");
    write_file(root / "roms/Kiln.xci", "says nothing");
    write_file(root / "roms/Moss/base/exefs/main", "says nothing: this app is for the second");
    write_file(root / "roms/Moss/updates/2/exefs/main", "its update");
    write_file(root / "roms/Bay [0100ABCD12347000]/exefs/main", "Switch");
    write_file(root / "roms/switch/Dune/exefs/main", "Switch, by the folder it is in");
    write_file(root / "roms/switch2/Harbor.xci", "Switch 2, by its folder");
    write_file(root / "roms/gba/Amber.nsp", "another system's folder");
    const std::vector<library::Title> titles = {
        app_title("PPSA98515", "EglantinePS5", (root / "PPSA98515").string())};
    std::vector<library::Title> found;
    const library::Emulator emulator =
        library::scan_emulators(titles, {{(root / "roms").string(), "", "eglantine"}}, &found);
    const library::EmulatorApp *app = emulator.app("eglantine");
    ASSERT_NE(app, nullptr);
    EXPECT_TRUE(app->starts_games);
    std::vector<std::string> list;
    for (const library::Title &game : found)
    {
        list.push_back(game.name + ", " + library::short_system_name(game.system));
        const std::vector<library::Player> players = library::players_for(emulator, game);
        ASSERT_EQ(players.size(), 1u) << game.path;
        EXPECT_EQ(players[0].key, "eglantine");
        EXPECT_EQ(players[0].rom, game.path);
        EXPECT_EQ(library::start_note(*app, game, players[0].rom), ""); // by its command line
    }
    EXPECT_EQ(library::note_file(*app), "");
    std::sort(list.begin(), list.end());
    EXPECT_EQ(list, (std::vector<std::string>{"Bay, Switch", "Dune, Switch", "Fen, Switch",
                                              "Harbor, Switch 2", "Kiln, Switch", "Moss, Switch 2",
                                              "Reef, Switch 2", "Vale, Switch 2"}));
    fs::remove_all(root);
}

// PS5SX3's PS3 games: the list it keeps, its games folder (a disc's folder,
// named by its PARAM.SFO, or a disc image) and the game folders its settings
// name. It is told from the other RPCS3 port of the same title ID.
TEST(Emulators, ListsPS5SX3Games)
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "hui-ps5sx3";
    fs::remove_all(root);
    const fs::path sx3_root = root / "PPSA99303";
    const fs::path data = sx3_root / "rpcs3";
    write_file(sx3_root / "PS5SX3Helper.elf", "elf");
    write_file(data / "games/Glass Harbor Disc/PS3_GAME/PARAM.SFO",
               ps3_sfo("BLUS99001", "Glass Harbor"));
    write_file(data / "games/Night Relay (USA).iso", "iso");
    write_file(data / "games/Night Relay (USA).dkey", "key");
    write_file(data / "games/Put discs here.txt", "");
    // A folder its settings name: a game in a folder named for its ID.
    const fs::path shelf = root / "shelf";
    write_file(shelf / "BLES99002/Iron_Valley_[BLES99002]/PS3_GAME/PARAM.SFO",
               ps3_sfo("BLES99002", "Iron Valley"));
    write_file(shelf / "BLES99002/Iron_Valley_update.pkg", "pkg");
    write_file(data / "config/disc-game-folders.txt",
               "# the game folders the shelf looks in\nfolder=" + shelf.string() + "\n");
    // A game it has seen somewhere no folder of its names.
    const fs::path elsewhere = root / "elsewhere/Quiet Bay";
    write_file(elsewhere / "PS3_GAME/PARAM.SFO", ps3_sfo("BCES99003", "Quiet Bay"));
    // And one it names in other letters than the folder scan finds it by, as
    // a drive that takes PS3/ and ps3/ for one folder has it: listed once.
    fs::create_directory_symlink(shelf, root / "SHELF");
    write_file(data / "config/games.yml", "BCES99003: " + elsewhere.string() +
                                              "/\nBLUS99009: " + (root / "gone").string() +
                                              "/\nBLES99002: " + (root / "SHELF").string() +
                                              "/BLES99002/Iron_Valley_[BLES99002]/\n");

    const std::vector<library::Title> titles = {
        app_title("PPSA99303", "PS5SX3", sx3_root.string()),
    };
    EXPECT_EQ(library::emulator_key(titles[0]), "ps5sx3");
    // A tile renamed still has the helper; the other port has neither.
    EXPECT_EQ(library::emulator_key(app_title("PPSA99303", "My PS3", sx3_root.string())), "ps5sx3");
    EXPECT_EQ(library::emulator_key(app_title("PPSA99303", "RPCS3", shelf.string())), "");

    std::vector<library::Title> found;
    library::Emulator emulator = library::scan_emulators(titles, {}, &found);
    const library::EmulatorApp *sx3 = emulator.app("ps5sx3");
    ASSERT_NE(sx3, nullptr);
    EXPECT_FALSE(sx3->starts_games);
    EXPECT_EQ(sx3->games, 4);
    ASSERT_EQ(found.size(), 4u);
    const auto named = [&](const std::string &name) -> const library::Title *
    {
        for (const library::Title &game : found)
        {
            if (game.name == name)
                return &game;
        }
        return nullptr;
    };
    const library::Title *harbor = named("Glass Harbor");
    ASSERT_NE(harbor, nullptr);
    EXPECT_EQ(harbor->system, "Sony - PlayStation 3");
    EXPECT_EQ(harbor->serial, "BLUS99001");
    EXPECT_EQ(harbor->rom, (data / "games/Glass Harbor Disc/PS3_GAME/PARAM.SFO").string());
    EXPECT_EQ(harbor->launcher, "PPSA99303");
    EXPECT_EQ(library::art_stem(harbor->rom), "Glass Harbor Disc");
    const library::Title *relay = named("Night Relay");
    ASSERT_NE(relay, nullptr);
    EXPECT_EQ(relay->serial, "");
    const library::Title *valley = named("Iron Valley");
    ASSERT_NE(valley, nullptr);
    EXPECT_EQ(valley->serial, "BLES99002");
    const library::Title *bay = named("Quiet Bay");
    ASSERT_NE(bay, nullptr);
    EXPECT_EQ(bay->serial, "BCES99003");

    // Where games were looked for, which no deleted game takes along.
    const auto looked = [&](const fs::path &folder)
    { return std::count(emulator.places.begin(), emulator.places.end(), folder.string()); };
    EXPECT_GE(looked(data / "games"), 1);
    EXPECT_GE(looked(shelf), 1);
    EXPECT_EQ(looked(elsewhere), 0); // a game's own
    std::vector<library::Title> with_the_players;
    emulator = library::scan_emulators(titles, {{(root / "own").string(), "", "ps5sx3"}},
                                       &with_the_players);
    EXPECT_GE(looked(root / "own"), 1);
    EXPECT_GE(looked(shelf), 1);

    const std::vector<library::Player> players = library::players_for(emulator, *harbor);
    ASSERT_EQ(players.size(), 1u);
    EXPECT_EQ(players[0].key, "ps5sx3");
    // A folder the player adds for it: the game's own folder will do.
    std::vector<library::Title> more;
    const fs::path own = root / "own/Paper Lanterns";
    write_file(own / "PS3_GAME/PARAM.SFO", ps3_sfo("NPUB99004", "Paper Lanterns"));
    EXPECT_EQ(library::scan_game_folder(emulator, {own.string(), "", "ps5sx3"}, &more), 1);
    ASSERT_EQ(more.size(), 1u);
    EXPECT_EQ(more[0].name, "Paper Lanterns");
    fs::remove_all(root);
}

// An invented Games on Demand (0x7000) or Arcade (0xD0000) package: the
// STFS header's magic, content type, title ID and English display name.
std::string stfs(std::uint32_t type, std::uint32_t title_id, const std::string &name)
{
    std::string head(library::kStfsHead + 64, '\0');
    head.replace(0, 4, "LIVE");
    const auto put32 = [&](std::size_t at, std::uint32_t value)
    {
        for (int i = 0; i < 4; ++i)
            head[at + static_cast<std::size_t>(i)] = static_cast<char>(value >> (24 - 8 * i));
    };
    put32(0x344, type);
    put32(0x360, title_id);
    for (std::size_t i = 0; i < name.size(); ++i)
        head[0x411 + 2 * i + 1] = name[i];
    return head;
}

// Digital games (issue #20): Xbox 360 Games on Demand and Arcade packages,
// in a folder of their title ID or one named for the game around it, and
// Wii downloads (.wad) for Porpoise, which have no disc header.
TEST(Emulators, ListsDigitalXbox360AndWiiGames)
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "hui-digital";
    fs::remove_all(root);
    const fs::path x360_root = root / "PPSA50011";
    const fs::path roms = x360_root / "assets/roms";
    write_file(roms / "Lantern Sea/545407E1/00007000/0123456789ABCDEF0123456789ABCDEF01234567",
               stfs(0x7000u, 0x545407e1u, "Lantern Sea"));
    write_file(roms / "Lantern Sea/cover.jpg", "jpg");
    write_file(roms / "584109AA/000D0000/FEDCBA9876543210FEDCBA9876543210FEDCBA98",
               stfs(0xD0000u, 0x584109aau, "Pocket Comet"));
    // A saved game's package (content type 1) is no game.
    write_file(roms / "4D530001/00000001/AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA",
               stfs(0x1u, 0x4d530001u, "Save"));
    const fs::path porpoise = root / "PPSA90130";
    write_file(porpoise / "porpoise/games/Garden Bells (Channel).wad", std::string(64, 'w'));

    const std::vector<library::Title> titles = {
        app_title("PPSA50011", "PS5X360", x360_root.string()),
        app_title("PPSA90130", "Porpoise (DolphinPS5)", porpoise.string()),
    };
    std::vector<library::Title> found;
    library::Emulator emulator = library::scan_emulators(titles, {}, &found);
    const library::Title *comet = nullptr;
    const library::Title *lantern = nullptr;
    const library::Title *bells = nullptr;
    for (const library::Title &rom : found)
    {
        if (rom.name == "Pocket Comet")
            comet = &rom;
        if (rom.name == "Lantern Sea")
            lantern = &rom;
        if (rom.name == "Garden Bells")
            bells = &rom;
    }
    ASSERT_EQ(found.size(), 3u);
    ASSERT_NE(comet, nullptr);
    ASSERT_NE(lantern, nullptr);
    ASSERT_NE(bells, nullptr);
    EXPECT_EQ(lantern->system, "Microsoft - Xbox 360");
    EXPECT_EQ(lantern->icon, (roms / "Lantern Sea/cover.jpg").string());
    EXPECT_EQ(library::cover_id(*lantern), "545407E1");
    EXPECT_EQ(library::cover_id(*comet), "584109AA");
    // PS5X360 is handed the package as it is handed a disc.
    const std::vector<library::Player> players = library::players_for(emulator, *comet);
    ASSERT_EQ(players.size(), 1u);
    EXPECT_EQ(players[0].key, "ps5x360");
    EXPECT_EQ(library::game_arguments(players[0].rom),
              "/app0/assets/roms/584109AA/000D0000/FEDCBA9876543210FEDCBA9876543210FEDCBA98\n");

    EXPECT_EQ(bells->system, "Nintendo - Wii");
    ASSERT_EQ(library::players_for(emulator, *bells).size(), 1u);
    EXPECT_EQ(library::players_for(emulator, *bells)[0].key, "porpoise");

    std::string id;
    std::string name;
    EXPECT_FALSE(library::stfs_package("LIVE", &id, &name));
    EXPECT_FALSE(library::stfs_package(std::string(library::kStfsHead, '\0'), &id, &name));
    fs::remove_all(root);
}

// A PS3 disc or an Xbox 360 package that names itself in letters ORION cannot
// show goes by its folder's name.
TEST(Emulators, TakesTheFoldersNameWhereTheGamesCannotBeRead)
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "hui-far-names";
    fs::remove_all(root);
    write_file(root / "ps3/Star Garden [BLJM99005]/PS3_GAME/PARAM.SFO",
               ps3_sfo("BLJM99005", "星の庭"));
    std::string package = stfs(0xD0000u, 0x584109abu, "");
    package.replace(0x411, 6, "\x66\x1F\x30\x6E\x5E\xAD"); // the same in UTF-16
    write_file(root / "x360/Star Garden 2/584109AB/000D0000/FEDCBA9876543210FEDCBA9876543210",
               package);
    library::Emulator emulator;
    std::vector<library::Title> found;
    for (const auto &[key, folder] : {std::pair("ps5sx3", "ps3"), std::pair("ps5x360", "x360")})
    {
        library::EmulatorApp app;
        app.key = key;
        app.title_id = std::string("PPSA9900") + std::to_string(emulator.apps.size());
        emulator.apps.push_back(app);
        EXPECT_EQ(library::scan_game_folder(emulator, {(root / folder).string(), "", key}, &found),
                  1);
    }
    ASSERT_EQ(found.size(), 2u);
    EXPECT_EQ(found[0].name, "Star Garden");
    EXPECT_EQ(found[0].serial, "BLJM99005");
    EXPECT_EQ(found[1].name, "Star Garden 2");
    fs::remove_all(root);
}

// A digital Xbox 360 game is a package, a file with no extension: a dot in
// the name of a folder it is in is not one, and the game keeps the emulator
// that plays it and the ID its box art is found by.
TEST(Emulators, ADotInAFoldersNameIsNoExtension)
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "hui-dotted";
    fs::remove_all(root);
    const fs::path x360_root = root / "PPSA50011";
    write_file(x360_root / "assets/roms/Mr. Lantern/584109AA/000D0000/"
                           "FEDCBA9876543210FEDCBA9876543210FEDCBA98",
               stfs(0xD0000u, 0x584109aau, "Pocket Comet"));
    std::vector<library::Title> found;
    const library::Emulator emulator = library::scan_emulators(
        {app_title("PPSA50011", "PS5X360", x360_root.string())}, {}, &found);
    ASSERT_EQ(found.size(), 1u);
    EXPECT_EQ(found[0].name, "Pocket Comet");
    EXPECT_EQ(library::xbox360_title_id(found[0].path), "584109AA");
    EXPECT_EQ(library::cover_id(found[0]), "584109AA");
    const std::vector<library::Player> players = library::players_for(emulator, found[0]);
    ASSERT_EQ(players.size(), 1u);
    EXPECT_EQ(players[0].key, "ps5x360");
    fs::remove_all(root);
}

// ProsperoEden's Switch UI (PPSA99186) beside the original (PPSA99008): each
// is ProsperoEden by its title ID whatever its tile is called, installed as
// a package or kept as a folder; RetroArch still wants its folder.
TEST(Emulators, KnowsEmulatorsByTheirTitleIds)
{
    library::Title ui = app_title("PPSA99186", "Switch UI", "");
    ui.source = library::Source::installed;
    EXPECT_EQ(library::emulator_key(ui), "eden");
    library::Title original = app_title("PPSA99008", "My Switch", "/data/homebrew/PPSA99008");
    EXPECT_EQ(library::emulator_key(original), "eden");
    library::Title named = app_title("PPSA12345", "ProsperoEden Switch UI", "");
    named.source = library::Source::installed;
    EXPECT_EQ(library::emulator_key(named), "eden");
    library::Title game = app_title("PPSA01325", "Quiet Bay", "");
    game.source = library::Source::installed;
    EXPECT_EQ(library::emulator_key(game), "");
    library::Title image = app_title("PPSA99186", "ProsperoEden", "/mnt/usb0/eden.ffpkg");
    image.source = library::Source::image;
    EXPECT_EQ(library::emulator_key(image), "");
    // Every one of them under a name of the player's, and with none that
    // could be read.
    const std::vector<std::array<std::string, 3>> renamed = {
        {"PPSA99016", "Eden", "eden"},
        {"PPSA99017", "DarkEden", "eden"},
        {"PPSA99764", "My GameCube", "porpoise"},
        {"PPSA99203", "PS2", "ps5sx2"},
        {"PPSA99248", "PlayStation", "psswanstation"},
        {"PPSA99360", "Wii U Emulator", "ecam"},
        {"PPSA50011", "Xbox 360", "ps5x360"},
        {"PPSA50011", "Emulation", "ps5x360"},
        {"PPSA99021", "Switch 2", "mariachii"},
        {"PPSA98515", "My Nintendo", "eglantine"},
    };
    for (const auto &[id, name, key] : renamed)
    {
        EXPECT_EQ(library::emulator_key(app_title(id, name, "/data/homebrew/" + id)), key) << name;
        EXPECT_EQ(library::emulator_key(app_title(id, "", "/data/homebrew/" + id)), key) << id;
        EXPECT_EQ(library::emulator_key(app_title(id, id, "/data/homebrew/" + id)), key) << id;
        // The name of another one is that one's.
        EXPECT_EQ(library::emulator_key(app_title(id, "PS5SX3", "/data/homebrew/" + id)), "ps5sx3");
    }
    // Named in ORION, and looked for again while it is open: the title has the
    // player's name then, and beside it the one it came with.
    library::Title mine = app_title("PPSA91300", "Mariachii", "/data/homebrew/PPSA91300");
    mine.own_name = std::exchange(mine.name, "Aunt Ada's games");
    EXPECT_EQ(library::emulator_key(mine), "mariachii");
    library::Title retro = retroarch();
    retro.own_name = std::exchange(retro.name, "Aunt Ada's games");
    EXPECT_EQ(library::emulator_key(retro), "retroarch");
    library::Title nothing = app_title("PPSA91301", "Quiet Bay", "/data/homebrew/PPSA91301");
    nothing.own_name = std::exchange(nothing.name, "RetroArch and Mariachii");
    EXPECT_EQ(library::emulator_key(nothing), "");
}

// Homebrew takes the title ID it likes, and a console keeps one title of each:
// a game with an emulator's was taken for it, listed no more, and handed the
// emulator's games. So were games whose names have an emulator's in them.
TEST(Emulators, TakesNoGameForAnEmulator)
{
    const std::vector<std::pair<std::string, std::string>> games = {
        {"PPSA99203", "Stone Garden"},   {"PPSA99008", "Stone Garden"},
        {"PPSA99764", "Stone Garden"},   {"PPSA99248", "Stone Garden"},
        {"PPSA99360", "Stone Garden"},   {"PPSA50011", "Stone Garden"},
        {"PPSA01325", "What We Became"}, {"PPSA99203", "What We Became"},
        {"CUSA01325", "Dolphin Cove"},   {"PPSA91300", "The Dolphin PS5"},
        {"PPSA91300", "Dolphins"},       {"CUSA01325", "Xenia and the Sea"},
    };
    for (const auto &[id, name] : games)
        EXPECT_EQ(library::emulator_key(app_title(id, name, "/data/homebrew/" + id)), "") << name;
    // The builds of those emulators are still known.
    EXPECT_EQ(library::emulator_key(app_title("PPSA91300", "Dolphin", "/data/a")), "porpoise");
    EXPECT_EQ(library::emulator_key(app_title("PPSA91300", "DolphinPS5", "/data/a")), "porpoise");
    EXPECT_EQ(library::emulator_key(app_title("PPSA91300", "Dolphin Emulator", "/data/a")),
              "porpoise");
    EXPECT_EQ(library::emulator_key(app_title("PPSA91300", "Xenia Canary", "/data/a")), "ps5x360");
    EXPECT_EQ(library::emulator_key(app_title("PPSA91300", "PS5ECAM", "/data/a")), "ecam");

    // The discs of an emulator that is not there are not that game's.
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "hui-no-emulator";
    fs::remove_all(root);
    write_file(root / "usb0/PS2/Paper Tiger (USA).iso", std::string(1024, '\0'));
    std::vector<library::Title> roms;
    const std::vector<library::Title> titles = {
        app_title("PPSA99203", "Stone Garden", (root / "PPSA99203").string())};
    EXPECT_TRUE(library::scan_emulators(titles, {}, &roms, root.string()).apps.empty());
    EXPECT_TRUE(roms.empty());
    // They are PS5SX2's, which has the same title ID.
    const std::vector<library::Title> with = {
        app_title("PPSA99203", "PS5SX2", (root / "PPSA99203").string())};
    EXPECT_EQ(library::scan_emulators(with, {}, &roms, root.string()).apps.size(), 1u);
    ASSERT_EQ(roms.size(), 1u);
    EXPECT_EQ(roms[0].name, "Paper Tiger");
    fs::remove_all(root);
}

// PS5SX3's home-screen tiles for a game are copies of it under a title ID
// each: they are that game, and not the emulator its games start in.
TEST(Emulators, TakesNoTileOfPS5SX3ForPS5SX3)
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "hui-ps5sx3-tiles";
    fs::remove_all(root);
    write_file(root / "PPSA99341/PS5SX3Helper.elf", "elf");
    write_file(root / "PPSA99341/ps5sx3-game-tile.txt", "tile");
    write_file(root / "PPSA99342/ps5sx3-disc-tile.txt", "tile");
    write_file(root / "PPSA99303/PS5SX3Helper.elf", "elf");
    const auto key = [&](const char *id, const char *name)
    { return library::emulator_key(app_title(id, name, (root / id).string())); };
    EXPECT_EQ(key("PPSA99341", "Glass Harbor"), "");
    EXPECT_EQ(key("PPSA99342", "PS5SX3 Disc"), "");
    EXPECT_EQ(key("PPSA99303", "My PS3"), "ps5sx3");
    fs::remove_all(root);
}

// Game Boy games share the Game Boy Color's tab, each keeping its own system
// (its box art is the Game Boy's).
TEST(Emulators, PutsGameBoyGamesOnTheColorsTab)
{
    std::vector<library::Title> roms;
    library::Emulator emulator = library::scan_retroarch(retroarch(), &roms);
    const std::size_t before = roms.size();
    const std::string playlist = R"json({"items": [
        {"path": "/mnt/usb9/gbc/Lantern Night (U).gb", "label": "Lantern Night",
         "db_name": "Nintendo - Game Boy.lpl"},
        {"path": "/mnt/usb9/gbc/Comet Post (U).gbc", "label": "Comet Post",
         "db_name": "Nintendo - Game Boy Color.lpl"}]})json";
    EXPECT_EQ(library::read_retroarch_playlist(emulator, playlist, "usb9.lpl", &roms), 2);
    ASSERT_EQ(roms.size(), before + 2u);
    // Sorted by name: Comet Post, then Lantern Night.
    EXPECT_EQ(roms[before].system, "Nintendo - Game Boy Color");
    EXPECT_EQ(roms[before + 1].system, "Nintendo - Game Boy");
    int shelves = 0;
    for (const library::System &system : emulator.systems)
    {
        EXPECT_NE(system.name, "Nintendo - Game Boy");
        if (system.name == "Nintendo - Game Boy Color")
        {
            ++shelves;
            EXPECT_EQ(system.short_name, "GBC");
            EXPECT_EQ(system.games, 2);
        }
    }
    EXPECT_EQ(shelves, 1);
    EXPECT_EQ(library::shelf_system("Nintendo - Game Boy"), "Nintendo - Game Boy Color");
    EXPECT_EQ(library::shelf_system("Nintendo - Game Boy Advance"), "Nintendo - Game Boy Advance");
    EXPECT_EQ(library::short_system_name("Nintendo - GameCube"), "NGC");
}

// A game that is a folder is deleted with it, and PS5-ECAM's list names it
// still. It was taken for one on a drive that is not plugged in, and came back
// at every start.
TEST(Emulators, AGameWhoseFolderWasDeletedIsNotListed)
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "hui-ecam-gone";
    fs::remove_all(root);
    const fs::path drives = root / "mnt";
    write_file(drives / "usb0/wiiu/Reef/code/reef.rpx", "rpx");
    write_file(drives / "usb0/wiiu/Half/content/left.bin", "deleted in part");
    fs::create_directories(drives / "usb1"); // a slot no drive is at
    library::Emulator emulator;
    library::EmulatorApp ecam;
    ecam.key = "ecam";
    ecam.name = "PS5-ECAM";
    ecam.title_id = "PPSA90140";
    emulator.apps.push_back(ecam);
    const auto listed = [&](const char *path)
    {
        std::vector<library::Title> roms;
        library::read_ecam_library(emulator,
                                   R"({"wiiu": [{"name": "Moss", "path": ")" +
                                       (drives / path).string() + R"("}]})",
                                   "/nowhere", &roms, drives.string());
        return roms.size() == 1;
    };
    EXPECT_TRUE(listed("usb0/wiiu/Reef/code/reef.rpx"));
    for (const char *gone : {"usb0/wiiu/Moss/code/moss.rpx", "usb0/wiiu/Moss/title.tmd",
                             "usb0/wiiu/Half/code/half.rpx", "usb0/Moss/code/moss.rpx",
                             "usb0/wiiu/Reef/code/other.rpx", "usb0/wiiu/Moss.wua"})
        EXPECT_FALSE(listed(gone)) << gone;
    // On a drive that is not plugged in, or whose place another took.
    for (const char *away :
         {"usb1/wiiu/Moss/code/moss.rpx", "usb1/Moss/code/moss.rpx", "usb2/wiiu/Moss/title.tmd",
          "usb0/cemu/Moss/code/moss.rpx", "usb0/cemu/Moss.wua"})
        EXPECT_TRUE(listed(away)) << away;
    fs::remove_all(root);
}

// PS5-ECAM's own list: its games with the covers it downloaded (the box by
// the GameTDB ID, else the icon by the title ID), a deleted game left out, a
// game RetroArch listed first given PS5-ECAM's cover. Then a folder of its
// with a game it has not listed yet.
TEST(Emulators, ListsPs5EcamsGamesWithItsCovers)
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "hui-ecam";
    fs::remove_all(root);
    const fs::path data = root / "ps5cemu";
    const fs::path drive = root / "drive";
    write_file(data / "covers/boxart/wiiu/AQBE01.tga", "tga");
    write_file(data / "covers/0005000010aaaa00.tga", "icon");
    write_file(data / "covers/0005000010bbbb00.tga", "icon");
    write_file(data / "covers/boxart/ds/AMGE.tga", "tga");
    const fs::path bay = drive / "wiiu/Quiet Bay [0005000010AAAA00]/title.tmd";
    const fs::path tower = drive / "wiiu/Paper Tower [0005000010BBBB00]/title.tmd";
    const fs::path moon = drive / "switch/Moon Garden [0100AAAA00000000][v0][US].xci";
    const fs::path lantern = drive / "switch/Lantern Night (USA).nsp";
    const fs::path comet = drive / "nds/Comet Post (USA).zip";
    write_file(bay, "tmd");
    write_file(tower, "tmd");
    write_file(moon, "xci");
    write_file(lantern, "nsp");
    write_file(comet, "zip");
    write_file(drive / "switch/notes.txt", "not a game");

    library::Emulator emulator;
    library::EmulatorApp ecam;
    ecam.key = "ecam";
    ecam.name = "PS5-ECAM";
    ecam.title_id = "PPSA90140";
    ecam.root = (root / "PPSA90140").string();
    ecam.starts_games = true;
    emulator.apps.push_back(ecam);
    EXPECT_EQ(library::emulator_key(app_title("PPSA90140", "PS5-ECAM", ecam.root)), "ecam");

    // RetroArch's DS game, listed first, with no picture.
    std::vector<library::Title> roms(1);
    roms[0].id = library::rom_id(comet.string());
    roms[0].rom = comet.string();
    roms[0].path = comet.string();
    roms[0].system = "Nintendo - Nintendo DS";
    const auto item = [](const std::string &title_id, const std::string &name, const fs::path &path,
                         const std::string &game_id)
    {
        return R"({"titleId": ")" + title_id + R"(", "name": ")" + name + R"(", "path": ")" +
               path.string() + R"(", "gameId": ")" + game_id + R"("})";
    };
    const std::string text =
        R"({"version": 1, "wiiu": [)" + item("0005000010aaaa00", "Quiet Bay", bay, "AQBE01") + "," +
        item("0005000010bbbb00", "Paper Tower", tower, "") + R"(], "3ds": [], "ds": [)" +
        item("d500aaaa45414141", "Comet Post", comet, "AMGE") + R"(], "switch": [)" +
        item("0100aaaa00000000", "Moon Garden", moon, "") + "," +
        item("0100bbbb00000000", "Gone", drive / "switch/Gone.xci", "") + "," +
        item("0100cccc00000000", "Far Away", "/mnt/usb7/switch/Far Away.xci", "") + "]}";
    EXPECT_EQ(library::read_ecam_library(emulator, text, data.string(), &roms), 4);
    EXPECT_EQ(library::read_ecam_library(emulator, "not json", data.string(), &roms), 0);
    EXPECT_EQ(emulator.apps.front().games, 4);

    const auto find = [&](const std::string &name) -> const library::Title *
    {
        for (const library::Title &rom : roms)
        {
            if (rom.name == name)
                return &rom;
        }
        return nullptr;
    };
    const library::Title *quiet = find("Quiet Bay");
    ASSERT_NE(quiet, nullptr);
    EXPECT_EQ(quiet->system, "Nintendo - Wii U");
    EXPECT_EQ(quiet->rom, bay.string());
    EXPECT_EQ(quiet->launcher, "PPSA90140");
    EXPECT_EQ(quiet->icon, (data / "covers/boxart/wiiu/AQBE01.tga").string());
    EXPECT_EQ(quiet->serial, "AQBE01"); // its box art can be fetched by it

    // The console's titles show the sharper picture ORION saved, never a game.
    {
        const fs::path icons = root / "icons";
        write_file(icons / "PPSA90150.png", "png");
        write_file(icons / "rom-000000000099.png", "png");
        library::Library shelf;
        shelf.titles.resize(3);
        shelf.titles[0].id = "PPSA90150";
        shelf.titles[0].icon = "/data/shadowmount/icon-cache/PPSA90150-128-1-1.png";
        shelf.titles[1].id = "PPSA90151"; // nothing saved
        shelf.titles[1].icon = "/kept.png";
        shelf.titles[2].id = "rom-000000000099";
        shelf.titles[2].system = "Nintendo - Wii U";
        EXPECT_EQ(library::prefer_saved_icons(shelf, icons.string()), 1);
        EXPECT_EQ(shelf.titles[0].icon, (icons / "PPSA90150.png").string());
        EXPECT_EQ(shelf.titles[1].icon, "/kept.png");
        EXPECT_EQ(shelf.titles[2].icon, "");
    }
    ASSERT_NE(find("Paper Tower"), nullptr);
    EXPECT_EQ(find("Paper Tower")->icon, (data / "covers/0005000010bbbb00.tga").string());
    ASSERT_NE(find("Moon Garden"), nullptr);
    EXPECT_EQ(find("Moon Garden")->system, "Nintendo - Switch");
    EXPECT_EQ(find("Moon Garden")->icon, "");
    EXPECT_EQ(find("Gone"), nullptr);     // its folder is there, the file is not
    ASSERT_NE(find("Far Away"), nullptr); // on a drive not plugged in
    EXPECT_EQ(roms[0].icon, (data / "covers/boxart/ds/AMGE.tga").string());
    EXPECT_EQ(library::short_system_name("Nintendo - Wii U"), "Wii U");

    // Its Switch folder: the game it has not listed yet joins, Moon Garden
    // is not listed twice and the text file is no game.
    EXPECT_EQ(library::scan_game_folder(emulator, {(drive / "switch").string(), "", "ecam"}, &roms),
              1);
    ASSERT_NE(find("Lantern Night"), nullptr);
    EXPECT_EQ(find("Lantern Night")->system, "Nintendo - Switch");
    // A Wii U game kept as NUS files is its folder, named for the folder.
    library::Emulator fresh;
    fresh.apps.push_back(ecam);
    std::vector<library::Title> found;
    EXPECT_EQ(library::scan_game_folder(fresh, {(drive / "wiiu").string(), "", "ecam"}, &found), 2);
    ASSERT_EQ(found.size(), 2u);
    EXPECT_EQ(found[0].name, "Paper Tower");
    EXPECT_EQ(found[0].rom, tower.string());
    EXPECT_EQ(found[0].system, "Nintendo - Wii U");

    // It starts them as Porpoise does, and plays RetroArch's DS game too.
    const std::vector<library::Player> players = library::players_for(emulator, *quiet);
    ASSERT_EQ(players.size(), 1u);
    EXPECT_EQ(players[0].key, "ecam");
    EXPECT_EQ(players[0].rom, bay.string());
    ASSERT_EQ(library::players_for(emulator, roms[0]).size(), 1u);
    EXPECT_EQ(library::players_for(emulator, roms[0])[0].key, "ecam");
    fs::remove_all(root);
}

} // namespace
} // namespace hui
