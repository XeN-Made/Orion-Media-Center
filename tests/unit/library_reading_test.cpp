// ORION Media Center - Tests: every text of ORION's screens can be read, in every theme.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "console_scenes.hpp"
#include "reading.hpp"

#include "gfx/backdrop_spec.hpp"
#include "orion/romm.hpp"
#include "orion/shares.hpp"
#include "orion/steamgriddb.hpp"
#include "ui/theme.hpp"

#include <chrono>
#include <thread>
#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <vector>

namespace
{

using hui::Action;
using hui::Direction;
using hui::testing::FrameReader;
using hui::testing::Reading;

// Large text wants 3 to 1. A few themes' own pairs (white on their button's
// colour) are a hair under that and are theirs to choose.
constexpr float kLeast = 2.8f;

// ORION on a console, in a theme, with something in every place a text can
// be.
class LibraryInks : public hui::testing::ConsoleScenes
{
  protected:
    using Design = hui::app::Concept;

    void SetUp() override
    {
        ConsoleScenes::SetUp();
        library_.themes_dir = std::string(HUI_SOURCE_DIR) + "/assets/themes";
        write(dir_ + "/play-log.txt", "1000 1060 PPSA90102\n2000 5060 PPSA90103\n");
    }

    static hui::gfx::Color page_of(const std::string &id)
    {
        for (const hui::ui::Theme &theme : hui::ui::themes())
        {
            if (theme.id == id)
                return theme.page;
        }
        ADD_FAILURE() << "no theme is called " << id;
        return {};
    }

    // The theme ORION wears from its next start on, with the bars behind
    // the hints its own or as named, and the colour of its page.
    void wear(const std::string &theme, hui::gfx::Color page, const std::string &plates = "")
    {
        theme_ = theme;
        page_ = page;
        write(dir_ + "/theme.json", R"({"base": ")" + theme +
                                        (plates.empty() ? "" : R"(", "plates": ")" + plates) +
                                        "\"}");
    }

    // Every text on screen now stands out from what it is written on. The
    // texts, for what is asked of some.
    std::vector<Reading> expect_readable(std::string_view place, const Design &design)
    {
        said(design); // draws it, and keeps the texts
        FrameReader reader(frame_, page_);
        reader.set_picture(kPicture, picture_);
        const std::vector<Reading> readings = reader.read();
        EXPECT_GT(readings.size(), 5U) << place;
        for (const Reading &one : readings)
        {
            if (one.seen < 0.1f)
                continue; // under a screen that covers it
            if ((one.text == "L1" || one.text == "R1") && one.ink.a < 0.5f)
                continue; // faint on purpose: no tab is hidden on that side
            const float inside = std::min(one.box.x + one.box.w, one.clip.x + one.clip.w) -
                                 std::max(one.box.x, one.clip.x);
            const float above = std::min(one.box.y + one.box.h, one.clip.y + one.clip.h) -
                                std::max(one.box.y, one.clip.y);
            if (inside < one.box.w * 0.5f || above < one.box.h * 0.5f)
                continue; // the most of it is past the end of a shelf or a list
            EXPECT_GE(one.contrast, kLeast) << place << ", in " << theme_ << ": \"" << one.text
                                            << "\" at " << one.box.x << ", " << one.box.y;
        }
        return readings;
    }

