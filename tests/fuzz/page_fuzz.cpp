// ORION Media Center - Fuzz program: the page served on the home network and the readers around it.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/qr.hpp"
#include "core/save_file.hpp"
#include "core/settings.hpp"
#include "core/version.hpp"
#include "library/library.hpp"
#include "orion/art_fetcher.hpp"
#include "orion/game_install.hpp"
#include "orion/key_page.hpp"
#include "orion/package_server.hpp"
#include "orion/playtime.hpp"
#include "orion/romm_saves.hpp"
#include "orion/sizes.hpp"
#include "orion/theme_browser.hpp"
#include "scratch.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

using namespace hui;

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size)
{
    static const std::string dir = fuzz::scratch_folder("page");
    static const bool made = save::ensure_directory(dir);
    (void)made;
    const std::string_view text(reinterpret_cast<const char *>(data), size);
    bool saved = false;
    bool shares = false;
    orion::answer_key_request(text, dir, &saved, &shares, nullptr);
    orion::request_complete(text);
    orion::form_from_this_page(text);
    std::string value;
    orion::form_value(text, "steamgriddb", &value);
    orion::form_value(text, "smb_address", &value);
    const std::string line(text.substr(0, text.find('\n')));
    orion::request_path(line);
    std::uint64_t first = 0;
    std::uint64_t last = 0;
    orion::parse_range(line, 1000000, &first, &last);
    orion::PlayLog log = orion::read_play_log(text);
    orion::merge_system_play_time(text, &log);
    orion::parse_date_time(text);
    orion::parse_sizes(text);
    orion::parse_theme_index(text);
    orion::pick_xboxunity_cover(text);
    orion::retroarch_stem(text);
    orion::retroarch_core_key(text);
    orion::romm_id_from_url(text);
    orion::install_kind(text);
    orion::install_name(text);
    Settings settings;
    decode_settings(text, &settings);
    content_version(text);
    QrCode code;
    make_qr(text.substr(0, 600), &code);
    library::Library lib;
    library::merge_registered(lib, text, dir + "/icons", "PPSA99062");
    return 0;
}
