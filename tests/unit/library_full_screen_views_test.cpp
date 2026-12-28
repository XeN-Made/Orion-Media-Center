// ORION Media Center - Tests: the tabs that keep their own view in the full screen view.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library_scenes.hpp"

#include "orion/prefs.hpp"
#include "stand_in_console.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{

using hui::Action;
using hui::Direction;
using hui::audio::Cue;
using hui::gfx::Rect;
using hui::testing::LibraryScenes;

constexpr const char *kHowToLeave = "Full screen. Press the touchpad to leave";
constexpr const char *kHeading = "ORION MEDIA CENTER"; // over the library, but not in this view
constexpr const char *kLayout = "Automatic: an emulator's games in one row";
constexpr float kMiddle = hui::gfx::kVirtualWidth * 0.5f;

// The view's one row of games has tests of its own (library_full_screen_test.cpp).
class LibraryFullScreenViews : public LibraryScenes
{
  protected:
    using Design = hui::app::Concept;
    using Prefs = hui::orion::LibraryPrefs;

    // Every title has its box art, by which it is found on the screen.
    void SetUp() override
    {
        LibraryScenes::SetUp();
        for (hui::library::Title &title : library_.titles)
            dress(title, 512, 512);
    }
    void dress(hui::library::Title &title, int width, int height)
    {
        title.icon = dir_ + "/" + title.name + ".png";
        title.texture = title.texture != 0 ? title.texture : ++last_cover_;
        title.icon_width = width;
        title.icon_height = height;
    }
    // Enough titles on All for several rows of covers.
    void add_titles(int count)
    {
        const hui::library::Title first = game("Glyph Garden");
        for (int number = 0; number < count; ++number)
        {
            hui::library::Title more = first;
            more.id = "PPSA93" + std::to_string(100 + number);
            more.name = "Harbour " + std::to_string(100 + number);
            more.texture = 0;
            dress(more, 512, 512);
            library_.titles.push_back(more);
        }
    }

    static Prefs full(const char *view, const char *layout = "auto")
    {
        Prefs prefs = in_view(view);
        prefs.full_screen = true;
        prefs.full_screen_layout = layout;
        return prefs;
    }
    // The library as these settings show it, once it has come in.
    std::unique_ptr<Design> open(const Prefs &prefs)
    {
        auto design = show(prefs);
        send(*design, idle(), 1.0f);
        return design;
    }

    // Where a title's box art is on the screen, on its tile or on its case: the
    // frame round all of it that is drawn. Nothing where it is not. cut: only
    // what the player sees of it, inside the edges of its view.
    Rect cover(const Design &design, const char *name, bool cut = false)
    {
        const std::uint32_t texture = game(name).texture;
        frame_.reset();
        design.draw(frame_);
        float left = 1e6f;
        float top = 1e6f;
        float right = -1e6f;
        float bottom = -1e6f;
        Rect seen{-1e6f, -1e6f, 2e6f, 2e6f};
        const auto take = [&](float x, float y)
        {
            x = std::clamp(x, seen.x, seen.x + seen.w);
            y = std::clamp(y, seen.y, seen.y + seen.h);
            left = std::min(left, x);
            right = std::max(right, x);
            top = std::min(top, y);
            bottom = std::max(bottom, y);
        };
        for (const hui::gfx::DrawList *list : {&frame_.scene, &frame_.overlay})
        {
            for (const hui::gfx::Run &run : list->runs())
            {
                if (cut)
                    seen = run.clipped ? run.clip
                                       : Rect{0.0f, 0.0f, hui::gfx::kVirtualWidth,
                                              hui::gfx::kVirtualHeight};
                for (std::size_t i = 0; run.texture == texture && i < run.count; ++i)
                {
                    const hui::gfx::Instance &one = list->instances()[run.first + i];
                    const auto shape =
                        static_cast<hui::gfx::Shape>(static_cast<int>(one.params[3]));
                    if (shape == hui::gfx::Shape::image)
                    {
                        take(one.rect[0], one.rect[1]);
                        take(one.rect[0] + one.rect[2], one.rect[1] + one.rect[3]);
                    }
                    else if (shape == hui::gfx::Shape::quad)
                    {
                        take(one.rect[0], one.rect[1]);
                        take(one.rect[2], one.rect[3]);
                        take(one.border_color[0], one.border_color[1]);
                        take(one.border_color[2], one.border_color[3]);
                    }
                }
            }
        }
        return right > left ? Rect{left, top, right - left, bottom - top} : Rect{};
    }
    // How far down the screen the tiles of a grid or the rows of a list go: what
    // is cut off at the foot of their view is not there.
    float lowest_cover(const Design &design)
    {
        frame_.reset();
        design.draw(frame_);
        float lowest = 0.0f;
        for (const hui::gfx::Run &run : frame_.scene.runs())
        {
            if (run.texture <= kNoCover || run.texture > last_cover_)
                continue;
            const float cut = run.clipped ? run.clip.y + run.clip.h : hui::gfx::kVirtualHeight;
            for (std::size_t i = 0; i < run.count; ++i)
            {
                const auto &rect = frame_.scene.instances()[run.first + i].rect;
                lowest = std::max(lowest, std::min(rect[1] + rect[3], cut));
            }
        }
        return lowest;
    }
    // To the first title of the tab, wherever the focus is among them.
    void to_the_first(Design &design, std::string_view view)
    {
        for (int i = 0; i < 12; ++i)
            send(design, nav(is_list(view) ? Direction::up : Direction::left), 0.0f);
        send(design, idle(), 1.0f);
    }
    // The line that starts like this; none where it is not.
    std::optional<Placed> line(const Design &design, std::string_view start)
    {
        for (const Placed &one : placed(design))
        {
            if (one.text.starts_with(start))
                return one;
        }
        return std::nullopt;
    }
    // Opens the menu of the title in focus and closes it again: it is beside
    // that one's cover, at its right or, where there is no room, at its left.
    void expect_menu_beside(Design &design, const char *name, bool left = false)
    {
        SCOPED_TRACE(name);
        constexpr float kLabel = 26.0f; // from the menu's edge to its words
        ASSERT_EQ(in_focus(design), game(name).id);
        send(design, idle(), 0.5f);
        const Rect at = cover(design, name);
        ASSERT_GT(at.w, 60.0f);
        send(design, press(Action::menu));
        const std::vector<MenuRow> rows = menu_rows(design);
        ASSERT_FALSE(rows.empty()) << screen(design);
        const std::optional<Placed> entry = line(design, "Details…");
        ASSERT_TRUE(entry) << screen(design);
        const float from = entry->x - kLabel;
        const float to = from + 420.0f;
        if (left)
        {
            EXPECT_LT(to, at.x + 1.0f);
            EXPECT_GT(to, at.x - 60.0f);
        }
        else
        {
            EXPECT_GT(from, at.x + at.w - 1.0f);
            EXPECT_LT(from, at.x + at.w + 130.0f); // a case is wider than its cover
        }
        // At its height: some row of the menu is beside it.
        EXPECT_LT(rows.front().y, at.y + at.h);
        EXPECT_GT(rows.back().y, at.y);
        send(design, press(Action::back));
    }
    bool is_list(std::string_view view) const
    {
        return view == "list";
    }
    // On to the next title: a list goes down, the others to the right.
    hui::InputFrame on(std::string_view view) const
    {
        return nav(is_list(view) ? Direction::down : Direction::right);
    }