    // Over a picture that fills the screen, in the library and in a full screen
    // view. It has a place as dark as a night and one as bright as snow:
    // whatever stands on either can be read there, and names at a glance.
    enum class Behind : std::uint8_t
    {
        own,   // the player's picture
        title, // the one of the title in focus
        cover, // its cover, blurred
    };
    static constexpr hui::library::PictureTones kTones{0x04060a, 0xfafafa};
    // The player's own.
    void put_a_picture_behind()
    {
        write(dir_ + "/background.png", "a background");
        context_.wallpaper_texture = kPicture;
        context_.wallpaper_tones = kTones;
    }
    void expect_readable_over(Behind what, float strength,
                              std::initializer_list<const char *> views)
    {
        SCOPED_TRACE(::testing::Message() << (what == Behind::own     ? "the player's own"
                                              : what == Behind::title ? "the title's"
                                                                      : "its cover")
                                          << ", " << strength);
        const std::string pictures = dir_ + "/backdrops/";
        ASSERT_TRUE(hui::save::ensure_directory(dir_ + "/backdrops"));
        std::filesystem::remove(dir_ + "/background.png");
        if (what == Behind::own)
            write(dir_ + "/background.png", "a background");
        for (hui::library::Title &one : library_.titles)
        {
            std::filesystem::remove(pictures + one.id + ".png");
            if (what == Behind::title)
                write(pictures + one.id + ".png", "a background");
            one.texture = what == Behind::cover ? kPicture : 0;
            one.tones = kTones;
        }
        context_.wallpaper_texture = what == Behind::own ? kPicture : 0;
        context_.wallpaper_tones = context_.backdrop_tones = kTones;
        frame_.glass_texture = 93; // panels that let through what is behind them
        for (const std::string_view view : views)
        {
            hui::orion::LibraryPrefs prefs;
            prefs.full_screen = view != "library";
            prefs.full_screen_layout = view == "row" ? "row" : "view";
            prefs.view = "grid";
            prefs.blurred_covers = what == Behind::cover;
            prefs.background_strength = strength;
            context_.backdrop_texture = 0;
            context_.backdrop_shown.clear();
            auto design = show(prefs);
            send(*design, idle(), 0.6f);
            if (what == Behind::title)
            {
                ASSERT_TRUE(context_.backdrop_path.starts_with(pictures)) << view;
                context_.backdrop_shown = context_.backdrop_path; // the shell has read it
                context_.backdrop_texture = kPicture;
            }
            send(*design, idle(), 1.4f);
            ASSERT_TRUE(draws(*design, kPicture)) << view;
            for (const std::uint32_t tone : {kTones.dark, kTones.light})
            {
                picture_ = hui::gfx::Color::rgb(tone);
                expect_names_at_a_glance(expect_readable(view, *design));
            }
        }
    }
    // On the look's own backdrop, which moves: at its darkest and at its
    // lightest, for each word is on both of them sooner or later. (Many looks
    // have a plain page, which is one colour.)
    std::vector<hui::gfx::Color> tones_behind(const Design &design)
    {
        said(design);
        const hui::gfx::BackdropTones tones = hui::gfx::backdrop_tones(frame_.backdrop);
        if (hui::testing::contrast_of(tones.dark, tones.light) < 1.02f)
            return {tones.dark};
        return {tones.dark, tones.light};
    }
    void expect_readable_on_its_backdrop(std::string_view place, const Design &design)
    {
        for (const hui::gfx::Color tone : tones_behind(design))
        {
            page_ = tone;
            expect_names_at_a_glance(expect_readable(place, design));
        }
    }
    // Until nothing is copied: what ORION does in the background ends when the
    // machine lets it, and a line about it that is fading away is read by
    // nobody.
    void let_copies_end(Design &design)
    {
        for (int i = 0; i < 400 && shows(design, "Copying HD pictures"); ++i)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            send(design, idle(), 0.1f);
        }
    }
    // Views of the library on it, and in its grid the emulated games too, which
    // have a row of tabs more.
    void expect_readable_on_its_backdrop(std::initializer_list<std::string_view> views)
    {
        for (const std::string_view view : views)
        {
            SCOPED_TRACE(view);
            hui::orion::LibraryPrefs prefs;
            prefs.full_screen = view == "row";
            prefs.full_screen_layout = "row";
            prefs.view = view == "row" ? "grid" : std::string(view);
            auto design = show(prefs);
            send(*design, idle(), 1.0f);
            let_copies_end(*design);
            expect_readable_on_its_backdrop("the library", *design);
            if (view != "grid")
                continue;
            to_emulators(*design);
            send(*design, idle(), 0.6f);
            let_copies_end(*design);
            for (const hui::gfx::Color tone : tones_behind(*design))
            {
                page_ = tone;
                expect_readable("the emulated games", *design);
            }
        }
    }
    // The soft edge these words have now, how strong it is; 0: none.
    float edge_of(const std::string &words, const Design &design)
    {
        said(design);
        for (const Reading &one : FrameReader(frame_, page_).read())
        {
            if (one.text == words)
                return one.edge.a;
        }
        ADD_FAILURE() << "nothing says " << words << ": " << screen(design);
        return 0.0f;
    }

    void expect_names_at_a_glance(const std::vector<Reading> &readings)
    {
        // White on the teal of classic is no more than 5 to 1 as it is.
        const float least = theme_ == "classic" ? 3.4f : 4.5f;
        int seen = 0;
        for (const Reading &one : readings)
        {
            for (const char *name : {"Library", "Glyph Garden", "Lantern Row"})
            {
                if (one.text != name && one.text != hui::ui::upper(name))
                    continue;
                ++seen;
                EXPECT_GE(one.contrast, least)
                    << theme_ << ": " << one.text << " at " << one.box.x << ", " << one.box.y;
            }
        }
        EXPECT_GE(seen, 1) << "no name is on the screen";
    }

    // How well the line under this word is told from what is round it: the open
    // one of the tabs that stand on the page has one. (Under the tabs the word
    // may be on a cover too.)
    float line_under_tab(const Design &design, const std::string &word)
    {
        said(design);
        FrameReader reader(frame_, page_);
        reader.set_picture(kPicture, picture_);
        float best = 0.0f;
        float highest = hui::gfx::kVirtualHeight;
        for (const Reading &one : reader.read())
        {
            if (one.text != word || one.box.y > highest)
                continue;
            highest = one.box.y;
            best = 0.0f;
            const float foot = one.box.y + one.box.h;
            const hui::gfx::Color page = reader.at(one.box.cx(), foot + 24.0f);
            for (int down = 0; down < 20; ++down)
            {
                const float y = foot + static_cast<float>(down);
                best = std::max(best, hui::testing::contrast_of(reader.at(one.box.cx(), y), page));
            }
        }
        return best;
    }

    // A menu's entry, as the theme letters it (some write in capitals).
    void choose(Design &design, const std::string &entry)
    {
        send(design, press(Action::menu));
        for (const MenuRow &row : menu_rows(design))
        {
            if (row.label == entry || row.label == hui::ui::upper(entry))
                return pick(design, row.label);
        }
        FAIL() << "no entry says " << entry << ": " << screen(design);
    }

    std::string theme_;
    hui::gfx::Color page_;
    static constexpr std::uint32_t kPicture = 91; // what is behind the library, all of
    hui::gfx::Color picture_;                     // this colour
};

