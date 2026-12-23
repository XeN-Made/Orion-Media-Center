// ORION Media Center - Which titles each tab holds.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/tab_titles.hpp"

#include "library/emulators.hpp"

#include <array>
#include <cstddef>
#include <string_view>
#include <unordered_map>

namespace hui::orion
{

namespace
{

constexpr std::string_view kSystemKeys = "sys:";
constexpr std::string_view kOwnKeys = "tab:";

// The places in `tabs` that hold a key's titles: the tab of that key, and
// each tab it is inside.
using Places = std::vector<int>;

// The tabs asked about, by what a title is looked up with. No key is put
// together for a title: that would be a string made for each of thousands.
struct Asked
{
    Places all;
    Places games;
    Places homebrew;
    Places media;
    Places favourites;
    Places emulators;
    Places hidden;
    std::unordered_map<std::string_view, Places> systems; // by what follows "sys:"
    std::unordered_map<std::string_view, Places> own;     // by what follows "tab:"
    Places nowhere;                                       // a key no title is on

    // Each key is of one kind only.
    Places &of(std::string_view key)
    {
        if (key == kHiddenTabKey)
            return hidden;
        if (key == kEmulatorsTabKey)
            return emulators;
        if (key == "favourites")
            return favourites;
        if (key == "all")
            return all;
        if (key.starts_with(kSystemKeys))
            return systems[key.substr(kSystemKeys.size())];
        if (key.starts_with(kOwnKeys))
            return own[key.substr(kOwnKeys.size())];
        if (key == "games")
            return games;
        if (key == "homebrew")
            return homebrew;
        if (key == "media")
            return media;
        return nowhere;
    }
    void add(std::string_view key, int tab)
    {
        Places &places = of(key);
        // Tabs come in their order, so the one named last is the only one
        // that can be named again: its own key among those inside it.
        if (places.empty() || places.back() != tab)
            places.push_back(tab);
    }
    const Places *system(std::string_view shelf) const
    {
        const auto at = systems.find(shelf);
        return at != systems.end() ? &at->second : nullptr;
    }
    const Places *tab(std::string_view id) const
    {
        const auto at = own.find(id);
        return at != own.end() ? &at->second : nullptr;
    }
    const Places *shelf(library::Shelf shelf) const
    {
        return shelf == library::Shelf::media      ? &media
               : shelf == library::Shelf::homebrew ? &homebrew
                                                   : &games;
    }
};

// What the settings say of one title. Few titles have any of it.
struct Marks
{
    bool removed = false;
    bool hidden = false;
    bool starred = false;
    // A placement names it. LibraryPrefs reads the first one for a title,
    // so the first is the one kept here.
    bool moved = false;
    bool to_own_tab = false;              // it was moved to one of the player's tabs
    const Places *tab = nullptr;          // that tab, when it was asked about
    const Places *shelf = nullptr;        // the shelf it was moved to instead
    std::vector<const Places *> shown_on; // the tabs it is shown on as well
};

// Few titles have a mark, and looking one up by its whole ID costs more
// than everything else the walk does for a title. The last two letters of
// an ID tell for nearly every title that it has none: an ID no mark ends
// like is not looked up.
class Ends
{
  public:
    void add(std::string_view id)
    {
        seen_[slot(id)] = true;
    }
    bool seen(std::string_view id) const
    {
        return seen_[slot(id)];
    }

