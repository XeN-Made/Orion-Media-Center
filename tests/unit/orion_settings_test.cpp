// ORION Media Center - Tests: ORION's Settings panel, through the controller.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "component_fixture.hpp"
#include "orion/look.hpp"
#include "orion/settings_panel.hpp"
#include "there_and_back.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <random>
#include <string>
#include <vector>

namespace
{

using hui::Action;
using hui::Direction;
using hui::orion::SettingsPanel;

class OrionSettings : public hui::testing::ComponentFixture
{
  protected:
    SettingsPanel::Change send_to(SettingsPanel &panel, const hui::InputFrame &input)
    {
        feedback_.clear();
        const SettingsPanel::Change change = panel.handle(input, feedback_, &look_, &prefs_);
        for (int i = 0; i < 4; ++i)
            panel.update(kFrame);
        return change;
    }

    hui::orion::Look look_;
    hui::orion::LibraryPrefs prefs_;
};

// Add a game folder opens a browser: the places, then folders, Circle up one
// level, and Use this folder hands the folder back with the emulator it is for.
TEST_F(OrionSettings, TheFolderBrowserPicksAGameFolder)
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "hui-orion-browser";
    fs::remove_all(root);
    fs::create_directories(root / "Álpha"); // by name: accents and capitals aside
    fs::create_directories(root / "Beta");
    fs::create_directories(root / ".hidden");
    fs::create_directories(root / "$RECYCLE.BIN"); // a Windows PC's

    hui::library::Emulator emulator;
    hui::library::EmulatorApp porpoise;
    porpoise.key = "porpoise";
    porpoise.name = "Porpoise";
    porpoise.title_id = "PPSA90130";
    emulator.apps.push_back(porpoise);

    SettingsPanel panel;
    panel.set_emulator(emulator);
    panel.set_browse_places({{"Nowhere", (root / "missing").string()}, {"Test", root.string()}});
    panel.open(look_, prefs_, feedback_);
    // Library, Tabs, Labels, Emulators; into its rows: Scan, then Porpoise.
    send_to(panel, press(Action::page_next));
    send_to(panel, press(Action::page_next));
    send_to(panel, press(Action::page_next));
    ASSERT_EQ(panel.section(), SettingsPanel::Section::emulators);
    send_to(panel, nav(Direction::right));
    send_to(panel, nav(Direction::down));
    send_to(panel, press(Action::confirm));
    EXPECT_EQ(panel.emulator_page(), "porpoise");
    // Its page: App, Games, Add a game folder.
    send_to(panel, nav(Direction::down));
    send_to(panel, nav(Direction::down));
    EXPECT_EQ(send_to(panel, press(Action::confirm)), SettingsPanel::Change::none);
    // The places that exist (Test), then Type a path: open Test.
    send_to(panel, press(Action::confirm));
    // Use this folder, Up one folder, Álpha, Beta (not .hidden, not the PC's
    // bin), Type a path.
    send_to(panel, nav(Direction::down));
    send_to(panel, nav(Direction::down));
    send_to(panel, press(Action::confirm)); // into Álpha
    send_to(panel, press(Action::back));    // up again, on Álpha
    send_to(panel, press(Action::confirm)); // into Álpha once more
    EXPECT_EQ(send_to(panel, press(Action::confirm)), SettingsPanel::Change::add_folder);
    EXPECT_EQ(panel.browse_result(), (root / "Álpha").string());
    EXPECT_EQ(panel.emulator_page(), "porpoise");
    auto c = canvas();
    panel.draw(c);
    expect_drawn("the emulator page after the browser");
    fs::remove_all(root);
}

