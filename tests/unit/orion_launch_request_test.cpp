// ORION Media Center - Tests: the request each kind of title sends the launch helper.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/launch_request.hpp"

#include "core/i18n.hpp"
#include "core/save_file.hpp"
#include "library/library.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace
{

using hui::library::EmulatorApp;
using hui::orion::launch_request;
using hui::orion::LaunchWish;

// An emulator as the scan finds it: what the prefs call it, the title that
// starts it and its folder.
EmulatorApp emulator(const char *key, const char *title_id, const std::string &root)
{
    EmulatorApp app;
    app.key = key;
    app.title_id = title_id;
    app.root = root;
    return app;
}

// A game asked for from ORION's folder, with nothing wanted around the start.
LaunchWish game(const EmulatorApp *app, const char *rom)
{
    LaunchWish wish;
    wish.title_id = "rom-0123456789ab";
    wish.title_name = "Amber Vault";
    wish.app = app;
    wish.rom = rom;
    wish.state_dir = "/data/orion";
    return wish;
}

// A console title is started by its ID. Its name goes along for the message
// when the system refuses it; a title without one is called by its ID there.
TEST(OrionLaunchRequest, AConsoleTitleIsStartedByItsId)
{
    LaunchWish wish;
    wish.title_id = "PPSA90108";
    wish.title_name = "Ciel Ouvert";
    wish.state_dir = "/data/orion";
    EXPECT_EQ(launch_request(wish), "PPSA90108\n@name Ciel Ouvert\n");
    wish.title_name.clear();
    EXPECT_EQ(launch_request(wish), "PPSA90108\n");
}

// RetroArch's launcher reads args.txt and test-run.txt in its own folder:
// the helper installs the ones ORION staged. The game's path is in args.txt,
// not in the request.
TEST(OrionLaunchRequest, RetroArchIsToldThroughTwoFilesTheHelperInstalls)
{
    const EmulatorApp app = emulator("retroarch", "PPSA91001", "/data/retroarch");
    const std::string request = launch_request(game(&app, "/data/roms/gba/Amber Vault.gba"));
    EXPECT_EQ(request, "PPSA91001\n"
                       "@install /data/orion/retroarch-args.txt\t/data/retroarch/args.txt\n"
                       "@install /data/orion/retroarch-test-run.txt\t/data/retroarch/test-run.txt\n"
                       "@name Amber Vault\n");
    EXPECT_EQ(request.find("Amber Vault.gba"), std::string::npos);
    EXPECT_EQ(hui::orion::staged_retroarch_args("/data/orion"), "/data/orion/retroarch-args.txt");
    EXPECT_EQ(hui::orion::staged_retroarch_test_run("/data/orion"),
              "/data/orion/retroarch-test-run.txt");
}

// The emulators that take a disc on their command line, as their own tiles
// give it: the title ID as the program's name, --rom, the disc. Each an
// argument a line.
TEST(OrionLaunchRequest, ADiscGoesOnTheCommandLineOfTheEmulatorsThatTakeOne)
{
    for (const char *key : {"porpoise", "ecam", "psswanstation", "eden", "eglantine"})
    {
        const EmulatorApp app = emulator(key, "PPSA91002", "/data/discs");
        EXPECT_EQ(launch_request(game(&app, "/mnt/usb0/games/Amber Vault.iso")),
                  "PPSA91002\nPPSA91002\n--rom\n/mnt/usb0/games/Amber Vault.iso\n"
                  "@name Amber Vault\n")
            << key;
        // ORION comes back when the game closes: they are told to close with it.
        LaunchWish back = game(&app, "/mnt/usb0/games/Amber Vault.iso");
        back.return_on_close = true;
        EXPECT_EQ(
            launch_request(back),
            "PPSA91002\nPPSA91002\n--rom\n/mnt/usb0/games/Amber Vault.iso\n--exit-after-game\n"
            "@name Amber Vault\n")
            << key;
    }
}

// PS5X360 takes its first argument for the game, with no name before it.
TEST(OrionLaunchRequest, AnXbox360GameIsTheFirstArgument)
{
    const EmulatorApp app = emulator("ps5x360", "PPSA91003", "/data/x360");
    EXPECT_EQ(launch_request(game(&app, "/data/xbox360/Amber Vault/default.xex")),
              "PPSA91003\n/data/xbox360/Amber Vault/default.xex\n@name Amber Vault\n");
}

// PS5SX2, PS5SX3 and Mariachii start the game named in a note in their data
// folders, which only the helper can write.
TEST(OrionLaunchRequest, SomeAreToldTheGameInANoteTheHelperInstalls)
{
    for (const auto &[key, place] :
         {std::pair("ps5sx2", "/data/PCSX2/logs/disc-launch.txt"),
          std::pair("ps5sx3", "/mnt/usb1/PS5SX3/rpcs3/logs/disc-launch.txt"),
          std::pair("mariachii", "/data/mariachii/launch.txt")})
    {
        EmulatorApp app = emulator(key, "PPSA91004", "/data/homebrew/PPSA91004");
        app.data = "/mnt/usb1/PS5SX3/rpcs3";
        LaunchWish wish = game(&app, "/data/games/Amber Vault.iso");
        wish.note = "/data/games/Amber Vault.iso\n";
        const std::string staged = "/data/orion/" + std::string(key) + "-launch.txt";
        EXPECT_EQ(launch_request(wish),
                  "PPSA91004\n@install " + staged + "\t" + place + "\n@name Amber Vault\n");
        EXPECT_EQ(hui::orion::staged_note("/data/orion", app), staged);
    }
}

// An emulator ORION cannot hand a game to, or not this one, is opened, and the
// game picked there: nothing but its title ID, and the game's name for the
// messages.
TEST(OrionLaunchRequest, AnyOtherEmulatorIsOnlyOpened)
{
    for (const char *key : {"ps5sx3", "mariachii", "an-emulator-of-next-year"})
    {
        const EmulatorApp app = emulator(key, "PPSA91005", "/data/other");
        EXPECT_EQ(launch_request(game(&app, "/data/other/games/Amber Vault")),
                  "PPSA91005\n@name Amber Vault\n")
            << key;
    }
}

// A console that went off during a game has the emulator's files as ORION
// changed them for that start. The helper leaves a word beside each, and ORION
// asks for them to be put back as it opens. Without that, nothing is asked.
TEST(OrionLaunchRequest, WhatAStartLeftChangedIsAskedBack)
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "hui-put-back";
    fs::remove_all(root);
    const auto put = [&root](const std::string &name)
    {
        fs::create_directories((root / name).parent_path());
        ASSERT_TRUE(hui::save::write_atomic((root / name).string(), "x").empty());
    };
    std::vector<EmulatorApp> apps = {
        emulator("retroarch", "PPSA91001", (root / "RetroArch").string()),
        emulator("porpoise", "PPSA91002", (root / "Porpoise").string()),
        emulator("ps5sx3", "PPSA91003", (root / "PS5SX3").string())};
    apps[2].data = (root / "drive/rpcs3").string();
    const auto asked = [&apps]() { return hui::orion::put_back_request(apps, "/data/orion"); };
    put("RetroArch/args.txt");
    put("RetroArch/test-run.txt");
    put("Porpoise/args.txt.orion-backup"); // none of its files is ever changed
    put("drive/rpcs3/logs/disc-launch.txt");
    EXPECT_EQ(asked(), "");
    put("RetroArch/args.txt.orion-backup");
    put("RetroArch/test-run.txt.orion-absent");
    put("RetroArch/orion-continue.cfg.orion-absent");
    put("drive/rpcs3/logs/disc-launch.txt.orion-absent");
    const std::string retroarch = (root / "RetroArch").string();
    EXPECT_EQ(asked(), "@put-back /data/orion/retroarch-args.txt\t" + retroarch +
                           "/args.txt\n@put-back /data/orion/retroarch-test-run.txt\t" + retroarch +
                           "/test-run.txt\n@put-back /data/orion/retroarch-continue.cfg\t" +
                           retroarch +
                           "/orion-continue.cfg\n@put-back /data/orion/ps5sx3-launch.txt\t" +
                           (root / "drive/rpcs3/logs/disc-launch.txt").string() + "\n");
    EXPECT_EQ(hui::orion::put_back_request({}, "/data/orion"), "");
    fs::remove_all(root);
}

