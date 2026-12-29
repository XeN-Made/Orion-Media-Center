// ORION Media Center - Tests: Card, GridView and Carousel behaviour.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "component_fixture.hpp"
#include "ui/components/carousel.hpp"
#include "ui/components/grid.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <vector>

namespace
{

using hui::Action;
using hui::Direction;
using hui::audio::Cue;
using hui::gfx::Rect;
using hui::ui::CardItem;
using hui::ui::CardText;
using hui::ui::Carousel;
using hui::ui::CarouselMode;
using hui::ui::Event;
using hui::ui::GridView;
using hui::ui::GridWrap;

std::vector<CardItem> make_items(int count)
{
    std::vector<CardItem> items(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i)
    {
        CardItem &item = items[static_cast<std::size_t>(i)];
        item.title = "Title " + std::to_string(i);
        item.subtitle = "Subtitle";
        item.top = hui::gfx::Color::rgb(0x4b2a9c);
        item.bottom = hui::gfx::Color::rgb(0x120a2e);
        item.tag = i;
    }
    return items;
}

// The rectangle that holds every shape of a list.
Rect extent(const hui::gfx::DrawList &list)
{
    float left = 1e9f;
    float top = 1e9f;
    float right = -1e9f;
    float bottom = -1e9f;
    for (const hui::gfx::Instance &one : list.instances())
    {
        left = std::min(left, one.rect[0]);
        top = std::min(top, one.rect[1]);
        right = std::max(right, one.rect[0] + one.rect[2]);
        bottom = std::max(bottom, one.rect[1] + one.rect[3]);
    }
    return {left, top, right - left, bottom - top};
}

class ComponentsCollections : public hui::testing::ComponentFixture
{
  protected:
    ComponentsCollections()
    {
        // Three columns over seven items: rows of 3, 3 and 1.
        grid_.style.columns = 3;
        grid_.set_items(make_items(7));
        grid_.set_bounds({100.0f, 100.0f, 600.0f, 320.0f});
        shelf_.set_items(make_items(10));
        shelf_.set_bounds({100.0f, 100.0f, 1000.0f, 320.0f});
    }

    Event send(GridView &grid, const hui::InputFrame &input)
    {
        feedback_.clear();
        const Event event = grid.handle(input, feedback_);
        for (int i = 0; i < 60; ++i)
            grid.update(kFrame);
        return event;
    }
    Event send(Carousel &shelf, const hui::InputFrame &input)
    {
        feedback_.clear();
        const Event event = shelf.handle(input, feedback_);
        for (int i = 0; i < 90; ++i)
            shelf.update(kFrame);
        return event;
    }
    static hui::InputFrame held(Direction direction)
    {
        hui::InputFrame input = nav(direction);
        input.nav_repeat = true;
        return input;
    }

