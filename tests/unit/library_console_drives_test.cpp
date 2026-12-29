// ORION Media Center - Tests: network drives found, kept and looked through, on a console.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "console_scenes.hpp"

#include "core/i18n.hpp"
#include "orion/prefs.hpp"
#include "orion/shares.hpp"
#include "orion/steamgriddb.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace
{

using hui::Action;
using hui::Direction;
using hui::audio::Cue;
using hui::testing::Hold;

// The machine on the console's network that shares folders (an address kept
// for examples), and who may open them.
constexpr const char *kNas = "192.0.2.20";
constexpr const char *kUser = "kit";
constexpr const char *kPassword = "moth42";

// A console on a network with one machine, ATTIC, sharing two folders with
// the user kit: games (a folder a system, as ORION looks for them) and
// films.
class ConsoleDrives : public hui::testing::ConsoleScenes
{
  protected:
    void SetUp() override
    {
        ConsoleScenes::SetUp();
        nas_ = dir_ + "/nas";
        write(nas_ + "/gba/Moss Engine.gba", "a game");
        write(nas_ + "/snes/Quiet Orbit.sfc", "another");
        write(nas_ + "/notes.txt", "not a game");
        write(dir_ + "/films/reel.txt", "a film");
        console_.add_drive(kNas, "games", nas_, kUser, kPassword);
        console_.add_drive(kNas, "films", dir_ + "/films", kUser, kPassword);
        console_.set_servers({hui::sys::SmbServer{kNas, "ATTIC"}});
    }
    // \\<server>\games is one of ORION's network drives already.
    std::string keep(const std::string &server = kNas)
    {
        std::vector<hui::orion::Share> shares = hui::orion::load_shares(dir_);
        hui::orion::Share share;
        share.server = server;
        share.share = "games";
        share.user = kUser;
        const std::string id = hui::orion::add_share(shares, share).id;
        EXPECT_TRUE(hui::orion::save_shares(dir_, shares));
        EXPECT_TRUE(
            hui::orion::write_service_key(dir_, hui::orion::share_password_key(id), kPassword)
                .empty());
        return id;
    }
    // Settings, Network drives, on Find drives on this network.
    void to_find(hui::app::Concept &design)
    {
        to_setting(design, hui::i18n::tr("The PCs and NAS drives sharing folders here, then the "
                                         "folders they share"));
    }
    // The network searched, this machine of those found chosen, and signed
    // in to as the user.
    void sign_in(hui::app::Concept &design, const std::string &password,
                 const std::string &machine = "ATTIC",
                 const std::string &found = "Drives on your network | ATTIC")
    {
        to_find(design);
        send(design, press(Action::confirm), 0.0f);
        EXPECT_EQ(menu_text(design), "Looking for drives on your network…");
        ASSERT_TRUE(until(design, [&]() { return menu_text(design) == found; }))
            << menu_text(design);
        pick(design, machine);
        EXPECT_TRUE(played(Cue::modal_open));
        type(design, kUser);
        done(design); // on to the password
        type(design, password);
        listen();                                // from here on: what the machine's answer plays
        send(design, press(Action::menu), 0.0f); // Done
    }
    // The network keeps whoever asks about this waiting while a Hold lives.
    void keep_waiting(const std::string &about)
    {
        console_.set_network_pace(
            [held = held_, about](const std::string &asked)
            {
                while (asked == about && held->load())
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
            });
    }
    // Add a network drive: its address typed, the user and the password.
    void type_drive(hui::app::Concept &design, const std::string &address)
    {
        press_setting(design, "A Windows share or a NAS (SMB)");
        type(design, address);
        done(design);
        type(design, kUser);
        done(design);
        type(design, kPassword);
        done(design);
    }
    // Where ORION keeps the discs copied off the drive, and those it has.
    std::string copies() const
    {
        return dir_ + "/shares/s1/psx/";
    }
    std::vector<std::string> copied() const
    {
        std::vector<std::string> names;
        if (std::filesystem::exists(copies()))
        {
            for (const auto &entry : std::filesystem::directory_iterator(copies()))
                names.push_back(entry.path().filename().string());
        }
        std::sort(names.begin(), names.end());
        return names;
    }
    // This title is a PS1 disc of the drive's, on it still or copied from
    // there before, and RetroArch plays it.
    void disc(const char *name, const std::string &file, bool there = false)
    {
        constexpr const char *kPs1 = "Sony - PlayStation";
        if (library_.emulator.apps.empty())
        {
            install_retroarch();
            hui::library::Core core;
            core.name = "Swan";
            core.file = "swan_libretro.so";
            core.databases = {kPs1};
            library_.emulator.cores.push_back(core);
            for (hui::library::System &system : library_.emulator.systems)
            {
                if (system.name == kPs1)
                    system.cores.push_back(core.file);
            }
        }
        hui::library::Title &title = game(name);
        std::filesystem::remove(title.path);
        title.path = copies() + file;
        title.rom = title.path;
        title.system = kPs1;
        title.launcher = kRetroArch;
        if (there)
            title.remote = "smb://s1/psx/" + file;
    }
    // Their tab, behind the GBA's and the SNES's.
    void to_discs(hui::app::Concept &design)
    {
        to_emulators(design);
        next_system(design);
        next_system(design);
        ASSERT_TRUE(says(design, "Cinder Atlas")) << screen(design);
    }
    // The drives ORION keeps, as Windows writes them.
    std::vector<std::string> kept() const
    {
        std::vector<std::string> addresses;
        for (const hui::orion::Share &share : hui::orion::load_shares(dir_))
            addresses.push_back(hui::orion::share_address(share) + " as " + share.user);
        return addresses;
    }
    // What the last look through the drives found, a file a line.
    std::vector<std::string> found() const
    {
        std::vector<std::string> files;
        for (const hui::orion::ShareFile &file :
             hui::orion::read_share_files(read("share-games.tsv")))
            files.push_back(file.share_id + ":" + file.path);
        return files;
    }
    bool found(const std::string &file) const
    {
        const std::vector<std::string> files = found();
        return std::find(files.begin(), files.end(), file) != files.end();
    }

    std::string nas_; // the folder that is \\192.0.2.20\games
    std::shared_ptr<std::atomic<bool>> held_ = std::make_shared<std::atomic<bool>>(false);
};

// Find drives on this network: the machines that answer, then the folders
// one shares with the user typed; the folder chosen is tried, kept once it
// opens, and looked through for games at once.
TEST_F(ConsoleDrives, ADriveFoundOnTheNetworkIsKeptAndLookedThrough)
{
    auto design = show();
    sign_in(*design, kPassword);
    EXPECT_EQ(menu_text(*design), std::string("Asking ") + kNas + " for its shared folders…");
    const std::string folders = std::string("Folders ") + kNas + " shares | games | films";
    ASSERT_TRUE(until(*design, [&]() { return menu_text(*design) == folders; }))
        << menu_text(*design);
    listen();
    context_.rescan_requested = false;
    pick(*design, "games");
    // It opened: kept with its user, the password beside ORION's keys, and
    // the look for games starts by itself; the library is read again when
    // it is done.
    ASSERT_TRUE(until(*design, [&]() { return context_.rescan_requested; })) << screen(*design);
    EXPECT_TRUE(heard(Cue::select));
    EXPECT_EQ(kept(), (std::vector<std::string>{std::string("\\\\") + kNas + "\\games as kit"}));
    EXPECT_EQ(hui::orion::read_service_key(dir_, hui::orion::share_password_key("s1")), kPassword);
    EXPECT_EQ(found(), (std::vector<std::string>{"s1:gba/Moss Engine.gba", "s1:notes.txt",
                                                 "s1:snes/Quiet Orbit.sfc"}));
    // Settings' page lists the drive, and says what the look found.
    EXPECT_TRUE(says(*design, std::string("\\\\") + kNas + "\\games")) << screen(*design);
    send(*design, nav(Direction::down));
    send(*design, idle(), kUnfold);
    EXPECT_TRUE(shows(*design, "3 files found")) << screen(*design);
    // What was tried is written down for a report; the password never is.
    const std::string log = read("shares.txt");
    EXPECT_NE(log.find("found 1 SMB servers: " + std::string(kNas) + "=ATTIC"), std::string::npos)
        << log;
    EXPECT_NE(log.find(std::string("shares of ") + kNas + " as kit: 2 folders"), std::string::npos)
        << log;
    EXPECT_NE(log.find(std::string("console: \\\\") + kNas + "\\games as kit: opened"),
              std::string::npos)
        << log;
    EXPECT_EQ(log.find(kPassword), std::string::npos) << log;
}

// A machine may share more folders than there is room for: the menu goes on
// past the edge of its panel, and the last folder is seen and chosen.
TEST_F(ConsoleDrives, AMachineWithManyFoldersIsGoneThrough)
{
    for (int i = 10; i < 40; ++i)
        console_.add_drive(kNas, "shelf " + std::to_string(i), nas_, kUser, kPassword);
    auto design = show();
    sign_in(*design, kPassword);
    ASSERT_TRUE(until(*design, [&]() { return says(*design, "shelf 10"); })) << screen(*design);
    EXPECT_FALSE(says(*design, "shelf 39")) << "drawn past the edge";
    hui::InputFrame down = nav(Direction::down);
    down.nav_repeat = true;
    for (int i = 0; i < 40; ++i)
        send(*design, down, 0.0f);
    send(*design, idle(), 1.0f);
    const std::vector<MenuRow> rows = menu_rows(*design);
    ASSERT_FALSE(rows.empty());
    EXPECT_EQ(rows.back().label, "shelf 39");
    EXPECT_LT(rows.back().y, 1026.0f);
    send(*design, press(Action::confirm), 0.0f);
    ASSERT_TRUE(until(*design, [&]() { return !kept().empty(); })) << screen(*design);
    EXPECT_EQ(kept(), (std::vector<std::string>{std::string("\\\\") + kNas + "\\shelf 39 as kit"}));
}

// A network nothing answers on says what to do about it.
TEST_F(ConsoleDrives, ANetworkWithNoDriveSaysWhatToDo)
{
    console_.set_servers({});
    auto design = show();
    to_find(*design);
    listen();
    send(*design, press(Action::confirm), 0.0f);
    EXPECT_EQ(menu_text(*design), "Looking for drives on your network…");
    ASSERT_TRUE(wait_for(*design, "No drive answered on this network. On a Windows PC, set the "
                                  "network to Private and share a folder"))
        << screen(*design);
    EXPECT_TRUE(heard(Cue::error));
    send(*design, idle(), 1.0f);
    EXPECT_FALSE(says(*design, "Looking for drives on your network…")); // the menu closed
}

// What is being waited for is said whole: in German it needs more than the
// width of the place in Settings its menu opens over.
TEST_F(ConsoleDrives, WhatIsWaitedForIsWholeInEveryLanguage)
{
    library_.themes_dir = std::string(HUI_SOURCE_DIR) + "/assets/themes";
    for (const char *language : {"de", "es", "hu", "pt-BR", "sv", "ja", "zh-Hans"})
    {
        hui::orion::LibraryPrefs prefs;
        prefs.language = language;
        auto design = show(prefs);
        ASSERT_NE(hui::i18n::current(), nullptr) << language;
        to_find(*design);
        send(*design, press(Action::confirm), 0.0f);
        EXPECT_EQ(menu_text(*design), hui::i18n::tr("Looking for drives on your network…"))
            << language;
        const std::string found = hui::i18n::tr("Drives on your network") + " | ATTIC";
        ASSERT_TRUE(until(*design, [&]() { return menu_text(*design) == found; }))
            << language << ": " << menu_text(*design);
        pick(*design, "ATTIC");
        type(*design, kUser);
        done(*design);
        type(*design, kPassword);
        send(*design, press(Action::menu), 0.0f); // Done
        EXPECT_EQ(menu_text(*design), hui::i18n::trf("Asking {0} for its shared folders…", {kNas}))
            << language;
        design.reset();
        hui::i18n::use(nullptr);
    }
}

// The machines found are listed under a heading, with the focus on the first
// of them: Cross goes on to who signs in there.
TEST_F(ConsoleDrives, TheFirstMachineFoundIsInFocus)
{
    auto design = show();
    to_find(*design);
    send(*design, press(Action::confirm), 0.0f);
    ASSERT_TRUE(
        until(*design, [&]() { return menu_text(*design) == "Drives on your network | ATTIC"; }))
        << menu_text(*design);
    send(*design, press(Action::confirm), 0.0f);
    EXPECT_TRUE(played(Cue::modal_open)) << screen(*design);
}

// A machine that does not take the user and password says so, with what
// usually is wrong; nothing is kept.
TEST_F(ConsoleDrives, AMachineThatRefusesTheSignInSaysWhy)
{
    auto design = show();
    sign_in(*design, "wrong");
    ASSERT_TRUE(wait_for(*design, std::string("Could not open ") + kNas +
                                      ": The user name or password is wrong. A Microsoft"))
        << screen(*design);
    EXPECT_TRUE(heard(Cue::error));
    EXPECT_TRUE(kept().empty());
    EXPECT_NE(
        read("shares.txt").find(std::string("shares of ") + kNas + " as kit: STATUS_LOGON_FAILURE"),
        std::string::npos);
}

// A machine that shares no folder with the user says so.
TEST_F(ConsoleDrives, AMachineThatSharesNoFolderSaysSo)
{
    console_.set_servers(
        {hui::sys::SmbServer{kNas, "ATTIC"}, hui::sys::SmbServer{"192.0.2.21", "CELLAR"}});
    auto design = show();
    sign_in(*design, kPassword, "CELLAR", "Drives on your network | ATTIC | CELLAR");
    ASSERT_TRUE(wait_for(*design, "192.0.2.21 shares no folders with this user"))
        << screen(*design);
    EXPECT_TRUE(heard(Cue::error));
    EXPECT_TRUE(kept().empty());
    EXPECT_NE(read("shares.txt").find("shares of 192.0.2.21 as kit: 0 folders"), std::string::npos)
        << read("shares.txt");
}

// A drive typed in by its address is tried with the user and password
// given, and kept only once it opens.
TEST_F(ConsoleDrives, ADriveTypedInIsKeptOnlyOnceItOpens)
{
    auto design = show();
    press_setting(*design, "A Windows share or a NAS (SMB)");
    type(*design, "192.0.2.20/gamez"); // a share that machine has not got
    done(*design);
    type(*design, kUser);
    done(*design);
    type(*design, kPassword);
    listen();
    done(*design);
    ASSERT_TRUE(wait_for(*design, std::string("Could not open \\\\") + kNas +
                                      "\\gamez: There is no share by "
                                      "that name on it"))
        << screen(*design);
    EXPECT_TRUE(heard(Cue::error));
    EXPECT_TRUE(kept().empty());

    send(*design, idle(), 5.5f);
    press_setting(*design, "A Windows share or a NAS (SMB)");
    type(*design, "192.0.2.20/games");
    done(*design);
    type(*design, kUser);
    done(*design);
    type(*design, kPassword);
    done(*design);
    ASSERT_TRUE(wait_for(*design, "Looking for games on the network drives")) << screen(*design);
    EXPECT_EQ(kept(), (std::vector<std::string>{std::string("\\\\") + kNas + "\\games as kit"}));
}

// A search takes seconds, and its menu can be closed: what it finds then is
// shown to nobody. It took the place of whichever menu was open by then.
TEST_F(ConsoleDrives, ASearchGoneBackFromShowsNothing)
{
    keep_waiting("machines");
    auto design = show();
    Hold hold(held_);
    to_find(*design);
    send(*design, press(Action::confirm), 0.0f);
    ASSERT_EQ(menu_text(*design), "Looking for drives on your network…");
    // On its way: gone back from before that, it is not made at all.
    ASSERT_TRUE(
        until(*design, [&]()
              { return read("shares.txt").find("asking the stand-in") != std::string::npos; }))
        << read("shares.txt");
    send(*design, press(Action::back)); // the menu
    while (in_settings(*design))
        send(*design, press(Action::back));
    send(*design, press(Action::menu)); // the first title's own menu
    const std::string own = menu_text(*design);
    ASSERT_TRUE(own.starts_with("Launch | Details…")) << own;
    hold.release();
    for (int frame = 0; frame < 60; ++frame)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        send(*design, idle(), 0.0f);
    }
    EXPECT_EQ(menu_text(*design), own);
    send(*design, press(Action::back));
    EXPECT_FALSE(shows(*design, "Drives on your network")) << screen(*design);
}

