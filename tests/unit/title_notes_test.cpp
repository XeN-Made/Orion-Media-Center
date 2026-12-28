// ORION Media Center - Tests for what is kept of titles.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/title_notes.hpp"

#include "library/library.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <map>
#include <random>
#include <set>
#include <string>
#include <vector>

using hui::library::TitleNotes;
using hui::library::TitleSet;

namespace
{

// Twenty IDs of every kind, and one that is none.
std::vector<std::string> titles()
{
    std::vector<std::string> ids = {"not an id"};
    for (int i = 0; i < 10; ++i)
    {
        ids.push_back("CUSA0001" + std::to_string(i));
        ids.push_back("rom-00000000000" + std::to_string(i));
    }
    return ids;
}

std::vector<std::string> some_of(const std::vector<std::string> &all, std::mt19937 *random)
{
    std::vector<std::string> some;
    for (int i = (*random)() % 9; i > 0; --i)
        some.push_back(all[(*random)() % all.size()]);
    return some;
}

} // namespace

// Against a plain set, through a few thousand changes.
TEST(TitleSet, HoldsWhatWasPutIn)
{
    std::mt19937 random(20261227);
    const std::vector<std::string> all = titles();
    TitleSet kept;
    std::set<std::string> plain;
    for (int run = 0; run < 3000; ++run)
    {
        const std::vector<std::string> some = some_of(all, &random);
        std::set<std::string> each(some.begin(), some.end());
        each.erase("not an id");
        const bool in = random() % 2 == 0;
        EXPECT_EQ(kept.set(some, in), static_cast<int>(each.size()));
        for (const std::string &id : each)
        {
            if (in)
                plain.insert(id);
            else
                plain.erase(id);
        }
        ASSERT_EQ(kept.ids(), std::vector<std::string>(plain.begin(), plain.end()));
        ASSERT_EQ(kept.empty(), plain.empty());
        for (const std::string &id : all)
            ASSERT_EQ(kept.has(id), plain.count(id) != 0) << id;
    }
    EXPECT_EQ(TitleSet({"PPSA00002", "none", "PPSA00001", "PPSA00002"}).ids(),
              (std::vector<std::string>{"PPSA00001", "PPSA00002"}));
}

// And against a plain map.
TEST(TitleNotes, TellsWhatWasSaidOfATitle)
{
    std::mt19937 random(20261228);
    const std::vector<std::string> all = titles();
    TitleNotes kept;
    std::map<std::string, std::string> plain;
    for (int run = 0; run < 3000; ++run)
    {
        const std::string text = std::vector<std::string>{"", "t1", "t2", "games"}[random() % 4];
        if (random() % 8 == 0)
        {
            kept.drop(text);
            std::erase_if(plain, [&](const auto &entry) { return entry.second == text; });
        }
        else
        {
            const std::vector<std::string> some = some_of(all, &random);
            std::set<std::string> each(some.begin(), some.end());
            each.erase("not an id");
            EXPECT_EQ(kept.set(some, text), static_cast<int>(each.size()));
            for (const std::string &id : each)
            {
                if (text.empty())
                    plain.erase(id);
                else
                    plain[id] = text;
            }
        }
        ASSERT_EQ(kept.all(), std::vector<TitleNotes::Note>(plain.begin(), plain.end()));
        for (const std::string &id : all)
            ASSERT_EQ(kept.of(id), plain.count(id) != 0 ? plain[id] : "") << id;
    }
}

// A file's are in any order, some of them twice or of no title at all.
TEST(TitleNotes, TheLastWordOfAFileCounts)
{
    const TitleNotes notes({{"PPSA00002", "first"},
                            {"PPSA00001", "one"},
                            {"PPSA00002", "second"},
                            {"nothing", "two"},
                            {"PPSA00003", ""},
                            {"PPSA00002", "third"}});
    EXPECT_EQ(notes.all(),
              (std::vector<TitleNotes::Note>{{"PPSA00001", "one"}, {"PPSA00002", "third"}}));
    EXPECT_EQ(notes.size(), 2u);
    EXPECT_TRUE(TitleNotes({{"nothing", "two"}}).empty());
}

// What one title has can be given to others, itself among them.
TEST(TitleNotes, ATitlesOwnTextCanBeGivenOn)
{
    TitleNotes notes;
    const std::string text = "a text too long to be kept inside of the string itself";
    notes.set({"PPSA00002"}, text);
    EXPECT_EQ(notes.set({"PPSA00001", "PPSA00002", "PPSA00003"}, notes.of("PPSA00002")), 3);
    for (const char *id : {"PPSA00001", "PPSA00002", "PPSA00003"})
        EXPECT_EQ(notes.of(id), text);
}

// No more are kept than a file is read back with; the ones there stay.
TEST(TitleNotes, ThereIsALimit)
{
    std::vector<std::string> ids;
    ids.reserve(hui::library::kMostTitles + 5);
    for (std::size_t i = 0; i < hui::library::kMostTitles + 5; ++i)
    {
        const std::string number = std::to_string(1000000 + i);
        ids.push_back("rom-00000" + number);
    }
    TitleNotes notes;
    notes.set({ids.back()}, "there before");
    TitleSet kept({ids.back()});
    EXPECT_EQ(notes.set({ids.begin(), ids.end() - 1}, "t1"),
              static_cast<int>(hui::library::kMostTitles) - 1);
    EXPECT_EQ(kept.set({ids.begin(), ids.end() - 1}, true),
              static_cast<int>(hui::library::kMostTitles) - 1);
    EXPECT_EQ(notes.size(), hui::library::kMostTitles);
    EXPECT_EQ(kept.size(), hui::library::kMostTitles);
    EXPECT_EQ(notes.of(ids.back()), "there before");
    EXPECT_TRUE(kept.has(ids.back()));
    // One that is there can still be said anew.
    EXPECT_EQ(notes.set({ids.front()}, "t2"), 1);
    EXPECT_EQ(notes.of(ids.front()), "t2");
    EXPECT_EQ(notes.size(), hui::library::kMostTitles);
}