// The same in one of ORION's own themes.
class LibraryReading : public LibraryInks, public ::testing::WithParamInterface<const char *>
{
  protected:
    void SetUp() override
    {
        LibraryInks::SetUp();
        wear(GetParam(), page_of(GetParam()));
    }
};

// The rows of the List view, the one in focus lit; the pickers over them,
// as wide as what is chosen in them however the theme letters it; the
// keyboard, empty and typed on; a menu with something to delete; the pill of
// a held Circle.
TEST_P(LibraryReading, TheLibraryAndWhatIsTyped)
{
    hui::orion::LibraryPrefs prefs;
    prefs.view = "list";
    prefs.sort = "played";
    auto design = show(prefs);
    send(*design, idle(), 1.0f);
    expect_readable("the list", *design);
    for (const char *chosen : {"Default (List)", "Default (Recently played)"})
        EXPECT_TRUE(says(*design, chosen) || says(*design, hui::ui::upper(chosen)))
            << chosen << " in " << GetParam() << ": " << screen(*design);
    send(*design, nav(Direction::down));
    expect_readable("its second row", *design);

    send(*design, press(Action::north));
    expect_readable("an empty search", *design);
    type(*design, "ve");
    send(*design, idle()); // the light has come to rest on its key
    expect_readable("a search", *design);
    done(*design);
    expect_readable("what was found", *design);
    send(*design, press(Action::back)); // the search is let go

    to_emulators(*design);
    expect_readable("the emulated games", *design);
    choose(*design, "Remove…");
    send(*design, nav(Direction::down));
    expect_readable("what can be removed", *design);
    send(*design, press(Action::back)); // the entries
    send(*design, press(Action::back)); // the menu

    hui::InputFrame held = press(Action::back);
    send(*design, held, 0.0f);
    held.pressed = 0;
    for (int frame = 0; frame < 48; ++frame)
        send(*design, held, 0.0f); // held for less than it takes to close ORION
    ASSERT_TRUE(shows(*design, "Keep holding")) << screen(*design);
    expect_readable("Circle held", *design);
}

