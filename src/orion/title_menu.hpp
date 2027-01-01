// ORION Media Center - The menus of a title and of the ticked titles: what each offers, and when.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "library/library.hpp"
#include "orion/removal.hpp"
#include "ui/components/menu.hpp"

#include <functional>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

namespace hui::orion
{

// The tags of the library's menu items (ui::MenuItem::tag): what was chosen.
// Apart in a namespace of their own, to be used whole:
//
//   using namespace orion::menu_tags;
namespace menu_tags
{
enum : int
{
    kItemFavourite = 1,
    kItemNewTab,
    kItemUnplace,
    kItemLaunch,
    kItemHide,
    kItemSelect,     // Select several: ticks titles, then moves them together
    kItemArrange,    // Move within this tab: the title's place in the tab's own order
    kItemSelectDone, // the selection's menu: stop selecting
    kItemPlayWith,
    kItemRemove,
    kItemRemoveHome,
    kItemRemoveErase,
    kItemRemoveRom,
    kItemHdArt,
    kItemRename,
    kItemPicture,             // Choose picture…
    kItemOwnPicture,          // Use its own picture
    kItemFindArt,             // Find other art… (SteamGridDB)
    kItemMusic,               // Choose music…
    kItemOwnMusic,            // Use its own music
    kItemPickUp,              // the picture browser: up one folder
    kItemPickMore,            // its next page
    kItemPickLess,            // its page before
    kItemMoveMenu,            // Move to tab…: the list of tabs
    kItemDetails,             // Details…: the title's page
    kItemOpenCase,            // Open case: a look inside it, nothing started
    kItemFindArtName,         // Find art by name… (SteamGridDB)
    kItemContinue,            // Continue from the last save state (RetroArch)
    kItemLabelMenu,           // Label…: ORION's label, then the player's
    kItemLabelOwn,            // ORION's label again
    kItemNewLabel,            // New label…: typed, then worn
    kItemInstallUp,           // the install browser: up one folder
    kItemInstallMore,         // its next page
    kItemInstallLess,         // its page before
    kItemInstallHere,         // Install this game folder
    kItemInstallMissing,      // Install every package here that is not in
    kItemSelFavourite,        // the selection's menu: star (or unstar) them all
    kItemSelHide,             // hide them all, or show them again on Hidden
    kItemSelDelete,           // Delete…: every one that can be
    kItemSelAll,              // tick every title in the tab, or untick them all
    kItemCopyMenu,            // Also show in…: the player's tabs
    kItemUncopy,              // Remove from this tab, where it is a copy
    kItemPageMore,            // a paged menu of tabs or labels: its next page
    kItemPageLess,            // its page before
    kItemLeaveFullScreen,     // Leave full screen
    kItemMove = 100,          // + the tab's index
    kItemShelf = 250,         // + a built-in shelf's index in kShelves
    kItemPlayer = 300,        // 0: the default, then 1 + an index in library::players_for
    kItemPickPlace = 500,     // + an index in pick_places_
    kItemPickDir = 1000,      // + an index in pick_dirs_
    kItemPickFile = 3000,     // + an index in pick_files_
    kItemLabel = 5000,        // + an index in custom_labels()
    kItemLabelBuiltin = 5400, // + an index in every_label()
    kItemInstallPlace = 6000, // + an index in install_places_
    kItemInstallItem = 6100,  // + an index in install_entries_
    kItemFoundServer = 11000, // + an index in found_servers_
    kItemFoundShare = 11500,  // + an index in found_shares_
    kItemTabPlace = 12000, // where a new tab goes: 0 the tab bar, else 1 + an index in place_keys_
    kItemCopy = 13000,     // + the tab's index: shown there too (or not any more)
    kItemMachineMenu = 14500,  // Console…: the one a rebuilt game was made for
    kItemMachineOwn,           // none: the PS5 title it is
    kItemMachineMaker = 14510, // + an index in library::machine_makers()
    kItemMachine = 14600,      // + an index in library::game_machines()
};
} // namespace menu_tags

// What a title's menu depends on.
struct TitleMenu
{
    bool launching = false;    // a launch is on its way: Launch waits
    bool can_continue = false; // it has a save state to continue from
    bool has_case = false;     // a game: its case can be opened
    bool favourite = false;
    // More than one emulator plays it: which one it plays with now.
    std::optional<std::string> play_with;
    bool hidden = false;
    bool own_picture = false; // the player chose its picture: its own can come back
    bool own_music = false;   // the same for its music
    // A sharper picture can be fetched: the home screen's for a console title
    // shown from a small copy, box art again for a game.
    enum class Sharper : std::uint8_t
    {
        none,
        hd,
        box_art,
    };
    Sharper sharper = Sharper::none;
    bool tabs = false;                    // the player has tabs of their own
    bool shelves = false;                 // Games, Homebrew and Media can take it: no emulated game
    std::optional<std::string> placed;    // the tab it was moved to
    std::optional<std::string> copy_here; // the tab in view, where it is shown as a copy
    bool arrange = false;                 // its place in this tab can be changed
    bool full_screen = false;             // the library is: the way out of it is here
    // A title of the console's own that can be shown as a game of another:
    // that one's name, empty for none. Not for a game for an emulator.
    std::optional<std::string> made_for;
    bool removable = false; // Remove… (orion::removable)
};

// A title's menu: starting it, what it looks and sounds like, where it is
// shown, and removing it, in groups.
//
//   menu.set_items(orion::title_menu(facts));
std::vector<ui::MenuItem> title_menu(const TitleMenu &facts);

// Whether something of this path is on the console now. For the titles of a
// whole tab orion/files_here.hpp answers it from one reading of each folder.
using FileHere = std::function<bool(const std::string &path)>;

// What Remove… is offered for: a game for an emulator or an ELF program whose
// file is here, or a console title. A server's game has a path before it is
// fetched (where its file will go), and a game on a drive that is not plugged
// in keeps its own: neither has a file to delete. Not ORION itself, which is
// open; not a title without a place on the console; and not an emulator while
// games in the library play with it.
bool removable(const library::Title &title, const library::Library &library,
               const std::string &own_id, const FileHere &here);

// What Delete… does with the ticked titles.
struct TickedDelete : TickedCounts
{
    // The ones it takes together, in the library's order.
    std::vector<const library::Title *> going;
};
TickedDelete deleted_together(const library::Library &library,
                              const std::unordered_set<std::string> &ticked,
                              const std::string &own_id, const FileHere &here);

// What Remove… opens: the ways this title can go.
std::vector<ui::MenuItem> remove_menu(const library::Title &title);

// What Console… opens: none, then who made them. The one of the console that
// was chosen (a system of library::game_machines; empty: none) is named.
std::vector<ui::MenuItem> machine_menu(const std::string &chosen);
// The consoles of one maker (an index in library::machine_makers()), the
// chosen one marked Here.
std::vector<ui::MenuItem> machines_of(int maker, const std::string &chosen);

// What the menu of the ticked titles depends on.
struct SelectionMenu
{
    int ticked = 0;
    bool tabs = false;           // the player has tabs of their own
    bool shelves = false;        // Games, Homebrew and Media can take one of them at least
    bool all_favourites = false; // every ticked title is a favourite
    bool on_hidden = false;      // the Hidden tab is in view
    bool every_ticked = false;   // every title of the tab is ticked
    bool removable = false;      // one of them at least can be deleted here
};
// What the ticked titles can do together, under a heading that counts them.
std::vector<ui::MenuItem> selection_menu(const SelectionMenu &facts);

} // namespace hui::orion
