// ORION Media Center - Fuzz program: the files ORION keeps, which a player may edit or break.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/save_file.hpp"
#include "library/favourites.hpp"
#include "orion/look.hpp"
#include "orion/prefs.hpp"
#include "orion/shares.hpp"
#include "orion/theme_file.hpp"
#include "orion/title_records.hpp"
#include "orion/tried_list.hpp"
#include "orion/unfinished.hpp"
#include "scratch.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

using namespace hui;

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size)
{
    static const std::string dir = fuzz::scratch_folder("kept-files");
    static const bool made = save::ensure_directory(dir);
    (void)made;
    const std::string_view bytes(reinterpret_cast<const char *>(data), size);
    for (const char *file :
         {"/library.json", "/favourites.json", "/shares.json", "/theme.json", "/play-log.txt"})
        save::write_atomic(dir + file, bytes);
    orion::read_title_records(dir, dir);
    const orion::LibraryPrefs prefs = orion::load_prefs(dir);
    orion::save_prefs(dir, prefs);
    orion::load_prefs(dir); // what it wrote itself must read back
    library::load_favourites(dir);
    orion::load_shares(dir);
    static orion::ThemeLibrary themes;
    static const bool loaded = (themes.load(dir + "/none", dir + "/none"), true);
    (void)loaded;
    orion::load_look(dir, themes);
    save::write_atomic(dir + "/tried.txt", bytes);
    orion::read_tried(dir + "/tried.txt", 1800000000);
    orion::add_tried(dir + "/tried.txt", {"rom-1"}, 1800000000);
    // What ORION was closed over (unfinished.txt).
    orion::open_jobs_text(orion::read_open_jobs(std::string(bytes)));
    return 0;
}
