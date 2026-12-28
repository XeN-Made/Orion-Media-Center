// ORION Media Center - Tests: the library on a console, where titles start and helpers answer.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "console_scenes.hpp"

#include "core/save_file.hpp"
#include "library/library.hpp"
#include "orion/launch_request.hpp"
#include "orion/prefs.hpp"

#include <gtest/gtest.h>

#include <cerrno>
#include <chrono>
#include <filesystem>
#include <map>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace
{

using hui::Action;
using hui::Direction;
using hui::audio::Cue;

// The console title the library opens on, All being sorted by name.
constexpr const char *kFirst = "PPSA90108";
constexpr const char *kFirstName = "Ciel Ouvert";

class ConsoleLibrary : public hui::testing::ConsoleScenes
{
};

// A title cannot start while ORION is in front: its ID goes into the
// request, the launch helper to the console's loader, and ORION closes.
TEST_F(ConsoleLibrary, ATitleIsHandedToTheHelperAndOrionCloses)
{
    hui::orion::LibraryPrefs prefs;
    prefs.launch_animation = false;
    prefs.return_on_close = false;
    auto design = show(prefs);
    send(*design, press(Action::confirm));
    EXPECT_TRUE(played(Cue::launch));
    EXPECT_TRUE(says(*design, std::string("Starting ") + kFirstName + "…")) << screen(*design);
    EXPECT_EQ(console_.sent("orion-launcher"), 1);
    // The title, what the player calls it, and where the helper keeps how
    // long it was played.
    const std::vector<std::string> request = lines(read("launch-request.txt"));
    ASSERT_EQ(request.size(), 3u);
    EXPECT_EQ(request[0], kFirst);
    EXPECT_EQ(request[1], std::string("@name ") + kFirstName);
    EXPECT_EQ(request[2],
              std::string("@record ") + kFirst + "\t" + library_.self_path + "/play-log.txt");
    EXPECT_NE(read("launch.txt").find("sent the helper to 127.0.0.1:9021; closing ORION"),
              std::string::npos);
    // A moment to read the card, then ORION gets out of the way.
    EXPECT_FALSE(context_.exit_requested);
    send(*design, idle(), 1.0f);
    EXPECT_TRUE(context_.exit_requested);
    // Another press meanwhile starts nothing more.
    send(*design, press(Action::confirm));
    EXPECT_EQ(console_.sent("orion-launcher"), 1);
}

// The emulators that take their game from a note in their own data folder: the
// helper puts it there, and ORION says what it starts. One that cannot be told
// the game (PS5SX3 finds one so deep by itself alone) is opened instead, and
// ORION says what to choose there.
TEST_F(ConsoleLibrary, AnEmulatorIsHandedItsGameInANote)
{
    struct Case
    {
        const char *key, *name, *system, *tag, *file, *where, *note;
    };
    const Case cases[] = {
        {"ps5sx3", "PS5SX3", "Sony - PlayStation 3", "PS3", "/games/Amber Vault.iso",
         "{data}/logs/disc-launch.txt", "Amber Vault.iso\nBLES90001\nAmber Vault\n\n"},
        {"ps5sx3", "PS5SX3", "Sony - PlayStation 3", "PS3", "/games/more/Amber Vault.iso", "", ""},
        {"mariachii", "Mariachii", "Nintendo - Switch 2", "Switch 2", "/roms/Amber Vault.nup",
         "/data/mariachii/launch.txt", "{file}\n"},
    };
    hui::library::Title &vault = game("Amber Vault");
    for (const Case &one : cases)
    {
        SCOPED_TRACE(one.file);
        hui::library::EmulatorApp app;
        app.key = one.key;
        app.name = one.name;
        app.title_id = "PPSA90133";
        app.root = dir_ + "/emulator";
        app.data = dir_ + "/drive";
        app.starts_games = true;
        library_.emulator.apps = {app};
        library_.emulator.systems[0].name = vault.system = one.system;
        library_.emulator.systems[0].short_name = one.tag;
        vault.launcher = app.title_id;
        vault.serial = "BLES90001";
        vault.path = vault.rom = app.data + one.file;
        write(vault.rom, "a disc");
        const bool told = one.note[0] != '\0';
        auto design = show();
        started(*design);
        to_emulators(*design);
        EXPECT_TRUE(mentions(*design, one.name)) << screen(*design);
        send(*design, press(Action::confirm));
        EXPECT_EQ(says(*design, "Starting Amber Vault…"), told) << screen(*design);
        EXPECT_EQ(says(*design, std::string("Opening ") + one.name + ": choose Amber Vault there"),
                  !told)
            << screen(*design);
        const std::vector<std::string> request = lines(read("launch-request.txt"));
        ASSERT_GE(request.size(), 2u);
        EXPECT_EQ(request[0], app.title_id);
        const std::string staged = hui::orion::staged_note(dir_, app);
        if (!told)
        {
            EXPECT_EQ(read("launch-request.txt").find("@install"), std::string::npos);
            continue;
        }
        const auto filled = [](std::string text, const std::string &name, const std::string &with)
        { return text.rfind(name, 0) == 0 ? text.replace(0, name.size(), with) : text; };
        EXPECT_EQ(request[1], "@install " + staged + "\t" + filled(one.where, "{data}", app.data));
        EXPECT_EQ(read(std::filesystem::path(staged).filename().string()),
                  filled(one.note, "{file}", vault.rom));
    }
}

// Coming back afterwards, which ORION does unless told not to, is asked of
// the helper: it waits for the title to close and starts ORION again.
TEST_F(ConsoleLibrary, TheHelperIsAskedToBringOrionBack)
{
    auto design = show();
    send(*design, press(Action::confirm));
    const std::vector<std::string> request = lines(read("launch-request.txt"));
    ASSERT_EQ(request.size(), 5u);
    EXPECT_EQ(request[0], kFirst);
    EXPECT_EQ(request[2], std::string("@return ") + kOwnId);
    EXPECT_EQ(request[3], std::string("@notify Close ") + kFirstName +
                              " from the PS button menu to return to ORION");
}

// No loader, or none that takes the helper: the title is not started, the
// request is taken back, and the player is told what the console said.
TEST_F(ConsoleLibrary, AStartTheLoaderDoesNotTakeSaysSo)
{
    console_.set_loader([](const std::string &, int) { return ECONNREFUSED; });
    auto design = show();
    // ORION's first frame asks the helper for the drives' free space, in
    // the same file: that request is not the start's.
    send(*design, idle(), 0.1f);
    send(*design, press(Action::confirm));
    EXPECT_TRUE(played(Cue::error));
    EXPECT_TRUE(shows(*design, std::string("Could not start ") + kFirstName +
                                   ": the ELF loader did not answer (errno " +
                                   std::to_string(ECONNREFUSED) + ")"))
        << screen(*design);
    EXPECT_FALSE(std::filesystem::exists(dir_ + "/launch-request.txt"));
    EXPECT_NE(read("launch.txt").find("not launched: the ELF loader did not answer"),
              std::string::npos);
    send(*design, idle(), 3.0f);
    EXPECT_FALSE(context_.exit_requested);
}

// A helper that is not in ORION's folder is named, so a broken install
// can be told from a console with no loader.
TEST_F(ConsoleLibrary, AStartWithoutTheHelperNamesTheMissingFile)
{
    ASSERT_TRUE(std::filesystem::remove(helper_file("orion-launcher")));
    auto design = show();
    send(*design, press(Action::confirm));
    EXPECT_TRUE(played(Cue::error));
    EXPECT_TRUE(mentions(*design, "the launch helper is missing")) << screen(*design);
    EXPECT_NE(read("launch.txt")
                  .find("not launched: the launch helper is missing (" +
                        helper_file("orion-launcher") + ")"),
              std::string::npos);
    EXPECT_EQ(console_.sent("orion-launcher"), 0);
}

// A program is no title: its file goes to the loader as it is, and what
// the loader said is kept for the log and told when it refused.
TEST_F(ConsoleLibrary, AProgramGoesToTheLoaderAsItIs)
{
    hui::library::Title &program = game("Amber Vault");
    program.source = hui::library::Source::payload;
    {
        // Not a program at all: nothing is sent.
        auto design = show();
        to_emulators(*design);
        send(*design, press(Action::confirm));
        EXPECT_TRUE(played(Cue::error));
        EXPECT_TRUE(says(*design, "Amber Vault is not an ELF program ORION can read"));
        EXPECT_TRUE(console_.programs().empty() || console_.sent("moon") == 0);
    }
    write(program.path, std::string("\x7f"
                                    "ELF moon lander"));
    {
        auto design = show();
        to_emulators(*design);
        send(*design, press(Action::confirm));
        EXPECT_TRUE(played(Cue::select));
        EXPECT_TRUE(says(*design, "Amber Vault is sent to the ELF loader"));
        ASSERT_TRUE(wait_for(*design, "Amber Vault"));
        for (int tries = 0; tries < 400 && console_.sent("moon lander") == 0; ++tries)
            send(*design, idle(), 0.05f);
        EXPECT_EQ(console_.sent("moon lander"), 1);
        send(*design, idle(), 0.2f);
        EXPECT_NE(read("launch.txt").find("the ELF loader took it"), std::string::npos);
        EXPECT_FALSE(context_.exit_requested); // ORION stays: a program runs beside it
    }
    console_.set_loader([](const std::string &, int) { return ECONNREFUSED; });
    {
        auto design = show();
        to_emulators(*design);
        send(*design, press(Action::confirm));
        EXPECT_TRUE(wait_for(*design, "No ELF loader took Amber Vault (errno " +
                                          std::to_string(ECONNREFUSED) + ")"))
            << screen(*design);
        EXPECT_NE(read("launch.txt").find("the ELF loader did not take it: errno"),
                  std::string::npos);
    }
}

// ShadowMountPlus touches no game while one is open, and ORION is one: a
// removal is the helper's, once ORION has closed, and it opens ORION again.
TEST_F(ConsoleLibrary, ARemovalWaitsForOrionToClose)
{
    auto design = show();
    send(*design, idle(), 0.1f);
    choose(*design, "Remove…");
    pick(*design, "Remove from home screen…");
    send(*design, nav(Direction::right));
    send(*design, press(Action::confirm));
    EXPECT_TRUE(played(Cue::select));
    EXPECT_TRUE(shows(*design, std::string("Removing ") + kFirstName + ": ORION closes now"))
        << screen(*design);
    const std::vector<std::string> request = lines(read("launch-request.txt"));
    ASSERT_EQ(request.size(), 3u);
    EXPECT_EQ(request[0], kOwnId); // the title the helper opens afterwards
    EXPECT_EQ(request[1], std::string("@remove home\t") + kFirst + "\t" + kFirstName);
    EXPECT_EQ(request[2], "@remove-result " + library_.self_path + "/remove-result.txt");
    EXPECT_FALSE(context_.exit_requested);
    send(*design, idle(), 1.5f);
    EXPECT_TRUE(context_.exit_requested);
}

// A removal the loader does not take is asked of nobody: the request is
// taken back (no helper ran to read it), and ORION stays open and says why.
TEST_F(ConsoleLibrary, ARemovalTheLoaderDoesNotTakeSaysSo)
{
    console_.set_loader([](const std::string &, int) { return ECONNREFUSED; });
    auto design = show();
    send(*design, idle(), 0.1f);
    choose(*design, "Remove…");
    pick(*design, "Remove from home screen…");
    send(*design, nav(Direction::right));
    listen();
    send(*design, press(Action::confirm));
    EXPECT_TRUE(heard(Cue::error));
    EXPECT_TRUE(shows(*design, std::string("Could not remove ") + kFirstName +
                                   ": the ELF loader did not answer (errno " +
                                   std::to_string(ECONNREFUSED) + ")"))
        << screen(*design);
    EXPECT_FALSE(std::filesystem::exists(dir_ + "/launch-request.txt"));
    send(*design, idle(), 3.0f);
    EXPECT_FALSE(context_.exit_requested);
}

// Deleting asks for Cross held on its button; then it is the helper's too,
// with the title's files.
TEST_F(ConsoleLibrary, ADeleteIsTheHelpersOnceCrossWasHeld)
{
    auto design = show();
    send(*design, idle(), 0.1f);
    choose(*design, "Remove…");
    pick(*design, "Delete from the console…");
    send(*design, nav(Direction::right));
    send(*design, press(Action::confirm)); // a press alone deletes nothing
    EXPECT_EQ(lines(read("launch-request.txt")), std::vector<std::string>{"@space"});
    send(*design, press(Action::back));
    choose(*design, "Remove…");
    pick(*design, "Delete from the console…");
    hold_delete(*design);
    EXPECT_TRUE(shows(*design, std::string("Deleting ") + kFirstName + ": ORION closes now"))
        << screen(*design);
    const std::vector<std::string> request = lines(read("launch-request.txt"));
    ASSERT_EQ(request.size(), 3u);
    EXPECT_EQ(request[1], std::string("@remove erase\t") + kFirst + "\t" + kFirstName);
}

// What the helper did while ORION was closed is said once, as ORION opens
// again: a title left on the home screen's list goes to Hidden, a deleted
// one is gone, and one that could not be removed says why.
TEST_F(ConsoleLibrary, WhatTheHelperDidIsSaidWhenOrionOpensAgain)
{
    const std::string result = library_.self_path + "/remove-result.txt";
    write(result, std::string("home 1 ") + kFirst + "\t\n");
    {
        auto design = show();
        send(*design, idle());
        EXPECT_TRUE(shows(*design, std::string(kFirstName) + " left the home screen"))
            << screen(*design);
        EXPECT_FALSE(std::filesystem::exists(result)); // said once
        EXPECT_EQ(on_bar(*design, "All"), 6);
        EXPECT_TRUE(saved().title_hidden(kFirst));
    }
    write(result, "erase 1 PPSA90101\t\n");
    {
        auto design = show();
        send(*design, idle());
        EXPECT_TRUE(says(*design, "Deleted Starfall Arcade")) << screen(*design);
        EXPECT_EQ(on_bar(*design, "All"), 6);
        EXPECT_EQ(on_bar(*design, "Games"), 3);
    }
    write(result, "erase 0 PPSA90103\tit is open\n");
    {
        auto design = show();
        send(*design, idle());
        EXPECT_TRUE(says(*design, "Could not remove Glyph Garden: it is open")) << screen(*design);
        EXPECT_EQ(on_bar(*design, "All"), 7);
    }
}

// An installed app is the system's to uninstall, which ORION's sandbox may
// not ask for: the package go-between asks, and its answer says how it went.
TEST_F(ConsoleLibrary, AnInstalledAppIsUninstalledByTheSystem)
{
    game(kFirstName).source = hui::library::Source::installed;
    installer_answers("00000000");
    auto design = show();
    send(*design, idle(), 0.1f);
    choose(*design, "Remove…");
    ASSERT_EQ(menu_text(*design), "Delete from the console…");
    pick(*design, "Delete from the console…");
    hold_delete(*design);
    ASSERT_TRUE(hears(*design, Cue::erase)) << screen(*design);
    EXPECT_TRUE(says(*design, std::string("Deleted ") + kFirstName)) << screen(*design);
    EXPECT_TRUE(until(*design, [&]() { return console_.sent("orion-pkginstall") == 1; }));
    EXPECT_EQ(on_bar(*design, "All"), 6);
    // The job is taken back once it is answered: the go-between ends.
    EXPECT_FALSE(std::filesystem::exists(dir_ + "/pkg-install.txt"));
    EXPECT_NE(read("shares.txt").find(std::string("uninstall ") + kFirst + ": done"),
              std::string::npos);
}

TEST_F(ConsoleLibrary, AnUninstallTheSystemRefusesSaysItsError)
{
    game(kFirstName).source = hui::library::Source::installed;
    installer_answers("80990018");
    auto design = show();
    send(*design, idle(), 0.1f);
    choose(*design, "Remove…");
    pick(*design, "Delete from the console…");
    hold_delete(*design);
    ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design);
    EXPECT_TRUE(shows(*design, std::string("The console would not uninstall ") + kFirstName +
                                   " (error 80990018)"))
        << screen(*design);
    EXPECT_EQ(on_bar(*design, "All"), 7);
}

