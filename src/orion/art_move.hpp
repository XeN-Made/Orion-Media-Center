// ORION Media Center - Box art on its way to the folder the player chose, beside the screen.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "orion/storage.hpp"

#include <atomic>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

namespace hui::orion
{

// The player keeps box art in another folder from now on, and what the one
// before holds comes along: thousands of pictures, and a USB drive takes a
// moment for each. A thread of its own copies them. Until all of them have
// come the folder before stays the one in use (LibraryPrefs::art_from), so that
// no cover is missing meanwhile, whatever becomes of the copy: ORION is closed
// over it, or the drive is full, or unplugged.
//
// Pictures go on being downloaded meanwhile, to the folder in use. Another
// round brings those along, and the last one is a round with no download in it.
//
//   ArtMove move;
//   move.ask(1.5f); // another folder was chosen
//   ...every frame:
//   if (move.last_round() && downloads.running())
//       downloads.stop();
//   if (move.due(dt, downloads.running()))
//       move.start(the folder in use, the folder chosen);
//   if (const std::optional<TreeCopy> done = move.take())
//       ...the folder chosen is the one in use now, if done->whole
class ArtMove
{
  public:
    struct Progress
    {
        int done = 0;
        int total = 0; // 0: not counted yet
    };

    ArtMove() = default;
    ~ArtMove(); // waits for the picture being copied
    ArtMove(const ArtMove &) = delete;
    ArtMove &operator=(const ArtMove &) = delete;

    // The pictures are to go to another folder, in so many seconds: a choice
    // passed by on the way to the next one gets nothing. What was on its way
    // to the folder before stops at the picture it is at.
    void ask(float seconds);
    // They are to stay where they are.
    void give_up();
    // True when a round of copying is to start now. downloading: pictures are
    // on their way to the folder in use.
    bool due(float dt, bool downloading);
    void start(std::string from, std::string to);
    // The next round is the last, and waits until nothing is downloaded.
    bool last_round() const
    {
        return asked_ && last_;
    }
    // Pictures are about to be copied, or are, or nobody has asked yet how it
    // went (take).
    bool busy() const
    {
        return asked_ || wanted_;
    }
    // While they are.
    std::optional<Progress> progress() const;
    // How it went, once, when it has come to its end: whole, or as far as it
    // could go. Not for what was given up.
    std::optional<TreeCopy> take();

  private:
    void run(const std::string &from, const std::string &to, bool count);

    bool asked_ = false;      // a round is to start
    bool last_ = false;       // and is the last one, as far as is known
    bool wanted_ = false;     // the round that runs, or ran, is for the folder chosen
    bool downloaded_ = false; // something was, since it started
    float rest_ = 0.0f;       // seconds until it is to start
    int copied_ = 0;          // in the rounds before
    std::thread worker_;
    std::atomic<bool> running_{false};
    std::atomic<bool> stop_{false};
    std::atomic<int> seen_{0};
    std::atomic<int> total_{0};
    std::mutex mutex_;
    std::optional<TreeCopy> result_;
};

} // namespace hui::orion
