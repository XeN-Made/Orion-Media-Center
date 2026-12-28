// ORION Media Center - Tests: box art goes to another folder while the player goes on.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "console_scenes.hpp"
#include "slow_file.hpp"

#include "core/i18n.hpp"
#include "library/art_match.hpp"
#include "orion/art_fetcher.hpp"
#include "orion/prefs.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <thread>

namespace
{

namespace fs = std::filesystem;
using hui::Action;
using hui::Direction;
using hui::audio::Cue;
using hui::orion::LibraryPrefs;
using hui::testing::Hold;
using hui::testing::SlowFile;
using hui::testing::StandInConsole;

constexpr const char *kRow = "Looked in first, and where downloads go";
constexpr const char *kGba = "/Nintendo - Game Boy Advance";
constexpr const char *kAmber = "/Nintendo - Game Boy Advance/Amber Vault.png";
constexpr const char *kBrass = "/Nintendo - Super Nintendo Entertainment System/Brass Meridian.png";
constexpr const char *kDusk = "/Sony - PlayStation Portable/Dusk Harbour.png";

// A console with two covers in ORION's own folder, and a USB drive.
class ConsoleArtMove : public hui::testing::ConsoleScenes
{
  protected:
    void SetUp() override
    {
        ConsoleScenes::SetUp();
        library_.drives_root = dir_ + "/console";
        own_ = dir_ + "/art";
        drive_ = library_.drives_root + "/mnt/usb0";
        usb_ = drive_ + "/ORION/art";
        ext_ = library_.drives_root + "/mnt/ext0/ORION/art";
        write(own_ + kAmber, "a cover");
        write(own_ + kBrass, "another");
        write(drive_ + "/roms/readme.txt", "a drive");
    }
    LibraryPrefs saved() const
    {
        return hui::orion::load_prefs(dir_, library_.drives_root);
    }
    // Where the app looks for covers the next time it goes over the games
    // (src/main.cpp).
    std::string in_use() const
    {
        return hui::orion::art_folder(saved(), dir_, library_.drives_root);
    }
    // With nothing looked for on the network.
    std::unique_ptr<hui::app::Concept> quiet(LibraryPrefs prefs = {})
    {
        prefs.auto_art = false;
        return show(prefs);
    }
    // The launch helper answers which drives there are: the lines of its report
    // for those beside the console's own storage. The console has a small
    // placeholder in every other slot.
    void helper_sees(hui::app::Concept &design, const std::string &drives)
    {
        write(dir_ + "/drives-space.txt", "/data\t800000000000\t500000000000\n" + drives);
        send(design, idle(), 1.0f); // it is read
    }
    // The row of the folder, with ORION up and its helper's answer read. The one
    // asked for as Settings opened comes too late: it is older than the choice.
    void to_row(hui::app::Concept &design, const std::string &drives)
    {
        started(design);
        helper_sees(design, drives);
        to_setting(design, kRow);
        helper_sees(design, drives);
    }
    // The helper is sent for once more.
    bool asks_the_helper(hui::app::Concept &design)
    {
        const int before = console_.sent("orion-launcher");
        return until(design, [&]() { return console_.sent("orion-launcher") > before; });
    }
    // Until the app is asked to look for every picture in the new folder.
    bool arrived(hui::app::Concept &design)
    {
        return until(design, [&]() { return context_.rescan_requested; });
    }
    // libretro's thumbnails have a cover of two of the games, and every other
    // site has nothing. The first of them waits while held_ is set.
    void serve()
    {
        const std::string base = std::string(hui::orion::ArtFetcher::kBase) + "/";
        std::map<std::string, std::string> pages;
        for (const hui::testing::SceneGame &game : hui::testing::kSceneGames)
            pages[base + hui::library::url_encode(game.system) + "/Named_Boxarts/"] = "";
        for (const std::string cover : {kAmber, kDusk})
        {
            const std::size_t name = cover.rfind('/');
            const std::string folder =
                base + hui::library::url_encode(cover.substr(1, name - 1)) + "/Named_Boxarts/";
            const std::string file = hui::library::url_encode(cover.substr(name + 1));
            pages[folder] = "<a href=\"" + file + "\">";
            pages[folder + file] = std::string("\x89PNG\r\n\x1a\n", 8) + "from the network";
        }
        console_.set_web(
            [pages, held = held_](const StandInConsole::Request &asked)
            {
                while (asked.url.find("Amber") != std::string::npos && held->load())
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                StandInConsole::Answer answer;
                const auto page = pages.find(asked.url);
                answer.ok = page != pages.end();
                if (answer.ok)
                    answer.body = page->second;
                else
                    answer.error = "HTTP 404";
                return answer;
            });
    }

