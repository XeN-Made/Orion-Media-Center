// ORION Media Center - Tests: ORION updating itself, on a console.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "console_scenes.hpp"

#include "core/i18n.hpp"
#include "core/sha256.hpp"
#include "core/zip.hpp"
#include "orion/reasons.hpp"
#include "orion/updates.hpp"
#include "ui/components/component.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <functional>
#include <map>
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
using hui::testing::StandInConsole;

constexpr const char *kThis = "01.300.000";
constexpr const char *kNewer = "01.301.000";
constexpr const char *kZipAddress = "https://downloads.invalid/PPSA99062.zip";
constexpr const char *kSumsAddress = "https://downloads.invalid/SHA256SUMS";

// ORION 01.300.000 on a console, and a GitHub (the stand-in console's
// network) whose newest release is 01.301.000: its ZIP holds the title's
// folder, its SHA256SUMS the ZIP's hash.
class ConsoleUpdates : public hui::testing::ConsoleScenes
{
  protected:
    void SetUp() override
    {
        ConsoleScenes::SetUp();
        context_.version = kThis;
        update_ = dir_ + "/update";
        zip_ = hui::zip_files({{std::string(kOwnId) + "/eboot.bin", "the new ORION"},
                               {std::string(kOwnId) + "/sce_sys/param.json",
                                std::string("{\"titleId\": \"") + kOwnId + "\"}"},
                               {"README.txt", "not part of the title"}});
        releases(kNewer);
        pages_[kZipAddress] = zip_;
        pages_[kSumsAddress] = hui::sha256_hex(zip_) + "  PPSA99062.zip\n";
    }
    // The newest release is this version.
    void releases(const std::string &version)
    {
        pages_[hui::orion::kLatestRelease] =
            "{\"tag_name\": \"" + version +
            "\", \"html_url\": \"https://github.invalid/release\", \"assets\": [{\"name\": "
            "\"PPSA99062.zip\", \"size\": " +
            std::to_string(zip_.size()) + ", \"browser_download_url\": \"" + kZipAddress +
            "\"}, {\"name\": \"SHA256SUMS\", \"size\": 80, \"browser_download_url\": \"" +
            kSumsAddress + "\"}]}";
    }
    // The network from here on: these pages by their whole address, and
    // nothing anywhere else. GitHub keeps whoever asks for the newest
    // release waiting while a Hold lives.
    void serve()
    {
        console_.set_web(
            [pages = pages_, held = held_](const StandInConsole::Request &asked)
            {
                while (asked.url == hui::orion::kLatestRelease && held->load())
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                StandInConsole::Answer answer;
                const auto page = pages.find(asked.url);
                if (page == pages.end() || page->second.rfind("HTTP ", 0) == 0)
                    answer.error = page == pages.end() ? "HTTP 404" : page->second;
                else
                {
                    answer.ok = true;
                    answer.body = page->second;
                }
                return answer;
            });
    }
    // The dialog that asks about the update is up.
    bool asks(hui::app::Concept &design)
    {
        return until(design,
                     [&]() { return says(design, std::string("ORION ") + kNewer + " is ready"); });
    }
    std::string log() const
    {
        return read("update/log.txt");
    }
    bool logged(const std::string &line) const
    {
        return log().find(line) != std::string::npos;
    }
    // What the helper is asked for an update: this ORION's files replaced
    // by the unpacked ones, once it has closed.
    std::string update_request() const
    {
        return std::string(kOwnId) + "\n@update " + update_ + "/stage\t" + library_.self_path +
               "\n";
    }
    // Settings, on Check now: the row explains itself by how the last check
    // went, so it is found by the switch under it.
    void to_check_now(hui::app::Concept &design)
    {
        to_setting(design,
                   hui::ui::first_letters(hui::i18n::tr("Each time ORION opens, it asks GitHub "
                                                        "whether a newer ORION is out"),
                                          40));
        send(design, nav(Direction::up));
    }

    // Activity (L3) has this line, in as many as it takes.
    void expect_in_activity(hui::app::Concept &design, const std::string &line)
    {
        send(design, press(Action::l3));
        send(design, idle(), 0.5f);
        EXPECT_TRUE(shows_path(design, line, "")) << line << ": " << screen(design);
        send(design, press(Action::back));
    }

    std::string update_;                       // <state>/update
    std::string zip_;                          // the release's ZIP
    std::map<std::string, std::string> pages_; // the network, by address
    std::shared_ptr<std::atomic<bool>> held_ = std::make_shared<std::atomic<bool>>(false);
};