    static constexpr const char *kViews[] = {"grid", "cases", "list"};
    static constexpr std::uint32_t kNoCover = 500; // the covers' textures are above it
    std::uint32_t last_cover_ = kNoCover;
};

// The touchpad takes the bars away: the page's heading, the pickers, the row
// of buttons. What is left is the tab's own view, higher up, the shelf of cases
// larger too, with the title in focus still in focus; and the touchpad brings
// all of it back as it was.
TEST_F(LibraryFullScreenViews, ATabKeepsItsViewAndTheBarsGo)
{
    for (const auto &[view, picker] :
         {std::pair{"grid", "Default (Grid)"}, std::pair{"cases", "Default (Cases)"},
          std::pair{"list", "Default (List)"}})
    {
        SCOPED_TRACE(view);
        auto design = open(in_view(view));
        send(*design, on(view));
        const std::string second = game("Glyph Garden").id;
        ASSERT_EQ(in_focus(*design), second);
        const Rect before = cover(*design, "Glyph Garden");
        ASSERT_GT(before.w, 40.0f);
        const char *const usual[] = {kHeading, "Library", "Launch", "Favourite", "Search", picker};
        for (const char *text : usual)
            ASSERT_TRUE(says(*design, text)) << text << ": " << screen(*design);

        send(*design, press(Action::touch), 1.5f);
        EXPECT_TRUE(played(Cue::open));
        EXPECT_TRUE(saved().full_screen);
        EXPECT_TRUE(says(*design, kHowToLeave)) << screen(*design);
        for (const char *text : usual)
            EXPECT_FALSE(says(*design, text)) << text << ": " << screen(*design);
        for (const char *text : {"Play", "Open"}) // the row's
            EXPECT_FALSE(says(*design, text)) << text << ": " << screen(*design);
        for (const char *tab : {"All", "Games", "Homebrew", "Media", "Favourites", "Emulators"})
            EXPECT_TRUE(says(*design, tab)) << tab << ": " << screen(*design);
        EXPECT_EQ(in_focus(*design), second);
        const Rect after = cover(*design, "Glyph Garden");
        EXPECT_LT(after.y, before.y - 60.0f);
        EXPECT_GT(after.y, 100.0f) << "under the tabs";
        EXPECT_LT(after.y + after.h, 1000.0f);
        if (view == std::string_view("cases"))
        {
            EXPECT_GT(after.h, before.h * 1.15f);
            EXPECT_NEAR(after.cx(), kMiddle, 20.0f);
        }
        else
            EXPECT_NEAR(after.h, before.h, 0.5f);

        send(*design, press(Action::touch), 1.5f);
        EXPECT_TRUE(played(Cue::back));
        EXPECT_FALSE(saved().full_screen);
        for (const char *text : usual)
            EXPECT_TRUE(says(*design, text)) << text << ": " << screen(*design);
        EXPECT_EQ(in_focus(*design), second);
        const Rect again = cover(*design, "Glyph Garden");
        EXPECT_NEAR(again.y, before.y, 0.5f);
        EXPECT_NEAR(again.h, before.h, 0.5f);
    }
}

