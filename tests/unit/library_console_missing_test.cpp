// ORION Media Center - Tests: a game whose file is not there, chosen on a console.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "console_scenes.hpp"

#include "library/emulators.hpp"
#include "orion/prefs.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

namespace
{

using hui::Action;
using hui::Direction;
using hui::audio::Cue;

// RetroArch with a core for Amber Vault, which is on a USB drive: under a
// folder of the test's own, where the console's slots are, each an empty
// folder while no drive is in it.
class ConsoleMissing : public hui::testing::ConsoleScenes
{
  protected:
    void SetUp() override
    {
        ConsoleScenes::SetUp();
        install_retroarch();
        library_.drives_root = dir_ + "/console";
        for (int slot = 0; slot < 8; ++slot)
            std::filesystem::create_directories(slot_folder(slot));
        std::filesystem::create_directories(library_.drives_root + "/data");
        lives_at("/mnt/usb0/gba/Amber Vault.bin");
    }
    std::string slot_folder(int slot) const
    {
        return library_.drives_root + "/mnt/usb" + std::to_string(slot);
    }
    // Where the library has Amber Vault.
    void lives_at(const std::string &path)
    {
        hui::library::Title &amber = game("Amber Vault");
        amber.path = amber.rom = library_.drives_root + path;
    }
    // Its file, on the drive in this slot.
    void in_slot(int slot)
    {
        write(slot_folder(slot) + "/gba/Amber Vault.bin", "game");
    }
    // Another core that plays it: ORION asks which.
    void add_second_core()
    {
        hui::library::Core core = library_.emulator.cores[0];
        core.name = "VBA-M";
        core.file = "vbam_libretro.so";
        library_.emulator.cores.push_back(core);
        library_.emulator.systems[0].cores.push_back(core.file);
    }
    // Cross on the title in focus, and what that comes to within half a second.
    void start(hui::app::Concept &design)
    {
        listen();
        send(design, press(Action::confirm), 0.5f);
    }
    bool asks(hui::app::Concept &design)
    {
        return says(design, "The file of Amber Vault is not there");
    }
    // The game RetroArch's launcher is told to start, from its beginning: a
    // comment, "-L", the core and the game (Continue adds a config).
    std::string told() const
    {
        const std::vector<std::string> arguments = lines(read("retroarch-args.txt"));
        return arguments.size() == 4 ? arguments.back() : read("retroarch-args.txt");
    }
};

// Its drive is out: ORION says so and stays, where it closed for an emulator
// that found nothing. Circle leaves it at that. With the drive back in, the
// game starts as ever.
TEST_F(ConsoleMissing, AGameWhoseDriveIsOutIsAskedAbout)
{
    const std::string file = game("Amber Vault").path;
    auto design = show();
    started(*design);
    to_emulators(*design);
    start(*design);
    EXPECT_TRUE(heard(Cue::modal_open));
    EXPECT_TRUE(asks(*design)) << screen(*design);
    EXPECT_TRUE(mentions(*design, "Is its drive plugged in?")) << screen(*design);
    send(*design, press(Action::back));
    EXPECT_FALSE(asks(*design)) << screen(*design);
    send(*design, idle(), 5.0f);
    EXPECT_FALSE(heard(Cue::launch));
    EXPECT_EQ(starts(), 0);
    EXPECT_FALSE(context_.exit_requested);
    // Chosen again it asks again, and Cancel, where the question opens, is
    // no answer that starts it.
    start(*design);
    EXPECT_TRUE(asks(*design)) << screen(*design);
    send(*design, press(Action::confirm));
    EXPECT_FALSE(asks(*design));
    EXPECT_EQ(starts(), 0);
    in_slot(0);
    start(*design);
    EXPECT_TRUE(hears(*design, Cue::launch)) << screen(*design);
    EXPECT_EQ(starts(), 1);
    EXPECT_EQ(told(), file);
}

// ORION may be wrong about a drive: the second answer starts the game all
// the same, as it would have.
TEST_F(ConsoleMissing, AGameIsStartedWithoutItsFileWhenThePlayerSaysSo)
{
    const std::string file = game("Amber Vault").path;
    auto design = show();
    started(*design);
    to_emulators(*design);
    start(*design);
    ASSERT_TRUE(asks(*design)) << screen(*design);
    send(*design, nav(Direction::right));
    listen();
    send(*design, press(Action::confirm));
    EXPECT_TRUE(hears(*design, Cue::launch)) << screen(*design);
    EXPECT_FALSE(asks(*design));
    EXPECT_EQ(starts(), 1);
    EXPECT_EQ(told(), file);
    ASSERT_TRUE(until(*design, [&]() { return context_.exit_requested; }));
}

// The drive came up in another port while ORION was open: the game starts
// from there, and nothing is asked.
TEST_F(ConsoleMissing, AGameStartsFromThePortItsDriveIsAtNow)
{
    auto design = show();
    started(*design);
    to_emulators(*design);
    in_slot(3);
    start(*design);
    EXPECT_TRUE(hears(*design, Cue::launch)) << screen(*design);
    EXPECT_FALSE(asks(*design));
    EXPECT_EQ(starts(), 1);
    EXPECT_EQ(told(), slot_folder(3) + "/gba/Amber Vault.bin");
}

// In an archive it is still the game it was.
TEST_F(ConsoleMissing, AGameInAnArchiveStartsFromThePortItsDriveIsAtNow)
{
    lives_at("/mnt/usb0/gba/Set.zip");
    game("Amber Vault").rom += "#Amber Vault.bin";
    write(slot_folder(5) + "/gba/Set.zip", "games");
    auto design = show();
    started(*design);
    to_emulators(*design);
    start(*design);
    EXPECT_TRUE(hears(*design, Cue::launch)) << screen(*design);
    EXPECT_EQ(told(), slot_folder(5) + "/gba/Set.zip#Amber Vault.bin");
}

// On the console's own storage there is no drive to ask about.
TEST_F(ConsoleMissing, AGameDeletedFromTheConsoleIsAskedAbout)
{
    lives_at("/data/roms/Amber Vault.bin");
    auto design = show();
    started(*design);
    to_emulators(*design);
    start(*design);
    EXPECT_TRUE(asks(*design)) << screen(*design);
    EXPECT_TRUE(mentions(*design, "It was moved or deleted.")) << screen(*design);
    EXPECT_FALSE(mentions(*design, "plugged in")) << screen(*design);
    EXPECT_EQ(starts(), 0);
}

// With two cores for it, the question comes before the one about which: the
// player does not choose for a game that is not there, and one started all
// the same is not asked about twice.
TEST_F(ConsoleMissing, TheMissingFileIsAskedAboutBeforeTheEmulator)
{
    add_second_core();
    auto design = show();
    started(*design);
    to_emulators(*design);
    start(*design);
    EXPECT_TRUE(asks(*design)) << screen(*design);
    EXPECT_FALSE(shows(*design, "Which emulator for Amber Vault?"));
    send(*design, nav(Direction::right));
    send(*design, press(Action::confirm));
    EXPECT_FALSE(asks(*design));
    ASSERT_TRUE(shows(*design, "Which emulator for Amber Vault?")) << screen(*design);
    listen();
    pick(*design, "RetroArch · VBA-M");
    EXPECT_TRUE(hears(*design, Cue::launch)) << screen(*design);
    EXPECT_FALSE(asks(*design));
    EXPECT_EQ(starts(), 1);
}

// Started without its file is that game, not the next one whose file is gone.
TEST_F(ConsoleMissing, AnotherMissingFileIsAskedAboutAllTheSame)
{
    add_second_core();
    hui::library::Title &brass = game("Brass Meridian");
    brass.path = brass.rom = library_.drives_root + "/mnt/usb0/snes/Brass Meridian.bin";
    auto design = show();
    started(*design);
    to_emulators(*design);
    start(*design);
    ASSERT_TRUE(asks(*design)) << screen(*design);
    send(*design, nav(Direction::right));
    send(*design, press(Action::confirm));
    ASSERT_TRUE(shows(*design, "Which emulator for Amber Vault?")) << screen(*design);
    send(*design, press(Action::back)); // left at that
    next_system(*design);
    start(*design);
    // Its title goes on to a second line.
    EXPECT_TRUE(says(*design, "The file of Brass Meridian is not")) << screen(*design);
    EXPECT_EQ(starts(), 0);
}

// A title of the console's own is asked about too: the system only says that
// it cannot start it, with a number, once ORION has closed for it.
TEST_F(ConsoleMissing, AConsolesOwnTitleIsAskedAbout)
{
    game("Ciel Ouvert").path = library_.drives_root + "/mnt/usb0/homebrew/PPSA90108";
    auto design = show();
    started(*design);
    start(*design);
    EXPECT_TRUE(says(*design, "The file of Ciel Ouvert is not there")) << screen(*design);
    EXPECT_TRUE(mentions(*design, "Is its drive plugged in?")) << screen(*design);
    EXPECT_FALSE(heard(Cue::launch));
    EXPECT_EQ(starts(), 0);
    // ORION may be wrong about it.
    send(*design, nav(Direction::right));
    listen();
    send(*design, press(Action::confirm));
    EXPECT_TRUE(hears(*design, Cue::launch)) << screen(*design);
    EXPECT_EQ(starts(), 1);
}

// The system starts it by its ID and has found it again by itself: at
// another slot it is not missing. Nor is one installed in the system, which
// is nowhere ORION looks.
TEST_F(ConsoleMissing, AConsolesOwnTitleIsNotAskedAboutWhereTheSystemHasIt)
{
    hui::library::Title &ciel = game("Ciel Ouvert");
    ciel.path = library_.drives_root + "/mnt/usb0/homebrew/PPSA90108";
    write(slot_folder(4) + "/homebrew/PPSA90108/eboot.bin", "a title");
    {
        auto design = show();
        started(*design);
        start(*design);
        EXPECT_TRUE(hears(*design, Cue::launch)) << screen(*design);
        EXPECT_FALSE(mentions(*design, "is not there")) << screen(*design);
        EXPECT_EQ(starts(), 1);
        EXPECT_EQ(read("launch.txt").find("another slot"), std::string::npos) << read("launch.txt");
    }
    std::filesystem::remove_all(slot_folder(4) + "/homebrew");
    ciel.source = hui::library::Source::installed;
    auto again = show();
    ASSERT_TRUE(until(*again, [&]() { return console_.sent("orion-launcher") == 3; }));
    start(*again);
    EXPECT_TRUE(hears(*again, Cue::launch)) << screen(*again);
    EXPECT_FALSE(mentions(*again, "is not there")) << screen(*again);
}

// A program ORION sends to the ELF loader it reads itself: there is nothing
// to start without its file. At another slot it is sent from there.
TEST_F(ConsoleMissing, AProgramWithoutItsFileIsNotSent)
{
    hui::library::Title &ciel = game("Ciel Ouvert");
    ciel.source = hui::library::Source::payload;
    ciel.path = library_.drives_root + "/mnt/usb0/payloads/ciel.elf";
    auto design = show();
    started(*design);
    start(*design);
    EXPECT_TRUE(heard(Cue::error));
    EXPECT_TRUE(says(*design, "The file of Ciel Ouvert is not there")) << screen(*design);
    EXPECT_FALSE(says(*design, "Start anyway")) << screen(*design);
    EXPECT_EQ(console_.sent("ciel, a program"), 0);
    write(slot_folder(2) + "/payloads/ciel.elf", std::string("\x7f"
                                                             "ELF ") +
                                                     "ciel, a program");
    start(*design);
    EXPECT_TRUE(until(*design, [&]() { return console_.sent("ciel, a program") == 1; }))
        << screen(*design);
}

// Details and Continue playing start a game the same way.
TEST_F(ConsoleMissing, EveryWayToStartAGameAsks)
{
    write(dir_ + "/play-log.txt", "1766600000 1766603600 rom-000000000001\n");
    auto design = show();
    started(*design);
    send(*design, nav(Direction::up)); // Continue playing, over All's covers
    start(*design);
    EXPECT_TRUE(asks(*design)) << screen(*design);
    send(*design, press(Action::back));
    to_emulators(*design);
    choose(*design, "Launch");
    EXPECT_TRUE(asks(*design)) << screen(*design);
    send(*design, press(Action::back));
    choose(*design, "Details…");
    send(*design, press(Action::confirm)); // Play
    EXPECT_TRUE(asks(*design)) << screen(*design);
    send(*design, idle(), 5.0f);
    EXPECT_EQ(starts(), 0);
    EXPECT_FALSE(context_.exit_requested);
}

// A game a server or a network drive has is fetched when its file is not
// here: there is nothing to ask.
TEST_F(ConsoleMissing, AServersGameIsFetchedNotAskedAbout)
{
    lives_at("/data/orion/romm/games/gba/Amber Vault.bin");
    game("Amber Vault").remote = "http://nas:8080/api/roms/7/content/Amber.bin";
    auto design = show();
    started(*design);
    to_emulators(*design);
    start(*design);
    EXPECT_FALSE(asks(*design)) << screen(*design);
    EXPECT_TRUE(mentions(*design, "Amber Vault")) << screen(*design);
    EXPECT_TRUE(hears(*design, Cue::error)) << screen(*design); // no server answers here
    EXPECT_TRUE(shows(*design, "Could not download Amber Vault")) << screen(*design);
    EXPECT_FALSE(asks(*design));
    EXPECT_EQ(starts(), 0);
}

} // namespace