// The Box art page says where box art is: on its drive, whichever port that is
// in by now.
TEST_F(OrionSettings, TheBoxArtPageNamesTheFolderOnItsDrive)
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "orion-box-art-page";
    const fs::path art = fs::path("ORION") / "art";
    fs::remove_all(root);
    fs::create_directories(root / "mnt" / "usb3" / art);

    hui::library::Emulator emulator; // the page is there with a system
    emulator.systems.emplace_back().name = "Nintendo - Game Boy Advance";
    SettingsPanel panel;
    panel.set_emulator(emulator);
    panel.set_state_dir("/state", root.string());
    panel.open(look_, prefs_, feedback_);
    for (int i = 0; i < 12 && panel.section() != SettingsPanel::Section::art; ++i)
        send_to(panel, press(Action::page_next));
    ASSERT_EQ(panel.section(), SettingsPanel::Section::art);
    // The page has a path, which is this one: whole, or cut to its room.
    const auto names = [&](const std::string &path)
    {
        auto c = canvas();
        list_.keep_text(true);
        panel.draw(c);
        for (std::string text : list_.kept_text())
        {
            if (text.ends_with("..."))
                text.resize(text.size() - 3);
            if (text.starts_with("/") && path.starts_with(text))
                return true;
        }
        return false;
    };
    EXPECT_TRUE(names("/state/art"));
    prefs_.art_dir = (root / "mnt" / "usb0" / art).string();
    panel.refresh(look_, prefs_);
    EXPECT_FALSE(names("/state/art"));
    EXPECT_TRUE(names((root / "mnt" / "usb3" / art).string()));
    fs::remove_all(root);
}

// News from the network lands while a player is in Settings: the page is made
// anew with a row more above the one in focus, which stays the one in focus.
TEST_F(OrionSettings, AnUpdateFoundLeavesTheCursorOnItsRow)
{
    SettingsPanel panel;
    panel.open(look_, prefs_, feedback_);
    for (int i = 0; i < 14 && panel.section() != SettingsPanel::Section::about; ++i)
        send_to(panel, press(Action::page_next));
    ASSERT_EQ(panel.section(), SettingsPanel::Section::about);
    send_to(panel, nav(Direction::right));
    // What's new, Check now, Check for updates.
    send_to(panel, nav(Direction::down));
    send_to(panel, nav(Direction::down));
    const bool checks = prefs_.check_updates;
    send_to(panel, press(Action::confirm));
    ASSERT_NE(prefs_.check_updates, checks);

    panel.set_update_ready("99.000.000"); // Install ORION 99.000.000, above Check now
    panel.refresh(look_, prefs_);
    send_to(panel, press(Action::confirm));
    EXPECT_EQ(prefs_.check_updates, checks) << "Cross still answers for the same row";
    send_to(panel, nav(Direction::up));
    send_to(panel, nav(Direction::up));
    EXPECT_EQ(send_to(panel, press(Action::confirm)), SettingsPanel::Change::install_update);
}

// The rows that change the look preview: Appearance's, and a tab's own page,
// which also says which tab the library should show. Choosing the section
// is not previewing; leaving its rows ends it.
TEST_F(OrionSettings, PreviewsTheLookBesideTheLibrary)
{
    SettingsPanel panel;
    panel.set_tabs({{"all", "All"}, {"games", "Games"}});
    panel.open(look_, prefs_, feedback_);
    EXPECT_FALSE(panel.previewing());
    for (int i = 0; i < 12 && panel.section() != SettingsPanel::Section::appearance; ++i)
        send_to(panel, press(Action::page_next));
    ASSERT_EQ(panel.section(), SettingsPanel::Section::appearance);
    EXPECT_FALSE(panel.previewing()); // still on the sections
    send_to(panel, press(Action::confirm));
    EXPECT_TRUE(panel.previewing());
    EXPECT_EQ(panel.preview_tab(), "");
    for (int i = 0; i < 40; ++i)
        panel.update(kFrame);
    auto c = canvas();
    panel.draw(c);
    expect_drawn("Appearance as a panel beside the library");
    send_to(panel, press(Action::back));
    EXPECT_FALSE(panel.previewing());

    panel.open_tab("games", look_, prefs_, feedback_);
    EXPECT_TRUE(panel.previewing());
    EXPECT_EQ(panel.preview_tab(), "games");
    panel.close(feedback_);
    EXPECT_FALSE(panel.previewing());
    EXPECT_EQ(panel.preview_tab(), "");
}

