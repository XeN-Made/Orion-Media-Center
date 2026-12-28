// ORION Media Center - The full screen view: the tabs over a row of games, or a tab's own view.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "orion/page_ink.hpp"
#include "orion/prefs.hpp"
#include "ui/components/button.hpp"
#include "ui/components/carousel.hpp"
#include "ui/components/tabs.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <utility>

namespace hui::orion
{

// What is said of the title in focus, in the lower left of the screen.
struct FullScreenWords
{
    std::string id;      // whose they are; empty: nobody's
    std::string kind;    // "PS5  ·  Installed"
    std::string name;    // as large as it fits
    std::string history; // "Played 3 h, a day ago"; empty: none
    bool app = false;    // it is opened, not played
};

// The library laid out as the console's own home screen is (Settings,
// Library, Full screen, or the touchpad): the player's tabs at the top left,
// search, settings and the clock at the top right, one row of games under
// them, and the rest of the screen for the one in focus: its picture, its
// name, and what can be done with it. No title of a page, no pickers and no
// row of buttons.
//
// It draws all that and moves the focus about in it. The titles, their
// pictures and the tabs are the library's: it fills `tiles`, lends its two
// rows of tabs, and does what handle() says the player asked for.
//
// A tab may keep its own view instead of the row (LibraryPrefs::
// full_screen_row): the library draws that from under_tabs() down, and has the
// pad for as long as the focus is in it (Zone::tiles). There are no tiles then,
// no words and no case; rise() takes the focus up to the tabs.
//
//   orion::FullScreen full;
//   full.set_theme(theme, covers, look, reduced_motion);
//   full.set_layout(orion::CoverShape::square, false);
//   full.tiles.set_items(items);
//   ...
//   switch (full.handle(input, tabs, nullptr, feedback)) { ... }
//   full.set_words(words);
//   full.update(dt, fonts, &tabs, nullptr);
//   ...
//   full.draw_veils(frame.scene, picture_shown);
//   full.tiles.draw(scene);
//   full.draw(overlay, tabs, nullptr, {});
class FullScreen
{
  public:
    // What has the focus.
    enum class Zone : std::uint8_t
    {
        tiles,
        inner, // the tabs inside the active one, on a line of their own
        tabs,
        search,
        settings,
        play,
        options,
    };
    // What the library is asked to do.
    enum class Asked : std::uint8_t
    {
        none,
        tab,       // `tabs` went to another tab
        inner_tab, // `inner` did
        search,
        settings,
        play,
        options,
    };

    FullScreen();

    // What is written on the page is written in this theme: the look's, on
    // what is behind it now (set_theme() and set_picture() fill it).
    ui::ComponentStyle style;
    ui::Carousel tiles; // the row: its items and how a cover is drawn are the library's

    // The look's theme, and how the covers wear it: their theme, their
    // corners, their ring and their glow (the grid's).
    void set_theme(const ui::Theme &theme, const ui::Theme &covers, const ui::CardLook &look,
                   bool reduced_motion);
    // What is written on the page is drawn in, where a picture is behind it
    // that has the library's veil and not this view's: the player's own, or a
    // title's under a tab's own view. set_theme() takes the look's again.
    void set_inks(const PageInks &inks);
    // How much of a picture fills the screen behind it, 0 to 1, and how light
    // it is where it is lightest. On one the page is dark and its ink light, as
    // on the console's own home screen: a look whose page is white would hide
    // the picture under white, or could not be read on it.
    void set_picture(float amount, gfx::Color lightest = gfx::Color::rgb(0x000000));
    // The shape of the tab's covers, and whether it has tabs inside it, whose
    // line moves the row down.
    void set_layout(CoverShape shape, bool inner);
    // What is written on it, in the language of now.
    void speak();
    // The library's rows of tabs as this view shows them: words on the page.
    static void style_tabs(ui::TabBarStyle *tabs, ui::TabBarStyle *inner);

    void set_words(FullScreenWords words);
    // The title in focus has no picture as large as the screen: its case
    // stands at the right instead, once the focus rests on it.
    void set_case(bool wanted)
    {
        case_wanted_ = wanted;
    }
    // Nothing is started while titles are ticked or one is moved: no buttons.
    void set_buttons(bool shown)
    {
        buttons_ = shown;
    }
    // "8:07 PM"; empty where the console does not say what time it is.
    void set_clock(std::string text)
    {
        clock_ = std::move(text);
    }
    // What was searched for, and whether Circle clears it now.
    void set_query(std::string query, bool clears)
    {
        query_ = std::move(query);
        query_clears_ = clears;
    }

