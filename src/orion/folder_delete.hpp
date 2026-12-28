// ORION Media Center - Deletes the folders of games that are folders, beside the screen.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "library/game_files.hpp"

#include <atomic>
#include <deque>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace hui::orion
{

// Whether a folder may be erased at all, going by its path alone: a whole
// one, with no "." or ".." in it, and below the top of a drive or of the
// system. A rule of its own, so that it can be checked without a disk.
bool may_be_erased(const std::string &folder);

// Erases a folder with everything in it, last (the file in it that starts
// the game) after all the rest: a game that could not be erased whole is
// still listed, and can be deleted again. A link in it goes, and never what
// it points to. Nothing is touched where the folder may not be erased, or
// last is not in it or not there. Ends early once *stop is set.
library::Erased erase_folder(const std::string &folder, const std::string &last,
                             const std::atomic<bool> *stop = nullptr);

// A PS3 game's folder holds thousands of files, and a USB drive takes a
// moment for each: they are erased on a thread of their own, one game after
// another.
//
//   FolderDelete deletes;
//   deletes.add({title.id, title.name, library::game_folder(title.path), title.path});
//   ...every frame:
//   while (const auto done = deletes.take())
//       ... done->erased.failed.empty() ? "Deleted" : "Could not delete" ...
class FolderDelete
{
  public:
    struct Game
    {
        std::string id;     // the title's
        std::string name;   // what it is called
        std::string folder; // what goes
        std::string file;   // what starts it
    };
    struct Done
    {
        Game game;
        library::Erased erased;
    };

    FolderDelete() = default;
    ~FolderDelete();
    FolderDelete(const FolderDelete &) = delete;
    FolderDelete &operator=(const FolderDelete &) = delete;

    void add(Game game);
    // The games that go, the one being deleted first.
    std::vector<Game> games() const;
    // One that ended, in turn; nothing when none has since.
    std::optional<Done> take();
    void wait();

  private:
    void run();

    std::thread worker_;
    std::atomic<bool> stop_{false};
    mutable std::mutex mutex_;
    std::deque<Game> games_;
    std::deque<Done> done_;
    bool busy_ = false; // the worker looks for a next game
};

} // namespace hui::orion