// Appearance's first row is the theme of the tab behind Settings alone: it
// goes in the prefs for that tab, and the look every tab wears is untouched.
TEST_F(OrionSettings, AppearanceSetsTheThemeOfTheTabBehindIt)
{
    hui::orion::ThemeLibrary themes;
    themes.load(std::string(HUI_SOURCE_DIR) + "/assets/themes", "");
    ASSERT_GT(themes.size(), 2u);
    look_ = hui::orion::default_look(themes);
    const std::string base = look_.base;

    SettingsPanel panel;
    panel.set_themes(themes);
    panel.set_tabs({{"all", "All"}, {"games", "Games"}});
    panel.set_current_tab("games");
    panel.open(look_, prefs_, feedback_);
    for (int i = 0; i < 12 && panel.section() != SettingsPanel::Section::appearance; ++i)
        send_to(panel, press(Action::page_next));
    ASSERT_EQ(panel.section(), SettingsPanel::Section::appearance);
    send_to(panel, press(Action::confirm)); // into the rows: Theme for Games
    EXPECT_EQ(send_to(panel, nav(Direction::right)), SettingsPanel::Change::prefs);
    EXPECT_FALSE(prefs_.tab_theme("games").empty());
    EXPECT_TRUE(prefs_.tab_theme("all").empty());
    EXPECT_EQ(look_.base, base);
    // Back to the theme every tab wears.
    EXPECT_EQ(send_to(panel, nav(Direction::left)), SettingsPanel::Change::prefs);
    EXPECT_TRUE(prefs_.tab_theme("games").empty());
}

// Labels: New label asks for a name; a label's page changes its colour (the
// first choice of a built-in one is ORION's own) and asks for its text.
TEST_F(OrionSettings, ALabelsPageChangesItsColours)
{
    SettingsPanel panel;
    hui::orion::LabelEntry gba;
    gba.id = "gba";
    gba.name = "GBA";
    gba.text = "GBA";
    gba.fill = 0xcdb6ff;
    gba.ink = 0x08101c;
    panel.set_labels({gba});
    panel.open(look_, prefs_, feedback_);
    send_to(panel, press(Action::page_next));
    send_to(panel, press(Action::page_next));
    ASSERT_EQ(panel.section(), SettingsPanel::Section::labels);
    send_to(panel, nav(Direction::right)); // New label
    EXPECT_EQ(send_to(panel, press(Action::confirm)), SettingsPanel::Change::new_label);
    send_to(panel, nav(Direction::down)); // GBA
    send_to(panel, press(Action::confirm));
    EXPECT_EQ(panel.label_id(), "gba");
    // The page opens on Text (the preview above it is not a row to stop on),
    // then Label colour: one step right, from ORION's to the first colour.
    EXPECT_EQ(send_to(panel, press(Action::confirm)), SettingsPanel::Change::rename_label);
    send_to(panel, nav(Direction::down));
    EXPECT_EQ(send_to(panel, nav(Direction::right)), SettingsPanel::Change::prefs);
    ASSERT_NE(prefs_.label("gba"), nullptr);
    EXPECT_EQ(prefs_.label("gba")->fill, hui::orion::label_colours()[0].first);
    EXPECT_EQ(send_to(panel, nav(Direction::left)), SettingsPanel::Change::prefs);
    EXPECT_EQ(prefs_.label("gba"), nullptr); // ORION's again
    send_to(panel, press(Action::back));
    EXPECT_TRUE(panel.label_id().empty());
}

