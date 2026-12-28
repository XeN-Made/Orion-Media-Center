// ORION Media Center - Tests: the library in the full screen view, played with a controller.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library_scenes.hpp"

#include "orion/prefs.hpp"
#include "stand_in_console.hpp"
#include "ui/theme.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{

using hui::Action;
using hui::Direction;
using hui::audio::Cue;
using hui::testing::LibraryScenes;

constexpr const char *kHowToLeave = "Full screen. Press the touchpad to leave";
constexpr const char *kHeading = "ORION MEDIA CENTER"; // over the library, but not in this view

class LibraryFullScreen : public LibraryScenes
{
  protected:
    using Design = hui::app::Concept;
    using Names = std::vector<std::string>;

    // The one row of games on every tab; a tab's own view in full screen has
    // tests of its own (library_full_screen_views_test.cpp).
    static hui::orion::LibraryPrefs row_of_games()
    {
        hui::orion::LibraryPrefs prefs;
        prefs.full_screen_layout = "row";
        return prefs;
    }
    static hui::orion::LibraryPrefs full_screen()
    {
        hui::orion::LibraryPrefs prefs = row_of_games();
        prefs.full_screen = true;
        prefs.cases_3d = true;
        return prefs;
    }
    // The view, once it has come in and says who has the focus.
    std::unique_ptr<Design> open(const hui::orion::LibraryPrefs &prefs = full_screen())
    {
        auto design = show(prefs);
        send(*design, idle(), 1.0f);
        return design;
    }

    // The title in focus: its name stands beside its tile, under the small
    // ones.
    std::string beside_the_tile(const Design &design)
    {
        said(design); // draws it
        const hui::gfx::DrawList &list = frame_.overlay;
        for (std::size_t i = 0; i < list.kept_text().size(); ++i)
        {
            const auto &at = list.kept_text_at()[i];
            if (at.y > 290.0f && at.y < 430.0f && at.x > 200.0f)
                return list.kept_text()[i];
        }
        return {};
    }
    // The titles of the row from the one in focus on, as Right goes along it.
    Names from_here(Design &design, int count)
    {
        Names names;
        for (int i = 0; i < count; ++i)
        {
            names.push_back(beside_the_tile(design));
            if (i + 1 < count)
                send(design, nav(Direction::right));
        }
        return names;
    }
    void to_the_first(Design &design)
    {
        for (int i = 0; i < 12; ++i)
            send(design, nav(Direction::left), 0.0f);
        send(design, idle());
    }
    // A case stands at the right: sides of one, large, in the scene.
    bool a_case_stands(const Design &design)
    {
        said(design);
        const hui::gfx::DrawList &list = frame_.scene;
        for (const hui::gfx::Run &run : list.runs())
        {
            for (std::size_t i = 0; i < run.count; ++i)
            {
                const hui::gfx::Instance &one = list.instances()[run.first + i];
                const auto shape = static_cast<hui::gfx::Shape>(static_cast<int>(one.params[3]));
                if (shape == hui::gfx::Shape::quad && one.rect[0] > 1100.0f && one.rect[1] > 300.0f)
                    return true;
            }
        }
        return false;
    }
    // The left edge of the case that stands there.
    float left_edge(const Design &design)
    {
        said(design);
        float edge = hui::gfx::kVirtualWidth;
        for (const hui::gfx::Run &run : frame_.scene.runs())
        {
            for (std::size_t i = 0; i < run.count; ++i)
            {
                const hui::gfx::Instance &one = frame_.scene.instances()[run.first + i];
                if (static_cast<hui::gfx::Shape>(static_cast<int>(one.params[3])) ==
                        hui::gfx::Shape::quad &&
                    one.rect[1] > 300.0f)
                    edge = std::min(
                        {edge, one.rect[0], one.rect[2], one.border_color[0], one.border_color[2]});
            }
        }
        return edge;
    }
    // Where the line that starts like this is written; none where it is not.
    std::optional<Placed> line(const Design &design, std::string_view start)
    {
        for (const Placed &one : placed(design))
        {
            if (one.text.starts_with(start))
                return one;
        }
        return std::nullopt;
    }
};

// The touchpad turns the library into the view and back. It has the tabs, and
// what is in focus; the page's heading, the pickers and the row of buttons
// are not in it. How it is left is said as it opens, and no more once it is.
TEST_F(LibraryFullScreen, TheTouchpadTurnsItOnAndOff)
{
    auto design = show(row_of_games());
    send(*design, idle(), 1.0f);
    send(*design, nav(Direction::right));
    const std::string second = in_focus(*design);
    const char *const usual[] = {kHeading,    "Library", "Launch",
                                 "Favourite", "Search",  "Default (Grid)"};
    for (const char *text : usual)
        ASSERT_TRUE(says(*design, text)) << text << ": " << screen(*design);

    send(*design, press(Action::touch));
    EXPECT_TRUE(played(Cue::open));
    EXPECT_TRUE(saved().full_screen);
    EXPECT_TRUE(says(*design, kHowToLeave)) << screen(*design);
    for (const char *text : usual)
        EXPECT_FALSE(says(*design, text)) << text << ": " << screen(*design);
    for (const char *tab : {"All", "Games", "Homebrew", "Media", "Favourites", "Emulators"})
        EXPECT_TRUE(says(*design, tab)) << tab << ": " << screen(*design);
    EXPECT_EQ(beside_the_tile(*design), "Glyph Garden");
    EXPECT_EQ(in_focus(*design), second) << "the title in focus stays in focus";
    EXPECT_EQ(context_.backdrop_size, 1920) << "its picture is all there is to see";

    send(*design, press(Action::touch), 1.0f);
    EXPECT_TRUE(played(Cue::back));
    EXPECT_FALSE(saved().full_screen);
    EXPECT_FALSE(says(*design, kHowToLeave)) << screen(*design);
    for (const char *text : usual)
        EXPECT_TRUE(says(*design, text)) << text << ": " << screen(*design);
    EXPECT_EQ(in_focus(*design), second);
    EXPECT_EQ(context_.backdrop_size, 1280);
}

