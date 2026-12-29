// ORION Media Center - Tests of the full screen view: its focus, its layout, its words and cases.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "component_fixture.hpp"

#include "orion/full_screen.hpp"
#include "reading.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace hui::testing
{
namespace
{

using gfx::Rect;
using orion::CoverShape;
using orion::FullScreen;
using orion::FullScreenWords;
using Asked = FullScreen::Asked;
using Zone = FullScreen::Zone;

class OrionFullScreen : public ComponentFixture
{
  protected:
    OrionFullScreen()
    {
        FullScreen::style_tabs(&tabs_.style, &inner_.style);
        tabs_.set_tabs({{"All"}, {"Games"}, {"Media"}});
        inner_.set_tabs({{"Homebrew"}, {"Ports"}});
        view_.set_theme(ui::default_theme(), ui::default_theme(), ui::CardLook(), false);
        fill(12);
        view_.set_clock("8:07 PM");
        view_.set_words(words(0));
        rest(1.0f);
    }

    // A row of titles; the words are those of the one in focus.
    void fill(int count)
    {
        std::vector<ui::CardItem> items(static_cast<std::size_t>(count));
        for (int i = 0; i < count; ++i)
        {
            items[static_cast<std::size_t>(i)].title = "Title " + std::to_string(i);
            items[static_cast<std::size_t>(i)].tag = i;
        }
        view_.tiles.set_items(std::move(items));
    }
    static FullScreenWords words(int index)
    {
        FullScreenWords said;
        said.id = "T" + std::to_string(index);
        said.kind = "PS5  ·  Folder";
        said.name = "Title " + std::to_string(index);
        return said;
    }

    ui::TabBar *inner()
    {
        return nested_ ? &inner_ : nullptr;
    }
    // One frame, as the library runs it.
    Asked send(const InputFrame &input, float dt = kFrame)
    {
        const Asked answer = view_.handle(input, tabs_, inner(), feedback_);
        if (view_.tiles.items().empty())
            view_.set_words({});
        else
            view_.set_words(words(view_.tiles.focus()));
        view_.update(dt, on_top_, fonts_, &tabs_, inner());
        tabs_.update(dt);
        inner_.update(dt);
        return answer;
    }
    Asked go(Direction direction)
    {
        return send(nav(direction));
    }
    Asked push(Action action)
    {
        return send(press(action));
    }
    void rest(float seconds)
    {
        for (int i = 0; i < static_cast<int>(seconds / kFrame); ++i)
            send(idle());
    }
    // What is written on the screen now, line by line.
    std::vector<std::string> written(const FullScreen::Shown &shown = {})
    {
        ui::Canvas target = canvas();
        list_.keep_text(true);
        view_.draw(target, tabs_, inner(), shown);
        list_.keep_text(false);
        return list_.kept_text();
    }
    static bool among(const std::vector<std::string> &lines, const std::string &text)
    {
        return std::find(lines.begin(), lines.end(), text) != lines.end();
    }
    // The name over the buttons, line by line: what stands there and is not
    // its kind.
    std::vector<std::string> large_name()
    {
        written();
        std::vector<std::string> lines;
        for (std::size_t i = 0; i < list_.kept_text().size(); ++i)
        {
            const float y = list_.kept_text_at()[i].y;
            if (y > 480.0f && y < 868.0f && list_.kept_text()[i] != words(0).kind)
                lines.push_back(list_.kept_text()[i]);
        }
        return lines;
    }
    // Where each tile is drawn, told by its picture; an empty place for one
    // that is out of sight.
    std::vector<Rect> drawn_tiles()
    {
        constexpr std::uint32_t kPicture = 500;
        std::vector<Rect> places(view_.tiles.items().size());
        for (std::size_t i = 0; i < places.size(); ++i)
            view_.tiles.item(static_cast<int>(i)).texture =
                kPicture + static_cast<std::uint32_t>(i);
        ui::Canvas target = canvas();
        view_.tiles.draw(target);
        for (const gfx::Run &run : list_.runs())
        {
            if (run.texture < kPicture || run.texture - kPicture >= places.size())
                continue;
            for (std::size_t i = 0; i < run.count; ++i)
            {
                const gfx::Instance &one = list_.instances()[run.first + i];
                if (static_cast<gfx::Shape>(static_cast<int>(one.params[3])) == gfx::Shape::image)
                    places[run.texture - kPicture] = {one.rect[0], one.rect[1], one.rect[2],
                                                      one.rect[3]};
            }
        }
        return places;
    }

    FullScreen view_;
    ui::TabBar tabs_;
    ui::TabBar inner_;
    bool nested_ = false; // the tab has tabs inside it
    bool on_top_ = true;  // nothing lies over the view
};

// Down from the row to its buttons, up from it to the tabs, and past the last
// tab to the icons; Circle leads back to the row from everywhere.
TEST_F(OrionFullScreen, TheFocusGoesWhereTheButtonsPoint)
{
    EXPECT_EQ(view_.zone(), Zone::tiles);
    go(Direction::down);
    EXPECT_EQ(view_.zone(), Zone::play);
    go(Direction::right);
    EXPECT_EQ(view_.zone(), Zone::options);
    go(Direction::left);
    EXPECT_EQ(view_.zone(), Zone::play);
    go(Direction::up);
    EXPECT_EQ(view_.zone(), Zone::tiles);
    go(Direction::up);
    EXPECT_EQ(view_.zone(), Zone::tabs);
    EXPECT_EQ(go(Direction::right), Asked::tab);
    EXPECT_EQ(go(Direction::right), Asked::tab);
    EXPECT_EQ(tabs_.active(), 2);
    EXPECT_EQ(go(Direction::right), Asked::none);
    EXPECT_EQ(view_.zone(), Zone::search);
    go(Direction::right);
    EXPECT_EQ(view_.zone(), Zone::settings);
    go(Direction::left);
    EXPECT_EQ(view_.zone(), Zone::search);
    go(Direction::left);
    EXPECT_EQ(view_.zone(), Zone::tabs);
    EXPECT_EQ(tabs_.active(), 2);
    go(Direction::down);
    EXPECT_EQ(view_.zone(), Zone::tiles);
    for (const Zone zone : {Zone::tabs, Zone::search, Zone::settings, Zone::play, Zone::options})
    {
        view_.focus(zone);
        feedback_.clear();
        EXPECT_EQ(push(Action::back), Asked::none);
        EXPECT_EQ(view_.zone(), Zone::tiles);
        EXPECT_TRUE(asked(audio::Cue::back));
    }
    // On the row Circle is the library's: it clears a search, or closes.
    feedback_.clear();
    EXPECT_EQ(push(Action::back), Asked::none);
    EXPECT_TRUE(feedback_.cues.empty());
}

// Every step has a cue, and an edge refuses it once.
TEST_F(OrionFullScreen, EdgesRefuse)
{
    const std::vector<std::pair<Zone, Direction>> edges = {
        {Zone::tabs, Direction::up},       {Zone::search, Direction::up},
        {Zone::settings, Direction::up},   {Zone::settings, Direction::right},
        {Zone::play, Direction::left},     {Zone::play, Direction::down},
        {Zone::options, Direction::right}, {Zone::options, Direction::down},
    };
    for (const auto &[zone, direction] : edges)
    {
        SCOPED_TRACE(static_cast<int>(zone));
        view_.focus(zone);
        feedback_.clear();
        go(direction);
        EXPECT_EQ(view_.zone(), zone);
        EXPECT_TRUE(asked(audio::Cue::error));
        feedback_.clear();
        InputFrame held = nav(direction);
        held.nav_repeat = true;
        send(held);
        EXPECT_TRUE(feedback_.cues.empty()) << "a held direction is refused in silence";
    }
}

// Holding right along the tabs ends at the last one; the next press goes on
// to the icons.
TEST_F(OrionFullScreen, AHeldDirectionStaysOnTheTabs)
{
    go(Direction::up);
    InputFrame held = nav(Direction::right);
    held.nav_repeat = true;
    for (int i = 0; i < 6; ++i)
        send(held);
    EXPECT_EQ(tabs_.active(), 2);
    EXPECT_EQ(view_.zone(), Zone::tabs);
    go(Direction::right);
    EXPECT_EQ(view_.zone(), Zone::search);
}

// A tab with tabs inside it has a line more on the way up.
TEST_F(OrionFullScreen, TheTabsInsideATabHaveALineOfTheirOwn)
{
    const float before = view_.tiles.focus_rect().y;
    nested_ = true;
    view_.set_layout(CoverShape::square, true);
    rest(0.2f);
    EXPECT_GT(view_.tiles.focus_rect().y, before + 30.0f);
    go(Direction::up);
    EXPECT_EQ(view_.zone(), Zone::inner);
    EXPECT_EQ(go(Direction::right), Asked::inner_tab);
    EXPECT_EQ(inner_.active(), 1);
    EXPECT_EQ(tabs_.active(), 0);
    go(Direction::up);
    EXPECT_EQ(view_.zone(), Zone::tabs);
    go(Direction::down);
    EXPECT_EQ(view_.zone(), Zone::inner);
    push(Action::confirm);
    EXPECT_EQ(view_.zone(), Zone::tiles);
    // L1 went to a tab without any while the focus was on them.
    view_.focus(Zone::inner);
    nested_ = false;
    rest(0.1f);
    EXPECT_EQ(view_.zone(), Zone::tiles);
}

// Over a tab's own view it has no row: the library takes the focus up from its
// covers, to the tabs inside the tab where there are any, and gets it back
// from there. Of a title it says nothing then, and nothing can be started.
TEST_F(OrionFullScreen, OverATabsOwnViewItHasTheTabsAlone)
{
    fill(0);
    view_.set_buttons(false);
    rest(0.5f);
    for (const bool nested : {false, true})
    {
        SCOPED_TRACE(nested);
        nested_ = nested;
        view_.focus(Zone::tiles);
        feedback_.clear();
        view_.rise(nested, feedback_);
        EXPECT_EQ(view_.zone(), nested ? Zone::inner : Zone::tabs);
        EXPECT_TRUE(asked(audio::Cue::focus));
        if (nested)
            go(Direction::up);
        EXPECT_EQ(view_.zone(), Zone::tabs);
        EXPECT_EQ(go(Direction::right), Asked::tab);
        go(Direction::left);
        go(Direction::down);
        if (nested)
            go(Direction::down);
        EXPECT_EQ(view_.zone(), Zone::tiles);
        EXPECT_EQ(push(Action::confirm), Asked::none);
        const std::vector<std::string> lines = written();
        for (const char *tab : {"All", "Games", "Media"})
            EXPECT_TRUE(among(lines, tab)) << tab;
        EXPECT_FALSE(among(lines, "Play"));
        EXPECT_FALSE(among(lines, "Title 0"));
    }
    // Its view begins under the tabs, and lower under tabs inside the tab.
    EXPECT_GT(FullScreen::under_tabs(false), tabs_.bounds().y + tabs_.bounds().h);
    EXPECT_GT(FullScreen::under_tabs(true), inner_.bounds().y + inner_.bounds().h);
}

TEST_F(OrionFullScreen, ConfirmAsksForWhatHasTheFocus)
{
    EXPECT_EQ(push(Action::confirm), Asked::play);
    const std::vector<std::pair<Zone, Asked>> buttons = {{Zone::play, Asked::play},
                                                         {Zone::options, Asked::options},
                                                         {Zone::search, Asked::search},
                                                         {Zone::settings, Asked::settings}};
    for (const auto &[zone, wanted] : buttons)
    {
        view_.focus(zone);
        rest(0.1f);
        feedback_.clear();
        EXPECT_EQ(push(Action::confirm), wanted);
        EXPECT_EQ(view_.zone(), zone);
        EXPECT_TRUE(feedback_.cues.empty()) << "what opens has a cue of its own";
    }
    // On the tabs it goes to their games.
    view_.focus(Zone::tabs);
    EXPECT_EQ(push(Action::confirm), Asked::none);
    EXPECT_EQ(view_.zone(), Zone::tiles);
}

// An empty tab, titles being ticked, one being moved: nothing to start, and
// no buttons to go to.
TEST_F(OrionFullScreen, WithoutButtonsNothingStarts)
{
    view_.focus(Zone::options);
    view_.set_buttons(false);
    rest(0.1f);
    EXPECT_EQ(view_.zone(), Zone::tiles);
    EXPECT_EQ(push(Action::confirm), Asked::none);
    feedback_.clear();
    go(Direction::down);
    EXPECT_EQ(view_.zone(), Zone::tiles);
    EXPECT_TRUE(asked(audio::Cue::error));
    EXPECT_FALSE(among(written(), "Play"));
    view_.set_buttons(true);
    EXPECT_TRUE(among(written(), "Play"));

    fill(0);
    rest(0.5f);
    EXPECT_FALSE(among(written(), "Play"));
    EXPECT_EQ(push(Action::confirm), Asked::none);
    for (const Direction direction : {Direction::left, Direction::right, Direction::down})
    {
        feedback_.clear();
        go(direction);
        EXPECT_EQ(view_.zone(), Zone::tiles);
        EXPECT_TRUE(asked(audio::Cue::error));
    }
    go(Direction::up);
    EXPECT_EQ(view_.zone(), Zone::tabs);
}

// Whatever the shape of the covers, the one in focus hangs at the page's
// margin, all of it over the words.
TEST_F(OrionFullScreen, TheTileInFocusRestsAtTheMargin)
{
    for (const CoverShape shape : {CoverShape::square, CoverShape::portrait, CoverShape::landscape})
    {
        for (const bool nested : {false, true})
        {
            view_.set_layout(shape, nested);
            for (const int index : {0, 1, 11})
            {
                view_.tiles.set_focus(index);
                rest(0.1f);
                const Rect tile = view_.tiles.focus_rect();
                EXPECT_NEAR(tile.x, 96.0f, 0.5f);
                EXPECT_GE(tile.y, 130.0f);
                EXPECT_LT(tile.y + tile.h, 430.0f);
                EXPECT_EQ(view_.menu_anchor().x, tile.x);
            }
        }
    }
    // From its buttons, the menu opens at the one that asks for it.
    go(Direction::down);
    go(Direction::right);
    EXPECT_GT(view_.menu_anchor().y, 800.0f);
}

// The tiles hang from one line, the one in focus larger than the others, and
// stay as they are while the focus is on the tabs or on the buttons.
TEST_F(OrionFullScreen, TheRowKeepsItsShapeWhereverTheFocusIs)
{
    constexpr std::size_t kSeen = 6;
    const std::vector<Rect> row = drawn_tiles();
    EXPECT_NEAR(row[0].x, 96.0f, 0.5f);
    EXPECT_GT(row[0].w, row[1].w * 1.5f);
    for (std::size_t i = 1; i < kSeen; ++i)
        EXPECT_NEAR(row[i].y, row[0].y, 0.1f) << i;
    for (const Direction away : {Direction::up, Direction::down})
    {
        go(away);
        ASSERT_NE(view_.zone(), Zone::tiles);
        rest(1.0f);
        const std::vector<Rect> now = drawn_tiles();
        for (std::size_t i = 0; i < kSeen; ++i)
        {
            EXPECT_NEAR(now[i].x, row[i].x, 0.1f) << i;
            EXPECT_NEAR(now[i].w, row[i].w, 0.1f) << i;
        }
        push(Action::back);
    }
}

// The tabs are words and nothing else: no count beside them, no line under
// them, no plate behind them.
TEST_F(OrionFullScreen, TheTabsAreWordsAlone)
{
    std::vector<ui::TabItem> tabs(3);
    tabs[0].label = "All";
    tabs[1].label = "Games";
    tabs[2].label = "Media";
    for (ui::TabItem &tab : tabs)
        tab.badge = 12;
    tabs_.set_tabs(tabs);
    rest(0.5f);
    const std::vector<std::string> lines = written();
    EXPECT_TRUE(among(lines, "Games"));
    EXPECT_FALSE(among(lines, "12"));
    ui::Canvas target = canvas();
    tabs_.draw(target);
    ASSERT_FALSE(list_.instances().empty());
    for (const gfx::Instance &shape : list_.instances())
        EXPECT_EQ(static_cast<gfx::Shape>(static_cast<int>(shape.params[3])), gfx::Shape::glyph)
            << shape.rect[0] << ", " << shape.rect[1] << ", " << shape.rect[2] << " x "
            << shape.rect[3];
}

// The icons stand at the edge where there is no clock, and do not move with
// the minutes where there is one.
TEST_F(OrionFullScreen, TheIconsKeepTheirPlaceBesideTheClock)
{
    // However a language writes them, and with an hour of one digit too.
    const std::vector<const char *> written_as[] = {
        {"8:07 PM", "1:11 PM", "11:11 PM", "12:59 PM"},
        {"20:07", "0:11", "11:11", "9:59"},
        {"du. 8:07", "du. 1:11", "du. 11:11", "du. 12:59"}};
    for (const std::vector<const char *> &times : written_as)
    {
        view_.set_clock(times.front());
        rest(0.02f);
        const float beside = view_.corner_from();
        for (const char *time : times)
        {
            view_.set_clock(time);
            rest(0.02f);
            EXPECT_FLOAT_EQ(view_.corner_from(), beside) << time;
            EXPECT_TRUE(among(written(), time));
        }
    }
    view_.set_clock("");
    rest(0.02f);
    EXPECT_NEAR(view_.corner_from(), 1824.0f - 2.0f * 56.0f - 14.0f, 0.5f);
}

// What was searched for stands before the icons, and the tabs end before it.
TEST_F(OrionFullScreen, TheTabsEndBeforeTheSearch)
{
    const auto end = [&] { return tabs_.bounds().x + tabs_.bounds().w; };
    const float without = end();
    EXPECT_LT(without, view_.corner_from());
    view_.set_query("moon", false);
    rest(0.02f);
    const float with = end();
    EXPECT_LT(with, without - 40.0f);
    EXPECT_TRUE(among(written(), "“moon”"));
    // How to clear it, once the keyboard is away.
    view_.set_query("moon", true);
    rest(0.02f);
    EXPECT_LT(end(), with - 30.0f);
    // However much was typed.
    view_.set_query(std::string(200, 'm'), true);
    rest(0.02f);
    EXPECT_GT(end(), 900.0f);
}

// The words of a title come once the focus rests on it: a run along the row
// shows none of those it passes.
TEST_F(OrionFullScreen, TheWordsWaitUntilTheFocusRests)
{
    FullScreen::Shown shown;
    shown.tabs = shown.corner = 0.0f;
    // Its name is beside the tile, and large over the buttons.
    const auto times = [&](const std::string &name)
    {
        const std::vector<std::string> lines = written(shown);
        return std::count(lines.begin(), lines.end(), name);
    };
    EXPECT_EQ(times("Title 0"), 2);
    for (int i = 1; i <= 5; ++i)
    {
        go(Direction::right);
        EXPECT_EQ(times("Title " + std::to_string(i)), 1) << "at once beside the tile";
        rest(0.08f);
    }
    EXPECT_EQ(times("Title 5"), 1);
    EXPECT_EQ(times("Title 0"), 0);
    rest(0.4f);
    EXPECT_EQ(times("Title 5"), 2);
    // The keyboard stands over them; the tile keeps its name.
    shown.words = 0.0f;
    EXPECT_EQ(times("Title 5"), 1);
}

// What changes about the title in focus is said at once.
TEST_F(OrionFullScreen, ItsHistoryChangesWhereItStands)
{
    FullScreenWords said = words(0);
    said.history = "Favourite";
    said.app = true;
    view_.set_words(said);
    view_.update(kFrame, on_top_, fonts_, &tabs_, nullptr);
    const std::vector<std::string> lines = written();
    EXPECT_TRUE(among(lines, "Favourite"));
    EXPECT_TRUE(among(lines, "PS5  ·  Folder"));
    EXPECT_TRUE(among(lines, "Open")) << "an app is not played";
    EXPECT_FALSE(among(lines, "Play"));
}

// A name too long for two lines is smaller, and only then loses its middle:
// what tells it from its other discs stays.
TEST_F(OrionFullScreen, ALongNameKeepsItsEnd)
{
    FullScreenWords said = words(0);
    const auto shown = [&](const std::string &name)
    {
        said.name = name;
        view_.set_words(said);
        view_.update(kFrame, on_top_, fonts_, &tabs_, nullptr);
        std::string all;
        for (const std::string &line : large_name())
            all += (all.empty() ? "" : "|") + line;
        return all;
    };
    const std::string two = "The Exceedingly Long Voyage of the Copper Lantern";
    const std::string three = two + " and of Everyone Aboard It";
    for (const std::string &name : {two, three})
    {
        std::string all = shown(name);
        EXPECT_EQ(std::count(all.begin(), all.end(), '|'), 1) << all;
        std::replace(all.begin(), all.end(), '|', ' ');
        EXPECT_EQ(all, name) << "in two lines it is whole";
    }
    std::string longest = two;
    for (int i = 0; i < 4; ++i)
        longest += " and of Everyone Aboard That Winter";
    const std::string all = shown(longest + " (Disc 2)");
    EXPECT_EQ(std::count(all.begin(), all.end(), '|'), 1) << all;
    EXPECT_TRUE(all.starts_with("The Exceedingly Long")) << all;
    EXPECT_TRUE(all.ends_with("(Disc 2)")) << all;
}

// The case of a title without a picture of its own comes once the focus has
// rested on it a while, and has gone before another's comes.
TEST_F(OrionFullScreen, ACaseStandsWhereThereIsNoPicture)
{
    EXPECT_FALSE(view_.case_stand());
    view_.set_case(true);
    rest(0.1f);
    EXPECT_EQ(view_.case_id(), "T0"); // the focus has been there for a second
    rest(1.0f);
    ASSERT_TRUE(view_.case_stand());
    const Rect room = view_.case_stand()->room;
    EXPECT_GT(room.x, 1100.0f);
    EXPECT_LE(room.x + room.w, 1824.0f);
    EXPECT_LE(room.y + room.h, 1000.0f);
    EXPECT_LT(view_.case_stand()->turn, 0.0f);
    // It has a light of the colour it is given.
    canvas();
    view_.draw_light(list_, gfx::Color::rgb(0x40c080));
    ASSERT_FALSE(list_.instances().empty());
    for (const gfx::Instance &light : list_.instances())
    {
        EXPECT_EQ(light.params[3], 2.0f); // soft, as shadows are
        EXPECT_NEAR(light.color_top[1], gfx::Color::rgb(0x40c080).g, 0.01f);
        EXPECT_GT(light.color_top[3], 0.05f);
    }

    go(Direction::right);
    rest(0.05f);
    EXPECT_EQ(view_.case_id(), "T0") << "still on its way out";
    ASSERT_TRUE(view_.case_stand());
    EXPECT_GT(view_.case_stand()->room.x, room.x);
    rest(0.25f);
    EXPECT_EQ(view_.case_id(), "");
    rest(0.4f);
    EXPECT_EQ(view_.case_id(), "T1");
    rest(1.0f);
    ASSERT_TRUE(view_.case_stand());
    EXPECT_NEAR(view_.case_stand()->room.x, room.x, 0.01f);
    // Its picture has come.
    view_.set_case(false);
    rest(0.5f);
    EXPECT_FALSE(view_.case_stand());
    EXPECT_EQ(view_.case_id(), "");
    canvas();
    view_.draw_light(list_, gfx::Color::rgb(0x40c080));
    for (const gfx::Instance &light : list_.instances())
        EXPECT_EQ(light.color_top[3], 0.0f); // and the light has gone with it
}

// With reduced motion everything is where it belongs a moment later.
TEST_F(OrionFullScreen, ReducedMotionGlidesNothing)
{
    view_.set_theme(ui::default_theme(), ui::default_theme(), ui::CardLook(), true);
    view_.set_case(true);
    rest(0.2f);
    ASSERT_TRUE(view_.case_stand());
    const Rect stands = view_.case_stand()->room;
    go(Direction::right);
    rest(0.05f);
    EXPECT_FALSE(view_.case_stand());
    rest(0.5f);
    ASSERT_TRUE(view_.case_stand());
    EXPECT_FLOAT_EQ(view_.case_stand()->room.x, stands.x);
    // The row too: the tile in focus is the large one, at the margin.
    const float large = drawn_tiles()[1].w;
    go(Direction::right);
    rest(0.15f);
    const Rect tile = drawn_tiles()[2];
    EXPECT_NEAR(tile.x, 96.0f, 1.0f);
    EXPECT_NEAR(tile.w, large, 1.0f);
}

TEST_F(OrionFullScreen, DrawsInEveryTheme)
{
    nested_ = true;
    view_.set_query("moon", true);
    view_.set_case(true);
    for (const ui::Theme &theme : ui::themes())
    {
        view_.set_theme(theme, theme, ui::CardLook(), false);
        tabs_.style.theme = inner_.style.theme = theme;
        FullScreen::style_tabs(&tabs_.style, &inner_.style);
        for (const Zone zone : {Zone::tiles, Zone::inner, Zone::tabs, Zone::search, Zone::settings,
                                Zone::play, Zone::options})
        {
            view_.focus(zone);
            rest(0.5f);
            ui::Canvas target = canvas();
            view_.draw_veils(list_, 1.0f);
            view_.tiles.draw(target);
            view_.draw(target, tabs_, inner(), {});
            expect_drawn(theme.name);
        }
    }
}

// On a picture that fills the screen the page is dark and its ink light, in
// every look, and on the look's own page both are its own.
TEST_F(OrionFullScreen, OnAPictureItCanBeReadInEveryLook)
{
    nested_ = true;
    const gfx::Color white = gfx::Color::rgb(0xffffff);
    for (const ui::Theme &theme : ui::themes())
    {
        view_.set_theme(theme, theme, ui::CardLook(), false);
        view_.set_picture(1.0f);
        send(idle());
        const ui::Theme &worn = view_.style.theme;
        EXPECT_GE(ui::contrast_ratio(white, worn.page), 17.9f) << theme.name;
        const auto read_at = [&](gfx::Color ink)
        {
            const gfx::Color drawn = gfx::mix(worn.page, ink, ink.a);
            return ui::contrast_ratio({drawn.r, drawn.g, drawn.b, 1.0f}, worn.page);
        };
        EXPECT_GE(read_at(worn.page_text), 11.9f) << theme.name;
        EXPECT_GE(read_at(worn.page_text_muted), 6.9f) << theme.name;
        EXPECT_GE(read_at(worn.focus), 2.9f) << theme.name;
        for (const ui::TabBar *row : {&tabs_, &inner_})
        {
            EXPECT_EQ(row->style.theme.page_text.r, worn.page_text.r) << theme.name;
            EXPECT_EQ(row->style.theme.page_text_muted.g, worn.page_text_muted.g) << theme.name;
        }

        view_.set_picture(0.0f);
        send(idle());
        const gfx::Color own = theme.page_text.a > 0.0f ? theme.page_text : theme.text;
        EXPECT_EQ(worn.page.r, theme.page.r) << theme.name;
        EXPECT_EQ(worn.page_text.r, own.r) << theme.name;
        EXPECT_EQ(worn.on_secondary.b, theme.on_secondary.b) << theme.name;
        EXPECT_EQ(tabs_.style.theme.page_text.r, own.r) << theme.name;
    }
}

// A picture that is light somewhere has more of a veil toward the words: a long
// name beside the tile is read to its end. It is as light as before where
// nothing is written, and one that is dark all over is left as it is.
TEST_F(OrionFullScreen, ALightPictureHasMoreOfAVeil)
{
    struct Look
    {
        float name;    // how well it is read, by its end
        float nothing; // the same letters at the right, over the foot of the picture
        std::size_t veils;
    };
    const auto look = [&](std::uint32_t lightest)
    {
        const gfx::Color picture = gfx::Color::rgb(lightest);
        view_.set_picture(1.0f, picture);
        list_.clear();
        list_.keep_text(true);
        view_.draw_veils(list_, 1.0f);
        const std::size_t veils = list_.instances().size();
        ui::Painter paint(list_, fonts_, view_.style.theme);
        paint.label("the end", 720.0f, 292.0f, 30.0f, paint.page_text());
        paint.label("nothing", 1750.0f, 700.0f, 30.0f, paint.page_text());
        const std::vector<hui::testing::Reading> read =
            hui::testing::FrameReader(list_, picture).read();
        list_.keep_text(false);
        EXPECT_EQ(read.size(), 2u);
        return read.size() == 2 ? Look{read[0].contrast, read[1].contrast, veils} : Look{};
    };
    for (const ui::Theme &theme : ui::themes())
    {
        SCOPED_TRACE(theme.name);
        view_.set_theme(theme, theme, ui::CardLook(), false);
        const Look dark = look(0x202838);
        EXPECT_GE(dark.name, 4.5f);
        const Look light = look(0xf8f8f8);
        EXPECT_GE(light.name, 4.4f);
        EXPECT_LT(light.nothing, 2.5f);
        EXPECT_EQ(light.veils, dark.veils + 2);
        // Not where the picture is the page itself, a faint one.
        view_.set_picture(0.0f, gfx::Color::rgb(0xf8f8f8));
        list_.clear();
        view_.draw_veils(list_, 1.0f);
        EXPECT_EQ(list_.instances().size(), dark.veils);
    }
}

// The two icons are in the ink of the tabs and the clock they stand between,
// and in the edge those have where a look's backdrop asks for one.
TEST_F(OrionFullScreen, TheIconsAreInTheInkOfTheirLine)
{
    for (const ui::Theme &theme : ui::themes())
    {
        view_.set_theme(theme, theme, ui::CardLook(), false);
        send(idle());
        ui::Canvas target = canvas();
        view_.draw(target, tabs_, inner(), {});
        const gfx::Color ink = view_.style.theme.page_text;
        const gfx::Color edge = view_.style.theme.page_halo;
        const Rect icons{view_.corner_from(), 36.0f, 126.0f, 56.0f};
        int drawn = 0;
        for (const gfx::Instance &shape : list_.instances())
        {
            const Rect at{shape.rect[0], shape.rect[1], shape.rect[2], shape.rect[3]};
            // The line under a button's words, where it has none, has no width.
            if (at.w <= 0.0f || at.x < icons.x || at.y < icons.y ||
                at.x + at.w > icons.x + icons.w || at.y + at.h > icons.y + icons.h)
                continue;
            const bool ringed = shape.border_color[3] > 0.0f && shape.color_top[3] <= 0.0f;
            const float *colour = ringed ? shape.border_color : shape.color_top;
            if (edge.a > 0.0f && std::fabs(colour[0] - edge.r) + std::fabs(colour[1] - edge.g) +
                                         std::fabs(colour[2] - edge.b) <
                                     0.01f)
                continue;
            ++drawn;
            EXPECT_NEAR(colour[0], ink.r, 0.01f) << theme.name;
            EXPECT_NEAR(colour[1], ink.g, 0.01f) << theme.name;
            EXPECT_NEAR(colour[2], ink.b, 0.01f) << theme.name;
        }
        EXPECT_GE(drawn, 4) << theme.name;
    }
}

// On a backdrop that is hard on them the words of the view have the edge the
// page's inks bring, and the two icons with them; on a picture of its own,
// which has a veil, they have none. What stands on a button never has.
TEST_F(OrionFullScreen, ItsWordsHaveThePagesEdge)
{
    orion::PageInks inks;
    inks.ground = ui::default_theme().page;
    inks.text = inks.muted = inks.accent = inks.focus = gfx::Color::rgb(0xffffff);
    inks.halo = gfx::Color::rgb(0x123456);
    inks.halo_large = inks.halo.with_alpha(0.5f);
    view_.set_inks(inks);
    view_.set_query("moon", true);
    rest(1.0f);
    const auto edges = [&]()
    {
        written();
        return FrameReader(list_, inks.ground).read();
    };
    const auto icons_edges = [&]()
    {
        int shapes = 0;
        for (const gfx::Instance &one : list_.instances())
        {
            const float *colour = one.color_top[3] > 0.0f ? one.color_top : one.border_color;
            const bool glyph =
                static_cast<gfx::Shape>(static_cast<int>(one.params[3])) == gfx::Shape::glyph;
            shapes += !glyph && one.rect[1] < 100.0f && colour[3] > 0.0f &&
                              std::fabs(colour[2] - inks.halo.b) < 0.01f
                          ? 1
                          : 0;
        }
        return shapes;
    };
    // The cap of the button that lets the search go, beside its words: it is
    // see-through, and stands on as much of the page's colour as they do.
    const auto cap = [&](const std::vector<Reading> &read)
    {
        for (const Reading &one : read)
        {
            const float end = one.box.x + one.box.w;
            if (one.text.find("moon") == std::string::npos)
                continue;
            for (const gfx::Instance &shape : list_.instances())
            {
                if (static_cast<gfx::Shape>(static_cast<int>(shape.params[3])) ==
                        gfx::Shape::rounded_rect &&
                    shape.rect[0] > end - 8.0f && shape.rect[0] < end + 24.0f &&
                    std::fabs(shape.rect[1] + shape.rect[3] * 0.5f - one.box.cy()) < 8.0f)
                    return shape.color_top[3];
            }
        }
        ADD_FAILURE() << "no button beside the search";
        return 0.0f;
    };
    int seen = 0;
    int beside = 0;
    EXPECT_FLOAT_EQ(cap(edges()), 1.0f);
    for (const Reading &one : edges())
    {
        const bool on_page = one.text == "8:07 PM" || one.text == "All" || one.text == "Games" ||
                             one.text == words(0).kind ||
                             one.text.find("moon") != std::string::npos;
        if (on_page)
        {
            ++seen;
            EXPECT_FLOAT_EQ(one.edge.a, 1.0f) << one.text;
        }
        if (one.text == "Play" || one.text == "Open")
            EXPECT_FLOAT_EQ(one.edge.a, 0.0f) << one.text;
        // Its name is in large letters, which are read with less.
        if (one.text == words(0).name && one.box.y > 500.0f)
        {
            ++seen;
            EXPECT_FLOAT_EQ(one.edge.a, 0.5f);
        }
        // Beside its tile it is in small ones.
        if (one.text == words(0).name && one.box.y < 500.0f)
        {
            ++beside;
            EXPECT_FLOAT_EQ(one.edge.a, 1.0f);
        }
    }
    EXPECT_GE(seen, 6);
    EXPECT_EQ(beside, 1);
    EXPECT_GE(icons_edges(), 10); // a ring and a handle, a wheel and its teeth

    view_.set_picture(1.0f);
    rest(0.5f);
    for (const Reading &one : edges())
        EXPECT_FLOAT_EQ(one.edge.a, 0.0f) << one.text;
    EXPECT_EQ(icons_edges(), 0);
    EXPECT_LT(cap(edges()), 0.9f);
}

// What an icon does is said while the focus rests on it, and no more once
// something it opened lies over the view.
TEST_F(OrionFullScreen, UnderAMenuTheIconsSayNothing)
{
    go(Direction::down);
    go(Direction::right);
    rest(2.0f);
    ASSERT_EQ(view_.zone(), Zone::options);
    EXPECT_TRUE(among(written(), "More"));
    on_top_ = false;
    send(idle());
    EXPECT_FALSE(among(written(), "More"));

    for (const auto &[zone, tip] :
         {std::pair{Zone::settings, "Settings"}, std::pair{Zone::search, "Search"}})
    {
        on_top_ = true;
        view_.focus(zone);
        rest(2.0f);
        EXPECT_TRUE(among(written(), tip));
        on_top_ = false;
        rest(1.0f);
        EXPECT_FALSE(among(written(), tip));
    }
}

} // namespace
} // namespace hui::testing