// Backing out of the picture browser that Background picture opened lands
// on that row again, ready to choose once more.
TEST_F(OrionSettings, ReopensOnTheBackgroundPictureRow)
{
    SettingsPanel panel;
    panel.open_at(SettingsPanel::Section::appearance, look_, prefs_, feedback_,
                  SettingsPanel::Change::choose_background);
    EXPECT_TRUE(panel.is_open());
    EXPECT_EQ(panel.section(), SettingsPanel::Section::appearance);
    EXPECT_EQ(send_to(panel, press(Action::confirm)), SettingsPanel::Change::choose_background);
}

// Box art is a page for emulators' games: without one it is not there, and
// not opened.
TEST_F(OrionSettings, APageItDoesNotHaveDoesNotOpen)
{
    SettingsPanel panel;
    EXPECT_FALSE(panel.open_at(SettingsPanel::Section::art, look_, prefs_, feedback_));
    EXPECT_FALSE(panel.is_open());
    hui::library::Emulator emulator;
    emulator.systems.emplace_back();
    panel.set_emulator(emulator);
    EXPECT_TRUE(panel.open_at(SettingsPanel::Section::art, look_, prefs_, feedback_));
    EXPECT_TRUE(panel.is_open());
    EXPECT_EQ(panel.section(), SettingsPanel::Section::art);
}

// Appearance, near its end: Background picture asks the screen for a
// picture; with one set, Use the sky takes it away and an effect can fall
// over it.
TEST_F(OrionSettings, ABackgroundPictureIsChosenAndTakenAway)
{
    for (const bool own : {false, true})
    {
        SettingsPanel panel;
        panel.set_background(own);
        panel.open(look_, prefs_, feedback_);
        for (int i = 0; i < 16 && panel.section() != SettingsPanel::Section::appearance; ++i)
            send_to(panel, press(Action::page_next));
        ASSERT_EQ(panel.section(), SettingsPanel::Section::appearance);
        send_to(panel, nav(Direction::right));
        // To Restore the ORION look, the last row, then back up past Save as
        // new theme.
        for (int i = 0; i < 60; ++i)
            send_to(panel, nav(Direction::down));
        send_to(panel, nav(Direction::up));
        send_to(panel, nav(Direction::up));
        if (own)
        {
            // Effect over your picture, just above Use the sky: right picks
            // the next one.
            send_to(panel, nav(Direction::up));
            EXPECT_EQ(prefs_.picture_effect, "none");
            EXPECT_EQ(send_to(panel, nav(Direction::right)), SettingsPanel::Change::prefs);
            EXPECT_EQ(prefs_.picture_effect, "snow");
            send_to(panel, nav(Direction::down));
            EXPECT_EQ(send_to(panel, press(Action::confirm)),
                      SettingsPanel::Change::clear_background);
            // Both rows go with the picture; the cursor is on the one above.
            panel.set_background(false);
            panel.refresh(look_, prefs_);
        }
        EXPECT_EQ(send_to(panel, press(Action::confirm)), SettingsPanel::Change::choose_background);
    }
}

// Network drives: while a game goes in, Stop installing comes first, and
// asks; a drive's page offers Install a PS5 game, just above Remove.
TEST_F(OrionSettings, ANetworkDriveInstallsAGameAndStopsIt)
{
    SettingsPanel panel;
    hui::orion::Share share;
    share.id = "s1";
    share.server = "nas";
    share.share = "games";
    panel.set_shares({share}, "");
    panel.set_installing("Moon Garden");
    panel.open(look_, prefs_, feedback_);
    for (int i = 0; i < 16 && panel.section() != SettingsPanel::Section::network; ++i)
        send_to(panel, press(Action::page_next));
    ASSERT_EQ(panel.section(), SettingsPanel::Section::network);
    send_to(panel, nav(Direction::right));
    EXPECT_EQ(send_to(panel, press(Action::confirm)), SettingsPanel::Change::ask);
    EXPECT_EQ(panel.question().title, "Stop installing Moon Garden?");
    EXPECT_EQ(panel.question().title_name, "Moon Garden");
    EXPECT_EQ(panel.question().body, "What was copied so far is deleted.");
    EXPECT_EQ(panel.question().default_button, 0);
    ASSERT_EQ(panel.question().buttons.size(), 2u);
    EXPECT_EQ(panel.question().buttons[0].label, "Keep installing");
    EXPECT_FALSE(panel.question().buttons[0].destructive);
    EXPECT_EQ(panel.question().buttons[1].label, "Stop installing");
    EXPECT_TRUE(panel.question().buttons[1].destructive);
    EXPECT_EQ(panel.agree(&look_, &prefs_), SettingsPanel::Change::stop_install);
    // It is agreed to once.
    EXPECT_EQ(panel.agree(&look_, &prefs_), SettingsPanel::Change::none);
    // Stop installing, Add, Find, Look for games again, then the drive.
    for (int i = 0; i < 4; ++i)
        send_to(panel, nav(Direction::down));
    send_to(panel, press(Action::confirm)); // the drive's page
    EXPECT_EQ(panel.share_id(), "s1");
    for (int i = 0; i < 10; ++i)
        send_to(panel, nav(Direction::down));
    send_to(panel, nav(Direction::up));
    EXPECT_EQ(send_to(panel, press(Action::confirm)), SettingsPanel::Change::install_game);
}