// The view has no pickers: one that had the focus as the view came up has it
// no more, there or in the library after it.
TEST_F(LibraryFullScreen, TheFocusIsOnTheRowWhereverItWas)
{
    auto design = show(row_of_games());
    send(*design, idle(), 1.0f);
    send(*design, nav(Direction::up)); // to the sort picker
    send(*design, press(Action::touch), 1.0f);
    send(*design, nav(Direction::right));
    EXPECT_EQ(beside_the_tile(*design), "Glyph Garden") << screen(*design);
    send(*design, press(Action::touch), 1.0f);
    send(*design, nav(Direction::right));
    EXPECT_EQ(in_focus(*design), "CUSA90106") << screen(*design);
}

// Leaving takes down the note that says how, and no other: one that came
// meanwhile can be read to its end in the library.
TEST_F(LibraryFullScreen, LeavingKeepsAnotherNote)
{
    constexpr const char *kHidden = "Ciel Ouvert is hidden";
    auto design = open();
    choose(*design, "Hide this title");
    std::optional<Placed> note = line(*design, kHidden);
    ASSERT_TRUE(note) << screen(*design);
    EXPECT_GT(note->y, 990.0f);
    send(*design, press(Action::touch), 1.0f);
    note = line(*design, kHidden);
    ASSERT_TRUE(note) << screen(*design);
    EXPECT_LT(note->y, 110.0f);
    EXPECT_GT(colour_of(*design, kHidden).a, 0.9f);
}

// It is there again at the next start, where Settings' switch turns it off
// under them.
TEST_F(LibraryFullScreen, ItOpensAsItWasLeftAndSettingsTurnItOff)
{
    constexpr const char *kSwitch = "Only your tabs and your games";
    auto design = open();
    EXPECT_FALSE(says(*design, kHeading));
    EXPECT_FALSE(says(*design, kHowToLeave)) << "said once, as it is turned on";
    EXPECT_EQ(beside_the_tile(*design), "Ciel Ouvert");
    press_setting(*design, kSwitch);
    EXPECT_FALSE(saved().full_screen);
    send(*design, press(Action::back), 1.0f);
    if (in_settings(*design))
        send(*design, press(Action::back), 1.0f); // from the rows to the sections first
    EXPECT_TRUE(says(*design, kHeading)) << screen(*design);
    press_setting(*design, kSwitch);
    EXPECT_TRUE(saved().full_screen);
}

// The tabs turn with their buttons from anywhere, and with left and right
// once the focus is on them; ORION opens on the last one.
TEST_F(LibraryFullScreen, TheTabsTurnWithTheirButtonsAndUnderTheFocus)
{
    auto design = open();
    send(*design, press(Action::page_next));
    EXPECT_TRUE(played(Cue::tab));
    EXPECT_EQ(saved().last_tab, "games");
    EXPECT_EQ(beside_the_tile(*design), "Lantern Row") << screen(*design);
    send(*design, nav(Direction::up));
    send(*design, nav(Direction::right));
    EXPECT_EQ(saved().last_tab, "homebrew");
    send(*design, nav(Direction::left));
    EXPECT_EQ(saved().last_tab, "games");
    send(*design, press(Action::page_prev));
    EXPECT_EQ(saved().last_tab, "all");

    // Emulators' systems have a line of their own, for L2 and R2, and for
    // the focus on its way to the tabs.
    to_emulators(*design);
    send(*design, idle(), 0.5f);
    for (const char *system : {"GBA", "SNES", "PS1"})
        EXPECT_TRUE(says(*design, system)) << system << ": " << screen(*design);
    EXPECT_EQ(beside_the_tile(*design), "Amber Vault");
    next_system(*design);
    EXPECT_EQ(beside_the_tile(*design), "Brass Meridian");
    send(*design, press(Action::back)); // the focus was left on the tabs
    send(*design, nav(Direction::up));
    send(*design, nav(Direction::right));
    EXPECT_EQ(beside_the_tile(*design), "Cinder Atlas") << screen(*design);
}

