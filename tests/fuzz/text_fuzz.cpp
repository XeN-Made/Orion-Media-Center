// ORION Media Center - Fuzz program: readers of plain text (a player's files, servers' replies).
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/i18n.hpp"
#include "core/ws_discovery.hpp"
#include "library/art_match.hpp"
#include "library/emulators.hpp"
#include "library/library.hpp"
#include "library/sleeve.hpp"
#include "orion/local_ftp.hpp"
#include "orion/romm.hpp"
#include "orion/shadowmount_api.hpp"
#include "orion/shares.hpp"
#include "orion/theme_file.hpp"
#include "orion/updates.hpp"
#include "orion/whats_new.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

using namespace hui;

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size)
{
    const std::string_view text(reinterpret_cast<const char *>(data), size);
    const auto none = [](std::string_view) -> const orion::ThemeFile * { return nullptr; };
    std::string error;
    std::string out;
    orion::ThemeFile theme;
    if (orion::theme_text_to_json(text, &out, &error))
        orion::parse_theme(out, none, &theme, &error);
    i18n::Language language;
    i18n::parse_language(text, &language, &error);
    orion::parse_mlsd(text);
    orion::passive_port(text);
    std::size_t end = 0;
    orion::reply_code(text, &end);
    std::uint64_t named = 0;
    orion::reply_size(text, &named);
    orion::WhatsNewNotes notes;
    orion::parse_whats_new(text, &notes);
    orion::read_romm_saves(text);
    orion::read_romm_catalogue(text);
    orion::read_share_files(text);
    orion::Share share;
    orion::parse_share_address(text, &share);
    int status = 0;
    orion::parse_http_answer(text, &status, &out);
    wsd_is_computer(text);
    wsd_xaddr(text);
    wsd_endpoint(text);
    wsd_computer_name(text);
    library::Title title;
    library::parse_image_name(text, &title);
    orion::theme_file_name_ok(text);
    orion::theme_id_from_name(text);
    const std::size_t half = text.size() / 2;
    orion::compare_versions(text.substr(0, half), text.substr(half));
    orion::sum_for(text, "PPSA99062.zip");
    library::Core core;
    library::read_core_info(text, "x_libretro.info", &core);
    library::ps1_serial_in(text);
    const std::vector<std::string> pictures = library::parse_art_index(text);
    library::match_art(text.substr(0, std::min<std::size_t>(half, 200)), pictures);
    library::art_key(text);
    library::url_encode(text);
    library::gametdb_id(library::gametdb_title_index(text), "Moon Garden");
    library::rom_display_name(text);
    library::short_system_name(text);
    library::shelf_system(text);
    library::esde_system_name(text);
    library::thumbnail_name(text);
    library::art_stem(text);
    library::rom_id(text);
    library::version_score(text);
    library::opl_art_id(text);
    library::is_title_id(text);
    library::is_item_id(text);
    return 0;
}