// The covers move into the room of the bars and out of it in one glide, with no
// frame in which they jump or turn back. Without motion they are there at once.
TEST_F(LibraryFullScreenViews, TheCoversGlideIntoTheRoomOfTheBars)
{
    for (const char *view : kViews)
    {
        SCOPED_TRACE(view);
        settings_.reduced_motion = false;
        auto design = open(in_view(view));
        for (const bool up : {true, false})
        {
            SCOPED_TRACE(up);
            Rect at = cover(*design, "Ciel Ouvert");
            const float from = at.y;
            for (int frame = 0; frame < 90; ++frame)
            {
                send(*design, frame == 0 ? press(Action::touch) : idle(), 0.0f);
                const Rect now = cover(*design, "Ciel Ouvert");
                EXPECT_LT(std::fabs(now.y - at.y), 20.0f) << frame;
                EXPECT_LT(std::fabs(now.h - at.h), 20.0f) << frame;
                if (up)
                    EXPECT_LT(now.y, at.y + 1.0f) << frame;
                else
                    EXPECT_GT(now.y, at.y - 1.0f) << frame;
                at = now;
            }
            EXPECT_GT(std::fabs(at.y - from), 60.0f);
        }
        settings_.reduced_motion = true;
        send(*design, idle(), 0.5f);
        for (int turn = 0; turn < 2; ++turn)
        {
            const float before = cover(*design, "Ciel Ouvert").y;
            send(*design, press(Action::touch), 0.0f);
            const float at_once = cover(*design, "Ciel Ouvert").y;
            EXPECT_GT(std::fabs(at_once - before), 60.0f);
            send(*design, idle(), 1.0f);
            EXPECT_NEAR(cover(*design, "Ciel Ouvert").y, at_once, 0.5f);
        }
    }
}

// The view has no pickers: Up from the covers goes to the tabs, by way of what
// is between them (Continue playing, an emulator's systems), and Down comes back
// the same way. Circle is on the covers again from everywhere.
TEST_F(LibraryFullScreenViews, UpGoesToTheTabsAndDownComesBack)
{
    ASSERT_TRUE(
        hui::save::write_atomic(dir_ + "/play-log.txt", "100 200 PPSA90104\n300 900 PPSA90103\n")
            .empty());
    const std::string first = game("Ciel Ouvert").id;
    const std::string there = game("Lantern Row").id; // the first of Games
    for (const char *view : kViews)
    {
        SCOPED_TRACE(view);
        const bool cases = view == std::string_view("cases"); // which want the row's room
        auto design = open(full(view, "view"));
        EXPECT_EQ(says(*design, "Continue playing"), !cases);
        ASSERT_EQ(in_focus(*design), first);
        const auto up = [&]
        {
            send(*design, nav(Direction::up));
            EXPECT_TRUE(played(Cue::focus));
        };
        if (!cases)
        {
            up();
            EXPECT_EQ(in_focus(*design), "PPSA90103") << "the last one played";
        }
        up();
        EXPECT_EQ(in_focus(*design), "") << "no title has it";
        send(*design, nav(Direction::right));
        EXPECT_EQ(saved().last_tab, "games");
        send(*design, nav(Direction::left));
        EXPECT_EQ(saved().last_tab, "all");
        if (!cases)
        {
            send(*design, nav(Direction::down));
            EXPECT_EQ(in_focus(*design), "PPSA90103");
        }
        send(*design, nav(Direction::down));
        EXPECT_TRUE(played(Cue::focus));
        EXPECT_EQ(in_focus(*design), there) << "it goes along from tab to tab";

        if (!is_list(view))
            to_the_first(*design, view);
        else
            send(*design, nav(Direction::up)), send(*design, nav(Direction::up));
        ASSERT_EQ(in_focus(*design), first);
        up();
        if (!cases)
            up();
        send(*design, press(Action::back));
        EXPECT_TRUE(played(Cue::back));
        EXPECT_EQ(in_focus(*design), first);

        // Under a system the tabs inside the tab are on the way.
        to_emulators(*design);
        send(*design, idle(), 0.5f);
        const std::string vault = game("Amber Vault").id;
        const std::string brass = game("Brass Meridian").id;
        ASSERT_EQ(in_focus(*design), vault);
        up();
        send(*design, nav(Direction::right));
        send(*design, nav(Direction::down));
        EXPECT_EQ(in_focus(*design), brass);
        up();
        up();
        send(*design, nav(Direction::left));
        EXPECT_EQ(saved().last_tab, "favourites");
        // Nothing is there, and still the tabs can be reached and left.
        EXPECT_TRUE(says(*design, "No favourites yet")) << screen(*design);
        send(*design, nav(Direction::down));
        EXPECT_TRUE(played(Cue::focus));
        up();
        send(*design, nav(Direction::left));
        EXPECT_EQ(saved().last_tab, "media");
    }
}

