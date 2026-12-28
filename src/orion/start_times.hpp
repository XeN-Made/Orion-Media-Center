// ORION Media Center - How a game's start went on screen, for the start-up log.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A start shows a game going into its machine. That picture is the largest
// ORION loads, and it is read only then: whether it came in time, and
// whether the scene ran smoothly meanwhile, shows on a console alone. ORION
// closes right after, so the answer goes into a file.
//
//   orion::StartTimes start;
//   ...  // every frame
//   if (start.frame(wishes.machine, titles.machine_texture != 0, took_us))
//       longest = where_its_time_went;
//   if (shell.exit_requested() && start.any())
//       boot_step((start.line() + "; the longest: " + longest).c_str());

#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace hui::orion
{

class StartTimes
{
  public:
    // One frame: the machine whose picture is wanted (empty: no game is being
    // started), whether that picture is there, and how long the frame took.
    // True for the longest of this start so far.
    bool frame(std::string_view machine, bool there, std::int64_t took_us)
    {
        if (machine.empty())
        {
            running_ = false;
            return false;
        }
        if (!running_)
            *this = StartTimes(machine);
        ++frames_;
        elapsed_us_ += took_us;
        if (there && came_us_ < 0)
            came_us_ = elapsed_us_;
        if (took_us <= longest_us_)
            return false;
        longest_us_ = took_us;
        return true;
    }

    // There was a start, and so there is something to say.
    bool any() const
    {
        return frames_ > 0;
    }
    std::string line() const
    {
        const std::string came = came_us_ < 0
                                     ? std::string("did not come")
                                     : "came after " + std::to_string(came_us_ / 1000) + " ms";
        return "game start: the picture of " + machine_ + " " + came + ", " +
               std::to_string(frames_) + " frames in " + std::to_string(elapsed_us_ / 1000) + " ms";
    }

    StartTimes() = default;

  private:
    explicit StartTimes(std::string_view machine) : machine_(machine), running_(true)
    {
    }

    std::string machine_;
    bool running_ = false;
    int frames_ = 0;
    std::int64_t elapsed_us_ = 0;
    std::int64_t came_us_ = -1; // since the start began, once the picture is there
    std::int64_t longest_us_ = 0;
};

} // namespace hui::orion