// Gone back from one question and asking another: the answer shown is the
// last one's, not the first one's coming late.
TEST_F(ConsoleDrives, TheAnswerToTheLastQuestionIsShown)
{
    console_.set_servers(
        {hui::sys::SmbServer{kNas, "ATTIC"}, hui::sys::SmbServer{"192.0.2.21", "CELLAR"}});
    keep_waiting(kNas);
    auto design = show();
    Hold hold(held_);
    const std::string machines = "Drives on your network | ATTIC | CELLAR";
    sign_in(*design, kPassword, "ATTIC", machines);
    ASSERT_EQ(menu_text(*design), std::string("Asking ") + kNas + " for its shared folders…");
    send(*design, press(Action::back)); // ATTIC takes too long
    to_find(*design);
    send(*design, press(Action::confirm), 0.0f);
    ASSERT_EQ(menu_text(*design), "Looking for drives on your network…");
    hold.release();
    ASSERT_TRUE(until(*design, [&]() { return menu_text(*design) == machines; }))
        << menu_text(*design);
}

// A search left at the user's name leaves nothing behind: a drive typed in
// whole is tried as it was typed, not asked for its folders.
TEST_F(ConsoleDrives, ADriveTypedAfterASearchIsTriedAsItIsTyped)
{
    auto design = show();
    to_find(*design);
    send(*design, press(Action::confirm), 0.0f);
    ASSERT_TRUE(
        until(*design, [&]() { return menu_text(*design) == "Drives on your network | ATTIC"; }))
        << menu_text(*design);
    pick(*design, "ATTIC");
    send(*design, press(Action::back)); // not this one: the keyboard closes
    type_drive(*design, "192.0.2.20/films");
    EXPECT_FALSE(shows(*design, "Asking ")) << screen(*design);
    ASSERT_TRUE(until(*design, [&]() { return !kept().empty(); })) << screen(*design);
    EXPECT_EQ(kept(), (std::vector<std::string>{std::string("\\\\") + kNas + "\\films as kit"}));
}