// Circle that goes back to the covers is spent on that, however long it is
// held; held on the covers it closes ORION.
TEST_F(LibraryFullScreenViews, CircleHeldClosesOrionFromTheCoversAlone)
{
    for (const char *view : kViews)
    {
        SCOPED_TRACE(view);
        context_.exit_requested = false;
        auto design = open(full(view));
        send(*design, nav(Direction::up));
        hold_circle(*design);
        EXPECT_FALSE(context_.exit_requested);
        EXPECT_EQ(in_focus(*design), game("Ciel Ouvert").id);
        hold_circle(*design);
        EXPECT_TRUE(context_.exit_requested);
    }
}

// Left to itself (Automatic) the full screen view has an emulator's games in
// its one row and leaves every other tab its own view, whichever that is.
TEST_F(LibraryFullScreenViews, AnEmulatorsGamesAreInTheRowOtherTabsInTheirView)
{
    for (const char *view : kViews)
    {
        SCOPED_TRACE(view);
        auto design = open(full(view));
        const Rect own = cover(*design, "Ciel Ouvert");
        EXPECT_FALSE(says(*design, "Open")) << screen(*design);
        to_emulators(*design);
        send(*design, idle(), 1.0f);
        EXPECT_TRUE(says(*design, "Play")) << screen(*design);
        const std::optional<Placed> name = line(*design, "Amber Vault");
        ASSERT_TRUE(name) << screen(*design);
        EXPECT_LT(name->y, 430.0f) << "beside its tile";
        next_system(*design);
        EXPECT_TRUE(says(*design, "Play")) << screen(*design);
        EXPECT_TRUE(says(*design, "Brass Meridian")) << screen(*design);
        for (int i = 0; i < 5; ++i)
            send(*design, press(Action::page_prev));
        EXPECT_EQ(saved().last_tab, "all");
        for (int i = 0; i < 2; ++i) // from the first of Games, the focus is on it still
            send(*design, nav(is_list(view) ? Direction::up : Direction::left));
        send(*design, idle(), 1.0f);
        EXPECT_FALSE(says(*design, "Open")) << screen(*design);
        const Rect back = cover(*design, "Ciel Ouvert");
        EXPECT_NEAR(back.x, own.x, 0.5f);
        EXPECT_NEAR(back.y, own.y, 0.5f);
        EXPECT_NEAR(back.h, own.h, 0.5f);
    }
}

// A tab that has a view of its own has that one in full screen too.
TEST_F(LibraryFullScreenViews, EachTabHasTheViewItWasGiven)
{
    Prefs prefs = full("cases");
    prefs.set_tab_view("games", "list");
    prefs.set_tab_view("homebrew", "grid");
    auto design = open(prefs);
    const float large = cover(*design, "Ciel Ouvert").h;
    EXPECT_GT(large, 400.0f);
    send(*design, press(Action::page_next), 1.0f);
    const float row = cover(*design, "Lantern Row").h;
    EXPECT_GT(row, 40.0f);
    EXPECT_LT(row, 92.0f);
    EXPECT_TRUE(says(*design, "Tidal Echo")) << screen(*design);
    send(*design, press(Action::page_next), 1.0f);
    const Rect tile = cover(*design, "Ciel Ouvert");
    EXPECT_GT(tile.h, 150.0f);
    EXPECT_LT(tile.h, 300.0f);
    EXPECT_LT(tile.x, 120.0f) << "the first of its row";
    send(*design, press(Action::page_prev));
    send(*design, press(Action::page_prev));
    to_the_first(*design, "cases");
    EXPECT_NEAR(cover(*design, "Ciel Ouvert").h, large, 0.5f);
}

