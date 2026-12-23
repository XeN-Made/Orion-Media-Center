// ORION Media Center - Tests: which titles each tab holds.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/tab_titles.hpp"

#include "library/emulators.hpp"
#include "library/library.hpp"
#include "orion/prefs.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <random>
#include <string>
#include <unordered_set>
#include <vector>

namespace
{

using hui::library::Title;
using hui::orion::LibraryPrefs;
using hui::orion::TabFacts;
using hui::orion::TabRow;
using hui::orion::titles_on_tabs;

using Keys = std::vector<std::string>;
using Places = std::vector<int>;

constexpr const char *kGameBoy = "Nintendo - Game Boy";
constexpr const char *kGameBoyColor = "Nintendo - Game Boy Color";
constexpr const char *kAdvance = "Nintendo - Game Boy Advance";

// A game from a disc or the store: its ID says so.
Title game(const char *id)
{
    Title title;
    title.id = id;
    title.name = id;
    return title;
}

Title homebrew(const char *id)
{
    Title title = game(id);
    title.homebrew = true;
    return title;
}

Title media(const char *id)
{
    Title title = game(id);
    title.category = hui::library::Category::media;
    return title;
}

// A game for an emulator.
Title rom(const char *id, const char *system)
{
    Title title = game(id);
    title.system = system;
    title.rom = std::string("/data/roms/") + id + ".bin";
    return title;
}

TabRow row(const char *key, Keys inside = {})
{
    TabRow tab;
    tab.key = key;
    tab.inside = std::move(inside);
    return tab;
}

// The rule as ORION asked it before the walk (01.202.000): of one title and
// one tab at a time, the settings read through for each. Too slow for a
// library of thousands, and plain enough to hold the walk to.
bool one_by_one(const Title &title, const std::string &key, const TabFacts &facts)
{
    const LibraryPrefs &prefs = facts.prefs;
    const auto starred = [&facts](const std::string &id)
    {
        return std::find(facts.favourites.begin(), facts.favourites.end(), id) !=
               facts.favourites.end();
    };
    // A title removed since the scan is on no tab.
    if (facts.removed.count(title.id) != 0)
        return false;
    // A hidden title is on the Hidden tab and nowhere else.
    if (prefs.title_hidden(title.id))
        return key == "hidden";
    if (key == "hidden")
        return false;
    if (title.is_rom())
    {
        const std::string &shelf = hui::library::shelf_of(title.system);
        if (!prefs.system_enabled(shelf))
            return false;
        if (key == "emulators")
            return true;
        if (key == "favourites")
            return starred(title.id);
        if (key.rfind("sys:", 0) == 0)
            return key.compare(4, std::string::npos, shelf) == 0;
        if (key.rfind("tab:", 0) == 0)
        {
            const hui::orion::CustomTab *placed = prefs.placement(title.id);
            return (placed != nullptr && key.compare(4, std::string::npos, placed->id) == 0) ||
                   prefs.copied_to(title.id, key.substr(4));
        }
        return false;
    }
    if (key.rfind("sys:", 0) == 0)
        return false;
    if (key == "all")
        return true;
    if (key == "favourites")
        return starred(title.id);
    const hui::orion::CustomTab *placed = prefs.placement(title.id);
    if (key.rfind("tab:", 0) == 0)
        return (placed != nullptr && key.compare(4, std::string::npos, placed->id) == 0) ||
               prefs.copied_to(title.id, key.substr(4));
    // A built-in shelf; a moved title may have left it, or been moved to
    // another.
    if (const std::string shelf = prefs.placed_shelf(title.id); !shelf.empty())
        return key == shelf;
    if (placed != nullptr && prefs.moved_leave_shelf)
        return false;
    const hui::library::Shelf shelf = hui::library::shelf_of(title);
    return (key == "games" && shelf == hui::library::Shelf::games) ||
           (key == "homebrew" && shelf == hui::library::Shelf::homebrew) ||
           (key == "media" && shelf == hui::library::Shelf::media);
}

class OrionTabTitles : public ::testing::Test
{
  protected:
    TabFacts facts() const
    {
        return {prefs_, removed_, favourites_};
    }
    // The tabs that hold a title, of every tab this library could show: the
    // built-in ones, three systems' and the player's own. It is asked about
    // by itself and among other titles, where what the walk learnt of the
    // ones before it must not be taken for its own: IDs that end as the
    // tests' own do, and games of its system and of others.
    Keys tabs_of(const Title &title) const
    {
        Keys keys = {"all", "games", "homebrew", "media", "favourites", "emulators", "hidden"};
        for (const char *system : {kGameBoy, kGameBoyColor, kAdvance})
            keys.push_back(std::string("sys:") + system);
        for (const hui::orion::CustomTab &tab : prefs_.tabs)
            keys.push_back("tab:" + tab.id);
        std::vector<TabRow> rows;
        for (const std::string &key : keys)
            rows.push_back(row(key.c_str()));
        const std::vector<Places> alone = titles_on_tabs({title}, rows, facts());
        const std::vector<Title> crowd = {
            rom("rom-90000000000a", kAdvance),      game("CUSA90001"),
            rom("rom-90000000000b", kGameBoy),      title,
            rom("rom-90000000000c", kGameBoyColor), media("CUSA90003")};
        const std::vector<Places> among = titles_on_tabs(crowd, rows, facts());
        Keys held;
        for (std::size_t i = 0; i < keys.size(); ++i)
        {
            const bool in_crowd = std::find(among[i].begin(), among[i].end(), 3) != among[i].end();
            EXPECT_EQ(in_crowd, !alone[i].empty()) << keys[i] << ", among other titles";
            if (!alone[i].empty())
                held.push_back(keys[i]);
        }
        return held;
    }