// A drive that answers slowly is still being tried as the next one is typed
// in: each is kept as itself, with its password. The first one's answer was
// taken for the second.
TEST_F(ConsoleDrives, TwoDrivesAddedOneAfterTheOtherAreBothKept)
{
    const std::string games = std::string("\\\\") + kNas + "\\games";
    const std::string films = std::string("\\\\") + kNas + "\\films";
    keep_waiting(games);
    auto design = show();
    Hold hold(held_);
    type_drive(*design, "192.0.2.20/games");
    EXPECT_TRUE(says(*design, "Checking " + games + "…")) << screen(*design);
    send(*design, idle(), 1.0f);
    type_drive(*design, "192.0.2.20/films");
    EXPECT_TRUE(says(*design, "Checking " + films + "…")) << screen(*design);
    send(*design, idle(), 1.0f);
    EXPECT_TRUE(kept().empty());
    hold.release();
    ASSERT_TRUE(until(*design, [&]() { return kept().size() == 2; })) << screen(*design);
    EXPECT_EQ(kept(), (std::vector<std::string>{games + " as kit", films + " as kit"}));
    for (const char *id : {"s1", "s2"})
        EXPECT_EQ(hui::orion::read_service_key(dir_, hui::orion::share_password_key(id)), kPassword)
            << id;
    // Both are looked through, the second after the first.
    EXPECT_TRUE(until(*design, [&]() { return found("s1:notes.txt") && found("s2:reel.txt"); }))
        << read("share-games.tsv");
}