// Settings, Library, Full screen layout: one of the two for every tab, or for
// each what suits it. It is so at once, and kept.
TEST_F(LibraryFullScreenViews, TheLayoutIsChosenInSettings)
{
    auto design = open(full("cases"));
    const auto leave_settings = [&]
    {
        for (int press_no = 0; press_no < 3 && in_settings(*design); ++press_no)
            send(*design, press(Action::back), 1.0f);
        ASSERT_FALSE(in_settings(*design));
    };
    // The row's button: a game is played, a program is opened.
    const auto in_the_row = [&] { return says(*design, "Play") || says(*design, "Open"); };

    next_setting(*design, kLayout);
    EXPECT_EQ(saved().full_screen_layout, "view");
    EXPECT_TRUE(says(*design, "The tab's view")) << screen(*design);
    leave_settings();
    EXPECT_FALSE(in_the_row()) << screen(*design);
    to_emulators(*design);
    send(*design, idle(), 1.0f);
    EXPECT_FALSE(in_the_row()) << screen(*design);
    EXPECT_NEAR(cover(*design, "Amber Vault").cx(), kMiddle, 40.0f) << "on a shelf";

    next_setting(*design, kLayout);
    EXPECT_EQ(saved().full_screen_layout, "row");
    EXPECT_TRUE(says(*design, "One row of games")) << screen(*design);
    leave_settings();
    EXPECT_TRUE(in_the_row()) << screen(*design);
    for (int i = 0; i < 5; ++i)
        send(*design, press(Action::page_prev));
    send(*design, idle(), 1.0f);
    EXPECT_TRUE(in_the_row()) << screen(*design);

    to_setting(*design, kLayout);
    send(*design, nav(Direction::left));
    send(*design, nav(Direction::left));
    EXPECT_EQ(saved().full_screen_layout, "auto");
    EXPECT_TRUE(says(*design, "Automatic")) << screen(*design);
    leave_settings();
    EXPECT_FALSE(in_the_row()) << screen(*design);
}

// A case on the shelf turns round as in the library: Down, Circle and the right
// stick are the shelf's, and Circle that turns it back closes nothing.
TEST_F(LibraryFullScreenViews, ACaseTurnsRoundOnTheShelf)
{
    settings_.reduced_motion = true; // a turn is done at once
    auto design = open(full("cases"));
    const std::size_t front = shapes(*design);
    send(*design, nav(Direction::down));
    EXPECT_TRUE(played(Cue::toggle));
    const std::size_t back = shapes(*design);
    EXPECT_NE(back, front);
    send(*design, press(Action::back));
    EXPECT_TRUE(played(Cue::back));
    EXPECT_EQ(shapes(*design), front);
    hui::InputFrame stick = idle();
    stick.stick2_x = 1.0f;
    send(*design, stick, 0.0f);
    EXPECT_EQ(shapes(*design), back);
    send(*design, idle());
    EXPECT_EQ(shapes(*design), front);
    // Along the shelf, to its last case and no further.
    for (int i = 0; i < 6; ++i)
    {
        send(*design, nav(Direction::right));
        EXPECT_TRUE(played(Cue::focus)) << i;
    }
    EXPECT_NEAR(cover(*design, "Velvet Circuit").cx(), kMiddle, 40.0f);
    send(*design, nav(Direction::right));
    EXPECT_TRUE(played(Cue::error));
}

// The shelf goes from one edge of the screen to the other there: a third case
// either side of the one in the middle is cut by it, not faded away before it.
TEST_F(LibraryFullScreenViews, TheShelfGoesFromEdgeToEdge)
{
    settings_.reduced_motion = true;
    auto design = open(in_view("cases"));
    for (int i = 0; i < 3; ++i)
        send(*design, nav(Direction::right), 1.0f);
    for (const char *far : {"Glyph Garden", "Starfall Arcade", "Lantern Row", "Tidal Echo"})
        EXPECT_GT(cover(*design, far).x + cover(*design, far).w, 0.0f) << far;
    send(*design, press(Action::touch), 1.0f);
    const Rect middle = cover(*design, "Pocket Cinema");
    EXPECT_NEAR(middle.cx(), kMiddle, 20.0f);
    const Rect left = cover(*design, "Lantern Row");
    const Rect right = cover(*design, "Starfall Arcade");
    EXPECT_GT(left.x, 0.0f);
    EXPECT_LT(right.x + right.w, hui::gfx::kVirtualWidth);
    EXPECT_LT(left.x + left.w, middle.x + 1.0f);
    EXPECT_GT(right.x, middle.x + middle.w - 1.0f);
    const Rect further = cover(*design, "Glyph Garden");
    EXPECT_LT(further.x, 0.0f);
    EXPECT_GT(further.x + further.w, 0.0f);
    const Rect last = cover(*design, "Tidal Echo");
    EXPECT_LT(last.x, hui::gfx::kVirtualWidth);
    EXPECT_GT(last.x + last.w, hui::gfx::kVirtualWidth);
    const Rect further_seen = cover(*design, "Glyph Garden", true);
    EXPECT_LT(further_seen.x, 1.0f);
    EXPECT_GT(further_seen.w, 40.0f);
    const Rect last_seen = cover(*design, "Tidal Echo", true);
    EXPECT_GT(last_seen.x + last_seen.w, hui::gfx::kVirtualWidth - 1.0f);
    EXPECT_GT(last_seen.w, 40.0f);
}