// Circle goes back to the row, and is spent on that however long it is held;
// held on the row it closes ORION, as everywhere in the library.
TEST_F(LibraryFullScreen, CircleHeldClosesOrionFromTheRowAlone)
{
    auto design = open();
    const int ways[][2] = {{1, 0}, {0, 1}}; // up to the tabs, down to the buttons
    for (const auto &[up, down] : ways)
    {
        send(*design, nav(up != 0 ? Direction::up : Direction::down));
        ASSERT_TRUE(played(Cue::focus));
        hold_circle(*design);
        EXPECT_FALSE(context_.exit_requested) << up << down;
        // It is on the row again: right goes to the next title.
        send(*design, nav(Direction::right));
        EXPECT_TRUE(played(Cue::focus));
        send(*design, nav(Direction::left));
        EXPECT_EQ(beside_the_tile(*design), "Ciel Ouvert");
    }
    hold_circle(*design);
    EXPECT_TRUE(context_.exit_requested);
}

// The lens at the top opens the search, as Triangle does. What was found has
// the focus then, and what was searched for stands beside the lens until
// Circle clears it.
TEST_F(LibraryFullScreen, WhatWasSearchedForStandsBesideTheLens)
{
    auto design = open();
    send(*design, nav(Direction::up));
    for (int i = 0; i < 6; ++i) // through the tabs, and past the last one
        send(*design, nav(Direction::right));
    listen();
    send(*design, press(Action::confirm));
    EXPECT_TRUE(heard(Cue::modal_open));
    // Only this system's games are searched: Emulators' first is the GBA.
    type(*design, "vault");
    send(*design, idle(), 0.5f);
    const std::optional<Placed> typed = line(*design, "“vault”");
    ASSERT_TRUE(typed) << screen(*design);
    EXPECT_LT(colour_of(*design, "Play").a, 0.05f) << "the keyboard is there";
    done(*design);
    send(*design, idle(), 1.0f);
    const std::optional<Placed> found = line(*design, "“vault”");
    ASSERT_TRUE(found) << screen(*design);
    EXPECT_LT(found->x, typed->x - 30.0f) << "it makes room for how it is cleared";
    EXPECT_GT(colour_of(*design, "Play").a, 0.9f);
    EXPECT_EQ(beside_the_tile(*design), "Amber Vault") << screen(*design);
    EXPECT_FALSE(says(*design, "Search")) << "the lens has the focus still";
    send(*design, press(Action::back));
    EXPECT_TRUE(played(Cue::erase));
    EXPECT_FALSE(says(*design, "“vault”")) << screen(*design);

    // Nothing found: that is said, and nothing can be started.
    send(*design, press(Action::north));
    type(*design, "zzz");
    done(*design);
    EXPECT_TRUE(says(*design, "Nothing matches “zzz”")) << screen(*design);
    EXPECT_FALSE(says(*design, "Play")) << screen(*design);
    EXPECT_EQ(beside_the_tile(*design), "");
    send(*design, press(Action::back));
    EXPECT_NE(beside_the_tile(*design), "");
}

// Titles are ticked and moved in it as in the library. The buttons do other
// things meanwhile, so they are named, and nothing can be started.
TEST_F(LibraryFullScreen, TitlesAreTickedAndMovedInIt)
{
    auto design = open();
    ASSERT_TRUE(says(*design, "Open")) << screen(*design);
    choose(*design, "Select several…");
    EXPECT_TRUE(shows(*design, "Cross ticks titles")) << screen(*design);
    for (const char *hint : {"Tick", "Tick all", "Actions", "Done"})
        EXPECT_TRUE(says(*design, hint)) << hint << ": " << screen(*design);
    EXPECT_FALSE(says(*design, "Open")) << screen(*design);
    send(*design, nav(Direction::right));
    send(*design, press(Action::confirm));
    EXPECT_TRUE(played(Cue::toggle));
    send(*design, press(Action::menu));
    EXPECT_TRUE(says(*design, "2 titles ticked")) << screen(*design);
    pick(*design, "Stop selecting");
    EXPECT_FALSE(says(*design, "Tick")) << screen(*design);
    EXPECT_TRUE(says(*design, "Open")) << screen(*design);

    choose(*design, "Move within this tab");
    for (const char *hint : {"Move", "Keep here", "Put back"})
        EXPECT_TRUE(says(*design, hint)) << hint << ": " << screen(*design);
    // There is one row: down is on by one, as right is.
    send(*design, nav(Direction::down));
    send(*design, nav(Direction::down));
    send(*design, nav(Direction::up));
    send(*design, press(Action::confirm));
    EXPECT_FALSE(says(*design, "Keep here")) << screen(*design);
    EXPECT_EQ(beside_the_tile(*design), "Glyph Garden");
    send(*design, nav(Direction::left));
    send(*design, nav(Direction::left));
    EXPECT_EQ(from_here(*design, 4),
              (Names{"Ciel Ouvert", "Lantern Row", "Glyph Garden", "Pocket Cinema"}));
}

// A title's menu has the way out of the view, for a player who has forgotten
// the touchpad; in the library it does not.
TEST_F(LibraryFullScreen, ATitlesMenuLeavesIt)
{
    auto design = open();
    choose(*design, "Leave full screen");
    EXPECT_FALSE(saved().full_screen);
    EXPECT_TRUE(says(*design, kHeading)) << screen(*design);
    send(*design, press(Action::menu));
    EXPECT_FALSE(says(*design, "Leave full screen")) << screen(*design);
}