// A drive added while the others are being looked through is looked through
// after them, and no error is heard: its games waited for the next start.
TEST_F(ConsoleDrives, ADriveAddedDuringALookThroughHasItsTurn)
{
    keep();
    keep_waiting(std::string("\\\\") + kNas + "\\games");
    auto design = show();
    Hold hold(held_);
    to_find(*design);
    send(*design, nav(Direction::down)); // Look for games again
    send(*design, press(Action::confirm));
    ASSERT_TRUE(says(*design, "Looking for games on the network drives…")) << screen(*design);
    // Asked again: it is still at it.
    listen();
    send(*design, press(Action::confirm));
    EXPECT_TRUE(heard(Cue::error));
    EXPECT_TRUE(says(*design, "Still looking on the network drives")) << screen(*design);
    send(*design, idle(), 6.0f);
    listen();
    post("/smb", std::string("smb_address=%5C%5C192.0.2.20%5Cfilms&smb_user=kit&smb_password=") +
                     kPassword);
    ASSERT_TRUE(hears(*design, Cue::select)) << screen(*design); // it was noticed
    EXPECT_FALSE(heard(Cue::error));
    EXPECT_EQ(said(*design).back(), "Looking for games on the network drives…");
    context_.rescan_requested = false;
    hold.release();
    ASSERT_TRUE(until(*design, [&]() { return context_.rescan_requested; })) << screen(*design);
    EXPECT_TRUE(found("s1:notes.txt")) << read("share-games.tsv");
    EXPECT_TRUE(found("s2:reel.txt")) << read("share-games.tsv");
}

