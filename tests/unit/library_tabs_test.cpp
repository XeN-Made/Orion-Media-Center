// ORION Media Center - Tests: the number of titles each tab says it holds.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library_scenes.hpp"

#include "core/i18n.hpp"
#include "core/save_file.hpp"
#include "library/favourites.hpp"
#include "library/library.hpp"
#include "orion/prefs.hpp"

#include <gtest/gtest.h>

#include <memory>
#include <string>

namespace
{

using hui::Action;
using hui::orion::LibraryPrefs;

// The library of LibraryScenes: seven console titles (four games, two
// homebrew, a media app) and a game for each of five systems.
class LibraryTabs : public hui::testing::LibraryScenes
{
  protected:
    // One more game for an emulator, and its system's tab when it is the
    // system's first.
    void another(const char *name, const char *system, const char *tag, const char *id)
    {
        hui::library::Title rom;
        rom.id = id;
        rom.name = name;
        rom.system = system;
        rom.rom = dir_ + "/" + name + ".bin";
        rom.path = rom.rom;
        rom.source = hui::library::Source::image;
        ASSERT_TRUE(hui::save::write_atomic(rom.rom, "game").empty());
        library_.titles.push_back(rom);
        if (tag != nullptr)
        {
            hui::library::System shelf;
            shelf.name = system;
            shelf.short_name = tag;
            shelf.games = 1;
            library_.emulator.systems.push_back(shelf);
        }
    }
};

// With tabs of the player's own, or in a language with longer words, the row is
// soon a little too wide. It closes up then: by a few pixels it scrolled only to
// cut its first tab.
TEST_F(LibraryTabs, TheTabsCloseUpBeforeOneIsCut)
{
    int closer = 0;
    // The first tab stands whole, moved in by no more than each tab gives, or
    // the row is wider than all of them together could make up for.
    const auto check = [&](hui::app::Concept &design, const std::string &first, float top, float x,
                           float gives, int count)
    {
        said(design);
        float at = -1000.0f; // gone
        for (std::size_t i = 0; i < frame_.overlay.kept_text().size(); ++i)
        {
            const hui::gfx::Point &place = frame_.overlay.kept_text_at()[i];
            if (frame_.overlay.kept_text()[i] == first && place.y > top && place.y < top + 50.0f)
                at = place.x;
        }
        EXPECT_LE(at, x + 0.1f);
        EXPECT_TRUE(at > x - gives - 0.1f || at < x - 2.0f * gives * static_cast<float>(count))
            << at;
        closer += at < x - 0.5f && at > x - gives - 0.1f ? 1 : 0;
    };
    for (const char *code : {"en", "de", "es", "hu", "pt-BR", "sv", "ja", "zh-Hans"})
    {
        LibraryPrefs prefs;
        prefs.language = code;
        for (int own = 1; own <= 4; ++own)
        {
            SCOPED_TRACE(std::string(code) + " " + std::to_string(own));
            prefs.last_tab = "tab:" + prefs.add_tab("Couch " + std::to_string(own)).id;
            auto design = show(prefs);
            send(*design, idle(), 1.0f);
            check(*design, hui::i18n::tr("All"), 215.0f, 192.0f, 9.0f, 6 + own);
        }
    }
    EXPECT_GE(closer, 6) << "at least once in every language";
    hui::i18n::use(nullptr);

    // The systems under it, the last of them chosen.
    closer = 0;
    for (int systems = 6; systems <= 16; ++systems)
    {
        SCOPED_TRACE(systems);
        const std::string number = std::to_string(systems);
        another(("Game " + number).c_str(), ("System " + number).c_str(), ("SYS " + number).c_str(),
                ("rom-0000000001" + std::string(number.size() < 2 ? "0" : "") + number).c_str());
        auto design = show();
        to_emulators(*design);
        for (int i = 1; i < systems; ++i)
            send(*design, press(Action::jump_next), 0.0f);
        send(*design, idle(), 1.0f);
        check(*design, "GBA", 265.0f, 188.0f, 7.0f, systems);
    }
    EXPECT_GE(closer, 1);
}

TEST_F(LibraryTabs, EachTabSaysHowManyTitlesItHolds)
{
    auto design = show();
    send(*design, idle());
    EXPECT_EQ(on_bar(*design, "All"), 7);
    EXPECT_EQ(on_bar(*design, "Games"), 4);
    EXPECT_EQ(on_bar(*design, "Homebrew"), 2);
    EXPECT_EQ(on_bar(*design, "Media"), 1);
    EXPECT_EQ(on_bar(*design, "Favourites"), 0);
    EXPECT_EQ(on_bar(*design, "Emulators"), 5);
    EXPECT_EQ(on_bar(*design, "Hidden"), -1);
    // On Emulators the row under the bar counts each system's games, and
    // the bar still says the same.
    to_emulators(*design);
    for (const char *system : {"GBA", "SNES", "PS1", "PSP", "GENESIS"})
        EXPECT_EQ(on_row(*design, system), 1) << system;
    next_system(*design);
    for (const char *system : {"GBA", "SNES", "PS1", "PSP", "GENESIS"})
        EXPECT_EQ(on_row(*design, system), 1) << system;
    EXPECT_EQ(on_bar(*design, "All"), 7);
    EXPECT_EQ(on_bar(*design, "Games"), 4);
    EXPECT_EQ(on_bar(*design, "Emulators"), 5);
}

TEST_F(LibraryTabs, StarredHiddenAndSwitchedOffAreCountedWhereTheyShow)
{
    ASSERT_TRUE(hui::library::save_favourites(
        dir_, {game("Lantern Row").id, game("Ember Run").id, game("Tidal Echo").id}));
    LibraryPrefs prefs;
    prefs.set_title_hidden(game("Tidal Echo").id, true);   // a starred game
    prefs.set_title_hidden(game("Dusk Harbour").id, true); // PSP's only game
    prefs.set_system_enabled("Sony - PlayStation", false); // PS1 is switched off
    prefs.set_tab_hidden("hidden", false);                 // the Hidden tab is asked onto the bar
    prefs.set_tab_hidden("media", true);                   // and Media off it
    auto design = show(prefs);
    send(*design, idle());
    EXPECT_EQ(on_bar(*design, "All"), 6);
    EXPECT_EQ(on_bar(*design, "Games"), 3);
    EXPECT_EQ(on_bar(*design, "Homebrew"), 2);
    EXPECT_EQ(on_bar(*design, "Media"), -1);
    EXPECT_EQ(on_bar(*design, "Favourites"), 2); // a hidden title is on Hidden only
    EXPECT_EQ(on_bar(*design, "Emulators"), 3);  // five, less the hidden one and PS1's
    EXPECT_EQ(on_bar(*design, "Hidden"), 2);
    for (int i = 0; i < 4; ++i) // All, Games, Homebrew, Favourites, Emulators
        send(*design, press(Action::page_next));
    EXPECT_EQ(on_row(*design, "GBA"), 1);
    EXPECT_EQ(on_row(*design, "PS1"), -1); // its tab went with the system
    EXPECT_EQ(on_row(*design, "PSP"), 0);  // its game is hidden
    EXPECT_EQ(on_row(*design, "GENESIS"), 1);
}

TEST_F(LibraryTabs, AMovedOrCopiedTitleIsCountedWhereItWent)
{
    LibraryPrefs prefs;
    const std::string mine = prefs.add_tab("Mine").id;
    ASSERT_TRUE(prefs.place(game("Starfall Arcade").id, "homebrew")); // a game, to another shelf
    ASSERT_TRUE(prefs.place(game("Lantern Row").id, mine));           // a game, to the player's tab
    ASSERT_TRUE(prefs.place(game("Amber Vault").id, mine));           // and one for an emulator
    ASSERT_TRUE(prefs.copy_to(game("Glyph Garden").id, mine));        // one shown there as well
    auto design = show(prefs);
    send(*design, idle());
    EXPECT_EQ(on_bar(*design, "All"), 7);       // every console title, wherever it was put
    EXPECT_EQ(on_bar(*design, "Games"), 2);     // four, less the two that left
    EXPECT_EQ(on_bar(*design, "Homebrew"), 3);  // its two and the one moved in
    EXPECT_EQ(on_bar(*design, "Emulators"), 5); // an emulator's game stays with its system
    EXPECT_EQ(on_bar(*design, "Mine"), 3);
}

TEST_F(LibraryTabs, AMovedTitleStaysOnItsShelfWhenAskedTo)
{
    LibraryPrefs prefs;
    prefs.moved_leave_shelf = false;
    const std::string mine = prefs.add_tab("Mine").id;
    ASSERT_TRUE(prefs.place(game("Lantern Row").id, mine));
    auto design = show(prefs);
    send(*design, idle());
    EXPECT_EQ(on_bar(*design, "Games"), 4);
    EXPECT_EQ(on_bar(*design, "Mine"), 1);
}

TEST_F(LibraryTabs, ATabCountsTheTabsInsideItAndEachTitleOnce)
{
    LibraryPrefs prefs;
    const std::string mine = prefs.add_tab("Mine").id;
    const std::string inner = prefs.add_tab("Inner").id;
    ASSERT_TRUE(prefs.set_tab_parent("tab:" + inner, "tab:" + mine));
    ASSERT_TRUE(prefs.place(game("Starfall Arcade").id, mine));
    ASSERT_TRUE(prefs.place(game("Amber Vault").id, inner));
    ASSERT_TRUE(prefs.copy_to(game("Glyph Garden").id, mine));
    ASSERT_TRUE(prefs.copy_to(game("Glyph Garden").id, inner)); // on both: counted once
    auto design = show(prefs);
    send(*design, idle());
    EXPECT_EQ(on_bar(*design, "Mine"), 3);
    EXPECT_EQ(on_bar(*design, "Inner"), -1); // in Mine's row, not on the bar
    to_emulators(*design);
    send(*design, press(Action::page_next)); // Mine
    EXPECT_EQ(on_row(*design, "All"), 3);
    EXPECT_EQ(on_row(*design, "Inner"), 2);
    EXPECT_EQ(on_bar(*design, "Mine"), 3);
    next_system(*design); // R2: Inner
    EXPECT_EQ(on_row(*design, "All"), 3);
    EXPECT_EQ(on_row(*design, "Inner"), 2);
    EXPECT_EQ(on_bar(*design, "Mine"), 3);
}

// A tab of the player's own says how titles come to it while it has none, and
// by the button that does it: it said Cross, which starts the title.
TEST_F(LibraryTabs, AnEmptyTabSaysHowTitlesComeToIt)
{
    hui::orion::LibraryPrefs prefs;
    const std::string mine = "tab:" + prefs.add_tab("Couch").id;
    prefs.last_tab = mine;
    auto design = show(prefs);
    EXPECT_TRUE(says(*design, "Press Options on any title and choose where to move it."))
        << screen(*design);
    // The buttons along the bottom are those that do something there.
    const auto named = [&](const char *word)
    {
        for (std::size_t i = 0; i < frame_.overlay.kept_text().size(); ++i)
        {
            if (frame_.overlay.kept_text()[i] == word &&
                frame_.overlay.kept_text_at()[i].y > 980.0f)
                return true;
        }
        return false;
    };
    const auto bar = [&]()
    {
        said(*design);
        std::string words;
        for (const char *word :
             {"System", "Shelf", "Launch", "Turn", "Favourite", "Search", "More", "Settings"})
            words += named(word) ? std::string(words.empty() ? "" : " ") + word : "";
        return words;
    };
    EXPECT_EQ(bar(), "Shelf Search Settings");
    for (int i = 0; i < 6; ++i)
        send(*design, press(Action::page_prev)); // to All
    EXPECT_EQ(bar(), "Shelf Launch Favourite Search More Settings");
    const std::string moved = in_focus(*design);
    choose(*design, "Move to tab…");
    pick(*design, "Couch");
    EXPECT_NE(saved().placement(moved), nullptr);
    to_emulators(*design);
    EXPECT_EQ(bar(), "System Shelf Launch Favourite Search More Settings");
    send(*design, press(Action::page_next));
    EXPECT_EQ(bar(), "Shelf Launch Favourite Search More Settings") << "it has a title now";
}

TEST_F(LibraryTabs, SystemsOnTheBarCountTheirGames)
{
    // Game Boy games share Game Boy Color's shelf.
    another("Cobalt Reef", "Nintendo - Game Boy Color", "GBC", "rom-0000000000a1");
    another("Chalk Harbour", "Nintendo - Game Boy", nullptr, "rom-0000000000a2");
    LibraryPrefs prefs;
    prefs.group_systems = false;
    for (const char *tab : {"homebrew", "media", "favourites"}) // room on the bar
        prefs.set_tab_hidden(tab, true);
    auto design = show(prefs);
    send(*design, idle());
    EXPECT_EQ(on_bar(*design, "All"), 7);
    EXPECT_EQ(on_bar(*design, "Emulators"), -1);
    for (const char *system : {"GBA", "SNES", "PS1", "PSP", "GENESIS"})
        EXPECT_EQ(on_bar(*design, system), 1) << system;
    EXPECT_EQ(on_bar(*design, "GBC"), 2);
    send(*design, press(Action::page_next));
    send(*design, press(Action::page_next));
    EXPECT_EQ(on_bar(*design, "GBC"), 2);
    EXPECT_EQ(on_bar(*design, "Games"), 4);
}

TEST_F(LibraryTabs, TheNumbersFollowWhatThePlayerDoes)
{
    auto design = show();
    send(*design, idle());
    // Square stars the title in focus, the first on All: a homebrew app.
    send(*design, press(Action::west));
    EXPECT_EQ(on_bar(*design, "Favourites"), 1);
    EXPECT_EQ(on_bar(*design, "Homebrew"), 2);
    // Hidden, it leaves every tab it was on.
    choose(*design, "Hide this title");
    EXPECT_EQ(on_bar(*design, "All"), 6);
    EXPECT_EQ(on_bar(*design, "Homebrew"), 1);
    EXPECT_EQ(on_bar(*design, "Favourites"), 0);
    EXPECT_EQ(on_bar(*design, "Games"), 4);
}

} // namespace