    std::string own_;   // ORION's own box art folder
    std::string drive_; // the USB drive,
    std::string usb_;   // and the folder ORION makes on it
    std::string ext_;   // that of the extended storage
    std::shared_ptr<std::atomic<bool>> held_ = std::make_shared<std::atomic<bool>>(false);
};

// The pictures are copied beside the screen, and the folder they were in stays
// in use until the last of them has arrived. The row and Activity say how far
// it is. The whole folder was copied before the next frame was drawn.
TEST_F(ConsoleArtMove, TheFolderInUseStaysUntilAllOfItHasArrived)
{
    auto design = quiet();
    SlowFile slow(own_ + kGba + "/Later.png");
    if (!slow.made())
        GTEST_SKIP() << "no FIFOs in " << own_;
    next_setting(*design, kRow);
    EXPECT_TRUE(shows_path(*design, "Box art folder: ", usb_)) << screen(*design);
    EXPECT_TRUE(shows_path(*design, std::string(kRow) + ": ", usb_)) << screen(*design);
    EXPECT_EQ(saved().art_dir, usb_);
    EXPECT_FALSE(fs::exists(usb_));
    ASSERT_TRUE(until(*design, [&]() { return slow.being_read(); }));
    send(*design, idle());
    // (A row's description is set word by word.)
    EXPECT_TRUE(says(*design, "Copying box art · 1 of 3")) << screen(*design);
    EXPECT_EQ(in_use(), own_);
    EXPECT_FALSE(context_.rescan_requested);
    // The player goes on: Settings are shut, and Activity has it.
    send(*design, press(Action::back));
    send(*design, press(Action::back));
    EXPECT_FALSE(in_settings(*design)) << screen(*design);
    send(*design, press(Action::l3));
    EXPECT_TRUE(says(*design, "Copying box art  ·  1 of 3")) << screen(*design);
    listen();
    slow.finish("later");
    ASSERT_TRUE(hears(*design, Cue::complete)) << screen(*design);
    EXPECT_TRUE(shows_path(*design, "Box art copied to ", usb_)) << screen(*design);
    EXPECT_TRUE(context_.rescan_requested);
    EXPECT_EQ(saved().art_dir, usb_);
    EXPECT_FALSE(saved().art_from);
    EXPECT_EQ(in_use(), usb_);
    for (const char *cover : {kAmber, kBrass})
    {
        EXPECT_TRUE(fs::exists(usb_ + cover)) << cover;
        EXPECT_TRUE(fs::exists(own_ + cover)) << cover; // nothing is taken away
    }
    // Its row names the folder again.
    send(*design, press(Action::back));
    to_setting(*design, kRow);
    EXPECT_TRUE(shows_path(*design, std::string(kRow) + ": ", usb_)) << screen(*design);
}

// On the way to the extended storage the USB drive is passed by: it gets
// nothing.
TEST_F(ConsoleArtMove, AFolderPassedByGetsNothing)
{
    write(library_.drives_root + "/mnt/ext0/readme.txt", "a drive");
    auto design = quiet();
    next_setting(*design, kRow);
    EXPECT_EQ(saved().art_dir, usb_);
    send(*design, nav(Direction::right));
    EXPECT_EQ(saved().art_dir, ext_);
    ASSERT_TRUE(arrived(*design)) << screen(*design);
    EXPECT_TRUE(fs::exists(ext_ + kAmber));
    EXPECT_TRUE(fs::exists(ext_ + kBrass));
    EXPECT_FALSE(fs::exists(drive_ + "/ORION"));
    EXPECT_EQ(in_use(), ext_);
}

// Back to the folder in use nothing is copied, or no more of it: that one was
// in use all the time.
TEST_F(ConsoleArtMove, BackToTheFolderInUseIsNoMove)
{
    auto design = quiet();
    next_setting(*design, kRow);
    send(*design, nav(Direction::left));
    EXPECT_EQ(saved().art_dir, "");
    EXPECT_FALSE(saved().art_from);
    send(*design, idle(), 5.0f);
    wait_a_while(*design);
    EXPECT_FALSE(fs::exists(drive_ + "/ORION"));
    // The same while they are copied.
    SlowFile slow(own_ + kGba + "/Later.png");
    if (!slow.made())
        GTEST_SKIP() << "no FIFOs in " << own_;
    send(*design, nav(Direction::right));
    ASSERT_TRUE(until(*design, [&]() { return slow.being_read(); }));
    send(*design, nav(Direction::left));
    EXPECT_TRUE(shows_path(*design, std::string(kRow) + ": ", own_)) << screen(*design);
    slow.finish("later");
    wait_a_while(*design);
    EXPECT_FALSE(fs::exists(usb_ + kBrass));
    EXPECT_FALSE(context_.rescan_requested);
    EXPECT_FALSE(saved().art_from);
    EXPECT_EQ(in_use(), own_);
}

// A drive that takes no pictures: they stay in use where they are, and ORION
// says so, and why, in the language chosen since too. It does not try again by
// itself, but it does once it is opened again.
TEST_F(ConsoleArtMove, WhatCannotBeCopiedStaysWhereItIs)
{
    library_.themes_dir = std::string(HUI_SOURCE_DIR) + "/assets/themes"; // languages beside them
    write(drive_ + "/ORION", "a file, where the folder goes");
    {
        auto design = quiet();
        to_setting(*design, kRow);
        listen();
        send(*design, nav(Direction::right));
        ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design);
        const std::string stays = "Box art stays in ";
        EXPECT_TRUE(shows_path(*design, stays, own_)) << screen(*design);
        EXPECT_EQ(saved().art_dir, usb_);
        EXPECT_EQ(in_use(), own_);
        EXPECT_FALSE(context_.rescan_requested);
        // Under its row, once the note is gone.
        send(*design, idle(), 9.0f);
        EXPECT_TRUE(shows_path(*design, stays, own_)) << screen(*design);
        EXPECT_TRUE(mentions(*design, "(errno ")) << screen(*design);
        speak(*design, "de");
        EXPECT_EQ(hui::i18n::tr("Folders"), "Ordner");
        to_setting(*design, "Cover bleiben in");
        fs::remove(drive_ + "/ORION");
        wait_a_while(*design);
        send(*design, idle(), 20.0f);
        wait_a_while(*design);
        EXPECT_FALSE(fs::exists(usb_));
        hui::i18n::use(nullptr);
    }
    LibraryPrefs prefs = saved();
    prefs.language = "en";
    auto again = quiet(prefs);
    EXPECT_EQ(in_use(), own_);
    ASSERT_TRUE(arrived(*again)) << screen(*again);
    EXPECT_TRUE(fs::exists(usb_ + kBrass));
    EXPECT_EQ(in_use(), usb_);
}

