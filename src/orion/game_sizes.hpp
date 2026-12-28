// ORION Media Center - How large games are by their files, discs in several files among them.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <atomic>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>

namespace hui::orion
{

// A list by size asks for every game's at once, and the line under the covers
// for the one in focus. One file is asked of the drive there and then, once.
// A disc in several files takes reading its sheet first, which a hard disk
// needs a moment for each time: those are looked into on a thread of their
// own, and have no size until then.
//
//   GameSizes sizes;
//   const std::uint64_t bytes = sizes.of(title.path); // 0: not known (yet)
//   ...every frame: if (sizes.take_new()) put the list in order again
class GameSizes
{
  public:
    GameSizes() = default;
    ~GameSizes();
    GameSizes(const GameSizes &) = delete;
    GameSizes &operator=(const GameSizes &) = delete;

    // library::game_bytes, as far as it is known.
    std::uint64_t of(const std::string &file);
    // Once, when everything that was being looked into has its size.
    bool take_new();
    // This file came, went or changed, or any may have: asked again.
    void forget(const std::string &file);
    void forget_all();
    void wait();

  private:
    void run();

    std::thread worker_;
    std::atomic<bool> stop_{false};
    std::mutex mutex_;
    std::unordered_map<std::string, std::uint64_t> known_;
    std::deque<std::string> asked_; // for the worker
    bool busy_ = false;             // the worker looks for a next one
    bool new_ = false;
};

} // namespace hui::orion
