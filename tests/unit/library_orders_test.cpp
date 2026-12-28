// ORION Media Center - Tests: the orders a shelf can be put in, read off the list's rows.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library_scenes.hpp"

#include "core/save_file.hpp"
#include "library/favourites.hpp"
#include "library/library.hpp"
#include "orion/prefs.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <ctime>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace
{

using hui::Action;

using Names = std::vector<std::string>;

class LibraryOrders : public hui::testing::LibraryScenes
{
  protected:
    void TearDown() override
    {
        design_.reset();
        LibraryScenes::TearDown();
    }

    // The list, in an order of Settings' "Sort by".
    static hui::orion::LibraryPrefs by(const char *sort)
    {
        hui::orion::LibraryPrefs prefs = in_view("list");
        prefs.sort = sort;
        return prefs;
    }
    // Favourites holding just these titles, which is a shelf for games of
    // every kind: what the list shows of `texts` under the tab bar, from the
    // top. Five rows and the headings between them fit the screen.
    Names starred(const Names &names, const hui::orion::LibraryPrefs &prefs, Names texts = {})
    {
        std::vector<std::string> ids;
        for (const std::string &name : names)
            ids.push_back(game(name.c_str()).id);
        EXPECT_TRUE(hui::library::save_favourites(dir_, ids));
        design_ = show(prefs);
        for (int i = 0; i < 4; ++i) // All, Games, Homebrew, Media, Favourites
            send(*design_, press(Action::page_next));
        if (texts.empty())
            texts = names;
        std::vector<Placed> rows;
        for (const Placed &text : placed(*design_))
        {
            if (text.y > kUnderTheTabs &&
                std::find(texts.begin(), texts.end(), text.text) != texts.end())
                rows.push_back(text);
        }
        std::stable_sort(rows.begin(), rows.end(),
                         [](const Placed &a, const Placed &b) { return a.y < b.y; });
        Names order;
        for (const Placed &row : rows)
            order.push_back(row.text);
        return order;
    }

    static constexpr float kUnderTheTabs = 250.0f;
    std::unique_ptr<hui::app::Concept> design_;
};

const Names kFive = {"Cinder Atlas", "Amber Vault", "Ember Run", "Brass Meridian", "Dusk Harbour"};

// By name, forwards and backwards.
TEST_F(LibraryOrders, ByNameEitherWay)
{
    EXPECT_EQ(starred(kFive, by("name")), (Names{"Amber Vault", "Brass Meridian", "Cinder Atlas",
                                                 "Dusk Harbour", "Ember Run"}));
    EXPECT_EQ(
        starred(kFive, by("name_reversed")),
        (Names{"Ember Run", "Dusk Harbour", "Cinder Atlas", "Brass Meridian", "Amber Vault"}));
    // An order ORION does not know is the order by name.
    EXPECT_EQ(
        starred(kFive, by("by-colour")),
        (Names{"Amber Vault", "Brass Meridian", "Cinder Atlas", "Dusk Harbour", "Ember Run"}));
}

// The setup's Your games has the console's titles in the order the library
// lists them in: a name in small letters came after all the others there.
TEST_F(LibraryOrders, TheSetupsGamesAreInTheLibrarysOrder)
{
    const Names names = {"Çiel Ouvert", "dusk Garden", "Élan Row", "Zephyr Cinema"};
    game("Pocket Cinema").name = names[3];
    game("Lantern Row").name = names[2];
    game("Glyph Garden").name = names[1];
    game("Ciel Ouvert").name = names[0];
    library_.offer_setup = true;
    design_ = show({});
    for (int i = 0; i < 5; ++i) // Welcome, Look, Emulators, Labels, Tabs
        send(*design_, press(Action::page_next));
    const std::string listed = screen(*design_);
    std::size_t at = listed.find("YOUR GAMES");
    for (const std::string &name : names)
    {
        ASSERT_NE(at, std::string::npos) << name << " is not there or not in its place\n" << listed;
        at = listed.find(name, at);
    }
    EXPECT_NE(at, std::string::npos) << listed;
}

// A capital or an accent changes nothing about where a name stands: by its
// bytes "Élan" came after every other.
TEST_F(LibraryOrders, AnAccentedLetterStandsWithItsPlainOne)
{
    game("Cinder Atlas").name = "Çinder Atlas";
    game("Brass Meridian").name = "brass meridian";
    game("Ember Run").name = "Élan Run";
    const Names five = {"Çinder Atlas", "Amber Vault", "Élan Run", "brass meridian",
                        "Dusk Harbour"};
    EXPECT_EQ(starred(five, by("name")),
              (Names{"Amber Vault", "brass meridian", "Çinder Atlas", "Dusk Harbour", "Élan Run"}));
}

// The newest first; a title whose date is not known comes after those that
// have one.
TEST_F(LibraryOrders, TheNewestFirst)
{
    game("Amber Vault").added = 10;
    game("Brass Meridian").added = 50;
    game("Cinder Atlas").added = 30;
    game("Ember Run").added = 40;
    EXPECT_EQ(starred(kFive, by("recent")), (Names{"Brass Meridian", "Ember Run", "Cinder Atlas",
                                                   "Amber Vault", "Dusk Harbour"}));
}

// By when a title was last played, and by how long in all: what was never
// played follows, by name.
TEST_F(LibraryOrders, ByWhenAndHowLongATitleWasPlayed)
{
    const std::time_t now = std::time(nullptr);
    const std::string amber = game("Amber Vault").id;
    const std::string cinder = game("Cinder Atlas").id;
    // Amber Vault for two hours in two sittings, Cinder Atlas for ten
    // minutes since.
    const std::string log =
        std::to_string(now - 9000) + " " + std::to_string(now - 5400) + " " + amber + "\n" +
        std::to_string(now - 5000) + " " + std::to_string(now - 1400) + " " + amber + "\n" +
        std::to_string(now - 700) + " " + std::to_string(now - 100) + " " + cinder + "\n";
    ASSERT_TRUE(hui::save::write_atomic(dir_ + "/play-log.txt", log).empty());
    EXPECT_EQ(starred(kFive, by("played")), (Names{"Cinder Atlas", "Amber Vault", "Brass Meridian",
                                                   "Dusk Harbour", "Ember Run"}));
    EXPECT_EQ(
        starred(kFive, by("most_played")),
        (Names{"Amber Vault", "Cinder Atlas", "Brass Meridian", "Dusk Harbour", "Ember Run"}));
}

// By size, either way: a game whose size is not known is last in both.
TEST_F(LibraryOrders, BySizeWithTheUnknownLast)
{
    const auto weighs = [&](const char *name, std::size_t bytes)
    { ASSERT_TRUE(hui::save::write_atomic(game(name).rom, std::string(bytes, 'x')).empty()); };
    weighs("Amber Vault", 500);
    weighs("Brass Meridian", 300);
    weighs("Cinder Atlas", 900);
    weighs("Dusk Harbour", 0);
    weighs("Ember Run", 100);
    EXPECT_EQ(starred(kFive, by("largest")), (Names{"Cinder Atlas", "Amber Vault", "Brass Meridian",
                                                    "Ember Run", "Dusk Harbour"}));
    EXPECT_EQ(starred(kFive, by("smallest")), (Names{"Ember Run", "Brass Meridian", "Amber Vault",
                                                     "Cinder Atlas", "Dusk Harbour"}));
}

// By platform: the console's own games, the older console's, then the games
// for emulators; by name within each.
TEST_F(LibraryOrders, ByPlatform)
{
    const Names four = {"Amber Vault", "Lantern Row", "Starfall Arcade", "Ciel Ouvert"};
    EXPECT_EQ(starred(four, by("platform")),
              (Names{"Ciel Ouvert", "Starfall Arcade", "Lantern Row", "Amber Vault"}));
}

// By tag: games of every kind together, then homebrew, then media, each
// under its name.
TEST_F(LibraryOrders, ByTagUnderHeadings)
{
    const Names four = {"Pocket Cinema", "Glyph Garden", "Starfall Arcade", "Amber Vault"};
    EXPECT_EQ(starred(four, by("tag"),
                      {"Games", "Homebrew", "Media", "Pocket Cinema", "Glyph Garden",
                       "Starfall Arcade", "Amber Vault"}),
              (Names{"Games", "Amber Vault", "Starfall Arcade", "Homebrew", "Glyph Garden", "Media",
                     "Pocket Cinema"}));
    // No headings in any other order.
    EXPECT_EQ(starred(four, by("name"),
                      {"Games", "Homebrew", "Media", "Pocket Cinema", "Glyph Garden",
                       "Starfall Arcade", "Amber Vault"}),
              (Names{"Amber Vault", "Glyph Garden", "Pocket Cinema", "Starfall Arcade"}));
}

// The player's own order of a tab: the titles it names as it names them,
// then the others by name.
TEST_F(LibraryOrders, ThePlayersOwnOrder)
{
    hui::orion::LibraryPrefs prefs = by("custom");
    prefs.set_title_order("favourites",
                          {game("Ember Run").id, game("Amber Vault").id, game("Cinder Atlas").id});
    EXPECT_EQ(starred(kFive, prefs), (Names{"Ember Run", "Amber Vault", "Cinder Atlas",
                                            "Brass Meridian", "Dusk Harbour"}));
    // With no order kept for the tab, by name.
    EXPECT_EQ(starred(kFive, by("custom")), (Names{"Amber Vault", "Brass Meridian", "Cinder Atlas",
                                                   "Dusk Harbour", "Ember Run"}));
}

// A tab's own order goes before the library's.
TEST_F(LibraryOrders, ATabsOwnOrderGoesBeforeTheLibrarys)
{
    hui::orion::LibraryPrefs prefs = by("name");
    prefs.set_tab_sort("favourites", "name_reversed");
    EXPECT_EQ(starred(kFive, prefs), (Names{"Ember Run", "Dusk Harbour", "Cinder Atlas",
                                            "Brass Meridian", "Amber Vault"}));
}

} // namespace
