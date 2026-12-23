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
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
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

    // In the menu that is open, the entry of this name: down from `first`,
    // the entry the menu opens on, past the entries between, then Cross. A
    // menu is drawn last, its entries in order; a shortcut named beside an
    // entry is no entry.
    void pick(app::Concept &design, const std::string &first, const std::string &entry)
    {
        const std::vector<std::string> all = said(design);
        std::size_t at = all.size();
        while (at > 0 && all[at - 1] != first)
            --at;
        ASSERT_GT(at, 0u) << "no menu that opens on \"" << first << "\"";
        int downs = 0;
        for (--at; at < all.size() && all[at] != entry; ++at)
            downs += all[at] == "Square" || all[at] == "SteamGridDB" ? 0 : 1;
        ASSERT_LT(at, all.size()) << "no \"" << entry << "\" in the menu";
        for (int i = 0; i < downs; ++i)
            send(design, nav(Direction::down), 0.0f);
        send(design, press(Action::confirm));
    }
    // Options on the title in focus, then that entry of its menu.
    void choose(app::Concept &design, const std::string &entry)
    {
        send(design, press(Action::menu));
        pick(design, "Launch", entry);
    }

    // Types on the on-screen keyboard as a player does: to the key from the
    // keyboard's first, Cross, and back. Small letters, digits and ' , . ?
    // have keys there; a space is Triangle. A text that starts gets its
    // capital from the keyboard.
    void type(app::Concept &design, std::string_view text)
    {
        static constexpr std::string_view kRows[] = {"1234567890", "qwertyuiop", "asdfghjkl'",
                                                     "zxcvbnm,.?"};
        for (const char letter : text)
        {
            if (letter == ' ')
            {
                send(design, press(Action::north), 0.0f);
                continue;
            }
            int row = 0;
            std::size_t column = std::string_view::npos;
            for (; row < 4; ++row)
            {
                column = kRows[row].find(letter);
                if (column != std::string_view::npos)
                    break;
            }
            ASSERT_LT(row, 4) << "no key types '" << letter << "'";
            for (int i = 0; i < row; ++i)
                send(design, nav(Direction::down), 0.0f);
            for (std::size_t i = 0; i < column; ++i)
                send(design, nav(Direction::right), 0.0f);
            send(design, press(Action::confirm), 0.0f);
            for (std::size_t i = 0; i < column; ++i)
                send(design, nav(Direction::left), 0.0f);
            for (int i = 0; i < row; ++i)
                send(design, nav(Direction::up), 0.0f);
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

    // Settings (R3), on the row that explains itself like this: a row shows
    // its description while it has the focus, so the rows are walked,
    // section after section, until it is there.
    void to_setting(app::Concept &design, std::string_view description)
    {
        if (!says(design, "Settings"))
            send(design, press(Action::r3));
        send(design, nav(Direction::right), 0.2f);
        for (int section = 0; section < 14; ++section)
        {
            for (int row = 0; row < 70; ++row)
            {
                if (shows(design, description))
                    return;
                send(design, nav(Direction::down), 0.2f);
            }
            send(design, press(Action::page_next), 0.2f);
            send(design, nav(Direction::right), 0.2f);
        }
        FAIL() << "no row in Settings says \"" << description << "\"";
    }

    std::string dir_;
};

} // namespace hui::testing