// A newer ORION is fetched by itself, checked against the release's hashes
// and unpacked beside ORION; the player is asked, and Update now hands the
// rest to the helper, which works once ORION has closed.
TEST_F(ConsoleUpdates, ANewerOrionIsMadeReadyAndAskedAbout)
{
    serve();
    auto design = show();
    started(*design);
    send(*design, idle(), 3.5f);
    EXPECT_EQ(console_.asked("/releases/latest"), 0); // the library first
    ASSERT_TRUE(asks(*design)) << screen(*design);
    // Said on the console too, over whatever is in front: it is big.
    const std::vector<std::string> told = console_.notifications();
    ASSERT_EQ(told.size(), 2u);
    EXPECT_EQ(told[0].rfind(std::string("Downloading ORION ") + kNewer, 0), 0u) << told[0];
    EXPECT_EQ(told[1], std::string("ORION ") + kNewer + " is ready to install");
    // Unpacked: the title's folder only, with the list of what is in it.
    std::string staged;
    hui::save::read_file(update_ + "/stage/eboot.bin", &staged, 1u << 20);
    EXPECT_EQ(staged, "the new ORION");
    EXPECT_EQ(read("update/stage/version.txt"), std::string(kNewer) + "\n");
    EXPECT_EQ(lines(read("update/stage/files.txt")),
              (std::vector<std::string>{"eboot.bin", "sce_sys/param.json"}));
    EXPECT_FALSE(std::filesystem::exists(update_ + "/stage/README.txt"));
    EXPECT_FALSE(std::filesystem::exists(update_ + "/PPSA99062.zip")); // unpacked: gone
    EXPECT_TRUE(logged("install: ready")) << log();

    EXPECT_TRUE(says(*design, "Update now"));
    send(*design, press(Action::confirm));
    EXPECT_TRUE(played(Cue::select));
    EXPECT_TRUE(
        says(*design, std::string("Updating to ORION ") + kNewer + ": ORION opens again when done"))
        << screen(*design);
    EXPECT_EQ(starts(), 1);
    EXPECT_EQ(read("launch-request.txt"), update_request());
    EXPECT_TRUE(logged("orion: handing the install to the helper")) << log();
    EXPECT_TRUE(std::filesystem::is_directory(update_ + "/previous")); // for the old files
    EXPECT_FALSE(context_.exit_requested);
    send(*design, idle(), 2.0f);
    EXPECT_TRUE(context_.exit_requested);
}

// A helper that does not run installs nothing: ORION stays open and says so,
// and the update is still ready. Where it does not know the console's firmware
// no ORION from here on can: the player has to copy the new one.
TEST_F(ConsoleUpdates, AHelperThatDoesNotRunInstallsNothing)
{
    serve();
    auto design = show();
    started(*design);
    ASSERT_TRUE(asks(*design)) << screen(*design);
    console_.set_helper_log("");
    send(*design, press(Action::confirm)); // Update now
    send(*design, idle(), 10.5f);
    EXPECT_TRUE(mentions(*design, "Could not update ORION: the launch helper did not run"))
        << screen(*design);
    EXPECT_FALSE(std::filesystem::exists(dir_ + "/launch-request.txt"));
    EXPECT_TRUE(logged("orion: the helper did not run: nothing installed")) << log();
    to_setting(*design, "ORION closes, updates itself and opens again");
    write(dir_ + "/launch-helper.txt", "");
    console_.set_loader(
        [this](const std::string &, int)
        {
            write(dir_ + "/launch-helper.txt",
                  "0  start   firmware 14.60 is not known to this program: it did not run\n");
            return 0;
        });
    send(*design, press(Action::confirm));
    send(*design, idle(), 0.3f);
    EXPECT_TRUE(mentions(*design, "This version of ORION does not support firmware 14.60 yet: copy "
                                  "the new one to the console from a PC"))
        << screen(*design);
    send(*design, idle(), 30.0f);
    EXPECT_FALSE(context_.exit_requested);
}

// Later leaves it ready: Settings offers the install, and a second start
// asks again without downloading it a second time.
TEST_F(ConsoleUpdates, LaterKeepsItReady)
{
    serve();
    {
        auto design = show();
        ASSERT_TRUE(asks(*design)) << screen(*design);
        send(*design, nav(Direction::left));
        send(*design, press(Action::confirm)); // Later
        send(*design, idle(), 1.0f);
        EXPECT_FALSE(says(*design, std::string("ORION ") + kNewer + " is ready"));
        EXPECT_FALSE(logged("orion: handing the install to the helper")) << log();
        expect_in_activity(*design, std::string("ORION ") + kNewer + " is ready to install");
        // Settings, About: installed from there.
        to_setting(*design, "ORION closes, updates itself and opens again");
        EXPECT_TRUE(says(*design, std::string("Install ORION ") + kNewer)) << screen(*design);
        send(*design, press(Action::confirm));
        EXPECT_TRUE(played(Cue::select));
        EXPECT_EQ(read("launch-request.txt"), update_request());
        EXPECT_TRUE(logged("orion: handing the install to the helper")) << log();
    }
    EXPECT_EQ(console_.asked(kZipAddress), 1);
    auto again = show();
    ASSERT_TRUE(asks(*again)) << screen(*again);
    EXPECT_EQ(console_.asked(kZipAddress), 1);
    EXPECT_TRUE(logged(std::string("install: ") + kNewer + " is already unpacked; ready again"))
        << log();
}