// The tabs inside a tab, as the systems inside Emulators, have their row over its
// covers there too, whatever view it has.
TEST_F(LibraryFullScreenViews, TheTabsInsideATabStandOverItsCovers)
{
    settings_.reduced_motion = true;
    for (const char *view : kViews)
    {
        SCOPED_TRACE(view);
        auto design = open(full(view, "view"));
        const Rect without = cover(*design, "Ciel Ouvert"); // on a tab that has none
        to_emulators(*design);
        send(*design, idle(), 1.0f);
        const Rect first = cover(*design, "Amber Vault");
        ASSERT_GT(first.h, 40.0f);
        if (view != std::string_view("cases")) // whose cases are of any height
        {
            EXPECT_GT(first.y, without.y + 30.0f);
        }
        // Its row is under the tabs' own, and over the covers.
        const std::optional<Placed> tab = line(*design, "Emulators");
        const std::optional<Placed> system = line(*design, "PSP");
        ASSERT_TRUE(tab && system) << screen(*design);
        EXPECT_GT(system->y, tab->y + 20.0f);
        EXPECT_LT(system->y + 10.0f, first.y);
    }
}

// Boxes wider than their place on the shelf have smaller ones further apart in
// full screen: none lies over the next, and three are whole.
TEST_F(LibraryFullScreenViews, WideBoxesKeepClearOfEachOther)
{
    settings_.reduced_motion = true;
    const std::string system = game("Brass Meridian").system;
    for (const char *name : {"Brass Meridian", "Dusk Harbour", "Ember Run"})
    {
        hui::library::Title &title = game(name);
        title.system = system;
        dress(title, 700, 500);
    }
    auto design = open(full("cases", "view"));
    const float usual = cover(*design, "Ciel Ouvert").h;
    to_emulators(*design);
    next_system(*design);
    send(*design, nav(Direction::right), 1.0f);
    const Rect left = cover(*design, "Brass Meridian");
    const Rect middle = cover(*design, "Dusk Harbour");
    const Rect right = cover(*design, "Ember Run");
    ASSERT_GT(left.w * middle.w * right.w, 0.0f) << screen(*design);
    EXPECT_NEAR(middle.cx(), kMiddle, 20.0f);
    EXPECT_GT(middle.w, 480.0f);
    EXPECT_GT(left.x, 0.0f);
    EXPECT_LT(left.x + left.w, middle.x);
    EXPECT_LT(middle.x + middle.w, right.x);
    EXPECT_LT(right.x + right.w, hui::gfx::kVirtualWidth);
    // Back among usual cases they have their usual size.
    for (int i = 0; i < 5; ++i)
        send(*design, press(Action::page_prev));
    to_the_first(*design, "cases");
    EXPECT_NEAR(cover(*design, "Ciel Ouvert").h, usual, 1.0f);
}

// A title's menu opens beside what it is about, on the shelf, in the grid and in
// Continue playing: over it, it hid the very cover and the name. One at the
// right of the screen has it at its left.
TEST_F(LibraryFullScreenViews, ATitlesMenuOpensBesideWhatItIsAbout)
{
    // Emulated games: All has them in Continue playing alone.
    ASSERT_TRUE(hui::save::write_atomic(dir_ + "/play-log.txt", "100 200 rom-000000000001\n"
                                                                "300 400 rom-000000000002\n"
                                                                "500 600 rom-000000000003\n"
                                                                "700 800 rom-000000000004\n")
                    .empty());
    for (const bool on : {false, true})
    {
        SCOPED_TRACE(on ? "full screen" : "library");
        for (const std::string_view view : {"cases", "grid", "list"})
        {
            SCOPED_TRACE(view);
            Prefs prefs = full(view.data());
            prefs.full_screen = on;
            auto design = open(prefs);
            const bool grid = view == "grid";
            for (const char *name : {"Ciel Ouvert", "Glyph Garden", "Lantern Row", "Pocket Cinema",
                                     "Starfall Arcade", "Tidal Echo", "Velvet Circuit"})
            {
                if (is_list(view))
                    break; // a row is as wide as the list: no room beside it
                const bool last = grid && (name == std::string_view("Velvet Circuit") ||
                                           name == std::string_view("Tidal Echo"));
                expect_menu_beside(*design, name, last);
                send(*design, nav(Direction::right));
            }
            if (view == "cases")
                continue; // which has no Continue playing
            send(*design, nav(Direction::up));
            for (const char *name :
                 {"Dusk Harbour", "Cinder Atlas", "Brass Meridian", "Amber Vault"})
            {
                expect_menu_beside(*design, name);
                send(*design, nav(Direction::right));
            }
        }
    }
}

// A box that lies on its side is wider than its place on the shelf: the menu is
// beside the box then, not beside the place.
TEST_F(LibraryFullScreenViews, TheMenuKeepsClearOfAWideBox)
{
    settings_.reduced_motion = true;
    dress(game("Brass Meridian"), 700, 500);
    for (const bool on : {false, true})
    {
        SCOPED_TRACE(on ? "full screen" : "library");
        Prefs prefs = full("cases", "view");
        prefs.full_screen = on;
        auto design = open(prefs);
        to_emulators(*design);
        expect_menu_beside(*design, "Amber Vault");
        next_system(*design);
        send(*design, idle(), 1.0f);
        const Rect box = cover(*design, "Brass Meridian");
        EXPECT_GT(box.w, box.h * 1.25f);
        expect_menu_beside(*design, "Brass Meridian");
    }
}

