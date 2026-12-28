// ORION Media Center - Tests: TabBar, SideNav, Breadcrumb, PageDots and Menu behaviour.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "component_fixture.hpp"
#include "concepts/components/page.hpp"
#include "ui/components/breadcrumb.hpp"
#include "ui/components/menu.hpp"
#include "ui/components/page_dots.hpp"
#include "ui/components/sidenav.hpp"
#include "ui/components/tabs.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

namespace
{

using hui::Action;
using hui::Direction;
using hui::audio::Cue;
using hui::gfx::Rect;
using hui::ui::Breadcrumb;
using hui::ui::Event;
using hui::ui::Menu;
using hui::ui::MenuItem;
using hui::ui::MenuSide;
using hui::ui::NavEntry;
using hui::ui::PageDots;
using hui::ui::SideNav;
using hui::ui::TabBar;

class ComponentsNavigation : public hui::testing::ComponentFixture
{
  protected:
    ComponentsNavigation()
    {
        tabs_.set_tabs(
            {{"Overview"}, {"Saves", 3}, {"Locked", 0, true}, {"Trophies"}, {"Add-ons"}});
        tabs_.set_bounds({400.0f, 300.0f, 900.0f, 56.0f});

        std::vector<NavEntry> entries(5);
        entries[0].label = "Home";
        entries[1].label = "Library";
        entries[2].label = "Friends";
        entries[2].section = "Social";
        entries[3].label = "Offline";
        entries[3].disabled = true;
        entries[4].label = "Collapse";
        entries[4].action = true;
        rail_.style.footer = true;
        rail_.set_entries(entries);
        rail_.set_bounds({96.0f, 240.0f, 0.0f, 700.0f});

        dots_.set_count(4);
        dots_.set_bounds({400.0f, 880.0f, 900.0f, 30.0f});

        std::vector<MenuItem> items(6);
        items[0].label = "Open";
        items[1].label = "Pin to home";
        items[1].checkable = true;
        items[2].separator = true;
        items[3].label = "Move";
        items[3].disabled = true;
        items[4].label = "Rename";
        items[5].label = "Remove";
        items[5].danger = true;
        menu_.set_items(items);
    }

    // Sends one input to a component, then lets it animate for half a second.
    template <typename Component> Event send(Component &component, const hui::InputFrame &input)
    {
        feedback_.clear();
        const Event event = component.handle(input, feedback_);
        settle(component);
        return event;
    }
    template <typename Component> void settle(Component &component, int frames = 30)
    {
        for (int i = 0; i < frames; ++i)
            component.update(kFrame);
    }
    static hui::InputFrame held(Direction direction)
    {
        hui::InputFrame input = nav(direction);
        input.nav_repeat = true;
        return input;
    }
    // A menu of this many entries, a line after every sixth.
    static std::vector<MenuItem> entries(int count)
    {
        std::vector<MenuItem> items;
        for (int i = 0; i < count; ++i)
        {
            if (i > 0 && i % 6 == 0)
                items.emplace_back().separator = true;
            items.emplace_back().label = "Entry " + std::to_string(i);
        }
        return items;
    }
    // The entries drawn now, by where their labels are: each has to be on
    // the row the menu says it has.
    std::vector<int> drawn()
    {
        list_.keep_text(true);
        hui::ui::Canvas page = canvas();
        menu_.draw(page);
        std::vector<int> indices;
        for (std::size_t i = 0; i < list_.kept_text().size(); ++i)
        {
            const auto &items = menu_.items();
            const auto found =
                std::find_if(items.begin(), items.end(), [&](const MenuItem &item)
                             { return !item.separator && item.label == list_.kept_text()[i]; });
            if (found == items.end())
                continue;
            indices.push_back(static_cast<int>(found - items.begin()));
            const Rect row = menu_.row_rect(indices.back());
            const float baseline = list_.kept_text_at()[i].y;
            EXPECT_GT(baseline, row.cy()) << found->label;
            EXPECT_LT(baseline, row.y + row.h) << found->label;
        }
        return indices;
    }