// The drives ORION keeps are looked through a little after it opens, and
// again when asked: what they hold is listed for the library.
TEST_F(ConsoleDrives, TheDrivesAreLookedThroughAsOrionOpens)
{
    keep();
    auto design = show();
    for (int frame = 0; frame < 27; ++frame)
        send(*design, idle(), 0.5f);
    EXPECT_FALSE(std::filesystem::exists(dir_ + "/share-games.tsv"));
    context_.rescan_requested = false;
    send(*design, idle(), 1.0f);
    ASSERT_TRUE(until(*design, [&]() { return context_.rescan_requested; })) << screen(*design);
    EXPECT_EQ(found().size(), 3u);
    EXPECT_FALSE(shows(*design, "Network drive: ")) << screen(*design); // nothing went wrong

    // A game added on the drive since: found when the player asks.
    write(nas_ + "/gba/Rune Song.gba", "a third");
    to_find(*design);
    send(*design, nav(Direction::down));
    send(*design, idle(), kUnfold);
    EXPECT_TRUE(shows(*design, "3 files found")) << screen(*design);
    context_.rescan_requested = false;
    send(*design, press(Action::confirm));
    EXPECT_TRUE(played(Cue::select));
    EXPECT_TRUE(says(*design, "Looking for games on the network drives…")) << screen(*design);
    ASSERT_TRUE(until(*design, [&]() { return context_.rescan_requested; })) << screen(*design);
    EXPECT_EQ(found().size(), 4u);
    send(*design, idle(), kUnfold);
    EXPECT_TRUE(shows(*design, "4 files found")) << screen(*design);
}

