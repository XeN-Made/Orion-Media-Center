// ORION Media Center - Tests: what ORION sends and reads by itself as it starts, on a console.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "console_scenes.hpp"

#include "orion/console_share.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <string>
#include <vector>

namespace
{

using hui::Action;
using hui::Direction;
using hui::audio::Cue;

class ConsoleStart : public hui::testing::ConsoleScenes
{
  protected:
    // "2026-10-12T13:44:10", as the system writes when a title was played.
    static std::string stamp(std::time_t when)
    {
        std::tm parts = {};
        gmtime_r(&when, &parts);
        char text[32] = {};
        std::strftime(text, sizeof text, "%Y-%m-%dT%H:%M:%S", &parts);
        return text;
    }
    // Lets the design run for this long, a quarter second at a time: what
    // ORION follows half-second by half-second is seen at each.
    void run(hui::app::Concept &design, float seconds)
    {
        const int frames = static_cast<int>(std::ceil(seconds / 0.25f));
        for (int frame = 0; frame < frames; ++frame)
            send(design, idle(), 0.25f);
    }
    std::string update_log() const
    {
        return read("update/log.txt");
    }
};

// A few seconds in (the library first), ORION sends the helper that reads
// the system's play times; what it writes is taken up when it is written.
TEST_F(ConsoleStart, TheSystemsPlayTimesAreRead)
{
    // Pocket Cinema was started from ORION once, for a minute, long ago.
    write(library_.self_path + "/play-log.txt", "1000 1060 PPSA90102\n");
    auto design = show(in_view("list"));
    started(*design);
    EXPECT_TRUE(mentions(*design, "Played 1 m, ")) << screen(*design);
    run(*design, 4.0f);
    EXPECT_EQ(console_.sent("orion-playtime"), 0);
    run(*design, 1.5f);
    ASSERT_TRUE(until(*design, [&]() { return console_.sent("orion-playtime") == 1; }));
    // The helper's answer: the system counted three quarters of an hour in
    // all, the last of it a moment ago.
    write(dir_ + "/system-playtime.txt", "PPSA90102\t2700\t" + stamp(std::time(nullptr)) + "\n");
    run(*design, 1.0f);
    EXPECT_TRUE(mentions(*design, "Played 45 m, just now")) << screen(*design);
    // Asked once: not again as ORION goes on.
    run(*design, 12.0f);
    EXPECT_EQ(console_.sent("orion-playtime"), 1);
}

// They come while the player may be on the way through the library, Down
// held: the covers are laid out again after that frame's step, which stays.
TEST_F(ConsoleStart, NoStepIsLostAsThePlayTimesArrive)
{
    for (int number = 10; number < 60; ++number)
    {
        hui::library::Title title;
        title.id = "PPSA800" + std::to_string(number);
        title.name = "Zinnia " + std::to_string(number); // after the seven of All
        library_.titles.push_back(title);
    }
    auto design = show(in_view("list"));
    started(*design);
    run(*design, 5.5f);
    ASSERT_TRUE(until(*design, [&]() { return console_.sent("orion-playtime") == 1; }));
    write(dir_ + "/system-playtime.txt", "PPSA90102\t2700\t" + stamp(std::time(nullptr)) + "\n");
    EXPECT_FALSE(says(*design, "Continue playing")) << screen(*design);
    // A step in every frame, for longer than ORION takes to look again.
    for (int step = 0; step < 40; ++step)
        send(*design, nav(Direction::down), 0.0f);
    EXPECT_EQ(in_focus(*design), "PPSA80043") << screen(*design);
    for (int step = 0; step < 40; ++step)
        send(*design, nav(Direction::up), 0.0f);
    send(*design, idle(), 1.0f);
    EXPECT_TRUE(says(*design, "Continue playing")) << screen(*design); // they were taken up
}

// A game only ever started from the home screen was never seen by ORION:
// what the system counted is its play time all the same, on its line and
// on its page, and it joins Continue playing by the day the system keeps.
TEST_F(ConsoleStart, AGamePlayedFromTheHomeScreenCountsToo)
{
    const std::string first = "PPSA90108";  // Ciel Ouvert, where the focus starts
    const std::string second = "PPSA90103"; // Glyph Garden, under it
    const auto drawn = [&](hui::app::Concept &design, std::string_view text)
    {
        int count = 0;
        for (const std::string &one : said(design))
            count += one == text ? 1 : 0;
        return count;
    };
    auto design = show(in_view("list"));
    started(*design);
    EXPECT_FALSE(mentions(*design, "Played ")) << screen(*design);
    EXPECT_FALSE(says(*design, "Continue playing")) << screen(*design);
    EXPECT_EQ(drawn(*design, "Ciel Ouvert"), 1);
    run(*design, 5.5f);
    ASSERT_TRUE(until(*design, [&]() { return console_.sent("orion-playtime") == 1; }));
    // Two hours of the first, the last of them yesterday; half an hour of
    // the second, which the system keeps no day of.
    write(dir_ + "/system-playtime.txt", first + "\t7200\t" +
                                             stamp(std::time(nullptr) - 86400 - 60) + "\n" +
                                             second + "\t1800\t\n");
    run(*design, 1.0f);
    EXPECT_TRUE(mentions(*design, "   Played 2 h, a day ago")) << screen(*design);
    bool undated = false;
    for (const std::string &one : said(*design))
        undated = undated || one.ends_with("   Played 30 m");
    EXPECT_TRUE(undated) << screen(*design);
    EXPECT_FALSE(mentions(*design, "years ago")) << screen(*design);
    // What was played last: the one with a day, on its row over the list.
    EXPECT_TRUE(says(*design, "Continue playing")) << screen(*design);
    EXPECT_EQ(drawn(*design, "Ciel Ouvert"), 2) << screen(*design);
    EXPECT_EQ(drawn(*design, "Glyph Garden"), 1) << screen(*design);

    // Each one's page.
    choose(*design, "Details…");
    EXPECT_TRUE(says(*design, "Played for")) << screen(*design);
    EXPECT_TRUE(says(*design, "2 h")) << screen(*design);
    EXPECT_TRUE(says(*design, "Last played")) << screen(*design);
    EXPECT_TRUE(says(*design, "a day ago")) << screen(*design);
    send(*design, press(Action::back));
    send(*design, nav(Direction::down));
    choose(*design, "Details…");
    EXPECT_TRUE(says(*design, "30 m")) << screen(*design);
    EXPECT_FALSE(says(*design, "Not played yet")) << screen(*design);
    EXPECT_FALSE(says(*design, "Last played")) << screen(*design);
}

// The same helper lists what is installed on the console: a game installed
// as a package is in no folder ORION reads. When its list is written the
// titles are looked for again, and the app is told that what is installed
// is not what it knew.
TEST_F(ConsoleStart, WhatTheHelperFoundInstalledIsToldToTheApp)
{
    auto design = show();
    started(*design);
    // The look ORION takes as it opens is over (it says how each went)
    // before the helper has written anything: nothing new was found.
    const auto looks = [&]() { return lines(read("registered.txt")).size(); };
    ASSERT_TRUE(until(*design, [&]() { return looks() == 1; })) << read("registered.txt");
    run(*design, 5.5f);
    ASSERT_TRUE(until(*design, [&]() { return console_.sent("orion-playtime") == 1; }));
    EXPECT_FALSE(context_.registered_changed);
    // The helper, as a console runs it: the title's metadata and icon out
    // of /user/app, and the list of what is installed now.
    std::string param;
    ASSERT_TRUE(
        hui::save::read_file(std::string(HUI_SOURCE_DIR) +
                                 "/tests/fixtures/library/homebrew/PPSA90108/sce_sys/param.json",
                             &param));
    const std::size_t id = param.find("PPSA90108");
    ASSERT_NE(id, std::string::npos);
    param.replace(id, 9, "PPSA90150");
    write(dir_ + "/system-apps/PPSA90150/param.json", param);
    write(dir_ + "/system-apps/PPSA90150/icon0.png", "an icon");
    write(dir_ + "/system-apps/index.txt", "PPSA90150\n");
    ASSERT_TRUE(until(*design, [&]() { return context_.registered_changed; }))
        << read("registered.txt");
    EXPECT_EQ(looks(), 2u) << read("registered.txt");
    EXPECT_EQ(read("registered.tsv").rfind("PPSA90150\t", 0), 0u) << read("registered.tsv");
    EXPECT_EQ(read("icons/PPSA90150.png"), "an icon");
}

// An app uninstalled from the home screen while ORION was closed was still
// here: what ORION kept from last time had it, and it left the library when
// ORION had been opened twice. It leaves once the helper has listed what is
// installed; and is there again when the system has it again.
TEST_F(ConsoleStart, AnAppTheConsoleNoLongerHasLeavesTheLibrary)
{
    game("Ciel Ouvert").source = hui::library::Source::installed;  // PPSA90108
    game("Glyph Garden").source = hui::library::Source::installed; // PPSA90103
    auto design = show();
    started(*design);
    const int all = on_bar(*design, "All");
    // Before the helper has listed anything, nothing is known to be gone:
    // the look ORION takes as it opens may have found neither of them.
    ASSERT_TRUE(until(*design, [&]() { return lines(read("registered.txt")).size() == 1; }));
    run(*design, 5.5f);
    ASSERT_TRUE(until(*design, [&]() { return console_.sent("orion-playtime") == 1; }));
    EXPECT_EQ(on_bar(*design, "All"), all);
    context_.rescan_requested = false;
    helper_lists({{"PPSA90103", "Glyph Garden"}});
    EXPECT_TRUE(until(*design, [&]() { return on_bar(*design, "All") == all - 1; }))
        << screen(*design);
    EXPECT_EQ(context_.apps_gone, (std::unordered_set<std::string>{"PPSA90108"}));
    EXPECT_FALSE(says(*design, "Ciel Ouvert")) << screen(*design);
    EXPECT_TRUE(says(*design, "Glyph Garden")) << screen(*design);
    helper_lists({{"PPSA90103", "Glyph Garden"}, {"PPSA90108", "Ciel Ouvert"}});
    EXPECT_TRUE(until(*design, [&]() { return on_bar(*design, "All") == all; })) << screen(*design);
    EXPECT_TRUE(says(*design, "Ciel Ouvert")) << screen(*design);
    EXPECT_TRUE(context_.apps_gone.empty());
    EXPECT_FALSE(context_.rescan_requested); // no games come or go with either
}

// The rest-mode watcher goes out at start while its setting is on, and
// when the setting is turned on; title.txt names the ORION it opens.
TEST_F(ConsoleStart, TheRestModeWatcherFollowsItsSetting)
{
    {
        auto design = show();
        run(*design, 1.0f);
        EXPECT_EQ(read("title.txt"), std::string(kOwnId) + "\n");
        EXPECT_EQ(console_.sent("orion-resume"), 0);
        // Settings, System: turned on, and sent at once.
        to_setting(*design, "When the console wakes on the home screen, ORION opens");
        send(*design, press(Action::confirm));
        ASSERT_TRUE(until(*design, [&]() { return console_.sent("orion-resume") == 1; }));
        EXPECT_TRUE(saved().reopen_after_rest);
        // Off and on again: a second copy would end by itself, but one
        // went out while it was on, and that is enough.
        send(*design, press(Action::confirm));
        EXPECT_FALSE(saved().reopen_after_rest);
        send(*design, press(Action::confirm));
        ASSERT_TRUE(until(*design, [&]() { return console_.sent("orion-resume") == 2; }));
    }
    // On at the next start: sent as ORION opens.
    auto again = show(saved());
    ASSERT_TRUE(until(*again, [&]() { return console_.sent("orion-resume") == 3; }));
    ASSERT_TRUE(until(
        *again, [&]()
        { return update_log().find("orion: the rest-mode watcher is sent") != std::string::npos; }))
        << update_log();
}

// A loader that does not take the watcher is written down, not shouted.
TEST_F(ConsoleStart, AWatcherTheLoaderRefusesIsLogged)
{
    console_.set_loader([](const std::string &, int) { return ECONNREFUSED; });
    hui::orion::LibraryPrefs prefs;
    prefs.reopen_after_rest = true;
    auto design = show(prefs);
    const std::string line =
        "orion: could not send the rest-mode watcher (errno " + std::to_string(ECONNREFUSED) + ")";
    ASSERT_TRUE(until(*design, [&]() { return update_log().find(line) != std::string::npos; }))
        << update_log();
    EXPECT_FALSE(played(Cue::error));
}

// How full the drives are: the launch helper is asked as ORION opens (the
// system refuses ORION itself), and what it wrote is shown over the covers
// and in Settings, Storage.
TEST_F(ConsoleStart, TheDrivesSpaceIsAskedOfTheHelper)
{
    auto design = show();
    started(*design);
    EXPECT_EQ(read("launch-request.txt"), "@space\n");
    EXPECT_FALSE(mentions(*design, " free of ")) << screen(*design);
    write(dir_ + "/drives-space.txt",
          "/data\t800000000000\t500000000000\n/mnt/usb0\t64000000000\t2000000000\n");
    // In its place until then: what is still being copied.
    ASSERT_TRUE(wait_for(*design, "The console's storage: ")) << screen(*design);
    EXPECT_TRUE(mentions(*design, " free of ")) << screen(*design);
    to_setting(*design, "Looked in first, and where downloads go");
    EXPECT_TRUE(shows(*design, "The console's storage  \xc2\xb7  ")) << screen(*design);
    EXPECT_TRUE(shows(*design, "USB drive 1  \xc2\xb7  ")) << screen(*design);
}

// The console went off during a game, and the emulator has the files it was
// told that game by to this day: it would start it whenever it is opened. They
// are put back as ORION opens: RetroArch's by ORION, a note by the helper.
TEST_F(ConsoleStart, WhatAnEarlierStartLeftIsPutBack)
{
    install_retroarch();
    hui::library::EmulatorApp &app = library_.emulator.apps.emplace_back();
    app.key = "ps5sx3";
    app.data = dir_ + "/rpcs3";
    const std::string note = app.data + "/logs/disc-launch.txt";
    write(note + ".orion-absent", "");
    write(retroarch_ + "/args.txt", "the last game");
    write(retroarch_ + "/args.txt.orion-backup", "the player's");
    write(retroarch_ + "/test-run.txt", "ORION");
    write(retroarch_ + "/test-run.txt.orion-absent", "");
    write(retroarch_ + "/config/frontend.cfg", "RetroArch's own");
    auto design = show();
    started(*design);
    EXPECT_EQ(read("retroarch/args.txt"), "the player's");
    EXPECT_EQ(read("retroarch/config/frontend.cfg"), "RetroArch's own");
    std::vector<std::string> files;
    for (const auto &entry : std::filesystem::directory_iterator(retroarch_))
        files.push_back(entry.path().filename().string());
    std::sort(files.begin(), files.end());
    EXPECT_EQ(files, (std::vector<std::string>{"args.txt", "config"}));
    EXPECT_EQ(read("launch-request.txt"),
              "@space\n@put-back " + dir_ + "/ps5sx3-launch.txt\t" + note + "\n");
}

// The console's own drives, shared with PCs: switched on in Settings, it
// asks for a password first, then the share helper is sent; switched off,
// the helper running reads that from its file.
TEST_F(ConsoleStart, SharingTheConsolesDrivesAsksForAPassword)
{
    auto design = show();
    to_setting(*design, "Its storage and USB drives as network drives on a PC");
    send(*design, press(Action::confirm));
    EXPECT_TRUE(played(Cue::modal_open));
    EXPECT_TRUE(says(*design, "Choose a password: Windows asks for it, with the user name"))
        << screen(*design);
    EXPECT_EQ(console_.sent("orion-smbshare"), 0);
    type(*design, "lantern");
    listen();
    done(*design);
    EXPECT_TRUE(heard(Cue::saved));
    EXPECT_TRUE(shows(*design, "Sharing this console's drives")) << screen(*design);
    ASSERT_TRUE(until(*design, [&]() { return console_.sent("orion-smbshare") == 1; }));
    hui::orion::ConsoleShare share = hui::orion::read_console_share(dir_);
    EXPECT_TRUE(share.on);
    EXPECT_EQ(share.user, "ps5");
    EXPECT_EQ(share.password, "lantern");
    EXPECT_EQ(read("smb-share.txt"), "on\t1\nuser\tps5\npassword\tlantern\n");

    // Off again: said, and written for the helper that is running.
    to_setting(*design, "On a PC, type \\\\");
    send(*design, press(Action::confirm));
    EXPECT_TRUE(played(Cue::saved));
    EXPECT_TRUE(says(*design, "This console's drives are no longer shared")) << screen(*design);
    share = hui::orion::read_console_share(dir_);
    EXPECT_FALSE(share.on);
    EXPECT_EQ(share.password, "lantern");
    EXPECT_EQ(console_.sent("orion-smbshare"), 1);
}

// Shared when ORION was last open: shared again a little after it opens
// (the loader takes one helper at a time), and what the helper cannot do
// is said in Settings.
TEST_F(ConsoleStart, DrivesSharedBeforeAreSharedAgain)
{
    hui::orion::ConsoleShare share;
    share.on = true;
    share.password = "lantern";
    ASSERT_TRUE(hui::orion::write_console_share(dir_, share));
    write(dir_ + "/smb-share-status.txt", "busy\n");
    auto design = show();
    run(*design, 7.5f);
    EXPECT_EQ(console_.sent("orion-smbshare"), 0);
    run(*design, 1.0f);
    ASSERT_TRUE(until(*design, [&]() { return console_.sent("orion-smbshare") == 1; }));
    to_setting(*design, "Another app already shares this console's drives (port 445 is taken)");
    EXPECT_TRUE(shows(*design, "Another app already shares this console's drives"))
        << screen(*design);
    // Looked at, not sent again.
    EXPECT_EQ(console_.sent("orion-smbshare"), 1);
}

} // namespace