    LibraryPrefs prefs_;
    std::unordered_set<std::string> removed_;
    std::vector<std::string> favourites_;
};

TEST_F(OrionTabTitles, AConsoleTitleIsOnAllAndOnItsShelf)
{
    EXPECT_EQ(tabs_of(game("PPSA00001")), (Keys{"all", "games"}));
    EXPECT_EQ(tabs_of(homebrew("PPSA00002")), (Keys{"all", "homebrew"}));
    EXPECT_EQ(tabs_of(media("PPSA00003")), (Keys{"all", "media"}));
}

// Never on All or the console's shelves: a few hundred of them would bury
// everything else.
TEST_F(OrionTabTitles, AGameForAnEmulatorIsOnEmulatorsAndItsSystemsTab)
{
    EXPECT_EQ(tabs_of(rom("rom-00000000000a", kAdvance)),
              (Keys{"emulators", std::string("sys:") + kAdvance}));
}

TEST_F(OrionTabTitles, GameBoyGamesAreOnGameBoyColorsTab)
{
    const Keys colour = {"emulators", std::string("sys:") + kGameBoyColor};
    EXPECT_EQ(tabs_of(rom("rom-00000000000a", kGameBoy)), colour);
    EXPECT_EQ(tabs_of(rom("rom-00000000000b", kGameBoyColor)), colour);
    // And they go with it: it is Game Boy Color's switch that lists them.
    prefs_.set_system_enabled(kGameBoy, false);
    EXPECT_EQ(tabs_of(rom("rom-00000000000a", kGameBoy)), colour);
    prefs_.set_system_enabled(kGameBoyColor, false);
    EXPECT_EQ(tabs_of(rom("rom-00000000000a", kGameBoy)), Keys{});
}

TEST_F(OrionTabTitles, ASystemSwitchedOffTakesItsGamesOffEveryTab)
{
    const Title one = rom("rom-00000000000a", kAdvance);
    const std::string mine = prefs_.add_tab("Mine").id;
    const std::string other = prefs_.add_tab("Other").id;
    ASSERT_TRUE(prefs_.place(one.id, mine));
    ASSERT_TRUE(prefs_.copy_to(one.id, other));
    favourites_.push_back(one.id);
    EXPECT_EQ(tabs_of(one), (Keys{"favourites", "emulators", std::string("sys:") + kAdvance,
                                  "tab:" + mine, "tab:" + other}));
    prefs_.set_system_enabled(kAdvance, false);
    EXPECT_EQ(tabs_of(one), Keys{});
    // Another system's games stay.
    EXPECT_EQ(tabs_of(rom("rom-00000000000b", kGameBoyColor)),
              (Keys{"emulators", std::string("sys:") + kGameBoyColor}));
}

TEST_F(OrionTabTitles, AStarredTitleIsOnFavouritesAsWell)
{
    favourites_ = {"PPSA00001", "rom-00000000000a"};
    EXPECT_EQ(tabs_of(game("PPSA00001")), (Keys{"all", "games", "favourites"}));
    EXPECT_EQ(tabs_of(rom("rom-00000000000a", kAdvance)),
              (Keys{"favourites", "emulators", std::string("sys:") + kAdvance}));
    EXPECT_EQ(tabs_of(game("PPSA00002")), (Keys{"all", "games"}));
}

TEST_F(OrionTabTitles, AHiddenTitleIsOnHiddenAndNowhereElse)
{
    const std::string mine = prefs_.add_tab("Mine").id;
    ASSERT_TRUE(prefs_.place("PPSA00001", mine));
    favourites_ = {"PPSA00001", "rom-00000000000a"};
    prefs_.set_title_hidden("PPSA00001", true);
    prefs_.set_title_hidden("rom-00000000000a", true);
    EXPECT_EQ(tabs_of(game("PPSA00001")), Keys{"hidden"});
    EXPECT_EQ(tabs_of(rom("rom-00000000000a", kAdvance)), Keys{"hidden"});
    // Also when its system is switched off: Hidden is where it is brought back from.
    prefs_.set_system_enabled(kAdvance, false);
    EXPECT_EQ(tabs_of(rom("rom-00000000000a", kAdvance)), Keys{"hidden"});
    // Nothing else is on Hidden.
    EXPECT_EQ(tabs_of(game("PPSA00002")), (Keys{"all", "games"}));
}

TEST_F(OrionTabTitles, ATitleRemovedSinceTheScanIsOnNoTab)
{
    favourites_ = {"PPSA00001"};
    removed_ = {"PPSA00001", "rom-00000000000a", "PPSA00003"};
    prefs_.set_title_hidden("PPSA00003", true);
    EXPECT_EQ(tabs_of(game("PPSA00001")), Keys{});
    EXPECT_EQ(tabs_of(rom("rom-00000000000a", kAdvance)), Keys{});
    EXPECT_EQ(tabs_of(game("PPSA00003")), Keys{});
    EXPECT_EQ(tabs_of(game("PPSA00002")), (Keys{"all", "games"}));
}

TEST_F(OrionTabTitles, ATitleMovedToOneOfThePlayersTabsLeavesItsShelf)
{
    const std::string mine = prefs_.add_tab("Mine").id;
    const std::string other = prefs_.add_tab("Other").id;
    ASSERT_TRUE(prefs_.place("PPSA00001", mine));
    ASSERT_TRUE(prefs_.place("rom-00000000000a", other));
    EXPECT_EQ(tabs_of(game("PPSA00001")), (Keys{"all", "tab:" + mine}));
    // A game for an emulator keeps its system's tab.
    EXPECT_EQ(tabs_of(rom("rom-00000000000a", kAdvance)),
              (Keys{"emulators", std::string("sys:") + kAdvance, "tab:" + other}));
    // Unless Settings says moved titles stay on their shelf too.
    prefs_.moved_leave_shelf = false;
    EXPECT_EQ(tabs_of(game("PPSA00001")), (Keys{"all", "games", "tab:" + mine}));
}

TEST_F(OrionTabTitles, ATitleMovedToAnotherShelfIsOnThatOneOnly)
{
    ASSERT_TRUE(prefs_.place("PPSA00001", "homebrew"));
    ASSERT_TRUE(prefs_.place("PPSA00002", "media"));
    EXPECT_EQ(tabs_of(game("PPSA00001")), (Keys{"all", "homebrew"}));
    EXPECT_EQ(tabs_of(homebrew("PPSA00002")), (Keys{"all", "media"}));
    // Whatever Settings says of titles moved to a tab.
    prefs_.moved_leave_shelf = false;
    EXPECT_EQ(tabs_of(game("PPSA00001")), (Keys{"all", "homebrew"}));
}

// The shelves are the console's: a settings file that names one for a game
// for an emulator does not put it there.
TEST_F(OrionTabTitles, AGameForAnEmulatorIsOnNoShelfWhateverTheSettingsSay)
{
    ASSERT_TRUE(prefs_.place("rom-00000000000a", "homebrew"));
    ASSERT_TRUE(prefs_.place("rom-00000000000b", "games"));
    EXPECT_EQ(tabs_of(rom("rom-00000000000a", kAdvance)),
              (Keys{"emulators", std::string("sys:") + kAdvance}));
    EXPECT_EQ(tabs_of(rom("rom-00000000000b", kGameBoyColor)),
              (Keys{"emulators", std::string("sys:") + kGameBoyColor}));
}

TEST_F(OrionTabTitles, ATitleShownOnATabAsWellStaysWhereItWas)
{
    const std::string mine = prefs_.add_tab("Mine").id;
    const std::string other = prefs_.add_tab("Other").id;
    ASSERT_TRUE(prefs_.copy_to("PPSA00001", mine));
    ASSERT_TRUE(prefs_.copy_to("PPSA00001", other));
    ASSERT_TRUE(prefs_.copy_to("rom-00000000000a", other));
    EXPECT_EQ(tabs_of(game("PPSA00001")), (Keys{"all", "games", "tab:" + mine, "tab:" + other}));
    EXPECT_EQ(tabs_of(rom("rom-00000000000a", kAdvance)),
              (Keys{"emulators", std::string("sys:") + kAdvance, "tab:" + other}));
}

// A settings file written by hand, or by a build that kept less in order.
TEST_F(OrionTabTitles, APlacementOnATabThatIsGoneLeavesTheTitleOnItsShelf)
{
    const std::string mine = prefs_.add_tab("Mine").id;
    prefs_.placements.push_back({"PPSA00001", "gone"});
    prefs_.placements.push_back({"PPSA00001", mine}); // the first is the one read
    EXPECT_EQ(tabs_of(game("PPSA00001")), (Keys{"all", "games"}));
    prefs_.placements = {{"PPSA00001", mine}, {"PPSA00001", "homebrew"}};
    EXPECT_EQ(tabs_of(game("PPSA00001")), (Keys{"all", "tab:" + mine}));
}

TEST_F(OrionTabTitles, NoTitleIsOnATabNobodyKnows)
{
    favourites_ = {"PPSA00001", "rom-00000000000a"};
    std::vector<TabRow> rows;
    for (const char *key : {"", "nothing", "Games", "sys", "sys:", "tab", "tab:", "tab:t1"})
        rows.push_back(row(key));
    const std::vector<Places> on =
        titles_on_tabs({game("PPSA00001"), rom("rom-00000000000a", kAdvance)}, rows, facts());
    ASSERT_EQ(on.size(), rows.size());
    for (std::size_t i = 0; i < rows.size(); ++i)
        EXPECT_TRUE(on[i].empty()) << "\"" << rows[i].key << "\"";
}

// The library of the tests below: three console titles, then four games
// for emulators, of two systems' tabs.
std::vector<Title> shelf_of_seven()
{
    return {game("PPSA00001"),
            homebrew("PPSA00002"),
            media("PPSA00003"),
            rom("rom-00000000000a", kAdvance),
            rom("rom-00000000000b", kGameBoy),
            rom("rom-00000000000c", kGameBoyColor),
            rom("rom-00000000000d", kAdvance)};
}

TEST_F(OrionTabTitles, EveryTabsTitlesComeFromOneWalkInTheLibrarysOrder)
{
    const std::vector<Title> titles = shelf_of_seven();
    const std::string mine = prefs_.add_tab("Mine").id;
    ASSERT_TRUE(prefs_.place("rom-00000000000d", mine));
    ASSERT_TRUE(prefs_.place("PPSA00001", mine));
    ASSERT_TRUE(prefs_.copy_to("PPSA00003", mine));
    prefs_.set_title_hidden("PPSA00002", true);
    favourites_ = {"rom-00000000000c", "PPSA00001", "PPSA00002"};
    removed_ = {"rom-00000000000a"};
    const std::string colour = std::string("sys:") + kGameBoyColor;
    const std::string advance = std::string("sys:") + kAdvance;
    const std::string own = "tab:" + mine;
    const std::vector<TabRow> tabs = {row("all"),       row("games"),        row("homebrew"),
                                      row("media"),     row("favourites"),   row("emulators"),
                                      row("hidden"),    row(colour.c_str()), row(advance.c_str()),
                                      row(own.c_str()), row("nothing"),      row("all")};
    const std::vector<Places> on = titles_on_tabs(titles, tabs, facts());
    ASSERT_EQ(on.size(), tabs.size());
    EXPECT_EQ(on[0], (Places{0, 2}));    // All: the console's titles that are not hidden
    EXPECT_EQ(on[1], Places{});          // Games: its one game went to the player's tab
    EXPECT_EQ(on[2], Places{});          // Homebrew: its one app is hidden
    EXPECT_EQ(on[3], Places{2});         // Media
    EXPECT_EQ(on[4], (Places{0, 5}));    // Favourites, less the hidden one
    EXPECT_EQ(on[5], (Places{4, 5, 6})); // Emulators, less the removed one
    EXPECT_EQ(on[6], Places{1});         // Hidden
    EXPECT_EQ(on[7], (Places{4, 5}));    // Game Boy Color, with the Game Boy game
    EXPECT_EQ(on[8], Places{6});         // Game Boy Advance
    EXPECT_EQ(on[9], (Places{0, 2, 6})); // the player's tab: two moved, one shown there too
    EXPECT_EQ(on[10], Places{});         // no such tab
    EXPECT_EQ(on[11], on[0]);            // a tab asked about twice is answered twice
}

TEST_F(OrionTabTitles, ATabHoldsTheTitlesOfTheTabsInsideItEachOnce)
{
    const std::vector<Title> titles = shelf_of_seven();
    const std::string mine = prefs_.add_tab("Mine").id;
    const std::string inner = prefs_.add_tab("Inner").id;
    const std::string third = prefs_.add_tab("Third").id;
    ASSERT_TRUE(prefs_.place("PPSA00001", mine));
    ASSERT_TRUE(prefs_.copy_to("PPSA00001", inner)); // on the tab and on the one inside it
    ASSERT_TRUE(prefs_.place("rom-00000000000d", inner));
    ASSERT_TRUE(prefs_.place("PPSA00003", third));
    const std::string own = "tab:" + mine;
    const std::string inside = "tab:" + inner;
    const std::string apart = "tab:" + third;
    const std::vector<Places> on = titles_on_tabs(
        titles,
        {row(own.c_str(), {inside}), row(inside.c_str()), row(own.c_str()),
         row(apart.c_str(), {own, inside, apart}), row("media", {"emulators", "media"})},
        facts());
    ASSERT_EQ(on.size(), 5u);
    EXPECT_EQ(on[0], (Places{0, 6}));
    EXPECT_EQ(on[1], (Places{0, 6}));
    EXPECT_EQ(on[2], Places{0}); // asked about without the tab inside it
    EXPECT_EQ(on[3], (Places{0, 2, 6}));
    EXPECT_EQ(on[4], (Places{3, 4, 5, 6})); // Media's own title went to a tab
}

TEST_F(OrionTabTitles, NoTabsAskedAboutOrNoTitlesIsNoTrouble)
{
    EXPECT_TRUE(titles_on_tabs(shelf_of_seven(), {}, facts()).empty());
    const std::vector<Places> on = titles_on_tabs({}, {row("all"), row("emulators")}, facts());
    ASSERT_EQ(on.size(), 2u);
    EXPECT_TRUE(on[0].empty());
    EXPECT_TRUE(on[1].empty());
}

// The walk is the rule asked another way: over libraries and settings
// thrown together at random, also ones no player could make (a tab named
// twice, a title moved twice, a tab called like a shelf), it must list for
// each tab exactly the titles the rule, asked one by one as before, holds
// on it or on a tab inside it.
TEST(OrionTabTitlesWalk, ListsWhatTheRuleSaysOfEveryTitleAndTab)
{
    std::mt19937 dice(20261223u);
    const auto below = [&dice](std::size_t count)
    { return static_cast<std::size_t>(dice() % static_cast<unsigned>(count)); };
    const auto one_of = [&below](const Keys &from) { return from[below(from.size())]; };
    // Some end alike: the walk tells by an ID's end which titles the
    // settings say nothing of.
    const Keys ids = {"PPSA00001",
                      "PPSA00002",
                      "CUSA00003",
                      "PSUP00004",
                      "NPXS00005",
                      "rom-00000000000a",
                      "rom-00000000000b",
                      "rom-00000000000c",
                      "rom-00000000000d",
                      "rom-00000000000e",
                      "elf-00000000000f",
                      "",
                      "CUSA10001",
                      "rom-10000000000a",
                      "a",
                      "0a"};
    const Keys systems = {kGameBoy, kGameBoyColor, kAdvance, "Sega - Mega Drive - Genesis",
                          "A system no list has"};
    const Keys tab_ids = {"t1", "t2", "t3", "games", "", "gone"};
    Keys places = tab_ids; // what a placement may name
    for (const char *shelf : {"homebrew", "media", "all", "favourites"})
        places.emplace_back(shelf);
    Keys keys = {"all",    "games",   "homebrew", "media", "favourites", "emulators",
                 "hidden", "nothing", "",         "sys:",  "tab:",       "Games"};
    for (const std::string &system : systems)
        keys.push_back("sys:" + system);
    for (const std::string &id : tab_ids)
        keys.push_back("tab:" + id);

    int held_in_all = 0; // titles the rule held on some tab asked about
    int held_twice = 0;  // titles on a tab and on a tab inside it at once
    int lists_checked = 0;
    for (int round = 0; round < 6000; ++round)
    {
        std::vector<Title> titles(below(22));
        for (Title &title : titles)
        {
            title.id = one_of(ids);
            title.name = title.id;
            title.homebrew = below(4) == 0;
            if (below(5) == 0)
                title.category = hui::library::Category::media;
            if (below(2) == 0)
                title.system = one_of(systems);
        }
        LibraryPrefs prefs;
        for (std::size_t i = below(5); i > 0; --i)
            prefs.tabs.push_back({one_of(tab_ids), "A tab"});
        for (std::size_t i = below(7); i > 0; --i)
            prefs.placements.push_back({one_of(ids), one_of(places)});
        for (std::size_t i = below(7); i > 0; --i)
            prefs.copies.push_back({one_of(ids), one_of(tab_ids)});
        for (std::size_t i = below(3); i > 0; --i)
            prefs.hidden_titles.push_back(one_of(ids));
        for (std::size_t i = below(4); i > 0; --i)
        {
            hui::orion::SystemPref pref;
            pref.system = one_of(systems);
            pref.enabled = below(2) == 0;
            prefs.systems.push_back(pref);
        }
        prefs.moved_leave_shelf = below(2) == 0;
        std::vector<std::string> favourites;
        for (std::size_t i = below(4); i > 0; --i)
            favourites.push_back(one_of(ids));
        std::unordered_set<std::string> removed;
        if (below(4) == 0)
            removed.insert(one_of(ids));
        std::vector<TabRow> tabs(1 + below(9));
        for (TabRow &tab : tabs)
        {
            tab.key = one_of(keys);
            if (below(3) == 0)
            {
                for (std::size_t i = below(4); i > 0; --i)
                    tab.inside.push_back(one_of(keys));
            }
        }

        const TabFacts facts{prefs, removed, favourites};
        const std::vector<Places> on = titles_on_tabs(titles, tabs, facts);
        ASSERT_EQ(on.size(), tabs.size()) << "round " << round;
        for (std::size_t t = 0; t < tabs.size(); ++t)
        {
            Places held;
            for (std::size_t i = 0; i < titles.size(); ++i)
            {
                int times = one_by_one(titles[i], tabs[t].key, facts) ? 1 : 0;
                for (const std::string &key : tabs[t].inside)
                    times += one_by_one(titles[i], key, facts) ? 1 : 0;
                if (times > 0)
                    held.push_back(static_cast<int>(i));
                held_twice += times > 1 ? 1 : 0;
            }
            ASSERT_EQ(on[t], held) << "round " << round << ", tab " << t << " \"" << tabs[t].key
                                   << "\" with " << tabs[t].inside.size() << " inside";
            held_in_all += static_cast<int>(held.size());
            ++lists_checked;
        }
    }
    // The dice did throw the cases worth checking.
    EXPECT_GT(lists_checked, 20000);
    EXPECT_GT(held_in_all, 20000);
    EXPECT_GT(held_twice, 500);
}

} // namespace
