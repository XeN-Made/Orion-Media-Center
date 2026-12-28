// ORION Media Center - A game about to start: where its file is, and what is asked when it is gone.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/missing_file.hpp"

#include "core/i18n.hpp"
#include "library/drive_games.hpp"

#include <cerrno>
#include <cstddef>
#include <sys/stat.h>
#include <vector>

namespace hui::orion
{

namespace
{

// 0 when it is there, else why not.
int look_at(const std::string &path)
{
    struct stat info = {};
    return ::stat(path.c_str(), &info) == 0 ? 0 : errno;
}

} // namespace

GameFile find_game_file(const std::string &path, const std::string &console)
{
    GameFile file;
    const int error = look_at(path);
    if (error == 0 || error == EACCES || error == EPERM)
        return file;
    const std::vector<std::string> others = library::at_other_slots(path, console + "/mnt");
    const bool on_drive = !others.empty();
    if (!on_drive && path.rfind(console + "/data/", 0) != 0)
        return file;
    for (const std::string &other : others)
    {
        if (look_at(other) == 0)
        {
            file.is = GameFile::Is::moved;
            file.path = other;
            file.on_drive = true;
            return file;
        }
    }
    // The slot itself ("/mnt/usb0"), or /data. A slot with no drive in it is
    // an empty folder; one that is not there at all says that ORION is not
    // shown the console's drives, and nothing about this one.
    const std::size_t first = console.size() + (on_drive ? std::string("/mnt/").size() : 1);
    if (look_at(path.substr(0, path.find('/', first))) == ENOENT)
        return file;
    file.is = GameFile::Is::missing;
    file.on_drive = on_drive;
    return file;
}

ui::DialogContent missing_question(const std::string &name, const std::string &path, bool on_drive)
{
    ui::DialogContent content;
    content.icon = ui::StatusKind::warning;
    content.title = i18n::trf("The file of {0} is not there", {name});
    content.title_name = name;
    content.body =
        on_drive ? i18n::trf("ORION looked for it here:\n{0}\nIs its drive plugged in?", {path})
                 : i18n::trf("ORION looked for it here:\n{0}\nIt was moved or deleted.", {path});
    content.buttons = {{i18n::tr("Cancel")},
                       {i18n::tr("Start anyway"), ui::ButtonKind::primary, false}};
    content.default_button = 0;
    return content;
}

} // namespace hui::orion
