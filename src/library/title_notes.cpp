// ORION Media Center - What is kept of titles, found by a title's ID.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/title_notes.hpp"

#include "library/library.hpp"

#include <algorithm>
#include <iterator>

namespace hui::library
{

namespace
{

std::string_view id_of(const std::string &id)
{
    return id;
}
std::string_view id_of(const TitleNotes::Note &note)
{
    return note.first;
}

// What is kept of a title, or nullptr.
template <typename Entry> const Entry *find(const std::vector<Entry> &all, std::string_view id)
{
    const auto at =
        std::lower_bound(all.begin(), all.end(), id, [](const Entry &entry, std::string_view wanted)
                         { return id_of(entry) < wanted; });
    return at != all.end() && id_of(*at) == id ? &*at : nullptr;
}

// The item IDs among these, each once and in their order.
std::vector<std::string_view> in_order(const std::vector<std::string> &ids)
{
    std::vector<std::string_view> each;
    each.reserve(ids.size());
    std::copy_if(ids.begin(), ids.end(), std::back_inserter(each), is_item_id);
    std::sort(each.begin(), each.end());
    each.erase(std::unique(each.begin(), each.end()), each.end());
    return each;
}

// Goes through both in their order, once: what was kept of these titles goes,
// and `made` of each comes in its place, where anything is to be kept.
template <typename Entry, typename Make>
int replace(std::vector<Entry> *all, const std::vector<std::string> &ids, bool keep, Make made)
{
    const std::vector<std::string_view> going = in_order(ids);
    std::vector<Entry> kept;
    kept.reserve(all->size() + (keep ? going.size() : 0));
    int done = 0;
    auto rest = all->begin();
    for (const std::string_view id : going)
    {
        while (rest != all->end() && id_of(*rest) < id)
            kept.push_back(std::move(*rest++));
        if (rest != all->end() && id_of(*rest) == id)
            ++rest;
        const auto after = static_cast<std::size_t>(all->end() - rest);
        if (keep && kept.size() + after >= kMostTitles)
            continue;
        if (keep)
            kept.push_back(made(id));
        ++done;
    }
    std::move(rest, all->end(), std::back_inserter(kept));
    *all = std::move(kept);
    return done;
}

} // namespace

TitleSet::TitleSet(const std::vector<std::string> &ids)
{
    set(ids, true);
}

bool TitleSet::has(std::string_view id) const
{
    return find(ids_, id) != nullptr;
}

int TitleSet::set(const std::vector<std::string> &ids, bool in)
{
    return replace(&ids_, ids, in, [](std::string_view id) { return std::string(id); });
}

TitleNotes::TitleNotes(std::vector<Note> notes) : notes_(std::move(notes))
{
    std::erase_if(notes_,
                  [](const Note &note) { return !is_item_id(note.first) || note.second.empty(); });
    const auto before = [](const Note &a, const Note &b) { return a.first < b.first; };
    if (!std::is_sorted(notes_.begin(), notes_.end(), before)) // it is, in a file ORION wrote
        std::stable_sort(notes_.begin(), notes_.end(), before);
    // From the end, so that the last of a title's is the one that stays.
    const auto first = std::unique(notes_.rbegin(), notes_.rend(),
                                   [](const Note &a, const Note &b) { return a.first == b.first; });
    notes_.erase(notes_.begin(), first.base());
    if (notes_.size() > kMostTitles)
        notes_.resize(kMostTitles);
}

const std::string &TitleNotes::of(std::string_view id) const
{
    static const std::string kNothing;
    const Note *note = find(notes_, id);
    return note != nullptr ? note->second : kNothing;
}

// The text is a copy: it may be another title's, out of the list that is made
// anew here.
int TitleNotes::set(const std::vector<std::string> &ids, std::string text)
{
    return replace(&notes_, ids, !text.empty(),
                   [&](std::string_view id) { return Note(id, text); });
}

void TitleNotes::drop(std::string_view text)
{
    std::erase_if(notes_, [&](const Note &note) { return note.second == text; });
}

} // namespace hui::library