// The game went in while the player was still being asked, and the next one
// began: a yes to the question about the first does not stop the second.
TEST_F(OrionSettings, AYesIsForWhatWasAskedAbout)
{
    for (const char *now : {"", "Quiet Bay", "Moon Garden"})
    {
        SettingsPanel panel;
        panel.set_installing("Moon Garden");
        panel.open(look_, prefs_, feedback_);
        for (int i = 0; i < 16 && panel.section() != SettingsPanel::Section::network; ++i)
            send_to(panel, press(Action::page_next));
        send_to(panel, nav(Direction::right));
        EXPECT_EQ(send_to(panel, press(Action::confirm)), SettingsPanel::Change::ask);
        panel.set_installing(now);
        panel.refresh(look_, prefs_);
        EXPECT_EQ(panel.agree(&look_, &prefs_), now == std::string("Moon Garden")
                                                    ? SettingsPanel::Change::stop_install
                                                    : SettingsPanel::Change::none);
    }
}

// Buttons pressed at random all over Settings, and no question answered: the
// player's tabs, labels, folders and drives are all still there, an install
// goes on, and ORION's look does not take the place of theirs.
TEST_F(OrionSettings, NoPressAloneTakesAnythingAway)
{
    hui::orion::ThemeLibrary themes;
    themes.load(std::string(HUI_SOURCE_DIR) + "/assets/themes", "");
    hui::library::Emulator emulator;
    emulator.systems.emplace_back().name = "Nintendo - Game Boy Advance";
    hui::library::EmulatorApp retroarch;
    retroarch.key = "retroarch";
    retroarch.name = "RetroArch";
    emulator.apps.push_back(retroarch);
    hui::orion::Share share;
    share.id = "s1";
    share.server = "nas";
    share.share = "games";
    std::mt19937 random(20261227);
    int asked = 0;
    for (int run = 0; run < 40; ++run)
    {
        look_ = hui::orion::default_look(themes);
        look_.motion = false;
        prefs_ = {};
        std::vector<hui::orion::TabEntry> tabs = {{"all", "All"}};
        for (const char *name : {"Couch", "Party"})
        {
            const std::string id = prefs_.add_tab(name).id;
            tabs.push_back({"tab:" + id, name});
            prefs_.place(id == "t1" ? "PPSA90103" : "PPSA90104", id);
        }
        std::vector<hui::orion::LabelEntry> labels;
        labels.push_back({"game", "Games", "GAME", 0xffffff, 0x000000});
        prefs_.add_label("GOLD", 0xffffff, 0x000000);
        prefs_.set_title_label("PPSA90103", prefs_.labels[0].id);
        prefs_.rom_folders.push_back({"/mnt/usb0/roms", "", ""});

        SettingsPanel panel;
        panel.set_themes(themes);
        panel.set_emulator(emulator);
        panel.set_tabs(tabs);
        panel.set_labels(labels);
        panel.set_shares({share}, "");
        panel.set_installing("Moon Garden");
        panel.set_background(true);
        panel.open(look_, prefs_, feedback_);
        for (int i = random() % 11; i > 0; --i)
            send_to(panel, press(Action::page_next));
        send_to(panel, nav(Direction::right));
        for (int i = 0; i < 400; ++i)
        {
            const unsigned what = random() % 16;
            const hui::InputFrame input = what < 6    ? press(Action::confirm)
                                          : what < 11 ? nav(Direction::down)
                                          : what < 13 ? nav(Direction::up)
                                          : what < 14 ? nav(Direction::right)
                                          : what < 15 ? press(Action::back)
                                                      : press(Action::page_next);
            const SettingsPanel::Change change = panel.handle(input, feedback_, &look_, &prefs_);
            asked += change == SettingsPanel::Change::ask ? 1 : 0;
            EXPECT_NE(change, SettingsPanel::Change::stop_install);
            EXPECT_NE(change, SettingsPanel::Change::remove_share);
            EXPECT_NE(change, SettingsPanel::Change::restore_look);
            if (!panel.is_open())
                panel.open(look_, prefs_, feedback_);
        }
        EXPECT_EQ(prefs_.tabs.size(), 2u);
        EXPECT_EQ(prefs_.placements.size(), 2u);
        EXPECT_EQ(prefs_.title_labels.size(), 1u);
        ASSERT_EQ(prefs_.rom_folders.size(), 1u);
        EXPECT_EQ(prefs_.rom_folders[0].path, "/mnt/usb0/roms");
        EXPECT_TRUE(std::any_of(prefs_.labels.begin(), prefs_.labels.end(),
                                [](const hui::orion::Label &label) { return label.custom; }));
        if (HasFailure())
            break;
    }
    EXPECT_GT(asked, 40);
}