// It opens beside the title's tile, and beside the button where that was
// pressed: over the tile it hid what it is about.
TEST_F(LibraryFullScreen, ATitlesMenuOpensBesideItsTile)
{
    constexpr float kTile = 96.0f + 1.58f * 124.0f; // where the tile in focus ends
    auto design = open();
    send(*design, press(Action::menu));
    std::optional<Placed> first = line(*design, "Launch");
    ASSERT_TRUE(first) << screen(*design);
    EXPECT_GT(first->x, kTile);
    EXPECT_LT(first->x, kTile + 120.0f);
    EXPECT_LT(first->y, 300.0f) << "at its height";
    send(*design, press(Action::back));

    send(*design, nav(Direction::down));
    send(*design, nav(Direction::right));
    send(*design, press(Action::confirm));
    first = line(*design, "Launch");
    ASSERT_TRUE(first) << screen(*design);
    EXPECT_GT(first->x, 96.0f + 200.0f + 16.0f + 64.0f) << "clear of the button";
    // It is about the title in focus, as ever.
    pick(*design, "Add to Favourites");
    EXPECT_TRUE(played(Cue::favorite_on));
}

// How the library shows its covers makes no difference in this view, and is
// as it was after it.
TEST_F(LibraryFullScreen, TheLibrarysOwnViewMakesNoDifference)
{
    for (const auto &[view, picker] :
         {std::pair{"grid", "Default (Grid)"}, std::pair{"cases", "Default (Cases)"},
          std::pair{"list", "Default (List)"}})
    {
        SCOPED_TRACE(view);
        hui::orion::LibraryPrefs prefs = full_screen();
        prefs.view = view;
        auto design = open(prefs);
        EXPECT_EQ(from_here(*design, 3), (Names{"Ciel Ouvert", "Glyph Garden", "Lantern Row"}));
        send(*design, nav(Direction::down));
        EXPECT_TRUE(played(Cue::focus)) << "to its buttons";
        // What the shelf of cases has no room for, this row has.
        send(*design, press(Action::menu));
        EXPECT_TRUE(says(*design, "Move within this tab")) << screen(*design);
        send(*design, press(Action::back));
        send(*design, press(Action::touch), 1.0f);
        EXPECT_TRUE(says(*design, picker)) << screen(*design);
    }
}

// What was played last comes first on All, as on the console's home screen:
// that is the library's Continue playing row, for which there is no place.
// Without that row, on another tab, in a search and in an order of the
// player's own, each title has its place in the order.
TEST_F(LibraryFullScreen, WhatWasPlayedLastComesFirst)
{
    ASSERT_TRUE(
        hui::save::write_atomic(dir_ + "/play-log.txt", "100 200 PPSA90104\n300 900 PPSA90103\n")
            .empty());
    const Names by_name = {"Ciel Ouvert", "Glyph Garden", "Lantern Row"};
    {
        auto design = open();
        EXPECT_FALSE(says(*design, "Continue playing")) << screen(*design);
        EXPECT_EQ(from_here(*design, 4),
                  (Names{"Glyph Garden", "Tidal Echo", "Ciel Ouvert", "Lantern Row"}));
        send(*design, press(Action::north));
        type(*design, "e");
        done(*design);
        to_the_first(*design);
        EXPECT_EQ(from_here(*design, 2), (Names{"Ciel Ouvert", "Glyph Garden"}));
        send(*design, press(Action::back));
        // Homebrew, one of whose two was played last, is in its own order.
        send(*design, press(Action::page_next));
        send(*design, press(Action::page_next));
        to_the_first(*design);
        EXPECT_EQ(from_here(*design, 2), (Names{"Ciel Ouvert", "Glyph Garden"}));
    }
    {
        hui::orion::LibraryPrefs prefs = full_screen();
        prefs.continue_row = false;
        auto design = open(prefs);
        EXPECT_EQ(from_here(*design, 3), by_name);
    }
    hui::orion::LibraryPrefs prefs = full_screen();
    prefs.sort = "custom";
    auto design = open(prefs);
    EXPECT_EQ(from_here(*design, 3), by_name);
}