// Coming back to ORION: asked for only when the player wants it and ORION
// knows its own title ID. The notice names the game, on one line whatever
// its name holds.
TEST(OrionLaunchRequest, ComingBackIsAskedForWhenWantedAndPossible)
{
    LaunchWish wish;
    wish.title_id = "PPSA90108";
    wish.title_name = "Ciel\nOuvert\tII";
    wish.state_dir = "/data/orion";
    wish.return_on_close = true;
    const std::string alone = "PPSA90108\n@name Ciel Ouvert II\n";
    EXPECT_EQ(launch_request(wish), alone); // its own ID is not known
    wish.self = "PPSA99062";
    EXPECT_EQ(launch_request(wish),
              alone + "@return PPSA99062\n"
                      "@notify Close Ciel Ouvert II from the PS button menu to return to ORION\n");
    wish.return_on_close = false;
    EXPECT_EQ(launch_request(wish), alone);
}

// The notice is read on the console, over the game: in the language in use,
// on one line whatever a language file has there.
TEST(OrionLaunchRequest, TheNoticeIsInTheLanguageInUse)
{
    LaunchWish wish;
    wish.title_id = "PPSA90108";
    wish.title_name = "Ciel Ouvert";
    wish.return_on_close = true;
    wish.self = "PPSA99062";
    hui::i18n::Language own;
    own.code = "xx";
    own.strings["Close {0} from the PS button menu to return to ORION"] = "ORION?\n{0} zu!";
    hui::i18n::use(&own);
    const std::string request = launch_request(wish);
    hui::i18n::use(nullptr);
    EXPECT_EQ(request, "PPSA90108\n@name Ciel Ouvert\n@return PPSA99062\n"
                       "@notify ORION? Ciel Ouvert zu!\n");
}