// A drive that does not answer (a NAS asleep) is said, and keeps what an
// earlier look found on it: its games do not leave the library.
TEST_F(ConsoleDrives, ADriveAsleepKeepsWhatWasFound)
{
    const std::string awake = keep();
    const std::string asleep = keep("192.0.2.99"); // no machine is there
    write(dir_ + "/share-games.tsv",
          hui::orion::share_files_text({{asleep, "gba/Old Find.gba", 12},
                                        {asleep, "snes/Older Find.sfc", 13},
                                        {awake, "gba/Gone Since.gba", 14}}));
    auto design = show();
    for (int frame = 0; frame < 29; ++frame)
        send(*design, idle(), 0.5f);
    ASSERT_TRUE(
        wait_for(*design, "Network drive: \\\\192.0.2.99\\games: the server did not answer"))
        << screen(*design);
    EXPECT_EQ(found(), (std::vector<std::string>{
                           awake + ":gba/Moss Engine.gba", awake + ":notes.txt",
                           awake + ":snes/Quiet Orbit.sfc", asleep + ":gba/Old Find.gba",
                           asleep + ":snes/Older Find.sfc"}));
    EXPECT_NE(read("shares.txt").find("games scan: \\\\192.0.2.99\\games: Timeout expired"),
              std::string::npos);
}

// A game the library lists from a drive is copied to the console the first
// time it is played, then started in the emulator that plays it.
TEST_F(ConsoleDrives, AGameOnADriveIsCopiedThenStarted)
{
    install_retroarch();
    const std::string id = keep();
    hui::library::Title &amber = game("Amber Vault");
    amber.remote = "smb://" + id + "/gba/Amber Vault.bin";
    const std::string file = amber.path;
    std::filesystem::remove(file);
    write(nas_ + "/gba/Amber Vault.bin", "the game, from the drive");
    const auto held = std::make_shared<std::atomic<bool>>(false);
    console_.set_drive_pace(
        [held](const std::string &)
        {
            while (held->load())
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
        });
    auto design = show(in_view("list"));
    Hold hold(held);
    started(*design);
    to_emulators(*design);
    EXPECT_TRUE(says(*design, "GBA  \xc2\xb7  On a network drive")) << screen(*design);
    listen();
    send(*design, press(Action::confirm), 0.0f);
    EXPECT_TRUE(played(Cue::select));
    EXPECT_TRUE(says(*design, "Copying Amber Vault from the network drive…")) << screen(*design);
    // On its way, the note, the status line and Activity all say from
    // where: "from RomM" was said of it, which may not even be set up.
    ASSERT_TRUE(wait_for(*design, "Copying Amber Vault from the network drive  ·  "))
        << screen(*design);
    EXPECT_FALSE(mentions(*design, "from RomM")) << screen(*design);
    send(*design, press(Action::l3));
    send(*design, idle(), 0.5f);
    EXPECT_TRUE(says(*design, "Copying Amber Vault from the network drive  ·  0 MB"))
        << screen(*design);
    EXPECT_FALSE(mentions(*design, "from RomM")) << screen(*design);
    send(*design, press(Action::back));
    EXPECT_EQ(starts(), 0);
    hold.release();
    ASSERT_TRUE(hears(*design, Cue::launch)) << screen(*design);
    std::string copied;
    hui::save::read_file(file, &copied, 4096);
    EXPECT_EQ(copied, "the game, from the drive");
    EXPECT_FALSE(std::filesystem::exists(file + ".part"));
    EXPECT_EQ(starts(), 1);
    EXPECT_EQ(lines(read("launch-request.txt"))[0], kRetroArch);
    closes(*design);
    send(*design, press(Action::l3));
    EXPECT_TRUE(says(*design, "Copied Amber Vault from the network drive")) << screen(*design);
}

// A disc's sheet names the files that hold the disc. It came alone, and no
// emulator found a disc by it.
TEST_F(ConsoleDrives, ADiscComesWithItsTracks)
{
    keep();
    disc("Cinder Atlas", "Fen.cue", true);
    write(nas_ + "/psx/Fen.cue", "FILE \"Fen (Track 1).bin\" BINARY\n"
                                 "FILE \"Fen (Track 2).bin\" BINARY\n");
    write(nas_ + "/psx/Fen (Track 1).bin", "the game");
    write(nas_ + "/psx/Fen (Track 2).bin", "a song");
    write(nas_ + "/psx/Moor.bin", "another game");
    auto design = show();
    started(*design);
    to_discs(*design);
    listen();
    send(*design, press(Action::confirm));
    ASSERT_TRUE(hears(*design, Cue::launch)) << screen(*design);
    EXPECT_EQ(starts(), 1);
    EXPECT_EQ(copied(),
              (std::vector<std::string>{"Fen (Track 1).bin", "Fen (Track 2).bin", "Fen.cue"}));
    EXPECT_NE(read("retroarch-args.txt").find(copies() + "Fen.cue"), std::string::npos)
        << read("retroarch-args.txt");
}