    GridView grid_;
    Carousel shelf_;
};

TEST_F(ComponentsCollections, CardMeasuresItself)
{
    hui::ui::CardLook look;
    look.art_aspect = 2.0f;
    const float text = hui::ui::card_text_height(look);
    EXPECT_GT(text, look.title_size);
    EXPECT_FLOAT_EQ(hui::ui::card_height(look, 300.0f), 150.0f + text);
    const Rect card{10.0f, 20.0f, 300.0f, 150.0f + text};
    const Rect art = hui::ui::card_art(look, card);
    EXPECT_FLOAT_EQ(art.w, 300.0f);
    EXPECT_FLOAT_EQ(art.h, 150.0f);
    // Text over the art takes no room of its own.
    look.text = CardText::over;
    EXPECT_FLOAT_EQ(hui::ui::card_text_height(look), 0.0f);
    // A plate pads the art on every side and becomes what the focus surrounds.
    look.plate = true;
    look.plate_padding = 10.0f;
    EXPECT_FLOAT_EQ(hui::ui::card_height(look, 300.0f), 140.0f + 20.0f);
    EXPECT_FLOAT_EQ(hui::ui::card_frame(look, card).h, card.h);
    // No travel under reduced motion: the card neither grows nor rises.
    hui::ui::ComponentStyle style;
    hui::ui::CardState focused;
    focused.focus = 1.0f;
    EXPECT_GT(hui::ui::card_scale(style, look, focused), 1.0f);
    style.reduced_motion = true;
    EXPECT_FLOAT_EQ(hui::ui::card_scale(style, look, focused), 1.0f);
    EXPECT_FLOAT_EQ(hui::ui::card_lift(style, look, focused), 0.0f);
}

// A card grows about its middle, or away from the edge that is to stay in line
// with its neighbours' (a row of tiles hung from their tops).
TEST_F(ComponentsCollections, ACardGrowsFromItsMiddleOrFromAnEdge)
{
    hui::ui::Card card;
    card.style.text = CardText::none;
    card.style.focus_scale = 1.5f;
    card.style.lift = 0.0f;
    card.style.press_scale = 0.0f;
    card.style.shadow = card.style.ring = false;
    const Rect rest{400.0f, 300.0f, 200.0f, 200.0f};
    CardItem item = make_items(1)[0];
    item.title.clear();
    item.bare = true;
    card.art = [](hui::ui::Canvas &to, const Rect &art, float, const CardItem &, float)
    { to.list.rounded_rect(art, 0.0f, hui::gfx::Color::rgb(0xffffff)); };
    const auto shown = [&](float focus)
    {
        hui::ui::Canvas target = canvas();
        card.draw(target, rest, item, focus);
        return extent(list_);
    };
    for (const float from : {0.0f, 0.5f, 1.0f})
    {
        SCOPED_TRACE(from);
        card.style.grow_from = from;
        for (const float focus : {0.0f, 0.4f, 1.0f})
        {
            const float size = 200.0f * (1.0f + 0.5f * focus);
            const Rect now = shown(focus);
            EXPECT_NEAR(now.w, size, 0.01f);
            EXPECT_NEAR(now.h, size, 0.01f);
            EXPECT_NEAR(now.cx(), rest.cx(), 0.01f);
            // The part of the growth that goes up is the share above the
            // place it grows from.
            EXPECT_NEAR(now.y, rest.y - (size - 200.0f) * from, 0.01f);
            // The focus's ring goes round the same place.
            const Rect placed = hui::ui::card_placed(card.style, rest, rest, size / 200.0f, 0.0f);
            EXPECT_NEAR(placed.y, now.y, 0.01f);
            EXPECT_NEAR(placed.h, now.h, 0.01f);
        }
    }
}

TEST_F(ComponentsCollections, GridMovesAndPlaysTheMoveCue)
{
    EXPECT_EQ(send(grid_, nav(Direction::right)), Event::moved);
    EXPECT_EQ(grid_.focus(), 1);
    EXPECT_TRUE(asked(Cue::focus));
    EXPECT_EQ(send(grid_, nav(Direction::down)), Event::moved);
    EXPECT_EQ(grid_.focus(), 4);
    EXPECT_EQ(grid_.rows(), 3);
}

TEST_F(ComponentsCollections, GridRemembersTheColumnAcrossAShortRow)
{
    grid_.set_focus(5); // second row, third column
    EXPECT_EQ(send(grid_, nav(Direction::down)), Event::moved);
    EXPECT_EQ(grid_.focus(), 6); // the last row has one cell: it takes the focus
    EXPECT_EQ(send(grid_, nav(Direction::up)), Event::moved);
    EXPECT_EQ(grid_.focus(), 5); // ... and gives the third column back
}

TEST_F(ComponentsCollections, GridEdgesRefuseOnceAndStaySilentOnRepeat)
{
    for (Direction edge : {Direction::left, Direction::up})
    {
        EXPECT_EQ(send(grid_, nav(edge)), Event::refused);
        EXPECT_TRUE(asked(Cue::error));
        EXPECT_EQ(send(grid_, held(edge)), Event::refused);
        EXPECT_TRUE(feedback_.cues.empty());
        EXPECT_EQ(grid_.focus(), 0);
    }
    grid_.set_focus(6);
    EXPECT_EQ(send(grid_, nav(Direction::down)), Event::refused);
    EXPECT_EQ(send(grid_, nav(Direction::right)), Event::refused);
    EXPECT_EQ(grid_.exit(), Direction::none);
}

TEST_F(ComponentsCollections, GridReportsAnExitInsteadOfRefusing)
{
    grid_.style.exits.up = true;
    grid_.style.wrap = GridWrap::rows; // an exit beats the wrap on its edge
    EXPECT_EQ(send(grid_, nav(Direction::up)), Event::none);
    EXPECT_EQ(grid_.exit(), Direction::up);
    EXPECT_TRUE(feedback_.cues.empty());
    EXPECT_EQ(grid_.focus(), 0);
    // The report lasts until the next handle().
    EXPECT_EQ(send(grid_, idle()), Event::none);
    EXPECT_EQ(grid_.exit(), Direction::none);
}

TEST_F(ComponentsCollections, GridWrapsByRowOrInReadingOrder)
{
    grid_.style.wrap = GridWrap::rows;
    grid_.set_focus(2);
    EXPECT_EQ(send(grid_, nav(Direction::right)), Event::moved);
    EXPECT_EQ(grid_.focus(), 0);
    EXPECT_EQ(send(grid_, nav(Direction::up)), Event::moved);
    EXPECT_EQ(grid_.focus(), 6);
    // Going round is a decision: a held direction stops at the edge.
    EXPECT_EQ(send(grid_, held(Direction::down)), Event::refused);

    grid_.style.wrap = GridWrap::flow;
    grid_.set_focus(2);
    EXPECT_EQ(send(grid_, nav(Direction::right)), Event::moved);
    EXPECT_EQ(grid_.focus(), 3);
    grid_.set_focus(6);
    EXPECT_EQ(send(grid_, nav(Direction::right)), Event::moved);
    EXPECT_EQ(grid_.focus(), 0);
}

TEST_F(ComponentsCollections, GridScrollsByRowsAndKeepsTheFocusInside)
{
    const Rect bounds = grid_.bounds();
    for (Direction step : {Direction::down, Direction::down, Direction::up})
    {
        send(grid_, nav(step));
        const Rect cell = grid_.cell_rect(grid_.focus());
        EXPECT_GE(cell.y, bounds.y - 0.5f);
        EXPECT_LE(cell.y + cell.h, bounds.y + bounds.h + 0.5f);
    }
    // Restyling keeps the state: the focus stays where it was.
    const int focus = grid_.focus();
    grid_.style.theme = hui::ui::themes()[5];
    grid_.style.columns = 4;
    send(grid_, idle());
    EXPECT_EQ(grid_.focus(), focus);
}

// Sections start rows of their own under a label; up and down follow the
// uneven rows, keeping the column, and new items drop them.
TEST_F(ComponentsCollections, GridSectionsStartRowsOfTheirOwn)
{
    const float plain_y = grid_.cell_rect(3).y;
    std::vector<hui::ui::GridSection> sections(2);
    sections[0].label = "Games";
    sections[1].first = 2;
    sections[1].label = "Homebrew";
    grid_.set_sections(sections);
    EXPECT_EQ(grid_.rows(), 3); // [0 1] [2 3 4] [5 6]
    EXPECT_GT(grid_.cell_rect(0).y, grid_.bounds().y);
    EXPECT_FLOAT_EQ(grid_.cell_rect(2).x, grid_.cell_rect(0).x);
    EXPECT_GT(grid_.cell_rect(3).y, plain_y); // a label above each section
    grid_.set_focus(1);
    EXPECT_EQ(send(grid_, nav(Direction::down)), Event::moved);
    EXPECT_EQ(grid_.focus(), 3);
    EXPECT_EQ(send(grid_, nav(Direction::right)), Event::moved);
    EXPECT_EQ(send(grid_, nav(Direction::down)), Event::moved);
    EXPECT_EQ(grid_.focus(), 6); // the short row's last cell
    EXPECT_EQ(send(grid_, nav(Direction::up)), Event::moved);
    EXPECT_EQ(grid_.focus(), 4); // ... and the third column comes back
    EXPECT_EQ(send(grid_, nav(Direction::right)), Event::refused); // the row ends
    // The focused cell stays inside the view as the labels push rows down.
    const Rect cell = grid_.cell_rect(grid_.focus());
    EXPECT_LE(cell.y + cell.h, grid_.bounds().y + grid_.bounds().h + 0.5f);

    grid_.set_items(make_items(7));
    EXPECT_TRUE(grid_.sections().empty());
    EXPECT_EQ(grid_.rows(), 3);
    grid_.set_focus(0); // scrolled back to the top, where plain_y was measured
    EXPECT_FLOAT_EQ(grid_.cell_rect(3).y, plain_y);
}

TEST_F(ComponentsCollections, GridConfirmActivatesSelectsOrRefuses)
{
    EXPECT_EQ(send(grid_, press(Action::confirm)), Event::activated);
    EXPECT_TRUE(asked(Cue::select));
    grid_.item(0).disabled = true;
    EXPECT_EQ(send(grid_, press(Action::confirm)), Event::refused);
    EXPECT_TRUE(asked(Cue::error));

    grid_.style.select_on_confirm = true;
    grid_.set_focus(1);
    EXPECT_EQ(send(grid_, press(Action::confirm)), Event::changed);
    EXPECT_TRUE(asked(Cue::toggle));
    EXPECT_TRUE(grid_.items()[1].selected);
    EXPECT_EQ(send(grid_, press(Action::confirm)), Event::changed);
    EXPECT_FALSE(grid_.items()[1].selected);
    EXPECT_EQ(send(grid_, press(Action::back)), Event::cancelled);
    EXPECT_TRUE(asked(Cue::back));
}

TEST_F(ComponentsCollections, GridOverACountKeepsNothingPerCell)
{
    GridView grid;
    grid.style.columns = 4;
    int drawn = 0;
    int highest = -1;
    grid.content = [&](hui::ui::Canvas &, const Rect &, const CardItem &item, int index, float)
    {
        ++drawn;
        highest = std::max(highest, index);
        EXPECT_TRUE(item.title.empty());
    };
    grid.set_count(50000);
    grid.set_bounds({100.0f, 100.0f, 900.0f, 400.0f});
    EXPECT_EQ(grid.count(), 50000);
    EXPECT_EQ(grid.rows(), 12500);
    EXPECT_TRUE(grid.items().empty());

    EXPECT_EQ(send(grid, nav(Direction::right)), Event::moved);
    EXPECT_EQ(grid.focus(), 1);
    EXPECT_EQ(send(grid, press(Action::confirm)), Event::activated);
    // Selecting belongs to items: over a count, confirm only activates.
    grid.style.select_on_confirm = true;
    EXPECT_EQ(send(grid, press(Action::confirm)), Event::activated);

    hui::ui::Canvas view = canvas();
    grid.draw(view);
    EXPECT_GT(drawn, 0);
    EXPECT_LT(drawn, 40) << "only the rows in view are drawn";

    // The count changes under the grid (a search narrows it): the focus stays
    // inside, and the far end is as reachable as the start.
    grid.set_focus(49999);
    send(grid, idle());
    drawn = 0;
    highest = -1;
    grid.draw(view);
    EXPECT_EQ(highest, 49999);
    grid.set_count(10);
    EXPECT_EQ(grid.focus(), 9);

    // The light around the focused cell comes from the accent callback.
    int asked_for = -1;
    grid.accent = [&](int index)
    {
        asked_for = index;
        return hui::gfx::Color::rgb(0xff8800);
    };
    grid.set_focus(3);
    EXPECT_EQ(asked_for, 3);

    // set_items() takes the grid back.
    grid.set_items(make_items(5));
    EXPECT_EQ(grid.count(), 5);
    EXPECT_EQ(grid.items().size(), 5U);
}

TEST_F(ComponentsCollections, GridJumpsWithTheFocusedRowAtTheTop)
{
    GridView grid;
    grid.style.columns = 4;
    grid.content = [](hui::ui::Canvas &, const Rect &, const CardItem &, int, float) {};
    grid.set_count(4000);
    grid.set_bounds({100.0f, 100.0f, 900.0f, 900.0f}); // several rows in view
    const float top = grid.cell_rect(0).y;

    // set_focus() scrolls the least that shows the row: it ends at the bottom.
    grid.set_focus(2001);
    EXPECT_GT(grid.cell_rect(2001).y, top + 1.0f);
    // set_focus_at_top() puts that row first, with no glide.
    grid.set_focus_at_top(2001);
    EXPECT_EQ(grid.focus(), 2001);
    EXPECT_NEAR(grid.cell_rect(2001).y, top, 0.5f);
    // Near the end the list allows less: the last row stays inside the view.
    grid.set_focus_at_top(3999);
    const Rect last = grid.cell_rect(3999);
    EXPECT_GE(last.y, top - 0.5f);
    EXPECT_LE(last.y + last.h, grid.bounds().y + grid.bounds().h + 0.5f);
}

// The end of a long list stands on the foot of the view: a view of a row and
// three quarters stopped with the last one alone at its top, over an empty
// screen. Everywhere else the row at the top is whole.
TEST_F(ComponentsCollections, GridEndsOnTheFootOfTheView)
{
    for (const bool sections : {false, true})
    {
        for (const int tenths : {8, 10, 13, 18, 25, 31})
        {
            SCOPED_TRACE(std::to_string(tenths) + (sections ? ", in sections" : ""));
            GridView grid;
            grid.style.columns = 4;
            grid.set_items(make_items(38)); // ten rows, two in the last one
            const Rect bounds{100.0f, 100.0f, 900.0f, 5000.0f};
            grid.set_bounds(bounds);
            const float pad = grid.cell_rect(0).y - bounds.y;
            const float pitch = grid.cell_rect(4).y - grid.cell_rect(0).y;
            const float cell = grid.cell_rect(0).h;
            if (sections)
            {
                std::vector<hui::ui::GridSection> parts(2);
                parts[0].label = "Games";
                parts[1].first = 20;
                parts[1].label = "Homebrew";
                grid.set_sections(parts);
            }
            const float view = cell + static_cast<float>(tenths - 10) * 0.1f * pitch;
            grid.set_bounds({bounds.x, bounds.y, bounds.w, view + 2.0f * pad});
            const float top = bounds.y + pad;
            const float foot = top + view;
            grid.set_focus(37);
            const Rect last = grid.cell_rect(37);
            if (tenths < 10)
                EXPECT_NEAR(last.y, top, 0.5f); // taller than the view: from its top
            else
                EXPECT_NEAR(last.y + last.h, foot, 0.5f);
            // The thumb is at the end of its track.
            for (int i = 0; i < 90; ++i)
                grid.update(kFrame);
            list_.clear();
            hui::ui::Canvas page = canvas();
            grid.draw(page);
            std::vector<Rect> bars;
            for (const hui::gfx::Instance &one : list_.instances())
            {
                if (one.rect[0] > bounds.x + bounds.w && one.rect[2] < 8.0f)
                    bars.push_back({one.rect[0], one.rect[1], one.rect[2], one.rect[3]});
            }
            ASSERT_EQ(bars.size(), 2u);
            EXPECT_LT(bars[1].h, bars[0].h);
            EXPECT_NEAR(bars[1].y + bars[1].h, bars[0].y + bars[0].h, 0.5f);
            // Up again, a row at a time: the one in focus is whole.
            for (int row = 0; row < 9; ++row)
            {
                grid.handle(nav(Direction::up), feedback_);
                for (int i = 0; i < 90; ++i)
                    grid.update(kFrame);
                const Rect now = grid.cell_rect(grid.focus());
                EXPECT_GE(now.y, top - 0.5f);
                if (tenths > (sections ? 10 : 9)) // (a section's name is above it)
                    EXPECT_LE(now.y + now.h, foot + 0.5f);
            }
            EXPECT_EQ(grid.focus(), 1);
            grid.set_focus(12);
            EXPECT_GE(grid.cell_rect(12).y, top - 0.5f);
        }
    }
}

// However the card in focus grows (from its top, its middle or its foot), it
// and its ring stay inside the grid, in the first row and in the last.
TEST_F(ComponentsCollections, ACardStaysInItsGridWhereverItGrowsFrom)
{
    for (const float from : {0.0f, 0.5f, 1.0f})
    {
        SCOPED_TRACE(from);
        GridView grid;
        grid.style.columns = 4;
        grid.style.card.focus_scale = 1.4f;
        grid.style.card.grow_from = from;
        std::vector<CardItem> items = make_items(8); // two rows
        for (CardItem &item : items)
            item.bare = true;
        std::vector<Rect> tiles(items.size());
        grid.art = [&](hui::ui::Canvas &to, const Rect &art, float, const CardItem &item, float)
        {
            const std::size_t before = to.list.instances().size();
            to.list.rounded_rect(art, 0.0f, hui::gfx::Color::rgb(0xffffff));
            const auto &shape = to.list.instances()[before].rect;
            tiles[static_cast<std::size_t>(item.tag)] = {shape[0], shape[1], shape[2], shape[3]};
        };
        grid.set_items(items);
        grid.set_bounds({100.0f, 100.0f, 800.0f, 700.0f});
        grid.set_active(true);
        for (const int index : {1, 6})
        {
            SCOPED_TRACE(index);
            grid.set_focus(index);
            for (int i = 0; i < 120; ++i)
                grid.update(kFrame);
            hui::ui::Canvas page = canvas();
            grid.draw(page);
            const Rect &tile = tiles[static_cast<std::size_t>(index)];
            const Rect &other = tiles[static_cast<std::size_t>(index) + 1]; // of the same row
            EXPECT_NEAR(tile.h, other.h * 1.4f, 0.5f);
            // The whole card grows, its words too.
            const float tall = hui::ui::card_height(grid.style.card, other.w);
            EXPECT_NEAR(tile.y, other.y - tall * 0.4f * from - grid.style.card.lift, 0.5f);
            EXPECT_GT(tile.y, 100.0f);
            EXPECT_LT(tile.y + tall * 1.4f, 800.0f);
        }
    }
}

// One whose rows are all in view does not scroll: it has no thumb beside it,
// and cuts and fades nothing at its edges, whether it has sections or not.
TEST_F(ComponentsCollections, AGridThatFitsHasNoThumb)
{
    const auto thumb = [this](GridView &grid)
    {
        list_.clear();
        hui::ui::Canvas page = canvas();
        grid.draw(page);
        const Rect &bounds = grid.bounds();
        int bars = 0;
        for (const hui::gfx::Instance &one : list_.instances())
            bars += one.rect[0] > bounds.x + bounds.w && one.rect[2] < 8.0f ? 1 : 0;
        return bars > 0;
    };
    for (const bool sections : {false, true})
    {
        SCOPED_TRACE(sections);
        GridView grid;
        grid.style.columns = 4;
        grid.set_items(make_items(12)); // three rows
        if (sections)
        {
            std::vector<hui::ui::GridSection> parts(2);
            parts[0].label = "Games";
            parts[1].first = 4;
            parts[1].label = "Homebrew";
            grid.set_sections(parts);
        }
        const Rect bounds{100.0f, 100.0f, 900.0f, 5000.0f};
        grid.set_bounds(bounds);
        const Rect last = grid.cell_rect(11);
        const float pad =
            grid.cell_rect(0).y - bounds.y - (sections ? grid.style.section_gap : 0.0f);
        const float needs = last.y + last.h + pad - bounds.y;
        EXPECT_FALSE(thumb(grid));
        grid.set_bounds({bounds.x, bounds.y, bounds.w, needs});
        EXPECT_FALSE(thumb(grid));
        grid.set_bounds({bounds.x, bounds.y, bounds.w, needs - last.h * 0.5f});
        EXPECT_TRUE(thumb(grid));
        // The end of it is where the last row is whole, not where it is first.
        grid.set_focus(11);
        EXPECT_NEAR(grid.cell_rect(11).y, last.y - last.h * 0.5f, 0.5f);
    }
}

// Its bounds can change while it is on the screen. Higher or lower, its rows
// go along at once; with more or less room they glide to where they rest in
// it; and in another width, where every cell is another, they are there.
TEST_F(ComponentsCollections, GridGlidesInBoundsThatChange)
{
    GridView grid;
    grid.style.columns = 4;
    grid.set_items(make_items(38));
    const Rect tall{100.0f, 100.0f, 900.0f, 900.0f};
    grid.set_bounds(tall);
    grid.set_focus(20);
    const auto settle = [&]
    {
        for (int i = 0; i < 120; ++i)
            grid.update(kFrame);
    };
    settle();
    const Rect before = grid.cell_rect(20);
    ASSERT_LE(before.y + before.h, tall.y + tall.h);
    grid.set_bounds({100.0f, 40.0f, 900.0f, 900.0f});
    EXPECT_NEAR(grid.cell_rect(20).y, before.y - 60.0f, 0.5f);
    grid.set_bounds(tall);

    // Room for one row: the one in focus has to go up for it.
    const Rect low{100.0f, 100.0f, 900.0f, before.h + 60.0f};
    grid.set_bounds(low);
    EXPECT_NEAR(grid.cell_rect(20).y, before.y, 0.5f) << "not at once";
    grid.update(kFrame);
    float y = grid.cell_rect(20).y;
    for (int i = 0; i < 60; ++i)
    {
        grid.update(kFrame);
        EXPECT_LE(grid.cell_rect(20).y, y + 0.5f) << i;
        y = grid.cell_rect(20).y;
    }
    EXPECT_LE(y + before.h, low.y + low.h);
    EXPECT_LT(y, before.y - 60.0f);

    // Another width, or other sizes in the style, though a frame was drawn
    // since: no glide between cells of two sizes.
    const auto expect_there = [&]
    {
        const float there = grid.cell_rect(20).y;
        settle();
        EXPECT_NEAR(grid.cell_rect(20).y, there, 0.5f);
    };
    const Rect narrow{100.0f, 100.0f, 600.0f, 700.0f};
    grid.set_bounds(narrow);
    expect_there();
    grid.style.columns = 3;
    grid.update(kFrame);
    grid.set_bounds(narrow);
    expect_there();
    grid.style.gap_y = 60.0f;
    grid.set_bounds(narrow);
    expect_there();
}

// With nothing under it a grid shows the rows that go on past its foot, as far
// as run_on says. The row in focus is inside its bounds all the same.
TEST_F(ComponentsCollections, GridRunsOnPastItsFoot)
{
    GridView grid;
    grid.style.columns = 4;
    grid.set_items(make_items(38));
    grid.set_bounds({100.0f, 100.0f, 900.0f, 5000.0f});
    const float pitch = grid.cell_rect(4).y - grid.cell_rect(0).y;
    const Rect bounds{100.0f, 100.0f, 900.0f, pitch * 2.0f + 20.0f};
    grid.set_bounds(bounds);
    grid.set_focus(0);
    const auto drawn = [&](float *foot)
    {
        for (int i = 0; i < 120; ++i)
            grid.update(kFrame);
        list_.clear();
        list_.keep_text(true);
        hui::ui::Canvas page = canvas();
        grid.draw(page);
        list_.keep_text(false);
        *foot = 0.0f;
        for (const hui::gfx::Run &run : list_.runs())
            *foot = std::max(*foot, run.clipped ? run.clip.y + run.clip.h : 0.0f);
        const std::vector<std::string> &names = list_.kept_text();
        return std::find(names.begin(), names.end(), "Title 13") != names.end();
    };
    float foot = 0.0f;
    EXPECT_FALSE(drawn(&foot)) << "the fourth row is out of sight";
    EXPECT_NEAR(foot, bounds.y + bounds.h, 0.5f);
    grid.style.run_on = pitch * 1.5f;
    EXPECT_TRUE(drawn(&foot));
    EXPECT_NEAR(foot, bounds.y + bounds.h + pitch * 1.5f, 0.5f);
    for (int i = 0; i < 5; ++i)
    {
        grid.handle(nav(Direction::down), feedback_);
        drawn(&foot);
        const Rect focused = grid.cell_rect(grid.focus());
        EXPECT_LE(focused.y + focused.h, bounds.y + bounds.h + 0.5f) << i;
        EXPECT_GE(focused.y, bounds.y - 0.5f) << i;
    }
    EXPECT_EQ(grid.focus(), 20);
}

// A row that lacks less than its neighbours can spare of the room round them
// is whole: the grid moves by as much to give it the focus, not by a page.
TEST_F(ComponentsCollections, GridCountsARowThatIsNearlyInView)
{
    GridView grid;
    grid.style.columns = 4;
    grid.set_items(make_items(38));
    const Rect bounds{100.0f, 100.0f, 900.0f, 5000.0f};
    grid.set_bounds(bounds);
    const float pad = grid.cell_rect(0).y - bounds.y;
    const float pitch = grid.cell_rect(4).y - grid.cell_rect(0).y;
    const float cell = grid.cell_rect(0).h;
    ASSERT_GT(pad, 12.0f);
    const float top = bounds.y + pad;
    for (const float lacks : {0.0f, 1.0f, pad * 0.5f, pad * 0.7f, pad * 0.85f, pad})
    {
        SCOPED_TRACE(lacks);
        const float view = cell + pitch - lacks;
        grid.set_bounds({bounds.x, bounds.y, bounds.w, view + 2.0f * pad});
        grid.set_focus(0);
        EXPECT_NEAR(grid.cell_rect(0).y, top, 0.5f);
        grid.set_focus(4);
        const bool whole = lacks < pad * 0.75f;
        EXPECT_NEAR(grid.cell_rect(4).y, whole ? top + pitch - lacks : top, 0.5f);
        grid.set_focus(3);
        EXPECT_NEAR(grid.cell_rect(3).y, top, 0.5f);
    }
    // Under a section's name the same.
    grid.set_sections({hui::ui::GridSection{0, "Games"}});
    grid.set_bounds(bounds);
    const float named = grid.cell_rect(0).y - bounds.y - pad;
    ASSERT_GT(named, 0.0f);
    for (const float lacks : {0.0f, pad * 0.5f, pad * 0.7f, pad * 0.85f})
    {
        SCOPED_TRACE(lacks);
        grid.set_bounds({bounds.x, bounds.y, bounds.w, named + cell + pitch - lacks + 2.0f * pad});
        grid.set_focus(0);
        EXPECT_NEAR(grid.cell_rect(0).y, top + named, 0.5f);
        grid.set_focus(4);
        const float moved = top + named - grid.cell_rect(0).y;
        if (lacks < pad * 0.75f)
            EXPECT_NEAR(moved, lacks, 0.5f);
        else
            EXPECT_GT(moved, named); // the row before it is out of the view
    }
}

TEST_F(ComponentsCollections, GridEntranceStartsAtTheRowsInView)
{
    GridView grid;
    grid.style.columns = 4;
    grid.content = [](hui::ui::Canvas &view, const Rect &cell, const CardItem &, int, float)
    { view.list.ring(cell.cx(), cell.cy(), 20.0f, 4.0f, hui::gfx::Color::rgb(0xffffff)); };
    grid.set_count(40000);
    grid.set_bounds({100.0f, 100.0f, 900.0f, 400.0f});
    // The light the cells in view carry a moment after the entrance began.
    const auto arrived = [&](int index)
    {
        grid.set_focus_at_top(index);
        grid.enter();
        for (int i = 0; i < 12; ++i)
            grid.update(kFrame);
        hui::ui::Canvas view = canvas();
        grid.draw(view);
        float total = 0.0f;
        for (const hui::gfx::Instance &instance : list_.instances())
            total += instance.color_top[3];
        return total;
    };
    // A jump of thousands of rows arrives as quickly as the top of the list.
    const float at_top = arrived(0);
    EXPECT_GT(at_top, 0.0f);
    EXPECT_NEAR(arrived(30000), at_top, at_top * 0.01f);
}

TEST_F(ComponentsCollections, CarouselMovesAndRefusesAtItsEnds)
{
    EXPECT_EQ(send(shelf_, nav(Direction::left)), Event::refused);
    EXPECT_TRUE(asked(Cue::error));
    EXPECT_EQ(send(shelf_, held(Direction::left)), Event::refused);
    EXPECT_TRUE(feedback_.cues.empty());
    EXPECT_EQ(send(shelf_, nav(Direction::right)), Event::moved);
    EXPECT_TRUE(asked(Cue::focus));
    EXPECT_EQ(shelf_.focus(), 1);
    // Up and down are the screen's: untouched and silent.
    EXPECT_EQ(send(shelf_, nav(Direction::down)), Event::none);
    EXPECT_TRUE(feedback_.cues.empty());
    EXPECT_EQ(send(shelf_, press(Action::confirm)), Event::activated);
    EXPECT_TRUE(asked(Cue::select));
    // An end that is an exit reports instead of refusing.
    shelf_.style.exits.right = true;
    shelf_.set_focus(9);
    EXPECT_EQ(send(shelf_, nav(Direction::right)), Event::none);
    EXPECT_EQ(shelf_.exit(), Direction::right);
}

TEST_F(ComponentsCollections, CarouselModesPlaceTheFocus)
{
    const Rect bounds = shelf_.bounds();
    for (int i = 0; i < 5; ++i)
        send(shelf_, nav(Direction::right));
    // leading: the focused item rests `peek` from the left edge.
    Rect item = shelf_.item_rect(shelf_.focus());
    EXPECT_GE(item.x, bounds.x + shelf_.style.peek - 0.5f);
    EXPECT_LE(item.x, bounds.x + shelf_.style.peek + 20.0f);

    // centered: it sits in the middle, wherever it is in the row.
    shelf_.style.mode = CarouselMode::centered;
    for (int focus : {5, 0, 9})
    {
        shelf_.set_focus(focus);
        send(shelf_, idle());
        item = shelf_.item_rect(focus);
        EXPECT_NEAR(item.cx(), bounds.cx(), 1.0f) << focus;
    }
    EXPECT_GT(shelf_.preferred_height(), item.h);
}

// A row hung from the tops of its items: the one in focus is larger downwards
// and pushes those after it aside, and it is as large as focus_rect() says.
TEST_F(ComponentsCollections, ARowOfTilesGrowsDownFromItsTop)
{
    shelf_.style.card.text = CardText::none;
    shelf_.style.card.lift = 0.0f;
    shelf_.style.card.shadow = shelf_.style.card.ring = false;
    shelf_.style.card.focus_scale = 1.5f;
    shelf_.style.item_width = 100.0f;
    shelf_.style.gap = 10.0f;
    shelf_.style.stop_at_end = false;
    std::vector<Rect> tiles(6);
    shelf_.art = [&](hui::ui::Canvas &to, const Rect &art, float, const CardItem &item, float)
    {
        const std::size_t before = to.list.instances().size();
        to.list.rounded_rect(art, 0.0f, hui::gfx::Color::rgb(0xffffff));
        const auto &shape = to.list.instances()[before].rect;
        tiles[static_cast<std::size_t>(item.tag)] = {shape[0], shape[1], shape[2], shape[3]};
    };
    std::vector<CardItem> items = make_items(6);
    for (CardItem &item : items)
        item.bare = true;
    shelf_.set_items(items);
    const auto drawn = [&]()
    {
        std::fill(tiles.begin(), tiles.end(), Rect{});
        hui::ui::Canvas target = canvas();
        shelf_.draw(target);
        return tiles;
    };
    for (const float from : {0.0f, 0.5f})
    {
        SCOPED_TRACE(from);
        shelf_.style.card.grow_from = from;
        shelf_.set_bounds({100.0f, 100.0f, 1000.0f, 320.0f});
        EXPECT_FLOAT_EQ(shelf_.preferred_height(), 154.0f);
        shelf_.set_focus(0);
        send(shelf_, nav(Direction::right));
        const std::vector<Rect> row = drawn();
        const Rect &lead = row[1];
        EXPECT_NEAR(lead.w, 150.0f, 0.1f);
        EXPECT_NEAR(lead.h, 150.0f, 0.1f);
        EXPECT_NEAR(lead.y, 100.0f, 0.1f);
        EXPECT_NEAR(row[0].y, 100.0f + 50.0f * from, 0.1f);
        for (std::size_t i = 1; i < row.size(); ++i)
            EXPECT_NEAR(row[i].x - row[i - 1].x - row[i - 1].w, 10.0f, 0.1f) << i;
        const Rect said = shelf_.focus_rect();
        EXPECT_NEAR(said.x, lead.x, 0.1f);
        EXPECT_NEAR(said.y, lead.y, 0.1f);
        EXPECT_NEAR(said.w, lead.w, 0.1f);
        EXPECT_NEAR(said.h, lead.h, 0.1f);
    }
    // While it glides to the next one it says where that will rest, and where
    // its picture is on the way.
    shelf_.handle(nav(Direction::right), feedback_);
    const Rect rests = shelf_.focus_rect();
    for (int i = 0; i < 12; ++i)
    {
        shelf_.update(kFrame);
        const Rect now = drawn()[2];
        const Rect picture = shelf_.picture_rect();
        EXPECT_NEAR(picture.x, now.x, 0.1f) << i;
        EXPECT_NEAR(picture.y, now.y, 0.1f) << i;
        EXPECT_NEAR(picture.w, now.w, 0.1f) << i;
        EXPECT_NEAR(picture.h, now.h, 0.1f) << i;
    }
    for (int i = 0; i < 90; ++i)
        shelf_.update(kFrame);
    EXPECT_NEAR(drawn()[2].x, rests.x, 0.1f);

    // The focus elsewhere: the item goes back to its size and the row closes
    // up, unless the shelf keeps it.
    for (const bool keep : {false, true})
    {
        SCOPED_TRACE(keep);
        shelf_.style.keep_size = keep;
        shelf_.set_active(false);
        for (int i = 0; i < 90; ++i)
            shelf_.update(kFrame);
        const std::vector<Rect> row = drawn();
        EXPECT_NEAR(row[2].w, keep ? 150.0f : 100.0f, 0.1f);
        EXPECT_NEAR(row[3].x - row[2].x - row[2].w, 10.0f, 0.1f);
        EXPECT_NEAR(shelf_.focus_rect().w, row[2].w, 0.1f);
        EXPECT_NEAR(shelf_.focus_rect().x, row[2].x, 0.1f);
        EXPECT_NEAR(shelf_.picture_rect().w, row[2].w, 0.1f);
        EXPECT_NEAR(shelf_.picture_rect().x, row[2].x, 0.1f);
    }
    // A picture has its own place in its item, and an empty shelf none.
    shelf_.art_place = [](const CardItem &, const Rect &art)
    { return Rect{art.x + 20.0f, art.y + 30.0f, art.w - 40.0f, art.h - 30.0f}; };
    const Rect placed = drawn()[2];
    EXPECT_NEAR(shelf_.picture_rect().x, placed.x, 0.1f);
    EXPECT_NEAR(shelf_.picture_rect().y, placed.y, 0.1f);
    EXPECT_NEAR(shelf_.picture_rect().w, placed.w, 0.1f);
    EXPECT_NEAR(shelf_.picture_rect().h, placed.h, 0.1f);
    shelf_.set_items({});
    EXPECT_FLOAT_EQ(shelf_.picture_rect().w, 0.0f);
}

// A shadow that is cut off ends in a line: that of an item in focus is whole,
// above its shelf and below, however far it grows there.
TEST_F(ComponentsCollections, TheShadowOfWhatGrowsIsNotCut)
{
    shelf_.style.card.text = CardText::none;
    shelf_.style.card.focus_scale = 1.6f;
    shelf_.style.item_width = 160.0f;
    shelf_.set_items(make_items(6));
    int shadows = 0;
    for (const hui::ui::Theme &theme : hui::ui::themes())
    {
        SCOPED_TRACE(theme.id);
        shelf_.style.theme = theme;
        for (const float from : {0.0f, 0.5f, 1.0f})
        {
            shelf_.style.card.grow_from = from;
            shelf_.set_bounds({100.0f, 400.0f, 1000.0f, shelf_.preferred_height()});
            shelf_.set_focus(2);
            for (int i = 0; i < 90; ++i)
                shelf_.update(kFrame);
            list_.clear();
            hui::ui::Canvas target = canvas();
            shelf_.draw(target);
            for (const hui::gfx::Run &run : list_.runs())
            {
                for (std::uint32_t i = run.first; i < run.first + run.count; ++i)
                {
                    const hui::gfx::Instance &shape = list_.instances()[i];
                    if (!run.clipped ||
                        shape.params[3] != static_cast<float>(hui::gfx::Shape::shadow))
                        continue;
                    ++shadows;
                    const float soft = shape.params[2]; // it reaches past its body
                    EXPECT_LE(run.clip.y, shape.rect[1] - soft);
                    EXPECT_GE(run.clip.y + run.clip.h, shape.rect[1] + shape.rect[3] + soft);
                }
            }
        }
    }
    EXPECT_GT(shadows, 90);
}

// The ring is round the item as it stands: also while the focus is elsewhere,
// whether the shelf keeps the item large or lets it go.
TEST_F(ComponentsCollections, TheRingIsRoundTheItemAsItStands)
{
    shelf_.style.card.text = CardText::none;
    shelf_.style.card.focus_scale = 1.5f;
    shelf_.style.card.ring = true;
    shelf_.style.item_width = 100.0f;
    shelf_.set_items(make_items(6));
    shelf_.set_bounds({100.0f, 100.0f, 1000.0f, 320.0f});
    const auto ring = [&]()
    {
        for (int i = 0; i < 90; ++i)
            shelf_.update(kFrame);
        hui::ui::Canvas target = canvas();
        shelf_.draw(target);
        Rect widest;
        for (const hui::gfx::Instance &shape : list_.instances())
        {
            if (shape.border_color[3] > 0.0f && shape.rect[2] > widest.w)
                widest = {shape.rect[0], shape.rect[1], shape.rect[2], shape.rect[3]};
        }
        return widest;
    };
    const Rect lead = shelf_.focus_rect();
    const Rect round = ring();
    ASSERT_GT(round.w, lead.w);
    for (const bool keep : {true, false})
    {
        SCOPED_TRACE(keep);
        shelf_.style.keep_size = keep;
        shelf_.set_active(false);
        const Rect now = ring();
        const Rect item = shelf_.focus_rect();
        EXPECT_NEAR(item.w, keep ? 150.0f : 100.0f, 0.1f);
        EXPECT_NEAR(now.w - item.w, round.w - lead.w, 0.1f);
        EXPECT_NEAR(now.x - item.x, round.x - lead.x, 0.1f);
        EXPECT_NEAR(now.y - item.y, round.y - lead.y, 0.1f);
    }
}

// A shelf as wide as the screen whose row begins at the margin: the focused
// item always rests there, and those before it leave past the screen's edge
// with no fade.
TEST_F(ComponentsCollections, ARowCanBeginInsideItsShelf)
{
    shelf_.style.item_width = 100.0f;
    shelf_.style.gap = 10.0f;
    shelf_.style.card.focus_scale = 1.5f;
    shelf_.style.card.lift = 0.0f;
    shelf_.style.inset = shelf_.style.peek = 96.0f;
    shelf_.style.stop_at_end = false;
    shelf_.set_items(make_items(40));
    shelf_.set_bounds({0.0f, 100.0f, 1920.0f, 320.0f});
    for (const int focus : {0, 1, 7, 39})
    {
        SCOPED_TRACE(focus);
        shelf_.set_focus(focus);
        send(shelf_, idle());
        EXPECT_NEAR(shelf_.focus_rect().x, 96.0f, 0.1f);
        // The ones either side: a gap away, the one before past the margin.
        if (focus > 0)
            EXPECT_NEAR(shelf_.item_rect(focus - 1).x, 96.0f - 110.0f, 0.1f);
        if (focus < 39)
            EXPECT_NEAR(shelf_.item_rect(focus + 1).x, 96.0f + 160.0f, 0.1f);
    }
    // All that can be seen are drawn, and no more: of 100 in 1920 pixels.
    shelf_.set_focus(20);
    send(shelf_, idle());
    std::vector<int> drawn;
    shelf_.content = [&](hui::ui::Canvas &, const Rect &, const CardItem &item, int, float)
    { drawn.push_back(item.tag); };
    hui::ui::Canvas target = canvas();
    shelf_.draw(target);
    std::sort(drawn.begin(), drawn.end());
    ASSERT_FALSE(drawn.empty());
    for (int i = 0; i < 40; ++i)
    {
        const Rect at = shelf_.item_rect(i);
        const bool seen = at.x + at.w > 0.0f && at.x < 1920.0f;
        EXPECT_EQ(std::count(drawn.begin(), drawn.end(), i), seen ? 1 : 0) << i;
    }
    // A row that stops at its end has its last item at the right edge.
    shelf_.content = {};
    shelf_.style.stop_at_end = true;
    shelf_.set_focus(39);
    send(shelf_, idle());
    const Rect last = shelf_.focus_rect();
    EXPECT_NEAR(last.x + last.w, 1920.0f, 0.1f);
    // Only a leading row has that room: in the others the focus is elsewhere.
    shelf_.style.mode = CarouselMode::centered;
    shelf_.set_focus(20);
    send(shelf_, idle());
    EXPECT_NEAR(shelf_.focus_rect().cx(), 960.0f, 0.1f);
}

// The dots of a paged shelf stand clear of the item that grows over the row's
// foot, by as much whichever way it grows.
TEST_F(ComponentsCollections, TheDotsKeepClearOfWhatGrows)
{
    shelf_.style.mode = CarouselMode::paged;
    shelf_.style.card.focus_scale = 1.4f;
    shelf_.style.card.lift = 0.0f;
    shelf_.title.clear();
    float foot = 0.0f;
    for (const float from : {0.0f, 0.5f, 1.0f})
    {
        SCOPED_TRACE(from);
        shelf_.style.card.grow_from = from;
        shelf_.set_bounds({100.0f, 100.0f, 1000.0f, 700.0f});
        send(shelf_, idle());
        hui::ui::Canvas target = canvas();
        shelf_.draw(target);
        const hui::gfx::Instance &dot = list_.instances().back();
        ASSERT_NEAR(dot.rect[3], shelf_.style.dot_size, 0.01f);
        const Rect lead = shelf_.focus_rect();
        EXPECT_NEAR(dot.rect[1] - lead.y - lead.h, shelf_.style.dots_gap, 0.1f);
        if (from > 0.0f)
            EXPECT_NEAR(dot.rect[1], foot, 0.1f); // the shelf is as tall either way
        foot = dot.rect[1];
    }
}

TEST_F(ComponentsCollections, CarouselPagedTurnsAPageAtATime)
{
    shelf_.style.mode = CarouselMode::paged;
    shelf_.style.per_page = 3;
    shelf_.set_focus(0);
    EXPECT_EQ(shelf_.pages(), 4);
    const float first = shelf_.item_rect(0).x;
    send(shelf_, nav(Direction::right));
    EXPECT_TRUE(asked(Cue::focus));
    send(shelf_, nav(Direction::right));
    // Moving inside a page does not scroll the row.
    EXPECT_FLOAT_EQ(shelf_.item_rect(0).x, first);
    EXPECT_EQ(shelf_.page(), 0);
    EXPECT_EQ(send(shelf_, nav(Direction::right)), Event::moved);
    EXPECT_TRUE(asked(Cue::tab)); // a page turn has its own cue
    EXPECT_EQ(shelf_.page(), 1);
    EXPECT_LT(shelf_.item_rect(0).x, first - 100.0f);
    const Rect item = shelf_.item_rect(shelf_.focus());
    EXPECT_GE(item.x, shelf_.bounds().x - 0.5f);
    EXPECT_LE(item.x + item.w, shelf_.bounds().x + shelf_.bounds().w + 0.5f);
}

TEST_F(ComponentsCollections, CarouselWrapsAsARowOrAsARing)
{
    // A row runs back to its other end, but not on a held direction.
    shelf_.style.wrap = true;
    EXPECT_EQ(send(shelf_, held(Direction::left)), Event::refused);
    EXPECT_EQ(send(shelf_, nav(Direction::left)), Event::moved);
    EXPECT_EQ(shelf_.focus(), 9);
    EXPECT_EQ(send(shelf_, nav(Direction::right)), Event::moved);
    EXPECT_EQ(shelf_.focus(), 0);

    // A centered shelf with enough items is a ring: it keeps turning, and the
    // focused item is in the middle on either side of the seam.
    shelf_.style.mode = CarouselMode::centered;
    shelf_.set_focus(0);
    EXPECT_EQ(send(shelf_, held(Direction::left)), Event::moved);
    EXPECT_EQ(shelf_.focus(), 9);
    EXPECT_NEAR(shelf_.item_rect(9).cx(), shelf_.bounds().cx(), 1.0f);
    EXPECT_EQ(send(shelf_, nav(Direction::right)), Event::moved);
    EXPECT_EQ(shelf_.focus(), 0);
    EXPECT_NEAR(shelf_.item_rect(0).cx(), shelf_.bounds().cx(), 1.0f);
}

TEST_F(ComponentsCollections, DrawsInEveryThemeAndVariant)
{
    grid_.item(1).badge = "NEW";
    grid_.item(1).selected = true;
    grid_.item(2).progress = 0.4f;
    grid_.item(3).disabled = true;
    shelf_.title = "A shelf";
    hui::ui::Card card;
    int slot_calls = 0;
    for (const hui::ui::Theme &theme : hui::ui::themes())
    {
        for (int variant = 0; variant < 4; ++variant)
        {
            const CardText text =
                variant == 0 ? CardText::below : (variant == 1 ? CardText::over : CardText::none);
            grid_.style.theme = theme;
            grid_.style.card.text = text;
            grid_.style.card.plate = variant == 2;
            grid_.style.card.glow = variant == 1;
            grid_.style.card.dim = variant == 1 ? 0.4f : 0.0f;
            grid_.style.columns = 3 + variant;
            grid_.style.reduced_motion = variant == 3;
            grid_.content = nullptr;
            grid_.art = nullptr;
            if (variant == 3)
                grid_.content =
                    [&](hui::ui::Canvas &to, const Rect &cell, const CardItem &, int, float)
                {
                    ++slot_calls;
                    to.list.rounded_rect(cell, 0.0f, theme.surface);
                };
            if (variant == 2)
                grid_.art =
                    [&](hui::ui::Canvas &to, const Rect &art, float radius, const CardItem &, float)
                {
                    ++slot_calls;
                    to.list.rounded_rect(art, radius, theme.accent);
                };
            std::vector<hui::ui::GridSection> sections;
            if (variant == 1)
            {
                sections.resize(2);
                sections[0].label = "Games";
                sections[1].first = 4;
                sections[1].label = "Homebrew";
            }
            grid_.set_sections(sections);
            send(grid_, variant % 2 == 0 ? nav(Direction::right) : nav(Direction::down));
            hui::ui::Canvas grid_target = canvas();
            grid_.draw(grid_target);
            expect_drawn(theme.id);

            shelf_.style.theme = theme;
            shelf_.style.mode = variant == 0
                                    ? CarouselMode::leading
                                    : (variant == 1 ? CarouselMode::centered : CarouselMode::paged);
            shelf_.style.per_page = variant == 3 ? 1 : 0;
            shelf_.style.wrap = variant == 1;
            shelf_.style.card.text = text;
            shelf_.style.neighbour_fade = variant == 1 ? 0.25f : 0.0f;
            shelf_.set_active(variant != 2);
            send(shelf_, nav(Direction::right));
            hui::ui::Canvas shelf_target = canvas();
            shelf_.draw(shelf_target);
            expect_drawn(theme.id);

            card.style.theme = theme;
            card.style.text = text;
            card.style.plate = variant == 2;
            hui::ui::Canvas card_target = canvas();
            card.draw(card_target, {40.0f, 40.0f, 300.0f, card.height_for(300.0f)},
                      grid_.items()[1], 0.25f * static_cast<float>(variant + 1),
                      variant == 1 ? 1.0f : 0.0f);
            expect_drawn(theme.id);
        }
    }
    EXPECT_GT(slot_calls, 0);

    // Nothing to show is not an error.
    GridView empty;
    EXPECT_EQ(empty.handle(nav(Direction::right), feedback_), Event::none);
    empty.update(kFrame);
    hui::ui::Canvas target = canvas();
    empty.draw(target);
    Carousel bare;
    EXPECT_EQ(bare.handle(nav(Direction::right), feedback_), Event::none);
    bare.update(kFrame);
    bare.draw(target);
    EXPECT_TRUE(list_.empty());
}

// A picture that does not fill its card lies straight on the page: in no
// theme is there a bed under it, nor a bed's outline across it.
// Where a picture of another shape is in its card: on the bottom edge of the
// art's rectangle, half as high (a wide box among square icons).
Rect on_the_floor(const CardItem &item, const Rect &art)
{
    if (item.tag % 2 == 0)
        return art;
    return {art.x - 8.0f, art.y + art.h * 0.5f, art.w + 16.0f, art.h * 0.5f};
}

// A picture of another shape than its card: its surface, its marks and the
// focus keep to it, and the words stay where the other cards have theirs.
TEST_F(ComponentsCollections, ACardKeepsToThePlaceOfItsPicture)
{
    hui::ui::Card card;
    card.style.focus_scale = 1.0f;
    card.style.lift = 0.0f;
    card.style.glow = false;
    Rect given{};
    card.art = [&given](hui::ui::Canvas &, const Rect &art, float, const CardItem &, float)
    { given = art; };
    CardItem item = make_items(2)[1];
    const Rect all{200.0f, 300.0f, 240.0f, card.height_for(240.0f)};
    for (const hui::ui::Theme &theme : hui::ui::themes())
    {
        SCOPED_TRACE(theme.name);
        card.style.theme = theme;
        const auto words = [&]()
        {
            hui::ui::Canvas target = canvas();
            list_.keep_text(true);
            card.draw(target, all, item, 1.0f);
            list_.keep_text(false);
            return list_.kept_text_at();
        };
        card.art_place = {};
        const auto usual = words();
        const Rect whole = given;
        card.art_place = on_the_floor;
        const auto placed = words();
        // Half as high as the art's rectangle and a little wider, on its
        // bottom edge (less an edge of the look's own, inside it).
        EXPECT_NEAR(given.h, 120.0f - (240.0f - whole.h), 0.01f);
        EXPECT_NEAR(given.w, whole.w + 16.0f, 0.01f);
        EXPECT_NEAR(given.y + given.h, whole.y + whole.h, 0.01f);
        ASSERT_EQ(placed.size(), usual.size());
        for (std::size_t i = 0; i < usual.size(); ++i)
        {
            EXPECT_FLOAT_EQ(placed[i].x, usual[i].x);
            EXPECT_FLOAT_EQ(placed[i].y, usual[i].y);
        }
        // Hung at the top of it, the words are where they were all the same.
        card.art_place = [](const CardItem &, const Rect &art)
        { return Rect{art.x, art.y, art.w, art.h * 0.5f}; };
        const auto hung = words();
        ASSERT_EQ(hung.size(), usual.size());
        for (std::size_t i = 0; i < usual.size(); ++i)
            EXPECT_NEAR(hung[i].y, usual[i].y, 0.01f);
        // A picture with an edge of its own (a game's case) gets none of the
        // look's: all of its place is its own.
        item.bare = true;
        words();
        EXPECT_FLOAT_EQ(given.w, 240.0f);
        EXPECT_FLOAT_EQ(given.h, 120.0f);
        item.bare = false;
        card.art_place = on_the_floor;
        // Nothing of the card is left where the picture is not: no surface,
        // no ring, no light.
        hui::ui::Canvas target = canvas();
        hui::ui::CardState state;
        state.focus = 1.0f;
        state.selected = 1.0f;
        item.title.clear();
        card.draw(target, all, item, state);
        const float reach = hui::ui::card_ring_reach(theme) + 60.0f; // a glow is soft
        EXPECT_GT(extent(list_).y, all.y + 120.0f - reach);
        item.title = "Title 1";
    }
}

// The one ring of a grid or a shelf takes the shape of the picture under it,
// and on its way from one to another the shapes between.
TEST_F(ComponentsCollections, TheRingTakesTheShapeOfThePictureItGoesTo)
{
    const auto card_of = [](const Rect &cell)
    { return hui::ui::card_art(hui::ui::CardLook{}, cell); };
    const auto top_of_ring = [&](const auto &collection)
    {
        // The ring is what is drawn last.
        hui::ui::Canvas target = canvas();
        collection.draw(target);
        const hui::gfx::Instance &ring = list_.instances().back();
        return Rect{ring.rect[0], ring.rect[1], ring.rect[2], ring.rect[3]};
    };
    const auto glides = [&](auto &collection, const Rect &from, const Rect &to)
    {
        // From the first, whole, to the second, half as high.
        for (int frame = 0; frame < 90; ++frame)
            collection.update(kFrame);
        const Rect before = top_of_ring(collection);
        EXPECT_NEAR(before.h / before.w, from.h / from.w, 0.06f);
        EXPECT_EQ(collection.handle(nav(Direction::right), feedback_), Event::moved);
        float height = before.h;
        int between = 0;
        for (int frame = 0; frame < 60; ++frame)
        {
            collection.update(kFrame);
            const Rect now = top_of_ring(collection);
            EXPECT_LE(now.h, height + 0.5f);
            between += now.h < before.h - 4.0f && now.h > before.h * 0.55f ? 1 : 0;
            height = now.h;
        }
        EXPECT_GE(between, 1);
        const Rect after = top_of_ring(collection);
        EXPECT_NEAR(after.h / after.w, to.h / to.w, 0.06f);
        EXPECT_NEAR(after.y + after.h, before.y + before.h, 1.0f);
    };
    grid_.style.card.focus_scale = shelf_.style.card.focus_scale = 1.0f;
    grid_.style.card.badge_corner = shelf_.style.card.badge_corner = hui::ui::CardCorner::top_right;
    grid_.style.scroll_thumb = false;
    shelf_.style.dots = false;
    grid_.art_place = shelf_.art_place = on_the_floor;
    const std::vector<CardItem> items = make_items(2);
    const Rect cell = card_of(grid_.cell_rect(0));
    glides(grid_, on_the_floor(items[0], cell), on_the_floor(items[1], cell));
    const Rect place = card_of(shelf_.item_rect(0));
    glides(shelf_, on_the_floor(items[0], place), on_the_floor(items[1], place));
}

// A picture the screen has taken somewhere else for a while leaves the words
// of its card behind and nothing more, in a card, a grid and a shelf; and one
// that does not fill its place gets less of the light, which would show beside
// it. The ring stays with that.
TEST_F(ComponentsCollections, NothingIsLeftWhereAPictureWasTakenFrom)
{
    CardItem item = make_items(1)[0];
    item.subtitle = "Subtitle";
    item.badge = "NEW";
    item.progress = 0.5f;
    item.selected = true;
    item.accent = hui::gfx::Color::rgb(0x12ab34);
    int pictures = 0;
    const hui::ui::CardArt art = [&](hui::ui::Canvas &, const Rect &, float, const CardItem &,
                                     float) { ++pictures; };
    struct Drawn
    {
        std::size_t shapes = 0; // but for the words
        float glow = 0.0f;      // of the item's colour
        std::vector<std::string> words;
    };
    const auto look_at = [&](const auto &draw)
    {
        hui::ui::Canvas target = canvas();
        list_.keep_text(true);
        draw(target);
        list_.keep_text(false);
        Drawn drawn;
        drawn.words = list_.kept_text();
        for (const hui::gfx::Instance &one : list_.instances())
        {
            const auto shape = static_cast<hui::gfx::Shape>(static_cast<int>(one.params[3]));
            drawn.shapes += shape == hui::gfx::Shape::glyph ? 0u : 1u;
            if (shape == hui::gfx::Shape::shadow && std::fabs(one.color_top[1] - 0.67f) < 0.02f &&
                std::fabs(one.color_top[0] - 0.07f) < 0.02f)
                drawn.glow += one.color_top[3];
        }
        return drawn;
    };
    hui::ui::Card card;
    grid_.set_bounds({200.0f, 200.0f, 900.0f, 600.0f});
    shelf_.set_bounds({200.0f, 200.0f, 900.0f, 500.0f});
    for (const hui::ui::Theme &theme : hui::ui::themes())
    {
        const auto check = [&](const char *where, auto &one, const auto &draw)
        {
            SCOPED_TRACE(std::string(theme.id) + ", " + where);
            one.style.theme = theme;
            hui::ui::CardLook &look = [&]() -> hui::ui::CardLook &
            {
                if constexpr (requires { one.style.card; })
                    return one.style.card;
                else
                    return one.style;
            }();
            look.glow = look.ring = look.shadow = true;
            one.art = art;
            item.away = false;
            item.light = 1.0f;
            pictures = 0;
            const Drawn whole = draw();
            EXPECT_EQ(pictures, 1);
            EXPECT_GT(whole.glow, 0.0f);
            item.light = 0.0f;
            const Drawn dark = draw();
            EXPECT_FLOAT_EQ(dark.glow, 0.0f);
            EXPECT_EQ(dark.words, whole.words);
            EXPECT_GT(dark.shapes, 0u);
            item.light = 0.5f;
            EXPECT_LT(draw().glow, whole.glow);
            item.light = 1.0f;
            item.away = true;
            pictures = 0;
            const Drawn left = draw();
            EXPECT_EQ(pictures, 0);
            EXPECT_EQ(left.shapes, 0u);
            // Its name and the line under it; the badge was on the picture.
            ASSERT_EQ(whole.words.size(), 3u);
            EXPECT_EQ(left.words,
                      std::vector<std::string>(whole.words.begin() + 1, whole.words.end()));
            // Words that lay over it have gone with it.
            look.text = CardText::over;
            const Drawn over = draw();
            EXPECT_EQ(over.shapes, 0u);
            EXPECT_TRUE(over.words.empty());
            look.text = CardText::below;
            // A plate holds the words, and the focus is round that.
            look.plate = true;
            const Drawn plate = draw();
            EXPECT_EQ(pictures, 0);
            EXPECT_GT(plate.shapes, 0u);
            EXPECT_GT(plate.glow, 0.0f);
            look.plate = false;
        };
        check("a card", card,
              [&]
              {
                  return look_at(
                      [&](hui::ui::Canvas &to) {
                          card.draw(to, {200.0f, 200.0f, 240.0f, card.height_for(240.0f)}, item,
                                    1.0f);
                      });
              });
        const auto in = [&](auto &one)
        {
            return [&]
            {
                one.set_items({item});
                one.set_active(true);
                for (int i = 0; i < 90; ++i)
                    one.update(kFrame);
                return look_at([&](hui::ui::Canvas &to) { one.draw(to); });
            };
        };
        check("a grid", grid_, in(grid_));
        check("a shelf", shelf_, in(shelf_));
    }
}

TEST_F(ComponentsCollections, APictureOfItsOwnShapeHasNoOutline)
{
    hui::ui::CardLook look;
    look.text = CardText::none;
    CardItem item;
    item.bare = true;
    for (const hui::ui::Theme &theme : hui::ui::themes())
    {
        hui::ui::ComponentStyle style;
        style.theme = theme;
        hui::ui::Canvas target = canvas();
        hui::ui::draw_card(target, style, look, {40.0f, 40.0f, 300.0f, 300.0f}, item, {},
                           [](hui::ui::Canvas &, const Rect &, float, const CardItem &, float) {});
        EXPECT_TRUE(list_.empty()) << theme.id;
    }
}

} // namespace
