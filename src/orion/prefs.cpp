// ORION Media Center - ORION's library preferences: custom tabs, placements, the last tab.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/prefs.hpp"

#include "core/i18n.hpp"
#include "core/save_file.hpp"
#include "core/saver.hpp"
#include "library/game_machines.hpp"
#include "library/drive_games.hpp"
#include "library/json.hpp"
#include "library/library.hpp"
#include "orion/drives.hpp"

#include <algorithm>
#include <iterator>
#include <cerrno>
#include <cmath>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include <sys/stat.h>

namespace hui::orion
{

namespace
{

constexpr std::size_t kMaxName = 24; // bytes
// What is kept of each list, far over what a player makes: a broken file must
// not fill the memory. What is over is gone at the next start, so a limit has
// to leave room for a large collection (every system ORION knows, the games
// of a whole server ticked at once).
constexpr std::size_t kMaxTabs = 128;
constexpr std::size_t kMaxTitles = library::kMostTitles; // in each list of titles
constexpr std::size_t kMaxLabels = 256;  // the player's labels and changed built-in ones
constexpr std::size_t kMaxSystems = 512; // systems, and tabs, with choices of their own
constexpr std::size_t kMaxFolders = 256;

std::string file_of(const std::string &state_dir)
{
    return state_dir + "/library.json";
}

// Trimmed, single-line and short; never cut inside a UTF-8 character. Empty
// for a name of nothing but blanks.
std::string clean_name(std::string_view name, std::size_t most)
{
    std::string out;
    for (char c : name)
        out += c == '\n' || c == '\r' || c == '\t' ? ' ' : c;
    while (!out.empty() && out.front() == ' ')
        out.erase(out.begin());
    while (!out.empty() && out.back() == ' ')
        out.pop_back();
    if (out.size() > most)
    {
        std::size_t end = most;
        while (end > 0 && (static_cast<unsigned char>(out[end]) & 0xc0) == 0x80)
            --end;
        out.resize(end);
    }
    return out;
}

// The same for what the player makes and has to be called something: left
// without a name it gets this one, in the language ORION is in.
std::string made_name(std::string_view name, std::size_t most, std::string_view otherwise)
{
    const std::string kept = clean_name(name, most);
    return kept.empty() ? i18n::tr(otherwise) : kept;
}

// "#rrggbb" for a colour, empty for kOwnColour; and back.
std::string colour_text(std::uint32_t colour)
{
    if (colour == kOwnColour)
        return "";
    char text[8];
    std::snprintf(text, sizeof(text), "#%06x", static_cast<unsigned>(colour & 0xffffffu));
    return text;
}

std::uint32_t colour_of(std::string_view text)
{
    if (text.size() != 7 || text[0] != '#')
        return kOwnColour;
    std::uint32_t value = 0;
    for (const char c : text.substr(1))
    {
        const int digit = std::isdigit(static_cast<unsigned char>(c)) != 0 ? c - '0'
                          : c >= 'a' && c <= 'f'                           ? c - 'a' + 10
                          : c >= 'A' && c <= 'F'                           ? c - 'A' + 10
                                                                           : -1;
        if (digit < 0)
            return kOwnColour;
        value = value * 16u + static_cast<std::uint32_t>(digit);
    }
    return value;
}

bool valid_id(std::string_view id)
{
    return !id.empty() && id.size() <= 16 &&
           std::all_of(id.begin(), id.end(),
                       [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0; });
}

bool valid_title_name(const std::string &name)
{
    return !name.empty() && name.size() <= kMaxTitleName;
}

// How a game is played (library::Player's key).
bool valid_player(const std::string &key)
{
    return !key.empty() && key.size() <= 96;
}

using Titles = std::unordered_set<std::string_view>;

// The titles of a list (which has to outlive this), each once.
Titles each_once(const std::vector<std::string> &ids)
{
    Titles titles;
    titles.reserve(ids.size());
    for (const std::string &id : ids)
    {
        if (library::is_item_id(id))
            titles.insert(id);
    }
    return titles;
}

// A file's {"CUSA00001": "..."}, where ORION can use what is said of a title.
template <typename Valid> library::TitleNotes notes_of(const json::Value &said, Valid valid)
{
    std::vector<library::TitleNotes::Note> notes;
    for (const auto &[title, value] : said.members())
    {
        if (notes.size() >= kMaxTitles)
            break;
        if (std::string text = value.string_or(""); library::is_item_id(title) && valid(text))
            notes.emplace_back(title, std::move(text));
    }
    return library::TitleNotes(std::move(notes));
}

// And back, a line for each title.
std::string notes_text(const library::TitleNotes &notes)
{
    std::string text = "{";
    for (const auto &[title, said] : notes.all())
    {
        text += text.size() == 1 ? "\n" : ",\n";
        text += "    " + json::quote(title) + ": " + json::quote(said);
    }
    return text + (notes.empty() ? "}" : "\n  }");
}

} // namespace

bool LibraryPrefs::add_rom_folder(const std::string &path, const std::string &emulator)
{
    const auto key = [](const std::string &name) { return name.empty() ? "retroarch" : name; };
    if (std::any_of(rom_folders.begin(), rom_folders.end(), [&](const RomFolder &folder)
                    { return folder.path == path && key(folder.emulator) == key(emulator); }))
        return false;
    rom_folders.push_back({path, "", emulator});
    return true;
}

const CustomTab *LibraryPrefs::tab(const std::string &id) const
{
    for (const CustomTab &tab : tabs)
    {
        if (tab.id == id)
            return &tab;
    }
    return nullptr;
}

const CustomTab *LibraryPrefs::placement(const std::string &title) const
{
    const std::string &moved_to = placements.of(title);
    return moved_to.empty() ? nullptr : tab(moved_to);
}

bool is_shelf_key(const std::string &key)
{
    return key == "games" || key == "homebrew" || key == "media";
}

std::string LibraryPrefs::placed_shelf(const std::string &title) const
{
    const std::string &moved_to = placements.of(title);
    return is_shelf_key(moved_to) ? moved_to : std::string();
}

bool LibraryPrefs::place(const std::string &title, const std::string &tab_id)
{
    return place_all({title}, tab_id) > 0;
}

int LibraryPrefs::place_all(const std::vector<std::string> &titles, const std::string &tab_id)
{
    if (tab(tab_id) == nullptr && !is_shelf_key(tab_id))
        return 0;
    // Moved where it was shown already: once is enough.
    const Titles going = each_once(titles);
    std::erase_if(copies,
                  [&](const Placement &p) { return p.tab == tab_id && going.count(p.title) != 0; });
    return placements.set(titles, tab_id);
}

void LibraryPrefs::unplace(const std::string &title)
{
    unplace_all({title});
}

void LibraryPrefs::unplace_all(const std::vector<std::string> &titles)
{
    placements.set(titles, "");
}

bool LibraryPrefs::copy_to(const std::string &title, const std::string &tab_id)
{
    return copy_all_to({title}, tab_id) > 0;
}

int LibraryPrefs::copy_all_to(const std::vector<std::string> &titles, const std::string &tab_id)
{
    if (tab(tab_id) == nullptr)
        return 0;
    Titles going = each_once(titles);
    std::erase_if(going, [&](std::string_view title) { return placements.of(title) == tab_id; });
    for (const Placement &there : copies)
    {
        if (there.tab == tab_id)
            going.erase(there.title);
    }
    int added = 0;
    for (const std::string &title : titles)
    {
        if (copies.size() >= kMaxTitles || going.erase(title) == 0)
            continue;
        copies.push_back({title, tab_id});
        ++added;
    }
    return added;
}

void LibraryPrefs::uncopy(const std::string &title, const std::string &tab_id)
{
    std::erase_if(copies, [&](const Placement &p) { return p.title == title && p.tab == tab_id; });
}

bool LibraryPrefs::copied_to(const std::string &title, const std::string &tab_id) const
{
    return std::any_of(copies.begin(), copies.end(),
                       [&](const Placement &p) { return p.title == title && p.tab == tab_id; });
}

const CustomTab &LibraryPrefs::add_tab(const std::string &name)
{
    int number = 1;
    std::string id;
    do
        id = "t" + std::to_string(number++);
    while (tab(id) != nullptr);
    tabs.push_back({id, made_name(name, kMaxName, "New tab")});
    return tabs.back();
}

bool LibraryPrefs::rename_tab(const std::string &id, const std::string &name)
{
    for (CustomTab &tab : tabs)
    {
        if (tab.id == id)
        {
            tab.name = made_name(name, kMaxName, "New tab");
            return true;
        }
    }
    return false;
}

bool LibraryPrefs::remove_tab(const std::string &id)
{
    const auto found =
        std::find_if(tabs.begin(), tabs.end(), [&](const CustomTab &t) { return t.id == id; });
    if (found == tabs.end())
        return false;
    tabs.erase(found);
    placements.drop(id);
    std::erase_if(copies, [&](const Placement &p) { return p.tab == id; });
    if (last_tab == "tab:" + id)
        last_tab = "all";
    return true;
}

std::vector<std::string> LibraryPrefs::ordered_tabs(const std::vector<std::string> &tabs) const
{
    std::vector<std::string> out;
    for (const std::string &key : tab_order)
    {
        if (std::find(tabs.begin(), tabs.end(), key) != tabs.end() &&
            std::find(out.begin(), out.end(), key) == out.end())
            out.push_back(key);
    }
    // A tab the order does not name (new since) goes after its neighbour.
    for (std::size_t i = 0; i < tabs.size(); ++i)
    {
        if (std::find(out.begin(), out.end(), tabs[i]) != out.end())
            continue;
        auto at = out.begin();
        for (std::size_t before = i; before > 0; --before)
        {
            const auto found = std::find(out.begin(), out.end(), tabs[before - 1]);
            if (found != out.end())
            {
                at = found + 1;
                break;
            }
        }
        out.insert(at, tabs[i]);
    }
    return out;
}

const std::vector<std::string> *LibraryPrefs::title_order(const std::string &tab) const
{
    for (const auto &[key, ids] : title_orders)
    {
        if (key == tab)
            return &ids;
    }
    return nullptr;
}

void LibraryPrefs::set_title_order(const std::string &tab, std::vector<std::string> ids)
{
    std::erase_if(ids, [](const std::string &id) { return !library::is_item_id(id); });
    if (ids.size() > kMaxTitles)
        ids.resize(kMaxTitles);
    std::erase_if(title_orders, [&](const auto &entry) { return entry.first == tab; });
    if (!ids.empty() && !tab.empty() && tab.size() <= 120 && title_orders.size() < kMaxSystems)
        title_orders.emplace_back(tab, std::move(ids));
}

bool LibraryPrefs::move_tab_key(const std::string &key, int direction,
                                const std::vector<std::string> &tabs)
{
    std::vector<std::string> order = ordered_tabs(tabs);
    const auto found = std::find(order.begin(), order.end(), key);
    if (found == order.end())
        return false;
    const std::size_t i = static_cast<std::size_t>(found - order.begin());
    // Past the next tab the same bar shows: hidden ones between take no
    // place there, and neither do tabs on another row (a sub-tab is not a
    // neighbour of the tabs on the bar, issue #25), so stepping over only one
    // of them looked like no move at all. A sub-tab stops at its row's ends.
    const std::string parent = tab_parent(key);
    std::size_t j = i;
    do
    {
        if (direction < 0 ? j == 0 : j + 1 >= order.size())
            return false;
        j = direction < 0 ? j - 1 : j + 1;
    } while (tab_hidden(order[j]) || tab_parent(order[j]) != parent);
    std::string moving = std::move(order[i]);
    order.erase(order.begin() + static_cast<std::ptrdiff_t>(i));
    // Left: before that tab; right: after it, which the erase moved down one.
    order.insert(order.begin() + static_cast<std::ptrdiff_t>(j), std::move(moving));
    tab_order = std::move(order);
    return true;
}

bool LibraryPrefs::move_tab(const std::string &id, int direction)
{
    for (std::size_t i = 0; i < tabs.size(); ++i)
    {
        if (tabs[i].id != id)
            continue;
        const std::size_t other = i + static_cast<std::size_t>(direction);
        if ((direction < 0 && i == 0) || other >= tabs.size())
            return false;
        std::swap(tabs[i], tabs[other]);
        return true;
    }
    return false;
}

namespace
{

SystemPref &system_pref(std::vector<SystemPref> &systems, const std::string &system)
{
    for (SystemPref &pref : systems)
    {
        if (pref.system == system)
            return pref;
    }
    systems.push_back({system, true, ""});
    return systems.back();
}

// A system that is on, with the core that comes first, is as one not listed.
void drop_plain(std::vector<SystemPref> &systems)
{
    std::erase_if(systems,
                  [](const SystemPref &pref) { return pref.enabled && pref.core.empty(); });
}

} // namespace

bool LibraryPrefs::system_enabled(const std::string &system) const
{
    for (const SystemPref &pref : systems)
    {
        if (pref.system == system)
            return pref.enabled;
    }
    return true;
}

std::string LibraryPrefs::system_core(const std::string &system) const
{
    for (const SystemPref &pref : systems)
    {
        if (pref.system == system)
            return pref.core;
    }
    return "";
}

void LibraryPrefs::set_system_enabled(const std::string &system, bool enabled)
{
    system_pref(systems, system).enabled = enabled;
    drop_plain(systems);
}

void LibraryPrefs::set_system_core(const std::string &system, const std::string &core)
{
    system_pref(systems, system).core = core;
    drop_plain(systems);
}

const char *cover_shape_key(CoverShape shape)
{
    switch (shape)
    {
    case CoverShape::square:
        return "square";
    case CoverShape::portrait:
        return "portrait";
    case CoverShape::landscape:
        return "landscape";
    default:
        return "auto";
    }
}

CoverShape cover_shape_of(std::string_view key)
{
    if (key == "square")
        return CoverShape::square;
    if (key == "portrait")
        return CoverShape::portrait;
    if (key == "landscape")
        return CoverShape::landscape;
    return CoverShape::automatic;
}

namespace
{

template <std::size_t N> bool known(const char *const (&keys)[N], const std::string &key)
{
    return std::find(std::begin(keys), std::end(keys), key) != std::end(keys);
}
bool known_view(const std::string &view)
{
    return known(kViewKeys, view);
}

const TabPrefs *find_tab_prefs(const std::vector<TabPrefs> &all, const std::string &tab)
{
    for (const TabPrefs &entry : all)
    {
        if (entry.tab == tab)
            return &entry;
    }
    return nullptr;
}

// Changes one tab's entry, adding it when needed and dropping it once it
// says nothing the defaults do not.
template <typename Edit>
void edit_tab_prefs(std::vector<TabPrefs> &all, const std::string &tab, Edit edit)
{
    if (tab.empty() || tab.size() > 96)
        return;
    auto at = std::find_if(all.begin(), all.end(), [&](const TabPrefs &e) { return e.tab == tab; });
    if (at == all.end())
    {
        if (all.size() >= kMaxSystems)
            return;
        TabPrefs fresh;
        fresh.tab = tab;
        all.push_back(fresh);
        at = all.end() - 1;
    }
    edit(*at);
    if (at->theme.empty() && at->cover == CoverShape::automatic && at->sort.empty() &&
        at->view.empty() && !at->hidden && at->name.empty() && at->label.empty() &&
        at->parent.empty())
        all.erase(at);
}

} // namespace

std::string LibraryPrefs::tab_theme(const std::string &tab) const
{
    const TabPrefs *entry = find_tab_prefs(tab_prefs, tab);
    return entry != nullptr ? entry->theme : std::string();
}

void LibraryPrefs::set_tab_theme(const std::string &tab, const std::string &theme)
{
    edit_tab_prefs(tab_prefs, tab, [&](TabPrefs &e) { e.theme = theme.size() <= 40 ? theme : ""; });
}

CoverShape LibraryPrefs::tab_cover(const std::string &tab) const
{
    const TabPrefs *entry = find_tab_prefs(tab_prefs, tab);
    return entry != nullptr ? entry->cover : CoverShape::automatic;
}

void LibraryPrefs::set_tab_cover(const std::string &tab, CoverShape cover)
{
    edit_tab_prefs(tab_prefs, tab, [&](TabPrefs &e) { e.cover = cover; });
}

std::string LibraryPrefs::tab_sort(const std::string &tab) const
{
    const TabPrefs *entry = find_tab_prefs(tab_prefs, tab);
    return entry != nullptr ? entry->sort : std::string();
}

void LibraryPrefs::set_tab_sort(const std::string &tab, const std::string &sort)
{
    edit_tab_prefs(tab_prefs, tab, [&](TabPrefs &e) { e.sort = sort.size() <= 24 ? sort : ""; });
}

std::string LibraryPrefs::tab_view(const std::string &tab) const
{
    const TabPrefs *entry = find_tab_prefs(tab_prefs, tab);
    return entry != nullptr ? entry->view : std::string();
}

void LibraryPrefs::set_tab_view(const std::string &tab, const std::string &view)
{
    edit_tab_prefs(tab_prefs, tab, [&](TabPrefs &e) { e.view = known_view(view) ? view : ""; });
}

bool LibraryPrefs::tab_hidden(const std::string &tab) const
{
    if (tab == kHiddenTabKey)
        return !hidden_tab_shown;
    const TabPrefs *entry = find_tab_prefs(tab_prefs, tab);
    return entry != nullptr && entry->hidden;
}

void LibraryPrefs::set_tab_hidden(const std::string &tab, bool hidden)
{
    if (tab == kHiddenTabKey)
    {
        hidden_tab_shown = !hidden;
        return;
    }
    edit_tab_prefs(tab_prefs, tab, [&](TabPrefs &e) { e.hidden = hidden; });
}

std::string LibraryPrefs::tab_name(const std::string &tab) const
{
    const TabPrefs *entry = find_tab_prefs(tab_prefs, tab);
    return entry != nullptr ? entry->name : std::string();
}

void LibraryPrefs::set_tab_name(const std::string &tab, const std::string &name)
{
    std::string clean;
    for (const char c : name)
        clean += c == '\n' || c == '\r' || c == '\t' ? ' ' : c;
    while (!clean.empty() && clean.back() == ' ')
        clean.pop_back();
    while (!clean.empty() && clean.front() == ' ')
        clean.erase(clean.begin());
    if (clean.size() > kMaxTitleName)
        clean.clear();
    edit_tab_prefs(tab_prefs, tab, [&](TabPrefs &e) { e.name = clean; });
}

std::string LibraryPrefs::tab_label(const std::string &tab) const
{
    const TabPrefs *entry = find_tab_prefs(tab_prefs, tab);
    return entry != nullptr ? entry->label : std::string();
}

void LibraryPrefs::set_tab_label(const std::string &tab, const std::string &label)
{
    const std::string kept = valid_label_id(label) ? label : std::string();
    edit_tab_prefs(tab_prefs, tab, [&](TabPrefs &e) { e.label = kept; });
}

bool LibraryPrefs::full_screen_row(const std::string &tab) const
{
    if (full_screen_layout == "auto")
        return tab == "emulators" || tab.starts_with("sys:");
    return full_screen_layout == "row";
}

std::string LibraryPrefs::tab_parent(const std::string &tab) const
{
    const TabPrefs *entry = find_tab_prefs(tab_prefs, tab);
    return entry != nullptr ? entry->parent : std::string();
}

bool LibraryPrefs::can_hold_tabs(const std::string &tab)
{
    return !tab.empty() && tab != "all" && tab != "emulators" && tab != kHiddenTabKey &&
           tab.rfind("sys:", 0) != 0;
}

bool LibraryPrefs::set_tab_parent(const std::string &tab, const std::string &parent)
{
    if (!parent.empty())
    {
        if (parent == tab || !can_hold_tabs(parent) || !can_hold_tabs(tab) ||
            !tab_parent(parent).empty())
            return false;
        for (const TabPrefs &entry : tab_prefs)
        {
            if (entry.parent == tab)
                return false; // it holds tabs itself
        }
    }
    edit_tab_prefs(tab_prefs, tab, [&](TabPrefs &e) { e.parent = parent; });
    return true;
}

bool LibraryPrefs::valid_label_id(const std::string &id) const
{
    if (const Label *own = label(id); own != nullptr && own->custom)
        return true;
    if (id.empty() || id.size() > 24)
        return false;
    return std::all_of(id.begin(), id.end(),
                       [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); });
}