// So do the games for an emulator, which All leaves to a tab of their own: the
// Continue playing row has them, and in this view they were nowhere on All.
TEST_F(LibraryFullScreen, GamesForAnEmulatorPlayedLastAreOnAll)
{
    ASSERT_TRUE(hui::save::write_atomic(dir_ + "/play-log.txt", "100 200 PPSA90104\n"
                                                                "300 900 rom-000000000001\n"
                                                                "1000 1100 PPSA90103\n"
                                                                "1200 1300 rom-000000000003\n")
                    .empty());
    {
        auto design = open();
        EXPECT_EQ(from_here(*design, 9),
                  (Names{"Cinder Atlas", "Glyph Garden", "Amber Vault", "Tidal Echo", "Ciel Ouvert",
                         "Lantern Row", "Pocket Cinema", "Starfall Arcade", "Velvet Circuit"}));
        send(*design, nav(Direction::right));
        EXPECT_TRUE(played(Cue::error)) << "each is there once";
        // A search is in what the tab holds, as in the library.
        send(*design, press(Action::north));
        type(*design, "amber");
        done(*design);
        EXPECT_TRUE(shows(*design, "Nothing matches")) << screen(*design);
        send(*design, press(Action::back));
        // Every other tab has its own titles alone.
        send(*design, press(Action::page_next));
        to_the_first(*design);
        EXPECT_EQ(from_here(*design, 2), (Names{"Lantern Row", "Starfall Arcade"}));
    }
    {
        SCOPED_TRACE("one is hidden, the other's system is off");
        hui::orion::LibraryPrefs prefs = full_screen();
        prefs.set_title_hidden("rom-000000000003", true);
        prefs.set_system_enabled(game("Amber Vault").system, false);
        auto design = open(prefs);
        EXPECT_EQ(from_here(*design, 3), (Names{"Glyph Garden", "Tidal Echo", "Ciel Ouvert"}));
    }
    {
        SCOPED_TRACE("without Continue playing");
        hui::orion::LibraryPrefs prefs = full_screen();
        prefs.continue_row = false;
        auto design = open(prefs);
        EXPECT_EQ(from_here(*design, 2), (Names{"Ciel Ouvert", "Glyph Garden"}));
    }
    SCOPED_TRACE("in an order of the player's own");
    hui::orion::LibraryPrefs prefs = full_screen();
    prefs.sort = "custom";
    auto design = open(prefs);
    EXPECT_EQ(from_here(*design, 2), (Names{"Ciel Ouvert", "Glyph Garden"}));
}

// A game that is not the tab's own has no place in its order: it is not
// offered to move it, and it is out of the way while another is moved, so
// that every press moves that one past a title there is to see.
TEST_F(LibraryFullScreen, OnlyTheTabsOwnTitlesAreMovedInIt)
{
    ASSERT_TRUE(hui::save::write_atomic(dir_ + "/play-log.txt", "100 200 PPSA90104\n"
                                                                "300 900 rom-000000000001\n")
                    .empty());
    auto design = open();
    ASSERT_EQ(beside_the_tile(*design), "Amber Vault");
    send(*design, press(Action::menu));
    EXPECT_TRUE(says(*design, "Launch")) << screen(*design);
    EXPECT_FALSE(says(*design, "Move within this tab")) << screen(*design);
    send(*design, press(Action::back));

    send(*design, nav(Direction::right));
    ASSERT_EQ(beside_the_tile(*design), "Tidal Echo");
    choose(*design, "Move within this tab");
    send(*design, nav(Direction::left));
    EXPECT_TRUE(played(Cue::error)) << "it is the first";
    send(*design, nav(Direction::right));
    send(*design, press(Action::confirm));
    EXPECT_EQ(beside_the_tile(*design), "Tidal Echo");
    to_the_first(*design);
    EXPECT_EQ(from_here(*design, 3), (Names{"Ciel Ouvert", "Tidal Echo", "Glyph Garden"}));
    const hui::orion::LibraryPrefs kept = saved();
    ASSERT_NE(kept.title_order("all"), nullptr);
    EXPECT_EQ(kept.title_order("all")->size(), 7u) << "the console's titles alone";
}

// The title in focus keeps the focus as the view comes and goes, whichever of
// the library's two rows it is in. A game for an emulator is on All in
// Continue playing alone; where that row does not show either, the title
// beside it has the focus.
TEST_F(LibraryFullScreen, TheFocusStaysOnItsTitleInAndOut)
{
    constexpr const char *kAmber = "rom-000000000001";
    constexpr const char *kTidal = "PPSA90104";
    ASSERT_TRUE(hui::save::write_atomic(dir_ + "/play-log.txt", "100 200 PPSA90104\n"
                                                                "300 900 rom-000000000001\n"
                                                                "1000 1100 rom-000000000002\n")
                    .empty());
    const std::string velvet = game("Velvet Circuit").id; // after Tidal Echo by name
    {
        auto design = show(row_of_games());
        send(*design, idle(), 1.0f);
        send(*design, nav(Direction::right));
        send(*design, nav(Direction::up)); // from the second cover to Continue playing
        send(*design, nav(Direction::right));
        ASSERT_EQ(in_focus(*design), kAmber);
        send(*design, press(Action::touch), 1.0f);
        EXPECT_EQ(beside_the_tile(*design), "Amber Vault");
        send(*design, press(Action::touch), 1.0f);
        EXPECT_EQ(in_focus(*design), kAmber);
        send(*design, nav(Direction::right)); // on in that row
        EXPECT_EQ(in_focus(*design), kTidal);
        send(*design, press(Action::touch), 1.0f);
        EXPECT_EQ(beside_the_tile(*design), "Tidal Echo");
        // The tab has this one: it has the focus among the covers.
        send(*design, press(Action::touch), 1.0f);
        EXPECT_EQ(in_focus(*design), kTidal);
        send(*design, nav(Direction::right));
        EXPECT_EQ(in_focus(*design), velvet);
    }
    {
        SCOPED_TRACE("Settings turn it off");
        auto design = open();
        send(*design, nav(Direction::right));
        ASSERT_EQ(beside_the_tile(*design), "Amber Vault");
        press_setting(*design, "Only your tabs and your games");
        ASSERT_FALSE(saved().full_screen);
        send(*design, press(Action::back), 1.0f);
        if (in_settings(*design))
            send(*design, press(Action::back), 1.0f);
        EXPECT_EQ(in_focus(*design), kAmber);
    }
    SCOPED_TRACE("Cases have no Continue playing row");
    hui::orion::LibraryPrefs prefs = full_screen();
    prefs.view = "cases";
    auto design = open(prefs);
    send(*design, nav(Direction::right));
    ASSERT_EQ(beside_the_tile(*design), "Amber Vault");
    send(*design, press(Action::touch), 1.0f);
    send(*design, nav(Direction::right)); // the shelf has the buttons at once
    EXPECT_EQ(in_focus(*design), velvet);
    send(*design, nav(Direction::left));
    EXPECT_EQ(in_focus(*design), kTidal);
}