// The drive chosen is not there. A console's empty slot has room for some files,
// which are gone when it is switched off: nothing is made in it. ORION says so,
// once, and box art stays in use where it is until the drive is plugged in.
TEST_F(ConsoleArtMove, ADriveThatIsNotThereGetsNothing)
{
    const std::string slot = library_.drives_root + "/mnt/ext0";
    fs::create_directories(slot); // which the console keeps
    const std::string drives = "/mnt/usb0\t64000000000\t60000000000\n"
                               "/mnt/ext0\t2097152\t1720320\n";
    auto design = quiet();
    to_row(*design, drives);
    send(*design, nav(Direction::right));
    send(*design, nav(Direction::right));
    EXPECT_EQ(saved().art_dir, ext_);
    ASSERT_TRUE(asks_the_helper(*design));
    listen();
    send(*design, idle(), 1.0f);
    EXPECT_EQ(times(Cue::error), 0) << "it has not answered yet";
    helper_sees(*design, drives);
    ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design);
    EXPECT_TRUE(shows_path(*design, "Box art stays in ", own_)) << screen(*design);
    EXPECT_TRUE(mentions(*design, "the drive is not plugged in")) << screen(*design);
    const int asked = console_.sent("orion-launcher");
    listen();
    send(*design, idle(), 20.0f);
    wait_a_while(*design);
    EXPECT_EQ(times(Cue::error), 0);
    EXPECT_EQ(console_.sent("orion-launcher"), asked);
    EXPECT_TRUE(shows_path(*design, "Box art stays in ", own_)) << screen(*design); // its row
    EXPECT_TRUE(fs::is_empty(slot));
    EXPECT_FALSE(context_.rescan_requested);
    ASSERT_TRUE(saved().art_from);
    EXPECT_EQ(*saved().art_from, "");
    EXPECT_EQ(in_use(), own_);
    write(slot + "/readme.txt", "a drive");
    ASSERT_TRUE(arrived(*design)) << screen(*design); // nobody tells ORION of the drive
    EXPECT_TRUE(fs::exists(ext_ + kAmber));
    EXPECT_TRUE(fs::exists(ext_ + kBrass));
    EXPECT_FALSE(saved().art_from);
    EXPECT_EQ(in_use(), ext_);
}