// What was searched for stands beside the tabs, and not on them or on R1
// after them, however long it is; so it does in the full screen view, beside
// the icons.
TEST_P(LibraryReading, ALongSearchStaysClearOfTheTabs)
{
    for (const bool full : {false, true})
    {
        SCOPED_TRACE(full ? "full screen" : "the library");
        hui::orion::LibraryPrefs prefs;
        prefs.full_screen = full;
        auto design = show(prefs);
        send(*design, press(Action::north));
        type(*design, "wwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwww"); // as many as it takes
        done(*design);
        send(*design, idle(), 1.0f);
        said(*design);
        float from = 0.0f; // the search
        float end = 0.0f;  // what is before it on its line
        const std::vector<Reading> all = FrameReader(frame_, page_).read();
        for (const Reading &one : all)
        {
            if (one.text.starts_with("“w") || one.text.starts_with("“W"))
                from = one.box.x;
        }
        ASSERT_GT(from, 0.0f) << screen(*design);
        for (const Reading &one : all)
        {
            const bool tab = one.box.y < (full ? 100.0f : 260.0f) &&
                             one.box.y > (full ? 30.0f : 200.0f) && one.box.x < from;
            if (tab)
                end = std::max(end, one.box.x + one.box.w);
        }
        EXPECT_GT(end, 700.0f) << screen(*design);
        EXPECT_GT(from, end + 8.0f);
        EXPECT_GT(from, full ? 1100.0f : 1430.0f);
    }
}

// The full screen view on the look's own page: its tabs and icons, the name
// beside the tile, what is said of the title, its buttons, and the hints
// while titles are ticked. (On a picture the page is dark in every look:
// orion_full_screen_test.cpp.)
TEST_P(LibraryReading, TheFullScreenView)
{
    write(dir_ + "/play-log.txt", "1000 8200 PPSA90103\n");
    hui::orion::LibraryPrefs prefs;
    prefs.full_screen = true;
    prefs.full_screen_layout = "row";
    auto design = show(prefs);
    send(*design, idle(), 2.0f);
    expect_readable("the full screen view", *design);
    send(*design, nav(Direction::down));
    expect_readable("with the focus on its button", *design);
    send(*design, nav(Direction::right), 1.5f); // it says what it is for
    expect_readable("with the focus on the button beside it", *design);
    send(*design, press(Action::back));
    choose(*design, "Select several…");
    expect_readable("with titles ticked", *design);
    send(*design, press(Action::back));
    send(*design, press(Action::north));
    type(*design, "ve");
    done(*design);
    expect_readable("with what was found", *design);
    send(*design, press(Action::back));
    to_emulators(*design);
    send(*design, idle(), 1.5f);
    expect_readable("an emulated game", *design);
    send(*design, nav(Direction::up));
    send(*design, nav(Direction::up));
    send(*design, nav(Direction::right), 1.5f);
    expect_readable("with the focus on its icons", *design);
}

// And a tab's own view in it: the tabs over the covers, their names under them,
// Continue playing, and the hints while titles are ticked.
TEST_P(LibraryReading, ATabsOwnViewInFullScreen)
{
    write(dir_ + "/play-log.txt", "1000 8200 PPSA90103\n");
    for (const char *view : {"cases", "grid", "list"})
    {
        SCOPED_TRACE(view);
        hui::orion::LibraryPrefs prefs;
        prefs.full_screen = true;
        prefs.full_screen_layout = "view";
        prefs.view = view;
        auto design = show(prefs);
        send(*design, idle(), 2.0f);
        expect_readable("the covers", *design);
        choose(*design, "Select several…");
        send(*design, idle(), 1.0f);
        expect_readable("with titles ticked", *design);
        send(*design, press(Action::back));
        to_emulators(*design);
        send(*design, idle(), 1.5f);
        expect_readable("the emulated games", *design);
    }
}

// Behind the library and both full screen views: the player's own picture, or
// that of the title in focus, in light looks and in dark ones.
TEST_P(LibraryReading, OverAnyPicture)
{
    expect_readable_over(Behind::own, 1.0f, {"library", "view"});
    expect_readable_over(Behind::title, 1.0f, {"library", "row", "view"});
}

// And without a picture, on the backdrop the look has.
TEST_P(LibraryReading, OnItsOwnBackdrop)
{
    expect_readable_on_its_backdrop({"grid", "row"});
}

