// ORION Media Center - Tests: the request each kind of title sends the launch helper.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/launch_request.hpp"

#include "library/library.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <string>

namespace
{

using hui::library::EmulatorApp;
using hui::orion::launch_request;
using hui::orion::LaunchWish;

// An emulator as the scan finds it: what the prefs call it, the title that
// starts it and its folder.
EmulatorApp emulator(const char *key, const char *title_id, const char *root)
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

// A console title is started by its ID, and by nothing else.
TEST(OrionLaunchRequest, AConsoleTitleIsStartedByItsId)
{
    LaunchWish wish;
    wish.title_id = "PPSA90108";
    wish.title_name = "Ciel Ouvert";
    wish.state_dir = "/data/orion";
    EXPECT_EQ(launch_request(wish), "PPSA90108\n");
}

// RetroArch's launcher reads args.txt and test-run.txt in its own folder:
// the helper installs the ones ORION staged. The game's path is in args.txt,
// not in the request.
TEST(OrionLaunchRequest, RetroArchIsToldThroughTwoFilesTheHelperInstalls)
{
    const EmulatorApp app = emulator("retroarch", "PPSA91001", "/data/retroarch");
    const std::string request = launch_request(game(&app, "/data/roms/gba/Amber Vault.gba"));
    EXPECT_EQ(request,
              "PPSA91001\n"
              "@install /data/orion/retroarch-args.txt\t/data/retroarch/args.txt\n"
              "@install /data/orion/retroarch-test-run.txt\t/data/retroarch/test-run.txt\n");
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
    for (const char *key : {"porpoise", "ecam", "psswanstation", "eden"})
    {
        const EmulatorApp app = emulator(key, "PPSA91002", "/data/discs");
        EXPECT_EQ(launch_request(game(&app, "/mnt/usb0/games/Amber Vault.iso")),
                  "PPSA91002\nPPSA91002\n--rom\n/mnt/usb0/games/Amber Vault.iso\n")
            << key;
        // ORION comes back when the game closes: they are told to close with it.
        LaunchWish back = game(&app, "/mnt/usb0/games/Amber Vault.iso");
        back.return_on_close = true;
        EXPECT_EQ(
            launch_request(back),
            "PPSA91002\nPPSA91002\n--rom\n/mnt/usb0/games/Amber Vault.iso\n--exit-after-game\n")
            << key;
    }
}

// PS5X360 takes its first argument for the game, with no name before it.
TEST(OrionLaunchRequest, AnXbox360GameIsTheFirstArgument)
{
    const EmulatorApp app = emulator("ps5x360", "PPSA91003", "/data/x360");
    EXPECT_EQ(launch_request(game(&app, "/data/xbox360/Amber Vault/default.xex")),
              "PPSA91003\n/data/xbox360/Amber Vault/default.xex\n");
}

// PS5SX2 starts the disc named in a note in its own folder, which only the
// helper can write.
TEST(OrionLaunchRequest, APs2DiscIsNamedInANoteTheHelperInstalls)
{
    const EmulatorApp app = emulator("ps5sx2", "PPSA91004", "/data/PCSX2");
    const std::string request = launch_request(game(&app, "/data/PCSX2/games/Amber Vault.iso"));
    EXPECT_EQ(request,
              "PPSA91004\n"
              "@install /data/orion/ps5sx2-launch.txt\t/data/PCSX2/logs/disc-launch.txt\n");
    EXPECT_EQ(request.find("Amber Vault.iso"), std::string::npos);
    EXPECT_EQ(hui::orion::staged_ps5sx2_note("/data/orion"), "/data/orion/ps5sx2-launch.txt");
}

// An emulator ORION cannot hand a game to is opened, and the game picked
// there: nothing but its title ID.
TEST(OrionLaunchRequest, AnyOtherEmulatorIsOnlyOpened)
{
    for (const char *key : {"ps5sx3", "an-emulator-of-next-year"})
    {
        const EmulatorApp app = emulator(key, "PPSA91005", "/data/other");
        EXPECT_EQ(launch_request(game(&app, "/data/other/games/Amber Vault")), "PPSA91005\n")
            << key;
    }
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
    EXPECT_EQ(launch_request(wish), "PPSA90108\n"); // its own ID is not known
    wish.self = "PPSA99062";
    EXPECT_EQ(launch_request(wish),
              "PPSA90108\n@return PPSA99062\n"
              "@notify Close Ciel Ouvert II from the PS button menu to return to ORION\n");
    wish.return_on_close = false;
    EXPECT_EQ(launch_request(wish), "PPSA90108\n");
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
              "@return PPSA99062\n"
              "@notify Close Amber Vault from the PS button menu to return to ORION\n" +
                  record);
    // Every line ends: the helper reads the request a line at a time.
    EXPECT_EQ(request.back(), '\n');
    EXPECT_EQ(std::count(request.begin(), request.end(), '\n'), 4);
}

} // namespace