// Play time is recorded under the game's own ID, not its emulator's, in
// ORION's folder as the helper sees it; with no such folder, not at all.
TEST(OrionLaunchRequest, PlayTimeIsRecordedUnderTheGame)
{
    const EmulatorApp app = emulator("retroarch", "PPSA91001", "/data/retroarch");
    LaunchWish wish = game(&app, "/data/roms/gba/Amber Vault.gba");
    wish.self_path = "/data/homebrew/PPSA99062";
    const std::string request = launch_request(wish);
    const std::string record = "@record rom-0123456789ab\t/data/homebrew/PPSA99062/play-log.txt\n";
    ASSERT_GE(request.size(), record.size());
    EXPECT_EQ(request.substr(request.size() - record.size()), record);
    // Everything wanted at once: the start, coming back, then the record.
    wish.return_on_close = true;
    wish.self = "PPSA99062";
    EXPECT_EQ(launch_request(wish),
              "PPSA91001\n"
              "@install /data/orion/retroarch-args.txt\t/data/retroarch/args.txt\n"
              "@install /data/orion/retroarch-test-run.txt\t/data/retroarch/test-run.txt\n"
              "@name Amber Vault\n"
              "@return PPSA99062\n"
              "@notify Close Amber Vault from the PS button menu to return to ORION\n" +
                  record);
    // Every line ends: the helper reads the request a line at a time.
    EXPECT_EQ(request.back(), '\n');
    EXPECT_EQ(std::count(request.begin(), request.end(), '\n'), 5);
}

} // namespace