// An update closes ORION, and a download on its way would end with it: ORION
// asks about the update once that is over. Chosen in Settings meanwhile, it
// asks about the download first.
TEST_F(ConsoleUpdates, AnUpdateDoesNotCutADownloadShort)
{
    constexpr const char *kGame = "https://nas.invalid/amber-vault.bin";
    install_retroarch();
    hui::library::Title &amber = game("Amber Vault");
    std::filesystem::remove(amber.path);
    amber.remote = kGame; // a server's, fetched before it starts
    console_.set_web(
        [pages = pages_, held = held_](const StandInConsole::Request &asked)
        {
            while (asked.url == kGame && held->load())
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            StandInConsole::Answer answer;
            const auto page = pages.find(asked.url);
            answer.ok = page != pages.end();
            answer.body = answer.ok ? page->second : "";
            answer.error = answer.ok ? "" : "HTTP 404"; // the game does not come in the end
            return answer;
        });
    auto design = show();
    Hold hold(held_);
    send(*design, idle(), 0.1f);
    to_emulators(*design);
    send(*design, press(Action::confirm), 0.0f);
    EXPECT_TRUE(mentions(*design, "Downloading Amber Vault")) << screen(*design);
    ASSERT_TRUE(until(*design, [&]() { return logged("install: ready"); })) << log();
    send(*design, idle(), 5.0f);
    EXPECT_FALSE(says(*design, std::string("ORION ") + kNewer + " is ready")) << screen(*design);

    to_setting(*design, "ORION closes, updates itself and opens again");
    send(*design, press(Action::confirm));
    ASSERT_TRUE(says(*design, "Still downloading Amber Vault")) << screen(*design);
    send(*design, press(Action::confirm)); // Keep ORION open
    EXPECT_FALSE(logged("orion: handing the install to the helper")) << log();
    while (in_settings(*design))
        send(*design, press(Action::back));

    hold.release();
    ASSERT_TRUE(asks(*design)) << screen(*design);
    send(*design, press(Action::confirm)); // Update now
    EXPECT_TRUE(logged("orion: handing the install to the helper")) << log();
}

// What is unpacked says what it is, in its own param.json: files built for
// another title are never put over this ORION, whatever folder they came in.
TEST_F(ConsoleUpdates, AReleaseBuiltForAnotherTitleIsNotInstalled)
{
    zip_ = hui::zip_files(
        {{std::string(kOwnId) + "/eboot.bin", "another title's"},
         {std::string(kOwnId) + "/sce_sys/param.json", "{\"titleId\": \"PPSA90001\"}"}});
    releases(kNewer);
    pages_[kZipAddress] = zip_;
    pages_[kSumsAddress] = hui::sha256_hex(zip_) + "  PPSA99062.zip\n";
    serve();
    auto design = show();
    started(*design);
    ASSERT_TRUE(asks(*design)) << screen(*design);
    listen();
    send(*design, press(Action::confirm)); // Update now
    EXPECT_TRUE(heard(Cue::error));
    EXPECT_TRUE(says(*design, "Could not update ORION: no update is ready")) << screen(*design);
    EXPECT_EQ(starts(), 0);
    EXPECT_FALSE(logged("orion: handing the install to the helper")) << log();
    send(*design, idle(), 3.0f);
    EXPECT_FALSE(context_.exit_requested);
}

// With downloading by itself off, a newer ORION is only announced; Check
// now fetches it.
TEST_F(ConsoleUpdates, ANewerOrionIsOnlyAnnouncedWhenDownloadsAreOff)
{
    serve();
    hui::orion::LibraryPrefs prefs;
    prefs.auto_update = false;
    auto design = show(prefs);
    ASSERT_TRUE(wait_for(*design, std::string("ORION ") + kNewer + " is out: Settings, About"))
        << screen(*design);
    send(*design, idle(), 1.0f);
    EXPECT_EQ(console_.asked(kZipAddress), 0);
    EXPECT_TRUE(console_.notifications().empty());

    to_check_now(*design);
    EXPECT_TRUE(shows(*design, std::string("ORION ") + kThis + ". ORION " + kNewer + " is out"))
        << screen(*design);
    send(*design, press(Action::confirm));
    // Ready: Settings offers the install, in a row over Check now.
    ASSERT_TRUE(
        until(*design, [&]() { return says(*design, std::string("Install ORION ") + kNewer); }))
        << screen(*design);
    EXPECT_EQ(console_.asked(kZipAddress), 1);
    // Asked as soon as nothing else is open: Settings' page, then Settings.
    EXPECT_FALSE(says(*design, "Update now"));
    send(*design, press(Action::back));
    send(*design, press(Action::back));
    EXPECT_FALSE(in_settings(*design));
    ASSERT_TRUE(until(*design, [&]() { return says(*design, "Update now"); })) << screen(*design);
}