std::string LibraryPrefs::game_player(const std::string &id) const
{
    return game_players.of(id);
}

std::string LibraryPrefs::title_name(const std::string &id) const
{
    return title_names.of(id);
}

const Label *LibraryPrefs::label(const std::string &id) const
{
    for (const Label &entry : labels)
    {
        if (entry.id == id)
            return &entry;
    }
    return nullptr;
}

void LibraryPrefs::set_label(const Label &label)
{
    if (!valid_id(label.id))
        return;
    Label kept = label;
    if (kept.custom)
        kept.text = made_name(kept.text, kMaxLabelText, "New label");
    else
        kept.text = clean_name(kept.text, kMaxLabelText);
    for (Label &entry : labels)
    {
        if (entry.id != kept.id)
            continue;
        if (!entry.custom && kept.text.empty() && kept.fill == kOwnColour && kept.ink == kOwnColour)
            std::erase_if(labels, [&](const Label &e) { return e.id == kept.id; });
        else
        {
            kept.custom = entry.custom;
            entry = kept;
        }
        return;
    }
    if ((kept.custom || !kept.text.empty() || kept.fill != kOwnColour || kept.ink != kOwnColour) &&
        labels.size() < kMaxLabels)
        labels.push_back(kept);
}

const Label &LibraryPrefs::add_label(const std::string &text, std::uint32_t fill, std::uint32_t ink)
{
    int number = 1;
    std::string id;
    do
        id = "l" + std::to_string(number++);
    while (label(id) != nullptr);
    Label made;
    made.id = id;
    made.text = made_name(text, kMaxLabelText, "New label");
    made.fill = fill;
    made.ink = ink;
    made.custom = true;
    labels.push_back(made);
    return labels.back();
}