// No answer in half a minute: the go-between never ran.
TEST_F(ConsoleLibrary, AnUninstallNobodyAnswersIsGivenUp)
{
    game(kFirstName).source = hui::library::Source::installed;
    auto design = show();
    send(*design, idle(), 0.1f);
    choose(*design, "Remove…");
    pick(*design, "Delete from the console…");
    hold_delete(*design);
    EXPECT_TRUE(shows(*design, std::string("Asking the console to uninstall ") + kFirstName))
        << screen(*design);
    // The job as the go-between reads it: a token, what to uninstall, its name.
    const std::string job = read("pkg-install.txt");
    EXPECT_EQ(job.front(), 'u');
    EXPECT_NE(job.find(std::string("\tuninstall:") + kFirst + "\t" + kFirstName + "\n"),
              std::string::npos)
        << job;
    send(*design, idle(), 29.0f);
    EXPECT_FALSE(says(*design, "The installer did not answer: is the ELF loader running?"));
    // Its note is long gone; the line at the top right still says what goes on.
    EXPECT_TRUE(shows(*design, std::string("Asking the console to uninstall ") + kFirstName))
        << screen(*design);
    send(*design, idle(), 2.0f);
    EXPECT_TRUE(says(*design, "The installer did not answer: is the ELF loader running?"))
        << screen(*design);
    EXPECT_EQ(on_bar(*design, "All"), 7);
}