// Whoever only looks round loses nothing: the choices of any row of any page,
// stepped through and back, are as they were. A colour that no swatch has was
// lost with the first step, and a folder typed for box art too.
TEST_F(OrionSettings, SteppingThroughTheChoicesAndBackCostsNothing)
{
    hui::orion::ThemeLibrary themes;
    themes.load(std::string(HUI_SOURCE_DIR) + "/assets/themes", "");
    hui::library::Emulator emulator;
    for (const char *key : {"retroarch", "porpoise"})
    {
        hui::library::EmulatorApp &app = emulator.apps.emplace_back();
        app.key = app.name = key;
    }
    for (const char *name : {"Nintendo - Game Boy Advance", "Sony - PlayStation"})
    {
        hui::library::System &system = emulator.systems.emplace_back();
        system.name = system.short_name = name;
        system.games = 2;
        system.cores = {"first_libretro.so", "second_libretro.so"};
    }
    hui::orion::Share share;
    share.id = "s1";
    share.server = "nas";
    share.share = "games";
    hui::Settings volumes;

    SettingsPanel panel;
    const auto fill = [&](bool colours)
    {
        look_ = hui::orion::look_of(*themes.find(colours ? "paper" : "orion"));
        if (colours)
        {
            look_.sky_top = look_.nebula = hui::gfx::Color::rgb(0x123456);
            look_.sky_bottom = look_.nebula_far = hui::gfx::Color::rgb(0x234567);
            look_.glass = hui::gfx::Color::rgb(0x345678, 0.4f);
            look_.highlight = hui::gfx::Color::rgb(0x456789);
            look_.accent = hui::gfx::Color::rgb(0x56789a);
        }
        // On the marks of their sliders.
        look_.clouds = 1.0f;
        look_.corners = 20.0f;
        look_.glass.a = 0.4f;
        prefs_ = {};
        std::vector<hui::orion::TabEntry> tabs = {
            {"all", "All"}, {"games", "Games"}, {"sys:Nintendo - Game Boy Advance", "GBA"}};
        for (const char *name : {"Couch", "Party"})
            tabs.push_back({"tab:" + prefs_.add_tab(name).id, name});
        prefs_.add_label("GOLD", 0x123456, 0x654321);
        prefs_.set_label({"game", "", 0x123456, 0x654321, false});
        prefs_.rom_folders.push_back({"/mnt/usb0/roms", "", ""});
        prefs_.rom_folders.push_back({"/mnt/usb0/discs", "", "porpoise"});
        prefs_.art_dir = "/mnt/usb1/covers";
        panel.set_themes(themes);
        panel.set_languages({{"", "Automatic"}, {"en", "English"}, {"de", "Deutsch"}});
        panel.set_emulator(emulator);
        panel.set_tabs(std::move(tabs));
        panel.set_current_tab("games");
        panel.set_labels({{"game", "Games", "GAME", 0xffffff, 0x000000},
                          {"gba", "GBA", "GBA", 0xffffff, 0x000000}});
        panel.set_shares({share}, "");
        panel.set_background(true);
        panel.set_app_settings(volumes);
    };
    const auto state = [&]()
    {
        // The core that comes first, chosen or not: the games start with it.
        hui::orion::LibraryPrefs kept = prefs_;
        for (const hui::library::System &system : emulator.systems)
        {
            if (kept.system_core(system.name) == system.cores.front())
                kept.set_system_core(system.name, "");
        }
        std::string text = hui::orion::prefs_text(kept) + hui::orion::look_text(look_);
        for (const int level :
             {volumes.music_volume, volumes.sfx_volume, volumes.ui_volume, volumes.title_volume})
            text += std::to_string(level) + "\n";
        return text;
    };
    const auto step = [&](int way, bool held)
    {
        hui::InputFrame input = nav(way < 0 ? Direction::left : Direction::right);
        input.nav_repeat = held;
        const SettingsPanel::Change change = send_to(panel, input);
        // The keyboard starts with the folder they had, and they take it.
        if (change == SettingsPanel::Change::type_art_folder)
            prefs_.art_dir = panel.own_art_folder();
        if (change != SettingsPanel::Change::none)
            panel.refresh(look_, prefs_);
    };
    // Down from the row in focus to the last one of the page.
    int steps = 0;
    const auto walk = [&](const std::string &where)
    {
        for (int row = 0; row < 80; ++row)
        {
            steps +=
                hui::testing::there_and_back(step, state, where + ", row " + std::to_string(row));
            send_to(panel, nav(Direction::down));
            if (!asked(hui::audio::Cue::focus) || HasFailure())
                break;
        }
    };
    // Into the rows of a section, down so many, and Cross.
    const auto open = [&](int section, const std::vector<int> &rows)
    {
        panel.open(look_, prefs_, feedback_);
        for (int i = 0; i < section; ++i)
            send_to(panel, press(Action::page_next));
        send_to(panel, nav(Direction::right));
        for (const int row : rows)
        {
            for (int i = 0; i < row; ++i)
                send_to(panel, nav(Direction::down));
            send_to(panel, press(Action::confirm));
        }
    };
    using Section = SettingsPanel::Section;
    for (const bool colours : {true, false})
    {
        for (int section = 0; section < 11 && !HasFailure(); ++section)
        {
            const std::string where = "section " + std::to_string(section);
            fill(colours);
            open(section, {});
            const Section at = panel.section();
            if (!colours && at != Section::appearance)
                continue;
            walk(where);
            // The pages its rows open; an emulator's has some of its own.
            if (at != Section::tabs && at != Section::labels && at != Section::emulators)
                continue;
            for (int row = 0; row < 10 && !HasFailure(); ++row)
            {
                fill(colours);
                open(section, {row});
                walk(where + ", page " + std::to_string(row));
                for (int inner = 0; at == Section::emulators && inner < 3 && !HasFailure(); ++inner)
                {
                    fill(colours);
                    open(section, {row, inner});
                    walk(where + ", page " + std::to_string(row) + ", " + std::to_string(inner));
                }
            }
        }
    }
    EXPECT_GT(steps, 600);
}

