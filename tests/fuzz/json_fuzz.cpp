// ORION Media Center - Fuzz program: every reader of JSON text, fed the same bytes.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/emulators.hpp"
#include "library/json.hpp"
#include "library/library.hpp"
#include "orion/romm.hpp"
#include "orion/shadowmount_api.hpp"
#include "orion/steamgriddb.hpp"
#include "orion/theme_file.hpp"
#include "orion/updates.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

using namespace hui;

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size)
{
    const std::string_view text(reinterpret_cast<const char *>(data), size);
    json::Value root;
    std::string error;
    json::parse(text, &root, &error);
    library::Title title;
    library::read_param_json(text, &title);
    std::vector<library::Title> titles;
    orion::parse_shadowmount_games(text, &titles);
    orion::Release release;
    orion::parse_release(text, &release);
    std::vector<orion::RommPlatform> platforms;
    orion::parse_romm_platforms(text, &platforms);
    std::vector<orion::RommGame> games;
    long long total = 0;
    int listed = 0;
    orion::parse_romm_games(text, platforms, &games, &total, &listed);
    orion::parse_romm_pairing(text);
    std::vector<orion::RommSave> saves;
    orion::parse_romm_saves(text, false, &saves);
    orion::parse_romm_saves(text, true, &saves);
    std::vector<long long> ids;
    orion::parse_grid_search(text, &ids);
    std::vector<orion::GridCover> covers;
    orion::parse_grid_covers(text, &covers);
    orion::ThemeFile theme;
    orion::parse_theme(
        text, [](std::string_view) -> const orion::ThemeFile * { return nullptr; }, &theme, &error);
    library::Emulator emulator;
    std::vector<library::Title> roms;
    library::read_retroarch_playlist(emulator, text, "Nintendo - Game Boy Advance.lpl", &roms);
    library::read_ecam_library(emulator, text, "/nowhere", &roms);
    return 0;
}
