// ORION Media Center - What is kept of titles, found by a title's ID.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The stars, the hidden titles, the tab a game was moved to and the label it
// wears. Every cover in view asks for its own in every frame, and a library
// can have ten thousand games moved to a tab: looked for from the first of
// them on, for thirty covers at a time, that took milliseconds of every frame.
// These are kept in the order of the IDs, so that a title is found in a few
// steps however many there are, and take many at once in one pass, as the
// ticked titles come.
//
//   library::TitleNotes tabs;
//   tabs.set({"rom-0123456789ab", "CUSA00001"}, "t1"); // 2
//   tabs.of("CUSA00001");                              // "t1"
//   tabs.set({"CUSA00001"}, "");                       // nothing any more
#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace hui::library
{

// How many titles anything is kept of: far over what a collection has. A
// broken file must not fill the memory.
inline constexpr std::size_t kMostTitles = 100000;

// Titles, each once.
class TitleSet
{
  public:
    TitleSet() = default;
    explicit TitleSet(const std::vector<std::string> &ids);

    bool has(std::string_view id) const;
    // Puts these in, or takes them out. What is no item ID (is_item_id) is left
    // out. Returns how many of them, each counted once, are now as asked.
    int set(const std::vector<std::string> &ids, bool in);

    // All of them, in the order of the IDs.
    const std::vector<std::string> &ids() const
    {
        return ids_;
    }
    std::size_t size() const
    {
        return ids_.size();
    }
    bool empty() const
    {
        return ids_.empty();
    }

  private:
    std::vector<std::string> ids_;
};

// A text for each title that has one.
class TitleNotes
{
  public:
    using Note = std::pair<std::string, std::string>; // the title's ID, its text

    TitleNotes() = default;
    // As a file has them, in any order: of a title named twice, the last counts.
    explicit TitleNotes(std::vector<Note> notes);

    // A title's text, or an empty one.
    const std::string &of(std::string_view id) const;
    // Gives these titles this text in place of what they had; an empty one:
    // they have none any more. What is no item ID is left out. Returns how many
    // of them, each counted once, are now as asked.
    int set(const std::vector<std::string> &ids, std::string text);
    // Takes this text from every title that has it: its tab or its label is gone.
    void drop(std::string_view text);

    // All of them, in the order of the IDs.
    const std::vector<Note> &all() const
    {
        return notes_;
    }
    std::size_t size() const
    {
        return notes_.size();
    }
    bool empty() const
    {
        return notes_.empty();
    }

  private:
    std::vector<Note> notes_;
};

} // namespace hui::library