  private:
    static constexpr std::size_t kSlots = 1024;
    static std::size_t slot(std::string_view id)
    {
        const std::size_t size = id.size();
        const unsigned last = size > 0 ? static_cast<unsigned char>(id[size - 1]) : 0u;
        const unsigned before = size > 1 ? static_cast<unsigned char>(id[size - 2]) : 0u;
        return (last * 31u + before) % kSlots;
    }
    std::array<bool, kSlots> seen_{};
};

// A game's system: whether its games are listed, and its tab.
struct SystemShelf
{
    bool enabled = true;
    const Places *places = nullptr;
};

} // namespace

std::vector<std::vector<int>> titles_on_tabs(const std::vector<library::Title> &titles,
                                             const std::vector<TabRow> &tabs, const TabFacts &facts)
{
    const LibraryPrefs &prefs = facts.prefs;
    Asked asked;
    for (std::size_t i = 0; i < tabs.size(); ++i)
    {
        asked.add(tabs[i].key, static_cast<int>(i));
        for (const std::string &key : tabs[i].inside)
            asked.add(key, static_cast<int>(i));
    }

    std::unordered_map<std::string_view, Marks> marks;
    Ends ends;
    const auto marks_of = [&marks, &ends](const std::string &id) -> Marks &
    {
        ends.add(id);
        return marks[id];
    };
    for (const std::string &id : facts.removed)
        marks_of(id).removed = true;
    for (const std::string &id : prefs.hidden_titles)
        marks_of(id).hidden = true;
    for (const std::string &id : facts.favourites)
        marks_of(id).starred = true;
    std::unordered_set<std::string_view> own_tabs;
    for (const CustomTab &tab : prefs.tabs)
        own_tabs.insert(tab.id);
    for (const Placement &placement : prefs.placements)
    {
        Marks &mark = marks_of(placement.title);
        if (mark.moved)
            continue;
        mark.moved = true;
        if (own_tabs.count(placement.tab) != 0)
        {
            mark.to_own_tab = true;
            mark.tab = asked.tab(placement.tab);
        }
        if (is_shelf_key(placement.tab))
            mark.shelf = &asked.of(placement.tab);
    }
    for (const Placement &copy : prefs.copies)
    {
        if (const Places *places = asked.tab(copy.tab))
            marks_of(copy.title).shown_on.push_back(places);
    }

    std::vector<std::vector<int>> on(tabs.size());
    const auto put = [&on](const Places *places, int title)
    {
        if (places == nullptr)
            return;
        for (const int tab : *places)
        {
            std::vector<int> &held = on[static_cast<std::size_t>(tab)];
            // On a tab and on a tab inside it, a title is still one title.
            if (held.empty() || held.back() != title)
                held.push_back(title);
        }
    };
    // Whether a system's games are listed is asked once for each system,
    // and not again while the games of one system follow one another.
    std::unordered_map<std::string_view, SystemShelf> systems;
    const std::string *system_before = nullptr;
    SystemShelf system;
    for (std::size_t i = 0; i < titles.size(); ++i)
    {
        const library::Title &title = titles[i];
        const int place = static_cast<int>(i);
        const Marks *mark = nullptr;
        if (ends.seen(title.id))
        {
            const auto at = marks.find(title.id);
            if (at != marks.end())
                mark = &at->second;
        }
        // A title removed since the scan is on no tab.
        if (mark != nullptr && mark->removed)
            continue;
        // A hidden title is on the Hidden tab and nowhere else.
        if (mark != nullptr && mark->hidden)
        {
            put(&asked.hidden, place);
            continue;
        }
        // Games for an emulator live on their system's tab (and in
        // Favourites and the player's tabs), never on the console's shelves:
        // a few hundred ROMs would bury everything else.
        if (title.is_rom())
        {
            if (system_before == nullptr || *system_before != title.system)
            {
                const auto [at, fresh] = systems.try_emplace(title.system);
                if (fresh)
                {
                    const std::string &shelf = library::shelf_of(title.system);
                    at->second.enabled = prefs.system_enabled(shelf);
                    at->second.places = asked.system(shelf);
                }
                system = at->second;
                system_before = &title.system;
            }
            if (!system.enabled)
                continue;
            put(&asked.emulators, place);
            put(system.places, place);
        }
        else
        {
            put(&asked.all, place);
            // A built-in shelf; a moved title may have left it, or been
            // moved to another.
            if (mark != nullptr && mark->shelf != nullptr)
                put(mark->shelf, place);
            else if (mark == nullptr || !mark->to_own_tab || !prefs.moved_leave_shelf)
                put(asked.shelf(library::shelf_of(title)), place);
        }
        if (mark == nullptr)
            continue;
        if (mark->starred)
            put(&asked.favourites, place);
        put(mark->tab, place);
        for (const Places *places : mark->shown_on)
            put(places, place);
    }
    return on;
}

} // namespace hui::orion