    // Where a tab's own view begins, under the tabs or under those inside it.
    static float under_tabs(bool inner);

    Zone zone() const
    {
        return zone_;
    }
    // Moves the focus without a sound.
    void focus(Zone zone)
    {
        zone_ = zone;
    }
    // From the tab's own view up to the tabs: those inside the tab, if any.
    void rise(bool inner, ui::Feedback &feedback)
    {
        go(inner ? Zone::inner : Zone::tabs, feedback);
    }
    // Plays the row's entrance, with the focus on it.
    void enter();

    // One frame of the pad. The tabs turn under it (with their own cue), and
    // the row moves its own focus. Confirm on a tile is `play`.
    Asked handle(const InputFrame &input, ui::TabBar &tabs, ui::TabBar *inner,
                 ui::Feedback &feedback);
    // Before the tabs' own update(): it gives them their place and says which
    // of them has the focus. inner: none on a tab without tabs inside it.
    // on_top: nothing lies over the view. Under a menu or a sheet its icons
    // say no more what they do.
    void update(float dt, bool on_top, const ui::Fonts &fonts, ui::TabBar *tabs, ui::TabBar *inner);

    // The page's colour over a picture as large as the screen, deep under
    // what is written and light elsewhere, by how far the picture has come.
    // In the scene, under the tiles.
    void draw_veils(gfx::DrawList &scene, float amount) const;
    // How much of each part is there: a note stands over the top of the
    // screen, a panel over its corner, the keyboard over the words.
    struct Shown
    {
        float tabs = 1.0f;
        float corner = 1.0f;
        float words = 1.0f;
    };
    void draw(ui::Canvas &canvas, const ui::TabBar &tabs, const ui::TabBar *inner,
              const Shown &shown) const;

    // Whose case stands at the right, or stood there a moment ago; empty:
    // nobody's.
    const std::string &case_id() const
    {
        return case_id_;
    }
    // Where it stands now, and how far it is turned (it comes in from the
    // right, turning); none while there is none to see.
    struct CaseStand
    {
        gfx::Rect room;    // it stands on its lower edge, in its middle
        float turn = 0.0f; // radians; below 0 its spine shows
    };
    std::optional<CaseStand> case_stand() const;
    // The light it stands in, of this colour. In the scene, under the case.
    void draw_light(gfx::DrawList &scene, gfx::Color colour) const;

    // What its button caps stand on.
    gfx::Color ground() const
    {
        return glyphs_.ground;
    }
    // Where a menu about the title in focus opens.
    gfx::Rect menu_anchor() const;
    // Where the icons, and what was searched for before them, begin.
    float corner_from() const
    {
        return query_from_;
    }

  private:
    bool can_start() const
    {
        return buttons_ && !tiles.items().empty();
    }
    void wear();
    void go(Zone zone, ui::Feedback &feedback, bool back = false);
    float x_of(Zone zone) const;
    void place(const ui::Fonts &fonts, ui::TabBar *tabs, ui::TabBar *inner);
    void draw_corner(ui::Canvas &canvas, ui::Painter &paint) const;
    void draw_name(ui::Canvas &canvas, ui::Painter &paint) const;
    void draw_words(ui::Canvas &canvas, ui::Painter &paint) const;

    ui::Theme theme_ = ui::default_theme(); // the look's own
    PageInks inks_;                         // on its page, where no picture has this view's veil
    float picture_ = 0.0f;
    gfx::Color lightest_ = gfx::Color::rgb(0x000000); // of the picture
    float more_ = 0.0f;                               // veil, that it is so light
    ui::GlyphStyle glyphs_ = ui::GlyphStyle::dark();  // of the button that clears a search
    ui::IconButton search_;
    ui::IconButton settings_;
    ui::PushButton play_;
    ui::IconButton options_;
    bool on_top_ = true;
    Zone zone_ = Zone::tiles;
    CoverShape shape_ = CoverShape::automatic; // none yet: the first set_layout() is a change
    bool inner_ = false;
    bool buttons_ = true;
    std::string clock_;
    std::string query_;
    std::string query_line_; // as much of it as there is room for
    bool query_clears_ = false;
    float query_from_ = gfx::kVirtualWidth; // where it begins; the tabs end before it
    ui::Pulse refusal_;
    // The words wanted, those drawn, and how much of these is there.
    FullScreenWords words_;
    FullScreenWords said_;
    float said_in_ = 0.0f;
    float rest_ = 0.0f; // seconds the focus has been on this title
    bool case_wanted_ = false;
    std::string case_id_;
    float case_in_ = 0.0f;
};

} // namespace hui::orion