bool LibraryPrefs::remove_label(const std::string &id)
{
    const Label *found = label(id);
    if (found == nullptr || !found->custom)
        return false;
    std::erase_if(labels, [&](const Label &entry) { return entry.id == id; });
    title_labels.drop(id);
    for (const TabPrefs &entry : std::vector<TabPrefs>(tab_prefs))
    {
        if (entry.label == id)
            set_tab_label(entry.tab, "");
    }
    return true;
}

std::string LibraryPrefs::title_label(const std::string &id) const
{
    return title_labels.of(id);
}

void LibraryPrefs::set_title_label(const std::string &id, const std::string &label_id)
{
    label_all({id}, label_id);
}

void LibraryPrefs::label_all(const std::vector<std::string> &titles, const std::string &label_id)
{
    title_labels.set(titles, valid_label_id(label_id) ? label_id : std::string());
}

void LibraryPrefs::set_title_name(const std::string &id, const std::string &name)
{
    title_names.set({id}, valid_title_name(name) ? name : std::string());
}

void LibraryPrefs::set_title_system(const std::string &id, const std::string &system)
{
    title_systems.set({id}, library::game_machine(system) != nullptr ? system : std::string());
}

void LibraryPrefs::set_game_player(const std::string &id, const std::string &key)
{
    game_players.set({id}, valid_player(key) ? key : std::string());
}