// Ticked apps go to the system one at a time, as it takes them: the second
// is asked for when the first has been answered.
TEST_F(ConsoleLibrary, TickedAppsAreUninstalledOneAfterAnother)
{
    const std::string glyph = "PPSA90103"; // Glyph Garden, beside the first
    game(kFirstName).source = hui::library::Source::installed;
    game("Glyph Garden").source = hui::library::Source::installed;
    auto design = show();
    send(*design, idle(), 0.1f);
    choose(*design, "Select several…");
    send(*design, nav(Direction::right));
    send(*design, press(Action::confirm)); // the second title too
    send(*design, press(Action::menu));
    pick(*design, "Delete…");
    EXPECT_TRUE(says(*design, "Delete 2 titles?")) << screen(*design);
    hold_delete(*design);
    ASSERT_TRUE(until(*design, [&]() { return console_.sent("orion-pkginstall") == 1; }))
        << screen(*design);
    // Only that: no "0 files deleted" in front of it.
    EXPECT_TRUE(says(*design, "2 apps to uninstall")) << screen(*design);
    // The job names the app: "<token>\tuninstall:<ID>\t<name>". Ticks have
    // no order, so either may be first.
    const auto asked = [&]()
    {
        const std::string job = read("pkg-install.txt");
        const std::size_t at = job.find("\tuninstall:");
        return at == std::string::npos ? std::string() : job.substr(at + 11, 9);
    };
    const std::string first = asked();
    ASSERT_TRUE(first == kFirst || first == glyph) << read("pkg-install.txt");
    // The other waits for as long as the system has not answered.
    send(*design, idle(), 2.0f);
    EXPECT_EQ(console_.sent("orion-pkginstall"), 1);
    EXPECT_EQ(asked(), first);
    EXPECT_EQ(on_bar(*design, "All"), 7);
    // Answered: that one is gone from the library, and it is the other's turn.
    answer_installer("00000000");
    ASSERT_TRUE(until(*design, [&]() { return console_.sent("orion-pkginstall") == 2; }))
        << screen(*design);
    EXPECT_EQ(asked(), first == kFirst ? glyph : std::string(kFirst));
    EXPECT_EQ(on_bar(*design, "All"), 6);
    listen();
    answer_installer("00000000");
    ASSERT_TRUE(hears(*design, Cue::erase)) << screen(*design);
    EXPECT_EQ(on_bar(*design, "All"), 5);
    EXPECT_FALSE(std::filesystem::exists(dir_ + "/pkg-install.txt"));
    const std::string log = read("shares.txt");
    EXPECT_NE(log.find(std::string("uninstall ") + kFirst + ": done"), std::string::npos) << log;
    EXPECT_NE(log.find("uninstall " + glyph + ": done"), std::string::npos) << log;
    EXPECT_EQ(console_.sent("orion-pkginstall"), 2);
}

