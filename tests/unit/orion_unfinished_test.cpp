// ORION Media Center - Tests: what ends when ORION closes, asked about and told of afterwards.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/unfinished.hpp"

#include "core/save_file.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <string>
#include <vector>

namespace
{

using hui::orion::ActivityNow;
using hui::orion::closing_question;
using hui::orion::cut_short_note;
using hui::orion::cut_short_text;
using hui::orion::Fetch;
using hui::orion::open_jobs;
using hui::orion::open_jobs_text;
using hui::orion::OpenJob;
using hui::orion::read_open_jobs;
using Kind = hui::orion::OpenJob::Kind;

OpenJob job(Kind kind, const std::string &name, Fetch from = Fetch::romm_game)
{
    OpenJob open;
    open.kind = kind;
    open.from = from;
    open.name = name;
    return open;
}

// What runs comes before what waits, as each of them goes to the installer or
// to the network: an app to uninstall waits longest.
TEST(OrionUnfinished, WhatRunsAndWhatWaitsEndsWithOrion)
{
    ActivityNow now;
    EXPECT_TRUE(open_jobs(now).empty());
    now.installing = true;
    now.install_name = "Moon Garden";
    now.sending = true;
    now.package_name = "Seeds.pkg";
    now.fetching = true;
    now.fetch = Fetch::drive_game;
    now.fetch_name = "Amber Vault";
    now.packages_waiting = {"Night Pack.pkg"};
    now.romm_waiting = {"Moss Engine", "Quiet Orbit"};
    now.apps_waiting = {"Tidal Echo"};
    now.deleting = {"Slate Reef", "Slate Vale"};
    EXPECT_EQ(open_jobs(now),
              (std::vector<OpenJob>{
                  job(Kind::install, "Moon Garden"), job(Kind::install, "Seeds.pkg"),
                  job(Kind::fetch, "Amber Vault", Fetch::drive_game),
                  job(Kind::erase, "Slate Reef"), job(Kind::erase, "Slate Vale"),
                  job(Kind::install, "Night Pack.pkg"), job(Kind::fetch, "Moss Engine"),
                  job(Kind::fetch, "Quiet Orbit"), job(Kind::uninstall, "Tidal Echo")}));
}

// What goes on by itself at the next start, is over in a moment or needs
// ORION no more is nothing to ask about.
TEST(OrionUnfinished, WhatLosesNothingIsNotAskedAbout)
{
    ActivityNow now;
    now.art = true;
    now.romm_listing = true;
    now.scanning = true;
    now.updating = true;
    now.unpacking = true;
    now.backgrounds = true;
    now.pictures = true;
    now.uninstalling = true; // the system has been asked, and does it
    now.uninstall_name = "Tidal Echo";
    now.sending = true;
    now.package_name = "Seeds.pkg";
    now.package_read = true;
    now.fetching = true;
    now.fetch_name = "Amber Vault";
    for (const Fetch what : {Fetch::romm_save, Fetch::romm_state})
    {
        now.fetch = what;
        EXPECT_TRUE(open_jobs(now).empty());
    }
    now.package_read = false;
    EXPECT_EQ(open_jobs(now), std::vector<OpenJob>{job(Kind::install, "Seeds.pkg")});
}

// The question names the first of them and counts the rest; the answer in
// focus loses nothing.
TEST(OrionUnfinished, TheQuestionNamesWhatStops)
{
    const std::string stops =
        "It stops when ORION closes, and has to be started again from the beginning.";
    const hui::ui::DialogContent one =
        closing_question({job(Kind::install, "Moon Garden")}, "Close anyway");
    EXPECT_EQ(one.title, "Still installing Moon Garden");
    EXPECT_EQ(one.title_name, "Moon Garden");
    EXPECT_EQ(one.body, stops);
    ASSERT_EQ(one.buttons.size(), 2u);
    EXPECT_EQ(one.buttons[0].label, "Keep ORION open");
    EXPECT_EQ(one.buttons[1].label, "Close anyway");
    EXPECT_EQ(one.default_button, 0);

    const hui::ui::DialogContent two = closing_question(
        {job(Kind::fetch, "Amber Vault"), job(Kind::fetch, "Moss Engine")}, "Start anyway");
    EXPECT_EQ(two.title, "Still downloading Amber Vault");
    EXPECT_EQ(two.body, stops + "\n1 more waits its turn and goes with it.");
    EXPECT_EQ(two.buttons[1].label, "Start anyway");

    const hui::ui::DialogContent three =
        closing_question({job(Kind::uninstall, "Tidal Echo"), job(Kind::uninstall, "Ciel Ouvert"),
                          job(Kind::uninstall, "Glyph Garden")},
                         "Close anyway");
    EXPECT_EQ(three.title, "Still uninstalling Tidal Echo");
    EXPECT_EQ(three.body, stops + "\n2 more wait their turn and go with it.");

    // A deletion does not begin again: some of the game is gone.
    const hui::ui::DialogContent folder =
        closing_question({job(Kind::erase, "Slate Reef")}, "Close anyway");
    EXPECT_EQ(folder.title, "Still deleting Slate Reef");
    EXPECT_EQ(folder.body, "It stops when ORION closes, and what is left of the game stays on its "
                           "drive until it is deleted again.");
}

TEST(OrionUnfinished, TheRecordKeepsEachOfThem)
{
    const std::vector<OpenJob> open = {
        job(Kind::install, "Moon Garden"), job(Kind::fetch, "Amber Vault"),
        job(Kind::fetch, "Quiet: Orbit", Fetch::drive_game), job(Kind::uninstall, "Tidal Echo"),
        job(Kind::erase, "Slate Reef")};
    const std::string text = open_jobs_text(open);
    EXPECT_EQ(text, "install\tMoon Garden\nromm\tAmber Vault\ndrive\tQuiet: Orbit\n"
                    "uninstall\tTidal Echo\ndelete\tSlate Reef\n");
    EXPECT_EQ(read_open_jobs(text), open);
    EXPECT_EQ(open_jobs_text({}), "");
    // A name is one line of the record, whatever is in it.
    const std::vector<OpenJob> odd =
        read_open_jobs(open_jobs_text({job(Kind::install, "Moon\nGarden")}));
    ASSERT_EQ(odd.size(), 1u);
    EXPECT_EQ(odd[0].name.find('\n'), std::string::npos);
}

// A record that was cut off in the middle, or changed by hand.
TEST(OrionUnfinished, WhatIsNoRecordIsPassedOver)
{
    EXPECT_TRUE(read_open_jobs("").empty());
    EXPECT_TRUE(read_open_jobs("\n\n\t\ninstall\ninstall\t\nremoved\tMoon Garden\n").empty());
    EXPECT_EQ(read_open_jobs("romm\tAmber Vault"),
              std::vector<OpenJob>{job(Kind::fetch, "Amber Vault")});
}

TEST(OrionUnfinished, TheNextStartSaysWhatWasCutShort)
{
    const OpenJob install = job(Kind::install, "Moon Garden");
    const OpenJob romm = job(Kind::fetch, "Amber Vault");
    const OpenJob drive = job(Kind::fetch, "Quiet Orbit", Fetch::drive_game);
    const OpenJob uninstall = job(Kind::uninstall, "Tidal Echo");
    EXPECT_EQ(cut_short_text(install),
              "Could not install Moon Garden: ORION was closed before it was done");
    EXPECT_EQ(cut_short_text(romm),
              "Could not download Amber Vault: ORION was closed before it was done");
    EXPECT_EQ(cut_short_text(drive),
              "Could not copy Quiet Orbit: ORION was closed before it was done");
    EXPECT_EQ(cut_short_text(uninstall),
              "Could not remove Tidal Echo: ORION was closed before it was done");
    EXPECT_EQ(cut_short_text(job(Kind::erase, "Slate Reef")),
              "Could not delete Slate Reef (ORION was closed before it was done)");
    EXPECT_EQ(cut_short_note({romm}), cut_short_text(romm));
    EXPECT_EQ(cut_short_note({install, romm}),
              "ORION was closed with 2 jobs unfinished: Activity (L3) shows them");
}

// Downloads write beside the file they become. What one that was cut off left
// goes, and a folder it was alone in; the games, and a file of the player's of
// that name elsewhere, stay.
TEST(OrionUnfinished, WhatIsLeftOfADownloadGoes)
{
    const std::string state = ::testing::TempDir() + "orion-unfinished";
    std::filesystem::remove_all(state);
    const std::vector<std::string> gone = {
        "/romm/games/gba/Amber Vault.gba.part",        "/romm/games/loose.part",
        "/romm/games/psx/Vale/Vale (Disc 1).cue.part", "/romm/games/psx/Vale/dlc/More.bin.part",
        "/romm/games/psx/Moor/Moor.bin.part",          "/shares/s1/snes/Quiet Orbit.sfc.part",
        "/shares/s1/psx/tracks/Fen/01.bin.part.part",  "/update/PPSA99062.zip.part"};
    const std::vector<std::string> kept = {"/romm/games/gba/Amber Vault.gba",
                                           "/romm/games/psx/Moor/Moor.cue",
                                           "/shares/s1/snes/Moss Engine.sfc",
                                           "/update/log.txt",
                                           "/themes/mine.part",
                                           "/notes.part"};
    for (const std::vector<std::string> &files : {gone, kept})
    {
        for (const std::string &file : files)
        {
            std::filesystem::create_directories(std::filesystem::path(state + file).parent_path());
            hui::save::write_atomic(state + file, "bytes");
        }
    }
    EXPECT_EQ(hui::orion::remove_cut_off_downloads(state), static_cast<int>(gone.size()));
    for (const std::string &file : gone)
        EXPECT_FALSE(std::filesystem::exists(state + file)) << file;
    for (const std::string &file : kept)
        EXPECT_TRUE(std::filesystem::exists(state + file)) << file;
    EXPECT_FALSE(std::filesystem::exists(state + "/romm/games/psx/Vale"));
    EXPECT_FALSE(std::filesystem::exists(state + "/shares/s1/psx/tracks"));
    EXPECT_TRUE(std::filesystem::exists(state + "/romm/games/gba"));
    EXPECT_EQ(hui::orion::remove_cut_off_downloads(state), 0);
    std::filesystem::remove_all(state);
    EXPECT_EQ(hui::orion::remove_cut_off_downloads(state), 0); // no such folders
}

} // namespace