bool LibraryPrefs::title_hidden(const std::string &id) const
{
    return hidden_titles.has(id);
}

bool LibraryPrefs::set_title_hidden(const std::string &id, bool hidden)
{
    return hide_titles({id}, hidden) > 0;
}

int LibraryPrefs::hide_titles(const std::vector<std::string> &ids, bool hidden)
{
    return hidden_titles.set(ids, hidden);
}

bool valid_art_dir(std::string_view path, std::string_view drives_root)
{
    if (path.rfind(drives_root, 0) != 0)
        return false;
    path.remove_prefix(drives_root.size());
    if (path.size() < 7 || path.size() > 160 ||
        (path.rfind("/data/", 0) != 0 && path.rfind("/mnt/", 0) != 0) || save::goes_up(path) ||
        path.back() == '/')
        return false;
    return std::none_of(path.begin(), path.end(),
                        [](char c) { return static_cast<unsigned char>(c) < 0x20 || c == '\\'; });
}

std::string art_dir_folder(const std::string &art_dir, const std::string &state_dir,
                           const std::string &drives_root)
{
    if (!valid_art_dir(art_dir, drives_root))
        return state_dir + "/art";
    // A drive with nothing on it looks like a slot with no drive. The launch
    // helper can tell: those it saw when it was last asked.
    std::optional<std::vector<Drive>> seen;
    const auto has_drive = [&](const std::string &slot)
    {
        if (!seen)
            seen = drives_seen(state_dir);
        return std::any_of(seen->begin(), seen->end(),
                           [&](const Drive &drive) { return drives_root + drive.path == slot; });
    };
    return library::drive_folder(art_dir, has_drive, drives_root + "/mnt");
}

