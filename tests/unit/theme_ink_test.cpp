// ORION Media Center - Tests: inks that can be read, in every theme of the kit.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "component_fixture.hpp"
#include "reading.hpp"
#include "ui/components/carousel.hpp"
#include "ui/components/detail_list.hpp"
#include "ui/components/grid.hpp"
#include "ui/components/list.hpp"
#include "ui/components/menu.hpp"
#include "ui/components/progress.hpp"
#include "ui/components/tabs.hpp"
#include "ui/glyphs.hpp"
#include "ui/theme.hpp"
#include "ui/widgets.hpp"

#include <gtest/gtest.h>

#include <string>
#include <string_view>
#include <vector>

namespace
{

using hui::gfx::Color;
using hui::testing::contrast_of;
using hui::testing::FrameReader;
using hui::testing::Reading;
using hui::ui::Painter;
using hui::ui::Theme;

const Theme &theme(std::string_view id)
{
    for (const Theme &one : hui::ui::themes())
    {
        if (one.id == id)
            return one;
    }
    ADD_FAILURE() << "no theme is called " << id;
    return hui::ui::themes()[0];
}

std::string hex(Color c)
{
    const auto byte = [](float v) { return static_cast<int>(v * 255.0f + 0.5f); };
    char text[8];
    std::snprintf(text, sizeof(text), "%02x%02x%02x", byte(c.r), byte(c.g), byte(c.b));
    return text;
}

class ThemeInk : public hui::testing::ComponentFixture
{
  protected:
    // The texts of what draws itself, as they read on this ground.
    template <class Drawn> std::vector<Reading> readings(const Drawn &drawn, Color ground)
    {
        hui::ui::Canvas at = canvas();
        list_.keep_text(true);
        drawn.draw(at);
        return FrameReader(list_, ground).read();
    }
    static Reading find(const std::vector<Reading> &all, std::string_view text)
    {
        for (const Reading &one : all)
        {
            if (one.text == text || one.text == hui::ui::upper(text))
                return one;
        }
        ADD_FAILURE() << "nothing says " << text;
        return {};
    }
};

TEST_F(ThemeInk, ContrastIsCountedAsTheWebCountsIt)
{
    const Color white = Color::rgb(0xffffff);
    const Color black = Color::rgb(0x000000);
    EXPECT_NEAR(hui::ui::contrast_ratio(white, black), 21.0f, 0.01f);
    EXPECT_NEAR(hui::ui::contrast_ratio(black, white), 21.0f, 0.01f);
    EXPECT_NEAR(hui::ui::contrast_ratio(white, white), 1.0f, 0.001f);
    // The palest grey the guidelines let small text on white have.
    EXPECT_NEAR(hui::ui::contrast_ratio(Color::rgb(0x767676), white), 4.54f, 0.01f);
    // Green gives off most of the light, blue the least.
    EXPECT_GT(hui::ui::contrast_ratio(Color::rgb(0x00ff00), black), 15.0f);
    EXPECT_LT(hui::ui::contrast_ratio(Color::rgb(0x0000ff), black), 2.5f);
}

TEST_F(ThemeInk, AnInkThatReadsStaysAsItIs)
{
    const Color ink = Color::rgb(0x0d6efd, 0.9f);
    const Color kept = hui::ui::readable(ink, Color::rgb(0xffffff));
    EXPECT_EQ(hex(kept), hex(ink));
    EXPECT_FLOAT_EQ(kept.a, 0.9f);
}

// Whatever the two colours, and however see-through the ink: what comes out
// stands out by what was asked, or is the white or black that comes nearest.
TEST_F(ThemeInk, AFaintInkIsDrawnAwayFromItsGround)
{
    constexpr std::uint32_t kSteps[] = {0x00, 0x33, 0x80, 0xc3, 0xff};
    std::vector<Color> colors;
    for (const std::uint32_t r : kSteps)
        for (const std::uint32_t g : kSteps)
            for (const std::uint32_t b : kSteps)
                colors.push_back(Color::rgb(r << 16 | g << 8 | b));
    for (const float least : {3.0f, 4.5f})
    {
        for (const Color &ground : colors)
        {
            for (const Color &color : colors)
            {
                for (const float alpha : {1.0f, 0.4f})
                {
                    const Color ink = color.with_alpha(alpha);
                    const Color out = hui::ui::readable(ink, ground, least);
                    const Color seen = hui::gfx::mix(ground, out, out.a);
                    EXPECT_GE(contrast_of(seen, ground), least - 0.001f)
                        << hex(ink) << " at " << alpha << " on " << hex(ground) << " became "
                        << hex(out);
                }
            }
        }
    }
}

TEST_F(ThemeInk, AFaintInkKeepsItsColour)
{
    // A navy on a teal page: it is lightened, and is a blue still.
    const Color out = hui::ui::readable(Color::rgb(0x0a0a84), Color::rgb(0x0a7a7a));
    EXPECT_GT(out.b, out.r + 0.05f);
    // No further than it takes.
    EXPECT_LT(contrast_of(out, Color::rgb(0x0a7a7a)), 3.6f);
}

// The four symbols of the controller are bright, for its dark buttons. On a
// see-through cap over a light page or panel they were pale on pale.
TEST_F(ThemeInk, AButtonsSymbolIsToldFromItsCap)
{
    using hui::ui::Button;
    using hui::ui::GlyphStyle;
    const auto symbol = [this](const GlyphStyle &style, Button button)
    {
        const hui::ui::Canvas at = canvas();
        hui::ui::draw_button(at.list, at.fonts, style, button, 100.0f, 100.0f, 38.0f);
        const hui::gfx::Instance &last = list_.instances().back();
        const float *c = button == Button::cross || button == Button::triangle ? last.color_top
                                                                               : last.border_color;
        return Color{c[0], c[1], c[2], c[3]};
    };
    constexpr Button kFaces[] = {Button::cross, Button::circle, Button::square, Button::triangle};
    for (const Theme &one : hui::ui::themes())
    {
        const Color page_ink = one.page_text.a > 0.0f ? one.page_text : one.text;
        const struct
        {
            Color ink;
            Color ground;
        } places[] = {{page_ink, one.page}, {one.text, hui::ui::solid_surface(one)}};
        for (const auto &place : places)
        {
            const GlyphStyle style = GlyphStyle::frosted(place.ink, place.ground);
            const Color cap = hui::gfx::mix(place.ground, style.body, style.body.a);
            for (const Button button : kFaces)
            {
                const Color seen = symbol(style, button);
                EXPECT_GE(contrast_of(seen, cap), 2.999f)
                    << one.id << ": button " << static_cast<int>(button) << " is " << hex(seen)
                    << " on " << hex(cap);
                EXPECT_FLOAT_EQ(seen.a, 1.0f);
            }
        }
    }
    // Where they could be told already they stay as they are, and the other
    // styles draw them as they always did.
    const GlyphStyle night = GlyphStyle::frosted(Color::rgb(0xffffff), Color::rgb(0x05070f));
    for (const Button button : kFaces)
    {
        EXPECT_EQ(hex(symbol(night, button)), hex(symbol(GlyphStyle::dark(), button)));
        EXPECT_EQ(hex(symbol(GlyphStyle::light(), button)),
                  hex(symbol(GlyphStyle::dark(), button)));
    }
    EXPECT_EQ(hex(symbol(night, Button::cross)), "7fa7ff");
    GlyphStyle own = GlyphStyle::light(); // a design's own colours are its own affair
    own.body = Color::rgb(0xf0f0f0);
    EXPECT_EQ(hex(symbol(own, Button::cross)), "7fa7ff");
    // Darker, and the same colour still: a blue cross, a green triangle.
    const GlyphStyle day = GlyphStyle::frosted(Color::rgb(0x000000), Color::rgb(0xc3c3c3));
    const Color blue = symbol(day, Button::cross);
    EXPECT_GT(blue.b, blue.r + 0.1f);
    EXPECT_LT(blue.b, 1.0f);
    const Color green = symbol(day, Button::triangle);
    EXPECT_GT(green.g, green.r + 0.1f);
}

// Among words that have the page's edge a cap has it under its glass: as it is
// on the look's own page where that is all there, and half of it where it is
// half as strong.
TEST_F(ThemeInk, ACapHasTheEdgeOfTheWordsBesideIt)
{
    using hui::gfx::mix;
    using hui::ui::GlyphStyle;
    for (const Theme &one : hui::ui::themes())
    {
        SCOPED_TRACE(one.id);
        const Color ink = one.page_text.a > 0.0f ? one.page_text : one.text;
        const Color page{one.page.r, one.page.g, one.page.b, 1.0f};
        const GlyphStyle bare = GlyphStyle::frosted(ink, page);
        EXPECT_FLOAT_EQ(bare.halo.a, 0.0f);
        const GlyphStyle whole = GlyphStyle::frosted(ink, page, page);
        EXPECT_FLOAT_EQ(whole.body.a, 1.0f);
        EXPECT_EQ(hex(whole.body), hex(mix(page, bare.body, bare.body.a)));
        const GlyphStyle half = GlyphStyle::frosted(ink, page, page.with_alpha(0.5f));
        EXPECT_FLOAT_EQ(half.halo.a, 0.5f);
        for (const std::uint32_t tone : {0x000000u, 0xffffffu, 0x4a90d9u})
        {
            const Color ground = Color::rgb(tone);
            const Color seen = mix(ground, half.body, half.body.a);
            const Color laid = mix(mix(ground, page, 0.5f), bare.body, bare.body.a);
            EXPECT_NEAR(seen.r, laid.r, 1e-4f);
            EXPECT_NEAR(seen.g, laid.g, 1e-4f);
            EXPECT_NEAR(seen.b, laid.b, 1e-4f);
        }
    }
}

// Words on the page have the edge its theme gives them, and those on a track,
// a panel or a plate have none: names and headings of covers, tabs, a shelf's
// title, and the hints.
TEST_F(ThemeInk, OnlyWordsOnThePageHaveItsEdge)
{
    Theme one = hui::ui::default_theme();
    one.page_halo = Color::rgb(0x123456);
    const auto edge = [&](const std::vector<Reading> &all, std::string_view text)
    { return find(all, text).edge; };

    hui::ui::TabBar tabs;
    tabs.style.theme = one;
    tabs.style.on_page = true;
    tabs.set_bounds({100.0f, 100.0f, 900.0f, 56.0f});
    tabs.set_tabs({{"Lanterns"}, {"Tides"}});
    tabs.style.kind = hui::ui::TabKind::underline;
    EXPECT_EQ(hex(edge(readings(tabs, one.page), "Tides")), "123456");
    EXPECT_FLOAT_EQ(edge(readings(tabs, one.page), "Tides").a, 1.0f);
    tabs.style.kind = hui::ui::TabKind::pill;
    tabs.style.track = true;
    EXPECT_FLOAT_EQ(edge(readings(tabs, one.page), "Tides").a, 0.0f);

    std::vector<hui::ui::CardItem> covers(3);
    for (std::size_t i = 0; i < covers.size(); ++i)
    {
        covers[i].title = "Cover " + std::to_string(i);
        covers[i].subtitle = "made in year " + std::to_string(i);
    }
    hui::ui::GridView grid;
    grid.style.theme = one;
    grid.style.card.text = hui::ui::CardText::below;
    grid.set_bounds({100.0f, 200.0f, 1600.0f, 800.0f});
    grid.set_items(covers);
    grid.set_sections({{0, "On the pier"}});
    hui::ui::Carousel shelf;
    shelf.style.theme = one;
    shelf.style.card.text = hui::ui::CardText::below;
    shelf.title = "At the harbour";
    shelf.set_bounds({100.0f, 200.0f, 1600.0f, 600.0f});
    shelf.set_items(covers);
    for (int frame = 0; frame < 120; ++frame)
    {
        grid.update(kFrame);
        shelf.update(kFrame);
    }
    for (const bool on_panel : {false, true})
    {
        SCOPED_TRACE(on_panel);
        grid.style.card.on_panel = shelf.style.card.on_panel = on_panel;
        const float wanted = on_panel ? 0.0f : 1.0f;
        const std::vector<Reading> in_grid = readings(grid, one.page);
        EXPECT_FLOAT_EQ(edge(in_grid, "On the pier").a, wanted);
        EXPECT_FLOAT_EQ(edge(in_grid, "made in year 2").a, wanted);
        const std::vector<Reading> on_shelf = readings(shelf, one.page);
        EXPECT_FLOAT_EQ(edge(on_shelf, "At the harbour").a, wanted);
        EXPECT_FLOAT_EQ(edge(on_shelf, "made in year 0").a, wanted);
    }

    const hui::ui::Hint hints[] = {{hui::ui::Button::cross, "Light it"}};
    for (const bool on_page : {true, false})
    {
        hui::ui::Canvas at = canvas();
        list_.keep_text(true);
        const Color none = Color::rgb(0x000000, 0.0f);
        hui::ui::draw_hints(
            list_, at.fonts,
            hui::ui::GlyphStyle::frosted(one.text, one.page, on_page ? one.page_halo : none), hints,
            1, 100.0f, false);
        EXPECT_FLOAT_EQ(edge(FrameReader(list_, one.page).read(), "Light it").a,
                        on_page ? 1.0f : 0.0f);
    }
    // And whatever is drawn next has none of theirs.
    EXPECT_FLOAT_EQ(list_.text_halo().a, 0.0f);
}

// "Black or white, whichever reads": a bright green is a bright colour,
// though it has no red and little blue in it.
TEST_F(ThemeInk, LettersOnAColourAreWhiteOnlyWhereTheyRead)
{
    EXPECT_EQ(hex(Painter::on(Color::rgb(0x000000))), "ffffff");
    EXPECT_EQ(hex(Painter::on(Color::rgb(0x0d6efd))), "ffffff");
    EXPECT_EQ(hex(Painter::on(Color::rgb(0xffffff))), "000000");
    EXPECT_EQ(hex(Painter::on(Color::rgb(0x00dc82))), "000000");
    EXPECT_EQ(hex(Painter::on(Color::rgb(0x00d3bb))), "000000");
    for (const Theme &one : hui::ui::themes())
    {
        for (const Color &color : {one.accent, one.primary, one.danger, one.success, one.warning})
        {
            const Color plain{color.r, color.g, color.b, 1.0f};
            EXPECT_GE(contrast_of(Painter::on(plain), plain), 3.0f)
                << one.id << ": on " << hex(plain);
        }
    }
}

TEST_F(ThemeInk, AThemesMutedTextReadsOnItsPanelAndItsPage)
{
    for (const Theme &one : hui::ui::themes())
    {
        const auto seen = [](Color ink, Color ground) { return hui::gfx::mix(ground, ink, ink.a); };
        const Color panel = hui::ui::solid_surface(one);
        EXPECT_GE(contrast_of(seen(one.text_muted, panel), panel), 3.0f) << one.id;
        const Painter paint(list_, fonts_, one);
        const Color page{one.page.r, one.page.g, one.page.b, 1.0f};
        EXPECT_GE(contrast_of(seen(paint.page_text_muted(), page), page), 3.0f) << one.id;
    }
}

TEST_F(ThemeInk, TheTabsOfATrackReadInEveryTheme)
{
    hui::ui::TabBar tabs;
    tabs.set_tabs({{"Overview"}, {"Saves", 3}, {"Trophies"}});
    tabs.set_bounds({400.0f, 300.0f, 900.0f, 56.0f});
    for (const Theme &one : hui::ui::themes())
    {
        for (const auto kind : {hui::ui::TabKind::pill, hui::ui::TabKind::segmented})
        {
            tabs.style.theme = one;
            tabs.style.kind = kind;
            tabs.style.track = true;
            tabs.update(1.0f);
            const std::vector<Reading> all = readings(tabs, hui::ui::solid_surface(one));
            for (const char *label : {"Saves", "Trophies", "3"})
                EXPECT_GE(find(all, label).contrast, 2.95f) << one.id << ": " << label;
        }
    }
}

TEST_F(ThemeInk, WhatDeletesReadsInEveryTheme)
{
    hui::ui::Menu menu;
    std::vector<hui::ui::MenuItem> items(3);
    items[0].label = "Open";
    items[1].label = "Delete it";
    items[1].danger = true;
    items[2].label = "Delete them all";
    items[2].danger = true;
    menu.set_items(items);
    for (const Theme &one : hui::ui::themes())
    {
        menu.style.theme = one;
        menu.style.backing = 1.0f;
        menu.open({600.0f, 400.0f, 100.0f, 40.0f}, feedback_);
        for (int i = 0; i < 60; ++i)
            menu.update(kFrame);
        menu.handle(nav(hui::Direction::down), feedback_);
        for (int i = 0; i < 60; ++i)
            menu.update(kFrame);
        ASSERT_EQ(menu.focus(), 1);
        const std::vector<Reading> all = readings(menu, one.page);
        EXPECT_GE(find(all, "Delete it").contrast, 2.95f) << one.id << ", in focus";
        EXPECT_GE(find(all, "Delete them all").contrast, 2.95f) << one.id << ", at rest";
    }
}

// A theme whose page is dark and whose panels are light has two inks, and
// rows that lie on neither a panel nor cards of their own are told which.
TEST_F(ThemeInk, BareRowsWriteInTheInkOfWhatTheyLieOn)
{
    const Theme &classic = theme("classic"); // grey panels on a teal page
    hui::ui::ListView list;
    std::vector<hui::ui::ListItem> rows(3);
    rows[0].title = "One";
    rows[1].title = "Two";
    rows[1].subtitle = "It has more to say";
    rows[1].value = "4";
    rows[2].title = "Three";
    list.set_items(rows);
    list.set_bounds({100.0f, 100.0f, 500.0f, 300.0f});
    list.style.theme = classic;
    list.style.panel = false;
    list.style.cards = false;
    hui::ui::DetailList details;
    std::vector<hui::ui::DetailItem> facts(2);
    facts[0].label = "Size";
    facts[0].value = "4 MB";
    facts[1].label = "Region";
    facts[1].value = "Europe";
    details.set_items(facts);
    details.set_bounds({100.0f, 500.0f, 520.0f, 200.0f});
    details.style.theme = classic;
    details.style.panel = false;
    for (const bool on_page : {true, false})
    {
        const Color ground = on_page ? classic.page : classic.surface;
        list.style.on_page = on_page;
        for (int i = 0; i < 60; ++i)
            list.update(kFrame);
        std::vector<Reading> all = readings(list, ground);
        for (const char *text : {"One", "Two", "Three", "It has more to say", "4"})
            EXPECT_GE(find(all, text).contrast, 3.0f) << text << (on_page ? ", page" : ", panel");
        details.style.on_page = on_page;
        details.measure(fonts_);
        for (int i = 0; i < 60; ++i)
            details.update(kFrame);
        all = readings(details, ground);
        for (const char *text : {"Size", "4 MB", "Region", "Europe"})
            EXPECT_GE(find(all, text).contrast, 3.0f) << text << (on_page ? ", page" : ", panel");
    }
}

// An empty field says what it is for, clear of the caret, until something
// is typed in it.
TEST_F(ThemeInk, AnEmptyFieldAsksInEveryTheme)
{
    const hui::gfx::Rect at{400.0f, 400.0f, 600.0f, 56.0f};
    for (const Theme &one : hui::ui::themes())
    {
        list_.clear();
        list_.keep_text(true);
        Painter paint(list_, fonts_, one);
        paint.panel({360.0f, 360.0f, 700.0f, 200.0f});
        paint.field(at, "", true, {}, "What is it called?");
        const Reading asks = find(FrameReader(list_, one.page).read(), "What is it called?");
        EXPECT_GE(asks.contrast, 2.95f) << one.id;
        EXPECT_GT(asks.box.x, at.x + 5.0f) << one.id;
        EXPECT_LT(asks.box.x, at.x + 60.0f) << one.id;

        list_.clear();
        paint.field(at, "Velvet", true, {}, "What is it called?");
        const std::vector<Reading> typed = FrameReader(list_, one.page).read();
        ASSERT_EQ(typed.size(), 1U) << one.id;
        EXPECT_EQ(typed[0].text, "Velvet") << one.id;
        EXPECT_GE(typed[0].contrast, 4.0f) << one.id;
    }
}

} // namespace
