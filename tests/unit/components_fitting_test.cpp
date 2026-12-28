// ORION Media Center - Tests: a text too long for its place is drawn smaller before it is cut.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "component_fixture.hpp"
#include "ui/components/button.hpp"
#include "ui/components/card.hpp"
#include "ui/components/detail_list.hpp"
#include "ui/components/form.hpp"
#include "ui/components/list.hpp"
#include "ui/components/menu.hpp"
#include "ui/components/select.hpp"
#include "ui/components/sheet.hpp"
#include "ui/components/sidenav.hpp"
#include "ui/components/wizard.hpp"

#include <algorithm>
#include <gtest/gtest.h>
#include <string>
#include <utility>
#include <vector>

namespace
{

using hui::Action;
using hui::Direction;

class ComponentsFitting : public hui::testing::ComponentFixture
{
  protected:
    // Draws into a fresh list that keeps the texts, for the checks below.
    template <typename Draw> void drawn(const Draw &draw)
    {
        hui::ui::Canvas frame = canvas();
        list_.keep_text(true);
        draw(frame);
    }
    template <typename Component> void draw(const Component &component)
    {
        drawn([&](hui::ui::Canvas &frame) { component.draw(frame); });
    }
    template <typename Component> void settle(Component &component)
    {
        for (int i = 0; i < 90; ++i)
            component.update(kFrame);
    }
    int at(const std::string &text) const
    {
        const std::vector<std::string> &all = list_.kept_text();
        const auto found = std::find(all.begin(), all.end(), text);
        return found == all.end() ? -1 : static_cast<int>(found - all.begin());
    }
    bool whole(const std::string &text) const
    {
        return at(text) >= 0;
    }
    bool any_cut() const
    {
        const std::vector<std::string> &all = list_.kept_text();
        return std::any_of(all.begin(), all.end(),
                           [](const std::string &text) { return text.ends_with("..."); });
    }
    // The height of a text's first letter: the same letter in two texts
    // tells which of them is the larger.
    float letter(const std::string &text) const
    {
        const int index = at(text);
        if (index < 0)
            return 0.0f;
        const auto glyphs = list_.kept_text_glyphs()[static_cast<std::size_t>(index)];
        return list_.instances()[glyphs.first].rect[3];
    }
};

TEST_F(ComponentsFitting, ALongTextShrinksALittleBeforeItIsCut)
{
    const hui::ui::Painter paint(list_, fonts_, hui::ui::default_theme());
    const std::string text = "Unidades de rede";
    const float full = paint.label_width(text, 26.0f);

    hui::ui::FittedText fitted = shrink_label(paint, text, 26.0f, full + 1.0f);
    EXPECT_EQ(fitted.text, text);
    EXPECT_FLOAT_EQ(fitted.size, 26.0f) << "it fits as it is";

    fitted = shrink_label(paint, text, 26.0f, full * 0.85f);
    EXPECT_EQ(fitted.text, text);
    EXPECT_LT(fitted.size, 26.0f);
    EXPECT_GE(fitted.size, 26.0f * 0.8f) << "no smaller than it must be";
    EXPECT_LE(paint.label_width(fitted.text, fitted.size), full * 0.85f);

    fitted = shrink_label(paint, text, 26.0f, full * 0.4f);
    EXPECT_FLOAT_EQ(fitted.size, 26.0f * 0.75f) << "small print is not read from a sofa";
    EXPECT_TRUE(fitted.text.ends_with("..."));

    // A caption that is small already has little to give, or nothing.
    EXPECT_FLOAT_EQ(shrink_body(paint, text, 17.0f, 20.0f).size, 15.0f);
    EXPECT_FLOAT_EQ(shrink_body(paint, text, 14.0f, 20.0f).size, 14.0f);
    EXPECT_FLOAT_EQ(shrink_body(paint, text, 17.0f, 900.0f).size, 17.0f);
}

// A button that is as wide as its label asks for shows all of it. What is
// round the label, taken off that width again, left a hair less than it
// needs, and "Játék indítása" lost its last letters.
TEST_F(ComponentsFitting, AButtonAsWideAsItsLabelKeepsAllOfIt)
{
    hui::ui::PushButton button;
    button.style.full_width = false;
    for (const bool pictured : {false, true})
    {
        if (pictured)
            button.icon = [](hui::ui::Canvas &, const hui::gfx::Rect &, hui::gfx::Color, float) {};
        for (const hui::ui::Theme &theme : hui::ui::themes())
        {
            button.style.theme = theme;
            for (const char *label : {"Játék indítása", "Keep ORION open", "Spara som nytt tema",
                                      "Zurück zu den Spielen", "Reproducir"})
            {
                button.label = label;
                for (const float x : {96.0f, 333.3f, 1021.7f})
                {
                    button.set_bounds({x, 868.0f, 640.0f, 64.0f});
                    draw(button);
                    EXPECT_FALSE(any_cut()) << theme.name << ": " << label << " at " << x;
                }
            }
        }
    }
}

// Of a path the end says where one is: a menu's heading loses its beginning,
// a whole character at a time, and only when it does not fit.
TEST_F(ComponentsFitting, AMenusPathKeepsItsEnd)
{
    const auto measure = [](std::string_view text) { return static_cast<float>(text.size()); };
    EXPECT_EQ(hui::ui::fit_end("/mnt/usb0", 9.0f, measure), "/mnt/usb0");
    EXPECT_EQ(hui::ui::fit_end("/mnt/usb0/PS5", 9.0f, measure), "...b0/PS5");
    EXPECT_EQ(hui::ui::fit_end("ab\u00fc\u00fccd", 7.0f, measure), "...\u00fccd");
    EXPECT_EQ(hui::ui::fit_end("abc", 2.0f, measure), "...");
    EXPECT_EQ(hui::ui::fit_end("", 2.0f, measure), "");

    // And where the words around a name say what matters, only the name is
    // cut; where it is not there, or nothing of it would be left, the end.
    const std::string text = "Installing Moon Garden  ·  12 MB";
    const auto cut = [&](std::string_view part, float room)
    { return hui::ui::fit_part(text, part, room, measure); };
    const auto whole = static_cast<float>(text.size());
    EXPECT_EQ(cut("Moon Garden", whole), text);
    EXPECT_EQ(cut("Moon Garden", whole - 1.0f), "Installing Moon Ga...  ·  12 MB");
    EXPECT_EQ(cut("Moon Garden", whole - 7.0f), "Installing M...  ·  12 MB");
    EXPECT_EQ(cut("Moon Garden", whole - 8.0f), "Installing Moon Garden...");
    EXPECT_EQ(cut("Sun Garden", whole - 1.0f), "Installing Moon Garden  ·  1...");
    EXPECT_EQ(cut("", whole - 1.0f), "Installing Moon Garden  ·  1...");

    // The same where the measure is the lines a text takes: the longest name
    // that leaves the whole on them, which need not be cut letter by letter.
    const auto lines = [](std::string_view one)
    { return static_cast<float>((one.size() + 9) / 10); };
    const std::string ask = "Delete Moss Engine and the Rest?";
    const auto shorter = [&](std::string_view part, float most)
    { return hui::ui::shorten_part(ask, part, most, lines); };
    const std::string_view engine = "Moss Engine and the Rest";
    EXPECT_EQ(shorter(engine, 4.0f), ask);
    EXPECT_EQ(shorter(engine, 3.0f), "Delete Moss Engine and the...?");
    EXPECT_EQ(shorter(engine, 2.0f), "Delete Moss Engi...?");
    EXPECT_EQ(shorter(engine, 1.0f), "Delete ...?"); // there is no room for it at all
    EXPECT_EQ(hui::ui::shorten_part(ask, engine, 23.0f, measure),
              "Delete Moss Engine...?"); // no blank before the dots
    EXPECT_EQ(shorter("Kiln", 1.0f), ask);
    EXPECT_EQ(shorter("", 1.0f), ask);
    // "Über…": no half of a character is left.
    EXPECT_EQ(hui::ui::shorten_part("\xc3\x9c"
                                    "ber die See?",
                                    "\xc3\x9c"
                                    "ber die See",
                                    0.0f, lines),
              "...?");
    for (std::size_t room = 1; room < 14; ++room)
    {
        const std::string cut = hui::ui::shorten_part("\xc3\x9c\xc3\x9c\xc3\x9c\xc3\x9c?",
                                                      "\xc3\x9c\xc3\x9c\xc3\x9c\xc3\x9c",
                                                      static_cast<float>(room), measure);
        const std::size_t bytes = cut.find_first_of(".?");
        ASSERT_NE(bytes, std::string::npos);
        EXPECT_EQ(bytes % 2, 0u) << cut;
        EXPECT_TRUE(room < 4 || cut.size() <= room) << cut;
    }

    const std::string path = "/mnt/usb0/PS5/CREATE/Screenshots/Harbour Lights/2026/December";
    hui::ui::Menu menu;
    std::vector<hui::ui::MenuItem> items(2);
    items[0].label = path;
    items[0].header = true;
    items[0].cut = hui::ui::LabelCut::beginning;
    items[1].label = path;
    menu.set_items(items);
    menu.set_bounds({0.0f, 0.0f, 1920.0f, 1080.0f});
    menu.open({900.0f, 500.0f, 40.0f, 40.0f}, feedback_);
    settle(menu);
    draw(menu);
    const std::vector<std::string> &said = list_.kept_text();
    const auto ends = [&](std::string_view with)
    {
        return std::any_of(said.begin(), said.end(), [&](const std::string &text)
                           { return text.starts_with("...") && text.ends_with(with); });
    };
    EXPECT_TRUE(ends("/2026/December")) << ::testing::PrintToString(said);
    EXPECT_TRUE(std::any_of(said.begin(), said.end(), [](const std::string &text)
                            { return text.starts_with("/mnt/usb0/PS5") && text.ends_with("..."); }))
        << ::testing::PrintToString(said);
}

// What a name ends in, in brackets, tells it from the others of that name: of
// a game on three discs the end was cut, and the three read alike.
TEST_F(ComponentsFitting, ANameKeepsTheBracketsItEndsIn)
{
    const auto measure = [](std::string_view text) { return static_cast<float>(text.size()); };
    const auto cut = [&](std::string_view name, float width)
    { return hui::ui::fit_name(name, width, measure); };
    EXPECT_EQ(cut("Quiet Bay (Disc 2)", 18.0f), "Quiet Bay (Disc 2)");
    EXPECT_EQ(cut("Quiet Bay (Disc 2)", 17.0f), "Quiet... (Disc 2)");
    EXPECT_EQ(cut("Quiet Bay (Disc 2)", 16.0f), "Quie... (Disc 2)");
    // Less of the name than that says too little: its end goes, as in any text.
    EXPECT_EQ(cut("Quiet Bay (Disc 2)", 15.0f), "Quiet Bay (D...");
    EXPECT_EQ(cut("Reed (Disc 2)", 12.0f), "Reed (Dis...");
    // Several of them stay together while the name has half their length, and
    // then the last alone.
    const std::string_view lane = "Moor Lane Garden (USA) (Disc 2)";
    EXPECT_EQ(cut(lane, 30.0f), "Moor Lane Ga... (USA) (Disc 2)");
    EXPECT_EQ(cut(lane, 25.0f), "Moor La... (USA) (Disc 2)");
    EXPECT_EQ(cut(lane, 24.0f), "Moor Lane Ga... (Disc 2)");
    EXPECT_EQ(cut(lane, 16.0f), "Moor... (Disc 2)"); // no blank before the dots
    EXPECT_EQ(cut("Moor Lane (USA) (Disc 2)", 23.0f), "Moor Lane... (Disc 2)"); // and no bracket
    EXPECT_EQ(cut("Moor Lane  [Rev 1]", 17.0f), "Moor L... [Rev 1]");
    EXPECT_EQ(cut("Moor Lane Garden (Disc 2 (Bonus))", 32.0f), "Moor Lane Ga... (Disc 2 (Bonus))");
    // None at its end, none that open, and nothing but brackets.
    EXPECT_EQ(cut("Moor (USA) Lane", 12.0f), "Moor (USA...");
    EXPECT_EQ(cut("Moor Lane USA)", 12.0f), "Moor Lane...");
    EXPECT_EQ(cut("MoorLane(USA)", 12.0f), "MoorLane(...");
    EXPECT_EQ(cut("(Disc 2) (Side B)", 14.0f), "(Disc 2) (S...");
    EXPECT_EQ(cut("(Disc 2)", 6.0f), "(Di...");
    EXPECT_EQ(cut("Moor (Disc 2)", 2.0f), "...");
    EXPECT_EQ(cut("", 0.0f), "");
    // Whole characters come off, however many bytes they are.
    const std::string u = "\xc3\x9c";
    const std::string umlauts = u + u + u + u + u + u + u + u + " (Disc 2)";
    EXPECT_EQ(cut(umlauts, 24.0f), u + u + u + u + u + u + "... (Disc 2)");
    EXPECT_EQ(cut(umlauts, 23.0f), u + u + u + u + u + "... (Disc 2)");
    EXPECT_EQ(cut(umlauts, 20.0f), u + u + u + u + "... (Disc 2)");

    // In a sentence, as one name or as any text.
    const std::string text = "Installing Quiet Bay (Disc 2)  -  12 MB";
    const auto part = [&](hui::ui::TextCut how)
    {
        return hui::ui::fit_part(text, "Quiet Bay (Disc 2)", static_cast<float>(text.size()) - 1.0f,
                                 measure, how);
    };
    EXPECT_EQ(part(hui::ui::fit_name), "Installing Quiet... (Disc 2)  -  12 MB");
    EXPECT_EQ(part(hui::ui::fit_text), "Installing Quiet Bay (Dis...  -  12 MB");
    // And where the lines it takes are counted.
    const auto lines = [](std::string_view one)
    { return static_cast<float>((one.size() + 9) / 10); };
    const std::string ask = "Delete Quiet Bay Harbour (Disc 2)?";
    const auto shorter = [&](float most)
    { return hui::ui::shorten_part(ask, "Quiet Bay Harbour (Disc 2)", most, lines); };
    EXPECT_EQ(shorter(4.0f), ask);
    EXPECT_EQ(shorter(3.0f), "Delete Quiet Bay... (Disc 2)?");
    EXPECT_EQ(shorter(2.0f), "Delete Quiet Bay...?");
}

// On a card (under its picture and over it), in a list and over a sheet.
TEST_F(ComponentsFitting, TitlesKeepTheBracketsTheyEndIn)
{
    const std::string name = "Long Evening on the Northern Railway (Disc 2)";
    // (Some themes write their titles in capitals.)
    const auto kept = [&]()
    {
        const std::vector<std::string> &said = list_.kept_text();
        return std::count_if(said.begin(), said.end(),
                             [](const std::string &text)
                             {
                                 const std::string big = hui::ui::upper(text);
                                 return big.starts_with("LONG") && big.ends_with("... (DISC 2)");
                             });
    };
    hui::ui::Card card;
    hui::ui::CardItem item;
    item.title = name;
    for (const hui::ui::Theme &theme : hui::ui::themes())
    {
        SCOPED_TRACE(theme.id);
        card.style.theme = theme;
        for (const hui::ui::CardText where : {hui::ui::CardText::below, hui::ui::CardText::over})
        {
            card.style.text = where;
            drawn([&](hui::ui::Canvas &frame)
                  { card.draw(frame, {100.0f, 100.0f, 320.0f, 400.0f}, item, 0.0f); });
            EXPECT_EQ(kept(), 1) << ::testing::PrintToString(list_.kept_text());
        }

        hui::ui::ListView rows;
        rows.style.theme = theme;
        std::vector<hui::ui::ListItem> items(2);
        items[0].title = name;
        items[1].title = name;
        items[1].subtitle = "PS1";
        rows.set_items(items);
        rows.set_bounds({100.0f, 100.0f, 360.0f, 400.0f});
        settle(rows);
        draw(rows);
        EXPECT_EQ(kept(), 2) << ::testing::PrintToString(list_.kept_text());

        hui::ui::Sheet sheet;
        sheet.style.theme = theme;
        sheet.style.size = 460.0f;
        sheet.set_title(name);
        sheet.open(feedback_);
        settle(sheet);
        draw(sheet);
        EXPECT_EQ(kept(), 1) << ::testing::PrintToString(list_.kept_text());
        // What stands beside it begins where it ends.
        const hui::gfx::Rect area = sheet.content_rect();
        EXPECT_GT(sheet.title_end(fonts_), area.x + area.w * 0.5f);
        EXPECT_LE(sheet.title_end(fonts_), area.x + area.w + 0.01f);
    }
}

// As a paragraph (on a disc, on the back of a box): what its lines cannot hold
// goes, and not the brackets.
TEST_F(ComponentsFitting, ANameOnLinesKeepsItsBrackets)
{
    const auto lines = [&](const std::string &name)
    { return hui::ui::name_lines(fonts_.regular, name, 24.0f, 300.0f, 2); };
    const hui::ui::ParagraphLines brief = lines("Quiet Bay Harbour (Disc 2)");
    EXPECT_FALSE(brief.truncated);
    EXPECT_EQ(brief.lines, (std::vector<std::string>{"Quiet Bay Harbour", "(Disc 2)"}));
    const hui::ui::ParagraphLines cut =
        lines("The Extraordinary Expedition of the Clockwork Sea and Back Again (Disc 2)");
    EXPECT_TRUE(cut.truncated);
    ASSERT_EQ(cut.lines.size(), 2u);
    EXPECT_TRUE(cut.lines[0].starts_with("The Extraordinary")) << cut.lines[0];
    EXPECT_TRUE(cut.lines[1].ends_with("... (Disc 2)")) << cut.lines[1];
    for (const std::string &line : cut.lines)
        EXPECT_LE(fonts_.regular.measure(line, 24.0f), 300.0f) << line;
    // A name without any ends in dots.
    const hui::ui::ParagraphLines plain =
        lines("The Extraordinary Expedition of the Clockwork Sea and Back Again");
    EXPECT_TRUE(plain.truncated);
    ASSERT_EQ(plain.lines.size(), 2u);
    EXPECT_TRUE(plain.lines[1].ends_with("...")) << plain.lines[1];
}

// A file's name begins with what it is and ends with its version: of two
// updates of a game a menu showed the same words twice.
TEST_F(ComponentsFitting, AMenusFileKeepsBothItsEnds)
{
    const auto measure = [](std::string_view text) { return static_cast<float>(text.size()); };
    const auto cut = [&](std::string_view text, float width)
    { return hui::ui::fit_middle(text, width, measure); };
    EXPECT_EQ(cut("moon-1.04.pkg", 13.0f), "moon-1.04.pkg");
    EXPECT_EQ(cut("moon-1.04.pkg", 12.0f), "moon...4.pkg");
    EXPECT_EQ(cut("moon-1.04.pkg", 11.0f), "moon....pkg");
    EXPECT_EQ(cut("moon-1.04.pkg", 4.0f), "...g");
    EXPECT_EQ(cut("moon-1.04.pkg", 3.0f), "...");
    EXPECT_EQ(cut("a moon 1.04", 8.0f), "a....04") << "no space before the dots";
    EXPECT_EQ(cut("\u00fc\u00fc\u00fc\u00fc\u00fc\u00fc", 9.0f), "\u00fc...\u00fc\u00fc");
    EXPECT_EQ(cut("", 0.0f), "");

    const std::string name =
        "UP0001-PPSA90151_00-HARBOURLIGHTS000-HARBOUR-LIGHTS-AND-THE-LONG-NIGHT";
    hui::ui::Menu menu;
    std::vector<hui::ui::MenuItem> items(2);
    items[0].label = name + "-A0104-V0100.pkg";
    items[1].label = name + "-A0105-V0100.pkg";
    for (hui::ui::MenuItem &item : items)
    {
        item.shortcut = "Not installed";
        item.cut = hui::ui::LabelCut::middle;
    }
    menu.set_items(items);
    menu.set_bounds({0.0f, 0.0f, 1920.0f, 1080.0f});
    menu.style.width = 600.0f;
    menu.open({900.0f, 500.0f, 40.0f, 40.0f}, feedback_);
    settle(menu);
    draw(menu);
    const std::vector<std::string> &said = list_.kept_text();
    for (const std::string_view end : {"-A0104-V0100.pkg", "-A0105-V0100.pkg"})
    {
        EXPECT_TRUE(std::any_of(said.begin(), said.end(),
                                [&](const std::string &text)
                                {
                                    return text.starts_with("UP0001-PPSA90151") &&
                                           text.find("...") != std::string::npos &&
                                           text.ends_with(end);
                                }))
            << end << ::testing::PrintToString(said);
    }
}

TEST_F(ComponentsFitting, ALongOptionTakesTheRoomItsLabelLeaves)
{
    const std::string longest = "Only the ones that are not on the console yet";
    hui::ui::Form form;
    form.add_choice(1, "Fetch", {"All", longest}, 1);
    form.add_choice(2, "Sound", {"On", "Off"}, 0);
    form.set_bounds({100.0f, 100.0f, 1100.0f, 500.0f});
    settle(form);
    draw(form);
    EXPECT_TRUE(whole(longest));
    EXPECT_TRUE(whole("Fetch"));
    // Its place does not move with what is chosen: the arrow at its left end
    // is where it was.
    const auto left = [&](float y)
    {
        float x = 1920.0f;
        for (const hui::gfx::Instance &shape : list_.instances())
        {
            const auto kind = static_cast<hui::gfx::Shape>(static_cast<int>(shape.params[3]));
            if (kind == hui::gfx::Shape::capsule && std::fabs(shape.extra[1] - y) < 40.0f)
                x = std::min({x, shape.extra[0], shape.extra[2]});
        }
        return x;
    };
    const float wide = left(form.row_rect(0).cy());
    const float plain = left(form.row_rect(1).cy());
    EXPECT_LT(wide, plain - 100.0f) << "an option of three letters needs no more than the others";
    form.set_choice(1, 0);
    settle(form);
    draw(form);
    EXPECT_NEAR(left(form.row_rect(0).cy()), wide, 0.5f);

    // Where the label needs the room too, both give a little.
    form.row(1)->label = "What a tap on the button at the top of the page fetches from there";
    form.set_choice(1, 1);
    settle(form);
    draw(form);
    EXPECT_TRUE(whole(form.row(1)->label));

    // Beside a long label short options have less than the other rows' width.
    form.row(2)->label = "The sound that is heard when a page of the book is turned, if any";
    form.set_bounds({100.0f, 100.0f, 860.0f, 500.0f});
    settle(form);
    draw(form);
    EXPECT_TRUE(whole(form.row(2)->label));
    EXPECT_TRUE(whole("On"));
}

TEST_F(ComponentsFitting, AFormsValuesAndNumbersAreWholeInEveryTheme)
{
    const std::string address = "github.com/someone/a-project-of-theirs/releases";
    for (const hui::ui::Theme &theme : hui::ui::themes())
    {
        SCOPED_TRACE(theme.id);
        hui::ui::Form form;
        form.style.theme = theme;
        form.add_value(1, "Releases", address);
        form.add_slider(2, "Strength", 100.0f, 0.0f, 100.0f).unit = "%";
        form.add_slider(3, "Speed", 1.0f, 1.0f, 2.0f);
        form.row(3)->format = [](float) { return std::string("1.25x"); };
        form.set_bounds({100.0f, 100.0f, 1100.0f, 500.0f});
        settle(form);
        draw(form);
        EXPECT_TRUE(whole(address) || whole(hui::ui::upper(address)));
        EXPECT_FALSE(any_cut());
    }
}

TEST_F(ComponentsFitting, ARailHasOneSizeForAllItsLabels)
{
    hui::ui::SideNav rail;
    const auto set = [&](const std::string &longest)
    {
        std::vector<hui::ui::NavEntry> entries(3);
        entries[0].label = "Library";
        entries[1].label = longest;
        entries[2].label = "Looks";
        rail.set_entries(std::move(entries));
        rail.set_bounds({96.0f, 200.0f, 400.0f, 500.0f});
        settle(rail);
        draw(rail);
    };
    std::string longest = "Labels";
    set(longest);
    const float plain = letter("Library");
    EXPECT_GT(plain, 0.0f);
    EXPECT_NEAR(letter("Looks"), plain, 0.01f);

    // Longer and longer, to the first that does not fit at the rail's size.
    while (longest.size() < 60 && letter("Library") > plain - 0.1f)
    {
        longest += "s";
        set(longest);
    }
    EXPECT_TRUE(whole(longest));
    EXPECT_LT(letter(longest), plain - 0.1f);
    EXPECT_NEAR(letter("Library"), letter(longest), 0.01f);
    EXPECT_NEAR(letter("Looks"), letter(longest), 0.01f);
}

// The Pixel look has a smallest size: a rail of words alone had a tiny letter
// before each, the initial that stands in for an icon.
TEST_F(ComponentsFitting, ARailOfWordsAloneHasNoInitials)
{
    for (const hui::ui::Theme &theme : hui::ui::themes())
    {
        hui::ui::SideNav rail;
        rail.style.theme = theme;
        std::vector<hui::ui::NavEntry> entries(3);
        entries[0].label = "Library";
        entries[1].label = "\xC3\x9C"
                           "bersicht"; // "Übersicht"
        entries[2].label = "Looks";
        rail.set_entries(std::move(entries));
        rail.set_bounds({96.0f, 200.0f, 400.0f, 500.0f});
        settle(rail);
        draw(rail);
        EXPECT_EQ(list_.kept_text().size(), 6u) << theme.name << ": initials and labels";
        EXPECT_TRUE(whole("\xC3\x9C")) << theme.name << ": half a letter is drawn as a \"?\"";
        const std::size_t with = list_.instances().size();

        rail.style.icon_size = 0.0f;
        settle(rail);
        draw(rail);
        EXPECT_EQ(list_.kept_text().size(), 3u) << theme.name;
        EXPECT_LE(list_.instances().size() + 6u, with)
            << theme.name << ": neither a letter nor a ring for any of the three";
    }
}

TEST_F(ComponentsFitting, ALongStepTakesASecondLineWhenItMay)
{
    hui::ui::Wizard wizard;
    wizard.set_steps({{"Tabs"}, {"Themes and backgrounds"}, {"Themes"}});
    wizard.set_bounds({100.0f, 100.0f, 480.0f, 140.0f});
    settle(wizard);
    draw(wizard);
    EXPECT_TRUE(any_cut());

    wizard.style.label_lines = 2;
    draw(wizard);
    EXPECT_FALSE(any_cut());
    ASSERT_TRUE(whole("Themes and"));
    ASSERT_TRUE(whole("backgrounds"));
    EXPECT_GT(list_.kept_text_at()[static_cast<std::size_t>(at("backgrounds"))].y,
              list_.kept_text_at()[static_cast<std::size_t>(at("Themes and"))].y + 10.0f);
    const float full = letter("Themes");
    EXPECT_FLOAT_EQ(letter("Themes and"), full) << "it has its size back on two lines";

    // A little too long only: all of them a little smaller, on one line.
    wizard.set_steps({{"Tabs"}, {"Themes, sounds"}, {"Themes"}});
    settle(wizard);
    draw(wizard);
    EXPECT_TRUE(whole("Themes, sounds"));
    EXPECT_LT(letter("Themes"), full);
    EXPECT_FLOAT_EQ(letter("Themes"), letter("Themes, sounds"));
}

TEST_F(ComponentsFitting, APairWithoutAValueHasTheRowToItself)
{
    hui::ui::DetailList sheet;
    const std::string action = "Take it out of the favourites";
    sheet.set_items({{action, "", false, true}, {"Path", "/data/games"}});
    sheet.style.label_share = 0.3f;
    sheet.style.copy_mark = false;
    sheet.set_bounds({1200.0f, 200.0f, 420.0f, 400.0f});
    settle(sheet);
    draw(sheet);
    EXPECT_TRUE(whole(action));
    const float full = letter(action);

    // Beside a value it keeps to its column.
    sheet.set_items({{action, "Yes", false, true}, {"Path", "/data/games"}});
    settle(sheet);
    draw(sheet);
    EXPECT_FALSE(whole(action));
    EXPECT_TRUE(whole("Yes"));
    EXPECT_GT(full, 0.0f);
}

TEST_F(ComponentsFitting, ADropdownIsAsWideAsItsLongestOption)
{
    const std::string longest = "The ones that were added to the library last";
    hui::ui::Select select;
    select.set_options({{"Name"}, {longest}});
    select.set_index(0);
    select.set_bounds({1500.0f, 200.0f, 324.0f, select.preferred_height()});
    select.set_limits({96.0f, 0.0f, 1728.0f, 1080.0f});
    draw(select); // the fonts arrive with the first frame
    feedback_.clear();
    select.handle(press(Action::confirm), feedback_);
    settle(select);
    drawn([&](hui::ui::Canvas &frame) { select.draw_popover(frame); });
    EXPECT_TRUE(whole(longest));
    const hui::gfx::Rect list = select.popover_rect();
    EXPECT_GT(list.w, 324.0f);
    EXPECT_NEAR(list.x + list.w, 1824.0f, 0.5f) << "it grows away from the screen's edge";

    // Short options leave it as wide as the field, and a width of its own is
    // the one it has.
    select.set_options({{"Name"}, {"Size"}});
    draw(select);
    EXPECT_FLOAT_EQ(select.popover_rect().w, 324.0f);
    select.style.popover_width = 500.0f;
    EXPECT_FLOAT_EQ(select.popover_rect().w, 500.0f);
}

TEST_F(ComponentsFitting, ACardsSecondLineShrinksAndItsNameDoesNot)
{
    hui::ui::CardLook look;
    look.title_size = 22.0f;
    look.subtitle_size = 20.0f;
    hui::ui::ComponentStyle style;
    hui::ui::CardItem item;
    item.title = "GBA";
    item.subtitle = "GBA, not installed";
    const auto card = [&](float width)
    {
        drawn([&](hui::ui::Canvas &frame)
              { draw_card(frame, style, look, {100.0f, 100.0f, width, 300.0f}, item, {}); });
    };
    card(400.0f);
    ASSERT_TRUE(whole(item.subtitle));
    const float full = letter(item.subtitle);
    const hui::ui::Painter paint(list_, fonts_, style.theme);
    card(paint.body_width(item.subtitle, 20.0f) * 0.9f);
    EXPECT_TRUE(whole(item.subtitle));
    EXPECT_LT(letter(item.subtitle), full);
    // Narrower than that, its short form stands in, when it has one.
    const float narrow = paint.body_width("not installed", 20.0f) + 1.0f;
    card(narrow);
    EXPECT_FALSE(whole(item.subtitle));
    EXPECT_TRUE(any_cut());
    item.subtitle_short = "not installed";
    card(narrow);
    EXPECT_TRUE(whole("not installed"));
    EXPECT_FALSE(any_cut());
    card(400.0f);
    EXPECT_TRUE(whole(item.subtitle));
    // Names of different lengths stand side by side: they keep one size.
    item.title = "A name that is a good deal longer than the card it is under";
    card(200.0f);
    EXPECT_FALSE(whole(item.title));
}

} // namespace