    TabBar tabs_;
    SideNav rail_;
    Breadcrumb crumbs_;
    PageDots dots_;
    Menu menu_;
};

TEST_F(ComponentsNavigation, TabBarChangesTabAndGlidesToIt)
{
    feedback_.clear();
    EXPECT_EQ(tabs_.handle(nav(Direction::right), feedback_), Event::changed);
    EXPECT_EQ(tabs_.active(), 1);
    EXPECT_TRUE(asked(Cue::tab));
    // The value a screen slides its content with is on its way, not there.
    tabs_.update(kFrame);
    EXPECT_GT(tabs_.active_value(), 0.0f);
    EXPECT_LT(tabs_.active_value(), 1.0f);
    settle(tabs_, 90);
    EXPECT_FLOAT_EQ(tabs_.active_value(), 1.0f);
    // Up, down and the buttons are the screen's: the bar leaves them alone.
    EXPECT_EQ(send(tabs_, nav(Direction::down)), Event::none);
    EXPECT_EQ(send(tabs_, press(Action::confirm)), Event::none);
}

TEST_F(ComponentsNavigation, TabBarSkipsDisabledRefusesAtEndsAndWraps)
{
    EXPECT_EQ(send(tabs_, nav(Direction::left)), Event::refused);
    EXPECT_TRUE(asked(Cue::error));
    EXPECT_EQ(send(tabs_, held(Direction::left)), Event::refused);
    EXPECT_TRUE(feedback_.cues.empty());

    send(tabs_, nav(Direction::right));
    EXPECT_EQ(send(tabs_, nav(Direction::right)), Event::changed);
    EXPECT_EQ(tabs_.active(), 3) << "the disabled tab is stepped over";

    tabs_.set_active(4);
    EXPECT_EQ(send(tabs_, nav(Direction::right)), Event::refused);
    tabs_.style.wrap = true;
    EXPECT_EQ(send(tabs_, nav(Direction::right)), Event::changed);
    EXPECT_EQ(tabs_.active(), 0);
}

TEST_F(ComponentsNavigation, TabBarIsDrivenByStepAndSetActiveAndScrollsToTheActiveTab)
{
    // What a screen does on L2 and R2.
    feedback_.clear();
    EXPECT_EQ(tabs_.step(1, idle(), feedback_), Event::changed);
    EXPECT_TRUE(asked(Cue::tab));
    feedback_.clear();
    tabs_.set_active(4);
    EXPECT_TRUE(feedback_.cues.empty()) << "set_active is silent";
    EXPECT_EQ(tabs_.active(), 4);
    tabs_.set_active(0, true);
    EXPECT_FLOAT_EQ(tabs_.active_value(), 0.0f);

    // Too narrow for five tabs: the row scrolls so the active one is inside.
    tabs_.set_bounds({400.0f, 300.0f, 300.0f, 56.0f});
    for (int index : {0, 3, 4})
    {
        tabs_.set_active(index);
        settle(tabs_, 120);
        const Rect tab = tabs_.tab_rect(fonts_, index);
        EXPECT_GE(tab.x, 400.0f - 0.5f) << index;
        EXPECT_LE(tab.x + tab.w, 700.0f + 0.5f) << index;
    }
    // Restyling keeps the state.
    tabs_.style.theme = hui::ui::themes()[5];
    tabs_.style.kind = hui::ui::TabKind::boxed;
    EXPECT_EQ(tabs_.active(), 4);
}

// A row a little too wide for its bounds closes up before it scrolls: one that
// scrolls by a few pixels cuts its first tab to show the room after its last.
TEST_F(ComponentsNavigation, TabBarClosesUpBeforeItScrolls)
{
    const auto row = [&]()
    {
        std::vector<Rect> tabs;
        for (int i = 0; i < 5; ++i)
            tabs.push_back(tabs_.tab_rect(fonts_, i));
        return tabs;
    };
    const auto words = [&]()
    {
        hui::ui::Canvas target = canvas();
        list_.keep_text(true);
        tabs_.draw(target);
        list_.keep_text(false);
        return list_.kept_text();
    };
    tabs_.set_active(4, true);
    for (const auto kind : {hui::ui::TabKind::underline, hui::ui::TabKind::pill,
                            hui::ui::TabKind::segmented, hui::ui::TabKind::boxed})
    {
        for (const auto width : {hui::ui::TabWidth::fit, hui::ui::TabWidth::equal})
        {
            SCOPED_TRACE(std::to_string(static_cast<int>(kind)) + " " +
                         std::to_string(static_cast<int>(width)));
            tabs_.style.kind = kind;
            tabs_.style.width = width;
            tabs_.style.give = 0.0f;
            tabs_.set_bounds({400.0f, 300.0f, 4000.0f, 56.0f});
            const std::vector<Rect> wide = row();
            for (const Rect &tab : wide)
                EXPECT_EQ(std::fabs(tab.w - wide[0].w) < 0.1f || &tab == wide.data(),
                          width == hui::ui::TabWidth::equal || &tab == wide.data());
            const std::vector<std::string> said = words();
            const float total = wide[4].x + wide[4].w - wide[0].x;
            // Thirty pixels too few: it scrolls, or gives six a tab.
            tabs_.set_bounds({400.0f, 300.0f, total - 30.0f, 56.0f});
            EXPECT_NEAR(row()[0].x, 370.0f, 0.1f);
            tabs_.style.give = 10.0f;
            const std::vector<Rect> close = row();
            EXPECT_NEAR(close[0].x, 400.0f, 0.1f);
            EXPECT_NEAR(close[4].x + close[4].w, 400.0f + total - 30.0f, 0.1f);
            for (std::size_t i = 0; i < close.size(); ++i)
                EXPECT_NEAR(close[i].w, wide[i].w - 6.0f, 0.1f) << i;
            EXPECT_EQ(words(), said) << "every label whole";
            // It gives what it has and no more: past that it scrolls, with the
            // room its tabs are to have.
            tabs_.set_bounds({400.0f, 300.0f, total - 99.0f, 56.0f});
            EXPECT_NEAR(row()[0].x, 400.0f, 0.1f);
            EXPECT_EQ(words(), said);
            tabs_.set_bounds({400.0f, 300.0f, total - 101.0f, 56.0f});
            EXPECT_NEAR(row()[0].x, 299.0f, 0.1f);
            EXPECT_NEAR(row()[0].w, wide[0].w, 0.1f);
            // A tab no narrower than it may be has nothing to give.
            tabs_.style.min_width = 2000.0f;
            EXPECT_FLOAT_EQ(row()[0].w, 2000.0f);
            tabs_.style.min_width = 0.0f;
            // Nor can it give more than there is.
            tabs_.style.give = 500.0f;
            tabs_.set_bounds({400.0f, 300.0f, total - 5.0f * 2.0f * tabs_.style.padding, 56.0f});
            EXPECT_NEAR(row()[0].x, 400.0f, 0.1f);
            EXPECT_NEAR(row()[1].x,
                        400.0f + wide[0].w - 2.0f * tabs_.style.padding +
                            (kind == hui::ui::TabKind::segmented ? 0.0f : tabs_.style.gap),
                        0.1f);
            EXPECT_EQ(words(), said);
        }
    }
}

// The row is cut where it goes on. Where it ends the ring, its light and a
// tab's shadow reach over the bounds: they were cut off at the first tab and at
// the last one.
TEST_F(ComponentsNavigation, TabBarCutsNothingAtItsEnds)
{
    tabs_.set_bounds({400.0f, 300.0f, 300.0f, 56.0f}); // too narrow for its tabs
    tabs_.set_focused(true);
    struct Seen
    {
        float left = 9999.0f; // how far what is drawn reaches
        float right = -9999.0f;
        float from = -9999.0f; // and what of that is let through
        float to = 9999.0f;
    };
    const auto look = [&]()
    {
        hui::ui::Canvas target = canvas();
        tabs_.draw(target);
        Seen seen;
        for (const hui::gfx::Run &run : list_.runs())
        {
            for (std::uint32_t i = run.first; i < run.first + run.count; ++i)
            {
                const hui::gfx::Instance &shape = list_.instances()[i];
                const bool glows = shape.params[3] == static_cast<float>(hui::gfx::Shape::shadow);
                const float soft = glows ? shape.params[2] : 0.0f; // it reaches past its body
                seen.left = std::min(seen.left, shape.rect[0] - soft);
                seen.right = std::max(seen.right, shape.rect[0] + shape.rect[2] + soft);
                EXPECT_TRUE(run.clipped);
                seen.from = std::max(seen.from, run.clip.x);
                seen.to = std::min(seen.to, run.clip.x + run.clip.w);
            }
        }
        return seen;
    };
    for (const hui::ui::Theme &theme : hui::ui::themes())
    {
        for (const auto kind : {hui::ui::TabKind::underline, hui::ui::TabKind::boxed})
        {
            SCOPED_TRACE(std::string(theme.name) + " " + std::to_string(static_cast<int>(kind)));
            tabs_.style.theme = theme;
            tabs_.style.kind = kind;
            tabs_.style.track = false;
            tabs_.set_active(0, true);
            settle(tabs_, 90);
            const Seen first = look();
            EXPECT_LE(first.from, first.left);
            EXPECT_FLOAT_EQ(first.to, 700.0f) << "it goes on there";
            tabs_.set_active(4, true);
            settle(tabs_, 90);
            const Seen last = look();
            EXPECT_GE(last.to, last.right);
            EXPECT_FLOAT_EQ(last.from, 400.0f);
        }
    }
}

// A bar can be its labels alone: no counts after them, no room kept for the
// counts, and no bar under the active one.
TEST_F(ComponentsNavigation, TabBarCanBeItsLabelsAlone)
{
    const auto words = [&]()
    {
        hui::ui::Canvas target = canvas();
        list_.keep_text(true);
        tabs_.draw(target);
        list_.keep_text(false);
        return list_.kept_text();
    };
    tabs_.style.kind = hui::ui::TabKind::underline;
    const auto shows = [](const std::vector<std::string> &kept, const char *text)
    { return std::find(kept.begin(), kept.end(), text) != kept.end(); };
    EXPECT_TRUE(shows(words(), "3"));
    const float counted = tabs_.tab_rect(fonts_, 1).w;
    const float plain = tabs_.tab_rect(fonts_, 3).w;
    tabs_.style.badges = false;
    EXPECT_FALSE(shows(words(), "3"));
    EXPECT_TRUE(shows(words(), "Saves"));
    EXPECT_LT(tabs_.tab_rect(fonts_, 1).w, counted - 20.0f);
    EXPECT_FLOAT_EQ(tabs_.tab_rect(fonts_, 3).w, plain);

    for (const hui::ui::Theme &theme : hui::ui::themes())
    {
        SCOPED_TRACE(theme.name);
        tabs_.style.theme = theme;
        tabs_.style.track = false;
        tabs_.style.focus_ring = false;
        const auto shapes = [&]()
        {
            words();
            // Everything but the letters.
            return std::count_if(list_.instances().begin(), list_.instances().end(),
                                 [](const hui::gfx::Instance &one)
                                 { return one.params[3] != 1.0f; });
        };
        tabs_.style.thickness = 4.0f;
        const auto with = shapes();
        tabs_.style.thickness = 0.0f;
        EXPECT_LT(shapes(), with);
    }
}

TEST_F(ComponentsNavigation, SideNavMovesActivatesAndKeepsTheCurrentEntry)
{
    EXPECT_EQ(send(rail_, nav(Direction::up)), Event::refused);
    EXPECT_EQ(send(rail_, nav(Direction::down)), Event::moved);
    EXPECT_TRUE(asked(Cue::focus));
    EXPECT_EQ(rail_.focus(), 1);
    EXPECT_EQ(rail_.current(), 0) << "moving the focus goes nowhere yet";
    EXPECT_EQ(send(rail_, press(Action::confirm)), Event::activated);
    EXPECT_TRUE(asked(Cue::select));
    EXPECT_EQ(rail_.current(), 1);

    rail_.set_focus(3);
    EXPECT_EQ(send(rail_, press(Action::confirm)), Event::refused) << "disabled";
    rail_.set_focus(4);
    EXPECT_EQ(send(rail_, press(Action::confirm)), Event::activated);
    EXPECT_EQ(rail_.current(), 1) << "an action is not a place";
    EXPECT_EQ(send(rail_, nav(Direction::down)), Event::refused);
    EXPECT_EQ(send(rail_, press(Action::back)), Event::cancelled);
    EXPECT_TRUE(asked(Cue::back));

    // A rail that lost the screen's focus waits on the current entry.
    rail_.set_focused(false);
    EXPECT_EQ(rail_.focus(), 1);
}

TEST_F(ComponentsNavigation, SideNavAnimatesBetweenItsWidthsAndPinsTheFooter)
{
    settle(rail_);
    EXPECT_FLOAT_EQ(rail_.rect().w, rail_.style.expanded_width);
    EXPECT_FLOAT_EQ(rail_.expansion(), 1.0f);

    rail_.set_expanded(false);
    rail_.update(kFrame);
    EXPECT_LT(rail_.rect().w, rail_.style.expanded_width);
    EXPECT_GT(rail_.rect().w, rail_.style.collapsed_width);
    settle(rail_, 240);
    EXPECT_NEAR(rail_.rect().w, rail_.style.collapsed_width, 0.01f);
    EXPECT_NEAR(rail_.row_rect(0).w, rail_.style.collapsed_width - 2.0f * rail_.style.padding,
                0.01f);

    feedback_.clear();
    EXPECT_EQ(rail_.toggle(feedback_), Event::changed);
    EXPECT_TRUE(asked(Cue::toggle));
    EXPECT_TRUE(rail_.expanded());

    // The last entry sits at the bottom of the rail, whatever is above it.
    const Rect footer = rail_.row_rect(4);
    EXPECT_NEAR(footer.y + footer.h, 240.0f + 700.0f - rail_.style.padding, 0.01f);
    EXPECT_GT(footer.y, rail_.row_rect(3).y + rail_.style.row_height);
}

TEST_F(ComponentsNavigation, BreadcrumbAnimatesPushAndPop)
{
    crumbs_.set_bounds({400.0f, 240.0f, 900.0f, 40.0f});
    crumbs_.set_path({"Home", "Library"}, false);
    EXPECT_EQ(crumbs_.depth(), 2);
    crumbs_.push("Saves");
    EXPECT_EQ(crumbs_.depth(), 3);
    EXPECT_EQ(crumbs_.path().back(), "Saves");
    EXPECT_TRUE(crumbs_.pop());
    EXPECT_EQ(crumbs_.depth(), 2) << "a leaving segment is no longer part of the path";

    // Replacing the path keeps what both start with.
    crumbs_.set_path({"Home", "Store", "Deals"});
    const std::vector<std::string> expected{"Home", "Store", "Deals"};
    EXPECT_EQ(crumbs_.path(), expected);
    for (int i = 0; i < 60; ++i)
    {
        hui::ui::Canvas target = canvas();
        crumbs_.draw(target);
        expect_drawn("breadcrumb in motion");
        crumbs_.update(kFrame);
    }
    crumbs_.set_path({});
    EXPECT_EQ(crumbs_.depth(), 0);
    EXPECT_FALSE(crumbs_.pop());
}

TEST_F(ComponentsNavigation, BreadcrumbFoldsTheMiddleWhenItDoesNotFit)
{
    const std::vector<std::string> path{"Home", "Library", "Collections", "Lantern Pass", "Saves"};
    const auto settle_drawn = [this]
    {
        // Widths are measured when it draws; the layout follows on update.
        for (int i = 0; i < 4; ++i)
        {
            hui::ui::Canvas target = canvas();
            crumbs_.draw(target);
            crumbs_.update(kFrame);
        }
    };
    crumbs_.set_bounds({400.0f, 240.0f, 1400.0f, 40.0f});
    crumbs_.set_path(path, false);
    settle_drawn();
    EXPECT_EQ(crumbs_.folded(), 0);

    crumbs_.set_bounds({400.0f, 240.0f, 380.0f, 40.0f});
    settle_drawn();
    EXPECT_GT(crumbs_.folded(), 0);
    EXPECT_LE(crumbs_.folded(), 3) << "the first and the last segment always stay";
    EXPECT_EQ(crumbs_.depth(), 5) << "folding hides segments, it does not remove them";

    crumbs_.set_bounds({400.0f, 240.0f, 1400.0f, 40.0f});
    crumbs_.style.max_segments = 3;
    settle_drawn();
    EXPECT_EQ(crumbs_.folded(), 2);
}

TEST_F(ComponentsNavigation, PageDotsTurnsPagesOnInput)
{
    EXPECT_EQ(send(dots_, nav(Direction::right)), Event::changed);
    EXPECT_TRUE(asked(Cue::tab));
    EXPECT_EQ(dots_.page(), 1);
    EXPECT_EQ(send(dots_, nav(Direction::up)), Event::none);

    dots_.set_page(3);
    EXPECT_EQ(send(dots_, nav(Direction::right)), Event::changed) << "wraps by default";
    EXPECT_EQ(dots_.page(), 0);
    dots_.style.wrap = false;
    EXPECT_EQ(send(dots_, nav(Direction::left)), Event::refused);
    EXPECT_TRUE(asked(Cue::error));
    EXPECT_EQ(send(dots_, held(Direction::left)), Event::refused);
    EXPECT_TRUE(feedback_.cues.empty());

    dots_.set_page(2);
    dots_.update(kFrame);
    EXPECT_GT(dots_.value(), 0.0f);
    EXPECT_LT(dots_.value(), 2.0f);
    settle(dots_, 120);
    EXPECT_FLOAT_EQ(dots_.value(), 2.0f);
}

TEST_F(ComponentsNavigation, PageDotsAdvancesByItselfAndCanBePaused)
{
    dots_.style.auto_advance = 1.0f;
    settle(dots_, 30);
    EXPECT_NEAR(dots_.progress(), 0.5f, 0.02f);
    EXPECT_FALSE(dots_.take_advanced());
    settle(dots_, 31);
    EXPECT_EQ(dots_.page(), 1);
    EXPECT_TRUE(dots_.take_advanced());
    EXPECT_FALSE(dots_.take_advanced()) << "reported once";

    dots_.set_paused(true);
    const float before = dots_.progress();
    settle(dots_, 120);
    EXPECT_FLOAT_EQ(dots_.progress(), before);
    EXPECT_EQ(dots_.page(), 1);

    // Without wrap the last page stays, full.
    dots_.set_paused(false);
    dots_.style.wrap = false;
    dots_.set_page(3);
    settle(dots_, 200);
    EXPECT_EQ(dots_.page(), 3);
    EXPECT_FLOAT_EQ(dots_.progress(), 1.0f);
}

TEST_F(ComponentsNavigation, MenuOpensMovesAndReports)
{
    EXPECT_EQ(send(menu_, press(Action::confirm)), Event::none) << "closed: it takes nothing";
    EXPECT_FALSE(menu_.visible());

    feedback_.clear();
    menu_.open({600.0f, 300.0f, 200.0f, 60.0f}, feedback_);
    EXPECT_TRUE(asked(Cue::modal_open));
    EXPECT_TRUE(menu_.is_open());
    EXPECT_EQ(menu_.focus(), 0);

    EXPECT_EQ(send(menu_, nav(Direction::down)), Event::moved);
    EXPECT_EQ(send(menu_, press(Action::confirm)), Event::changed);
    EXPECT_TRUE(menu_.items()[1].checked);
    EXPECT_TRUE(asked(Cue::toggle));
    EXPECT_TRUE(menu_.is_open()) << "a check keeps the menu open";

    EXPECT_EQ(send(menu_, nav(Direction::down)), Event::moved);
    EXPECT_EQ(menu_.focus(), 3) << "the separator is stepped over";
    EXPECT_EQ(send(menu_, press(Action::confirm)), Event::refused) << "disabled";
    EXPECT_TRUE(menu_.is_open());

    EXPECT_EQ(send(menu_, nav(Direction::down)), Event::moved);
    EXPECT_EQ(send(menu_, press(Action::confirm)), Event::activated);
    EXPECT_EQ(menu_.focus(), 4);
    EXPECT_TRUE(asked(Cue::select));
    EXPECT_FALSE(menu_.is_open());
    settle(menu_, 60);
    EXPECT_FALSE(menu_.visible());

    menu_.open({600.0f, 300.0f, 200.0f, 60.0f}, feedback_);
    EXPECT_EQ(send(menu_, nav(Direction::up)), Event::moved) << "wraps to the last item";
    EXPECT_EQ(menu_.focus(), 5);
    EXPECT_EQ(send(menu_, press(Action::back)), Event::cancelled);
    EXPECT_TRUE(asked(Cue::modal_close));
    EXPECT_FALSE(menu_.is_open());
}

// A heading, or a line that says something, is a row nothing can be done
// with: the focus passes over it, wherever it stands and whatever put the
// focus there.
TEST_F(ComponentsNavigation, MenuFocusPassesOverHeadings)
{
    std::vector<MenuItem> items(7);
    items[0].label = "3 titles ticked";
    items[1].label = "Move";
    items[2].label = "Rename";
    items[3].separator = true;
    items[4].label = "On the console";
    items[5].label = "Hide";
    items[6].label = "Nothing more";
    items[0].header = items[4].header = items[6].header = true;
    menu_.set_items(items);
    const Rect anchor{600.0f, 300.0f, 200.0f, 60.0f};
    menu_.open(anchor, feedback_);
    EXPECT_EQ(menu_.focus(), 1);
    for (const int next : {2, 5, 1, 2})
    {
        EXPECT_EQ(send(menu_, nav(Direction::down)), Event::moved);
        EXPECT_EQ(menu_.focus(), next);
    }
    for (const int next : {1, 5, 2, 1})
    {
        EXPECT_EQ(send(menu_, nav(Direction::up)), Event::moved);
        EXPECT_EQ(menu_.focus(), next);
    }
    EXPECT_EQ(send(menu_, held(Direction::up)), Event::refused) << "held, it stops at the first";
    EXPECT_EQ(menu_.focus(), 1);
    // They are drawn as every row is, but greyed.
    EXPECT_EQ(drawn(), (std::vector<int>{0, 1, 2, 4, 5, 6}));
    const auto strongest = [&](int index)
    {
        const Rect row = menu_.row_rect(index);
        float most = 0.0f;
        for (const hui::gfx::Instance &shape : list_.instances())
        {
            const float *rect = shape.rect; // a letter's: what lies behind is as wide as the row
            if (rect[2] < 60.0f && rect[1] > row.y && rect[1] + rect[3] < row.y + row.h)
                most = std::max(most, shape.color_top[3]);
        }
        return most;
    };
    for (const int heading : {0, 4, 6})
        EXPECT_NEAR(strongest(heading), 0.42f * strongest(2), 0.01f) << heading;

    for (const auto &[asked_for, given] : {std::pair{0, 1}, {3, 5}, {4, 5}, {6, 5}, {2, 2}})
    {
        menu_.set_focus(asked_for);
        EXPECT_EQ(menu_.focus(), given) << asked_for;
    }
    // Its rows replaced while it is open: the one in focus is a heading now.
    items[2].header = true;
    menu_.set_items(items);
    EXPECT_EQ(menu_.focus(), 5);
    menu_.open(anchor, feedback_);
    EXPECT_EQ(send(menu_, press(Action::confirm)), Event::activated);
    EXPECT_EQ(menu_.focus(), 1);
}

// A menu with nothing to choose says what it says: no row is lit, confirm
// and the directions are refused, back closes it.
TEST_F(ComponentsNavigation, MenuOfHeadingsAloneLightsNoRow)
{
    std::vector<MenuItem> items(2);
    items[0].label = "Looking for drives";
    items[1].label = "None so far";
    menu_.open({600.0f, 300.0f, 200.0f, 60.0f}, feedback_);
    const auto shapes = [&]()
    {
        menu_.set_items(items);
        settle(menu_, 60);
        hui::ui::Canvas page = canvas();
        menu_.draw(page);
        return list_.instances().size();
    };
    const std::size_t lit = shapes();
    items[0].header = items[1].header = true;
    EXPECT_LT(shapes(), lit);
    for (const hui::InputFrame &input :
         {press(Action::confirm), nav(Direction::down), nav(Direction::up)})
    {
        EXPECT_EQ(send(menu_, input), Event::refused);
        EXPECT_TRUE(asked(Cue::error));
        EXPECT_TRUE(menu_.is_open());
    }
    EXPECT_EQ(send(menu_, press(Action::back)), Event::cancelled);
    EXPECT_FALSE(menu_.is_open());
}

// Rows that scroll: the focus comes no further up than the first row to
// choose, and what stands over that is in view with it.
TEST_F(ComponentsNavigation, MenuShowsItsHeadingWithTheFirstRow)
{
    const Rect room{96.0f, 120.0f, 1728.0f, 900.0f};
    menu_.set_bounds(room);
    std::vector<MenuItem> items = entries(60);
    const int last = static_cast<int>(items.size()) - 1;
    for (const int heading : {0, 1, 2, last - 2, last - 1, last})
        items[static_cast<std::size_t>(heading)].header = true;
    menu_.set_items(items);
    menu_.open({800.0f, 500.0f, 200.0f, 60.0f}, feedback_);
    ASSERT_EQ(menu_.focus(), 3);
    const auto whole = [&](int index)
    {
        const Rect row = menu_.row_rect(index);
        return row.y >= room.y + menu_.style.padding - 0.5f &&
               row.y + row.h <= room.y + room.h - menu_.style.padding + 0.5f;
    };
    EXPECT_TRUE(whole(0));
    EXPECT_EQ(send(menu_, nav(Direction::up)), Event::moved); // round to the end
    settle(menu_, 90);
    EXPECT_EQ(menu_.focus(), last - 3);
    EXPECT_TRUE(whole(last));
    EXPECT_FALSE(whole(0));
    EXPECT_EQ(send(menu_, nav(Direction::down)), Event::moved);
    settle(menu_, 90);
    EXPECT_EQ(menu_.focus(), 3);
    EXPECT_TRUE(whole(0));

    // With more headings than the panel holds, the row in focus is the one to
    // see, wherever it is among them.
    for (const int place : {0, 1, 12, 29, 47, 58, 59})
    {
        std::vector<MenuItem> many(60);
        for (int i = 0; i < 60; ++i)
        {
            many[static_cast<std::size_t>(i)].label = "Line " + std::to_string(i);
            many[static_cast<std::size_t>(i)].header = i != place;
        }
        menu_.set_items(many);
        settle(menu_, 90);
        EXPECT_EQ(menu_.focus(), place);
        EXPECT_TRUE(whole(place)) << place << " at " << menu_.row_rect(place).y;
    }
}

// preferred_width() is where every label is whole and at its size, whatever
// else its row holds (a shortcut after it, the tick's column and a glyph
// before it), in every theme's face; a little under it, the longest one is
// drawn smaller, or cut in a face that has no size between.
TEST_F(ComponentsNavigation, MenuMeasuresTheWidthItsRowsNeed)
{
    list_.keep_text(true);
    // The first letter's height of every text, 0 for one that is cut.
    const auto letters = [&]()
    {
        hui::ui::Canvas page = canvas();
        menu_.draw(page);
        std::vector<float> heights;
        for (std::size_t i = 0; i < list_.kept_text().size(); ++i)
        {
            const auto glyphs = list_.kept_text_glyphs()[i];
            const bool whole = glyphs.count > 0 && !list_.kept_text()[i].ends_with("...");
            heights.push_back(whole ? list_.instances()[glyphs.first].rect[3] : 0.0f);
        }
        return heights;
    };
    std::vector<MenuItem> items(4);
    items[0].label = "Open";
    items[1].label = "Continue from where it was left";
    items[2].separator = true;
    items[3].label = "Show in the list of favourites";
    menu_.open({600.0f, 300.0f, 200.0f, 60.0f}, feedback_);
    settle(menu_, 60);
    for (const hui::ui::Theme &theme : hui::ui::themes())
    {
        for (int variant = 0; variant < 4; ++variant)
        {
            items[3].shortcut = variant == 1 ? "Hold Square" : "";
            items[0].checkable = variant == 2;
            menu_.style.glyph_width = variant == 3 ? 30.0f : 0.0f;
            menu_.style.theme = theme;
            menu_.set_items(items);
            const float width = menu_.preferred_width(fonts_);
            menu_.style.width = width + 200.0f;
            const std::vector<float> full = letters();
            menu_.style.width = width;
            const std::vector<float> snug = letters();
            menu_.style.width = width - 3.0f;
            const std::vector<float> tight = letters();
            ASSERT_EQ(snug.size(), full.size());
            ASSERT_EQ(tight.size(), full.size());
            int smaller = 0;
            for (std::size_t i = 0; i < full.size(); ++i)
            {
                EXPECT_GT(full[i], 0.0f) << theme.name << ", variant " << variant;
                EXPECT_NEAR(snug[i], full[i], 0.01f) << theme.name << ", variant " << variant;
                smaller += tight[i] < full[i] - 0.1f ? 1 : 0;
            }
            EXPECT_EQ(smaller, 1) << theme.name << ", variant " << variant;
        }
    }
    // What stands beside a label takes its own room.
    menu_.style.theme = hui::ui::themes().front();
    menu_.style.glyph_width = 0.0f;
    items[3].shortcut.clear();
    items[0].checkable = false;
    menu_.set_items(items);
    const float plain = menu_.preferred_width(fonts_);
    items[1].shortcut = "R3";
    menu_.set_items(items);
    EXPECT_GT(menu_.preferred_width(fonts_), plain + 16.0f);
    items[1].shortcut.clear();
    items[1].checkable = true;
    menu_.set_items(items);
    EXPECT_NEAR(menu_.preferred_width(fonts_), plain + 34.0f, 1.0f);
}

TEST_F(ComponentsNavigation, MenuFlipsAndMovesToStayInsideItsBounds)
{
    const Rect screen{48.0f, 48.0f, 1824.0f, 984.0f};
    menu_.set_bounds(screen);
    const auto inside = [&](const Rect &panel)
    {
        return panel.x >= screen.x - 0.5f && panel.y >= screen.y - 0.5f &&
               panel.x + panel.w <= screen.x + screen.w + 0.5f &&
               panel.y + panel.h <= screen.y + screen.h + 0.5f;
    };

    const Rect top{600.0f, 200.0f, 200.0f, 60.0f};
    menu_.open(top, feedback_);
    EXPECT_EQ(menu_.side(), MenuSide::below);
    EXPECT_GE(menu_.panel_rect().y, top.y + top.h);

    const Rect low{600.0f, 900.0f, 200.0f, 60.0f};
    menu_.open(low, feedback_);
    EXPECT_EQ(menu_.side(), MenuSide::above) << "no room below";
    EXPECT_LE(menu_.panel_rect().y + menu_.panel_rect().h, low.y);
    EXPECT_TRUE(inside(menu_.panel_rect()));

    const Rect corner{1780.0f, 940.0f, 80.0f, 60.0f};
    menu_.open(corner, feedback_);
    EXPECT_TRUE(inside(menu_.panel_rect())) << "moved along the anchor";

    menu_.style.side = MenuSide::right;
    menu_.open({100.0f, 400.0f, 200.0f, 60.0f}, feedback_);
    EXPECT_EQ(menu_.side(), MenuSide::right);
    EXPECT_GE(menu_.panel_rect().x, 300.0f);
    menu_.open({1600.0f, 400.0f, 200.0f, 60.0f}, feedback_);
    EXPECT_EQ(menu_.side(), MenuSide::left) << "no room to the right";
    EXPECT_TRUE(inside(menu_.panel_rect()));
}

// Too tall for the room under its anchor and for the room above it, a menu
// lies over it: its pointer lay on what it was opened from.
TEST_F(ComponentsNavigation, MenuOverItsAnchorHasNoPointer)
{
    menu_.set_bounds({48.0f, 48.0f, 1824.0f, 984.0f});
    menu_.set_items(entries(14));
    const auto shapes = [&]()
    {
        settle(menu_, 90);
        hui::ui::Canvas page = canvas();
        menu_.draw(page);
        return list_.instances().size();
    };
    const Rect high{600.0f, 60.0f, 200.0f, 60.0f};
    menu_.open(high, feedback_);
    ASSERT_GE(menu_.panel_rect().y, high.y + high.h) << "clear of it";
    EXPECT_TRUE(menu_.points());
    const std::size_t pointing = shapes();
    const Rect middle{600.0f, 420.0f, 200.0f, 240.0f};
    menu_.open(middle, feedback_);
    ASSERT_LT(menu_.panel_rect().y, middle.y);
    ASSERT_GT(menu_.panel_rect().y + menu_.panel_rect().h, middle.y + middle.h);
    EXPECT_FALSE(menu_.points());
    EXPECT_LT(shapes(), pointing);
    // Beside it there is room.
    menu_.style.side = MenuSide::right;
    EXPECT_TRUE(menu_.points());
    EXPECT_EQ(shapes(), pointing);
    // As wide as the screen, its anchor leaves none there either.
    menu_.open({60.0f, 420.0f, 1800.0f, 240.0f}, feedback_);
    EXPECT_FALSE(menu_.points());
    menu_.style.side = MenuSide::left;
    EXPECT_FALSE(menu_.points());
    menu_.open({900.0f, 420.0f, 200.0f, 240.0f}, feedback_);
    EXPECT_TRUE(menu_.points());
}

// A menu that would be taller than its bounds has shorter rows, all alike,
// and only as short as it takes: every one of them is on the panel, and the
// panel where the menu may be.
TEST_F(ComponentsNavigation, MenuGetsShorterRowsToFitItsBounds)
{
    const Rect room{96.0f, 120.0f, 1728.0f, 900.0f};
    menu_.set_bounds(room);
    float before = 0.0f;
    for (const int count : {4, 15, 16, 18, 22})
    {
        menu_.set_items(entries(count));
        menu_.open({800.0f, 500.0f, 200.0f, 60.0f}, feedback_);
        settle(menu_, 60);
        const Rect panel = menu_.panel_rect();
        EXPECT_GE(panel.y, room.y) << count;
        EXPECT_LE(panel.y + panel.h, room.y + room.h) << count;
        // One under the other, from the panel's top to its bottom.
        const float tall = menu_.row_rect(0).h;
        float y = panel.y + menu_.style.padding;
        const int rows = static_cast<int>(menu_.items().size());
        for (int i = 0; i < rows; ++i)
        {
            const Rect row = menu_.row_rect(i);
            EXPECT_FLOAT_EQ(row.y, y) << count << ": " << i;
            EXPECT_FLOAT_EQ(row.w, menu_.style.width - 2.0f * menu_.style.padding);
            const bool line = menu_.items()[static_cast<std::size_t>(i)].separator;
            EXPECT_TRUE(line ? row.h < tall && row.h > 8.0f : row.h == tall) << count << ": " << i;
            y += row.h;
        }
        EXPECT_FLOAT_EQ(y + menu_.style.padding, panel.y + panel.h) << count;
        EXPECT_EQ(drawn().size(), static_cast<std::size_t>(count));
        // As tall as the style says while that fits, then as tall as fits:
        // a pixel more on each row would not.
        EXPECT_GE(tall, menu_.style.min_row_height) << count;
        EXPECT_FLOAT_EQ(tall, std::floor(tall)) << count;
        if (count <= 15)
            EXPECT_FLOAT_EQ(tall, menu_.style.row_height) << count;
        else
            EXPECT_GT(panel.h + static_cast<float>(rows), room.h) << count;
        // Nothing moves as the focus does.
        const Rect first = menu_.row_rect(0);
        EXPECT_EQ(send(menu_, nav(Direction::up)), Event::moved); // to the last
        EXPECT_EQ(menu_.focus(), rows - 1);
        EXPECT_FLOAT_EQ(menu_.row_rect(0).y, first.y) << count;
        EXPECT_TRUE(before == 0.0f || tall <= before) << count;
        before = tall;
    }
    // With more room the same rows are tall again.
    menu_.set_bounds({96.0f, 0.0f, 1728.0f, 2000.0f});
    EXPECT_FLOAT_EQ(menu_.row_rect(0).h, menu_.style.row_height);
}

// More rows than fit even so scroll: the one with the focus is always whole,
// and so is the next one, which says there is more.
TEST_F(ComponentsNavigation, MenuTooLongForItsBoundsScrollsWithTheFocus)
{
    const Rect room{96.0f, 120.0f, 1728.0f, 900.0f};
    menu_.set_bounds(room);
    menu_.set_items(entries(60));
    menu_.open({800.0f, 500.0f, 200.0f, 60.0f}, feedback_);
    settle(menu_, 90);
    EXPECT_FLOAT_EQ(menu_.panel_rect().y, room.y);
    EXPECT_FLOAT_EQ(menu_.panel_rect().h, room.h) << "as tall as it may be";
    EXPECT_FLOAT_EQ(menu_.row_rect(0).h, menu_.style.min_row_height);
    const int last = static_cast<int>(menu_.items().size()) - 1;
    const auto whole = [&](int index)
    {
        const Rect row = menu_.row_rect(index);
        return row.y >= room.y + menu_.style.padding - 0.5f &&
               row.y + row.h <= room.y + room.h - menu_.style.padding + 0.5f;
    };
    EXPECT_TRUE(whole(0));
    EXPECT_FALSE(whole(last));
    EXPECT_EQ(drawn().front(), 0);
    // Down to the last, one at a time, and back up.
    for (const Direction direction : {Direction::down, Direction::up})
    {
        const int step = direction == Direction::down ? 1 : -1;
        for (int moves = 0; moves < 59; ++moves)
        {
            ASSERT_EQ(send(menu_, held(direction)), Event::moved) << moves;
            const int focus = menu_.focus();
            EXPECT_TRUE(whole(focus)) << focus;
            EXPECT_TRUE(focus + step < 0 || focus + step > last || whole(focus + step)) << focus;
        }
        EXPECT_EQ(menu_.focus(), direction == Direction::down ? last : 0);
        EXPECT_EQ(send(menu_, held(direction)), Event::refused);
        // What is past the view is not drawn: 23 of these fit it.
        const std::vector<int> shown = drawn();
        EXPECT_LE(shown.size(), 23u);
        EXPECT_GE(shown.size(), 20u);
        EXPECT_EQ(direction == Direction::down ? shown.back() : shown.front(), menu_.focus());
    }
    // Past an end comes the other one, whole too; and it stays so when the
    // menu is given less room. The same bounds again (a screen may place its
    // components every frame) stop nothing that moves.
    EXPECT_EQ(send(menu_, nav(Direction::up)), Event::moved);
    const float moving = menu_.row_rect(0).y;
    menu_.set_bounds(room);
    EXPECT_FLOAT_EQ(menu_.row_rect(0).y, moving);
    settle(menu_, 90);
    EXPECT_LT(menu_.row_rect(0).y, moving);
    EXPECT_TRUE(whole(last));
    EXPECT_FALSE(whole(0));
    menu_.set_bounds({96.0f, 120.0f, 1728.0f, 500.0f});
    EXPECT_LE(menu_.row_rect(last).y + menu_.row_rect(last).h, 620.0f);
    menu_.set_bounds(room);
    // Its rows leave the thumb beside them its room, which a menu as wide as
    // its longest row has on top of it.
    const float beside = menu_.style.width - 2.0f * menu_.style.padding - menu_.row_rect(0).w;
    EXPECT_GT(beside, 0.0f);
    const float scrolling = menu_.preferred_width(fonts_);
    menu_.set_bounds({96.0f, 0.0f, 1728.0f, 9000.0f});
    EXPECT_FLOAT_EQ(scrolling, menu_.preferred_width(fonts_) + beside);
    menu_.set_bounds(room);
    // Fewer entries in its place: they start at the top of the panel again.
    menu_.set_items(entries(12));
    EXPECT_FLOAT_EQ(menu_.row_rect(0).y, menu_.panel_rect().y + menu_.style.padding);
    EXPECT_EQ(drawn().size(), 12u);

    // A style that wants its rows as they are: they scroll at once.
    menu_.style.min_row_height = menu_.style.row_height;
    menu_.set_items(entries(20));
    menu_.open({800.0f, 500.0f, 200.0f, 60.0f}, feedback_);
    EXPECT_FLOAT_EQ(menu_.row_rect(0).h, menu_.style.row_height);
    EXPECT_FLOAT_EQ(menu_.panel_rect().h, room.h);
    EXPECT_LT(drawn().size(), 20u);
}

TEST_F(ComponentsNavigation, DrawsInEveryThemeAndVariant)
{
    using hui::ui::HighlightKind;
    using hui::ui::PageDotsKind;
    using hui::ui::TabKind;
    using hui::ui::TabWidth;
    crumbs_.set_bounds({400.0f, 240.0f, 420.0f, 40.0f});
    crumbs_.set_path({"Home", "Library", "Collections", "Saves"}, false);
    crumbs_.push("Slot 2");
    dots_.set_count(12); // more than fit: the window of marks is exercised
    dots_.set_page(7, true);
    dots_.set_progress(0.4f);
    tabs_.style.glyph_width = 24.0f;
    menu_.style.glyph_width = 24.0f;
    menu_.open({600.0f, 900.0f, 200.0f, 60.0f}, feedback_);
    send(menu_, nav(Direction::up)); // onto the destructive item
    const TabKind kinds[] = {TabKind::pill, TabKind::underline, TabKind::segmented, TabKind::boxed};
    const HighlightKind highlights[] = {HighlightKind::tint, HighlightKind::fill,
                                        HighlightKind::bar, HighlightKind::ring};
    const PageDotsKind marks[] = {PageDotsKind::dots, PageDotsKind::dashes, PageDotsKind::numbers,
                                  PageDotsKind::dots};
    const MenuSide sides[] = {MenuSide::automatic, MenuSide::above, MenuSide::right,
                              MenuSide::left};
    for (const hui::ui::Theme &theme : hui::ui::themes())
    {
        for (int variant = 0; variant < 4; ++variant)
        {
            tabs_.style.theme = theme;
            tabs_.style.kind = kinds[variant];
            tabs_.style.width = static_cast<TabWidth>(variant % 3);
            tabs_.style.on_page = variant % 2 == 0;
            // The narrow bar overflows, so the scrolling path is drawn too.
            tabs_.set_bounds({400.0f, 300.0f, variant == 3 ? 320.0f : 900.0f, 56.0f});
            rail_.style.theme = theme;
            rail_.style.highlight.kind = highlights[variant];
            rail_.set_expanded(variant % 2 == 0);
            rail_.set_bounds({96.0f, 240.0f, 0.0f, variant == 3 ? 260.0f : 700.0f});
            crumbs_.style.theme = theme;
            crumbs_.style.chips = variant == 3;
            crumbs_.style.separator = static_cast<hui::ui::CrumbSeparator>(variant % 3);
            dots_.style.theme = theme;
            dots_.style.kind = marks[variant];
            menu_.style.theme = theme;
            menu_.style.highlight.kind = highlights[variant];
            menu_.style.side = sides[variant];
            // As does the menu, where there is room for three of its rows.
            menu_.set_bounds(variant == 3 ? Rect{48.0f, 700.0f, 1824.0f, 130.0f}
                                          : Rect{48.0f, 48.0f, 1824.0f, 984.0f});
            menu_.style.scrim = variant == 1 ? 0.4f : 0.0f;
            for (int frame = 0; frame < 3; ++frame)
            {
                tabs_.update(kFrame);
                rail_.update(kFrame);
                crumbs_.update(kFrame);
                dots_.update(kFrame);
                menu_.update(kFrame);
            }
            hui::ui::Canvas target = canvas();
            tabs_.draw(target);
            rail_.draw(target);
            crumbs_.draw(target);
            dots_.draw(target);
            menu_.draw(target);
            expect_drawn(theme.id);
        }
    }
    // Restyling thirty times lost nothing.
    EXPECT_EQ(dots_.page(), 7);
    EXPECT_EQ(crumbs_.depth(), 5);
    EXPECT_TRUE(menu_.is_open());
    EXPECT_EQ(menu_.focus(), 5);
}

TEST_F(ComponentsNavigation, GalleryPageTourLeavesItAsItWasFound)
{
    const std::unique_ptr<hui::concepts::gallery::Page> page =
        hui::concepts::gallery::make_navigation_page(context_);
    const std::string first = page->variant();
    const std::size_t hints = page->hints().size();
    int pictures = 0;
    for (const hui::app::TourStep &step : page->tour())
    {
        for (int frame = 0, frames = static_cast<int>(step.wait / kFrame); frame < frames; ++frame)
            page->update(idle(), kFrame, feedback_);
        if (step.capture != nullptr)
        {
            EXPECT_EQ(std::strncmp(step.capture, "navigation", 10), 0) << step.capture;
            ++pictures;
            hui::ui::Canvas target = canvas();
            page->draw(target);
            expect_drawn(step.capture);
        }
        hui::InputFrame input = idle();
        input.pressed = step.press;
        input.held = step.press;
        input.nav = step.nav;
        feedback_.clear();
        page->update(input, kFrame, feedback_);
    }
    EXPECT_GE(pictures, 3);
    EXPECT_LE(pictures, 5);
    EXPECT_EQ(first, page->variant());
    EXPECT_EQ(page->hints().size(), hints) << "the menu is closed";
}

} // namespace
