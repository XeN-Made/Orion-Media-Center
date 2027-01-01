// ORION Media Center - Tests: what the menus of a title and of the ticked titles offer.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/title_menu.hpp"

#include "library/game_machines.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <unordered_set>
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

// Every file is on the console, or none is.
bool all_here(const std::string &)
{
    return true;
}
bool none_here(const std::string &)
{
    return false;
}

// A title nothing is known of gets the plain menu, in its groups.
TEST(TitleMenu, APlainTitleGetsThePlainMenuInItsGroups)
{
    const std::vector<ui::MenuItem> items = orion::title_menu({});
    EXPECT_EQ(tags_of(items),
              (std::vector<int>{kItemLaunch, kItemDetails, -1, kItemFavourite, kItemHide,
                                kItemRename, kItemLabelMenu, kItemPicture, kItemFindArt,
                                kItemFindArtName, kItemMusic, -1, kItemNewTab, kItemSelect}));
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

// Console… is there for a title that can have another one's case, and names
// the one chosen.
TEST(TitleMenu, ATitleOfTheConsolesCanBeShownAsAnothers)
{
    orion::TitleMenu facts;
    EXPECT_EQ(find(orion::title_menu(facts), kItemMachineMenu), nullptr);
    facts.made_for = "";
    std::vector<ui::MenuItem> items = orion::title_menu(facts);
    ASSERT_NE(find(items, kItemMachineMenu), nullptr);
    EXPECT_EQ(find(items, kItemMachineMenu)->shortcut, "");
    facts.made_for = "GameCube";
    items = orion::title_menu(facts);
    EXPECT_EQ(find(items, kItemMachineMenu)->shortcut, "GameCube");
}

// Every console is under its maker, once, and the chosen one is marked there.
TEST(TitleMenu, EveryConsoleIsUnderItsMaker)
{
    const std::string chosen = "Nintendo - GameCube";
    const std::vector<ui::MenuItem> makers = orion::machine_menu(chosen);
    EXPECT_FALSE(find(makers, kItemMachineOwn)->disabled);
    EXPECT_TRUE(find(orion::machine_menu(""), kItemMachineOwn)->disabled);
    std::vector<int> seen;
    int marked = 0;
    for (const ui::MenuItem &maker : makers)
    {
        if (maker.separator || maker.tag == kItemMachineOwn)
            continue;
        EXPECT_EQ(maker.shortcut, maker.label == "Nintendo" ? "GameCube" : "") << maker.label;
        const std::vector<ui::MenuItem> machines =
            orion::machines_of(maker.tag - kItemMachineMaker, chosen);
        ASSERT_GE(machines.size(), 2u) << maker.label;
        EXPECT_EQ(machines.front().tag, kItemMachineMenu); // Back…
        for (std::size_t i = 1; i < machines.size(); ++i)
        {
            seen.push_back(machines[i].tag - kItemMachine);
            marked += machines[i].disabled ? 1 : 0;
            EXPECT_EQ(machines[i].disabled, machines[i].label == "GameCube");
        }
    }
    EXPECT_EQ(marked, 1);
    std::sort(seen.begin(), seen.end());
    ASSERT_EQ(seen.size(), library::game_machines().size());
    for (std::size_t i = 0; i < seen.size(); ++i)
        EXPECT_EQ(seen[i], static_cast<int>(i));
    EXPECT_EQ(orion::machines_of(99, "").size(), 1u);
}

// The full screen view names no buttons: the way out of it is here, before
// what takes something away.
TEST(TitleMenu, InTheFullScreenViewItHasTheWayOut)
{
    EXPECT_EQ(find(orion::title_menu({}), kItemLeaveFullScreen), nullptr);
    orion::TitleMenu facts;
    facts.full_screen = true;
    facts.removable = true;
    const std::vector<ui::MenuItem> items = orion::title_menu(facts);
    const ui::MenuItem *leave = find(items, kItemLeaveFullScreen);
    ASSERT_NE(leave, nullptr);
    EXPECT_EQ(leave->label, "Leave full screen");
    EXPECT_EQ(leave->shortcut, "Touchpad");
    EXPECT_FALSE(leave->danger);
    const std::vector<int> tags = tags_of(items);
    ASSERT_GE(tags.size(), 3U);
    EXPECT_EQ(std::vector<int>(tags.end() - 3, tags.end()),
              (std::vector<int>{kItemLeaveFullScreen, -1, kItemRemove}));
}

TEST(TitleMenu, AConsoleTitleShownFromASmallCopyCanFetchItsHdPicture)
{
    orion::TitleMenu facts;
    facts.sharper = orion::TitleMenu::Sharper::hd;
    EXPECT_EQ(find(orion::title_menu(facts), kItemHdArt)->label, "Download HD picture");
    EXPECT_EQ(find(orion::title_menu({}), kItemHdArt), nullptr);
}

// ORION's own shelves are places to move to as well: without a tab of the
// player's, the menu had only a new tab to offer.
TEST(TitleMenu, WithoutTabsOfTheirOwnThereAreStillTheShelves)
{
    orion::TitleMenu facts;
    facts.shelves = true;
    const std::vector<ui::MenuItem> items = orion::title_menu(facts);
    ASSERT_NE(find(items, kItemMoveMenu), nullptr);
    EXPECT_EQ(find(items, kItemMoveMenu)->label, "Move to tab…");
    EXPECT_EQ(find(items, kItemNewTab), nullptr);
    EXPECT_EQ(find(items, kItemCopyMenu), nullptr); // only the player's tabs show copies
    orion::SelectionMenu ticked;
    ticked.shelves = true;
    EXPECT_NE(find(orion::selection_menu(ticked), kItemMoveMenu), nullptr);
}

// A title shows on more tabs only while it is not hidden.
TEST(TitleMenu, AHiddenTitleIsNotShownOnMoreTabs)
{
    orion::TitleMenu facts;
    facts.tabs = true;
    EXPECT_NE(find(orion::title_menu(facts), kItemCopyMenu), nullptr);
    facts.hidden = true;
    EXPECT_EQ(find(orion::title_menu(facts), kItemCopyMenu), nullptr);
    orion::SelectionMenu ticked;
    ticked.tabs = true;
    EXPECT_NE(find(orion::selection_menu(ticked), kItemCopyMenu), nullptr);
    ticked.on_hidden = true;
    EXPECT_EQ(find(orion::selection_menu(ticked), kItemCopyMenu), nullptr);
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
    EXPECT_TRUE(orion::removable(game, library, "PPSA99062", all_here));
    game.path.clear();
    EXPECT_FALSE(orion::removable(game, library, "PPSA99062", all_here));
    EXPECT_TRUE(orion::removable(title_of(library::Source::payload, "lamp", "/data/lamp.elf"),
                                 library, "PPSA99062", all_here));
    EXPECT_FALSE(orion::removable(title_of(library::Source::payload, "lamp", ""), library,
                                  "PPSA99062", all_here));
    // A console title in a folder, and an installed app; never ORION itself.
    // Their removal is not ORION's to do, and it asks for no file of theirs.
    EXPECT_TRUE(orion::removable(title_of(library::Source::folder, "PPSA90001", "/data/x"), library,
                                 "PPSA99062", none_here));
    EXPECT_FALSE(orion::removable(title_of(library::Source::folder, "PPSA90001", ""), library,
                                  "PPSA99062", all_here));
    EXPECT_TRUE(orion::removable(title_of(library::Source::installed, "PPSA90002", ""), library,
                                 "PPSA99062", none_here));
    EXPECT_FALSE(orion::removable(title_of(library::Source::installed, "PPSA99062", "/app0"),
                                  library, "PPSA99062", all_here));
    // ORION started from a folder is a title like the others.
    EXPECT_TRUE(orion::removable(title_of(library::Source::folder, "PPSA99062", "/data/orion"),
                                 library, "PPSA99062", none_here));
}

// A server's game has a path before it is on the console: where its file
// will go. Remove… was offered for it and could only end in an error. It
// comes with the file, and goes with it; so it does for a game on a drive
// that was pulled out, and for an ELF program.
TEST(TitleMenu, RemoveIsOfferedOnlyWhileTheFileIsHere)
{
    library::Library library;
    library::Title reef =
        title_of(library::Source::image, "reef", "/state/romm/games/gba/reef.gba");
    reef.system = "Handheld";
    reef.remote = "http://nas/api/roms/7/content/reef.gba";
    const library::Title lamp = title_of(library::Source::payload, "lamp", "/mnt/usb0/lamp.elf");
    for (const library::Title &title : {reef, lamp})
    {
        std::string asked;
        bool there = false;
        const auto here = [&](const std::string &path)
        {
            asked = path;
            return there;
        };
        EXPECT_FALSE(orion::removable(title, library, "PPSA99062", here)) << title.id;
        EXPECT_EQ(asked, title.path);
        there = true;
        EXPECT_TRUE(orion::removable(title, library, "PPSA99062", here)) << title.id;
    }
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
    EXPECT_FALSE(orion::removable(app, library, "PPSA99062", all_here));
    EXPECT_FALSE(orion::removable(title_of(library::Source::installed, "PPSA92100", ""), library,
                                  "PPSA99062", all_here));
    library.emulator.apps[0].games = 0;
    EXPECT_TRUE(orion::removable(app, library, "PPSA99062", all_here));
}

// Of the ticked titles Delete… takes the ones ORION can delete while it is
// open, in the library's order. A game stays when its archive has one that is
// not ticked: that one would go with it. The archive's own entry is no game.
TEST(TitleMenu, DeletesTickedTitlesThatTakeNoOtherWithThem)
{
    library::Library library;
    const auto add = [&library](library::Source source, const char *id, const std::string &path,
                                const char *file = nullptr)
    {
        library::Title title = title_of(source, id, path.c_str());
        if (file != nullptr)
        {
            title.system = "Handheld";
            title.rom = path + file;
        }
        library.titles.push_back(title);
    };
    add(library::Source::folder, "PPSA90001", "/data/homebrew/x"); // ShadowMountPlus's to remove
    add(library::Source::installed, "PPSA90002", "");
    add(library::Source::installed, "PPSA99062", ""); // ORION itself
    add(library::Source::payload, "lamp", "/data/lamp.elf");
    add(library::Source::image, "marsh", "/roms/marsh.gba", "");
    add(library::Source::image, "pair", "/roms/pair.zip", "");
    add(library::Source::image, "ash", "/roms/pair.zip", "#ash.gba");
    add(library::Source::image, "elm", "/roms/pair.zip", "#elm.gba");
    add(library::Source::image, "oak", "/roms/oak.zip", "#oak.gba");
    const auto deleted = [&library](const std::unordered_set<std::string> &ticked)
    {
        std::string ids;
        for (const library::Title *title :
             orion::deleted_together(library, ticked, "PPSA99062", all_here).going)
            ids += (ids.empty() ? "" : " ") + title->id;
        return ids;
    };
    std::unordered_set<std::string> every;
    for (const library::Title &title : library.titles)
        every.insert(title.id);
    EXPECT_EQ(deleted(every), "PPSA90002 lamp marsh pair ash elm oak");
    EXPECT_EQ(deleted({}), "");
    EXPECT_EQ(deleted({"PPSA90001", "PPSA99062", "not here"}), "");
    EXPECT_EQ(deleted({"oak", "elm", "marsh"}), "marsh oak"); // ash is not ticked
    EXPECT_EQ(deleted({"elm"}), "");
    EXPECT_EQ(deleted({"elm", "ash"}), "ash elm");
    EXPECT_EQ(deleted({"pair"}), ""); // neither of its games is ticked
    EXPECT_EQ(deleted({"pair", "ash"}), "");
    // The same game listed a second time is no other game: its file goes.
    add(library::Source::image, "oak again", "/roms/oak.zip", "#oak.gba");
    EXPECT_EQ(deleted({"oak"}), "oak");
}

// The ticked titles that stay are counted by what is said of them: the ones
// with Remove… in their own menus, and the ones with no file here. What has
// no Remove… at all (ORION itself, an emulator with games) is in neither.
TEST(TitleMenu, CountsTheTickedTitlesThatStay)
{
    library::Library library;
    const auto add = [&library](library::Source source, const char *id, const std::string &path)
    {
        library.titles.push_back(title_of(source, id, path.c_str()));
        return &library.titles.back();
    };
    library.titles.reserve(16);                                    // the pointers below
    add(library::Source::folder, "PPSA90001", "/data/homebrew/x"); // ShadowMountPlus's to remove
    add(library::Source::installed, "PPSA99062", "");              // ORION itself
    add(library::Source::folder, "PPSA92100", "/data/retro");      // an emulator with games
    library::EmulatorApp emulator;
    emulator.title_id = "PPSA92100";
    emulator.games = 5;
    library.emulator.apps.push_back(emulator);
    add(library::Source::payload, "lamp", "/data/payloads/lamp.elf"); // erased by another program
    const char *const kArchive = "/roms/pair.zip";
    for (const char *id : {"ash", "elm", "marsh", "reef"})
    {
        library::Title *game = add(library::Source::image, id, "/roms/" + std::string(id));
        game->system = "Handheld";
        game->rom = game->path;
    }
    library.titles[4].path = library.titles[5].path = kArchive;
    library.titles[4].rom = std::string(kArchive) + "#ash.gba";
    library.titles[5].rom = std::string(kArchive) + "#elm.gba";
    library.titles[7].remote = "http://nas/reef"; // on the server alone
    const auto here = [](const std::string &path)
    { return path != "/data/payloads/lamp.elf" && path != "/roms/reef"; };

    std::unordered_set<std::string> ticked = {"PPSA90001", "PPSA99062", "PPSA92100", "lamp",
                                              "ash",       "marsh",     "reef",      "not listed"};
    orion::TickedDelete found = orion::deleted_together(library, ticked, "PPSA99062", here);
    ASSERT_EQ(found.going.size(), 1u);
    EXPECT_EQ(found.going[0]->id, "marsh");
    EXPECT_EQ(found.kept, 2); // PPSA90001, and ash, whose archive has elm
    EXPECT_EQ(found.away, 2); // lamp and reef

    // With every game of the archive ticked it goes, and nothing is kept.
    ticked = {"ash", "elm", "reef"};
    found = orion::deleted_together(library, ticked, "PPSA99062", here);
    EXPECT_EQ(found.going.size(), 2u);
    EXPECT_EQ(found.kept, 0);
    EXPECT_EQ(found.away, 1);
    // An archive that is not here is no archive that is kept.
    found = orion::deleted_together(library, {"ash"}, "PPSA99062", none_here);
    EXPECT_TRUE(found.going.empty());
    EXPECT_EQ(found.kept, 0);
    EXPECT_EQ(found.away, 1);
    found = orion::deleted_together(library, {}, "PPSA99062", all_here);
    EXPECT_TRUE(found.going.empty());
    EXPECT_EQ(found.kept + found.away, 0);
}

// A game that is a folder goes with the ticked ones where the folder is its
// own, and is kept where it holds more: its own menu says why.
TEST(TitleMenu, ATickedGamesFolderGoesWhereItIsTheGamesAlone)
{
    library::Library library;
    for (const char *path : {"/mnt/usb0/PS3/Reef/PS3_GAME/PARAM.SFO", "/mnt/usb0/360/default.xex",
                             "/mnt/usb0/360/Kiln.iso"})
    {
        library::Title game = title_of(library::Source::image, path, path);
        game.system = "Handheld";
        library.titles.push_back(game);
    }
    std::unordered_set<std::string> ticked;
    for (const library::Title &title : library.titles)
        ticked.insert(title.id);
    const orion::TickedDelete found =
        orion::deleted_together(library, ticked, "PPSA99062", all_here);
    ASSERT_EQ(found.going.size(), 2u);
    EXPECT_EQ(found.going[0], &library.titles[0]);
    EXPECT_EQ(found.going[1], &library.titles[2]);
    EXPECT_EQ(found.folders, 1);
    // The second is no folder of its own. Its own menu says so as well: that
    // is not where to send the player.
    EXPECT_EQ(found.shared, 1);
    EXPECT_EQ(found.kept, 0);
    EXPECT_EQ(found.away, 0);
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

    game.path = "/mnt/usb0/PS3/Reef/PS3_GAME/PARAM.SFO";
    items = orion::remove_menu(game);
    ASSERT_EQ(items.size(), 1u);
    EXPECT_EQ(items[0].label, "Delete the game's folder…");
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
    EXPECT_TRUE(items[0].header);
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
              (std::vector<int>{0, kItemMoveMenu, kItemSelFavourite, kItemSelHide, kItemLabelMenu,
                                kItemSelAll, -1, kItemSelDelete, kItemSelectDone}));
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