// While titles are ticked, and while one is moved, the buttons do other things
// and are named at the foot of the screen: the covers make room for that, and
// have it back afterwards.
TEST_F(LibraryFullScreenViews, TheCoversMakeRoomForWhatTheButtonsDo)
{
    add_titles(40);
    for (const char *view : {"grid", "list"})
    {
        SCOPED_TRACE(view);
        auto design = open(full(view));
        EXPECT_GT(lowest_cover(*design), 1040.0f) << "down to the foot of the screen";
        for (const auto &[entry, hint] : {std::pair{"Select several…", "Tick all"},
                                          std::pair{"Move within this tab", "Put back"}})
        {
            SCOPED_TRACE(entry);
            const Rect before = cover(*design, "Ciel Ouvert");
            choose(*design, entry);
            send(*design, idle(), 1.0f);
            const std::optional<Placed> hints = line(*design, hint);
            ASSERT_TRUE(hints) << screen(*design);
            EXPECT_GT(hints->y, 1000.0f);
            EXPECT_LT(lowest_cover(*design), hints->y - 24.0f);
            EXPECT_NEAR(cover(*design, "Ciel Ouvert").y, before.y, 12.0f);
            send(*design, press(Action::back), 1.0f);
            EXPECT_FALSE(says(*design, hint)) << screen(*design);
            EXPECT_GT(lowest_cover(*design), 1040.0f);
        }
    }
    // The shelf has room under it for them as it is.
    auto design = open(full("cases"));
    choose(*design, "Select several…");
    send(*design, idle(), 1.0f);
    const std::optional<Placed> hints = line(*design, "Tick all");
    ASSERT_TRUE(hints) << screen(*design);
    const std::optional<Placed> name = line(*design, "Ciel Ouvert");
    ASSERT_TRUE(name) << screen(*design);
    EXPECT_LT(name->y, hints->y - 24.0f);
}

// A title moves over the tab's own grid, a row at a time too, and stays where
// it was put; one ticked on the shelf is ticked.
TEST_F(LibraryFullScreenViews, TitlesAreMovedAndTickedAsInTheLibrary)
{
    add_titles(20);
    {
        auto design = open(full("grid"));
        choose(*design, "Move within this tab");
        send(*design, nav(Direction::down));
        send(*design, press(Action::confirm));
        const Prefs kept = saved();
        const std::vector<std::string> *order = kept.title_order("all");
        ASSERT_NE(order, nullptr);
        ASSERT_GT(order->size(), 7u);
        EXPECT_EQ((*order)[7], game("Ciel Ouvert").id) << "seven to a row";
        EXPECT_EQ(in_focus(*design), game("Ciel Ouvert").id);
    }
    auto design = open(full("cases"));
    choose(*design, "Select several…");
    send(*design, nav(Direction::right));
    send(*design, press(Action::confirm));
    EXPECT_TRUE(played(Cue::toggle));
    send(*design, press(Action::menu));
    EXPECT_TRUE(says(*design, "2 titles ticked")) << screen(*design);
}

// What was searched for stands beside the lens at the top, for there is no
// heading that says it, until Circle clears it.
TEST_F(LibraryFullScreenViews, ASearchStandsBesideTheLens)
{
    for (const char *view : kViews)
    {
        SCOPED_TRACE(view);
        auto design = open(full(view));
        send(*design, press(Action::north));
        type(*design, "tidal");
        done(*design);
        send(*design, idle(), 0.5f);
        const std::optional<Placed> found = line(*design, "“tidal”");
        ASSERT_TRUE(found) << screen(*design);
        EXPECT_LT(found->y, 90.0f);
        EXPECT_EQ(in_focus(*design), game("Tidal Echo").id);
        send(*design, press(Action::back));
        EXPECT_TRUE(played(Cue::erase));
        EXPECT_FALSE(says(*design, "“tidal”")) << screen(*design);
        EXPECT_FALSE(context_.exit_requested);
        // From the lens itself, past the tabs: what is found has the focus.
        to_the_first(*design, view);
        send(*design, nav(Direction::up));
        for (int i = 0; i < 6; ++i)
            send(*design, nav(Direction::right));
        listen();
        send(*design, press(Action::confirm));
        EXPECT_TRUE(heard(Cue::modal_open));
        send(*design, press(Action::back));
    }
}

// A tab with nothing in it says so in every view, its buttons do no harm, and
// Options opens Settings.
TEST_F(LibraryFullScreenViews, AnEmptyTabSaysSo)
{
    for (const char *view : kViews)
    {
        SCOPED_TRACE(view);
        auto design = open(full(view));
        for (int i = 0; i < 4; ++i)
            send(*design, press(Action::page_next));
        ASSERT_EQ(saved().last_tab, "favourites");
        const std::optional<Placed> empty = line(*design, "No favourites yet");
        ASSERT_TRUE(empty) << screen(*design);
        EXPECT_GT(empty->y, 200.0f);
        EXPECT_LT(empty->y, 900.0f);
        for (const hui::InputFrame &input :
             {nav(Direction::down), nav(Direction::left), nav(Direction::right),
              press(Action::confirm), press(Action::west)})
        {
            send(*design, input);
            expect_drawable(*design);
            EXPECT_FALSE(says(*design, "Starting")) << screen(*design);
        }
        send(*design, press(Action::menu));
        EXPECT_TRUE(in_settings(*design)) << screen(*design);
    }
}

