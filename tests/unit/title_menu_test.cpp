// ORION Media Center - Tests: what the menus of a title and of the ticked titles offer.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/title_menu.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <vector>

namespace hui
{
namespace
{

using namespace orion::menu_tags;

// The item with this tag, or null.
const ui::MenuItem *find(const std::vector<ui::MenuItem> &items, int tag)
{
    const auto found = std::find_if(items.begin(), items.end(), [tag](const ui::MenuItem &item)
                                    { return !item.separator && item.tag == tag; });
    return found == items.end() ? nullptr : &*found;
}

std::vector<int> tags_of(const std::vector<ui::MenuItem> &items)
{
    std::vector<int> tags;
    for (const ui::MenuItem &item : items)
        tags.push_back(item.separator ? -1 : item.tag);
    return tags;
}

// A title nothing is known of gets the plain menu, in its groups.
TEST(TitleMenu, APlainTitleGetsThePlainMenuInItsGroups)
{
    const std::vector<ui::MenuItem> items = orion::title_menu({});
    EXPECT_EQ(tags_of(items),
              (std::vector<int>{kItemLaunch, kItemDetails, -1, kItemFavourite, kItemHide,
                                kItemRename, kItemLabelMenu, kItemPicture, kItemFindArt,
                                kItemFindArtName, kItemMusic, -1, kItemNewTab, kItemSelect, -1}));
    EXPECT_EQ(items.front().label, "Launch");
    EXPECT_FALSE(items.front().disabled);
    EXPECT_EQ(find(items, kItemFavourite)->label, "Add to Favourites");
    EXPECT_EQ(find(items, kItemFavourite)->shortcut, "Square");
    EXPECT_EQ(find(items, kItemHide)->label, "Hide this title");
    EXPECT_EQ(find(items, kItemFindArt)->shortcut, "SteamGridDB");
    EXPECT_EQ(find(items, kItemNewTab)->label, "Move to a new tab…");
    EXPECT_EQ(find(items, kItemNewTab)->shortcut, "");
    // Nothing in it is marked dangerous.
    for (const ui::MenuItem &item : items)
        EXPECT_FALSE(item.danger) << item.label;
}

// Everything a title can have, each in its place.
TEST(TitleMenu, EveryFactAddsItsItemInItsPlace)
{
    orion::TitleMenu facts;
    facts.launching = true;
    facts.can_continue = true;
    facts.has_case = true;
    facts.favourite = true;
    facts.play_with = "Porpoise";
    facts.hidden = true;
    facts.own_picture = true;
    facts.own_music = true;
    facts.sharper = orion::TitleMenu::Sharper::box_art;
    facts.tabs = true;
    facts.placed = "Racing";
    facts.arrange = true;
    facts.removable = true;
    const std::vector<ui::MenuItem> items = orion::title_menu(facts);
    EXPECT_EQ(tags_of(items), (std::vector<int>{kItemLaunch,
                                                kItemContinue,
                                                kItemDetails,
                                                kItemOpenCase,
                                                -1,
                                                kItemFavourite,
                                                kItemPlayWith,
                                                kItemHide,
                                                kItemRename,
                                                kItemLabelMenu,
                                                kItemPicture,
                                                kItemFindArt,
                                                kItemFindArtName,
                                                kItemOwnPicture,
                                                kItemMusic,
                                                kItemOwnMusic,
                                                kItemHdArt,
                                                -1,
                                                kItemMoveMenu,
                                                kItemCopyMenu,
                                                kItemSelect,
                                                kItemArrange,
                                                kItemUnplace,
                                                -1,
                                                kItemRemove}));
    EXPECT_TRUE(find(items, kItemLaunch)->disabled); // a launch is on its way
    EXPECT_EQ(find(items, kItemFavourite)->label, "Remove from Favourites");
    EXPECT_EQ(find(items, kItemPlayWith)->shortcut, "Porpoise");
    EXPECT_EQ(find(items, kItemHide)->label, "Show this title");
    EXPECT_EQ(find(items, kItemHdArt)->label, "Download box art again");
    EXPECT_EQ(find(items, kItemMoveMenu)->label, "Move to tab…");
    EXPECT_EQ(find(items, kItemMoveMenu)->shortcut, "Racing"); // where it is now
    EXPECT_EQ(find(items, kItemUnplace)->label, "Remove from Racing");
    // What takes something away is marked, and nothing else.
    for (const ui::MenuItem &item : items)
        EXPECT_EQ(item.danger, item.tag == kItemUnplace || item.tag == kItemRemove) << item.label;
}

TEST(TitleMenu, AConsoleTitleShownFromASmallCopyCanFetchItsHdPicture)
{
    orion::TitleMenu facts;
    facts.sharper = orion::TitleMenu::Sharper::hd;
    EXPECT_EQ(find(orion::title_menu(facts), kItemHdArt)->label, "Download HD picture");
    EXPECT_EQ(find(orion::title_menu({}), kItemHdArt), nullptr);
}

// On the tab it is shown on as a copy, Remove takes the copy away, not the
// title out of the tab it was moved to.
TEST(TitleMenu, OnACopysTabRemoveTakesTheCopyAway)
{
    orion::TitleMenu facts;
    facts.tabs = true;
    facts.placed = "Racing";
    facts.copy_here = "Weekend";
    const std::vector<ui::MenuItem> items = orion::title_menu(facts);
    ASSERT_NE(find(items, kItemUncopy), nullptr);
    EXPECT_EQ(find(items, kItemUncopy)->label, "Remove from Weekend");
    EXPECT_TRUE(find(items, kItemUncopy)->danger);
    EXPECT_EQ(find(items, kItemUnplace), nullptr);
    EXPECT_EQ(find(items, kItemMoveMenu)->shortcut, "Racing");
    // With tabs but in none of them: nothing to take it out of.
    orion::TitleMenu free;
    free.tabs = true;
    EXPECT_EQ(find(orion::title_menu(free), kItemUnplace), nullptr);
    EXPECT_EQ(find(orion::title_menu(free), kItemUncopy), nullptr);
    EXPECT_NE(find(orion::title_menu(free), kItemCopyMenu), nullptr);
}

library::Title title_of(library::Source source, const char *id, const char *path)
{
    library::Title title;
    title.id = id;
    title.name = id;
    title.path = path;
    title.source = source;
    return title;
}

TEST(TitleMenu, RemoveIsOfferedForWhatCanGo)
{
    library::Library library;
    // A game and an ELF program: their file.
    library::Title game = title_of(library::Source::folder, "marsh", "/roms/marsh.gba");
    game.system = "Handheld";
    EXPECT_TRUE(orion::removable(game, library, "PPSA99062"));
    game.path.clear();
    EXPECT_FALSE(orion::removable(game, library, "PPSA99062")); // on a server: no file here
    EXPECT_TRUE(orion::removable(title_of(library::Source::payload, "lamp", "/data/lamp.elf"),
                                 library, "PPSA99062"));
    EXPECT_FALSE(
        orion::removable(title_of(library::Source::payload, "lamp", ""), library, "PPSA99062"));
    // A console title in a folder, and an installed app; never ORION itself.
    EXPECT_TRUE(orion::removable(title_of(library::Source::folder, "PPSA90001", "/data/x"), library,
                                 "PPSA99062"));
    EXPECT_FALSE(
        orion::removable(title_of(library::Source::folder, "PPSA90001", ""), library, "PPSA99062"));
    EXPECT_TRUE(orion::removable(title_of(library::Source::installed, "PPSA90002", ""), library,
                                 "PPSA99062"));
    EXPECT_FALSE(orion::removable(title_of(library::Source::installed, "PPSA99062", "/app0"),
                                  library, "PPSA99062"));
    // ORION started from a folder is a title like the others.
    EXPECT_TRUE(orion::removable(title_of(library::Source::folder, "PPSA99062", "/data/orion"),
                                 library, "PPSA99062"));
}

// An emulator stays while games in the library play with it.
TEST(TitleMenu, AnEmulatorWithGamesIsNotRemoved)
{
    library::Library library;
    library::EmulatorApp emulator;
    emulator.title_id = "PPSA92100";
    emulator.games = 3;
    library.emulator.apps.push_back(emulator);
    const library::Title app = title_of(library::Source::folder, "PPSA92100", "/data/retro");
    EXPECT_FALSE(orion::removable(app, library, "PPSA99062"));
    EXPECT_FALSE(orion::removable(title_of(library::Source::installed, "PPSA92100", ""), library,
                                  "PPSA99062"));
    library.emulator.apps[0].games = 0;
    EXPECT_TRUE(orion::removable(app, library, "PPSA99062"));
}

// Each kind of title goes its own way, and every delete is marked.
TEST(TitleMenu, RemoveOpensTheWaysThisTitleCanGo)
{
    library::Title game = title_of(library::Source::folder, "marsh", "/roms/marsh.gba");
    game.system = "Handheld";
    std::vector<ui::MenuItem> items = orion::remove_menu(game);
    ASSERT_EQ(items.size(), 1u);
    EXPECT_EQ(items[0].label, "Delete the game file…");
    EXPECT_EQ(items[0].tag, kItemRemoveRom);
    EXPECT_TRUE(items[0].danger);

    items = orion::remove_menu(title_of(library::Source::payload, "lamp", "/data/lamp.elf"));
    ASSERT_EQ(items.size(), 1u);
    EXPECT_EQ(items[0].label, "Delete the ELF file…");
    EXPECT_EQ(items[0].tag, kItemRemoveRom);
    EXPECT_TRUE(items[0].danger);

    items = orion::remove_menu(title_of(library::Source::installed, "PPSA90002", ""));
    ASSERT_EQ(items.size(), 1u);
    EXPECT_EQ(items[0].label, "Delete from the console…");
    EXPECT_EQ(items[0].tag, kItemRemoveErase);
    EXPECT_TRUE(items[0].danger);

    // A title in a folder can leave the home screen and keep its files.
    items = orion::remove_menu(title_of(library::Source::folder, "PPSA90001", "/data/x"));
    ASSERT_EQ(items.size(), 2u);
    EXPECT_EQ(items[0].label, "Remove from home screen…");
    EXPECT_EQ(items[0].tag, kItemRemoveHome);
    EXPECT_FALSE(items[0].danger);
    EXPECT_EQ(items[1].label, "Delete from the console…");
    EXPECT_EQ(items[1].tag, kItemRemoveErase);
    EXPECT_TRUE(items[1].danger);
}

TEST(TitleMenu, TheTickedTitlesMenuCountsThemAndOffersWhatTheyCanDoTogether)
{
    orion::SelectionMenu facts;
    facts.ticked = 1;
    std::vector<ui::MenuItem> items = orion::selection_menu(facts);
    EXPECT_EQ(tags_of(items), (std::vector<int>{0, kItemNewTab, kItemSelFavourite, kItemSelHide,
                                                kItemLabelMenu, kItemSelAll, -1, kItemSelectDone}));
    EXPECT_EQ(items[0].label, "1 title ticked");
    EXPECT_TRUE(items[0].disabled); // a heading
    EXPECT_EQ(items[1].label, "Move to a new tab…");
    EXPECT_EQ(find(items, kItemSelFavourite)->label, "Add to Favourites");
    EXPECT_EQ(find(items, kItemSelHide)->label, "Hide titles");
    EXPECT_EQ(find(items, kItemSelAll)->label, "Tick all in this tab");
    EXPECT_EQ(items.back().label, "Stop selecting");

    facts.ticked = 12;
    facts.tabs = true;
    facts.all_favourites = true;
    facts.on_hidden = true;
    facts.every_ticked = true;
    facts.removable = true;
    items = orion::selection_menu(facts);
    EXPECT_EQ(tags_of(items),
              (std::vector<int>{0, kItemMoveMenu, kItemCopyMenu, kItemSelFavourite, kItemSelHide,
                                kItemLabelMenu, kItemSelAll, -1, kItemSelDelete, kItemSelectDone}));
    EXPECT_EQ(items[0].label, "12 titles ticked");
    EXPECT_EQ(items[1].label, "Move to tab…");
    EXPECT_EQ(find(items, kItemSelFavourite)->label, "Remove from Favourites");
    EXPECT_EQ(find(items, kItemSelHide)->label, "Show titles");
    EXPECT_EQ(find(items, kItemSelAll)->label, "Untick all");
    EXPECT_EQ(find(items, kItemSelDelete)->label, "Delete…");
    for (const ui::MenuItem &item : items)
        EXPECT_EQ(item.danger, item.tag == kItemSelDelete) << item.label;
}

} // namespace
} // namespace hui
