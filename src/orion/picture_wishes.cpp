// ORION Media Center - What the library's screen asks to be shown and copied.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/picture_wishes.hpp"

#include "orion/backdrop_copies.hpp"

#include <algorithm>
#include <sys/stat.h>

namespace hui::orion
{
namespace
{

bool exists(const std::string &file)
{
    struct stat info = {};
    return ::stat(file.c_str(), &info) == 0;
}

// The system keeps files of the titles it can start: not of a game for an
// emulator, nor of a program for the ELF loader.
bool system_knows(const library::Title &title)
{
    return !title.is_rom() && title.source != library::Source::payload;
}

} // namespace

Cells cells_near(int focus, int columns, int count, int rows_before, int rows_after)
{
    columns = std::max(1, columns);
    Cells cells;
    cells.first = std::max(0, focus - focus % columns - rows_before * columns);
    cells.last = std::max(cells.first, std::min(count, focus + rows_after * columns));
    return cells;
}

TileCrop crop_to_tile(int width, int height, float tile_aspect)
{
    const float picture = static_cast<float>(width) / static_cast<float>(std::max(1, height));
    const float tile = std::max(0.2f, tile_aspect);
    TileCrop crop;
    if (picture > tile)
    {
        const float keep = tile / picture;
        crop.uv.x = (1.0f - keep) * 0.5f;
        crop.uv.w = keep;
    }
    crop.aspect = std::min(picture, tile);
    return crop;
}

std::vector<std::string> backdrops_wanted(const std::vector<library::Title> &titles,
                                          const std::string &folder)
{
    std::vector<std::string> ids;
    for (const library::Title &title : titles)
    {
        if (!system_knows(title))
            continue;
        if (title.source == library::Source::folder &&
            (exists(title.path + "/sce_sys/pic0.png") || exists(title.path + "/sce_sys/pic1.png")))
            continue;
        if (still_none(folder + "/" + title.id + ".none"))
            continue;
        ids.push_back(title.id);
    }
    return ids;
}

std::vector<std::string> icons_wanted(const std::vector<library::Title> &titles,
                                      const std::string &folder)
{
    std::vector<std::string> ids;
    for (const library::Title &title : titles)
    {
        // Before any file is looked for: there may be thousands of games.
        if (!system_knows(title))
            continue;
        // A copy made before is in the run too: it is fetched again when
        // the system's picture changed (orion/backdrop_copies.hpp).
        const bool copied = exists(folder + "/" + title.id + ".png");
        // "The system has none" holds for a while only, as it does for the
        // backgrounds: held for good, a game marked so in a bad moment
        // never got its picture.
        if ((!copied && title.icon.find("/icon-cache/") == std::string::npos) ||
            still_none(folder + "/" + title.id + ".none"))
            continue;
        ids.push_back(title.id);
    }
    return ids;
}

std::vector<std::string> songs_wanted(const std::vector<library::Title> &titles,
                                      const std::string &folder)
{
    std::vector<std::string> ids;
    for (const library::Title &title : titles)
    {
        if (system_knows(title) && !exists(title.path + "/sce_sys/snd0.at9") &&
            !still_none(folder + "/" + title.id + ".none"))
            ids.push_back(title.id);
    }
    return ids;
}

std::string wide_source(const library::Title &title, const std::string &wide_folder,
                        const std::string &backdrop_folder)
{
    if (exists(wide_folder + "/" + title.id + ".tga") ||
        still_none(wide_folder + "/" + title.id + ".none"))
        return {};
    for (const std::string &file :
         {title.path + "/sce_sys/pic0.png", backdrop_folder + "/" + title.id + ".png"})
    {
        if (exists(file))
            return file;
    }
    return {};
}

} // namespace hui::orion
