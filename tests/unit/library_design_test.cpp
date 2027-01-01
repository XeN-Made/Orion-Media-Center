// ORION Media Center - Behaviour tests for the Library design.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "concept_fixture.hpp"
#include "concepts/concepts.hpp"
#include "core/save_file.hpp"
#include "library/favourites.hpp"
#include "library/emulators.hpp"
#include "core/i18n.hpp"
#include "orion/prefs.hpp"
#include "orion/removal.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace
{

using hui::Direction;
using hui::audio::Cue;

class LibraryDesign : public hui::testing::ConceptFixture
{
  protected:
    // A language a test chose was its design's: none is left behind.
    void TearDown() override
    {
        hui::i18n::use(nullptr);
    }

    // The invented library of tests/fixtures/library: seven titles, one row.
    std::unique_ptr<hui::app::Concept> with_fixture()
    {
        scan_fixture();
        return hui::concepts::make_library(context_);
    }
    void scan_fixture()
    {
        const std::string base = std::string(HUI_SOURCE_DIR) + "/tests/fixtures/library";
        hui::library::ScanOptions options;
        options.roots = {base + "/homebrew"};
        options.icon_cache = base + "/icon-cache";
        library_.titles = hui::library::scan(options);
        library_.scanned = true;
    }

    // A folder of a test's own, with nothing in it from the last run.
    static std::string own_folder(const std::string &name)
    {
        const std::string dir = ::testing::TempDir() + name;
        std::filesystem::remove_all(dir);
        EXPECT_TRUE(hui::save::ensure_directory(dir));
        return dir;
    }

    // The fixture's titles, and games for an emulator beside them, one for
    // each file and named after it: the Emulators tab then holds just these.
    std::unique_ptr<hui::app::Concept> with_games(const std::vector<std::string> &files)
    {
        scan_fixture();
        int number = 0;
        for (const std::string &file : files)
        {
            const std::size_t slash = file.rfind('/');
            hui::library::Title rom;
            rom.id = "rom-00000000000" + std::to_string(++number);
            rom.name = file.substr(slash + 1, file.rfind('.') - slash - 1);
            rom.system = "Nintendo - Game Boy Advance";
            rom.rom = file;
            rom.path = file;
            rom.source = hui::library::Source::image;
            library_.titles.push_back(rom);
        }
        hui::library::System gba;
        gba.name = "Nintendo - Game Boy Advance";
        gba.short_name = "GBA";
        gba.games = number;
        library_.emulator = {};
        library_.emulator.systems.push_back(gba);
        return hui::concepts::make_library(context_);
    }
    // All, Games, Homebrew, Media, Favourites, then Emulators.
    void to_emulators(hui::app::Concept &design)
    {
        for (int i = 0; i < 5; ++i)
            send(design, press(hui::Action::page_next));
    }
    // The question before the focused game's file is deleted. Options:
    // Launch, Details, Open case, Favourite, Hide, Rename, Label, Choose
    // picture, Find other art, Find art by name, Choose music, Download box
    // art again, Move to a new tab, Select several, Move within this tab,
    // Remove…; then Delete the game file….
    void ask_to_delete(hui::app::Concept &design)
    {
        send(design, press(hui::Action::menu));
        for (int i = 0; i < 15; ++i)
            send(design, nav(Direction::down));
        send(design, press(hui::Action::confirm));
        send(design, press(hui::Action::confirm));
    }
    // The question before every game of the tab is deleted: Select several…,
    // Square for all of them, then Delete… in what the ticked ones can do.
    void ask_to_delete_all(hui::app::Concept &design)
    {
        send(design, press(hui::Action::menu));
        for (int i = 0; i < 13; ++i)
            send(design, nav(Direction::down));
        send(design, press(hui::Action::confirm));
        send(design, press(hui::Action::west));
        // Move to a new tab…, Add to Favourites, Hide titles, Label…,
        // Untick all, Delete….
        send(design, press(hui::Action::menu));
        for (int i = 0; i < 5; ++i)
            send(design, nav(Direction::down));
        send(design, press(hui::Action::confirm));
    }

    // Where each of these is among the texts on screen, the screen's own
    // first, or -1: `wanted` are in the order they must be read in when the
    // places rise.
    std::vector<int> places_of(const hui::app::Concept &design,
                               const std::vector<std::string> &wanted)
    {
        const std::vector<std::string> all = said(design);
        std::vector<int> places;
        for (const std::string &text : wanted)
        {
            const auto found = std::find(all.begin(), all.end(), text);
            places.push_back(found == all.end() ? -1 : static_cast<int>(found - all.begin()));
        }
        return places;
    }
    // The first text of the question on screen that was cut to fit (it ends
    // in three dots), or none. A dialog is drawn over everything: its texts
    // are the last ones, from its title on.
    std::string cut_in_question(const hui::app::Concept &design, const std::string &title)
    {
        const std::vector<std::string> all = said(design);
        auto text = std::find(all.begin(), all.end(), title);
        EXPECT_NE(text, all.end()) << "no question \"" << title << "\" on screen";
        for (; text != all.end(); ++text)
        {
            if (text->size() >= 3 && text->compare(text->size() - 3, 3, "...") == 0)
                return *text;
        }
        return {};
    }
};

// A title's picture loaded again is a new texture (the old number goes to
// the next picture loaded): its cover shows the new one at once, not the
// number it kept, which another title's picture may own by then.
TEST_F(LibraryDesign, CoversFollowTheirTitlesNewTextures)
{
    auto design = with_fixture();
    send(*design, hui::InputFrame());
    for (hui::library::Title &title : library_.titles)
        title.texture = 0;
    library_.titles.front().texture = 4242;
    send(*design, hui::InputFrame());
    frame_.reset();
    design->draw(frame_);
    bool shown = false;
    for (const hui::gfx::Run &run : frame_.scene.runs())
        shown = shown || run.texture == 4242;
    EXPECT_TRUE(shown);
}

// A console that has not been set up starts on the setup; Skip setup ends it
// for good and the library takes the input again.
TEST_F(LibraryDesign, ANewConsoleStartsOnTheSetupAndCanSkipIt)
{
    const std::string dir = ::testing::TempDir() + "orion-design-setup-skip";
    ASSERT_TRUE(hui::save::ensure_directory(dir));
    std::remove((dir + "/library.json").c_str());
    library_.state_dir = dir;
    library_.offer_setup = true;
    auto design = with_fixture();
    send(*design, hui::InputFrame());
    expect_drawable(*design);
    // The shoulders belong to the setup now: no shelf turns (L1 on the
    // first step is refused).
    send(*design, press(hui::Action::page_prev));
    EXPECT_FALSE(played(Cue::tab));
    // Get started (where it starts), Skip setup: the last row.
    for (int i = 0; i < 4; ++i)
        send(*design, nav(Direction::down));
    send(*design, press(hui::Action::confirm));
    EXPECT_TRUE(hui::orion::load_prefs(dir).setup_done);
    send(*design, press(hui::Action::page_next));
    EXPECT_TRUE(played(Cue::tab));
}

// Emulators found and no games for them yet: the Emulators tab is there all
// the same, after the five shelves, saying where games go.
TEST_F(LibraryDesign, TheEmulatorsTabShowsBeforeAnyGame)
{
    hui::library::EmulatorApp app;
    app.key = "eden";
    app.name = "ProsperoEden";
    app.title_id = "PPSA90171";
    library_.emulator.apps.push_back(app);
    ASSERT_TRUE(library_.emulator.systems.empty());
    auto design = hui::concepts::make_library(context_);
    for (int i = 0; i < 5; ++i)
    {
        send(*design, press(hui::Action::page_next));
        EXPECT_TRUE(played(Cue::tab)) << i;
    }
    expect_drawable(*design); // the empty tab's note
    send(*design, press(hui::Action::page_next));
    EXPECT_FALSE(played(Cue::tab)); // the last tab
}

TEST_F(LibraryDesign, TheSetupWalksThroughEveryStep)
{
    const std::string dir = ::testing::TempDir() + "orion-design-setup-walk";
    ASSERT_TRUE(hui::save::ensure_directory(dir));
    std::remove((dir + "/library.json").c_str());
    library_.state_dir = dir;
    library_.offer_setup = true;
    auto design = with_fixture();
    send(*design, hui::InputFrame());
    // Welcome starts on Get started.
    send(*design, press(hui::Action::confirm));
    // Look, Emulators, Labels, Tabs, Your games, Box art, Library, Autostart:
    // Continue is the last row.
    for (int step = 0; step < 8; ++step)
    {
        // Circle on a later step goes back one, Get started comes forward again.
        if (step == 2)
        {
            send(*design, press(hui::Action::back));
            EXPECT_TRUE(played(Cue::back));
            for (int i = 0; i < 20; ++i)
                send(*design, nav(Direction::down));
            send(*design, press(hui::Action::confirm));
        }
        for (int i = 0; i < 20; ++i)
            send(*design, nav(Direction::down));
        expect_drawable(*design);
        EXPECT_FALSE(hui::orion::load_prefs(dir).setup_done) << step;
        send(*design, press(hui::Action::confirm));
    }
    // Done: Start using ORION is the first row.
    send(*design, press(hui::Action::confirm));
    EXPECT_TRUE(hui::orion::load_prefs(dir).setup_done);
}

// The setup's Labels, Tabs and Your games steps, R1 going on from any row:
// a ready-made label switched on, a tab hidden, a title moved to the
// player's own tab and given the label with Square, each saved as chosen.
TEST_F(LibraryDesign, TheSetupMakesLabelsHidesTabsAndPlacesGames)
{
    const std::string dir = ::testing::TempDir() + "orion-design-setup-tabs";
    ASSERT_TRUE(hui::save::ensure_directory(dir));
    ASSERT_TRUE(hui::save::write_atomic(dir + "/library.json",
                                        "{\"tabs\": [{\"id\": \"t1\", \"name\": \"RPGs\"}]}\n")
                    .empty());
    library_.state_dir = dir;
    library_.offer_setup = true;
    auto design = with_fixture();
    send(*design, hui::InputFrame());
    const auto next_step = [&] { send(*design, press(hui::Action::page_next)); };
    next_step(); // Welcome
    next_step(); // Look
    // L1 goes back a step, R1 on again.
    send(*design, press(hui::Action::page_prev));
    EXPECT_TRUE(played(Cue::back));
    next_step();
    next_step(); // Emulators
    // Labels: CO-OP, the first ready-made one, switched on.
    send(*design, press(hui::Action::confirm));
    ASSERT_EQ(hui::orion::load_prefs(dir).labels.size(), 1u);
    EXPECT_EQ(hui::orion::load_prefs(dir).labels[0].text, "CO-OP");
    expect_drawable(*design);
    next_step();
    // Tabs: New tab, then All, switched off.
    send(*design, nav(Direction::down));
    send(*design, press(hui::Action::confirm));
    EXPECT_TRUE(hui::orion::load_prefs(dir).tab_hidden("all"));
    next_step();
    // Your games: the first title one place along from its own shelf, and
    // Square gives it CO-OP, then its own again.
    EXPECT_TRUE(hui::orion::load_prefs(dir).placements.empty());
    send(*design, nav(Direction::right));
    EXPECT_FALSE(hui::orion::load_prefs(dir).placements.empty());
    send(*design, press(hui::Action::west));
    EXPECT_FALSE(hui::orion::load_prefs(dir).title_labels.empty());
    expect_drawable(*design);
    send(*design, press(hui::Action::west));
    EXPECT_TRUE(hui::orion::load_prefs(dir).title_labels.empty());
    // R1 to the end finishes the setup.
    for (int i = 0; i < 3; ++i)
        next_step();
    EXPECT_FALSE(hui::orion::load_prefs(dir).setup_done);
    next_step();
    EXPECT_TRUE(hui::orion::load_prefs(dir).setup_done);
}

// A label switched off in the setup goes as the step is left. Until then
// another press brings it back as it was, colours, games and all, and its row
// stays: the next press is not the next label's.
TEST_F(LibraryDesign, ALabelSwitchedOffInTheSetupGoesWithItsStep)
{
    const std::string dir = ::testing::TempDir() + "orion-design-setup-labels";
    ASSERT_TRUE(hui::save::ensure_directory(dir));
    hui::orion::LibraryPrefs prefs;
    for (const char *text : {"CO-OP", "RARE", "EPIC"})
        prefs.add_label(text, 0x123456, 0xfedcba);
    prefs.set_title_label("PPSA90103", prefs.labels[0].id);
    prefs.set_title_label("PPSA90104", prefs.labels[1].id);
    ASSERT_TRUE(hui::orion::save_prefs(dir, prefs));
    library_.state_dir = dir;
    library_.offer_setup = true;
    auto design = with_fixture();
    send(*design, hui::InputFrame());
    for (int i = 0; i < 3; ++i)
        send(*design, press(hui::Action::page_next)); // Look, Emulators, Labels
    const auto now = [&] { return hui::orion::load_prefs(dir); };
    const auto names = [&]
    {
        std::string all;
        for (const hui::orion::Label &label : now().labels)
            all += label.text + " ";
        return all;
    };
    // CO-OP, one of the ready-made: off and on again.
    for (int i = 0; i < 2; ++i)
    {
        send(*design, press(hui::Action::confirm));
        EXPECT_EQ(names(), "CO-OP RARE EPIC ");
        EXPECT_EQ(now().title_labels.size(), 2u);
    }
    EXPECT_EQ(now().labels[0].fill, 0x123456u);
    // RARE, one of the player's own, under the ready-made: off, on, off.
    for (int i = 0; i < 30 && !says(*design, "Yours; off takes it off every game"); ++i)
    {
        send(*design, nav(Direction::down), 0.0f);
        send(*design, hui::InputFrame(), 1.0f);
    }
    for (int i = 0; i < 3; ++i)
    {
        send(*design, press(hui::Action::confirm));
        EXPECT_EQ(names(), "CO-OP RARE EPIC ");
    }
    // Back a step: it goes, and the games that wore it wear ORION's again.
    send(*design, press(hui::Action::page_prev));
    EXPECT_EQ(names(), "CO-OP EPIC ");
    EXPECT_EQ(now().title_labels.size(), 1u);
    // On a step, with the ready-made one off.
    send(*design, press(hui::Action::page_next));
    send(*design, press(hui::Action::confirm));
    EXPECT_EQ(names(), "CO-OP EPIC ");
    send(*design, press(hui::Action::page_next));
    EXPECT_EQ(names(), "EPIC ");
    EXPECT_TRUE(now().title_labels.empty());
    // And there again it can be had anew.
    send(*design, press(hui::Action::page_prev));
    send(*design, press(hui::Action::confirm));
    EXPECT_EQ(names(), "EPIC CO-OP ");
    std::filesystem::remove_all(dir);
}

// The setup's Look step: a step through the themes costs no look, and one
// press more after Use the sky offers another picture.
TEST_F(LibraryDesign, TheSetupKeepsTheLookThePlayerMade)
{
    const std::string dir = ::testing::TempDir() + "orion-design-setup-look";
    std::filesystem::remove_all(dir);
    ASSERT_TRUE(hui::save::ensure_directory(dir));
    library_.themes_dir = std::string(HUI_SOURCE_DIR) + "/assets/themes";
    library_.state_dir = dir;
    library_.offer_setup = true;
    const std::string theme = dir + "/theme.json";
    ASSERT_TRUE(hui::save::write_atomic(theme, "{\"base\": \"orion\", \"clouds\": 30}\n").empty());
    std::filesystem::copy_file(std::string(HUI_SOURCE_DIR) +
                                   "/tests/fixtures/library/homebrew/PPSA90108/sce_sys/icon0.png",
                               dir + "/background.png");
    auto design = with_fixture();
    send(*design, hui::InputFrame());
    send(*design, press(hui::Action::page_next)); // Look: its first row is the theme
    const auto clouds = [&]
    {
        std::string text;
        hui::save::read_file(theme, &text, 1u << 16);
        return text.find("\"clouds\": 30") != std::string::npos;
    };
    send(*design, nav(Direction::right));
    EXPECT_FALSE(clouds());
    send(*design, nav(Direction::left));
    EXPECT_TRUE(clouds());
    for (int i = 0; i < 30 && !says(*design, "The galaxy behind the library again"); ++i)
    {
        send(*design, nav(Direction::down), 0.0f);
        send(*design, hui::InputFrame(), 1.0f);
    }
    send(*design, press(hui::Action::confirm));
    EXPECT_FALSE(std::filesystem::exists(dir + "/background.png"));
    EXPECT_TRUE(says(*design, "The sky is back"));
    send(*design, press(hui::Action::confirm));
    EXPECT_TRUE(played(Cue::modal_open));
    EXPECT_TRUE(clouds());
    std::filesystem::remove_all(dir);
}

// Left on a row that has no use for it goes back a step. It is one step
// however long it is held, and the step it comes to is left as it was.
TEST_F(LibraryDesign, LeftHeldInTheSetupGoesBackOneStep)
{
    const std::string dir = ::testing::TempDir() + "orion-design-setup-held";
    ASSERT_TRUE(hui::save::ensure_directory(dir));
    std::remove((dir + "/library.json").c_str());
    library_.state_dir = dir;
    library_.offer_setup = true;
    auto design = with_fixture();
    send(*design, hui::InputFrame());
    hui::InputFrame held = nav(Direction::left);
    held.nav_repeat = true;
    const auto back_from = [&](int step)
    {
        for (int i = 0; i < step; ++i)
            send(*design, press(hui::Action::page_next));
        for (int i = 0; i < 20; ++i)
            send(*design, nav(Direction::down)); // Continue
        send(*design, nav(Direction::left));
        EXPECT_TRUE(played(Cue::back)) << step;
        for (int i = 0; i < 4; ++i)
        {
            send(*design, held);
            EXPECT_TRUE(feedback_.cues.empty()) << step;
        }
    };
    // From Autoboot to Library, whose first row is a switch that is on.
    back_from(7);
    EXPECT_TRUE(hui::orion::load_prefs(dir).return_on_close);
    EXPECT_TRUE(says(*design, "Return to ORION after a game"));
    // From Labels to Emulators, where Left would go on to Look.
    for (int i = 0; i < 6; ++i)
        send(*design, press(hui::Action::page_prev));
    back_from(3);
    EXPECT_TRUE(says(*design, "Scan for emulators"));
}

// With something played, the All tab has a Continue playing row between the
// covers and the sort picker: up from the first row reaches it, up again the
// picker, and down comes back the same way.
TEST_F(LibraryDesign, ContinuePlayingSitsAboveTheCovers)
{
    const std::string dir = ::testing::TempDir() + "orion-design-continue";
    ASSERT_TRUE(hui::save::ensure_directory(dir));
    std::remove((dir + "/library.json").c_str());
    ASSERT_TRUE(hui::save::write_atomic(dir + "/play-log.txt", "100 200 PPSA90101\n").empty());
    library_.state_dir = dir;
    auto design = with_fixture();
    send(*design, nav(Direction::up));
    EXPECT_TRUE(played(Cue::focus));
    // One title in the row: left and right refuse.
    send(*design, nav(Direction::right));
    EXPECT_TRUE(played(Cue::error));
    expect_drawable(*design);
    send(*design, nav(Direction::up)); // the sort picker
    EXPECT_TRUE(played(Cue::focus));
    send(*design, nav(Direction::down)); // the row again
    send(*design, nav(Direction::down)); // the covers
    send(*design, nav(Direction::right));
    EXPECT_TRUE(played(Cue::focus));
    // Off in the prefs, the row is gone: up goes straight to the picker.
    hui::orion::LibraryPrefs prefs;
    prefs.continue_row = false;
    ASSERT_TRUE(hui::orion::save_prefs(dir, prefs));
    auto without = with_fixture();
    send(*without, nav(Direction::up));
    EXPECT_TRUE(played(Cue::focus));
    send(*without, nav(Direction::up)); // nothing above the picker
    EXPECT_TRUE(played(Cue::error));
    std::remove((dir + "/play-log.txt").c_str());
}

// Without offer_setup (tests, the PC tour) the library starts as it is.
TEST_F(LibraryDesign, NoSetupUnlessTheAppOffersIt)
{
    auto design = with_fixture();
    send(*design, press(hui::Action::page_next));
    EXPECT_TRUE(played(Cue::tab));
}

TEST_F(LibraryDesign, BrowsingTicksAndTheEdgesRefuse)
{
    auto design = with_fixture();
    ASSERT_EQ(library_.titles.size(), 7u);
    send(*design, nav(Direction::right));
    EXPECT_TRUE(played(Cue::focus));
    send(*design, nav(Direction::left));
    EXPECT_TRUE(played(Cue::focus));
    send(*design, nav(Direction::left));
    EXPECT_TRUE(played(Cue::error));
    EXPECT_FALSE(played(Cue::focus));
    // Seven titles fill one row of seven: there is nothing below.
    send(*design, nav(Direction::down));
    EXPECT_TRUE(played(Cue::error));
}

TEST_F(LibraryDesign, AHeldDirectionAtTheEdgeStaysQuiet)
{
    auto design = with_fixture();
    hui::InputFrame held = nav(Direction::left);
    held.nav_repeat = true;
    send(*design, held);
    EXPECT_TRUE(last_cues_.empty());
}

TEST_F(LibraryDesign, DrawsEveryTitleAndTheFocusedDetails)
{
    auto design = with_fixture();
    for (int i = 0; i < 7; ++i)
    {
        expect_drawable(*design);
        send(*design, nav(Direction::right));
    }
}

TEST_F(LibraryDesign, ShouldersTurnTheShelves)
{
    auto design = with_fixture();
    // All, Games, Homebrew, Media: the Media shelf holds one title.
    for (int i = 0; i < 3; ++i)
    {
        send(*design, press(hui::Action::page_next));
        EXPECT_TRUE(played(Cue::tab)) << i;
    }
    send(*design, nav(Direction::right));
    EXPECT_TRUE(played(Cue::error));
    // Favourites is empty: browsing there is silent, and past it is the edge.
    send(*design, press(hui::Action::page_next));
    send(*design, nav(Direction::right));
    EXPECT_TRUE(last_cues_.empty());
    expect_drawable(*design);
    send(*design, press(hui::Action::page_next));
    EXPECT_TRUE(played(Cue::error));
    // L2 / R2 turn them too.
    send(*design, press(hui::Action::jump_prev));
    EXPECT_TRUE(played(Cue::tab));
}

TEST_F(LibraryDesign, SquareStarsATitleAndSavesIt)
{
    const std::string dir = ::testing::TempDir() + "orion-design-state";
    ASSERT_TRUE(hui::save::ensure_directory(dir));
    std::remove((dir + "/favourites.json").c_str());
    library_.state_dir = dir;
    auto design = with_fixture();
    send(*design, press(hui::Action::west));
    EXPECT_TRUE(played(Cue::favorite_on));
    // The first title by name is Ciel Ouvert.
    EXPECT_EQ(hui::library::load_favourites(dir), (std::vector<std::string>{"PPSA90108"}));
    expect_drawable(*design);
    send(*design, press(hui::Action::west));
    EXPECT_TRUE(played(Cue::favorite_off));
    EXPECT_TRUE(hui::library::load_favourites(dir).empty());
}

TEST_F(LibraryDesign, R3OpensSettingsAndBackClosesThem)
{
    auto design = with_fixture();
    send(*design, press(hui::Action::r3));
    EXPECT_FALSE(last_cues_.empty());
    expect_drawable(*design);
    // The settings have the input: shoulders step through its sections.
    send(*design, press(hui::Action::page_next));
    EXPECT_TRUE(played(Cue::tab));
    send(*design, nav(Direction::down));
    EXPECT_TRUE(played(Cue::focus));
    send(*design, press(hui::Action::back));
    expect_drawable(*design);
    // Closed again: the grid has the input back.
    send(*design, nav(Direction::right));
    EXPECT_TRUE(played(Cue::focus));
}

// Scan for emulators: the design asks, the app searches and says while it
// does. A console searches on a thread of its own, over many frames: what
// was found is told when the app has no search left, not at the first change
// to the library meanwhile (once any new generation was taken for the scan's).
TEST_F(LibraryDesign, TellsWhatAScanFoundOnceTheAppHasDoneIt)
{
    const std::string looking = "Looking for emulators and their games\xe2\x80\xa6";
    auto design = with_fixture();
    send(*design, press(hui::Action::r3));
    for (int i = 0; i < 3; ++i)
        send(*design, press(hui::Action::page_next)); // Library, Tabs, Labels, Emulators
    send(*design, nav(Direction::right));             // its rows: Scan for emulators
    ASSERT_TRUE(says(*design, "Scan for emulators"));
    EXPECT_FALSE(says(*design, looking));
    send(*design, press(hui::Action::confirm));
    ASSERT_TRUE(context_.rescan_requested);
    EXPECT_TRUE(played(Cue::select));
    EXPECT_TRUE(says(*design, looking));

    // The app takes the request and searches.
    context_.rescan_requested = false;
    context_.rescan_running = true;
    send(*design, idle());
    EXPECT_TRUE(says(*design, looking));
    // The library changes meanwhile, a title renamed: not the scan's end.
    library_.titles.front().name = "Renamed";
    ++library_.generation;
    send(*design, idle());
    EXPECT_FALSE(played(Cue::complete));
    EXPECT_TRUE(says(*design, looking));
    EXPECT_FALSE(says(*design, "Found 1 emulator, 3 games"));
    // With Settings closed the library's status line says it too, and shows
    // the change.
    send(*design, press(hui::Action::back));
    send(*design, press(hui::Action::back));
    EXPECT_TRUE(says(*design, looking));
    EXPECT_TRUE(says(*design, "Renamed"));
    // The panel that counts down to closing ORION lies on that line, which
    // goes for it and comes back.
    hui::InputFrame held = press(hui::Action::back);
    send(*design, held, 0.0f);
    held.pressed = 0;
    for (int frame = 0; frame < 30; ++frame)
        send(*design, held, 0.0f);
    EXPECT_TRUE(says(*design, "Keep holding to close ORION"));
    EXPECT_FALSE(says(*design, looking));
    send(*design, idle());
    EXPECT_TRUE(says(*design, looking));

    // The games are in, and the app has no search left: now it is told.
    hui::library::EmulatorApp app;
    app.key = "retroarch";
    app.name = "RetroArch";
    app.games = 3;
    library_.emulator.apps.push_back(app);
    context_.rescan_running = false;
    ++library_.generation;
    send(*design, idle());
    EXPECT_TRUE(played(Cue::complete));
    EXPECT_TRUE(says(*design, "Found 1 emulator, 3 games"));
    send(*design, idle(), 1.0f); // the status line has faded to what it says now
    EXPECT_FALSE(says(*design, looking));
    // Told once: the next change is a change like any other.
    ++library_.generation;
    send(*design, idle());
    EXPECT_FALSE(played(Cue::complete));
}

// An app that searches between two frames (the PC preview) never says it is
// searching: the generation after the request is the scan's.
TEST_F(LibraryDesign, AScanDoneBetweenTwoFramesIsToldAtOnce)
{
    auto design = with_fixture();
    send(*design, press(hui::Action::r3));
    for (int i = 0; i < 3; ++i)
        send(*design, press(hui::Action::page_next));
    send(*design, nav(Direction::right));
    send(*design, press(hui::Action::confirm));
    ASSERT_TRUE(context_.rescan_requested);
    // Not taken yet: a new generation is not the scan's.
    ++library_.generation;
    send(*design, idle());
    EXPECT_FALSE(played(Cue::complete));
    context_.rescan_requested = false;
    ++library_.generation;
    send(*design, idle());
    EXPECT_TRUE(played(Cue::complete));
    EXPECT_TRUE(says(*design, "Found 0 emulators, 0 games"));
}

TEST_F(LibraryDesign, EveryTabHasAPageInSettings)
{
    auto design = with_fixture();
    send(*design, press(hui::Action::r3));
    send(*design, press(hui::Action::page_next)); // Library -> Tabs
    send(*design, nav(Direction::right));         // into the rows: "New tab"
    send(*design, nav(Direction::down));          // "All"
    send(*design, nav(Direction::down));          // "Games"
    send(*design, press(hui::Action::confirm));   // its page
    expect_drawable(*design);
    // The page's first row shows or hides the tab; Cross on it flips it.
    send(*design, press(hui::Action::confirm));
    expect_drawable(*design);
    send(*design, press(hui::Action::back)); // back to the list of tabs
    EXPECT_TRUE(played(Cue::back));
    send(*design, press(hui::Action::back)); // back to the sections
    send(*design, press(hui::Action::back)); // closed
    expect_drawable(*design);
    send(*design, nav(Direction::right)); // the grid has the input again
    EXPECT_TRUE(played(Cue::focus));
}

TEST_F(LibraryDesign, CrossMovesATitleToACustomTabAndItIsRemembered)
{
    const std::string dir = ::testing::TempDir() + "orion-design-tabs";
    ASSERT_TRUE(hui::save::ensure_directory(dir));
    hui::orion::LibraryPrefs prefs;
    const std::string rpgs = prefs.add_tab("RPGs").id;
    ASSERT_TRUE(hui::orion::save_prefs(dir, prefs));
    std::remove((dir + "/favourites.json").c_str());
    library_.state_dir = dir;
    auto design = with_fixture();

    // Options opens the menu on Ciel Ouvert: Launch, Details, Open case,
    // Favourite, Hide,
    // Rename, Label, Console, Choose picture, Find other art, Find art by name, Choose music,
    // then Move to tab…, which lists the built-in shelves (Games, where it
    // is, then Homebrew and Media), the player's tabs and New tab….
    send(*design, press(hui::Action::menu));
    EXPECT_FALSE(last_cues_.empty());
    for (int i = 0; i < 12; ++i)
        send(*design, nav(Direction::down));
    send(*design, press(hui::Action::confirm));
    expect_drawable(*design);
    EXPECT_EQ(hui::orion::load_prefs(dir).placement("PPSA90108"), nullptr); // not yet
    for (int i = 0; i < 3; ++i) // past Games (here), Homebrew and Media to RPGs
        send(*design, nav(Direction::down));
    send(*design, press(hui::Action::confirm));
    expect_drawable(*design);
    const hui::orion::LibraryPrefs saved = hui::orion::load_prefs(dir);
    ASSERT_NE(saved.placement("PPSA90108"), nullptr);
    EXPECT_EQ(saved.placement("PPSA90108")->id, rpgs);

    // The RPGs tab (after the five shelves) holds just that title.
    for (int i = 0; i < 5; ++i)
        send(*design, press(hui::Action::page_next));
    send(*design, nav(Direction::right));
    EXPECT_TRUE(played(Cue::error));
    EXPECT_EQ(hui::orion::load_prefs(dir).last_tab, "tab:" + rpgs);

    // A new Library opens on that tab again.
    auto again = hui::concepts::make_library(context_);
    send(*again, nav(Direction::right));
    EXPECT_TRUE(played(Cue::error));
}

// Issue #17: Select several ticks the title, Cross ticks more, and Options
// moves them all to a tab at once; Circle stops without moving anything.
TEST_F(LibraryDesign, SelectedTitlesMoveTogether)
{
    const std::string dir = ::testing::TempDir() + "orion-design-select";
    ASSERT_TRUE(hui::save::ensure_directory(dir));
    hui::orion::LibraryPrefs prefs;
    const std::string rpgs = prefs.add_tab("RPGs").id;
    ASSERT_TRUE(hui::orion::save_prefs(dir, prefs));
    library_.state_dir = dir;
    auto design = with_fixture();

    // Ciel Ouvert's menu: Select several sits after Move to tab… and, with a
    // tab of the player's there, Also show in….
    send(*design, press(hui::Action::menu));
    for (int i = 0; i < 14; ++i)
        send(*design, nav(Direction::down));
    send(*design, press(hui::Action::confirm));
    // Ciel Ouvert ticked; Glyph Garden too, then back to untick nothing more.
    send(*design, nav(Direction::right));
    send(*design, press(hui::Action::confirm));
    EXPECT_TRUE(played(Cue::toggle));
    expect_drawable(*design);
    // Options: what to do with them, Move to tab… first; then where they go.
    // Games (first), Homebrew, Media, then RPGs.
    send(*design, press(hui::Action::menu));
    send(*design, press(hui::Action::confirm));
    for (int i = 0; i < 3; ++i)
        send(*design, nav(Direction::down));
    send(*design, press(hui::Action::confirm));
    const hui::orion::LibraryPrefs saved = hui::orion::load_prefs(dir);
    ASSERT_NE(saved.placement("PPSA90108"), nullptr);
    EXPECT_EQ(saved.placement("PPSA90108")->id, rpgs);
    int placed = 0;
    for (const hui::library::Title &title : library_.titles)
        placed += saved.placement(title.id) != nullptr ? 1 : 0;
    EXPECT_EQ(placed, 2);
    // Selecting ended with the move: Cross launches again.
    send(*design, press(hui::Action::confirm));
    expect_drawable(*design);
}

// Issue #30: Square ticks every title in the tab (and unticks them again),
// and the selection's menu stars and hides them all at once.
TEST_F(LibraryDesign, TickedTitlesAreStarredAndHiddenTogether)
{
    const std::string dir = ::testing::TempDir() + "orion-design-select-all";
    ASSERT_TRUE(hui::save::ensure_directory(dir));
    std::remove((dir + "/library.json").c_str());
    std::remove((dir + "/favourites.json").c_str());
    library_.state_dir = dir;
    auto design = with_fixture();
    const auto start_selecting = [&]
    {
        send(*design, press(hui::Action::menu));
        for (int i = 0; i < 13; ++i)
            send(*design, nav(Direction::down));
        send(*design, press(hui::Action::confirm));
    };
    start_selecting();
    send(*design, press(hui::Action::west)); // Square: all of them
    EXPECT_TRUE(played(Cue::toggle));
    expect_drawable(*design);
    // Options, then Add to Favourites: the second action.
    send(*design, press(hui::Action::menu));
    send(*design, nav(Direction::down));
    send(*design, press(hui::Action::confirm));
    EXPECT_TRUE(played(Cue::favorite_on));
    const std::vector<std::string> stars = hui::library::load_favourites(dir);
    EXPECT_EQ(stars.size(), library_.titles.size());
    // Ticked again, all of them: Hide titles, the third action.
    start_selecting();
    send(*design, press(hui::Action::west));
    send(*design, press(hui::Action::menu));
    for (int i = 0; i < 2; ++i)
        send(*design, nav(Direction::down));
    send(*design, press(hui::Action::confirm));
    const hui::orion::LibraryPrefs saved = hui::orion::load_prefs(dir);
    int hidden = 0;
    for (const hui::library::Title &title : library_.titles)
        hidden += saved.title_hidden(title.id) ? 1 : 0;
    EXPECT_EQ(hidden, static_cast<int>(library_.titles.size()));
    expect_drawable(*design);
}

// Issue #24: Also show in… puts the title on another of the player's tabs as
// well, and leaves the one it was moved to as it was.
TEST_F(LibraryDesign, ATitleIsShownOnAnotherTabToo)
{
    const std::string dir = ::testing::TempDir() + "orion-design-copy";
    ASSERT_TRUE(hui::save::ensure_directory(dir));
    hui::orion::LibraryPrefs prefs;
    const std::string first = prefs.add_tab("exFAT").id;
    const std::string second = prefs.add_tab("Series").id;
    ASSERT_TRUE(hui::orion::save_prefs(dir, prefs));
    library_.state_dir = dir;
    auto design = with_fixture();
    // Ciel Ouvert's menu: Also show in… sits after Move to tab….
    send(*design, press(hui::Action::menu));
    for (int i = 0; i < 13; ++i)
        send(*design, nav(Direction::down));
    send(*design, press(hui::Action::confirm));
    // exFAT first, under the heading; then Series.
    send(*design, nav(Direction::down));
    send(*design, press(hui::Action::confirm));
    EXPECT_TRUE(played(Cue::place));
    const hui::orion::LibraryPrefs saved = hui::orion::load_prefs(dir);
    EXPECT_TRUE(saved.copied_to("PPSA90108", second));
    EXPECT_FALSE(saved.copied_to("PPSA90108", first));
    EXPECT_EQ(saved.placement("PPSA90108"), nullptr);
    expect_drawable(*design);
}

// Issue #33: past a page of tabs, More… turns to the next page and every
// tab can be chosen.
TEST_F(LibraryDesign, EveryTabCanBeChosenPastTheFirstPage)
{
    const std::string dir = ::testing::TempDir() + "orion-design-many-tabs";
    ASSERT_TRUE(hui::save::ensure_directory(dir));
    hui::orion::LibraryPrefs prefs;
    std::string last;
    for (int i = 0; i < 12; ++i)
        last = prefs.add_tab("Tab " + std::to_string(i + 1)).id;
    ASSERT_TRUE(hui::orion::save_prefs(dir, prefs));
    library_.state_dir = dir;
    auto design = with_fixture();
    // Ciel Ouvert's menu: Move to tab… comes before Also show in….
    send(*design, press(hui::Action::menu));
    for (int i = 0; i < 12; ++i)
        send(*design, nav(Direction::down));
    send(*design, press(hui::Action::confirm));
    // Games, Homebrew, Media, the first eight tabs, then More….
    for (int i = 0; i < 11; ++i)
        send(*design, nav(Direction::down));
    send(*design, press(hui::Action::confirm));
    expect_drawable(*design);
    // The next page, focused on its first tab (Tab 9): Tab 12 is three down.
    for (int i = 0; i < 3; ++i)
        send(*design, nav(Direction::down));
    send(*design, press(hui::Action::confirm));
    const hui::orion::LibraryPrefs saved = hui::orion::load_prefs(dir);
    ASSERT_NE(saved.placement("PPSA90108"), nullptr);
    EXPECT_EQ(saved.placement("PPSA90108")->id, last);
    expect_drawable(*design);
}

// Issue #17: Move within this tab carries the title with the direction
// buttons; Cross keeps the tab's new order (its sort becomes Custom order),
// Circle puts the old one back.
TEST_F(LibraryDesign, ATitleIsMovedWithinItsTab)
{
    const std::string dir = ::testing::TempDir() + "orion-design-arrange";
    ASSERT_TRUE(hui::save::ensure_directory(dir));
    std::remove((dir + "/library.json").c_str());
    library_.state_dir = dir;
    auto design = with_fixture();
    const auto arrange = [&]
    {
        send(*design, press(hui::Action::menu));
        for (int i = 0; i < 14; ++i)
            send(*design, nav(Direction::down));
        send(*design, press(hui::Action::confirm));
    };
    arrange();
    send(*design, nav(Direction::right));
    send(*design, nav(Direction::right));
    send(*design, nav(Direction::left)); // back one: two places along in all
    send(*design, nav(Direction::right));
    send(*design, press(hui::Action::confirm));
    expect_drawable(*design);
    hui::orion::LibraryPrefs saved = hui::orion::load_prefs(dir);
    EXPECT_EQ(saved.tab_sort("all"), "custom");
    const std::vector<std::string> *order = saved.title_order("all");
    ASSERT_NE(order, nullptr);
    ASSERT_GE(order->size(), 3u);
    EXPECT_EQ((*order)[2], "PPSA90108");
    const std::vector<std::string> kept = *order;

    // Again, now on the title at the front, and Circle: nothing changes.
    arrange();
    send(*design, nav(Direction::right));
    send(*design, press(hui::Action::back));
    saved = hui::orion::load_prefs(dir);
    ASSERT_NE(saved.title_order("all"), nullptr);
    EXPECT_EQ(*saved.title_order("all"), kept);
    // A move off the front refuses.
    arrange();
    send(*design, nav(Direction::left));
    EXPECT_TRUE(played(Cue::invalid) || played(Cue::error) || !last_cues_.empty());
    send(*design, press(hui::Action::back));
}

// Issue #16: Media inside Games leaves the tab bar; on Games, R2 steps to
// it in the row under the bar, and back with L2.
TEST_F(LibraryDesign, ATabInsideAnotherIsItsSubTab)
{
    const std::string dir = ::testing::TempDir() + "orion-design-subtabs";
    ASSERT_TRUE(hui::save::ensure_directory(dir));
    hui::orion::LibraryPrefs prefs;
    ASSERT_TRUE(prefs.set_tab_parent("media", "games"));
    ASSERT_TRUE(hui::orion::save_prefs(dir, prefs));
    library_.state_dir = dir;
    auto design = with_fixture();
    // The bar: All, Games, Homebrew, Favourites; no Media between them.
    for (int i = 0; i < 3; ++i)
        send(*design, press(hui::Action::page_next));
    EXPECT_EQ(hui::orion::load_prefs(dir).last_tab, "favourites");
    // Back to Games: its own titles first, then Media under it.
    send(*design, press(hui::Action::page_prev));
    send(*design, press(hui::Action::page_prev));
    EXPECT_EQ(hui::orion::load_prefs(dir).last_tab, "games");
    send(*design, press(hui::Action::jump_next));
    EXPECT_EQ(hui::orion::load_prefs(dir).last_tab, "media");
    expect_drawable(*design);
    send(*design, press(hui::Action::jump_prev));
    EXPECT_EQ(hui::orion::load_prefs(dir).last_tab, "games");
    // A new Library opens on Media inside Games again.
    send(*design, press(hui::Action::jump_next));
    auto again = hui::concepts::make_library(context_);
    expect_drawable(*again);
}

// A new tab from Settings is named, then asked where it goes: Inside Games
// makes it one of Games' sub-tabs. A tab's page offers one inside it too.
TEST_F(LibraryDesign, ANewTabIsAskedWhereItGoes)
{
    const std::string dir = ::testing::TempDir() + "orion-design-new-tab-place";
    ASSERT_TRUE(hui::save::ensure_directory(dir));
    std::remove((dir + "/library.json").c_str());
    library_.state_dir = dir;
    auto design = with_fixture();
    // The keyboard's Done key: down to Shift, the bottom row's first, then
    // past Symbols, Space and Delete (the keyboard wraps, so no more).
    const auto done = [&]
    {
        for (int i = 0; i < 4; ++i)
            send(*design, nav(Direction::down));
        for (int i = 0; i < 4; ++i)
            send(*design, nav(Direction::right));
        send(*design, press(hui::Action::confirm));
    };
    send(*design, press(hui::Action::r3));
    send(*design, press(hui::Action::page_next)); // Library -> Tabs
    send(*design, nav(Direction::right));         // into the rows: "New tab"
    send(*design, press(hui::Action::confirm));   // the keyboard
    done();                                       // no name typed: "New tab"
    expect_drawable(*design);
    // The question: On the tab bar (focused), then Inside All? no: Inside
    // Games first, as All holds no tabs.
    send(*design, nav(Direction::down));
    send(*design, press(hui::Action::confirm));
    hui::orion::LibraryPrefs saved = hui::orion::load_prefs(dir);
    ASSERT_EQ(saved.tabs.size(), 1u);
    EXPECT_EQ(saved.tab_parent("tab:" + saved.tabs[0].id), "games");
    expect_drawable(*design);
}

// Details… shows the title's page: Play and Favourite first, then its facts.
// Cross on Favourite stars it, Circle closes the page, and the library has the
// input again.
TEST_F(LibraryDesign, DetailsShowATitlesPageAndStarIt)
{
    const std::string dir = ::testing::TempDir() + "orion-design-details";
    ASSERT_TRUE(hui::save::ensure_directory(dir));
    std::remove((dir + "/library.json").c_str());
    std::remove((dir + "/favourites.json").c_str());
    library_.state_dir = dir;
    auto design = with_fixture();
    send(*design, press(hui::Action::menu));
    send(*design, nav(Direction::down)); // Details…
    send(*design, press(hui::Action::confirm));
    expect_drawable(*design);
    send(*design, nav(Direction::down)); // Play, then Add to Favourites
    send(*design, press(hui::Action::confirm));
    EXPECT_TRUE(played(Cue::favorite_on));
    expect_drawable(*design);
    send(*design, press(hui::Action::back)); // closes the page
    send(*design, nav(Direction::right));    // the covers have the input again
    EXPECT_TRUE(played(Cue::focus));
}

// The Hidden tab is off the tab bar until the player shows it (Settings,
// Tabs, its page): a hidden title then shows nowhere, and Favourites is the
// last tab. The choice is kept.
TEST_F(LibraryDesign, TheHiddenTabIsHiddenUntilShown)
{
    const std::string dir = ::testing::TempDir() + "orion-design-hidden-tab";
    ASSERT_TRUE(hui::save::ensure_directory(dir));
    std::remove((dir + "/favourites.json").c_str());
    hui::orion::LibraryPrefs prefs;
    EXPECT_TRUE(prefs.tab_hidden("hidden"));
    prefs.set_tab_hidden("hidden", false);
    ASSERT_TRUE(hui::orion::save_prefs(dir, prefs));
    EXPECT_FALSE(hui::orion::load_prefs(dir).tab_hidden("hidden"));
    prefs.set_tab_hidden("hidden", true);
    ASSERT_TRUE(prefs.set_title_hidden("PPSA90108", true));
    ASSERT_TRUE(hui::orion::save_prefs(dir, prefs));
    library_.state_dir = dir;
    auto design = with_fixture();
    // All, Games, Homebrew, Media, Favourites: four turns, then the end.
    for (int i = 0; i < 4; ++i)
        send(*design, press(hui::Action::page_next));
    EXPECT_EQ(hui::orion::load_prefs(dir).last_tab, "favourites");
    send(*design, press(hui::Action::page_next));
    EXPECT_EQ(hui::orion::load_prefs(dir).last_tab, "favourites");
}

// Hide this title takes it off every shelf onto a Hidden tab at the end;
// Show this title brings it back, and the Hidden tab goes with the last one.
TEST_F(LibraryDesign, AHiddenTitleLeavesItsShelvesForTheHiddenTab)
{
    const std::string dir = ::testing::TempDir() + "orion-design-hidden";
    ASSERT_TRUE(hui::save::ensure_directory(dir));
    std::remove((dir + "/library.json").c_str());
    std::remove((dir + "/favourites.json").c_str());
    hui::orion::LibraryPrefs prefs;
    prefs.set_tab_hidden("hidden", false); // the player shows the Hidden tab
    ASSERT_TRUE(hui::orion::save_prefs(dir, prefs));
    library_.state_dir = dir;
    auto design = with_fixture();
    // Options on the first title: Launch, Details, Favourite, Hide.
    send(*design, press(hui::Action::menu));
    for (int i = 0; i < 4; ++i)
        send(*design, nav(Direction::down));
    send(*design, press(hui::Action::confirm));
    const hui::orion::LibraryPrefs saved = hui::orion::load_prefs(dir);
    ASSERT_EQ(saved.hidden_titles.size(), 1u);
    const std::string hidden = saved.hidden_titles.ids().front();
    // All has six titles now: five steps right, then the edge.
    for (int i = 0; i < 5; ++i)
    {
        send(*design, nav(Direction::right));
        EXPECT_TRUE(played(Cue::focus)) << i;
    }
    send(*design, nav(Direction::right));
    EXPECT_TRUE(played(Cue::error));
    // All, Games, Homebrew, Media, Favourites, Hidden: it holds that one title.
    for (int i = 0; i < 5; ++i)
        send(*design, press(hui::Action::page_next));
    EXPECT_EQ(hui::orion::load_prefs(dir).last_tab, "hidden");
    send(*design, nav(Direction::right));
    EXPECT_TRUE(played(Cue::error));
    // Show this title: no title is hidden, and the Hidden tab is gone.
    send(*design, press(hui::Action::menu));
    for (int i = 0; i < 4; ++i)
        send(*design, nav(Direction::down));
    send(*design, press(hui::Action::confirm));
    EXPECT_TRUE(hui::orion::load_prefs(dir).hidden_titles.empty());
    // Its tab went with it: ORION is on All again, and R1 turns to Games.
    send(*design, press(hui::Action::page_next));
    EXPECT_TRUE(played(Cue::tab));
    expect_drawable(*design);
    EXPECT_TRUE(hui::library::is_item_id(hidden));
}

// Remove… on a game for an emulator deletes its file, but only after Cross
// has been held on Delete: a press, or letting go early, erases nothing.
TEST_F(LibraryDesign, DeletingAGameFileWantsCrossHeld)
{
    const std::string dir = ::testing::TempDir() + "orion-design-delete";
    ASSERT_TRUE(hui::save::ensure_directory(dir));
    std::remove((dir + "/library.json").c_str());
    const std::string file = dir + "/Doomed (USA).gba";
    ASSERT_TRUE(hui::save::write_atomic(file, "rom").empty());
    library_.state_dir = dir;
    auto design_without = with_fixture(); // fills library_.titles
    hui::library::Title rom;
    rom.id = "rom-000000000abc";
    rom.name = "Doomed";
    rom.system = "Nintendo - Game Boy Advance";
    rom.rom = file;
    rom.path = file;
    rom.source = hui::library::Source::image;
    library_.titles.push_back(rom);
    hui::library::System gba;
    gba.name = rom.system;
    gba.short_name = "GBA";
    gba.games = 1;
    library_.emulator.systems.push_back(gba);
    auto design = hui::concepts::make_library(context_);
    // All, Games, Homebrew, Media, Favourites, Emulators: Doomed alone.
    for (int i = 0; i < 5; ++i)
        send(*design, press(hui::Action::page_next));
    // Options: Launch, Details, Favourite, Hide, Rename, Label, Choose picture,
    // Find other art, Find art by name, Choose music, Download box art again,
    // Move to a new tab, Select several, Move within this tab, Remove….
    send(*design, press(hui::Action::menu));
    for (int i = 0; i < 15; ++i)
        send(*design, nav(Direction::down));
    send(*design, press(hui::Action::confirm)); // Remove…
    send(*design, press(hui::Action::confirm)); // Delete the game file…
    expect_drawable(*design);
    send(*design, nav(Direction::right)); // the dialog opens on Cancel
    // A press alone, then a short hold, then letting go: still there.
    send(*design, press(hui::Action::confirm), 0.0f);
    hui::InputFrame held = idle();
    held.held = hui::action_bit(hui::Action::confirm);
    for (int frame = 0; frame < 30; ++frame)
        send(*design, held, 0.0f);
    send(*design, idle(), 0.0f);
    EXPECT_TRUE(std::filesystem::exists(file));
    // Held for the whole second and a half: gone, and off its tab.
    send(*design, press(hui::Action::confirm), 0.0f);
    for (int frame = 0; frame < 100; ++frame)
        send(*design, held, 0.0f);
    EXPECT_FALSE(std::filesystem::exists(file));
    send(*design, nav(Direction::right));
    expect_drawable(*design);
}

// What the player reads before a disc goes: that its files are erased and
// that it cannot be undone, then the sheet and its tracks. ORION's dialog has
// the lines for it; in the six a dialog comes with, the third track was the
// last thing shown, cut, and nothing said there were more.
TEST_F(LibraryDesign, ADiscsDeleteQuestionShowsTheWarningThenItsTracks)
{
    const std::string dir = own_folder("orion-design-disc");
    const std::string roms = dir + "/roms";
    ASSERT_TRUE(hui::save::ensure_directory(roms));
    library_.state_dir = dir;
    std::string sheet;
    for (int track = 1; track <= 7; ++track)
    {
        const std::string name = "Doomed (Track " + std::to_string(track) + ").bin";
        ASSERT_TRUE(hui::save::write_atomic(roms + "/" + name, "track").empty());
        sheet += "FILE \"" + name + "\" BINARY\n  TRACK 0" + std::to_string(track) +
                 " MODE2/2352\n    INDEX 01 00:00:00\n";
    }
    ASSERT_TRUE(hui::save::write_atomic(roms + "/Doomed.cue", sheet).empty());
    const std::string sheet_path = roms + "/Doomed.cue";
    auto design = with_games({sheet_path});
    to_emulators(*design);
    ask_to_delete(*design);

    // The question's lines: the dialog is drawn over everything, so its
    // texts are the last, its title, then its body down to the answers.
    const std::vector<std::string> all = said(*design);
    const auto title = std::find(all.begin(), all.end(), "Delete Doomed?");
    const auto answers = std::find(all.begin(), all.end(), "Cancel");
    ASSERT_NE(title, all.end());
    ASSERT_NE(answers, all.end());
    ASSERT_LT(title, answers);
    const std::vector<std::string> lines(title + 1, answers);
    ASSERT_GE(lines.size(), 4u);
    EXPECT_EQ(lines[0], "Its game files are erased for good.");
    EXPECT_EQ(lines[1], "This cannot be undone.");
    // Then the sheet, all of its path: on one line, or over as many as its
    // folder needs (the one the tests are given may lie deep).
    std::size_t at = 2;
    std::string path;
    while (at < lines.size() && path.size() < sheet_path.size())
        path += lines[at++];
    EXPECT_EQ(path, sheet_path);
    // Then its tracks, five and a line that says there are more; where the
    // path left the dialog no room for all that, its last line says so.
    std::vector<std::string> wanted(lines.begin(), lines.begin() + static_cast<long>(at));
    for (int track = 1; track <= 5; ++track)
        wanted.push_back("Doomed (Track " + std::to_string(track) + ").bin");
    wanted.emplace_back("…");
    const bool fits = wanted.size() <= static_cast<std::size_t>(hui::orion::kQuestionLines);
    if (!fits)
    {
        wanted.resize(static_cast<std::size_t>(hui::orion::kQuestionLines));
        wanted.back() += "...";
    }
    EXPECT_EQ(lines, wanted);
    EXPECT_EQ(cut_in_question(*design, "Delete Doomed?"), fits ? "" : wanted.back());
    EXPECT_FALSE(says(*design, "Doomed (Track 6).bin"));
    EXPECT_EQ(*(answers + 1), "Hold Cross to delete");
    expect_drawable(*design);
}

// Ticked games are asked about together: how many, what happens to them and
// that it cannot be undone, then their names; and the button says how far
// the hold has come without ever being cut.
TEST_F(LibraryDesign, TickedGamesAreNamedLastInTheirDeleteQuestion)
{
    const std::string dir = own_folder("orion-design-delete-ticked");
    const std::string roms = dir + "/roms";
    ASSERT_TRUE(hui::save::ensure_directory(roms));
    library_.state_dir = dir;
    for (const char *name : {"Kiln", "Reef"})
        ASSERT_TRUE(hui::save::write_atomic(roms + "/" + name + ".gba", "rom").empty());
    auto design = with_games({roms + "/Kiln.gba", roms + "/Reef.gba"});
    to_emulators(*design);
    ask_to_delete_all(*design);

    const std::vector<int> places =
        places_of(*design, {"Delete 2 titles?", "This cannot be undone.", "Kiln, Reef", "Cancel",
                            "Hold Cross to delete"});
    for (std::size_t i = 0; i < places.size(); ++i)
    {
        EXPECT_GE(places[i], 0) << "text " << i << " is not on screen";
        if (i > 0)
            EXPECT_GT(places[i], places[i - 1]) << "text " << i << " comes too early";
    }
    EXPECT_EQ(cut_in_question(*design, "Delete 2 titles?"), "");

    // Onto Delete and Cross held for a third of the time: the button counts.
    send(*design, nav(Direction::right));
    send(*design, press(hui::Action::confirm), 0.0f);
    hui::InputFrame held = idle();
    held.held = hui::action_bit(hui::Action::confirm);
    for (int frame = 0; frame < 30; ++frame)
        send(*design, held, 0.0f);
    bool counting = false;
    for (const std::string &text : said(*design))
        counting = counting || (text.rfind("Keep holding… ", 0) == 0 && text.back() == '%');
    EXPECT_TRUE(counting);
    EXPECT_FALSE(says(*design, "Hold Cross to delete"));
    EXPECT_EQ(cut_in_question(*design, "Delete 2 titles?"), "");
    // Let go: nothing is deleted, and the button asks again.
    send(*design, idle());
    EXPECT_TRUE(says(*design, "Hold Cross to delete"));
    EXPECT_TRUE(std::filesystem::exists(roms + "/Kiln.gba"));
    EXPECT_TRUE(std::filesystem::exists(roms + "/Reef.gba"));
}

// "Hold Cross to delete" beside Cancel has 300 pixels. German and Hungarian
// need more, and so does the Pixel theme's face in any language: there the
// answers go one under the other, and both are read whole.
TEST_F(LibraryDesign, TheDeleteQuestionsAnswersAreWholeInEveryLookAndLanguage)
{
    library_.themes_dir = std::string(HUI_SOURCE_DIR) + "/assets/themes";
    for (const char *look : {"orion", "pixel"})
    {
        for (const char *language : {"", "de", "hu", "es"})
        {
            const std::string where = std::string(look) + ", " + language;
            const std::string dir = own_folder("orion-design-delete-languages");
            const std::string roms = dir + "/roms";
            ASSERT_TRUE(hui::save::ensure_directory(roms));
            for (const char *name : {"Kiln", "Reef"})
                ASSERT_TRUE(hui::save::write_atomic(roms + "/" + name + ".gba", "rom").empty());
            ASSERT_TRUE(hui::save::write_atomic(dir + "/theme.json",
                                                std::string("{\"base\": \"") + look + "\"}")
                            .empty());
            hui::orion::LibraryPrefs prefs;
            prefs.language = language;
            ASSERT_TRUE(hui::orion::save_prefs(dir, prefs));
            library_.state_dir = dir;
            auto design = with_games({roms + "/Kiln.gba", roms + "/Reef.gba"});
            const bool translated = std::string(language) != "";
            ASSERT_EQ(hui::i18n::current() != nullptr, translated) << where;
            EXPECT_EQ(hui::i18n::tr("Cancel") != "Cancel", translated) << where;

            to_emulators(*design);
            ask_to_delete_all(*design);
            const std::string title =
                hui::i18n::plural(2, "Delete {0} title?", "Delete {0} titles?");
            EXPECT_TRUE(says(*design, hui::i18n::tr("Cancel"))) << where;
            EXPECT_TRUE(says(*design, hui::orion::delete_label(0.0f)))
                << where << ": " << hui::orion::delete_label(0.0f);
            EXPECT_EQ(cut_in_question(*design, title), "") << where;

            // The same while Cross is held on Delete, wherever Delete is.
            send(*design, nav(Direction::right));
            send(*design, nav(Direction::down));
            send(*design, press(hui::Action::confirm), 0.0f);
            hui::InputFrame held = idle();
            held.held = hui::action_bit(hui::Action::confirm);
            for (int frame = 0; frame < 30; ++frame)
                send(*design, held, 0.0f);
            EXPECT_FALSE(says(*design, hui::orion::delete_label(0.0f))) << where;
            EXPECT_EQ(cut_in_question(*design, title), "") << where;
            send(*design, idle());
            EXPECT_TRUE(std::filesystem::exists(roms + "/Kiln.gba")) << where;
            design.reset();
            hui::i18n::use(nullptr);
        }
    }
}

// A question asked before ORION has drawn a frame is already laid out as it
// will be drawn: in the Pixel look Delete is under Cancel from the start, so
// down reaches it, as right does in ORION's own look. A dialog that learned
// its fonts only from its first picture took the first press for a row's.
TEST_F(LibraryDesign, TheDeleteQuestionIsLaidOutBeforeItIsFirstDrawn)
{
    library_.themes_dir = std::string(HUI_SOURCE_DIR) + "/assets/themes";
    for (const char *look : {"orion", "pixel"})
    {
        const bool under = std::string(look) == "pixel";
        const std::string dir = own_folder("orion-design-delete-undrawn");
        const std::string roms = dir + "/roms";
        ASSERT_TRUE(hui::save::ensure_directory(roms));
        for (const char *name : {"Kiln", "Reef"})
            ASSERT_TRUE(hui::save::write_atomic(roms + "/" + name + ".gba", "rom").empty());
        ASSERT_TRUE(hui::save::write_atomic(dir + "/theme.json",
                                            std::string("{\"base\": \"") + look + "\"}")
                        .empty());
        library_.state_dir = dir;
        auto design = with_games({roms + "/Kiln.gba", roms + "/Reef.gba"});
        to_emulators(*design);
        ask_to_delete_all(*design);
        send(*design, nav(under ? Direction::down : Direction::right));
        send(*design, press(hui::Action::confirm), 0.0f);
        hui::InputFrame held = idle();
        held.held = hui::action_bit(hui::Action::confirm);
        for (int frame = 0; frame < 30; ++frame)
            send(*design, held, 0.0f);
        // Cross is held on Delete: its button counts. Had that one press
        // not led there, Cross on Cancel would have closed the question.
        bool counting = false;
        for (const std::string &text : said(*design))
            counting = counting || (text.rfind("Keep holding… ", 0) == 0 && text.back() == '%');
        EXPECT_TRUE(counting) << look;
        send(*design, idle());
        EXPECT_TRUE(std::filesystem::exists(roms + "/Kiln.gba")) << look;
    }
}

// The launch helper removes a game while ORION is closed and leaves word in
// ORION's folder: a delete takes the title off every tab, a home-screen
// removal puts it on Hidden, and the word is read once.
TEST_F(LibraryDesign, AHelperRemovalIsAppliedWhenOrionOpens)
{
    const std::string dir = ::testing::TempDir() + "orion-design-removed";
    ASSERT_TRUE(hui::save::ensure_directory(dir));
    std::remove((dir + "/library.json").c_str());
    library_.state_dir = dir;
    library_.self_path = dir;
    ASSERT_TRUE(
        hui::save::write_atomic(dir + "/remove-result.txt", "erase 1 PPSA90101\t\n").empty());
    auto design = with_fixture();
    EXPECT_FALSE(std::filesystem::exists(dir + "/remove-result.txt"));
    // All holds six titles now: five steps right, then the edge.
    for (int i = 0; i < 5; ++i)
        send(*design, nav(Direction::right));
    send(*design, nav(Direction::right));
    EXPECT_TRUE(played(Cue::error));

    ASSERT_TRUE(
        hui::save::write_atomic(dir + "/remove-result.txt", "home 1 PPSA90103\t\n").empty());
    auto again = hui::concepts::make_library(context_);
    const hui::orion::LibraryPrefs prefs = hui::orion::load_prefs(dir);
    ASSERT_EQ(prefs.hidden_titles.size(), 1u);
    EXPECT_EQ(prefs.hidden_titles.ids().front(), "PPSA90103");

    // A failure changes nothing.
    ASSERT_TRUE(hui::save::write_atomic(dir + "/remove-result.txt",
                                        "erase 0 PPSA90104\tShadowMountPlus said no\n")
                    .empty());
    auto third = hui::concepts::make_library(context_);
    EXPECT_EQ(hui::orion::load_prefs(dir).hidden_titles.size(), 1u);
    expect_drawable(*third);
}

TEST_F(LibraryDesign, LaunchSaysWhatHappenedAndLogsIt)
{
    const std::string dir = ::testing::TempDir() + "orion-design-launch";
    ASSERT_TRUE(hui::save::ensure_directory(dir));
    std::remove((dir + "/launch.txt").c_str());
    library_.state_dir = dir;
    auto design = with_fixture();
    // Cross launches: on a PC there is no helper to hand to, so nothing is
    // launched, the request is withdrawn and ORION stays open.
    send(*design, press(hui::Action::confirm));
    EXPECT_TRUE(played(Cue::error));
    expect_drawable(*design);
    std::string log;
    ASSERT_TRUE(hui::save::read_file(dir + "/launch.txt", &log));
    EXPECT_NE(log.find("PPSA90108"), std::string::npos);
    EXPECT_NE(log.find("not launched"), std::string::npos);
    std::string request;
    EXPECT_FALSE(hui::save::read_file(dir + "/launch-request.txt", &request));
    send(*design, idle(), 2.0f);
    EXPECT_FALSE(context_.exit_requested);
}

TEST_F(LibraryDesign, HoldingCircleClosesOrionButATapDoesNot)
{
    auto design = with_fixture();
    // A tap of Circle is the grid's back, nothing more.
    send(*design, press(hui::Action::back), 2.0f);
    EXPECT_FALSE(context_.exit_requested);
    // Held: the progress shows, then ORION asks to close.
    hui::InputFrame hold = press(hui::Action::back);
    send(*design, hold, 0.0f);
    hold.pressed = 0;
    for (int frame = 0; frame < 40; ++frame)
        send(*design, hold, 0.0f);
    EXPECT_FALSE(context_.exit_requested);
    expect_drawable(*design);
    for (int frame = 0; frame < 60; ++frame)
        send(*design, hold, 0.0f);
    EXPECT_TRUE(context_.exit_requested);
}

TEST_F(LibraryDesign, CircleHeldToCloseSettingsDoesNotCloseOrion)
{
    auto design = with_fixture();
    send(*design, press(hui::Action::r3));
    hui::InputFrame hold = press(hui::Action::back);
    send(*design, hold, 0.0f); // closes Settings
    hold.pressed = 0;
    for (int frame = 0; frame < 120; ++frame)
        send(*design, hold, 0.0f);
    EXPECT_FALSE(context_.exit_requested);
}

// The invented library plus the invented RetroArch: two systems, three games.
class LibraryWithRetroArch : public LibraryDesign
{
  protected:
    std::unique_ptr<hui::app::Concept> with_retroarch()
    {
        scan_with_retroarch();
        return hui::concepts::make_library(context_);
    }
    // The titles only, for a test that changes them before the design is made.
    void scan_with_retroarch()
    {
        const std::string base = std::string(HUI_SOURCE_DIR) + "/tests/fixtures";
        hui::library::ScanOptions options;
        options.roots = {base + "/library/homebrew", base + "/retroarch/homebrew"};
        options.icon_cache = base + "/library/icon-cache";
        library_.titles = hui::library::scan(options);
        for (const hui::library::Title &title : std::vector<hui::library::Title>(library_.titles))
        {
            if (hui::library::is_retroarch(title))
                library_.emulator = hui::library::scan_retroarch(title, &library_.titles);
        }
        library_.scanned = true;
    }
    // The places in Library::titles of a system's games.
    std::vector<int> games_of(const std::string &system) const
    {
        std::vector<int> places;
        for (std::size_t i = 0; i < library_.titles.size(); ++i)
        {
            if (library_.titles[i].system == system)
                places.push_back(static_cast<int>(i));
        }
        return places;
    }
    // The ids a design asked covers for since the last call, in order.
    std::vector<std::string> take_wanted()
    {
        std::vector<std::string> wanted = std::exchange(context_.wanted_icons, {});
        std::sort(wanted.begin(), wanted.end());
        return wanted;
    }
    std::vector<std::string> ids_of(const std::vector<int> &places) const
    {
        std::vector<std::string> ids;
        for (const int place : places)
            ids.push_back(library_.titles[static_cast<std::size_t>(place)].id);
        std::sort(ids.begin(), ids.end());
        return ids;
    }
};

constexpr const char *kDs = "Nintendo - Nintendo DS";
constexpr const char *kGba = "Nintendo - Game Boy Advance";

// What the design tells the app about games' covers (app::Context, for
// library::Pictures): which games are in view, on every frame, so that their
// covers stay whatever else is let go; and which covers it wants, each once,
// and again when the app says that it let covers go.
TEST_F(LibraryWithRetroArch, SaysWhichCoversAreInViewAndAsksForEachOnce)
{
    scan_with_retroarch();
    for (hui::library::Title &title : library_.titles)
    {
        if (title.is_rom())
            title.icon = "/covers/" + title.id + ".png";
    }
    const std::vector<int> ds = games_of(kDs);
    const std::vector<int> gba = games_of(kGba);
    ASSERT_EQ(ds.size(), 1u);
    ASSERT_EQ(gba.size(), 2u);
    auto design = hui::concepts::make_library(context_);
    // All: no game for an emulator is on it.
    send(*design, hui::InputFrame());
    EXPECT_TRUE(context_.covers_in_view.empty());
    EXPECT_TRUE(take_wanted().empty());
    // Emulators, which opens on DS.
    for (int i = 0; i < 5; ++i)
        send(*design, press(hui::Action::page_next));
    EXPECT_EQ(context_.covers_in_view, ds);
    EXPECT_EQ(take_wanted(), ids_of(ds));
    // In view on every frame, asked for once.
    send(*design, hui::InputFrame());
    EXPECT_EQ(context_.covers_in_view, ds);
    EXPECT_TRUE(take_wanted().empty());
    // The app let covers go: asked for again, once.
    ++library_.covers_let_go;
    send(*design, hui::InputFrame());
    EXPECT_EQ(take_wanted(), ids_of(ds));
    send(*design, hui::InputFrame());
    EXPECT_TRUE(take_wanted().empty());
    // One that is there is not asked for.
    library_.titles[static_cast<std::size_t>(ds[0])].texture = 4242;
    ++library_.covers_let_go;
    send(*design, hui::InputFrame());
    EXPECT_TRUE(take_wanted().empty());
    EXPECT_EQ(context_.covers_in_view, ds);
    // R2: GBA, and its two games.
    send(*design, press(hui::Action::jump_next));
    EXPECT_EQ(context_.covers_in_view, gba);
    EXPECT_EQ(take_wanted(), ids_of(gba));
    // Another picture for a game in view is asked for as a new one.
    library_.titles[static_cast<std::size_t>(gba[0])].icon = "/covers/another.png";
    send(*design, hui::InputFrame());
    EXPECT_EQ(take_wanted(), ids_of({gba[0]}));
    // Back on All nothing of them is in view.
    for (int i = 0; i < 5; ++i)
        send(*design, press(hui::Action::page_prev));
    EXPECT_TRUE(context_.covers_in_view.empty());
    EXPECT_TRUE(take_wanted().empty());
}

// Tall covers make the grid a column wider. The covers in view are counted in
// rows of that width: counted in the usual seven, the first cover of the row
// above the focus was left out with the focus at the end of some rows, and its
// card stayed empty.
TEST_F(LibraryWithRetroArch, CoversInViewAreCountedInRowsOfTheGridsOwnWidth)
{
    scan_with_retroarch();
    const std::vector<int> found = games_of(kGba);
    ASSERT_FALSE(found.empty());
    const hui::library::Title sample = library_.titles[static_cast<std::size_t>(found[0])];
    std::erase_if(library_.titles,
                  [](const hui::library::Title &title) { return title.system == kGba; });
    // Seventy GBA games with tall covers, named in their order.
    for (int i = 0; i < 70; ++i)
    {
        hui::library::Title game = sample;
        game.id = "tall-" + std::to_string(10 + i);
        game.name = "Tall game " + std::to_string(10 + i);
        game.rom = sample.rom + "." + std::to_string(10 + i);
        game.path = game.rom;
        game.icon_width = 5;
        game.icon_height = 7;
        library_.titles.push_back(game);
    }
    const std::vector<int> gba = games_of(kGba);
    ASSERT_EQ(gba.size(), 70u);
    auto design = hui::concepts::make_library(context_);
    for (int i = 0; i < 5; ++i)
        send(*design, press(hui::Action::page_next));
    send(*design, press(hui::Action::jump_next));
    // Eight in a row: seven rows down and seven games along is the 64th,
    // the last of its row.
    for (int i = 0; i < 7; ++i)
    {
        send(*design, nav(Direction::down));
        EXPECT_TRUE(played(Cue::focus)) << i;
    }
    for (int i = 0; i < 7; ++i)
    {
        send(*design, nav(Direction::right));
        EXPECT_TRUE(played(Cue::focus)) << i;
    }
    // From two rows above the focus's row to the end of the shelf.
    const std::vector<int> expected(gba.begin() + 40, gba.end());
    EXPECT_EQ(context_.covers_in_view, expected);
}

TEST_F(LibraryWithRetroArch, TheSystemsShareTheEmulatorsTab)
{
    auto design = with_retroarch();
    ASSERT_EQ(library_.emulator.systems.size(), 2u);
    // All, Games, Homebrew, Media, Favourites, Emulators: DS first under it.
    for (int i = 0; i < 5; ++i)
        send(*design, press(hui::Action::page_next));
    send(*design, nav(Direction::right));
    EXPECT_TRUE(played(Cue::error)); // DS holds one game
    // R2: GBA, which holds two.
    send(*design, press(hui::Action::jump_next));
    send(*design, nav(Direction::right));
    EXPECT_TRUE(played(Cue::focus));
    expect_drawable(*design);
    // Past GBA there is no system, and past Emulators no tab.
    send(*design, press(hui::Action::jump_next));
    EXPECT_TRUE(played(Cue::error));
    send(*design, press(hui::Action::page_next));
    EXPECT_TRUE(played(Cue::error));
}

TEST_F(LibraryWithRetroArch, EachSystemGetsATabOfItsGames)
{
    const std::string dir = ::testing::TempDir() + "orion-design-ungrouped";
    ASSERT_TRUE(hui::save::ensure_directory(dir));
    hui::orion::LibraryPrefs prefs;
    prefs.group_systems = false;
    ASSERT_TRUE(hui::orion::save_prefs(dir, prefs));
    library_.state_dir = dir;
    auto design = with_retroarch();
    ASSERT_EQ(library_.emulator.systems.size(), 2u);
    // All, Games, Homebrew, Media, Favourites, DS, GBA: GBA holds two games.
    for (int i = 0; i < 6; ++i)
        send(*design, press(hui::Action::page_next));
    send(*design, nav(Direction::right));
    EXPECT_TRUE(played(Cue::focus));
    send(*design, nav(Direction::right));
    EXPECT_TRUE(played(Cue::error));
    expect_drawable(*design);
    // Past GBA there is nothing.
    send(*design, press(hui::Action::page_next));
    EXPECT_TRUE(played(Cue::error));
}

TEST_F(LibraryWithRetroArch, TheConsoleShelvesStayFreeOfRoms)
{
    auto design = with_retroarch();
    // Games: the four invented games, not the three ROMs.
    send(*design, press(hui::Action::page_next));
    for (int i = 0; i < 3; ++i)
    {
        send(*design, nav(Direction::right));
        EXPECT_TRUE(played(Cue::focus)) << i;
    }
    send(*design, nav(Direction::right));
    EXPECT_TRUE(played(Cue::error));
}

TEST_F(LibraryWithRetroArch, TurningASystemOffTakesItsTabAway)
{
    const std::string dir = ::testing::TempDir() + "orion-design-systems";
    ASSERT_TRUE(hui::save::ensure_directory(dir));
    hui::orion::LibraryPrefs prefs;
    prefs.set_system_enabled("Nintendo - Game Boy Advance", false);
    ASSERT_TRUE(hui::orion::save_prefs(dir, prefs));
    library_.state_dir = dir;
    auto design = with_retroarch();
    for (int i = 0; i < 5; ++i)
        send(*design, press(hui::Action::page_next)); // ... to DS
    send(*design, press(hui::Action::page_next));
    EXPECT_TRUE(played(Cue::error)); // no GBA after DS
}

TEST_F(LibraryWithRetroArch, LaunchingARomNamesTheCoreAndTheGame)
{
    const std::string dir = ::testing::TempDir() + "orion-design-rom-launch";
    ASSERT_TRUE(hui::save::ensure_directory(dir));
    std::remove((dir + "/launch.txt").c_str());
    std::remove((dir + "/library.json").c_str()); // no emulator chosen from an earlier run
    library_.state_dir = dir;
    auto design = with_retroarch();
    // Emulators, then R2 from DS to GBA.
    for (int i = 0; i < 5; ++i)
        send(*design, press(hui::Action::page_next));
    send(*design, press(hui::Action::jump_next));
    // Two cores play GBA: the first start asks which, and starts nothing yet.
    send(*design, press(hui::Action::confirm));
    EXPECT_FALSE(std::filesystem::exists(dir + "/launch.txt"));
    expect_drawable(*design);
    send(*design, press(hui::Action::confirm)); // the first core
    std::string log;
    ASSERT_TRUE(hui::save::read_file(dir + "/launch.txt", &log));
    EXPECT_NE(log.find("Comet Post"), std::string::npos); // first by name on GBA
    EXPECT_NE(log.find("not on a console"), std::string::npos);
    // Kept: the next start goes straight on.
    EXPECT_FALSE(hui::orion::load_prefs(dir).game_players.empty());
    std::remove((dir + "/launch.txt").c_str());
    send(*design, press(hui::Action::confirm), 7.0f);
    EXPECT_TRUE(std::filesystem::exists(dir + "/launch.txt"));
    expect_drawable(*design);
}

TEST_F(LibraryDesign, ItStartsOnAllWhenAskedNotToRemember)
{
    const std::string dir = ::testing::TempDir() + "orion-design-noreopen";
    ASSERT_TRUE(hui::save::ensure_directory(dir));
    hui::orion::LibraryPrefs prefs;
    prefs.last_tab = "media";
    prefs.reopen_last_tab = false;
    ASSERT_TRUE(hui::orion::save_prefs(dir, prefs));
    library_.state_dir = dir;
    auto design = with_fixture();
    // All has seven titles in a row, so right moves.
    send(*design, nav(Direction::right));
    EXPECT_TRUE(played(Cue::focus));
}

TEST_F(LibraryDesign, TriangleOpensTheKeyboardAndCircleClosesIt)
{
    auto design = with_fixture();
    send(*design, press(hui::Action::north));
    EXPECT_TRUE(played(Cue::modal_open));
    expect_drawable(*design);
    // Confirm types the focused key, "1"; the search matches IDs as well as
    // names, so the titles whose ID holds a 1 remain.
    send(*design, press(hui::Action::confirm));
    expect_drawable(*design);
    send(*design, press(hui::Action::back));
    EXPECT_TRUE(played(Cue::modal_close));
    // With the keyboard closed, Circle clears the search; a second Circle has
    // nothing to clear and is the grid's ordinary back.
    send(*design, press(hui::Action::back));
    EXPECT_TRUE(played(Cue::erase));
    send(*design, press(hui::Action::back));
    EXPECT_FALSE(played(Cue::erase));
    send(*design, nav(Direction::right));
    EXPECT_TRUE(played(Cue::focus));
}

TEST_F(LibraryDesign, AnEmptyLibraryShowsWhereItLookedAndIgnoresInput)
{
    library_.scanned = true;
    auto design = hui::concepts::make_library(context_);
    send(*design, nav(Direction::right));
    EXPECT_TRUE(last_cues_.empty());
    expect_drawable(*design);
}

} // namespace