// A player may put any background behind any look, in any colours (Settings,
// Appearance): a summer's day behind white letters, a neon night behind black
// ones. Its words have the edge that takes then.
TEST_P(LibraryReading, OnABackgroundThatIsHardOnIt)
{
    const bool night = hui::testing::contrast_of(page_, hui::gfx::Color::rgb(0x000000)) < 6.0f;
    write(dir_ + "/theme.json",
          std::string(R"({"base": ")") + GetParam() +
              (night ? R"(", "background": "vista", "sky_top": "#4a90d9", "sky_bottom": "#e8f4ff",
                          "nebula": "#ffffff", "nebula_far": "#9ad06a"})"
                     : R"(", "background": "synthwave", "sky_top": "#000000",
                          "sky_bottom": "#0a1030", "nebula": "#5a1060",
                          "nebula_far": "#203080"})"));
    auto design = show();
    send(*design, idle(), 1.0f);
    expect_readable_on_its_backdrop("the library", *design);
    const float small = edge_of("ORION MEDIA CENTER", *design);
    const float large = edge_of("Library", *design); // read with less, and wide
    EXPECT_GT(small, 0.6f);
    EXPECT_GT(large, 0.4f);
    EXPECT_LT(large, small);
}

// The clouds of a look of glass are over its backdrop, in its colours and as
// thick as the player wants them: on a night that is easy on the words the
// brightest there is, for which they have an edge.
TEST_F(LibraryInks, ThickCloudsCountAsTheBackdropDoes)
{
    theme_ = "orion";
    const auto edge_with = [&](const std::string &clouds)
    {
        write(dir_ + "/theme.json",
              R"({"base": "orion", "background": "gradient", "sky_top": "#000000",
                  "sky_bottom": "#05070f", "nebula": "#ffffff", "nebula_far": "#ffffff",
                  "clouds": )" +
                  clouds + "}");
        auto design = show();
        send(*design, idle(), 1.0f);
        expect_readable_on_its_backdrop("the library", *design);
        return edge_of("ORION MEDIA CENTER", *design);
    };
    EXPECT_FLOAT_EQ(edge_with("0"), 0.0f);
    EXPECT_GT(edge_with("200"), 0.1f);
}

// So it is in the themes players share, one of which has a sun as light as its
// letters. The covers are where they were: only the words on the page have the
// page's colour round them there, and in a look that needs none they have none.
TEST_F(LibraryInks, OfTheSharedThemesOnTheirBackdrops)
{
    for (const char *id : {"arcade-grid", "deep-tide", "ember-dusk", "morning-paper"})
    {
        SCOPED_TRACE(id);
        std::string file;
        ASSERT_TRUE(hui::save::read_file(std::string(HUI_SOURCE_DIR) + "/themes/" + id + ".theme",
                                         &file, 1 << 16));
        write(dir_ + "/themes/" + id + ".theme", file);
        wear(id, {});
        expect_readable_on_its_backdrop({"grid", "list", "cases", "row"});
        auto design = show();
        send(*design, idle(), 1.0f);
        if (std::string_view(id) == "arcade-grid")
            EXPECT_GT(edge_of("ORION MEDIA CENTER", *design), 0.6f);
        if (std::string_view(id) == "morning-paper")
            EXPECT_FLOAT_EQ(edge_of("ORION MEDIA CENTER", *design), 0.0f);
    }
}

// And one the player has a little or a lot fainter, through which the page
// shows, and the cover of a title that has none, blurred.
TEST_F(LibraryInks, OverFaintPicturesAndBlurredCovers)
{
    for (const char *look : {"light", "orion", "classic"})
    {
        wear(look, page_of(look));
        expect_readable_over(Behind::own, 1.0f, {"row"});
        expect_readable_over(Behind::title, 0.6f, {"library", "row", "view"});
        expect_readable_over(Behind::title, 0.4f, {"library", "row", "view"});
        expect_readable_over(Behind::cover, 1.0f, {"library", "row", "view"});
    }
}

// The tabs inside a tab are words on the page in every look: the line under
// the open one is seen there too, or as well as the look has it on its own page
// (a few have it pale).
TEST_P(LibraryReading, TheLineUnderATabOverAnyPicture)
{
    put_a_picture_behind();
    context_.wallpaper_texture = 0; // which is not read yet
    auto design = show();
    to_emulators(*design);
    const float own = line_under_tab(*design, "GBA");
    EXPECT_GT(own, 1.5f) << theme_;
    context_.wallpaper_texture = kPicture;
    send(*design, idle());
    for (const std::uint32_t tone : {kTones.dark, kTones.light})
    {
        picture_ = hui::gfx::Color::rgb(tone);
        EXPECT_GE(line_under_tab(*design, "GBA"), std::min(3.0f, own - 0.05f)) << theme_;
    }
}

