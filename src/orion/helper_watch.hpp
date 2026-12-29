// ORION Media Center - Whether the launch helper runs, before ORION closes for it.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// ORION sends the launch helper to the console's ELF loader and closes, as
// nothing starts while it is in front. That the loader took the helper does not
// mean that it runs: on a firmware newer than the one its start-up code knew
// (payload/start) it ended before its first line, and the player was left on
// the home screen, with nothing started and nothing said. So ORION closes only
// once the helper has shown itself, and otherwise stays and says why.
//
//   const auto before = orion::HelperWatch::look_before(state_dir, app_dir);
//   ... it is sent (orion/hand_over.hpp) ...
//   helper_.expect(before);
//   helper_.update(dt); // every frame
//   if (helper_.state() == orion::HelperWatch::State::runs)
//       context_.exit_requested = true;
//
// It has shown itself when it has taken its request away (or emptied it, where it
// may not), or when a line more is in its log. Its start-up code writes there too,
// where it does not know the console's firmware: that is the answer "it will never
// run here".
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace hui::orion
{

// How long it has to show itself. It is up in a fraction of a second, unless
// the loader is still at another program; a player waits for this only where
// it does not come at all.
inline constexpr float kHelperWait = 10.0f;

class HelperWatch
{
  public:
    enum class State : std::uint8_t
    {
        idle,    // none was sent
        waiting, // sent, and nothing of it seen yet
        runs,
        refused, // it does not know the console's firmware (firmware())
        silent,  // nothing of it for kHelperWait
    };

    struct Log
    {
        std::string path;
        std::int64_t size = 0; // -1: it was not there
    };
    struct Before
    {
        std::string request;
        std::array<Log, 2> logs;
    };
    // The helper is about to be sent, its request written (which every user may
    // write to from here on). What its logs hold by now is from earlier:
    // state_dir's, and the one it keeps in ORION's own folder where it may not
    // write in state_dir. On any thread.
    static Before look_before(const std::string &state_dir, const std::string &app_dir);
    // It was sent, this having been the state of things.
    void expect(Before before);
    // It was not sent after all, or ORION has done with it.
    void forget()
    {
        state_ = State::idle;
    }
    void update(float dt);

    State state() const
    {
        return state_;
    }
    // The firmware it did not know, as Settings on the console writes it: "14.60".
    const std::string &firmware() const
    {
        return firmware_;
    }

  private:
    void look();

    State state_ = State::idle;
    Before before_;
    std::string firmware_;
    float waited_ = 0.0f;
    float since_look_ = 0.0f;
};

// The firmware that a line of the start-up code says it does not know, or
// nothing for any other line of the log.
std::string unknown_firmware(std::string_view line);

} // namespace hui::orion