// A colour no swatch has is there again with Custom. A theme's own: whenever
// it is worn, though Settings was left with another colour. One of the
// player's: until they leave Settings, by way of another theme too.
TEST_F(OrionSettings, CustomBringsAColourBack)
{
    hui::orion::ThemeLibrary themes;
    themes.load(std::string(HUI_SOURCE_DIR) + "/assets/themes", "");
    SettingsPanel panel;
    panel.set_themes(themes);
    const auto open = [&](int down)
    {
        panel.open_at(SettingsPanel::Section::appearance, look_, prefs_, feedback_);
        for (int i = 0; i < down; ++i)
            send_to(panel, nav(Direction::down));
    };
    // Sky, Nebula, Glass tint, Highlight and Accent are so far down.
    int swatches = 0;
    for (std::size_t i = 0; i < themes.size(); ++i)
    {
        const hui::orion::Look own = hui::orion::look_of(themes.at(i));
        for (const int down : {3, 4, 8, 10, 11})
        {
            look_ = own;
            open(down);
            EXPECT_EQ(send_to(panel, nav(Direction::right)), SettingsPanel::Change::look);
            swatches += hui::orion::same_look(look_, own) ? 0 : 1;
            open(down);
            send_to(panel, nav(Direction::left));
            EXPECT_TRUE(hui::orion::same_look(look_, own)) << own.base << ", " << down << " down";
        }
    }
    EXPECT_EQ(swatches, static_cast<int>(themes.size()) * 5);

    look_ = hui::orion::look_of(*themes.find("paper"));
    look_.accent = hui::gfx::Color::rgb(0x123456);
    const hui::orion::Look made = look_;
    constexpr int kAccent = 11;
    open(kAccent);
    send_to(panel, nav(Direction::right));
    EXPECT_FALSE(hui::orion::same_look(look_, made));
    for (int i = 0; i < kAccent; ++i)
        send_to(panel, nav(Direction::up));
    send_to(panel, nav(Direction::right)); // Theme for every tab
    EXPECT_NE(look_.base, made.base);
    send_to(panel, nav(Direction::left));
    for (int i = 0; i < kAccent; ++i)
        send_to(panel, nav(Direction::down));
    send_to(panel, nav(Direction::left));
    EXPECT_TRUE(hui::orion::same_look(look_, made));
    send_to(panel, nav(Direction::right));
    open(kAccent);
    send_to(panel, nav(Direction::left));
    EXPECT_FALSE(hui::orion::same_look(look_, made));
}