// ORION keeps everything under /data, which its sandbox has only when
// ShadowMountPlus mounts it there. Without it the console itself is told
// (nothing ORION could save would say it next time), no setup is offered
// that would come back at every start, and a start says what is wrong
// instead of naming a file it could not write.
TEST_F(ConsoleLibrary, AConsoleWithoutItsDataFolderSaysSo)
{
    write(dir_ + "/blocked", "a file where the folder would be");
    library_.state_dir = dir_ + "/blocked/orion";
    library_.offer_setup = true;
    auto design = show();
    EXPECT_EQ(console_.notifications(),
              std::vector<std::string>{"ORION cannot reach /data: update ShadowMountPlus, keep its "
                                       "backport_fakelib on and turn BackPork off"});
    // The library took the press, not a setup.
    send(*design, press(Action::confirm));
    EXPECT_TRUE(played(Cue::error));
    EXPECT_TRUE(shows(*design, std::string("Could not start ") + kFirstName +
                                   ": ORION cannot reach /data (see ShadowMountPlus)"))
        << screen(*design);
    // Nothing went to the loader, not even the question about the drives.
    EXPECT_EQ(console_.sent("orion-launcher"), 0);
}

// A console where nobody answers: no FTP server, no ELF loader, no network.
// What ORION tries there is over at once, and was tried again in the very next
// frame for as long as it was open. At rest it may look again now and then: no
// file of its own keeps changing, and nobody is asked over and over.
TEST_F(ConsoleLibrary, AtRestNothingIsTriedInEveryFrame)
{
    const hui::testing::HeldPort nobody;
    ftp_.start();
    ftp_.stop(); // show() leaves it so
    write(dir_ + "/ftp-port.txt", std::to_string(nobody.port()) + "\n");
    console_.set_loader([](const std::string &, int) { return ECONNREFUSED; });
    auto design = show();
    std::map<std::string, std::string> last;
    std::map<std::string, int> changes;
    std::size_t asked = 0;
    for (int second = 0; second < 60; ++second)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        send(*design, idle(), 1.0f);
        if (second == 30)
            asked = console_.requests().size() + console_.programs().size();
        for (const auto &file : std::filesystem::recursive_directory_iterator(dir_))
        {
            std::string text;
            if (file.is_regular_file() &&
                hui::save::read_file(file.path().string(), &text, 1u << 20) &&
                std::exchange(last[file.path().string()], text) != text)
                ++changes[file.path().string()];
        }
    }
    EXPECT_GT(changes.count(dir_ + "/title-music.txt"), 0u); // the title in focus was asked about
    for (const auto &[file, times] : changes)
        EXPECT_LE(times, 5) << file;
    EXPECT_LE(console_.requests().size() + console_.programs().size(), asked + 5);
}

} // namespace