const std::string &art_dir_in_use(const LibraryPrefs &prefs, const std::string &state_dir,
                                  const std::string &drives_root)
{
    struct stat info = {};
    if (prefs.art_from &&
        ::stat(art_dir_folder(*prefs.art_from, state_dir, drives_root).c_str(), &info) == 0 &&
        S_ISDIR(info.st_mode))
        return *prefs.art_from;
    return prefs.art_dir;
}

std::string chosen_art_folder(const LibraryPrefs &prefs, const std::string &state_dir,
                              const std::string &drives_root)
{
    return art_dir_folder(prefs.art_dir, state_dir, drives_root);
}

std::string art_folder(const LibraryPrefs &prefs, const std::string &state_dir,
                       const std::string &drives_root)
{
    return art_dir_folder(art_dir_in_use(prefs, state_dir, drives_root), state_dir, drives_root);
}

std::string art_place_dir(int place, const std::string &drives_root)
{
    constexpr const char *kPaths[] = {"", "/mnt/usb0/ORION/art", "/mnt/ext0/ORION/art"};
    return place > 0 && place < kArtPlaceCount ? drives_root + kPaths[place] : std::string();
}

int art_place(const std::string &art_dir, const std::string &drives_root)
{
    int place = 0;
    while (place < kArtPlaceCount && art_dir != art_place_dir(place, drives_root))
        ++place;
    return place;
}

std::vector<library::GameFolder> game_folders(const LibraryPrefs &prefs)
{
    std::vector<library::GameFolder> folders;
    folders.reserve(prefs.rom_folders.size());
    for (const RomFolder &folder : prefs.rom_folders)
        folders.push_back({folder.path, folder.system, folder.emulator});
    return folders;
}