// A note that comes while another screen is open is read over it. It was
// drawn behind: every one of them covers the place a note has.
TEST_F(ConsoleUpdates, ANoteIsReadOverTheScreenThatIsOpen)
{
    struct Place
    {
        const char *name;
        const char *says; // there, and nowhere else
        std::function<void(hui::app::Concept &)> open;
    };
    const std::vector<Place> places = {
        {"the library", "Ciel Ouvert", [](hui::app::Concept &) {}},
        {"Settings", "Sections",
         [this](hui::app::Concept &design) { send(design, press(Action::r3)); }},
        {"Details", "Play history",
         [this](hui::app::Concept &design) { choose(design, "Details…"); }},
        {"Activity", "Nothing is installing or downloading",
         [this](hui::app::Concept &design) { send(design, press(Action::l3)); }},
        {"What's new", "A lantern in the hall", [](hui::app::Concept &) {}}, // opens by itself
        {"the setup", "Set up ORION", [](hui::app::Concept &) {}},           // as this does
        {"the search", "Search titles or IDs",
         [this](hui::app::Concept &design) { send(design, press(Action::north)); }},
        {"typing in Settings", "Your SteamGridDB API key; empty removes it",
         [this](hui::app::Concept &design) { press_setting(design, "Free at steamgriddb.com"); }},
    };
    write(app_ + "/assets/whats-new.txt",
          std::string("# ") + kThis + "\nA lantern in the hall | It is lit at night\n");
    serve();
    const std::string note = std::string("ORION ") + kNewer + " is out: Settings, About, Check now";
    hui::orion::LibraryPrefs prefs;
    prefs.auto_update = false;
    for (const Place &place : places)
    {
        SCOPED_TRACE(place.name);
        const std::string name = place.name;
        library_.offer_setup = name == "the setup";
        prefs.setup_done = !library_.offer_setup;
        prefs.whats_new_seen = name == "What's new" ? "" : kThis;
        auto design = show(prefs);
        Hold hold(held_);
        send(*design, idle(), 3.0f);
        place.open(*design);
        send(*design, idle(), 2.0f);
        ASSERT_TRUE(says(*design, place.says)) << screen(*design);
        ASSERT_FALSE(says(*design, note)) << screen(*design);
        hold.release();
        ASSERT_TRUE(wait_for(*design, note)) << screen(*design);
        EXPECT_TRUE(says(*design, place.says)) << screen(*design);
        // Once, with nothing over it, and over the heading of whatever is
        // open: at the foot it covered the last rows of a list, the buttons
        // of a screen and, over the keyboard, what a search did not find.
        const std::vector<Placed> all = placed(*design);
        EXPECT_EQ(std::count_if(all.begin(), all.end(),
                                [&](const Placed &one) { return one.text == note; }),
                  1)
            << screen(*design);
        const Placed last = all.back();
        EXPECT_EQ(last.text, note) << screen(*design);
        EXPECT_GT(last.y, 40.0f);
        EXPECT_LT(last.y, 100.0f);
    }
}

// What ORION opens by itself (the question about the update, What's new)
// waits until nothing lies over the library, whatever that is: it came up
// over Activity and Details, whose buttons went on working under it, and
// What's new under a menu or a keyboard.
TEST_F(ConsoleUpdates, WhatOpensByItselfWaitsForTheLibrary)
{
    struct Place
    {
        const char *name;
        const char *says; // there, and nowhere else
        std::function<void(hui::app::Concept &)> open;
    };
    const std::vector<Place> places = {
        {"Settings", "Sections",
         [this](hui::app::Concept &design) { send(design, press(Action::r3)); }},
        {"Details", "Play history",
         [this](hui::app::Concept &design) { choose(design, "Details…"); }},
        {"Activity", "Nothing is installing or downloading",
         [this](hui::app::Concept &design) { send(design, press(Action::l3)); }},
        {"a title's menu", "Rename…",
         [this](hui::app::Concept &design) { send(design, press(Action::menu)); }},
        {"the search", "Search titles or IDs",
         [this](hui::app::Concept &design) { send(design, press(Action::north)); }},
        {"the sort list", "Recently added",
         [this](hui::app::Concept &design)
         {
             send(design, nav(Direction::up));
             send(design, press(Action::confirm));
         }},
    };
    write(app_ + "/assets/whats-new.txt",
          std::string("# ") + kThis + "\nA lantern in the hall | It is lit at night\n");
    serve();
    for (const bool update : {true, false})
    {
        const std::string opens = update ? std::string("ORION ") + kNewer + " is ready"
                                         : std::string("A lantern in the hall");
        hui::orion::LibraryPrefs prefs;
        prefs.setup_done = true;
        prefs.check_updates = update;
        prefs.whats_new_seen = update ? kThis : "";
        for (const Place &place : places)
        {
            SCOPED_TRACE(opens + ", " + place.name);
            context_.exit_requested = false;
            std::filesystem::remove_all(update_);
            auto design = show(prefs);
            place.open(*design);
            ASSERT_TRUE(says(*design, place.says)) << screen(*design);
            if (update)
                ASSERT_TRUE(until(*design, [&]() { return read("update/stage/files.txt") != ""; }))
                    << log();
            send(*design, idle(), 5.0f);
            EXPECT_FALSE(says(*design, opens)) << screen(*design);
            send(*design, press(Action::back));
            ASSERT_TRUE(until(*design, [&]() { return says(*design, opens); })) << screen(*design);
            EXPECT_FALSE(says(*design, place.says)) << screen(*design);
            // And Circle held to shut it does not close ORION as well.
            hold_circle(*design);
            EXPECT_FALSE(says(*design, opens)) << screen(*design);
            EXPECT_FALSE(context_.exit_requested);
        }
    }
}