// The track the tabs lie on lets it through in some looks: the others are read
// there as well as on the look's own page.
TEST_F(LibraryInks, TabsOnATrackThatLetsAPictureThrough)
{
    put_a_picture_behind();
    for (const char *look : {"blueprint", "acrylic"})
    {
        wear(look, page_of(look));
        auto design = show();
        send(*design, idle(), 1.0f);
        for (const std::uint32_t tone : {kTones.dark, kTones.light})
        {
            picture_ = hui::gfx::Color::rgb(tone);
            int seen = 0;
            for (const Reading &one : expect_readable("the library", *design))
            {
                if (hui::ui::upper(one.text) != "FAVOURITES")
                    continue;
                ++seen;
                EXPECT_GE(one.contrast, 4.4f) << look;
            }
            EXPECT_EQ(seen, 1) << look;
        }
    }
}

// The bars behind the hints and what is said of the title in focus, as the
// player can set them in Appearance: glass, only its rim, or nothing. Without
// glass their words stand on the page itself.
TEST_P(LibraryReading, TheBarsAsThePlayerSetsThem)
{
    for (const char *plates : {"glass", "outline", "none"})
    {
        SCOPED_TRACE(plates);
        wear(GetParam(), page_, plates);
        auto design = show();
        send(*design, idle(), 1.0f);
        expect_readable("the bars", *design);
        send(*design, press(Action::r3)); // and what lies over them
        send(*design, idle(), 1.0f);
        expect_readable("Settings over the bars", *design);
    }
}

// A theme of the player's may have a dark page and light panels, each with
// an ink that does not read on the other: what stands on the page takes the
// page's, the button caps too.
TEST_F(LibraryInks, OfAPageAndOfItsPanelsAreNotMixedUp)
{
    write(dir_ + "/themes/night-desk.theme", "name = Night desk\nextends = light\ndark = true\n"
                                             "[page]\nbackground = none\ncolor = #10131a\n"
                                             "text = #ffffff\ntext_muted = #c9c6ee\n"
                                             "[palette]\ntext = #10131a\n");
    for (const char *plates : {"glass", "outline", "none"})
    {
        SCOPED_TRACE(plates);
        wear("night-desk", hui::gfx::Color::rgb(0x10131a), plates);
        auto design = show();
        send(*design, idle(), 1.0f);
        expect_readable("the library", *design);
        send(*design, press(Action::north));
        type(*design, "ve");
        send(*design, idle());
        expect_readable("a search", *design);
        done(*design);
        expect_readable("what was found", *design);
        send(*design, press(Action::back));
        send(*design, press(Action::r3));
        send(*design, idle(), 1.0f);
        expect_readable("Settings", *design);
    }
}

// The screens that lie over the library, each with its rows on a panel.
TEST_P(LibraryReading, TheScreensOverIt)
{
    write(app_ + "/assets/whats-new.txt",
          "# 01.300.000\nA lantern in the hall | It is lit at night\n"
          "Doors | They open both ways\n");
    context_.version = "01.300.000";
    ASSERT_TRUE(
        hui::orion::write_service_key(dir_, hui::orion::kRommUrl, "http://nas:8080").empty());
    ASSERT_TRUE(hui::orion::write_service_key(dir_, hui::orion::kRommToken, "tok").empty());
    std::vector<hui::orion::RommGame> games;
    for (int i = 0; i < 6; ++i)
    {
        hui::orion::RommGame game;
        game.id = 7 + i;
        game.platform_id = 1;
        game.fs_slug = "gba";
        game.name = "Moss Engine " + std::to_string(i);
        game.fs_name = game.name + ".gba";
        game.size = 4000000;
        games.push_back(game);
    }
    write(dir_ + "/romm-games.tsv", hui::orion::romm_catalogue_text(games));
    hui::orion::LibraryPrefs prefs;
    prefs.setup_done = true;
    auto design = show(prefs);
    send(*design, idle(), 2.5f);
    ASSERT_TRUE(shows(*design, "A lantern in the hall") || shows(*design, "A LANTERN"));
    expect_readable("what is new", *design);
    send(*design, press(Action::back));

    choose(*design, "Details…");
    expect_readable("a game's details", *design);
    send(*design, press(Action::back));

    send(*design, press(Action::l3));
    expect_readable("the activity", *design);
    send(*design, press(Action::back));

    send(*design, press(Action::r3));
    expect_readable("the settings' sections", *design);
    send(*design, nav(Direction::right));
    for (int section = 0; section < 14; ++section)
    {
        send(*design, idle(), 0.35f);
        expect_readable("the settings", *design);
        send(*design, press(Action::page_next), 0.0f);
        if (played(hui::audio::Cue::error))
            break;
    }
    press_setting(*design, "A tab per system: tick the games to download, see which have saves");
    send(*design, press(Action::jump_next));
    send(*design, press(Action::confirm));
    ASSERT_TRUE(shows(*design, "Moss Engine") || shows(*design, "MOSS ENGINE"));
    expect_readable("RomM's games", *design);
}