LibraryPrefs load_prefs(const std::string &state_dir, const std::string &drives_root)
{
    LibraryPrefs prefs;
    std::string text;
    json::Value root;
    if (state_dir.empty() || !save::read_file(file_of(state_dir), &text, kMaxPrefsFile) ||
        !json::parse(text, &root) || !root.is_object())
        return prefs;

    for (const json::Value &value : root["tabs"].elements())
    {
        const std::string id = value["id"].string_or("");
        if (valid_id(id) && prefs.tab(id) == nullptr && prefs.tabs.size() < kMaxTabs)
            prefs.tabs.push_back({id, made_name(value["name"].string_or(""), kMaxName, "New tab")});
    }
    prefs.placements = notes_of(root["placements"], [&](const std::string &tab)
                                { return prefs.tab(tab) != nullptr || is_shelf_key(tab); });
    std::unordered_map<std::string, std::vector<std::string>> shown; // by tab
    for (const json::Value &value : root["copies"].elements())
        shown[value["tab"].string_or("")].push_back(value["title"].string_or(""));
    for (const CustomTab &tab : prefs.tabs)
        prefs.copy_all_to(shown[tab.id], tab.id);
    for (const json::Value &value : root["tab_order"].elements())
    {
        const std::string key = value.string_or("");
        if (!key.empty() && key.size() <= 96 && prefs.tab_order.size() < 2 * kMaxSystems)
            prefs.tab_order.push_back(key);
    }
    std::vector<std::string> hidden;
    for (const json::Value &value : root["hidden_titles"].elements())
        hidden.push_back(value.string_or(""));
    prefs.hide_titles(hidden, true);
    prefs.game_players = notes_of(root["game_players"], valid_player);
    prefs.title_names = notes_of(root["title_names"], valid_title_name);
    prefs.title_systems = notes_of(root["title_systems"], [](const std::string &system)
                                   { return library::game_machine(system) != nullptr; });
    for (const json::Value &value : root["labels"].elements())
    {
        Label entry;
        entry.id = value["id"].string_or("");
        entry.text = value["text"].string_or("");
        entry.fill = colour_of(value["fill"].string_or(""));
        entry.ink = colour_of(value["ink"].string_or(""));
        entry.custom = value["custom"].bool_or(false);
        if (prefs.label(entry.id) == nullptr)
            prefs.set_label(entry);
    }
    prefs.title_labels = notes_of(root["title_labels"], [&](const std::string &label)
                                  { return prefs.valid_label_id(label); });
    for (const auto &member : root["title_orders"].members())
    {
        std::vector<std::string> ids;
        for (const json::Value &id : member.second.elements())
            ids.push_back(id.string_or(""));
        prefs.set_title_order(member.first, std::move(ids));
    }

    for (const auto &member : root["systems"].members())
    {
        if (member.first.empty() || member.first.size() > 80 || prefs.systems.size() >= kMaxSystems)
            continue;
        SystemPref pref;
        pref.system = member.first;
        pref.enabled = member.second["enabled"].bool_or(true);
        const std::string core = member.second["core"].string_or("");
        // A core is a file name in RetroArch's cores folder, nothing more.
        if (core.find('/') == std::string::npos && core.size() <= 64)
            pref.core = core;
        prefs.systems.push_back(std::move(pref));
    }
    for (const auto &member : root["tab_themes"].members())
        prefs.set_tab_theme(member.first, member.second.string_or(""));
    for (const auto &member : root["tab_settings"].members())
    {
        const json::Value &value = member.second;
        prefs.set_tab_theme(member.first, value["theme"].string_or(""));
        prefs.set_tab_cover(member.first, cover_shape_of(value["cover"].string_or("")));
        prefs.set_tab_sort(member.first, value["sort"].string_or(""));
        prefs.set_tab_view(member.first, value["view"].string_or(""));
        prefs.set_tab_hidden(member.first, value["hidden"].bool_or(false));
        prefs.set_tab_name(member.first, value["name"].string_or(""));
        prefs.set_tab_label(member.first, value["label"].string_or(""));
    }
    // Parents after every tab's settings, so the one-level rule sees them all.
    for (const auto &member : root["tab_settings"].members())
        prefs.set_tab_parent(member.first, member.second["parent"].string_or(""));
    prefs.last_tab = root["last_tab"].string_or(prefs.last_tab);
    prefs.sort = root["sort"].string_or(prefs.sort);
    if (const std::string view = root["view"].string_or(""); known_view(view))
        prefs.view = view;
    prefs.full_screen = root["full_screen"].bool_or(prefs.full_screen);
    if (const std::string layout = root["full_screen_layout"].string_or("");
        known(kFullLayoutKeys, layout))
        prefs.full_screen_layout = layout;
    prefs.reopen_last_tab = root["reopen_last_tab"].bool_or(prefs.reopen_last_tab);
    prefs.group_systems = root["group_systems"].bool_or(prefs.group_systems);
    prefs.continue_row = root["continue_row"].bool_or(prefs.continue_row);
    prefs.case_pictures = root["case_pictures"].bool_or(prefs.case_pictures);
    prefs.square_covers = root["square_covers"].bool_or(prefs.square_covers);
    prefs.cases_3d = root["cases_3d"].bool_or(prefs.cases_3d);
    prefs.case_backs = root["case_backs"].bool_or(prefs.case_backs);
    prefs.launch_animation = root["launch_animation"].bool_or(prefs.launch_animation);
    prefs.ask_player = root["ask_player"].bool_or(prefs.ask_player);
    prefs.setup_done = root["setup_done"].bool_or(prefs.setup_done);
    prefs.autostart = root["autostart"].bool_or(prefs.autostart);
    prefs.reopen_after_rest = root["reopen_after_rest"].bool_or(prefs.reopen_after_rest);
    prefs.hidden_tab_shown = root["hidden_tab_shown"].bool_or(prefs.hidden_tab_shown);
    prefs.title_music = root["title_music"].bool_or(prefs.title_music);
    prefs.every_version = root["every_version"].bool_or(prefs.every_version);
    if (const std::string show = root["romm_show"].string_or("");
        show == "missing" || show == "off")
        prefs.romm_show = show; // "all", from before, reads as "missing"
    if (const std::string seen = root["whats_new_seen"].string_or(""); seen.size() <= 32)
        prefs.whats_new_seen = seen;
    if (const std::string language = root["language"].string_or("");
        language.size() <= 16 &&
        std::all_of(language.begin(), language.end(),
                    [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '-'; }))
        prefs.language = language;
    prefs.moved_leave_shelf = root["moved_leave_shelf"].bool_or(prefs.moved_leave_shelf);
    prefs.auto_art = root["auto_art"].bool_or(prefs.auto_art);
    prefs.return_on_close = root["return_on_close"].bool_or(prefs.return_on_close);
    prefs.check_updates = root["check_updates"].bool_or(prefs.check_updates);
    prefs.auto_update = root["auto_update"].bool_or(prefs.auto_update);
    prefs.game_backgrounds = root["game_backgrounds"].bool_or(prefs.game_backgrounds);
    prefs.blurred_covers = root["blurred_covers"].bool_or(prefs.blurred_covers);
    prefs.background_strength = std::clamp(
        static_cast<float>(root["background_strength"].number_or(prefs.background_strength)), 0.2f,
        1.0f);
    if (const std::string effect = root["picture_effect"].string_or("");
        std::find(std::begin(kPictureEffects), std::end(kPictureEffects), effect) !=
        std::end(kPictureEffects))
        prefs.picture_effect = effect;
    prefs.christmas = root["christmas"].bool_or(prefs.christmas);
    for (const json::Value &value : root["rom_folders"].elements())
    {
        RomFolder folder;
        folder.path = value["path"].string_or("");
        folder.system = value["system"].string_or("");
        folder.emulator = value["emulator"].string_or("");
        if (valid_art_dir(folder.path, drives_root) && folder.system.size() <= 80 &&
            folder.emulator.size() <= 16 && prefs.rom_folders.size() < kMaxFolders)
            prefs.rom_folders.push_back(std::move(folder));
    }
    const std::string art_dir = root["art_dir"].string_or("");
    if (valid_art_dir(art_dir, drives_root))
        prefs.art_dir = art_dir;
    if (const std::string from = root["art_from"].string_or("-");
        from != prefs.art_dir && (from.empty() || valid_art_dir(from, drives_root)))
        prefs.art_from = from;
    return prefs;
}

