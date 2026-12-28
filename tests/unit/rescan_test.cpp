// ORION Media Center - Tests: the emulators' games looked for again on a thread of its own.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/emulators.hpp"
#include "library/library.hpp"
#include "library/rescan.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace hui
{
namespace
{

using library::EmulatorGames;
using library::Title;

Title app(const std::string &id, const std::string &name)
{
    Title title;
    title.id = id;
    title.name = name;
    return title;
}

Title game(const std::string &name)
{
    Title title;
    title.id = "rom:" + name;
    title.name = name;
    title.system = "Handheld";
    return title;
}

// What a search made up for the tests finds: a game for each title it was
// given, named after it.
EmulatorGames games_of(const std::vector<Title> &titles)
{
    EmulatorGames found;
    for (const Title &title : titles)
        found.roms.push_back(game(title.name + "'s game"));
    return found;
}

std::vector<std::string> names_of(const std::vector<Title> &titles)
{
    std::vector<std::string> names;
    for (const Title &title : titles)
        names.push_back(title.name);
    return names;
}

// A search held where it stands until the test lets it go.
class Gate
{
  public:
    void wait()
    {
        std::unique_lock<std::mutex> lock(mutex_);
        ++waiting_;
        changed_.notify_all();
        changed_.wait(lock, [this] { return open_; });
    }
    void open()
    {
        {
            const std::lock_guard<std::mutex> lock(mutex_);
            open_ = true;
        }
        changed_.notify_all();
    }
    // Until that many searches have come to the gate.
    void until_reached(int searches)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        changed_.wait(lock, [&] { return waiting_ >= searches; });
    }

  private:
    std::mutex mutex_;
    std::condition_variable changed_;
    bool open_ = false;
    int waiting_ = 0;
};

// What the search found, waited for as a frame after frame would: nothing
// when it never came.
EmulatorGames found_by(library::Rescan &rescan)
{
    for (int tries = 0; tries < 20000; ++tries)
    {
        if (std::optional<EmulatorGames> found = rescan.take())
            return std::move(*found);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ADD_FAILURE() << "the search never ended";
    return {};
}

TEST(Rescan, SearchesOnAThreadOfItsOwnWhileTheCallerGoesOn)
{
    Gate gate;
    const std::thread::id caller = std::this_thread::get_id();
    std::atomic<int> searches{0};
    std::atomic<int> prepared{0};
    std::atomic<bool> elsewhere{false};
    std::atomic<bool> prepared_first{false};
    std::atomic<bool> prepared_there{false};
    library::Rescan rescan(
        [&](const std::vector<Title> &titles)
        {
            elsewhere = std::this_thread::get_id() != caller;
            prepared_first = prepared.load() == 1;
            ++searches;
            gate.wait();
            return games_of(titles);
        },
        true,
        [&]
        {
            prepared_there = std::this_thread::get_id() != caller;
            ++prepared;
        });
    std::vector<Title> titles = {app("PPSA00001", "First")};

    // Not asked for: nothing runs.
    EXPECT_FALSE(rescan.busy());
    rescan.start(titles);
    EXPECT_FALSE(rescan.busy());
    EXPECT_FALSE(rescan.take().has_value());
    EXPECT_EQ(searches, 0);

    rescan.ask();
    EXPECT_TRUE(rescan.busy()); // wanted
    rescan.start(titles);
    gate.until_reached(1);
    EXPECT_TRUE(rescan.busy()); // running
    EXPECT_FALSE(rescan.take().has_value());
    // The caller's titles change meanwhile: the search has its own.
    titles.front().name = "Renamed";
    titles.push_back(app("PPSA00002", "Second"));
    titles.erase(titles.begin());
    EXPECT_FALSE(rescan.take().has_value());
    gate.open();
    const EmulatorGames found = found_by(rescan);
    EXPECT_EQ(names_of(found.roms), (std::vector<std::string>{"First's game"}));
    EXPECT_TRUE(elsewhere);
    EXPECT_TRUE(prepared_there);
    EXPECT_TRUE(prepared_first);
    EXPECT_EQ(prepared, 1);
    // Taken once, and the search is over.
    EXPECT_FALSE(rescan.busy());
    EXPECT_FALSE(rescan.take().has_value());
    EXPECT_EQ(searches, 1);
}

TEST(Rescan, AskedWhileOneRunsItRunsOnceMore)
{
    Gate gate;
    std::atomic<int> searches{0};
    std::atomic<int> at_once{0};
    std::atomic<int> most_at_once{0};
    library::Rescan rescan(
        [&](const std::vector<Title> &titles)
        {
            const int now = ++at_once;
            int most = most_at_once.load();
            while (now > most && !most_at_once.compare_exchange_weak(most, now))
            {
            }
            ++searches;
            gate.wait();
            --at_once;
            return games_of(titles);
        });
    std::vector<Title> titles = {app("PPSA00001", "First")};
    rescan.ask();
    rescan.start(titles);
    gate.until_reached(1);
    // Asked twice more while it runs: one at a time, so nothing starts.
    rescan.ask();
    rescan.ask();
    rescan.start(titles);
    rescan.start(titles);
    EXPECT_EQ(searches, 1);
    titles.front().name = "Second";
    gate.open();
    EXPECT_EQ(names_of(found_by(rescan).roms), (std::vector<std::string>{"First's game"}));
    // One more is wanted, over the titles as they are by then.
    EXPECT_TRUE(rescan.busy());
    rescan.start(titles);
    EXPECT_EQ(names_of(found_by(rescan).roms), (std::vector<std::string>{"Second's game"}));
    // Once more, not once for each time it was asked.
    EXPECT_FALSE(rescan.busy());
    rescan.start(titles);
    EXPECT_FALSE(rescan.busy());
    EXPECT_FALSE(rescan.take().has_value());
    EXPECT_EQ(searches, 2);
    EXPECT_EQ(most_at_once, 1);
}

// With no thread the search runs where it is started: what it found waits
// there to be taken, and the next search waits for that.
TEST(Rescan, UnthreadedItSearchesInsideStart)
{
    const std::thread::id caller = std::this_thread::get_id();
    int searches = 0;
    int prepared = 0;
    bool here = false;
    library::Rescan rescan(
        [&](const std::vector<Title> &titles)
        {
            here = std::this_thread::get_id() == caller;
            ++searches;
            return games_of(titles);
        },
        false, [&] { ++prepared; });
    std::vector<Title> titles = {app("PPSA00001", "First")};
    rescan.ask();
    rescan.start(titles);
    EXPECT_EQ(searches, 1);
    EXPECT_TRUE(here);
    EXPECT_EQ(prepared, 0); // that is for a thread of the search's own
    EXPECT_TRUE(rescan.busy());
    // Asked again before it was taken: nothing starts over what waits.
    rescan.ask();
    titles.front().name = "Second";
    rescan.start(titles);
    EXPECT_EQ(searches, 1);
    std::optional<EmulatorGames> found = rescan.take();
    ASSERT_TRUE(found.has_value());
    EXPECT_EQ(names_of(found->roms), (std::vector<std::string>{"First's game"}));
    EXPECT_TRUE(rescan.busy());
    rescan.start(titles);
    EXPECT_EQ(searches, 2);
    found = rescan.take();
    ASSERT_TRUE(found.has_value());
    EXPECT_EQ(names_of(found->roms), (std::vector<std::string>{"Second's game"}));
    EXPECT_FALSE(rescan.busy());
}

// The games an earlier search found are thousands on some consoles, and no
// emulator is among them: they are not copied for the search.
TEST(Rescan, PassesOverTheGamesAnEarlierSearchFound)
{
    library::Rescan rescan([](const std::vector<Title> &titles) { return games_of(titles); },
                           false);
    const std::vector<Title> titles = {app("PPSA00001", "First"), game("Old game"),
                                       app("PPSA00002", "Second"), game("Older game")};
    rescan.ask();
    rescan.start(titles);
    const std::optional<EmulatorGames> found = rescan.take();
    ASSERT_TRUE(found.has_value());
    EXPECT_EQ(names_of(found->roms), (std::vector<std::string>{"First's game", "Second's game"}));
}

// An emulator uninstalled since the library was read is in it until ORION
// opens again: its games are not looked for.
TEST(Rescan, PassesOverTheAppsThatAreGone)
{
    for (const bool threaded : {false, true})
    {
        library::Rescan rescan([](const std::vector<Title> &titles) { return games_of(titles); },
                               threaded);
        const std::vector<Title> titles = {app("PPSA00001", "First"), app("PPSA00002", "Second")};
        rescan.ask();
        rescan.start(titles, {"PPSA00001", "PPSA00009"});
        EXPECT_EQ(names_of(found_by(rescan).roms), (std::vector<std::string>{"Second's game"}));
        rescan.ask(); // installed again
        rescan.start(titles, {});
        EXPECT_EQ(names_of(found_by(rescan).roms),
                  (std::vector<std::string>{"First's game", "Second's game"}));
    }
}

TEST(Rescan, ItsEndWaitsForASearchThatRuns)
{
    Gate gate;
    std::atomic<bool> ended{false};
    {
        library::Rescan rescan(
            [&](const std::vector<Title> &titles)
            {
                gate.wait();
                std::this_thread::sleep_for(std::chrono::milliseconds(30));
                ended = true;
                return games_of(titles);
            });
        rescan.ask();
        rescan.start({app("PPSA00001", "First")});
        gate.until_reached(1);
        gate.open();
    }
    EXPECT_TRUE(ended);
}

// The real search over an invented RetroArch folder, on its thread while
// the library is in use: what a scan in place finds, and nothing twice.
TEST(Rescan, FindsWhatAScanInPlaceFinds)
{
    library::ScanOptions options;
    options.roots = {std::string(HUI_SOURCE_DIR) + "/tests/fixtures/retroarch/homebrew"};
    library::Library in_place;
    in_place.titles = library::scan(options);
    ASSERT_EQ(in_place.titles.size(), 1u);
    const int games = library::add_emulator_games(in_place, {}, "");
    ASSERT_GT(games, 0);

    // A library that an earlier scan has filled already.
    library::Library library;
    library.titles = in_place.titles;
    library.emulator = in_place.emulator;
    library::Rescan rescan([](const std::vector<Title> &titles)
                           { return library::find_emulator_games(titles, {}, ""); });
    rescan.ask();
    rescan.start(library.titles);
    for (int change = 0; change < 200; ++change)
    {
        library.titles.back().name = "Renamed " + std::to_string(change);
        ++library.generation;
    }
    EXPECT_EQ(library::take_emulator_games(library, found_by(rescan)), games);
    ASSERT_EQ(library.titles.size(), in_place.titles.size());
    for (std::size_t i = 0; i < library.titles.size(); ++i)
    {
        EXPECT_EQ(library.titles[i].id, in_place.titles[i].id);
        EXPECT_EQ(library.titles[i].name, in_place.titles[i].name);
        EXPECT_EQ(library.titles[i].system, in_place.titles[i].system);
        EXPECT_EQ(library.titles[i].icon, in_place.titles[i].icon);
    }
    ASSERT_EQ(library.emulator.systems.size(), in_place.emulator.systems.size());
    for (std::size_t i = 0; i < library.emulator.systems.size(); ++i)
        EXPECT_EQ(library.emulator.systems[i].games, in_place.emulator.systems[i].games);
    ASSERT_EQ(library.emulator.apps.size(), in_place.emulator.apps.size());
    for (std::size_t i = 0; i < library.emulator.apps.size(); ++i)
        EXPECT_EQ(library.emulator.apps[i].games, in_place.emulator.apps[i].games);
}

} // namespace
} // namespace hui