// What was played is said over the buttons, and a star with it.
TEST_F(LibraryFullScreen, ItSaysWhenATitleWasPlayed)
{
    ASSERT_TRUE(hui::save::write_atomic(dir_ + "/play-log.txt", "1000 8200 PPSA90103\n").empty());
    auto design = open();
    ASSERT_EQ(beside_the_tile(*design), "Glyph Garden");
    EXPECT_TRUE(shows(*design, "Played 2 h")) << screen(*design);
    send(*design, press(Action::west));
    EXPECT_TRUE(played(Cue::favorite_on));
    const std::optional<Placed> history = line(*design, "Played 2 h");
    ASSERT_TRUE(history);
    EXPECT_TRUE(history->text.ends_with("Favourite")) << history->text;
    send(*design, nav(Direction::right));
    EXPECT_FALSE(mentions(*design, "Played")) << screen(*design);
}

// A game started before its case has come in opens the only one there is: the
// page's came all the same, dim behind the scene, and stood there twice.
TEST_F(LibraryFullScreen, ACaseThatHasNotComeYetStaysAwayFromAStart)
{
    auto design = open();
    ASSERT_EQ(beside_the_tile(*design), "Ciel Ouvert");
    send(*design, nav(Direction::right), 0.3f); // the other's has left
    ASSERT_EQ(beside_the_tile(*design), "Glyph Garden");
    ASSERT_FALSE(a_case_stands(*design));
    send(*design, press(Action::confirm), 0.0f);
    for (int i = 0; i < 24; ++i)
    {
        send(*design, idle(), 0.1f);
        EXPECT_FALSE(a_case_stands(*design)) << i;
    }
    send(*design, idle(), 2.0f);
    EXPECT_TRUE(a_case_stands(*design));
}

// The picture of the title in focus fills the screen. One that has none
// stands there in its case; so does one whose picture cannot be read. While
// something is typed, the keyboard has that place.
TEST_F(LibraryFullScreen, ACaseStandsWhereNoPictureIs)
{
    ASSERT_TRUE(hui::save::ensure_directory(dir_ + "/backdrops"));
    const std::string picture = dir_ + "/backdrops/PPSA90108.png";
    ASSERT_TRUE(hui::save::write_atomic(picture, "a background").empty());
    auto design = open();
    ASSERT_EQ(beside_the_tile(*design), "Ciel Ouvert");
    ASSERT_EQ(context_.backdrop_path, picture);
    EXPECT_FALSE(a_case_stands(*design)) << "its picture is on its way";
    context_.backdrop_shown = picture;
    context_.backdrop_texture = 91;
    send(*design, idle(), 1.0f);
    EXPECT_TRUE(draws(*design, 91));
    EXPECT_FALSE(a_case_stands(*design));

    send(*design, nav(Direction::right), 0.2f);
    EXPECT_FALSE(a_case_stands(*design)) << "not before the focus has rested";
    send(*design, idle(), 1.5f);
    EXPECT_TRUE(a_case_stands(*design));
    EXPECT_FALSE(draws(*design, 91));
    send(*design, press(Action::north));
    send(*design, idle(), 0.5f);
    EXPECT_FALSE(a_case_stands(*design));
    send(*design, press(Action::back));
    send(*design, idle(), 1.5f);
    EXPECT_TRUE(a_case_stands(*design));

    // Back on the first, whose picture turns out to be none.
    context_.backdrop_texture = 0;
    send(*design, nav(Direction::left), 2.0f);
    EXPECT_EQ(context_.backdrop_path, picture);
    EXPECT_TRUE(a_case_stands(*design));
}

