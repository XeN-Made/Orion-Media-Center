// ORION Media Center - Which titles each tab holds.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A tab is known by its key: "all", "games", "homebrew", "media",
// "favourites", "emulators" (the games for every emulator), "hidden",
// "sys:<system>" for one system's games and "tab:<id>" for a tab the player
// made. Where a title is follows from what it is, what the player's
// settings say and what was done to it:
//
//   - a title removed since the scan is on no tab;
//   - else a hidden title is on "hidden" and nowhere else;
//   - a game for an emulator is on "emulators" and on its system's tab (Game
//     Boy games are on Game Boy Color's), never on "all" or a shelf: a few
//     hundred of them would bury everything else. Its system switched off
//     takes it off every tab;
//   - a title of the console is on "all" and on one shelf at most: the one
//     it was moved to; else none, when it was moved to a tab of the player's
//     and Settings says moved titles leave their shelf; else "games",
//     "homebrew" or "media", by what it is;
//   - either is on "favourites" when starred, and on each of the player's
//     tabs it was moved to or is shown on as well.
//
// The numbers on the tab bar need this of every title for every tab, and a
// library can hold ten thousand games. Asked of one title and one tab at a
// time, with the settings read through for each, every visit to a tab held
// the picture still for a few frames; titles_on_tabs() answers for all the
// tabs from one walk over the library.
//
//   const orion::TabFacts facts{prefs, removed, favourites};
//   std::vector<orion::TabRow> tabs;
//   tabs.push_back({"all", {}});
//   tabs.push_back({"tab:t1", {"tab:t2"}}); // a tab, and the tab inside it
//   const auto on = orion::titles_on_tabs(library.titles, tabs, facts);
//   // on[0].size() titles are on All; on[1] lists those on the player's
//   // tab or on the one inside it, as places in library.titles
//
// A title on the wrong tab is a game the player cannot find: the tests ask
// about each kind of title, and hold the walk to the rule as it was asked
// before, of one title and one tab at a time, over thousands of made-up
// libraries and settings.
#pragma once

#include "library/library.hpp"
#include "orion/prefs.hpp"

#include <string>
#include <unordered_set>
#include <vector>

namespace hui::orion
{

// The tab of every game for an emulator, with a row of its systems.
inline constexpr const char *kEmulatorsTabKey = "emulators";

// What the tabs go by, besides the titles. It is three references: made
// where it is used, never kept.
struct TabFacts
{
    const LibraryPrefs &prefs;
    // Titles removed since the scan, by ID: they are on no tab.
    const std::unordered_set<std::string> &removed;
    // The starred titles, by ID.
    const std::vector<std::string> &favourites;
};

// A tab asked about: its key, and the keys of the tabs inside it, whose
// titles it holds too.
struct TabRow
{
    std::string key;
    std::vector<std::string> inside;
};

// For each of `tabs`, in their order: the titles on it or on a tab inside
// it, as places in `titles`, rising, each once. A key no tab has holds
// nothing.
std::vector<std::vector<int>> titles_on_tabs(const std::vector<library::Title> &titles,
                                             const std::vector<TabRow> &tabs,
                                             const TabFacts &facts);

} // namespace hui::orion