// A drive with nothing on it looks like a slot with none, and the launch helper
// tells them apart. It is asked for each choice: what it said as Settings opened
// may be old, both ways.
TEST_F(ConsoleArtMove, AnEmptyDriveIsToldFromNoneAtAll)
{
    const std::string slot = library_.drives_root + "/mnt/ext0";
    const std::string none = "/mnt/ext0\t2097152\t1720320\n";
    const std::string empty = "/mnt/ext0\t1000000000000\t1000000000000\n";
    for (const bool there : {false, true})
    {
        SCOPED_TRACE(there ? "plugged in since" : "pulled out since");
        fs::remove_all(slot);
        fs::create_directories(slot);
        auto design = quiet();
        to_row(*design, there ? none : empty);
        send(*design, nav(Direction::right));
        send(*design, nav(Direction::right));
        ASSERT_TRUE(asks_the_helper(*design));
        EXPECT_TRUE(fs::is_empty(slot));
        listen();
        helper_sees(*design, there ? empty : none);
        ASSERT_TRUE(hears(*design, there ? Cue::complete : Cue::error)) << screen(*design);
        EXPECT_EQ(fs::exists(ext_ + kAmber), there);
        EXPECT_EQ(fs::is_empty(slot), !there);
        EXPECT_EQ(in_use(), there ? ext_ : own_);
        if (there)
            continue;
        // An empty one is plugged in: the helper sees it when Settings is
        // opened again.
        while (in_settings(*design))
            send(*design, press(Action::back));
        to_setting(*design, "Box art stays in ");
        EXPECT_TRUE(fs::is_empty(slot));
        listen();
        helper_sees(*design, empty);
        ASSERT_TRUE(hears(*design, Cue::complete)) << screen(*design);
        EXPECT_TRUE(fs::exists(ext_ + kAmber));
        EXPECT_EQ(in_use(), ext_);
        context_.rescan_requested = false;
    }
}

// The drive is pulled out after it was chosen, before the first of them is
// copied. That there was something on it says so, where the launch helper does
// not answer.
TEST_F(ConsoleArtMove, ADrivePulledOutBeforeTheFirstGetsNothing)
{
    for (const bool answers : {true, false})
    {
        SCOPED_TRACE(answers ? "the helper answers" : "it does not");
        auto design = quiet();
        to_row(*design, "/mnt/usb0\t64000000000\t60000000000\n");
        send(*design, nav(Direction::right));
        EXPECT_EQ(saved().art_dir, usb_);
        fs::rename(drive_, dir_ + "/pulled out");
        fs::create_directory(drive_); // which the console keeps
        ASSERT_TRUE(asks_the_helper(*design));
        listen();
        if (answers)
            helper_sees(*design, "/mnt/usb0\t2097152\t1720320\n");
        ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design);
        EXPECT_TRUE(mentions(*design, "the drive is not plugged in")) << screen(*design);
        EXPECT_TRUE(fs::is_empty(drive_));
        EXPECT_EQ(in_use(), own_);
        fs::remove(drive_);
        fs::rename(dir_ + "/pulled out", drive_);
        ASSERT_TRUE(arrived(*design)) << screen(*design);
        EXPECT_TRUE(fs::exists(usb_ + kBrass));
        EXPECT_EQ(in_use(), usb_);
        context_.rescan_requested = false;
        fs::remove_all(drive_ + "/ORION");
    }
}

