// ORION Media Center - Test fixture: a library of invented games, and the hands to use it.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "concept_fixture.hpp"
#include "concepts/concepts.hpp"
#include "core/save_file.hpp"
#include "library/library.hpp"
#include "orion/prefs.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace hui::testing
{

// A game for every way a case is made, each under its system: the name the
// libretro database gives the system is what ORION knows its case by.
struct SceneGame
{
    const char *name;
    const char *system;
    const char *tag; // what its row and its case's band call the system
};

inline constexpr SceneGame kSceneGames[] = {
    {"Amber Vault", "Nintendo - Game Boy Advance", "GBA"}, // a box, a cartridge in it
    {"Brass Meridian", "Nintendo - Super Nintendo Entertainment System", "SNES"}, // a wide box
    {"Cinder Atlas", "Sony - PlayStation", "PS1"},                                // a jewel case
    {"Dusk Harbour", "Sony - PlayStation Portable", "PSP"},                       // clear plastic
    {"Ember Run", "Sega - Mega Drive - Genesis", "GENESIS"},                      // a moulded case
};

// The Library design over the console's titles of tests/fixtures/library and
// kSceneGames, each its system's only game, with a folder of its own for
// what ORION keeps. A test dresses the titles before show(), then plays as a
// player does: by what the screen says, not by counting rows.
class LibraryScenes : public ConceptFixture
{
  protected:
    void SetUp() override
    {
        dir_ = ::testing::TempDir() + "orion-library-scenes";
        std::filesystem::remove_all(dir_);
        ASSERT_TRUE(save::ensure_directory(dir_));
        library_.state_dir = dir_;
        const std::string base = std::string(HUI_SOURCE_DIR) + "/tests/fixtures/library";
        library::ScanOptions options;
        options.roots = {base + "/homebrew"};
        options.icon_cache = base + "/icon-cache";
        library_.titles = library::scan(options);
        library_.scanned = true;
        int number = 0;
        for (const SceneGame &game : kSceneGames)
        {
            library::Title rom;
            rom.id = "rom-00000000000" + std::to_string(++number);
            rom.name = game.name;
            rom.system = game.system;
            rom.rom = dir_ + "/" + game.name + ".bin";
            rom.path = rom.rom;
            rom.source = library::Source::image;
            ASSERT_TRUE(save::write_atomic(rom.rom, "game").empty());
            library_.titles.push_back(rom);
            library::System system;
            system.name = game.system;
            system.short_name = game.tag;
            system.games = 1;
            library_.emulator.systems.push_back(system);
        }
    }
    void TearDown() override
    {
        std::filesystem::remove_all(dir_);
    }

    // The library as these settings show it.
    std::unique_ptr<app::Concept> show(const orion::LibraryPrefs &prefs = {})
    {
        EXPECT_TRUE(orion::save_prefs(dir_, prefs));
        return concepts::make_library(context_);
    }
    static orion::LibraryPrefs in_view(const char *view, bool cases_3d = true)
    {
        orion::LibraryPrefs prefs;
        prefs.view = view;
        prefs.cases_3d = cases_3d;
        return prefs;
    }
    // What ORION has saved by now.
    orion::LibraryPrefs saved() const
    {
        return orion::load_prefs(dir_);
    }
    library::Title &game(const char *name)
    {
        const auto found =
            std::find_if(library_.titles.begin(), library_.titles.end(),
                         [&](const library::Title &title) { return title.name == name; });
        EXPECT_NE(found, library_.titles.end()) << name;
        return *found;
    }
    // All, Games, Homebrew, Media, Favourites, then Emulators and the first
    // system under it; R2 goes on to the next.
    void to_emulators(app::Concept &design)
    {
        for (int i = 0; i < 5; ++i)
            send(design, press(Action::page_next));
    }
    void next_system(app::Concept &design)
    {
        send(design, press(Action::jump_next));
    }

    // How many shapes the screen is made of now, and what lies over it.
    std::size_t shapes(const app::Concept &design)
    {
        frame_.reset();
        design.draw(frame_);
        return frame_.scene.instances().size() + frame_.overlay.instances().size();
    }
    // A picture is drawn, on the screen or over it.
    bool draws(const app::Concept &design, std::uint32_t texture)
    {
        frame_.reset();
        design.draw(frame_);
        for (const gfx::DrawList *list : {&frame_.scene, &frame_.overlay})
        {
            for (const gfx::Run &run : list->runs())
            {
                if (run.texture == texture && run.count > 0)
                    return true;
            }
        }
        return false;
    }
    // One of the texts on screen starts like this: a note or a row's
    // description, which may be cut to its room.
    bool shows(const app::Concept &design, std::string_view start)
    {
        for (const std::string &one : said(design))
        {
            if (one.starts_with(start))
                return true;
        }
        return false;
    }

    // What was drawn last (Settings, a menu, a note) on one line, for a
    // failure to say what was there.
    std::string screen(const app::Concept &design)
    {
        const std::vector<std::string> texts = said(design);
        std::string all;
        for (std::size_t i = texts.size() > 40 ? texts.size() - 40 : 0; i < texts.size(); ++i)
            all += (all.empty() ? "" : " | ") + texts[i];
        return all;
    }

    // The rows of the menu that is open, top to bottom. A menu is drawn
    // last, a row under a row up one column; what is written beside a row's
    // label (a shortcut, where the title is now) is on its line, a smaller
    // text a pixel or two higher.
    static constexpr float kSameLine = 12.0f; // baselines this close are one row's
    struct MenuRow
    {
        std::string label;
        bool here = false; // marked Here: where things are now, not to be chosen
    };
    std::vector<MenuRow> menu_rows(const app::Concept &design)
    {
        const std::vector<Placed> all = placed(design);
        std::vector<MenuRow> rows;
        float column = 0.0f;
        float above = 0.0f; // the baseline of the row read last, the one below
        for (std::size_t end = all.size(); end > 0;)
        {
            // One row: the texts on the baseline of the last one not read yet.
            std::size_t begin = end - 1;
            while (begin > 0 && std::fabs(all[begin - 1].y - all[end - 1].y) < kSameLine)
                --begin;
            std::size_t label = begin;
            MenuRow row;
            for (std::size_t i = begin; i < end; ++i)
            {
                label = all[i].x < all[label].x ? i : label;
                row.here = row.here || all[i].text == "Here";
            }
            if (!rows.empty() &&
                (all[label].y > above - kSameLine || std::fabs(all[label].x - column) > 1.0f))
                break; // not a row of this menu any more
            row.label = all[label].text;
            column = all[label].x;
            above = all[label].y;
            rows.insert(rows.begin(), row);
            end = begin;
        }
        return rows;
    }
    // The menu that is open on one line, its rows top to bottom: "Launch |
    // Details… | …", a row marked Here with "(here)" after it.
    std::string menu_text(const app::Concept &design)
    {
        std::string text;
        for (const MenuRow &row : menu_rows(design))
            text += (text.empty() ? "" : " | ") + row.label + (row.here ? " (here)" : "");
        return text;
    }
    // In the menu that is open, the entry of this name, then Cross. A menu
    // opens on its first row or where its screen puts it: a held Down stops
    // at the last row wherever it started, and from there it is counted up.
    void pick(app::Concept &design, const std::string &entry)
    {
        const std::vector<MenuRow> rows = menu_rows(design);
        std::size_t to = 0;
        while (to < rows.size() && rows[to].label != entry)
            ++to;
        ASSERT_LT(to, rows.size()) << "no \"" << entry << "\" in the menu";
        ASSERT_FALSE(rows[to].here) << "\"" << entry << "\" is where things are already";
        InputFrame held = nav(Direction::down);
        held.nav_repeat = true;
        for (std::size_t row = 0; row < rows.size(); ++row)
            send(design, held, 0.0f);
        for (std::size_t row = rows.size() - 1; row > to; --row)
            send(design, nav(Direction::up), 0.0f);
        send(design, press(Action::confirm));
    }
    // Options on the title in focus, then that entry of its menu.
    void choose(app::Concept &design, const std::string &entry)
    {
        send(design, press(Action::menu));
        pick(design, entry);
    }

    // Types on the on-screen keyboard as a player does: to the key from the
    // keyboard's first, Cross, and back. Letters, digits and ' , . ? have
    // keys there; a capital takes L2 first, a sign is on the layout R2
    // turns to, and a space is Triangle.
    void type(app::Concept &design, std::string_view text)
    {
        static constexpr std::string_view kLetters[] = {"1234567890", "qwertyuiop", "asdfghjkl'",
                                                        "zxcvbnm,.?"};
        static constexpr std::string_view kSigns[] = {"1234567890", "!@#$%^&*()", "-_=+[]{}<>",
                                                      "/\\|:;\"'~`?"};
        for (const char letter : text)
        {
            if (letter == ' ')
            {
                send(design, press(Action::north), 0.0f);
                continue;
            }
            const bool capital = letter >= 'A' && letter <= 'Z';
            const char key = capital ? static_cast<char>(letter - 'A' + 'a') : letter;
            int row = 0;
            std::size_t column = 0;
            const auto find = [&](const std::string_view *rows)
            {
                for (row = 0; row < 4; ++row)
                {
                    column = rows[row].find(key);
                    if (column != std::string_view::npos)
                        return true;
                }
                return false;
            };
            const bool sign = !find(kLetters);
            ASSERT_TRUE(!sign || find(kSigns)) << "no key types '" << letter << "'";
            if (sign)
                send(design, press(Action::jump_next), 0.0f);
            if (capital)
                send(design, press(Action::jump_prev), 0.0f);
            for (int i = 0; i < row; ++i)
                send(design, nav(Direction::down), 0.0f);
            for (std::size_t i = 0; i < column; ++i)
                send(design, nav(Direction::right), 0.0f);
            send(design, press(Action::confirm), 0.0f);
            for (std::size_t i = 0; i < column; ++i)
                send(design, nav(Direction::left), 0.0f);
            for (int i = 0; i < row; ++i)
                send(design, nav(Direction::up), 0.0f);
            if (sign)
                send(design, press(Action::jump_next), 0.0f);
        }
    }
    // Square takes the last letter away.
    void erase(app::Concept &design, int letters)
    {
        for (int i = 0; i < letters; ++i)
            send(design, press(Action::west), 0.0f);
    }
    // Options is the keyboard's Done.
    void done(app::Concept &design)
    {
        send(design, press(Action::menu));
    }

    // Settings, on the row that explains itself like this: a row unfolds
    // its description while it has the focus (the one left folds away, which
    // takes a moment: kUnfold), so the rows are walked from the first
    // section's first to the last one's last until it is there. R3 opens
    // Settings when they are not open; a page inside a section (a tab's, a
    // label's) is left for the sections on the way.
    static constexpr float kUnfold = 0.6f;
    // Settings are open: their hint bar names L1 and R1. (The rail of
    // sections is no sign of it: Appearance's rows hide it, to show the
    // library they change.)
    bool in_settings(const app::Concept &design)
    {
        return says(design, "Sections");
    }
    void to_setting(app::Concept &design, std::string_view description)
    {
        if (!in_settings(design))
        {
            send(design, press(Action::r3));
            send(design, nav(Direction::right), 0.0f); // from the rail into the rows
        }
        send(design, idle(), kUnfold);
        if (shows(design, description))
            return;
        for (int section = 0; section < 16; ++section)
        {
            send(design, press(Action::page_prev), 0.0f);
            if (played(audio::Cue::error))
                break; // the first section: L1 has nowhere to go
        }
        // L1 refused at once: the focus is where it was, not on the first row.
        for (int row = 0; row < 80; ++row)
        {
            send(design, nav(Direction::up), 0.0f);
            if (!played(audio::Cue::focus))
                break;
        }
        for (int section = 0; section < 16; ++section)
        {
            for (int row = 0; row < 80; ++row)
            {
                send(design, idle(), kUnfold);
                if (shows(design, description))
                    return;
                send(design, nav(Direction::down), 0.0f);
                if (!played(audio::Cue::focus))
                    break; // the section's last row
            }
            send(design, press(Action::page_next), 0.0f);
            if (played(audio::Cue::error))
                break; // the last section
        }
        FAIL() << "no row in Settings says \"" << description << "\"";
    }
    // From the row in focus down to the one that explains itself like this,
    // in the section or the page that is open. A page (a tab's, a drive's)
    // has no place among the sections: the walk from the first section
    // would leave it.
    void down_to_setting(app::Concept &design, std::string_view description)
    {
        for (int row = 0; row < 80; ++row)
        {
            send(design, idle(), kUnfold);
            if (shows(design, description))
                return;
            send(design, nav(Direction::down), 0.0f);
            if (!played(audio::Cue::focus))
                break;
        }
        FAIL() << "no row from here down says \"" << description << "\"";
    }
    // The name of the row in focus: what is written over the description
    // it has unfolded. Rows of a kind (every tab's, every label's) explain
    // themselves alike, and are told apart by it.
    std::string row_in_focus(const app::Concept &design, std::string_view description)
    {
        const std::vector<Placed> all = placed(design);
        const Placed *under = nullptr;
        for (const Placed &one : all)
        {
            if (one.text.starts_with(description))
                under = &one;
        }
        const Placed *name = nullptr;
        for (const Placed &one : all)
        {
            if (under != nullptr && std::fabs(one.x - under->x) < 1.0f && one.y < under->y &&
                (name == nullptr || one.y > name->y))
                name = &one;
        }
        return name != nullptr ? name->text : std::string();
    }
    // The row of this name among those that explain themselves like this.
    void to_row(app::Concept &design, std::string_view description, const std::string &name)
    {
        to_setting(design, description);
        for (int row = 0; row < 80; ++row)
        {
            if (row_in_focus(design, description) == name)
                return;
            send(design, nav(Direction::down), 0.0f);
            if (!played(audio::Cue::focus))
                break;
            send(design, idle(), kUnfold);
        }
        FAIL() << "no row \"" << name << "\" says \"" << description << "\"";
    }
    // That row, then Cross on it: an action done, a switch flipped.
    void press_setting(app::Concept &design, std::string_view description)
    {
        to_setting(design, description);
        send(design, press(Action::confirm));
    }
    // That row, a choice, moved on to its next one with Right.
    void next_setting(app::Concept &design, std::string_view description)
    {
        to_setting(design, description);
        send(design, nav(Direction::right));
    }
    // Lets the design run until the screen says something that starts like
    // this: an answer another thread brings takes real time to come.
    bool wait_for(app::Concept &design, std::string_view start)
    {
        for (int tries = 0; tries < 800; ++tries)
        {
            if (shows(design, start))
                return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            send(design, idle(), 0.05f);
        }
        return false;
    }

    // The number a tab wears after its name, on the tab bar (on_bar) or on
    // the row of tabs under it (on_row): how many titles it holds. 0 when it
    // wears none, -1 when no tab of that name is there. The bar writes a
    // name and then its number, a little to the right on the same line.
    int on_bar(const app::Concept &design, std::string_view tab)
    {
        return number_after(design, tab, kBarLine);
    }
    int on_row(const app::Concept &design, std::string_view tab)
    {
        return number_after(design, tab, kRowLine);
    }
    int number_after(const app::Concept &design, std::string_view name, float line)
    {
        const std::vector<Placed> all = placed(design);
        for (std::size_t i = 0; i < all.size(); ++i)
        {
            if (all[i].text != name || std::fabs(all[i].y - line) > 12.0f)
                continue;
            if (i + 1 == all.size() || all[i + 1].x <= all[i].x ||
                std::fabs(all[i + 1].y - all[i].y) > 8.0f)
                return 0;
            const std::string &number = all[i + 1].text;
            const bool digits =
                !number.empty() && std::all_of(number.begin(), number.end(), [](char letter)
                                               { return letter >= '0' && letter <= '9'; });
            return digits ? std::atoi(number.c_str()) : 0;
        }
        return -1;
    }
    static constexpr float kBarLine = 237.0f; // where the tab bar writes its names
    static constexpr float kRowLine = 288.0f; // and the row under it

    std::string dir_;
};

} // namespace hui::testing