// A list, from which the emulator changes the discs, with a disc that is a
// sheet itself.
TEST_F(ConsoleDrives, AListComesWithItsDiscs)
{
    keep();
    disc("Cinder Atlas", "Vale.m3u", true);
    write(nas_ + "/psx/Vale.m3u", "Vale (Disc 1).cue\nVale (Disc 2).chd\n");
    write(nas_ + "/psx/Vale (Disc 1).cue", "FILE \"Vale (Disc 1).bin\" BINARY\n");
    write(nas_ + "/psx/Vale (Disc 1).bin", "the first");
    write(nas_ + "/psx/Vale (Disc 2).chd", "the second");
    auto design = show();
    started(*design);
    to_discs(*design);
    listen();
    send(*design, press(Action::confirm));
    ASSERT_TRUE(hears(*design, Cue::launch)) << screen(*design);
    EXPECT_EQ(copied(), (std::vector<std::string>{"Vale (Disc 1).bin", "Vale (Disc 1).cue",
                                                  "Vale (Disc 2).chd", "Vale.m3u"}));
    EXPECT_NE(read("retroarch-args.txt").find(copies() + "Vale.m3u"), std::string::npos)
        << read("retroarch-args.txt");
}

// A sheet whose disc is nowhere starts nothing: what is missing is said, and
// nothing stays that would count as the game the next time.
TEST_F(ConsoleDrives, ASheetWithoutItsDiscIsNotStarted)
{
    keep();
    disc("Cinder Atlas", "Fen.cue", true);
    write(nas_ + "/psx/Fen.cue", "FILE \"Fen (Track 1).bin\" BINARY\n"
                                 "FILE \"Fen (Track 2).bin\" BINARY\n");
    auto design = show();
    started(*design);
    to_discs(*design);
    listen();
    send(*design, press(Action::confirm));
    ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design);
    EXPECT_TRUE(says(*design, "Could not copy Cinder Atlas: Fen (Track 1).bin: No such file or "
                              "directory"))
        << screen(*design);
    send(*design, idle(), 1.0f);
    EXPECT_FALSE(heard(Cue::launch));
    EXPECT_EQ(starts(), 0);
    EXPECT_EQ(copied(), std::vector<std::string>());
}

// An image that was given another name, while its sheet names the old one: no
// emulator finds the disc by that sheet.
TEST_F(ConsoleDrives, ADiscWhoseSheetIsStaleStartsFromItsImage)
{
    keep();
    disc("Cinder Atlas", "Fen.cue");
    write(copies() + "Fen.cue", "FILE \"fen-rip.bin\" BINARY\n");
    write(copies() + "Fen.bin", "a disc");
    auto design = show();
    started(*design);
    to_discs(*design);
    send(*design, press(Action::confirm));
    EXPECT_TRUE(played(Cue::launch)) << screen(*design);
    EXPECT_EQ(starts(), 1);
    const std::string args = read("retroarch-args.txt");
    EXPECT_NE(args.find(copies() + "Fen.bin"), std::string::npos) << args;
    EXPECT_EQ(args.find("Fen.cue"), std::string::npos) << args;
    EXPECT_NE(read("launch.txt").find("its sheet names files that are not there"),
              std::string::npos);
}

// Deleting what was copied takes all that came with it, named in the question:
// what stayed would be a disc no tile is left for.
TEST_F(ConsoleDrives, ACopiedListGoesWithItsDiscs)
{
    keep();
    disc("Cinder Atlas", "Vale.m3u");
    disc("Dusk Harbour", "Vale (Disc 1).chd"); // these are games of their own as well
    disc("Ember Run", "Fen.chd");
    write(copies() + "Vale.m3u", "Vale (Disc 1).chd\nVale (Disc 2).chd\n");
    for (const char *file : {"Vale (Disc 1).chd", "Vale (Disc 2).chd", "Fen.chd"})
        write(copies() + file, "a disc");
    auto design = show();
    to_discs(*design);
    choose(*design, "Remove…");
    pick(*design, "Delete the game file…");
    EXPECT_TRUE(says(*design, "Delete Cinder Atlas?")) << screen(*design);
    EXPECT_TRUE(says(*design, "Its game files are erased for good.")) << screen(*design);
    EXPECT_TRUE(says(*design, "Vale (Disc 1).chd")) << screen(*design);
    EXPECT_TRUE(says(*design, "Vale (Disc 2).chd")) << screen(*design);
    EXPECT_FALSE(mentions(*design, "Fen.chd")) << screen(*design);
    context_.rescan_requested = false;
    hold_delete(*design);
    EXPECT_TRUE(heard(Cue::erase));
    EXPECT_EQ(copied(), std::vector<std::string>{"Fen.chd"});
    EXPECT_EQ(on_bar(*design, "Emulators"), 3) << screen(*design);
    EXPECT_TRUE(says(*design, "Ember Run")) << screen(*design);
    // The drive has them all still, and the library lists them from there.
    EXPECT_TRUE(context_.rescan_requested);
}