// Under the drives, this console's own: the switch, its user name and its
// password, each one a change for the screen.
TEST_F(OrionSettings, SharesThisConsolesDrives)
{
    SettingsPanel panel;
    hui::orion::ConsoleShare share;
    share.user = "ps5";
    panel.set_console_share(share, "", "192.168.1.30");
    panel.open(look_, prefs_, feedback_);
    for (int i = 0; i < 16 && panel.section() != SettingsPanel::Section::network; ++i)
        send_to(panel, press(Action::page_next));
    ASSERT_EQ(panel.section(), SettingsPanel::Section::network);
    send_to(panel, nav(Direction::right));
    for (int i = 0; i < 10; ++i)
        send_to(panel, nav(Direction::down));
    // From the bottom: Password, User name, then the switch.
    EXPECT_EQ(send_to(panel, press(Action::confirm)), SettingsPanel::Change::type_console_password);
    send_to(panel, nav(Direction::up));
    EXPECT_EQ(send_to(panel, press(Action::confirm)), SettingsPanel::Change::type_console_user);
    send_to(panel, nav(Direction::up));
    EXPECT_EQ(send_to(panel, press(Action::confirm)), SettingsPanel::Change::console_share);
    EXPECT_TRUE(panel.console_share().on);
}

} // namespace