// In a look with a light page a picture that fills the screen has this view's
// dark veils, and light ink on them; one the player has faint leaves the page
// light, and its ink dark. What the library lays over a picture for its grid
// of covers is not there.
TEST_F(LibraryFullScreen, ThePictureDecidesTheInk)
{
    ASSERT_TRUE(
        hui::save::write_atomic(dir_ + "/theme.json", R"({"base": "neutral", "plates": "none"})")
            .empty());
    ASSERT_TRUE(hui::save::ensure_directory(dir_ + "/backdrops"));
    const std::string picture = dir_ + "/backdrops/PPSA90108.png";
    ASSERT_TRUE(hui::save::write_atomic(picture, "a background").empty());
    const auto bright = [&](const Design &design, std::string_view text)
    {
        const hui::gfx::Color ink = colour_of(design, text);
        EXPECT_GT(ink.a, 0.5f) << text;
        return (ink.r + ink.g + ink.b) / 3.0f;
    };
    for (const float strength : {1.0f, 0.3f})
    {
        SCOPED_TRACE(strength);
        context_.backdrop_shown.clear();
        context_.backdrop_texture = 0;
        hui::orion::LibraryPrefs prefs = full_screen();
        prefs.background_strength = strength;
        auto design = open(prefs);
        EXPECT_LT(bright(*design, "Emulators"), 0.5f);
        context_.backdrop_shown = picture;
        context_.backdrop_texture = 91;
        choose(*design, "Select several…"); // its buttons are named on the page
        send(*design, idle(), 1.0f);
        ASSERT_TRUE(draws(*design, 91));
        for (const char *text : {"Emulators", "Ciel Ouvert", "Tick all"})
        {
            if (strength > 0.5f)
                EXPECT_GT(bright(*design, text), 0.55f) << text;
            else
                EXPECT_LT(bright(*design, text), 0.5f) << text;
        }
        // The shapes after the picture, in its own run too.
        bool over = false;
        for (const hui::gfx::Run &run : frame_.scene.runs())
        {
            for (std::size_t i = 0; i < run.count; ++i)
            {
                const hui::gfx::Instance &one = frame_.scene.instances()[run.first + i];
                if (over)
                    EXPECT_FALSE(one.rect[2] > 1900.0f && one.rect[3] > 1060.0f)
                        << "over the whole picture";
                const auto shape = static_cast<hui::gfx::Shape>(static_cast<int>(one.params[3]));
                over = over || (run.texture == 91 && shape == hui::gfx::Shape::image);
            }
        }
        EXPECT_TRUE(over);
    }
}

// A light picture has more of a veil there, for the name beside the tile. One
// that the player has a little faint, over a dark page, is dark enough as it is.
TEST_F(LibraryFullScreen, AFaintPictureOverADarkPageNeedsNoMoreOfAVeil)
{
    ASSERT_TRUE(hui::save::ensure_directory(dir_ + "/backdrops"));
    const std::string picture = dir_ + "/backdrops/PPSA90108.png";
    ASSERT_TRUE(hui::save::write_atomic(picture, "a background").empty());
    context_.backdrop_tones = {0x04060a, 0xfafafa};
    const auto veils = [&](float strength)
    {
        context_.backdrop_shown.clear();
        context_.backdrop_texture = 0;
        hui::orion::LibraryPrefs prefs = full_screen();
        prefs.background_strength = strength;
        auto design = open(prefs);
        context_.backdrop_shown = picture;
        context_.backdrop_texture = 91;
        send(*design, idle(), 1.0f);
        EXPECT_TRUE(draws(*design, 91));
        // As high as the screen, and not as wide: those from its left edge.
        int from_the_left = 0;
        for (const hui::gfx::Instance &one : frame_.scene.instances())
            from_the_left += one.rect[0] == 0.0f && one.rect[3] == hui::gfx::kVirtualHeight &&
                                     one.rect[2] < hui::gfx::kVirtualWidth
                                 ? 1
                                 : 0;
        return from_the_left;
    };
    EXPECT_EQ(veils(1.0f), 2);
    EXPECT_EQ(veils(0.6f), 1);
}

// The right stick turns the case that stands there, as on the shelf: half
// pushed it shows its spine. A flat one (3D cases off) stands there too, and
// has nothing to turn.
TEST_F(LibraryFullScreen, TheRightStickTurnsTheCase)
{
    hui::InputFrame turning = idle();
    turning.stick2_x = 0.5f; // pushed all the way it shows its back, as wide as its front
    const auto turned = [&](Design &design)
    {
        send(design, idle(), 1.0f);
        const float rest = left_edge(design);
        for (int frame = 0; frame < 30; ++frame)
            send(design, turning, 0.0f);
        const float moved = std::fabs(left_edge(design) - rest);
        send(design, idle(), 2.0f);
        EXPECT_NEAR(left_edge(design), rest, 2.0f) << "let go, it turns back";
        return moved;
    };
    auto design = open();
    EXPECT_GT(turned(*design), 50.0f);
    EXPECT_TRUE(a_case_stands(*design));
    hui::orion::LibraryPrefs prefs = full_screen();
    prefs.cases_3d = false;
    design = open(prefs);
    EXPECT_FLOAT_EQ(turned(*design), 0.0f);
}

// The clock is the console's, read again every second. A console that does
// not say what time it is has no clock there.
TEST_F(LibraryFullScreen, TheClockIsTheConsoles)
{
    hui::testing::StandInConsole console;
    console.set_clock(hui::DayClock{20, 7, false});
    auto design = open();
    const std::optional<Placed> clock = line(*design, "20:07");
    ASSERT_TRUE(clock) << screen(*design);
    EXPECT_LT(clock->y, 90.0f);
    console.set_clock(hui::DayClock{8, 5, true});
    send(*design, idle(), 1.1f);
    EXPECT_TRUE(says(*design, "8:05 AM")) << screen(*design);
    EXPECT_FALSE(says(*design, "20:07"));
    console.set_clock(std::nullopt);
    send(*design, idle(), 1.1f);
    EXPECT_FALSE(says(*design, "8:05 AM")) << screen(*design);
}