// Ticked together with one of its discs, the disc was said not to have been
// deleted: it was gone with its list.
TEST_F(ConsoleDrives, AListTickedWithItsDiscGoesOnce)
{
    keep();
    disc("Cinder Atlas", "Vale.m3u");
    disc("Dusk Harbour", "Vale (Disc 2).chd");
    write(copies() + "Vale.m3u", "Vale (Disc 1).chd\nVale (Disc 2).chd\n");
    write(copies() + "Vale (Disc 1).chd", "a disc");
    write(copies() + "Vale (Disc 2).chd", "a disc");
    auto design = show();
    to_discs(*design);
    choose(*design, "Select several…");
    send(*design, nav(Direction::right));
    send(*design, press(Action::confirm));
    send(*design, press(Action::menu));
    pick(*design, "Delete…");
    EXPECT_TRUE(says(*design, "Delete 2 titles?")) << screen(*design);
    hold_delete(*design);
    EXPECT_TRUE(says(*design, "3 files deleted")) << screen(*design);
    EXPECT_FALSE(mentions(*design, "could not be deleted")) << screen(*design);
    EXPECT_TRUE(heard(Cue::erase));
    EXPECT_EQ(copied(), std::vector<std::string>());
    EXPECT_EQ(on_bar(*design, "Emulators"), 3) << screen(*design);
}

// A drive typed on a phone, on ORION's own page: tried from there, and once
// it opens ORION keeps it and looks through it.
TEST_F(ConsoleDrives, ADriveAddedOnAPhoneIsLookedThrough)
{
    auto design = show();
    send(*design, idle(), 0.5f);
    const std::string form = "smb_address=%5C%5C192.0.2.20%5Cgames&smb_user=kit&smb_password=";
    // A password the machine refuses: the page says why, and nothing is kept.
    const std::string refused = post("/smb", form + "wrong");
    EXPECT_NE(refused.find("The user name or password is wrong"), std::string::npos) << refused;
    EXPECT_TRUE(kept().empty());
    context_.rescan_requested = false;
    listen();
    const std::string added = post("/smb", form + kPassword);
    EXPECT_NE(added.find("It opened, and it is added"), std::string::npos) << added;
    // Looked through now, and said: not left to the look ORION takes by
    // itself a while after it opens.
    ASSERT_TRUE(wait_for(*design, "Looking for games on the network drives")) << screen(*design);
    EXPECT_TRUE(heard(Cue::select));
    ASSERT_TRUE(until(*design, [&]() { return context_.rescan_requested; })) << screen(*design);
    EXPECT_EQ(kept(), (std::vector<std::string>{std::string("\\\\") + kNas + "\\games as kit"}));
    EXPECT_EQ(hui::orion::read_service_key(dir_, hui::orion::share_password_key("s1")), kPassword);
    EXPECT_EQ(found(), (std::vector<std::string>{"s1:gba/Moss Engine.gba", "s1:notes.txt",
                                                 "s1:snes/Quiet Orbit.sfc"}));
    // The page never shows a password, and the drives' log never holds one.
    EXPECT_EQ(added.find(kPassword), std::string::npos);
    EXPECT_EQ(read("shares.txt").find(kPassword), std::string::npos) << read("shares.txt");
}

// A game the drive no longer has is not started, and says why.
TEST_F(ConsoleDrives, AGameTheDriveNoLongerHasIsNotStarted)
{
    install_retroarch();
    const std::string id = keep();
    hui::library::Title &amber = game("Amber Vault");
    amber.remote = "smb://" + id + "/gba/Amber Vault.bin";
    const std::string file = amber.path;
    std::filesystem::remove(file);
    auto design = show();
    started(*design);
    to_emulators(*design);
    listen();
    send(*design, press(Action::confirm));
    ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design);
    EXPECT_TRUE(shows(*design, "Could not copy Amber Vault: ")) << screen(*design);
    send(*design, idle(), 1.0f);
    EXPECT_FALSE(std::filesystem::exists(file));
    EXPECT_FALSE(heard(Cue::launch));
    EXPECT_EQ(starts(), 0);
}

} // namespace