// What changed since a version they never had is nothing to a new player, whom
// the setup shows around: the page came up over the library as soon as the
// setup was done or skipped. It waits for a player who had an older ORION, and
// comes once.
TEST_F(ConsoleUpdates, OnlyWhoHadAnOlderOrionIsToldWhatIsNew)
{
    const std::string news = "A lantern in the hall";
    write(app_ + "/assets/whats-new.txt",
          std::string("# ") + kThis + "\n" + news + " | It is lit at night\n");
    releases(kThis);
    serve();
    library_.offer_setup = true;
    for (const bool skipped : {true, false})
    {
        SCOPED_TRACE(skipped ? "skipped" : "to its end");
        hui::orion::LibraryPrefs prefs;
        prefs.setup_done = false;
        auto design = show(prefs);
        send(*design, idle(), 3.0f);
        ASSERT_TRUE(says(*design, "Set up ORION")) << screen(*design);
        if (skipped)
        {
            for (int row = 0; row < 4; ++row)
                send(*design, nav(Direction::down));
            send(*design, press(Action::confirm));
        }
        for (int step = 0; step < 12 && says(*design, "Set up ORION"); ++step)
            send(*design, press(Action::page_next), 0.5f);
        send(*design, idle(), 5.0f);
        EXPECT_FALSE(says(*design, "Set up ORION")) << screen(*design);
        EXPECT_FALSE(says(*design, news)) << screen(*design);
        EXPECT_TRUE(saved().setup_done);
        EXPECT_EQ(saved().whats_new_seen, kThis);
        design = show(saved()); // the next start
        send(*design, idle(), 5.0f);
        EXPECT_FALSE(says(*design, "Set up ORION")) << screen(*design);
        EXPECT_FALSE(says(*design, news)) << screen(*design);
    }
    for (const char *seen : {"", "01.202.000"})
    {
        SCOPED_TRACE(std::string("last saw ") + seen);
        hui::orion::LibraryPrefs prefs;
        prefs.setup_done = true;
        prefs.whats_new_seen = seen;
        auto design = show(prefs);
        ASSERT_TRUE(until(*design, [&]() { return says(*design, news); })) << screen(*design);
        send(*design, press(Action::back));
        EXPECT_FALSE(says(*design, news)) << screen(*design);
        design = show(saved());
        send(*design, idle(), 5.0f);
        EXPECT_FALSE(says(*design, news)) << screen(*design);
    }
}

// What is asked is over a note that is up: a menu, and a question.
TEST_F(ConsoleUpdates, AMenuAndAQuestionStayOverANote)
{
    serve();
    const std::string note = std::string("ORION ") + kNewer + " is out: Settings, About, Check now";
    hui::orion::LibraryPrefs prefs;
    prefs.auto_update = false;
    prefs.whats_new_seen = kThis;
    auto design = show(prefs);
    Hold hold(held_);
    to_emulators(*design);
    send(*design, idle(), 3.0f);
    hold.release();
    ASSERT_TRUE(wait_for(*design, note)) << screen(*design);
    send(*design, press(Action::menu));
    EXPECT_TRUE(says(*design, note)) << screen(*design);
    EXPECT_NE(said(*design).back(), note) << screen(*design);
    pick(*design, "Remove…");
    pick(*design, "Delete the game file…");
    EXPECT_TRUE(says(*design, note)) << screen(*design);
    EXPECT_NE(said(*design).back(), note) << screen(*design);
}

// A download that is not what the release's hashes say is not unpacked.
TEST_F(ConsoleUpdates, ADownloadThatDoesNotMatchIsNotInstalled)
{
    pages_[kZipAddress] = zip_ + "tampered";
    serve();
    auto design = show();
    ASSERT_TRUE(wait_for(*design, std::string("ORION ") + kNewer + " could not be downloaded: "))
        << screen(*design);
    EXPECT_TRUE(mentions(*design, "the download does not match SHA256SUMS")) << screen(*design);
    EXPECT_FALSE(std::filesystem::exists(update_ + "/stage/eboot.bin"));
    send(*design, idle(), 6.0f);
    EXPECT_FALSE(says(*design, "Update now"));
    expect_in_activity(*design, std::string("ORION ") + kNewer +
                                    " could not be downloaded: the download does not match "
                                    "SHA256SUMS");
    to_check_now(*design);
    EXPECT_TRUE(
        shows(*design, std::string("ORION ") + kThis + ". The update could not be made ready: "))
        << screen(*design);
}

// Check now, with nothing newer out, and with GitHub out of reach.
TEST_F(ConsoleUpdates, CheckNowSaysWhatItFound)
{
    releases(kThis);
    serve();
    auto design = show();
    to_check_now(*design);
    ASSERT_TRUE(wait_for(*design, std::string("ORION ") + kThis + " is the newest"))
        << screen(*design);
    send(*design, press(Action::confirm));
    ASSERT_TRUE(until(*design, [&]()
                      { return says(*design, std::string("ORION ") + kThis + " is the newest"); }))
        << screen(*design);

    pages_.erase(hui::orion::kLatestRelease);
    serve();
    send(*design, idle(), 5.5f);
    send(*design, press(Action::confirm));
    ASSERT_TRUE(wait_for(*design, "Could not check for updates: HTTP 404")) << screen(*design);
    EXPECT_TRUE(shows(*design, std::string("ORION ") + kThis + ". Could not check: HTTP 404"))
        << screen(*design);
    EXPECT_EQ(console_.asked(kZipAddress), 0);
}

