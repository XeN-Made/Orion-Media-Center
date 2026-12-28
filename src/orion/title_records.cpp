// ORION Media Center - The games the player has something of: stars, names, tabs, play records.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/title_records.hpp"

#include "core/save_file.hpp"
#include "library/json.hpp"
#include "library/library.hpp"
#include "orion/prefs.hpp"

#include <cstddef>
#include <string_view>
#include <unordered_set>

namespace hui::orion
{

namespace
{

constexpr std::size_t kMaxFile = 4u << 20;

// Every ID of a game for an emulator in a text: "rom-" and twelve digits.
void add_ids(std::string_view text, std::unordered_set<std::string> *ids)
{
    constexpr std::string_view kStart = "rom-";
    for (std::size_t at = text.find(kStart); at != std::string_view::npos;
         at = text.find(kStart, at + 1))
    {
        const std::string_view id = text.substr(at, 16);
        if (library::is_item_id(id))
            ids->emplace(id);
    }
}

} // namespace

library::TitleRecords read_title_records(const std::string &state_dir, const std::string &app_dir)
{
    library::TitleRecords records;
    std::string text;
    if (!state_dir.empty())
    {
        if (save::read_file(state_dir + "/library.json", &text, kMaxPrefsFile))
        {
            add_ids(text, &records.kept);
            json::Value prefs;
            if (json::parse(text, &prefs))
            {
                for (const json::Value &id : prefs["hidden_titles"].elements())
                    add_ids(id.string_or(""), &records.hidden);
            }
        }
        if (save::read_file(state_dir + "/favourites.json", &text, kMaxFile))
            add_ids(text, &records.kept);
        for (const char *folder : {"/custom-art", "/hover-music", "/case-scans"})
        {
            for (const save::DirectoryEntry &entry : save::list_directory(state_dir + folder))
                add_ids(entry.name, &records.kept);
        }
    }
    for (const std::string &folder : {app_dir, state_dir})
    {
        if (!folder.empty() && save::read_file(folder + "/play-log.txt", &text, kMaxFile))
            add_ids(text, &records.played);
    }
    return records;
}

} // namespace hui::orion
