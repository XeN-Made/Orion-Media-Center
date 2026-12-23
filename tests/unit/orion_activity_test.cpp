// ORION Media Center - Tests: the Activity sheet, its jobs and how it closes.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "component_fixture.hpp"
#include "orion/activity_panel.hpp"
#include "ui/theme.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <vector>

namespace
{

using hui::Action;
using hui::orion::activity_jobs;
using hui::orion::ActivityJob;
using hui::orion::ActivityNow;
using hui::orion::ActivityPanel;
using hui::orion::ActivityState;

constexpr std::uint64_t kMegabyte = 1024u * 1024u;
constexpr std::uint64_t kGigabyte = 1024u * kMegabyte;

class OrionActivity : public hui::testing::ComponentFixture
{
  protected:
    void settle(ActivityPanel &panel)
    {
        for (int i = 0; i < 30; ++i)
            panel.update(kFrame);
    }
};

// Jobs with a known end and without one draw in every theme; with none it
// says nothing is running.
TEST_F(OrionActivity, DrawsItsJobsInEveryTheme)
{
    for (const hui::ui::Theme &theme : hui::ui::themes())
    {
        ActivityPanel panel;
        panel.set_theme(theme, false);
        panel.open(feedback_);
        settle(panel);
        auto empty = canvas();
        panel.draw(empty);
        expect_drawn(theme.id);
        ActivityJob install;
        install.text = "Installing Moon Garden  ·  1.2 GB of 31.8 GB";
        install.progress = 0.04f;
        install.detail = "24.3 MB/s  ·  about 21 min left";
        ActivityJob art;
        art.text = "Copying game backgrounds…";
        ActivityJob waiting;
        waiting.text = "Install Moon Garden Soundtrack.pkg";
        waiting.state = hui::orion::ActivityState::waiting;
        ActivityJob done;
        done.text = "Installed Harbour Lights";
        done.state = hui::orion::ActivityState::done;
        ActivityJob failed;
        failed.text = "Could not install Paper Kites";
        failed.state = hui::orion::ActivityState::failed;
        panel.set_jobs({install, art, waiting, done, failed});
        panel.update(kFrame);
        const std::size_t before = list_.instances().size();
        auto busy = canvas();
        panel.draw(busy);
        expect_drawn(theme.id);
        EXPECT_GT(list_.instances().size(), before) << theme.id;
    }
}

// The average since it started, and the time that leaves; nothing in the
// first seconds or before a byte has come.
TEST(OrionActivitySpeed, SaysTheAverageAndTheTimeLeft)
{
    using hui::orion::transfer_speed;
    constexpr std::uint64_t kMb = 1024u * 1024u;
    EXPECT_EQ(transfer_speed(10 * kMb, 100 * kMb, 1.0), "");
    EXPECT_EQ(transfer_speed(0, 100 * kMb, 30.0), "");
    EXPECT_EQ(transfer_speed(240 * kMb, 0, 10.0), "24.0 MB/s");
    EXPECT_EQ(transfer_speed(240 * kMb, 240 * kMb, 10.0), "24.0 MB/s");
    EXPECT_EQ(transfer_speed(240 * kMb, 241 * kMb, 10.0), "24.0 MB/s  ·  about a minute left");
    // 24 MB/s with 36,000 MB to go: 25 minutes.
    EXPECT_EQ(transfer_speed(240 * kMb, 36240 * kMb, 10.0), "24.0 MB/s  ·  about 25 min left");
    // 10 MB/s with 50,000 MB to go: 84 minutes (83.3, rounded up).
    EXPECT_EQ(transfer_speed(100 * kMb, 50100 * kMb, 10.0), "10.0 MB/s  ·  about 1 h 24 min left");
}

// A queue longer than the sheet scrolls, refusing at its ends; Square asks
// for the finished jobs to go, and refuses when there are none.
TEST_F(OrionActivity, ScrollsAQueueAndClearsWhatEnded)
{
    using hui::orion::ActivityState;
    ActivityPanel panel;
    panel.open(feedback_);
    std::vector<ActivityJob> jobs;
    for (int i = 0; i < 20; ++i)
    {
        ActivityJob job;
        job.text = "Install add-on " + std::to_string(i);
        job.state = ActivityState::waiting;
        jobs.push_back(job);
    }
    panel.set_jobs(jobs);
    settle(panel);
    auto first = canvas();
    panel.draw(first); // lays the rows out

    feedback_.cues.clear();
    EXPECT_FALSE(panel.handle(press(Action::west), feedback_));
    EXPECT_FALSE(panel.take_clear());
    EXPECT_TRUE(asked(hui::audio::Cue::error));

    EXPECT_FALSE(panel.handle(nav(hui::Direction::up), feedback_));
    EXPECT_EQ(panel.first_shown(), 0);
    for (int i = 0; i < 40; ++i)
        panel.handle(nav(hui::Direction::down), feedback_);
    const int last = panel.first_shown();
    EXPECT_GT(last, 0);
    EXPECT_LT(last, 20);
    panel.handle(nav(hui::Direction::down), feedback_);
    EXPECT_EQ(panel.first_shown(), last);

    jobs[19].state = ActivityState::done;
    panel.set_jobs(jobs);
    EXPECT_FALSE(panel.handle(press(Action::west), feedback_));
    EXPECT_TRUE(panel.take_clear());
    EXPECT_FALSE(panel.take_clear());

    // Fewer jobs: the top row comes back into the list.
    jobs.resize(3);
    panel.set_jobs(jobs);
    panel.update(kFrame);
    EXPECT_EQ(panel.first_shown(), 0);
}

// Circle closes it, and so does L3, the button that opened it.
TEST_F(OrionActivity, CircleOrL3Closes)
{
    ActivityPanel panel;
    EXPECT_FALSE(panel.handle(press(Action::back), feedback_)); // closed: nothing to do
    panel.open(feedback_);
    settle(panel);
    EXPECT_TRUE(panel.is_open());
    EXPECT_FALSE(panel.handle(press(Action::down), feedback_));
    EXPECT_TRUE(panel.handle(press(Action::l3), feedback_));
    EXPECT_TRUE(panel.handle(press(Action::back), feedback_));
    panel.close(feedback_);
    settle(panel);
    EXPECT_FALSE(panel.is_open());
}

// Under a gigabyte in megabytes, to the nearest; from there in gigabytes
// with a tenth.
TEST(OrionActivitySizes, AreWordedAsPeopleReadThem)
{
    using hui::orion::megabytes;
    using hui::orion::size_text;
    EXPECT_EQ(megabytes(0), "0 MB");
    EXPECT_EQ(megabytes(kMegabyte / 2 - 1), "0 MB");
    EXPECT_EQ(megabytes(kMegabyte / 2), "1 MB");
    EXPECT_EQ(megabytes(850 * kMegabyte), "850 MB");
    EXPECT_EQ(megabytes(5000 * kMegabyte), "5000 MB");
    EXPECT_EQ(size_text(0), "0 MB");
    EXPECT_EQ(size_text(850 * kMegabyte), "850 MB");
    EXPECT_EQ(size_text(kGigabyte - 1), "1024 MB");
    EXPECT_EQ(size_text(kGigabyte), "1.0 GB");
    EXPECT_EQ(size_text(12697 * kMegabyte), "12.4 GB");
    EXPECT_EQ(size_text(825 * kGigabyte), "825.0 GB");
}

TEST(OrionActivityJobs, NothingGoingOnIsNoJob)
{
    EXPECT_TRUE(activity_jobs(ActivityNow{}).empty());
    // What a service was last doing says nothing once it has stopped.
    ActivityNow idle;
    idle.install_name = "Moon Garden";
    idle.install_total = kGigabyte;
    idle.package_name = "moon.pkg";
    idle.romm_name = "Amber Vault";
    idle.update_version = "01.300.000";
    idle.unpacking = true;
    idle.art_jobs = 4;
    idle.art_waiting = {"Amber Vault"};
    idle.romm_total = 9;
    EXPECT_TRUE(activity_jobs(idle).empty());
}

// A game going in: its name alone until its size is known, then how much
// of it is in, a bar, and its speed once there is one to tell.
TEST(OrionActivityJobs, AnInstallSaysHowFarItIs)
{
    ActivityNow now;
    now.installing = true;
    now.install_name = "Moon Garden";
    now.install_done = 3 * kGigabyte;
    now.install_seconds = 60.0;
    std::vector<ActivityJob> jobs = activity_jobs(now);
    ASSERT_EQ(jobs.size(), 1u);
    EXPECT_EQ(jobs[0].text, "Installing Moon Garden…");
    EXPECT_LT(jobs[0].progress, 0.0f);
    EXPECT_EQ(jobs[0].state, ActivityState::running);
    // A speed with no time left to tell.
    EXPECT_EQ(jobs[0].detail, hui::orion::transfer_speed(3 * kGigabyte, 0, 60.0));
    EXPECT_FALSE(jobs[0].detail.empty());

    now.install_total = 32 * kGigabyte;
    now.install_done = 8 * kGigabyte;
    jobs = activity_jobs(now);
    ASSERT_EQ(jobs.size(), 1u);
    EXPECT_EQ(jobs[0].text, "Installing Moon Garden  ·  8.0 GB of 32.0 GB");
    EXPECT_FLOAT_EQ(jobs[0].progress, 0.25f);
    EXPECT_EQ(jobs[0].detail, hui::orion::transfer_speed(8 * kGigabyte, 32 * kGigabyte, 60.0));
    EXPECT_NE(jobs[0].detail.find("left"), std::string::npos);
    // In its first seconds there is no speed to tell.
    now.install_seconds = 1.0;
    EXPECT_TRUE(activity_jobs(now)[0].detail.empty());
    // A 7z is read in more than one pass: never more than all of it.
    now.install_done = 40 * kGigabyte;
    now.install_seconds = 600.0;
    jobs = activity_jobs(now);
    EXPECT_EQ(jobs[0].text, "Installing Moon Garden  ·  32.0 GB of 32.0 GB");
    EXPECT_FLOAT_EQ(jobs[0].progress, 1.0f);
    EXPECT_EQ(jobs[0].detail.find("left"), std::string::npos);
}

TEST(OrionActivityJobs, APackageAndARommGameSayWhatHasCome)
{
    ActivityNow now;
    now.sending = true;
    now.package_name = "moon-garden.pkg";
    now.package_size = 4 * kGigabyte;
    now.package_sent = kGigabyte;
    now.romm_downloading = true;
    now.romm_name = "Amber Vault";
    now.romm_written = 12 * kMegabyte;
    std::vector<ActivityJob> jobs = activity_jobs(now);
    ASSERT_EQ(jobs.size(), 2u);
    EXPECT_EQ(jobs[0].text,
              "Sending moon-garden.pkg to the console's installer  ·  1.0 GB of 4.0 GB");
    EXPECT_FLOAT_EQ(jobs[0].progress, 0.25f);
    EXPECT_TRUE(jobs[0].detail.empty());
    // RomM does not say how large a game is: no bar.
    EXPECT_EQ(jobs[1].text, "Downloading Amber Vault from RomM  ·  12 MB");
    EXPECT_LT(jobs[1].progress, 0.0f);
    // The server counts what it was asked for again: never more than all.
    now.package_sent = 9 * kGigabyte;
    jobs = activity_jobs(now);
    EXPECT_EQ(jobs[0].text,
              "Sending moon-garden.pkg to the console's installer  ·  4.0 GB of 4.0 GB");
    EXPECT_FLOAT_EQ(jobs[0].progress, 1.0f);
    // A size not known yet: no bar, and nothing sent of nothing.
    now.package_size = 0;
    jobs = activity_jobs(now);
    EXPECT_EQ(jobs[0].text, "Sending moon-garden.pkg to the console's installer  ·  0 MB of 0 MB");
    EXPECT_LT(jobs[0].progress, 0.0f);
}

// An update comes as a ZIP, against the size GitHub lists when it lists
// one; then it is checked and unpacked, with no end to tell.
TEST(OrionActivityJobs, AnUpdateDownloadsThenUnpacks)
{
    ActivityNow now;
    now.updating = true;
    now.update_version = "01.300.000";
    now.update_done = 30 * kMegabyte;
    std::vector<ActivityJob> jobs = activity_jobs(now);
    ASSERT_EQ(jobs.size(), 1u);
    EXPECT_EQ(jobs[0].text, "Downloading ORION 01.300.000  ·  30 MB");
    EXPECT_LT(jobs[0].progress, 0.0f);
    now.update_size = 120 * kMegabyte;
    jobs = activity_jobs(now);
    EXPECT_EQ(jobs[0].text, "Downloading ORION 01.300.000  ·  30 MB of 120 MB");
    EXPECT_FLOAT_EQ(jobs[0].progress, 0.25f);
    now.unpacking = true;
    jobs = activity_jobs(now);
    ASSERT_EQ(jobs.size(), 1u);
    EXPECT_EQ(jobs[0].text, "Checking and unpacking ORION 01.300.000…");
    EXPECT_LT(jobs[0].progress, 0.0f);
}

// Box art names the game looked for now, counts it among those the run
// looks at, and lists the next few under the bar.
TEST(OrionActivityJobs, BoxArtNamesTheGameAndTheNextFew)
{
    ActivityNow now;
    now.art = true;
    // Before the run has said how many: no bar.
    std::vector<ActivityJob> jobs = activity_jobs(now);
    ASSERT_EQ(jobs.size(), 1u);
    EXPECT_EQ(jobs[0].text, "Downloading box art  ·  0 of 0");
    EXPECT_LT(jobs[0].progress, 0.0f);
    EXPECT_TRUE(jobs[0].detail.empty());

    now.art_jobs = 20;
    now.art_done = 5;
    now.art_waiting = {"Amber Vault"};
    jobs = activity_jobs(now);
    EXPECT_EQ(jobs[0].text, "Downloading box art for Amber Vault  ·  6 of 20");
    EXPECT_FLOAT_EQ(jobs[0].progress, 0.25f);
    EXPECT_TRUE(jobs[0].detail.empty()); // none after it to name

    now.art_waiting = {"Amber Vault", "Brass Meridian", "Cinder Atlas", "Dusk Harbour"};
    jobs = activity_jobs(now);
    EXPECT_EQ(jobs[0].text, "Downloading box art for Amber Vault  ·  6 of 20");
    // Twenty, less the five done and the four named.
    EXPECT_EQ(jobs[0].detail, "Next: Brass Meridian, Cinder Atlas, Dusk Harbour and 11 more");

    // The last ones: no more after those named, and the count stops at all.
    now.art_done = 18;
    now.art_waiting = {"Dusk Harbour", "Ember Run"};
    jobs = activity_jobs(now);
    EXPECT_EQ(jobs[0].text, "Downloading box art for Dusk Harbour  ·  19 of 20");
    EXPECT_EQ(jobs[0].detail, "Next: Ember Run");
    now.art_done = 20;
    now.art_waiting = {"Ember Run"};
    EXPECT_EQ(activity_jobs(now)[0].text, "Downloading box art for Ember Run  ·  20 of 20");
    now.art_waiting.clear();
    jobs = activity_jobs(now);
    EXPECT_EQ(jobs[0].text, "Downloading box art  ·  20 of 20");
    EXPECT_FLOAT_EQ(jobs[0].progress, 1.0f);
}

TEST(OrionActivityJobs, RommsListIsCountedOnceRommSaysHowLong)
{
    ActivityNow now;
    now.romm_listing = true;
    std::vector<ActivityJob> jobs = activity_jobs(now);
    ASSERT_EQ(jobs.size(), 1u);
    EXPECT_EQ(jobs[0].text, "Asking RomM for its games…");
    EXPECT_LT(jobs[0].progress, 0.0f);
    now.romm_total = 400;
    now.romm_games = 100;
    jobs = activity_jobs(now);
    EXPECT_EQ(jobs[0].text, "Listing RomM's games  ·  100 of 400");
    EXPECT_FLOAT_EQ(jobs[0].progress, 0.25f);
    // More listed than it said there were: the bar stays full.
    now.romm_games = 450;
    EXPECT_FLOAT_EQ(activity_jobs(now)[0].progress, 1.0f);
}

// Everything at once: what runs, the most wanted first; then what waits its
// turn, the packages before RomM's games; then what ended, as it was kept.
TEST(OrionActivityJobs, ListsWhatRunsThenWhatWaitsThenWhatEnded)
{
    ActivityJob copied;
    copied.text = "Moon Garden is installed";
    copied.state = ActivityState::done;
    ActivityJob lost;
    lost.text = "Could not install Tidal Echo";
    lost.state = ActivityState::failed;
    const std::vector<ActivityJob> ended = {lost, copied};

    ActivityNow now;
    now.installing = true;
    now.install_name = "Moon Garden";
    now.sending = true;
    now.package_name = "a.pkg";
    now.romm_downloading = true;
    now.romm_name = "Amber Vault";
    now.updating = true;
    now.update_version = "01.300.000";
    now.art = true;
    now.romm_listing = true;
    now.scanning = true;
    now.backgrounds = true;
    now.pictures = true;
    now.packages_waiting = {"/mnt/usb0/b.pkg", "/mnt/usb0/c.pkg"};
    now.romm_waiting = {"Brass Meridian"};
    now.finished = ended;
    const std::vector<ActivityJob> jobs = activity_jobs(now);
    const std::vector<std::string> wanted = {
        "Installing Moon Garden…",
        "Sending a.pkg to the console's installer  ·  0 MB of 0 MB",
        "Downloading Amber Vault from RomM  ·  0 MB",
        "Downloading ORION 01.300.000  ·  0 MB",
        "Downloading box art  ·  0 of 0",
        "Asking RomM for its games…",
        "Looking for emulators and their games…",
        "Copying game backgrounds…",
        "Copying HD pictures…",
        "Install /mnt/usb0/b.pkg",
        "Install /mnt/usb0/c.pkg",
        "Download Brass Meridian from RomM",
        "Could not install Tidal Echo",
        "Moon Garden is installed",
    };
    ASSERT_EQ(jobs.size(), wanted.size());
    for (std::size_t i = 0; i < wanted.size(); ++i)
    {
        EXPECT_EQ(jobs[i].text, wanted[i]) << i;
        const ActivityState state = i < 9     ? ActivityState::running
                                    : i < 12  ? ActivityState::waiting
                                    : i == 12 ? ActivityState::failed
                                              : ActivityState::done;
        EXPECT_EQ(jobs[i].state, state) << i;
    }
    // Each of the three lines alone, too.
    for (int which = 0; which < 3; ++which)
    {
        ActivityNow one;
        one.scanning = which == 0;
        one.backgrounds = which == 1;
        one.pictures = which == 2;
        const std::vector<ActivityJob> alone = activity_jobs(one);
        ASSERT_EQ(alone.size(), 1u) << which;
        EXPECT_EQ(alone[0].text, wanted[static_cast<std::size_t>(6 + which)]) << which;
        EXPECT_LT(alone[0].progress, 0.0f) << which;
    }
}

} // namespace
