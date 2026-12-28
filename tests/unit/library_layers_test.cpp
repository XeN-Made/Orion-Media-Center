// ORION Media Center - Tests: what lies over the library, and which of it the buttons act on.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library_scenes.hpp"

#include "core/save_file.hpp"
#include "library/favourites.hpp"
#include "orion/prefs.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <functional>
#include <string>
#include <vector>

namespace
{

using hui::Action;
using hui::Direction;
using hui::audio::Cue;

constexpr const char *kNoJobs = "Nothing is installing or downloading"; // Activity, empty

class LibraryLayers : public hui::testing::LibraryScenes
{
  protected:
    using Design = hui::app::Concept;
    // Something that opens over the library, or a way of its buttons: how a
    // player gets there, and what is on screen only while it is there.
    struct Place
    {
        const char *name;
        const char *says;
        std::function<void(Design &)> open;
    };

    // Pocket Cinema was played for a minute, long ago: it is all there is on
    // the Continue playing row.
    void played_once()
    {
        ASSERT_TRUE(
            hui::save::write_atomic(dir_ + "/play-log.txt", "1000 1060 PPSA90102\n").empty());
    }
};

// Circle held on the library closes ORION. Held to shut what lies over the
// library, or to end a way of its buttons, it does that and nothing more,
// however long it is held; the next time it is held, it closes ORION.
TEST_F(LibraryLayers, CircleHeldShutsWhatIsOpenAndNoMore)
{
    const std::vector<Place> places = {
        {"Settings", "Sections", [this](Design &design) { send(design, press(Action::r3)); }},
        {"Details", "Play history", [this](Design &design) { choose(design, "Details…"); }},
        {"Activity", kNoJobs, [this](Design &design) { send(design, press(Action::l3)); }},
        {"a title's menu", "Rename…",
         [this](Design &design) { send(design, press(Action::menu)); }},
        {"a question", "Hold Cross to delete",
         [this](Design &design)
         {
             to_emulators(design);
             choose(design, "Remove…");
             pick(design, "Delete the game file…");
         }},
        {"the search", "Search titles or IDs",
         [this](Design &design) { send(design, press(Action::north)); }},
        {"the sort list", "Recently added",
         [this](Design &design)
         {
             send(design, nav(Direction::up));
             send(design, press(Action::confirm));
         }},
        {"the view list", "Cases",
         [this](Design &design)
         {
             send(design, nav(Direction::up));
             send(design, nav(Direction::left));
             send(design, press(Action::confirm));
         }},
        {"an opened case", "Close",
         [this](Design &design)
         {
             to_emulators(design);
             choose(design, "Open case");
         }},
        {"ticking titles", "Tick", [this](Design &design) { choose(design, "Select several…"); }},
        {"moving a title", "Put back",
         [this](Design &design) { choose(design, "Move within this tab"); }},
    };
    for (const Place &place : places)
    {
        SCOPED_TRACE(place.name);
        context_.exit_requested = false;
        auto design = show();
        ASSERT_FALSE(says(*design, place.says)) << screen(*design);
        place.open(*design);
        ASSERT_TRUE(says(*design, place.says)) << screen(*design);
        hold_circle(*design);
        EXPECT_FALSE(context_.exit_requested);
        EXPECT_FALSE(says(*design, place.says)) << screen(*design);
        hold_circle(*design);
        EXPECT_TRUE(context_.exit_requested);
    }
}

// What is a place on the library itself is no reason to hold Circle twice:
// the pickers over the covers, a search, a case turned round.
TEST_F(LibraryLayers, CircleHeldOnTheLibraryClosesOrionWhereverTheFocusIs)
{
    const std::vector<Place> places = {
        {"the covers", "", [](Design &) {}},
        {"the pickers", "", [this](Design &design) { send(design, nav(Direction::up)); }},
        {"a search", "",
         [this](Design &design)
         {
             send(design, press(Action::north));
             type(design, "a");
             done(design);
         }},
    };
    for (const Place &place : places)
    {
        SCOPED_TRACE(place.name);
        context_.exit_requested = false;
        auto design = show();
        place.open(*design);
        hold_circle(*design);
        EXPECT_TRUE(context_.exit_requested);
    }
}

// Activity (L3) opens over the screen that is open, and it has the buttons
// as long as it is there: under the setup it could not be seen, and nothing
// that was seen did anything.
TEST_F(LibraryLayers, ActivityLiesOverTheScreenItIsOpenedOn)
{
    const std::vector<Place> places = {
        {"Settings", "Sections", [this](Design &design) { send(design, press(Action::r3)); }},
        {"Details", "Play history", [this](Design &design) { choose(design, "Details…"); }},
        {"the setup", "Set up ORION", [](Design &) {}}, // opens by itself
    };
    for (const Place &place : places)
    {
        SCOPED_TRACE(place.name);
        library_.offer_setup = place.name == std::string("the setup");
        hui::orion::LibraryPrefs prefs;
        prefs.setup_done = !library_.offer_setup;
        auto design = show(prefs);
        send(*design, idle(), 1.0f);
        place.open(*design);
        ASSERT_TRUE(says(*design, place.says)) << screen(*design);
        send(*design, press(Action::l3));
        EXPECT_GT(height(*design, kNoJobs), height(*design, place.says)) << screen(*design);
        send(*design, press(Action::back));
        EXPECT_FALSE(says(*design, kNoJobs)) << screen(*design);
        EXPECT_TRUE(says(*design, place.says)) << screen(*design);
    }
}

// A menu asks for a choice, as a question does: L3 opens nothing behind it,
// where its buttons went.
TEST_F(LibraryLayers, NothingOpensBehindAMenuOrAQuestion)
{
    auto design = show();
    to_emulators(*design);
    send(*design, press(Action::menu));
    send(*design, press(Action::l3));
    EXPECT_FALSE(says(*design, kNoJobs)) << screen(*design);
    pick(*design, "Remove…");
    pick(*design, "Delete the game file…");
    ASSERT_TRUE(says(*design, "Hold Cross to delete")) << screen(*design);
    send(*design, press(Action::l3));
    EXPECT_FALSE(says(*design, kNoJobs)) << screen(*design);
    send(*design, press(Action::back));
    EXPECT_FALSE(says(*design, "Hold Cross to delete")) << screen(*design);
}

// While titles are ticked, the buttons do what the hints say wherever the
// focus is. On the Continue playing row Cross started the game, and Circle
// did nothing there.
TEST_F(LibraryLayers, TheContinueRowsTitlesAreTickedToo)
{
    played_once();
    auto design = show();
    ASSERT_TRUE(says(*design, "Continue playing")) << screen(*design);
    choose(*design, "Select several…"); // Ciel Ouvert
    send(*design, nav(Direction::up));  // onto the row
    send(*design, press(Action::confirm));
    EXPECT_TRUE(played(Cue::toggle));
    send(*design, press(Action::menu));
    EXPECT_TRUE(says(*design, "2 titles ticked")) << screen(*design);
    pick(*design, "Add to Favourites");
    std::vector<std::string> starred = hui::library::load_favourites(dir_);
    std::sort(starred.begin(), starred.end());
    EXPECT_EQ(starred, (std::vector<std::string>{"PPSA90102", "PPSA90108"}));

    // Select several… from the row itself, ticked and unticked there.
    send(*design, idle(), 1.0f);
    choose(*design, "Select several…"); // Pocket Cinema
    ASSERT_TRUE(says(*design, "Tick")) << screen(*design);
    send(*design, press(Action::confirm));
    EXPECT_TRUE(played(Cue::toggle));
    send(*design, press(Action::menu));
    EXPECT_TRUE(says(*design, "Tick titles with Cross first")) << screen(*design);
    send(*design, press(Action::back));
    EXPECT_FALSE(says(*design, "Tick")) << screen(*design);
}

// A tab with nothing in it, reached while titles are ticked: Circle is done
// there as well, and Options acts on what was ticked elsewhere.
TEST_F(LibraryLayers, TicksAreActedOnFromAnEmptyTab)
{
    auto design = show();
    choose(*design, "Select several…");
    for (int i = 0; i < 4; ++i) // Games, Homebrew, Media, Favourites
        send(*design, press(Action::page_next));
    ASSERT_EQ(saved().last_tab, "favourites");
    ASSERT_TRUE(says(*design, "Tick")) << screen(*design);
    send(*design, press(Action::west)); // nothing to tick
    send(*design, press(Action::confirm));
    send(*design, press(Action::menu));
    EXPECT_FALSE(says(*design, "Sections")) << screen(*design); // not Settings
    EXPECT_TRUE(says(*design, "1 title ticked")) << screen(*design);
    expect_drawable(*design);
    pick(*design, "Add to Favourites");
    EXPECT_EQ(hui::library::load_favourites(dir_), (std::vector<std::string>{"PPSA90108"}));

    // Ticked again and let go of in another empty tab: Hidden has none.
    choose(*design, "Select several…");
    send(*design, press(Action::west)); // the one title there: unticked
    send(*design, press(Action::back));
    EXPECT_FALSE(says(*design, "Tick")) << screen(*design);
}

// A title is moved within one tab: until it is put down, nothing else is
// opened. The tab gone to got the order of the one left as Circle put the
// title back, and lost its own.
TEST_F(LibraryLayers, ATitleBeingMovedKeepsToItsTab)
{
    const std::vector<std::string> own = {"PPSA90103", "PPSA90108"};
    hui::orion::LibraryPrefs prefs;
    prefs.set_title_order("games", own);
    prefs.set_tab_sort("games", "custom");
    for (const Action other : {Action::page_next, Action::jump_next, Action::north, Action::r3})
    {
        SCOPED_TRACE(static_cast<int>(other));
        auto design = show(prefs);
        choose(*design, "Move within this tab");
        send(*design, nav(Direction::right));
        send(*design, press(other));
        EXPECT_TRUE(says(*design, "Put back")) << screen(*design);
        EXPECT_FALSE(says(*design, "Sections")) << screen(*design);
        EXPECT_FALSE(says(*design, "Search titles or IDs")) << screen(*design);
        send(*design, press(Action::back));
        EXPECT_FALSE(says(*design, "Put back")) << screen(*design);
        const hui::orion::LibraryPrefs now = saved();
        ASSERT_NE(now.title_order("games"), nullptr);
        EXPECT_EQ(*now.title_order("games"), own);
        EXPECT_EQ(now.tab_sort("games"), "custom");
        EXPECT_EQ(now.tab_sort("all"), "");
    }
}

} // namespace