// Notes lie at the foot of the screen, and the clock stands at its top, as in
// the one row.
TEST_F(LibraryFullScreenViews, TheClockIsAboveAndNotesAreBelow)
{
    hui::testing::StandInConsole console;
    console.set_clock(hui::DayClock{20, 7, false});
    for (const char *view : kViews)
    {
        SCOPED_TRACE(view);
        auto design = open(in_view(view));
        EXPECT_FALSE(says(*design, "20:07")) << screen(*design);
        send(*design, press(Action::touch), 1.0f);
        const std::optional<Placed> clock = line(*design, "20:07");
        ASSERT_TRUE(clock) << screen(*design);
        EXPECT_LT(clock->y, 90.0f);
        const std::optional<Placed> note = line(*design, kHowToLeave);
        ASSERT_TRUE(note) << screen(*design);
        EXPECT_GT(note->y, 990.0f);
    }
}

// Behind a tab's own view a picture has the veil the library lays over it for
// the covers, not the dark ones of the row; and what is written on the page is
// in the look's own ink there, as in the library.
TEST_F(LibraryFullScreenViews, APictureIsBehindTheLibrarysVeil)
{
    ASSERT_TRUE(
        hui::save::write_atomic(dir_ + "/theme.json", R"({"base": "neutral", "plates": "none"})")
            .empty());
    ASSERT_TRUE(hui::save::ensure_directory(dir_ + "/backdrops"));
    const std::string picture = dir_ + "/backdrops/" + game("Ciel Ouvert").id + ".png";
    ASSERT_TRUE(hui::save::write_atomic(picture, "a background").empty());
    // The shapes that lie over the whole of the picture, by their colours.
    const auto veils = [&](const Design &design)
    {
        frame_.reset();
        design.draw(frame_);
        std::vector<float> all;
        bool over = false;
        for (const hui::gfx::Run &run : frame_.scene.runs())
        {
            for (std::size_t i = 0; i < run.count; ++i)
            {
                const hui::gfx::Instance &one = frame_.scene.instances()[run.first + i];
                if (over && one.rect[2] > 1900.0f && one.rect[3] > 1060.0f)
                    all.insert(all.end(), {one.color_top[0], one.color_top[3]});
                const auto shape = static_cast<hui::gfx::Shape>(static_cast<int>(one.params[3]));
                over = over || (run.texture == 91 && shape == hui::gfx::Shape::image);
            }
        }
        EXPECT_TRUE(over) << "the picture is there";
        return all;
    };
    const auto ink = [&](const Design &design)
    {
        const hui::gfx::Color colour = colour_of(design, "Emulators");
        return (colour.r + colour.g + colour.b) / 3.0f;
    };
    for (const char *view : kViews)
    {
        SCOPED_TRACE(view);
        context_.backdrop_shown.clear();
        context_.backdrop_texture = 0;
        auto design = open(in_view(view));
        ASSERT_EQ(context_.backdrop_path, picture);
        context_.backdrop_shown = picture;
        context_.backdrop_texture = 91;
        send(*design, idle(), 2.0f);
        const std::vector<float> library = veils(*design);
        EXPECT_FALSE(library.empty());
        EXPECT_LT(ink(*design), 0.5f) << "dark, on a light page";
        send(*design, press(Action::touch), 2.0f);
        EXPECT_EQ(veils(*design), library);
        EXPECT_LT(ink(*design), 0.5f);
    }
}

// A game starts out of the case it stands in on that shelf: the scene has it
// from there, and the shelf has it no more.
TEST_F(LibraryFullScreenViews, AGameStartsOutOfTheCaseOnTheShelf)
{
    auto design = open(full("cases"));
    for (int i = 0; i < 4; ++i)
        send(*design, nav(Direction::right), 1.0f);
    ASSERT_EQ(in_focus(*design), game("Starfall Arcade").id);
    send(*design, idle(), 5.0f); // the notes about its star have been read
    const Rect stands = cover(*design, "Starfall Arcade");
    ASSERT_NEAR(stands.cx(), kMiddle, 20.0f);
    send(*design, press(Action::confirm), 0.0f);
    const Rect starts = cover(*design, "Starfall Arcade");
    EXPECT_NEAR(starts.x, stands.x, 12.0f);
    EXPECT_NEAR(starts.y, stands.y, 12.0f);
    EXPECT_NEAR(starts.h, stands.h, 24.0f);
    expect_drawable(*design);
}

} // namespace
