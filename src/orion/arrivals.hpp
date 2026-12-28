// ORION Media Center - Arrivals: titles installed a moment ago, until the console has them.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace hui::orion
{

// An installation is not over when ORION's part of it is. A game copied off a
// network drive is ShadowMountPlus's to find and register, which takes it ten
// seconds or more: until then the system refuses to start it. A package the
// console's installer has read whole goes on being installed, for minutes when
// it is a large one, and shows in no folder ORION reads, only among the
// titles the system has registered (orion/registered_titles.hpp). ORION asked
// for those once, as it opened, and a package was in the library the next time.
//
// What was installed is awaited here instead: the system is asked again soon,
// and then after longer and longer, until it has it or has had time enough.
//
//   Arrivals arrivals;
//   arrivals.await("PPSA01234", now); // it was just installed
//   ...every frame:
//   if (arrivals.look_due(now))
//       ... ask the system for its titles again ...
//   ... when it has answered: arrivals.listed(registered_tsv)
//   ... before a start: if (arrivals.on_its_way(id, now)) ... not yet ...
//
// Times are seconds on the caller's clock.
class Arrivals
{
  public:
    // The first look, seconds after an installation. The next is at twice
    // that, and so on: 5, 10, 20, 40...
    static constexpr float kFirstLook = 5.0f;
    // How long the system is asked for something: a large package's own
    // installation goes on for minutes.
    static constexpr float kAwaited = 900.0f;
    // As long for what has no name to know it by (an image whose file name
    // says no title ID): whether it came cannot be told, only that it should
    // have by then.
    static constexpr float kAwaitedNameless = 120.0f;
    // How long a start waits for the system to have a title. Whatever is asked
    // may not answer at all, and then the title is tried all the same.
    static constexpr float kStartWaits = 30.0f;

    // Something was installed just now: its title ID, or nothing when it is
    // not known.
    void await(const std::string &id, float now);
    // True when it is time to ask the system again, once for each look.
    bool look_due(float now);
    // The system's titles, as registered_line writes them, a line each. The
    // IDs that were awaited and are among them, which no longer are.
    std::vector<std::string> listed(std::string_view titles);
    // Installed since, and the system does not have it yet: nor has it any
    // picture of it to give.
    bool awaited(std::string_view id) const;
    // The same, a moment ago: a start waits for it no longer than that.
    bool on_its_way(std::string_view id, float now) const;
    bool empty() const
    {
        return awaited_.empty();
    }

  private:
    struct Awaited
    {
        std::string id;
        float since = 0.0f;
    };

    std::vector<Awaited> awaited_;
    float next_look_ = 0.0f;
    float wait_ = 0.0f; // from that one to the one after it
};

} // namespace hui::orion