// Nobody can tell whether there is a drive: no program on the console runs the
// launch helper. It is tried then.
TEST_F(ConsoleArtMove, AnEmptyDriveIsTriedWhereNobodyCanTell)
{
    const std::string slot = library_.drives_root + "/mnt/ext0";
    fs::create_directories(slot);
    auto design = quiet();
    started(*design);
    to_setting(*design, kRow);
    send(*design, nav(Direction::right));
    send(*design, nav(Direction::right));
    ASSERT_TRUE(asks_the_helper(*design));
    send(*design, idle(), 10.0f);
    wait_a_while(*design);
    EXPECT_TRUE(fs::is_empty(slot));
    ASSERT_TRUE(arrived(*design)) << screen(*design);
    EXPECT_TRUE(fs::exists(ext_ + kAmber));
}

// ORION opens, and the drive chosen the last time is still not there. Nobody is
// told of it once more; its row in Settings says so.
TEST_F(ConsoleArtMove, AMissingDriveIsToldOfWhenItIsChosen)
{
    const std::string slot = library_.drives_root + "/mnt/ext0";
    fs::create_directories(slot);
    const std::string none = "/mnt/ext0\t2097152\t1720320\n";
    LibraryPrefs prefs;
    prefs.art_dir = ext_;
    prefs.art_from = "";
    auto design = quiet(prefs);
    started(*design);
    helper_sees(*design, none);
    listen();
    ASSERT_TRUE(asks_the_helper(*design)); // before they set out
    helper_sees(*design, none);
    send(*design, idle(), 20.0f);
    wait_a_while(*design);
    EXPECT_EQ(times(Cue::error), 0) << screen(*design);
    EXPECT_FALSE(shows(*design, "Box art stays in ")) << screen(*design);
    EXPECT_TRUE(fs::is_empty(slot));
    EXPECT_EQ(in_use(), own_);
    to_setting(*design, "Box art stays in ");
    write(slot + "/readme.txt", "a drive");
    ASSERT_TRUE(arrived(*design)) << screen(*design);
    EXPECT_TRUE(fs::exists(ext_ + kBrass));
    EXPECT_EQ(in_use(), ext_);
}

// ORION was closed as they were copied: at its next start the rest of them
// comes along.
TEST_F(ConsoleArtMove, TheRestComesAtTheNextStart)
{
    write(usb_ + kAmber, "it came already");
    LibraryPrefs prefs;
    prefs.art_dir = usb_;
    prefs.art_from = "";
    auto design = quiet(prefs);
    EXPECT_EQ(in_use(), own_);
    EXPECT_FALSE(fs::exists(usb_ + kBrass));
    ASSERT_TRUE(arrived(*design)) << screen(*design);
    EXPECT_TRUE(fs::exists(usb_ + kBrass));
    EXPECT_FALSE(saved().art_from);
    EXPECT_EQ(in_use(), usb_);
}

// The drive they were on is not there: the new folder is in use without them,
// and they come once it is back.
TEST_F(ConsoleArtMove, TheRestComesWithItsDrive)
{
    LibraryPrefs prefs;
    prefs.art_dir = usb_;
    prefs.art_from = ext_;
    auto design = quiet(prefs);
    EXPECT_EQ(in_use(), usb_);
    send(*design, idle(), 9.0f);
    wait_a_while(*design);
    EXPECT_FALSE(fs::exists(usb_));
    EXPECT_FALSE(context_.rescan_requested);
    ASSERT_TRUE(saved().art_from);
    EXPECT_EQ(*saved().art_from, ext_);
    fs::create_directories(fs::path(ext_).parent_path());
    fs::rename(own_, ext_);
    ASSERT_TRUE(arrived(*design)) << screen(*design); // nobody tells ORION of the drive
    EXPECT_TRUE(fs::exists(usb_ + kAmber));
    EXPECT_TRUE(fs::exists(usb_ + kBrass));
    EXPECT_FALSE(saved().art_from);
}