// How the last check went stays under Check now. It was still said in the
// language before when another had been chosen.
TEST_F(ConsoleUpdates, WhatACheckFoundIsSaidInTheLanguageChosen)
{
    using hui::i18n::trf;
    library_.themes_dir = std::string(HUI_SOURCE_DIR) + "/assets/themes"; // languages beside them
    const auto said_in_both =
        [&](hui::app::Concept &design, const std::function<std::string()> &line)
    {
        to_check_now(design);
        const std::string english = line();
        ASSERT_TRUE(until(design, [&]() { return shows_path(design, english, ""); }))
            << english << ": " << screen(design);
        speak(design, "de");
        to_check_now(design);
        send(design, idle(), kUnfold);
        EXPECT_NE(line(), english);
        EXPECT_TRUE(shows_path(design, line(), "")) << line() << ": " << screen(design);
    };
    const auto told =
        [&](const std::function<std::string()> &line, const hui::orion::LibraryPrefs &prefs = {})
    {
        serve();
        auto design = show(prefs);
        said_in_both(*design, line);
    };
    releases(kThis);
    told([]() { return trf("ORION {0} is the newest", {kThis}); });
    pages_.erase(hui::orion::kLatestRelease);
    told([]() { return trf("ORION {0}. Could not check: {1}", {kThis, "HTTP 404"}); });
    releases(kNewer);
    hui::orion::LibraryPrefs announced;
    announced.auto_update = false;
    const auto is_out = []() { return trf("ORION {0}. ORION {1} is out", {kThis, kNewer}); };
    told(is_out, announced);
    pages_[kZipAddress] = zip_ + "tampered";
    told(
        []()
        {
            return trf("ORION {0}. The update could not be made ready: {1}",
                       {kThis, hui::orion::reason("the download does not match SHA256SUMS")});
        });
    pages_[kZipAddress] = zip_;
    told([]() { return trf("ORION {0}. ORION {1} is ready to install", {kThis, kNewer}); });
    write(update_ + "/failed.txt", std::string(kNewer) + "\tthe drive is full\n");
    told(
        [&]()
        {
            return is_out() + trf(". It could not be installed ({0}): Check now tries again",
                                  {"the drive is full"});
        });
    std::filesystem::remove(update_ + "/failed.txt");
    serve();
    auto design = show();
    Hold hold(held_); // goes before the design, which waits for the answer as it closes
    said_in_both(*design, []() { return trf("ORION {0}: checking…", {kThis}); });
}

// Check now pressed again before GitHub has answered says it is still
// asking, and asks nothing a second time.
TEST_F(ConsoleUpdates, CheckNowPressedAgainWaitsForTheAnswer)
{
    releases(kThis);
    serve();
    hui::orion::LibraryPrefs prefs;
    prefs.check_updates = false; // only when asked
    auto design = show(prefs);
    Hold hold(held_);
    to_check_now(*design);
    send(*design, press(Action::confirm), 0.0f);
    EXPECT_TRUE(shows(*design, std::string("ORION ") + kThis + ": checking")) << screen(*design);
    send(*design, idle(), 3.0f);
    send(*design, press(Action::confirm), 0.0f);
    EXPECT_TRUE(shows(*design, std::string("ORION ") + kThis + ": still checking (3 s)"))
        << screen(*design);
    hold.release();
    ASSERT_TRUE(wait_for(*design, std::string("ORION ") + kThis + " is the newest"))
        << screen(*design);
    EXPECT_EQ(console_.asked("/releases/latest"), 1);
}

// What the helper did while ORION was closed is said once at the next
// start: an update that went in, and its spent files are removed.
TEST_F(ConsoleUpdates, AnUpdateThatWentInIsSaidAtTheNextStart)
{
    releases(kThis);
    serve();
    write(library_.self_path + "/update-result.txt", std::string("1 ") + kThis + "\n");
    write(update_ + "/stage/version.txt", std::string(kThis) + "\n");
    write(update_ + "/stage/files.txt", "eboot.bin\n");
    write(update_ + "/stage/eboot.bin", "what was installed");
    write(update_ + "/failed.txt", "01.200.000\tan older failure\n");
    auto design = show();
    send(*design, idle(), 0.5f);
    EXPECT_TRUE(says(*design, std::string("ORION is updated to ") + kThis)) << screen(*design);
    EXPECT_FALSE(std::filesystem::exists(library_.self_path + "/update-result.txt"));
    EXPECT_FALSE(std::filesystem::exists(update_ + "/stage"));
    EXPECT_FALSE(std::filesystem::exists(update_ + "/failed.txt"));
    EXPECT_TRUE(logged(std::string("helper: installed ") + kThis)) << log();
    EXPECT_TRUE(logged("orion: removed the spent update files")) << log();
}