std::string prefs_text(const LibraryPrefs &prefs)
{
    std::string text = "{\n";
    text += "  \"last_tab\": " + json::quote(prefs.last_tab) + ",\n";
    text += "  \"sort\": " + json::quote(prefs.sort) + ",\n";
    text += "  \"view\": " + json::quote(prefs.view) + ",\n";
    text += std::string("  \"full_screen\": ") + (prefs.full_screen ? "true" : "false") + ",\n";
    text += "  \"full_screen_layout\": " + json::quote(prefs.full_screen_layout) + ",\n";
    text +=
        std::string("  \"reopen_last_tab\": ") + (prefs.reopen_last_tab ? "true" : "false") + ",\n";
    text += std::string("  \"group_systems\": ") + (prefs.group_systems ? "true" : "false") + ",\n";
    text += std::string("  \"continue_row\": ") + (prefs.continue_row ? "true" : "false") + ",\n";
    text += std::string("  \"case_pictures\": ") + (prefs.case_pictures ? "true" : "false") + ",\n";
    text += std::string("  \"cases_3d\": ") + (prefs.cases_3d ? "true" : "false") + ",\n";
    text += std::string("  \"case_backs\": ") + (prefs.case_backs ? "true" : "false") + ",\n";
    text += std::string("  \"launch_animation\": ") + (prefs.launch_animation ? "true" : "false") +
            ",\n";
    text += std::string("  \"square_covers\": ") + (prefs.square_covers ? "true" : "false") + ",\n";
    text += std::string("  \"ask_player\": ") + (prefs.ask_player ? "true" : "false") + ",\n";
    text += std::string("  \"setup_done\": ") + (prefs.setup_done ? "true" : "false") + ",\n";
    text += std::string("  \"autostart\": ") + (prefs.autostart ? "true" : "false") + ",\n";
    text += std::string("  \"title_music\": ") + (prefs.title_music ? "true" : "false") + ",\n";
    text += std::string("  \"reopen_after_rest\": ") +
            (prefs.reopen_after_rest ? "true" : "false") + ",\n";
    text += std::string("  \"hidden_tab_shown\": ") + (prefs.hidden_tab_shown ? "true" : "false") +
            ",\n";
    text += std::string("  \"every_version\": ") + (prefs.every_version ? "true" : "false") + ",\n";
    text += "  \"romm_show\": " + json::quote(prefs.romm_show) + ",\n";
    text += "  \"language\": " + json::quote(prefs.language) + ",\n";
    text += "  \"whats_new_seen\": " + json::quote(prefs.whats_new_seen) + ",\n";
    text += std::string("  \"moved_leave_shelf\": ") +
            (prefs.moved_leave_shelf ? "true" : "false") + ",\n";
    text += std::string("  \"auto_art\": ") + (prefs.auto_art ? "true" : "false") + ",\n";
    text +=
        std::string("  \"return_on_close\": ") + (prefs.return_on_close ? "true" : "false") + ",\n";
    text += std::string("  \"check_updates\": ") + (prefs.check_updates ? "true" : "false") + ",\n";
    text += std::string("  \"auto_update\": ") + (prefs.auto_update ? "true" : "false") + ",\n";
    text += std::string("  \"game_backgrounds\": ") + (prefs.game_backgrounds ? "true" : "false") +
            ",\n";
    text +=
        std::string("  \"blurred_covers\": ") + (prefs.blurred_covers ? "true" : "false") + ",\n";
    text += "  \"background_strength\": " +
            std::to_string(static_cast<double>(std::lround(prefs.background_strength * 100.0f)) /
                           100.0) +
            ",\n";
    text += "  \"picture_effect\": " + json::quote(prefs.picture_effect) + ",\n";
    text += std::string("  \"christmas\": ") + (prefs.christmas ? "true" : "false") + ",\n";
    text += "  \"art_dir\": " + json::quote(prefs.art_dir) + ",\n";
    if (prefs.art_from)
        text += "  \"art_from\": " + json::quote(*prefs.art_from) + ",\n";
    text += "  \"rom_folders\": [";
    for (std::size_t i = 0; i < prefs.rom_folders.size(); ++i)
    {
        text += i == 0 ? "\n" : ",\n";
        text += "    {\"path\": " + json::quote(prefs.rom_folders[i].path) +
                ", \"system\": " + json::quote(prefs.rom_folders[i].system) +
                ", \"emulator\": " + json::quote(prefs.rom_folders[i].emulator) + "}";
    }
    text += prefs.rom_folders.empty() ? "],\n" : "\n  ],\n";
    text += "  \"tabs\": [";
    for (std::size_t i = 0; i < prefs.tabs.size(); ++i)
    {
        text += i == 0 ? "\n" : ",\n";
        text += "    {\"id\": " + json::quote(prefs.tabs[i].id) +
                ", \"name\": " + json::quote(prefs.tabs[i].name) + "}";
    }
    text += prefs.tabs.empty() ? "],\n" : "\n  ],\n";
    text += "  \"placements\": " + notes_text(prefs.placements) + ",\n";
    text += "  \"copies\": [";
    for (std::size_t i = 0; i < prefs.copies.size(); ++i)
    {
        text += i == 0 ? "\n" : ",\n";
        text += "    {\"title\": " + json::quote(prefs.copies[i].title) +
                ", \"tab\": " + json::quote(prefs.copies[i].tab) + "}";
    }
    text += prefs.copies.empty() ? "],\n" : "\n  ],\n";
    text += "  \"tab_order\": [";
    for (std::size_t i = 0; i < prefs.tab_order.size(); ++i)
        text += (i == 0 ? "" : ", ") + json::quote(prefs.tab_order[i]);
    text += "],\n";
    text += "  \"hidden_titles\": [";
    const std::vector<std::string> &hidden = prefs.hidden_titles.ids();
    for (std::size_t i = 0; i < hidden.size(); ++i)
        text += (i == 0 ? "" : ", ") + json::quote(hidden[i]);
    text += "],\n";
    text += "  \"game_players\": " + notes_text(prefs.game_players) + ",\n";
    text += "  \"title_names\": " + notes_text(prefs.title_names) + ",\n";
    text += "  \"title_systems\": " + notes_text(prefs.title_systems) + ",\n";
    text += "  \"labels\": [";
    for (std::size_t i = 0; i < prefs.labels.size(); ++i)
    {
        const Label &entry = prefs.labels[i];
        text += std::string(i == 0 ? "\n" : ",\n") + "    {\"id\": " + json::quote(entry.id) +
                ", \"text\": " + json::quote(entry.text) +
                ", \"fill\": " + json::quote(colour_text(entry.fill)) +
                ", \"ink\": " + json::quote(colour_text(entry.ink)) +
                ", \"custom\": " + (entry.custom ? "true" : "false") + "}";
    }
    text += prefs.labels.empty() ? "],\n" : "\n  ],\n";
    text += "  \"title_labels\": " + notes_text(prefs.title_labels) + ",\n";
    text += "  \"title_orders\": {";
    for (std::size_t i = 0; i < prefs.title_orders.size(); ++i)
    {
        text += std::string(i == 0 ? "\n" : ",\n") + "    " +
                json::quote(prefs.title_orders[i].first) + ": [";
        const std::vector<std::string> &ids = prefs.title_orders[i].second;
        for (std::size_t j = 0; j < ids.size(); ++j)
            text += (j == 0 ? "" : ", ") + json::quote(ids[j]);
        text += "]";
    }
    text += prefs.title_orders.empty() ? "},\n" : "\n  },\n";
    text += "  \"systems\": {";
    for (std::size_t i = 0; i < prefs.systems.size(); ++i)
    {
        const SystemPref &pref = prefs.systems[i];
        text += i == 0 ? "\n" : ",\n";
        text += "    " + json::quote(pref.system) +
                ": {\"enabled\": " + (pref.enabled ? "true" : "false") +
                ", \"core\": " + json::quote(pref.core) + "}";
    }
    text += prefs.systems.empty() ? "},\n" : "\n  },\n";
    text += "  \"tab_settings\": {";
    for (std::size_t i = 0; i < prefs.tab_prefs.size(); ++i)
    {
        const TabPrefs &entry = prefs.tab_prefs[i];
        text += i == 0 ? "\n" : ",\n";
        text +=
            "    " + json::quote(entry.tab) + ": {\"theme\": " + json::quote(entry.theme) +
            ", \"cover\": " + json::quote(cover_shape_key(entry.cover)) +
            ", \"sort\": " + json::quote(entry.sort) + ", \"view\": " + json::quote(entry.view) +
            ", \"hidden\": " + (entry.hidden ? "true" : "false") +
            ", \"name\": " + json::quote(entry.name) + ", \"label\": " + json::quote(entry.label) +
            ", \"parent\": " + json::quote(entry.parent) + "}";
    }
    text += prefs.tab_prefs.empty() ? "}\n}\n" : "\n  }\n}\n";
    return text;
}

