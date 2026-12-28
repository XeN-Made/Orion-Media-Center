// ORION Media Center - What ends when ORION closes: asked about before, told of at the next start.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "orion/activity_panel.hpp"
#include "orion/fetch_text.hpp"
#include "ui/components/dialog.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace hui::orion
{

// ORION closes for every game it starts, and a game on its way to a drive, a
// package the console's installer still reads and a download end with it. No
// word was said of that, before or after: the game was on no tab, and what
// had been copied of it stayed on the drive, gigabytes that no list shows. So
// the player is asked first; and whichever way ORION ended (the PS button's
// menu asks nobody), the next start says what was not done. It is written
// down as it changes, for there is no time to when ORION ends:
//
//   const auto open = orion::open_jobs(now);           // every frame
//   save::write_atomic(file, orion::open_jobs_text(open));
//   ...about to close:
//   if (!open.empty())
//       dialog.open(orion::closing_question(open, i18n::tr("Close anyway")), feedback);
//   ...the next start:
//   for (const orion::OpenJob &job : orion::read_open_jobs(text))
//       ... orion::cut_short_text(job) ...
struct OpenJob
{
    enum class Kind : std::uint8_t
    {
        install,   // a game from a network drive, or a package
        fetch,     // a game from RomM or from a network drive, to play
        uninstall, // one the system has not been asked for yet
        erase,     // the folder of a game that is one
    };
    Kind kind = Kind::install;
    Fetch from = Fetch::romm_game; // a fetch: where it comes from
    std::string name;

    bool operator==(const OpenJob &other) const = default;
};

// Those of what runs and what waits that ORION's end would cut short, the ones
// that run first. Not box art, a list of games or an ORION update, which the
// next start goes on with by itself; nor a game's save, which comes in a
// moment; nor a package the installer has read whole, or an app the system
// is taking away: they need ORION no more.
std::vector<OpenJob> open_jobs(const ActivityNow &now);

// The question before ORION closes over them (there is at least one). The
// second answer, in the words given ("Start anyway"), closes it all the same.
ui::DialogContent closing_question(const std::vector<OpenJob> &open, const std::string &anyway);

// The record of them, a line each, and what was in it.
std::string open_jobs_text(const std::vector<OpenJob> &open);
std::vector<OpenJob> read_open_jobs(const std::string &text);

// Of one that was cut short, for Activity: that it was, and why. And the note
// of all of them (there is at least one).
std::string cut_short_text(const OpenJob &job);
std::string cut_short_note(const std::vector<OpenJob> &jobs);

// What is left of a download that ended with ORION (<file>.part) goes, before
// another one starts: a game from RomM or from a network drive, ORION's own
// update. How many there were.
int remove_cut_off_downloads(const std::string &state_dir);

} // namespace hui::orion
