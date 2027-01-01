// ORION Media Center - The menus of a title and of the ticked titles: what each offers, and when.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/title_menu.hpp"

#include "core/i18n.hpp"
#include "library/emulators.hpp"
#include "library/game_files.hpp"
#include "library/game_machines.hpp"
#include "orion/removal.hpp"

#include <algorithm>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace hui::orion
{
namespace
{

using namespace menu_tags;

ui::MenuItem item(std::string label, int tag)
{
    ui::MenuItem made;
    made.label = std::move(label);
    made.tag = tag;
    return made;
}

ui::MenuItem danger(std::string label, int tag)
{
    ui::MenuItem made = item(std::move(label), tag);
    made.danger = true;
    return made;
}

ui::MenuItem line()
{
    ui::MenuItem made;
    made.separator = true;
    return made;
}

} // namespace

std::vector<ui::MenuItem> title_menu(const TitleMenu &facts)
{
    std::vector<ui::MenuItem> items;
    ui::MenuItem launch = item(i18n::tr("Launch"), kItemLaunch);
    launch.disabled = facts.launching;
    items.push_back(launch);
    if (facts.can_continue)
        items.push_back(item(i18n::tr("Continue from the last save state"), kItemContinue));
    items.push_back(item(i18n::tr("Details…"), kItemDetails));
    // What the launch scene shows, without the launch: the case open, its
    // disc or cartridge in it.
    if (facts.has_case)
        items.push_back(item(i18n::tr("Open case"), kItemOpenCase));
    items.push_back(line());
    ui::MenuItem favourite =
        item(facts.favourite ? i18n::tr("Remove from Favourites") : i18n::tr("Add to Favourites"),
             kItemFavourite);
    favourite.shortcut = i18n::tr("Square");
    items.push_back(favourite);
    // A game more than one emulator plays: which one, for this game.
    if (facts.play_with)
    {
        ui::MenuItem with = item(i18n::tr("Play with…"), kItemPlayWith);
        with.shortcut = *facts.play_with;
        items.push_back(with);
    }
    items.push_back(
        item(facts.hidden ? i18n::tr("Show this title") : i18n::tr("Hide this title"), kItemHide));
    items.push_back(item(i18n::tr("Rename…"), kItemRename));
    items.push_back(item(i18n::tr("Label…"), kItemLabelMenu));
    // A game rebuilt for the PS5: whose case, disc or cartridge it has.
    if (facts.made_for)
    {
        ui::MenuItem machine = item(i18n::tr("Console…"), kItemMachineMenu);
        machine.shortcut = *facts.made_for;
        items.push_back(machine);
    }
    items.push_back(item(i18n::tr("Choose picture…"), kItemPicture));
    ui::MenuItem other = item(i18n::tr("Find other art…"), kItemFindArt);
    other.shortcut = "SteamGridDB";
    items.push_back(other);
    items.push_back(item(i18n::tr("Find art by name…"), kItemFindArtName));
    if (facts.own_picture)
        items.push_back(item(i18n::tr("Use its own picture"), kItemOwnPicture));
    items.push_back(item(i18n::tr("Choose music…"), kItemMusic));
    if (facts.own_music)
        items.push_back(item(i18n::tr("Use its own music"), kItemOwnMusic));
    if (facts.sharper != TitleMenu::Sharper::none)
        items.push_back(item(facts.sharper == TitleMenu::Sharper::box_art
                                 ? i18n::tr("Download box art again")
                                 : i18n::tr("Download HD picture"),
                             kItemHdArt));
    items.push_back(line());
    // One item, whatever the number of tabs: with an item for each the menu
    // was longer than the screen is tall. It opens them.
    // Without a tab of the player's there are still ORION's own shelves.
    const bool places = facts.tabs || facts.shelves;
    ui::MenuItem move = item(places ? i18n::tr("Move to tab…") : i18n::tr("Move to a new tab…"),
                             places ? kItemMoveMenu : kItemNewTab);
    move.shortcut = facts.placed.value_or("");
    items.push_back(move);
    // A hidden title is on no other tab, so it cannot show on more of them.
    if (facts.tabs && !facts.hidden)
        items.push_back(item(i18n::tr("Also show in…"), kItemCopyMenu));
    items.push_back(item(i18n::tr("Select several…"), kItemSelect));
    if (facts.arrange)
        items.push_back(item(i18n::tr("Move within this tab"), kItemArrange));
    // Full screen has no bar along the bottom to say how it is left.
    if (facts.full_screen)
    {
        ui::MenuItem leave = item(i18n::tr("Leave full screen"), kItemLeaveFullScreen);
        leave.shortcut = i18n::tr("Touchpad");
        items.push_back(leave);
    }
    // On a tab it is shown on as a copy, Remove takes that copy away.
    if (facts.copy_here)
        items.push_back(danger(i18n::trf("Remove from {0}", {*facts.copy_here}), kItemUncopy));
    else if (facts.placed)
        items.push_back(danger(i18n::trf("Remove from {0}", {*facts.placed}), kItemUnplace));
    // Sorting is the picker over the covers and Settings is R3, both in view
    // all the time there: the menu keeps to the title.
    if (facts.removable)
    {
        items.push_back(line());
        items.push_back(danger(i18n::tr("Remove…"), kItemRemove));
    }
    return items;
}

namespace
{

// A title that is one file, which ORION erases itself.
bool is_one_file(const library::Title &title)
{
    return title.is_rom() || title.source == library::Source::payload;
}

} // namespace

bool removable(const library::Title &title, const library::Library &library,
               const std::string &own_id, const FileHere &here)
{
    if (is_one_file(title))
        return !title.path.empty() && here(title.path);
    // An installed app goes through the system's own uninstall; never ORION
    // itself, which is open.
    if (title.source == library::Source::installed && title.id == own_id)
        return false;
    if (title.path.empty() && title.source != library::Source::installed)
        return false;
    for (const library::EmulatorApp &app : library.emulator.apps)
    {
        if (app.title_id == title.id && app.games > 0)
            return false;
    }
    return true;
}

TickedDelete deleted_together(const library::Library &library,
                              const std::unordered_set<std::string> &ticked,
                              const std::string &own_id, const FileHere &here)
{
    std::unordered_multimap<std::string_view, const library::Title *> staying; // games, by file
    for (const library::Title &title : library.titles)
    {
        if (title.is_rom() && ticked.count(title.id) == 0)
            staying.emplace(title.path, &title);
    }
    TickedDelete found;
    for (const library::Title &title : library.titles)
    {
        if (ticked.count(title.id) == 0)
            continue;
        const bool file = is_one_file(title);
        if (!removable(title, library, own_id, here))
        {
            found.away += file ? 1 : 0;
            continue;
        }
        if (!in_own_folder(title, library))
        {
            ++found.shared;
            continue;
        }
        const auto [first, last] = staying.equal_range(title.path);
        if ((!file && title.source != library::Source::installed) ||
            std::any_of(first, last, [&title](const auto &stays)
                        { return library::is_archive_mate(*stays.second, title); }))
        {
            ++found.kept;
            continue;
        }
        found.folders += title.is_rom() && !library::game_folder(title.path).empty() ? 1 : 0;
        found.going.push_back(&title);
    }
    return found;
}

std::vector<ui::MenuItem> remove_menu(const library::Title &title)
{
    if (is_one_file(title))
        return {danger(!title.is_rom() ? i18n::tr("Delete the ELF file…")
                       : library::game_folder(title.path).empty()
                           ? i18n::tr("Delete the game file…")
                           : i18n::tr("Delete the game's folder…"),
                       kItemRemoveRom)};
    if (title.source == library::Source::installed)
        return {danger(i18n::tr("Delete from the console…"), kItemRemoveErase)};
    return {item(i18n::tr("Remove from home screen…"), kItemRemoveHome),
            danger(i18n::tr("Delete from the console…"), kItemRemoveErase)};
}

std::vector<ui::MenuItem> machine_menu(const std::string &chosen)
{
    std::vector<ui::MenuItem> items;
    ui::MenuItem own = item(i18n::tr("Automatic"), kItemMachineOwn);
    own.disabled = chosen.empty();
    own.shortcut = chosen.empty() ? i18n::tr("Here") : "";
    items.push_back(own);
    items.push_back(line());
    const library::GameMachine *now = library::game_machine(chosen);
    const std::vector<std::string_view> makers = library::machine_makers();
    for (std::size_t i = 0; i < makers.size(); ++i)
    {
        ui::MenuItem maker = item(makers[i].empty() ? i18n::tr("Others") : std::string(makers[i]),
                                  kItemMachineMaker + static_cast<int>(i));
        if (now != nullptr && now->maker == makers[i])
            maker.shortcut = now->name;
        items.push_back(maker);
    }
    return items;
}

std::vector<ui::MenuItem> machines_of(int maker, const std::string &chosen)
{
    std::vector<ui::MenuItem> items{item(i18n::tr("Back…"), kItemMachineMenu)};
    const std::vector<std::string_view> makers = library::machine_makers();
    const std::span<const library::GameMachine> machines = library::game_machines();
    for (std::size_t i = 0; i < machines.size(); ++i)
    {
        if (maker < 0 || maker >= static_cast<int>(makers.size()) ||
            machines[i].maker != makers[static_cast<std::size_t>(maker)])
            continue;
        ui::MenuItem machine =
            item(std::string(machines[i].name), kItemMachine + static_cast<int>(i));
        machine.disabled = machines[i].system == chosen;
        machine.shortcut = machine.disabled ? i18n::tr("Here") : "";
        items.push_back(machine);
    }
    return items;
}

std::vector<ui::MenuItem> selection_menu(const SelectionMenu &facts)
{
    // What the ticked titles can do together (issue #30); Move to tab keeps
    // the tabs on a page of their own, as for one title.
    std::vector<ui::MenuItem> items;
    ui::MenuItem heading =
        item(i18n::plural(facts.ticked, "{0} title ticked", "{0} titles ticked"), 0);
    heading.header = true;
    items.push_back(heading);
    const bool places = facts.tabs || facts.shelves;
    items.push_back(item(places ? i18n::tr("Move to tab…") : i18n::tr("Move to a new tab…"),
                         places ? kItemMoveMenu : kItemNewTab));
    if (facts.tabs && !facts.on_hidden)
        items.push_back(item(i18n::tr("Also show in…"), kItemCopyMenu));
    items.push_back(item(facts.all_favourites ? i18n::tr("Remove from Favourites")
                                              : i18n::tr("Add to Favourites"),
                         kItemSelFavourite));
    items.push_back(
        item(facts.on_hidden ? i18n::tr("Show titles") : i18n::tr("Hide titles"), kItemSelHide));
    items.push_back(item(i18n::tr("Label…"), kItemLabelMenu));
    items.push_back(
        item(facts.every_ticked ? i18n::tr("Untick all") : i18n::tr("Tick all in this tab"),
             kItemSelAll));
    items.push_back(line());
    if (facts.removable)
        items.push_back(danger(i18n::tr("Delete…"), kItemSelDelete));
    items.push_back(item(i18n::tr("Stop selecting"), kItemSelectDone));
    return items;
}

} // namespace hui::orion
