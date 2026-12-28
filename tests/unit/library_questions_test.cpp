// ORION Media Center - Tests: what a row of Settings takes away, and the question it asks first.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/i18n.hpp"
#include "core/save_file.hpp"
#include "library_scenes.hpp"
#include "orion/look.hpp"
#include "orion/prefs.hpp"
#include "orion/shares.hpp"

#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

namespace
{

using hui::Action;
using hui::Direction;
using hui::audio::Cue;

// How the rows these tests look for explain themselves.
constexpr const char *kATab = "Theme, covers, sort and whether it shows";
constexpr const char *kYourLabel = "Your label: its text and colours";
constexpr const char *kAFolder = "Yours: its games join their systems' tabs";
constexpr const char *kRestore = "Back to the galaxy glass ORION starts with";
constexpr const char *kUseTheSky = "Your picture goes; game backgrounds still show";
constexpr const char *kTheme = "Built in, or a theme file of yours";

// Another press of the same button brings a switch back, but not a tab the
// player has filled. So nothing of theirs goes at the press of a button, nor
// at two: the row asks, and the answer in focus leaves all as it is.
class LibraryQuestions : public hui::testing::LibraryScenes
{
  protected:
    void SetUp() override
    {
        LibraryScenes::SetUp();
        library_.themes_dir = std::string(HUI_SOURCE_DIR) + "/assets/themes";
    }
    void TearDown() override
    {
        hui::i18n::use(nullptr);
        LibraryScenes::TearDown();
    }
    std::string file(const char *name) const
    {
        std::string bytes;
        hui::save::read_file(dir_ + "/" + name, &bytes, 1u << 20);
        return bytes;
    }
    // All that Settings keeps of the player's.
    std::string kept() const
    {
        return file("library.json") + file("theme.json") + file("shares.json") +
               file("background.png");
    }
    // The question on screen, however its lines are parted.
    bool asks(const hui::app::Concept &design, const std::string &text)
    {
        const auto tight = [](std::string line)
        {
            std::erase(line, ' ');
            return line;
        };
        std::string all;
        for (const std::string &line : said(design))
            all += tight(line);
        return all.find(tight(text)) != std::string::npos;
    }
    // Cross on the row in focus asks this. Cross once more is a no, and so
    // is Circle. The question is open again afterwards.
    void ask(hui::app::Concept &design, const std::string &title, const std::string &body)
    {
        const std::string before = kept();
        for (const Action no : {Action::confirm, Action::back})
        {
            send(design, press(Action::confirm));
            EXPECT_TRUE(played(Cue::modal_open)) << title;
            EXPECT_TRUE(asks(design, title)) << screen(design);
            EXPECT_TRUE(asks(design, body)) << screen(design);
            send(design, press(no));
            EXPECT_FALSE(asks(design, title)) << screen(design);
            EXPECT_TRUE(in_settings(design)) << screen(design);
            EXPECT_EQ(kept(), before) << title;
        }
        send(design, press(Action::confirm));
        EXPECT_TRUE(asks(design, title)) << screen(design);
    }
    // A picture of the player's behind the library.
    void put_background()
    {
        std::filesystem::copy_file(
            std::string(HUI_SOURCE_DIR) +
                "/tests/fixtures/library/homebrew/PPSA90108/sce_sys/icon0.png",
            dir_ + "/background.png");
    }
};

TEST_F(LibraryQuestions, ATabGoesOnceThePlayerAgrees)
{
    hui::orion::LibraryPrefs prefs;
    for (const char *name : {"Couch", "Party", "Later"})
        prefs.add_tab(name);
    prefs.place("PPSA90103", prefs.tabs[1].id);
    prefs.place("PPSA90104", prefs.tabs[2].id);
    auto design = show(prefs);
    for (const char *next : {"Later", "Couch"})
    {
        const std::string name = std::string(next) == "Later" ? "Party" : "Later";
        to_row(*design, kATab, name);
        send(*design, press(Action::confirm)); // its page
        down_to_setting(*design, "Its games go back to their shelves");
        ask(*design, "Delete " + name + "?", "Its games go back to their shelves.");
        agree(*design);
        for (const hui::orion::CustomTab &tab : saved().tabs)
            EXPECT_NE(tab.name, name);
        // The list again, on the tab that took its place, or the last one.
        EXPECT_EQ(row_in_focus(*design, kATab), next) << screen(*design);
    }
    ASSERT_EQ(saved().tabs.size(), 1u);
    EXPECT_EQ(saved().tabs[0].name, "Couch");
    EXPECT_TRUE(saved().placements.empty());
}

TEST_F(LibraryQuestions, ALabelGoesOnceThePlayerAgrees)
{
    hui::orion::LibraryPrefs prefs;
    for (const char *text : {"GOLD", "RARE"})
        prefs.add_label(text, 0xffffff, 0x000000);
    prefs.set_title_label("PPSA90103", prefs.labels[0].id);
    auto design = show(prefs);
    to_row(*design, kYourLabel, "GOLD");
    send(*design, press(Action::confirm)); // its page
    down_to_setting(*design, "Games wearing it go back to ORION's label");
    ask(*design, "Delete GOLD?", "Games wearing it go back to ORION's label.");
    agree(*design);
    ASSERT_EQ(saved().labels.size(), 1u);
    EXPECT_EQ(saved().labels[0].text, "RARE");
    EXPECT_TRUE(saved().title_labels.empty());
    EXPECT_EQ(row_in_focus(*design, kYourLabel), "RARE") << screen(*design);
    // The last of the list goes: the cursor is on the one before it.
    send(*design, press(Action::confirm));
    down_to_setting(*design, "Games wearing it go back to ORION's label");
    ask(*design, "Delete RARE?", "Games wearing it go back to ORION's label.");
    agree(*design);
    EXPECT_TRUE(saved().labels.empty());
    EXPECT_FALSE(row_in_focus(*design, "ORION's label: its text and colours").empty())
        << screen(*design);
}

TEST_F(LibraryQuestions, AGameFolderIsLeftOutOnceThePlayerAgrees)
{
    hui::library::EmulatorApp retroarch;
    retroarch.key = "retroarch";
    retroarch.name = "RetroArch";
    retroarch.title_id = "PPSA90120";
    retroarch.root = dir_ + "/retroarch";
    retroarch.starts_games = true;
    library_.emulator.apps.push_back(retroarch);
    hui::orion::LibraryPrefs prefs;
    prefs.rom_folders.push_back({"/mnt/usb0/roms", "", ""});
    prefs.rom_folders.push_back({"/mnt/usb0/games", "", "porpoise"}); // not on this page
    prefs.rom_folders.push_back({"/mnt/usb1/more", "", ""});
    prefs.rom_folders.push_back({"/mnt/usb1/rest", "", ""});
    auto design = show(prefs);
    const auto folders = [&]
    {
        std::string all;
        for (const hui::orion::RomFolder &folder : saved().rom_folders)
            all += folder.path + " ";
        return all;
    };
    const auto remove = [&](const std::string &path)
    {
        EXPECT_EQ(row_in_focus(*design, kAFolder), path) << screen(*design);
        send(*design, press(Action::confirm)); // the folder's page
        down_to_setting(*design, "ORION stops listing its games");
        ask(*design, "Remove " + path + "?",
            "ORION stops listing its games; nothing on the drive is touched.");
        agree(*design);
        send(*design, idle(), 1.0f);
    };
    // RetroArch's row is the one under Scan for emulators; Cross opens its page.
    to_setting(*design, "Finds the emulators on this");
    send(*design, nav(Direction::down));
    send(*design, press(Action::confirm));
    down_to_setting(*design, kAFolder);
    send(*design, nav(Direction::down));
    // The cursor stays where it was in the list, at the end one up.
    remove("/mnt/usb1/more");
    EXPECT_EQ(folders(), "/mnt/usb0/roms /mnt/usb0/games /mnt/usb1/rest ");
    remove("/mnt/usb1/rest");
    remove("/mnt/usb0/roms");
    EXPECT_EQ(folders(), "/mnt/usb0/games ");
    // The last one: the cursor is where another is added.
    EXPECT_EQ(row_in_focus(*design, "A system's folder (roms/gba)"), "Add a game folder")
        << screen(*design);
}

TEST_F(LibraryQuestions, ANetworkDriveGoesOnceThePlayerAgrees)
{
    std::vector<hui::orion::Share> shares;
    for (const char *name : {"films", "games", "music"})
    {
        hui::orion::Share share;
        share.server = "nas";
        share.share = name;
        hui::orion::add_share(shares, share);
    }
    ASSERT_TRUE(hui::orion::save_shares(dir_, shares));
    auto design = show();
    const auto remove = [&](std::size_t share)
    {
        send(*design, press(Action::confirm)); // the page of the drive in focus
        EXPECT_TRUE(says(*design, "Install from this drive…")) << screen(*design);
        down_to_setting(*design, "Its games leave the library");
        ask(*design, "Remove " + hui::orion::share_address(shares[share]) + "?",
            "Its games leave the library; the ones already copied to the console stay.");
        agree(*design);
        EXPECT_TRUE(says(*design, "Network drive removed")) << screen(*design);
        EXPECT_FALSE(says(*design, "Install from this drive…")) << screen(*design);
        send(*design, idle(), 1.0f);
    };
    to_setting(*design, "Folders named for their systems");
    send(*design, nav(Direction::down)); // the first drive's row is the next one
    send(*design, nav(Direction::down));
    // The cursor stays where it was in the list, at the end one up.
    remove(1);
    ASSERT_EQ(hui::orion::load_shares(dir_).size(), 2u);
    remove(2);
    remove(0);
    EXPECT_TRUE(hui::orion::load_shares(dir_).empty());
    EXPECT_EQ(row_in_focus(*design, "A Windows share or a NAS (SMB)"), "Add a network drive")
        << screen(*design);
}

// ORION cannot read the look they edited by hand: it says so at the start, and
// what they wrote is not lost with the next change of the look.
TEST_F(LibraryQuestions, ALookThatCannotBeReadIsKept)
{
    const std::string slip = "{\"base\": \"paper\",, }";
    ASSERT_TRUE(hui::save::write_atomic(dir_ + "/theme.json", slip).empty());
    auto design = show();
    send(*design, idle(), 1.0f);
    EXPECT_TRUE(shows(*design, "ORION could not read theme.json and starts without it"))
        << screen(*design);
    next_setting(*design, "What moves behind the glass");
    EXPECT_NE(file("theme.json"), slip);
    EXPECT_EQ(file("theme.json.unread"), slip);
}

// The look a player made and the picture they chose go with a yes. Where
// there is neither, nothing is lost and nothing asked.
TEST_F(LibraryQuestions, TheOrionLookComesBackOnceThePlayerAgrees)
{
    constexpr const char *kTitle = "Restore the ORION look?";
    auto design = show();
    press_setting(*design, kRestore);
    EXPECT_FALSE(asks(*design, kTitle)) << screen(*design);
    EXPECT_TRUE(played(Cue::saved));
    const std::string orion = file("theme.json");
    EXPECT_FALSE(orion.empty());

    next_setting(*design, "What moves behind the glass");
    EXPECT_NE(file("theme.json"), orion);
    to_setting(*design, kRestore);
    ask(*design, kTitle, "The look you have now goes. “Save as new theme” keeps it for later.");
    agree(*design);
    EXPECT_TRUE(played(Cue::saved));
    EXPECT_EQ(file("theme.json"), orion);
    send(*design, press(Action::confirm));
    EXPECT_FALSE(asks(*design, kTitle)) << screen(*design);

    // With a picture of the player's, first over ORION's look, then over theirs.
    put_background();
    design = show();
    send(*design, idle());
    EXPECT_FALSE(context_.wallpaper_path.empty());
    to_setting(*design, kRestore);
    ask(*design, kTitle, "Your background picture goes.");
    agree(*design);
    EXPECT_TRUE(says(*design, "The sky is back")) << screen(*design);
    EXPECT_TRUE(context_.wallpaper_path.empty());
    EXPECT_FALSE(std::filesystem::exists(dir_ + "/background.png"));

    put_background();
    design = show();
    next_setting(*design, "What moves behind the glass");
    to_setting(*design, kRestore);
    ask(*design, kTitle,
        "The look you have now goes, and your background picture. “Save as new theme” keeps "
        "the look for later.");
    agree(*design);
    EXPECT_EQ(file("theme.json"), orion);
    EXPECT_FALSE(std::filesystem::exists(dir_ + "/background.png"));
}

// Use the sky goes with the picture, and the rows under it move up: the next
// press must not be Restore's.
TEST_F(LibraryQuestions, OnePressMoreOnUseTheSkyOffersAPicture)
{
    put_background();
    auto design = show();
    next_setting(*design, "What moves behind the glass");
    const std::string look = file("theme.json");
    press_setting(*design, kUseTheSky);
    EXPECT_TRUE(says(*design, "The sky is back")) << screen(*design);
    EXPECT_FALSE(std::filesystem::exists(dir_ + "/background.png"));
    EXPECT_EQ(row_in_focus(*design, "A PNG, JPEG or WebP of your own"), "Background picture");
    send(*design, press(Action::confirm));
    EXPECT_FALSE(in_settings(*design)) << screen(*design); // the picture browser
    EXPECT_NE(menu_text(*design).find("Your pictures"), std::string::npos) << menu_text(*design);
    EXPECT_EQ(file("theme.json"), look);
}

// The row under it comes and goes with the switch, which keeps the cursor.
TEST_F(LibraryQuestions, OnePressMoreOnCaseBacksIsThatSwitchAgain)
{
    auto design = show();
    press_setting(*design, "3D cases get their real back and spine");
    EXPECT_FALSE(saved().case_backs);
    send(*design, press(Action::confirm));
    EXPECT_TRUE(saved().case_backs);
    EXPECT_TRUE(saved().auto_art); // the first row of the page
}

TEST_F(LibraryQuestions, OnePressMoreOnBackToOrionsLeavesTheColoursAlone)
{
    auto design = show();
    press_setting(*design, "ORION's label: its text and colours");
    down_to_setting(*design, "What the label says; empty gives it ORION's back");
    send(*design, press(Action::confirm));
    type(*design, "mine");
    done(*design);
    ASSERT_EQ(saved().labels.size(), 1u);
    down_to_setting(*design, "Its own text and colours again");
    send(*design, press(Action::confirm));
    EXPECT_TRUE(saved().labels.empty()) << screen(*design);
    send(*design, press(Action::confirm));
    EXPECT_TRUE(played(Cue::modal_open)) << screen(*design); // the keyboard, for its text
    send(*design, press(Action::back));
    EXPECT_TRUE(saved().labels.empty());
}

// A player who looks through the themes gets the look they made back when
// they come back to its theme. That is for as long as Settings is open: with
// it opened anew a theme starts with its own look.
TEST_F(LibraryQuestions, AStepThroughTheThemesCostsNoLook)
{
    auto design = show();
    press_setting(*design, "The sky drifts slowly; off holds it still");
    const std::string still = file("theme.json");
    next_setting(*design, kTheme);
    const std::string second = file("theme.json");
    EXPECT_NE(second, still);
    // The second gets a look of the player's too.
    press_setting(*design, "The sky drifts slowly; off holds it still");
    const std::string second_still = file("theme.json");
    EXPECT_NE(second_still, second);
    to_setting(*design, kTheme);
    send(*design, nav(Direction::left));
    EXPECT_EQ(file("theme.json"), still);
    send(*design, nav(Direction::right));
    EXPECT_EQ(file("theme.json"), second_still);

    send(*design, press(Action::back));
    send(*design, press(Action::back));
    EXPECT_FALSE(in_settings(*design)) << screen(*design);
    to_setting(*design, kTheme);
    send(*design, nav(Direction::left));
    EXPECT_NE(file("theme.json"), still);
    send(*design, nav(Direction::right));
    EXPECT_EQ(file("theme.json"), second_still);
}

// A shared theme that is kept takes the look's place, too.
TEST_F(LibraryQuestions, ASharedThemeCostsNoLook)
{
    ::setenv("HUI_THEME_FEED", HUI_SOURCE_DIR "/themes/", 1);
    auto design = show();
    ::unsetenv("HUI_THEME_FEED");
    press_setting(*design, "The sky drifts slowly; off holds it still");
    const std::string still = file("theme.json");
    press_setting(*design, "Themes players made and shared");
    ASSERT_TRUE(wait_for(*design, "ARCADE GRID")) << screen(*design);
    send(*design, press(Action::confirm));
    ASSERT_TRUE(wait_for(*design, "Now wearing")) << screen(*design);
    EXPECT_NE(file("theme.json"), still);
    send(*design, press(Action::back));
    to_setting(*design, kTheme);
    for (int i = 0; i < 60 && file("theme.json") != still; ++i)
        send(*design, nav(Direction::left), 0.0f);
    EXPECT_EQ(file("theme.json"), still);
}

} // namespace