// A tab with nothing in it says so. The focus still reaches the tabs, and
// Options opens Settings.
TEST_F(LibraryFullScreen, AnEmptyTabSaysSo)
{
    auto design = open();
    for (int i = 0; i < 4; ++i)
        send(*design, press(Action::page_next));
    EXPECT_TRUE(says(*design, "No favourites yet")) << screen(*design);
    EXPECT_FALSE(says(*design, "Play")) << screen(*design);
    EXPECT_FALSE(says(*design, "Open")) << screen(*design);
    send(*design, idle(), 1.0f);
    EXPECT_FALSE(a_case_stands(*design));
    send(*design, nav(Direction::down));
    EXPECT_TRUE(played(Cue::error));
    send(*design, press(Action::confirm));
    EXPECT_FALSE(says(*design, "Starting")) << screen(*design);
    send(*design, nav(Direction::up));
    send(*design, nav(Direction::left));
    EXPECT_EQ(saved().last_tab, "media");
    send(*design, press(Action::page_next));
    send(*design, press(Action::menu));
    EXPECT_TRUE(in_settings(*design)) << screen(*design);
}

// A note lies at the foot of the screen, where nothing is: at its top it lay
// on the tabs and the clock. What opens over the view has it at the top as
// ever; the note goes, and comes in there. It does not cross the screen.
TEST_F(LibraryFullScreen, ANoteLiesAtItsFoot)
{
    auto design = show(row_of_games());
    send(*design, press(Action::touch), 0.0f);
    std::optional<Placed> note;
    float before = 2000.0f;
    for (int frame = 0; frame < 40; ++frame)
    {
        send(*design, idle(), 0.0f);
        note = line(*design, kHowToLeave);
        if (note)
        {
            EXPECT_LE(note->y, before) << "it comes up";
            before = note->y;
        }
    }
    ASSERT_TRUE(note) << screen(*design);
    EXPECT_GT(note->y, 990.0f);
    EXPECT_LT(note->y, 1052.0f);

    send(*design, press(Action::r3), 0.0f);
    int moves = 0;
    float solid_as_it_moved = 1.0f;
    for (int frame = 0; frame < 90; ++frame)
    {
        send(*design, idle(), 0.0f);
        const std::optional<Placed> now = line(*design, kHowToLeave);
        if (!now)
            continue;
        EXPECT_TRUE(now->y < 110.0f || now->y > 990.0f) << frame << ": " << now->y;
        if (std::fabs(now->y - note->y) > 500.0f)
        {
            ++moves;
            solid_as_it_moved = colour_of(*design, kHowToLeave).a;
        }
        note = now;
    }
    EXPECT_EQ(moves, 1);
    EXPECT_LT(solid_as_it_moved, 0.25f);
    EXPECT_LT(note->y, 110.0f) << screen(*design);
}

// While titles are ticked the buttons are named at the foot too: a note is
// beside them, in as many lines as it takes there.
TEST_F(LibraryFullScreen, ANoteLeavesRoomForTheButtons)
{
    auto design = open();
    choose(*design, "Select several…");
    send(*design, idle(), 0.3f);
    const std::optional<Placed> tick = line(*design, "Tick");
    ASSERT_TRUE(tick);
    const std::optional<Placed> note = line(*design, "Cross ticks titles");
    ASSERT_TRUE(note) << screen(*design);
    EXPECT_GT(note->y, 940.0f);
    EXPECT_LT(note->x + fonts_.semibold.measure(note->text, 24.0f), tick->x - 60.0f);
}

// The directions, the tabs' buttons, Circle and the touchpad in any order
// lead nowhere it cannot be drawn, and never out of ORION, whether the tabs
// have the one row or their own view.
TEST_F(LibraryFullScreen, AnyWayThroughItCanBeDrawn)
{
    ASSERT_TRUE(hui::save::write_atomic(dir_ + "/play-log.txt", "100 200 PPSA90104\n"
                                                                "300 900 rom-000000000001\n")
                    .empty());
    const Action buttons[] = {Action::page_next, Action::page_prev, Action::jump_next,
                              Action::jump_prev, Action::back,      Action::touch};
    const Direction ways[] = {Direction::left, Direction::right, Direction::up, Direction::down};
    for (const auto &[layout, view] : {std::pair{"row", "grid"}, std::pair{"auto", "cases"},
                                       std::pair{"view", "grid"}, std::pair{"view", "list"}})
    {
        SCOPED_TRACE(std::string(layout) + ", " + view);
        hui::orion::LibraryPrefs prefs = full_screen();
        prefs.full_screen_layout = layout;
        prefs.view = view;
        auto design = open(prefs);
        std::mt19937 random(4711);
        for (int step = 0; step < 400; ++step)
        {
            hui::InputFrame input;
            if (random() % 3 == 0)
                input = press(buttons[random() % std::size(buttons)]);
            else
            {
                input = nav(ways[random() % std::size(ways)]);
                input.nav_repeat = random() % 4 == 0;
            }
            send(*design, input, static_cast<float>(random() % 20) / 60.0f);
            if (step % 10 == 0)
                expect_drawable(*design);
            if (HasFatalFailure())
                FAIL() << "at step " << step;
        }
        EXPECT_FALSE(context_.exit_requested);
    }
}

} // namespace