// One that did not go in says why, and is not fetched again by itself (it
// would ask on every start): Check now tries again.
TEST_F(ConsoleUpdates, AnUpdateThatFailedIsNotTriedAgainByItself)
{
    serve();
    write(library_.self_path + "/update-result.txt",
          std::string("0 ") + kNewer + "\tthe drive is full\n");
    auto design = show();
    send(*design, idle(), 0.5f);
    EXPECT_TRUE(
        says(*design, std::string("ORION could not update to ") + kNewer + ": the drive is full"))
        << screen(*design);
    EXPECT_EQ(read("update/failed.txt"), std::string(kNewer) + "\tthe drive is full\n");
    to_check_now(*design);
    ASSERT_TRUE(wait_for(*design, std::string("ORION ") + kThis + ". ORION " + kNewer +
                                      " is out. It could not be installed (the drive is full)"))
        << screen(*design);
    EXPECT_EQ(console_.asked(kZipAddress), 0);
    EXPECT_TRUE(logged(std::string("orion: ") + kNewer + " failed before; not by itself")) << log();
    // Asked for: fetched again.
    send(*design, press(Action::confirm));
    ASSERT_TRUE(until(*design, [&]() { return console_.asked(kZipAddress) == 1; }))
        << screen(*design);
}

// A check GitHub never answers would be the last one: asked again after a
// while, ORION leaves it alone and starts another.
TEST_F(ConsoleUpdates, ACheckThatHangsIsStartedAgain)
{
    serve();
    hui::orion::LibraryPrefs prefs;
    prefs.check_updates = false;
    auto design = show(prefs);
    Hold hold(held_);
    to_check_now(*design);
    send(*design, press(Action::confirm));
    ASSERT_TRUE(until(*design, [&]() { return console_.asked("/releases/latest") == 1; }));
    // Asked again too soon: it is still at it.
    send(*design, idle(), 10.0f);
    send(*design, press(Action::confirm));
    EXPECT_TRUE(mentions(*design, "still checking (")) << screen(*design);
    EXPECT_EQ(console_.asked("/releases/latest"), 1);
    send(*design, idle(), 10.0f);
    send(*design, press(Action::confirm));
    ASSERT_TRUE(until(*design, [&]() { return console_.asked("/releases/latest") == 2; }))
        << screen(*design);
    EXPECT_TRUE(logged("s; starting a new one")) << log();
    // The answer comes: one download, whichever of them it was for.
    hold.release();
    ASSERT_TRUE(until(*design, [&]() { return console_.asked(kZipAddress) == 1; }))
        << screen(*design);
    send(*design, idle(), 2.0f);
    EXPECT_EQ(console_.asked(kZipAddress), 1);
}

// The new ORION, opened for the first time after it was installed beside
// the old one: the play times come along from the old one's folder, and it
// says what to delete.
TEST_F(ConsoleUpdates, TheNewOrionBringsThePlayTimesAlong)
{
    const std::string old_path = dir_ + "/homebrew/PPSA99061";
    write(old_path + "/play-log.txt", "1000 4600 PPSA90102\n");
    write(dir_ + "/move-pending.txt", std::string(kOwnId) + "\tPPSA99061\t" + old_path + "\n");
    hui::orion::LibraryPrefs prefs;
    prefs.check_updates = false;
    auto design = show(prefs);
    send(*design, idle(), 1.0f);
    EXPECT_FALSE(says(*design, "This is the new ORION")); // the library first
    send(*design, idle(), 1.0f);
    EXPECT_TRUE(says(*design, "This is the new ORION")) << screen(*design);
    EXPECT_TRUE(mentions(*design, "Delete the old ORION (PPSA99061)")) << screen(*design);
    EXPECT_TRUE(says(*design, "Autoboot: point your autoloader at")) << screen(*design);
    // Where the autoloader finds the new one: in the folder it is in, which
    // may be on a drive (the dialog breaks the path).
    EXPECT_TRUE(shows_path(*design, "Autoboot: point your autoloader at ",
                           library_.self_path + "/assets/payloads/orion-autostart.elf"))
        << screen(*design);
    std::string log;
    hui::save::read_file(library_.self_path + "/play-log.txt", &log, 4096);
    EXPECT_EQ(log, "1000 4600 PPSA90102\n");
    EXPECT_FALSE(std::filesystem::exists(dir_ + "/move-pending.txt")); // said once
    send(*design, press(Action::confirm));
    send(*design, idle(), 1.0f);
    EXPECT_FALSE(says(*design, "This is the new ORION"));
    // They count from this first start on: they came once ORION's own had
    // been read, and what was played last was missing until the next look.
    EXPECT_TRUE(says(*design, "Continue playing")) << screen(*design);
}

