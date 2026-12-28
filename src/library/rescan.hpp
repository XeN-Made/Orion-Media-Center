// ORION Media Center - Rescan: the emulators' games looked for again, off the drawing thread.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/stack_thread.hpp"
#include "library/emulators.hpp"
#include "library/library.hpp"

#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

namespace hui::library
{

// Looking for the emulators' games reads every folder of them, and the
// header of each GameCube and Wii disc: seconds, with a shelf of them on a
// USB drive. Scan again in Settings once did it between two frames, and the
// screen stood still for as long. This runs the search on a thread of its
// own, over its own copy of the titles; the drawing thread asks, goes on
// drawing, and takes what was found once it is there.
//
//   library::Rescan rescan([=](const std::vector<Title> &titles) { return find(titles); });
//   ...every frame:
//   if (asked)
//       rescan.ask();
//   if (std::optional<EmulatorGames> found = rescan.take())
//       library::take_emulator_games(library, std::move(*found)); // and what follows a scan
//   rescan.start(library.titles);
//
// One search at a time. Asked while one runs, it runs once more when that
// one has been taken: what was asked about may be where the search had
// already been. Unthreaded (false, or a thread that could not be made) the
// search runs inside start(): for tests, and for a console out of threads.
class Rescan
{
  public:
    // The search. It runs on the thread, is given that thread's own copy of
    // the titles, and must not touch the library or anything else the
    // caller's thread uses.
    using Find = std::function<EmulatorGames(const std::vector<Title> &titles)>;

    // on_thread, when given, runs first on the search's thread and never on
    // the caller's (a console keeps the search off the core that draws).
    // Its end waits for a search that runs.
    explicit Rescan(Find find, bool threaded = true, std::function<void()> on_thread = {});
    Rescan(const Rescan &) = delete;
    Rescan &operator=(const Rescan &) = delete;

    // A search is wanted.
    void ask();
    // Starts the search that was asked for, over a copy of these titles
    // without the games an earlier search found and without the apps that
    // are gone from the console since (by title ID). Nothing unless one was
    // asked for, and nothing while one runs or waits to be taken.
    void start(const std::vector<Title> &titles, const std::unordered_set<std::string> &gone = {});
    // What the search found, once.
    std::optional<EmulatorGames> take();
    // A search is wanted, runs or waits to be taken: the library's games are
    // about to be listed afresh.
    bool busy() const;

  private:
    enum class State
    {
        idle,
        running,
        done,
    };

    void finish(EmulatorGames found);

    Find find_;
    std::function<void()> on_thread_;
    bool threaded_;
    bool asked_ = false; // the caller's thread alone reads and writes it
    mutable std::mutex mutex_;
    State state_ = State::idle; // under mutex_, as found_
    EmulatorGames found_;
    // The last member, so the first to go: its end waits for the thread,
    // which uses the ones above.
    StackThread thread_;
};

} // namespace hui::library