// The drive they were on is pulled out while the last of them are copied, all of
// which were listed before. The new folder is in use with what has come, and the
// rest comes once the drive is back. It was taken for all there is.
TEST_F(ConsoleArtMove, ADrivePulledOutBringsTheRestLater)
{
    library_.themes_dir = std::string(HUI_SOURCE_DIR) + "/assets/themes"; // languages beside them
    const fs::path slot = library_.drives_root + "/mnt/ext0";
    fs::create_directories(fs::path(ext_).parent_path());
    fs::rename(own_, ext_);
    LibraryPrefs prefs;
    prefs.art_dir = ext_;
    auto design = quiet(prefs);
    SlowFile slow(fs::path(ext_ + kBrass).parent_path().string() + "/A slow one.png");
    if (!slow.made())
        GTEST_SKIP() << "no FIFOs in " << ext_;
    to_setting(*design, kRow);
    listen();
    send(*design, nav(Direction::left));
    EXPECT_TRUE(shows_path(*design, "Box art folder: ", usb_)) << screen(*design);
    ASSERT_TRUE(until(*design, [&]() { return slow.being_read(); }));
    fs::rename(slot, dir_ + "/pulled out");
    fs::create_directory(slot); // which the console keeps
    slow.finish("slow");
    ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design);
    const std::string rest = "The rest of the box art comes along once its drive is plugged in";
    EXPECT_TRUE(shows(*design, rest)) << screen(*design);
    EXPECT_TRUE(context_.rescan_requested); // for what has come
    EXPECT_EQ(in_use(), usb_);
    EXPECT_TRUE(fs::exists(usb_ + kAmber));
    EXPECT_FALSE(fs::exists(usb_ + kBrass));
    ASSERT_TRUE(saved().art_from);
    EXPECT_EQ(*saved().art_from, ext_);
    // Under its row, once the note is gone, in the language in use.
    context_.rescan_requested = false;
    ++library_.generation; // the games were looked for again
    send(*design, idle(), 9.0f);
    EXPECT_TRUE(shows(*design, rest)) << screen(*design);
    EXPECT_FALSE(context_.rescan_requested);
    // It is back.
    fs::remove(slot);
    fs::rename(dir_ + "/pulled out", slot);
    ASSERT_TRUE(arrived(*design)) << screen(*design);
    EXPECT_TRUE(fs::exists(usb_ + kBrass));
    EXPECT_FALSE(saved().art_from);
    EXPECT_FALSE(shows(*design, rest)) << screen(*design);
    hui::i18n::use(nullptr);
}

// It is pulled out before anything was copied, and between two rounds.
TEST_F(ConsoleArtMove, ADrivePulledOutAtOnceBringsAllOfItLater)
{
    const fs::path slot = library_.drives_root + "/mnt/ext0";
    fs::create_directories(fs::path(ext_).parent_path());
    fs::rename(own_, ext_);
    LibraryPrefs prefs;
    prefs.art_dir = ext_;
    auto design = quiet(prefs);
    to_setting(*design, kRow);
    listen();
    send(*design, nav(Direction::left));
    fs::rename(slot, dir_ + "/pulled out");
    ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design);
    EXPECT_TRUE(shows(*design, "The rest of the box art comes along")) << screen(*design);
    EXPECT_EQ(in_use(), usb_);
    EXPECT_FALSE(fs::exists(usb_));
    ASSERT_TRUE(saved().art_from);
    EXPECT_EQ(*saved().art_from, ext_);
    // Nothing more of it until the drive is back.
    context_.rescan_requested = false;
    listen();
    send(*design, idle(), 20.0f);
    wait_a_while(*design);
    EXPECT_EQ(times(Cue::error), 0);
    EXPECT_FALSE(context_.rescan_requested);
    fs::rename(dir_ + "/pulled out", slot);
    ASSERT_TRUE(arrived(*design)) << screen(*design);
    EXPECT_TRUE(fs::exists(usb_ + kAmber));
    EXPECT_TRUE(fs::exists(usb_ + kBrass));
    EXPECT_FALSE(saved().art_from);
}

