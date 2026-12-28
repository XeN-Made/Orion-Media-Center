// ORION Media Center - A game about to start: where its file is, and what is asked when it is gone.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "ui/components/dialog.hpp"

#include <cstdint>
#include <string>

namespace hui::orion
{

// A game may be listed whose file is not there: RetroArch's playlists name it
// whether or not its drive is plugged in, and a drive may be pulled out, or a
// file deleted from a PC, while ORION is open. ORION closes for a game, and
// the emulator that came up found nothing to play. So the file is looked for
// before anything else is done:
//
//   const orion::GameFile file = orion::find_game_file(title.path);
//   if (file.is == orion::GameFile::Is::moved)   ... it starts from file.path ...
//   if (file.is == orion::GameFile::Is::missing)
//       dialog.open(orion::missing_question(title.name, title.path, file.on_drive), feedback);
struct GameFile
{
    enum class Is : std::uint8_t
    {
        here,    // where the library has it, as far as ORION can tell
        moved,   // its drive is at another slot now, and the file is there
        missing, // its drive is out, or the file was moved or deleted
    };
    Is is = Is::here;
    std::string path{};    // moved: where it is
    bool on_drive = false; // moved or missing: it was on a drive, not in /data
};

// Where the file (or the folder) of a game is. Only the console's storage
// (/data) and its drives (/mnt/usb0) are the same to ORION and to every
// emulator. A file anywhere else, in a folder ORION may not enter, or on a
// slot ORION is not shown at all, is the emulator's to find: here.
// console: what comes before /data and /mnt; nothing on a console, a folder
// of its own in a test.
GameFile find_game_file(const std::string &path, const std::string &console = {});

// The question for a game whose file is missing: where it was looked for,
// and what may have happened. The second answer starts it all the same.
// Whether ORION is shown a drive that is plugged in while it is open is the
// system's affair, and the emulator, which starts afterwards, may see one
// that ORION does not.
ui::DialogContent missing_question(const std::string &name, const std::string &path, bool on_drive);

} // namespace hui::orion