// The shelf of cases: the names under the one in hand and under those turned
// toward it, what their sleeves say, and the cartridges and boxes.
TEST_P(LibraryReading, TheShelfOfCases)
{
    hui::orion::LibraryPrefs prefs;
    prefs.view = "cases";
    auto design = show(prefs);
    for (int title = 0; title < 7; ++title)
    {
        send(*design, idle(), 1.0f);
        expect_readable("the shelf of cases", *design);
        send(*design, nav(Direction::right));
    }
    to_emulators(*design);
    for (int system = 0; system < 5; ++system)
    {
        send(*design, idle(), 1.0f);
        expect_readable("an emulated game's case", *design);
        next_system(*design);
    }
}

// What is typed stays in its field however long it is, and the keys below
// lie on the keyboard's own panel.
TEST_P(LibraryReading, ALongFolderStaysInItsField)
{
    hui::library::EmulatorApp retroarch;
    retroarch.key = "retroarch";
    retroarch.name = "RetroArch";
    retroarch.title_id = "PPSA90120";
    retroarch.root = dir_ + "/retroarch";
    retroarch.starts_games = true;
    library_.emulator.apps.push_back(retroarch);
    auto design = show();
    // RetroArch's row, its page, the places a folder is picked from.
    to_setting(*design, "Finds the emulators on this");
    send(*design, nav(Direction::down));
    send(*design, press(Action::confirm));
    down_to_setting(*design, "A system's folder (roms/gba)");
    send(*design, press(Action::confirm));
    down_to_setting(*design, "Any folder under /data or /mnt");
    send(*design, press(Action::confirm));
    erase(*design, 14); // /mnt/usb0/roms, offered to begin with
    const std::string hint = "A folder of games, like /mnt/usb0/roms";
    const std::string folder =
        "/mnt/usb0/games/from the shelf in the hall/consoles/portable/wwwwwwwwwwwwwwwwwwwwwwww/end";
    ASSERT_TRUE(says(*design, hint)) << screen(*design);
    const auto in_field = [&](std::string_view end)
    {
        said(*design);
        for (const Reading &one : FrameReader(frame_, page_).read())
        {
            if (!one.text.ends_with(end))
                continue;
            EXPECT_GT(one.box.x, 560.0f) << one.text;
            EXPECT_LT(one.box.x + one.box.w, 1360.0f) << one.text;
            EXPECT_GT(one.box.y, 606.0f) << one.text;
            EXPECT_LT(one.box.y + one.box.h, 664.0f) << one.text;
            return one.text;
        }
        ADD_FAILURE() << "nothing ends in " << end << ": " << screen(*design);
        return std::string();
    };
    EXPECT_EQ(in_field("usb0/roms"), hint);
    type(*design, folder);
    const std::string shown = in_field("/end");
    EXPECT_LT(shown.size(), folder.size());
    EXPECT_GT(shown.size(), 20U);
}

INSTANTIATE_TEST_SUITE_P(Themes, LibraryReading,
                         ::testing::Values("orion", "acrylic", "admin", "ant", "blueprint",
                                           "brutal", "candy", "chakra", "classic", "clay", "code",
                                           "contrast", "crisp", "daisy", "fresh", "friendly",
                                           "gloss", "hazard", "humane", "layers", "light",
                                           "neutral", "paper", "pico", "pill", "pixel", "sketch",
                                           "soft", "standard", "tiles", "utility"),
                         [](const auto &info) { return std::string(info.param); });

} // namespace