// The drive they go to is pulled out: they stay in use where they are, nothing
// is made in the empty slot, and it goes on once the drive is back.
TEST_F(ConsoleArtMove, ItGoesOnWithTheDriveItGoesTo)
{
    auto design = quiet();
    SlowFile slow(own_ + kGba + "/Later.png");
    if (!slow.made())
        GTEST_SKIP() << "no FIFOs in " << own_;
    to_setting(*design, kRow);
    listen();
    send(*design, nav(Direction::right));
    ASSERT_TRUE(until(*design, [&]() { return slow.being_read(); }));
    EXPECT_TRUE(fs::exists(usb_ + kAmber));
    fs::rename(drive_, dir_ + "/pulled out");
    fs::create_directory(drive_); // which the console keeps
    slow.finish("slow");
    ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design);
    EXPECT_TRUE(shows_path(*design, "Box art stays in ", own_)) << screen(*design);
    EXPECT_TRUE(mentions(*design, "the drive is not plugged in")) << screen(*design);
    EXPECT_EQ(in_use(), own_);
    EXPECT_FALSE(context_.rescan_requested);
    listen();
    ++library_.generation; // the games were looked for again
    send(*design, idle(), 20.0f);
    wait_a_while(*design);
    EXPECT_EQ(times(Cue::error), 0);
    EXPECT_TRUE(fs::is_empty(drive_));
    fs::remove(drive_);
    fs::rename(dir_ + "/pulled out", drive_);
    ASSERT_TRUE(arrived(*design)) << screen(*design);
    EXPECT_TRUE(fs::exists(usb_ + kBrass));
    EXPECT_FALSE(saved().art_from);
    EXPECT_EQ(in_use(), usb_);
}

// ORION's own folder is chosen away before there was a picture in it: nothing
// is to come, from no drive.
TEST_F(ConsoleArtMove, AFolderThatWasNeverMadeHoldsNothing)
{
    fs::remove_all(own_);
    auto design = quiet();
    next_setting(*design, kRow);
    listen();
    ASSERT_TRUE(arrived(*design)) << screen(*design);
    send(*design, idle(), 3.0f);
    EXPECT_EQ(times(Cue::error) + times(Cue::complete), 0);
    EXPECT_FALSE(shows(*design, "The rest of the box art")) << screen(*design);
    EXPECT_FALSE(saved().art_from);
    EXPECT_EQ(in_use(), usb_);
}

// A search over the whole library goes on in the new folder: what it finds
// until then comes along, and it stops for the last of it. It is still the
// folder before that the first cover goes to; the second goes to the new one.
TEST_F(ConsoleArtMove, ASearchGoesOnInTheNewFolder)
{
    fs::remove(own_ + kAmber);
    serve();
    held_->store(true); // the search starts with ORION
    auto design = show();
    Hold hold(held_);
    const auto asked = [&]() { return console_.asked("Named_Boxarts/Amber") > 0; };
    ASSERT_TRUE(until(*design, asked)) << read("art.txt");
    next_setting(*design, kRow);
    ASSERT_TRUE(until(*design, [&]() { return fs::exists(usb_ + kBrass); }));
    wait_a_while(*design);
    EXPECT_FALSE(context_.rescan_requested); // a cover is still to come
    EXPECT_EQ(in_use(), own_);
    EXPECT_TRUE(shows(*design, "Copying box art · ")) << screen(*design);
    hold.release();
    ASSERT_TRUE(arrived(*design)) << screen(*design);
    EXPECT_TRUE(fs::exists(own_ + kAmber));
    EXPECT_TRUE(fs::exists(usb_ + kAmber));
    EXPECT_EQ(in_use(), usb_);
    // The app has gone over the games again; the search waits for that.
    wait_a_while(*design);
    EXPECT_EQ(console_.asked("Named_Boxarts/Dusk"), 0);
    context_.rescan_requested = false;
    ASSERT_TRUE(until(*design, [&]() { return fs::exists(usb_ + kDusk); })) << read("art.txt");
    EXPECT_FALSE(fs::exists(own_ + kDusk));
}

// A search asked for just then waits as well.
TEST_F(ConsoleArtMove, ASearchAskedForMeanwhileWaits)
{
    fs::remove(own_ + kAmber);
    serve();
    auto design = quiet();
    to_emulators(*design);
    Hold hold(held_);
    choose(*design, "Download box art again");
    const auto asked = [&]() { return console_.asked("Named_Boxarts/Amber") > 0; };
    ASSERT_TRUE(until(*design, asked)) << read("art.txt");
    next_setting(*design, kRow);
    ASSERT_TRUE(until(*design, [&]() { return fs::exists(usb_ + kBrass); }));
    wait_a_while(*design);
    hold.release();
    ASSERT_TRUE(arrived(*design)) << screen(*design);
    EXPECT_TRUE(fs::exists(usb_ + kAmber));
}

} // namespace