bool save_prefs(const std::string &state_dir, const LibraryPrefs &prefs)
{
    const std::string text = prefs_text(prefs);
    return !state_dir.empty() && text.size() <= kMaxPrefsFile &&
           save::ensure_directory(state_dir) && save::write_soon(file_of(state_dir), text).empty();
}

std::vector<std::string> keep_unread(const std::string &state_dir)
{
    std::vector<std::string> names;
    if (state_dir.empty())
        return names;
    constexpr std::size_t kMost = 4 * kMaxPrefsFile;
    for (const char *name : {"library.json", "theme.json", "favourites.json", "shares.json"})
    {
        const std::string file = state_dir + "/" + name;
        const std::string aside = file + ".unread";
        std::string text;
        json::Value root;
        errno = 0;
        if (!save::read_file(file, &text, kMost))
        {
            // There, but closed to ORION or far too large to copy: it moves
            // as it is. (Not after any other fault, which may be over soon.)
            const bool shut = errno == EACCES || errno == EPERM;
            struct stat info = {};
            if (::stat(file.c_str(), &info) == 0 && S_ISREG(info.st_mode) &&
                (shut || static_cast<std::uint64_t>(info.st_size) > kMost) &&
                std::rename(file.c_str(), aside.c_str()) == 0)
                names.emplace_back(name);
            continue;
        }
        if (text.empty() ||
            (text.size() <= kMaxPrefsFile && json::parse(text, &root) && root.is_object()))
            continue;
        if (save::write_atomic(aside, text).empty())
            names.emplace_back(name);
    }
    return names;
}

} // namespace hui::orion