// A note of a move in another shape (an older ORION's) says nothing.
TEST_F(ConsoleUpdates, ANoteOfAMoveInAnotherShapeSaysNothing)
{
    write(dir_ + "/move-pending.txt", std::string(kOwnId) + "\n");
    hui::orion::LibraryPrefs prefs;
    prefs.check_updates = false;
    auto design = show(prefs);
    send(*design, idle(), 3.0f);
    EXPECT_FALSE(says(*design, "This is the new ORION")) << screen(*design);
    EXPECT_FALSE(says(*design, "OK")) << screen(*design);
}

// The ORION of the title ID before this one: its next update installs it as
// a new title, beside itself.
class ConsoleOldOrion : public ConsoleUpdates
{
  protected:
    static constexpr const char *kOldId = "PPSA99061";
    void SetUp() override
    {
        ConsoleUpdates::SetUp();
        be(kOldId);
    }
    static hui::orion::LibraryPrefs unchecked()
    {
        hui::orion::LibraryPrefs prefs;
        prefs.check_updates = false;
        return prefs;
    }
};

// It says once, before the move, what its next update will do.
TEST_F(ConsoleOldOrion, TheMoveIsAnnouncedOnce)
{
    {
        auto design = show(unchecked());
        send(*design, idle(), 1.0f);
        EXPECT_FALSE(says(*design, "A heads-up about the next update"));
        send(*design, idle(), 1.0f);
        EXPECT_TRUE(says(*design, "A heads-up about the next update")) << screen(*design);
        EXPECT_TRUE(mentions(*design, std::string("(") + kOwnId + ")")) << screen(*design);
        EXPECT_EQ(read("new-title-id.txt"), std::string(kOwnId) + "\n");
        send(*design, press(Action::confirm));
        send(*design, idle(), 1.0f);
        EXPECT_FALSE(says(*design, "A heads-up about the next update"));
    }
    auto again = show(unchecked());
    send(*again, idle(), 3.0f);
    EXPECT_FALSE(says(*again, "A heads-up about the next update")) << screen(*again);
}

// Not over what the player has opened meanwhile, which had the buttons under
// it: when that is shut.
TEST_F(ConsoleOldOrion, TheAnnouncementWaitsForTheLibrary)
{
    auto design = show(unchecked());
    send(*design, press(Action::l3));
    send(*design, idle(), 3.0f);
    EXPECT_FALSE(says(*design, "A heads-up about the next update")) << screen(*design);
    send(*design, press(Action::back));
    EXPECT_TRUE(says(*design, "A heads-up about the next update")) << screen(*design);
}

// A release built for the new title ID goes into a folder of its own beside
// this ORION, which stays: the helper is told where, and to open this one
// again when the system has not listed the new title yet.
TEST_F(ConsoleOldOrion, TheNextTitlesReleaseIsInstalledBeside)
{
    write(dir_ + "/new-title-id.txt", std::string(kOwnId) + "\n"); // the heads-up was given
    serve();
    auto design = show();
    ASSERT_TRUE(asks(*design)) << screen(*design);
    EXPECT_EQ(lines(read("update/stage/files.txt")),
              (std::vector<std::string>{"eboot.bin", "sce_sys/param.json"}));
    send(*design, press(Action::confirm));
    EXPECT_TRUE(played(Cue::select));
    const std::string target = dir_ + "/homebrew/" + kOwnId;
    EXPECT_EQ(read("launch-request.txt"), std::string(kOwnId) + "\n@update " + update_ +
                                              "/stage\t" + target + "\n@fallback " + kOldId + "\n");
    EXPECT_EQ(read("move-pending.txt"),
              std::string(kOwnId) + "\t" + kOldId + "\t" + library_.self_path + "\n");
    EXPECT_TRUE(logged(std::string("orion: installing ") + kOwnId + " beside, in " + target))
        << log();
}

// Opened again because the system had not listed the new title yet: it
// says what to do, at every start until the new one has been opened.
TEST_F(ConsoleOldOrion, AfterTheMoveTheOldOneSaysWhatToDo)
{
    write(dir_ + "/move-pending.txt",
          std::string(kOwnId) + "\t" + kOldId + "\t" + library_.self_path + "\n");
    auto design = show(unchecked());
    send(*design, idle(), 2.0f);
    EXPECT_TRUE(says(*design, "The new ORION is installed")) << screen(*design);
    EXPECT_TRUE(mentions(*design, "Close this ORION, delete its tile")) << screen(*design);
    EXPECT_TRUE(std::filesystem::exists(dir_ + "/move-pending.txt"));
}

// A note in any other shape (an earlier ORION left one) is no note of this
// move: nothing is said of one.
TEST_F(ConsoleOldOrion, ANoteInAnotherShapeIsNotOfThisMove)
{
    write(dir_ + "/new-title-id.txt", std::string(kOwnId) + "\n"); // the heads-up was given
    for (const std::string &note :
         {std::string(kOwnId) + "\t" + library_.self_path + "\n",
          std::string("PPSA90001\t") + kOldId + "\t" + library_.self_path + "\n"})
    {
        write(dir_ + "/move-pending.txt", note);
        auto design = show(unchecked());
        send(*design, idle(), 3.0f);
        EXPECT_FALSE(says(*design, "The new ORION is installed")) << note << screen(*design);
    }
}

} // namespace
