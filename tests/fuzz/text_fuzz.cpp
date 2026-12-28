// ORION Media Center - Fuzz program: readers of plain text (a player's files, servers' replies).
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/i18n.hpp"
#include "core/letters.hpp"
#include "core/local_host.hpp"
#include "core/netbios.hpp"
#include "core/own_address.hpp"
#include "core/ws_discovery.hpp"
#include "gfx/font.hpp"
#include "library/art_match.hpp"
#include "library/emulators.hpp"
#include "library/game_files.hpp"
#include "library/game_names.hpp"
#include "library/game_set.hpp"
#include "library/library.hpp"
#include "library/sleeve.hpp"
#include "orion/drives.hpp"
#include "orion/helper_watch.hpp"
#include "orion/local_ftp.hpp"
#include "orion/romm.hpp"
#include "orion/romm_saves.hpp"
#include "orion/shadowmount_api.hpp"
#include "orion/shares.hpp"
#include "orion/test_mode.hpp"
#include "orion/theme_file.hpp"
#include "orion/updates.hpp"
#include "orion/whats_new.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

using namespace hui;

namespace
{

// A face with the capitals and nothing else: nearly every text then has what
// must be drawn as something else.
gfx::Font capitals()
{
    namespace ff = gfx::font_format;
    ff::Header header{};
    header.magic = ff::kMagic;
    header.version = ff::kVersion;
    header.atlas_width = 4;
    header.atlas_height = 4;
    header.pixel_size = 10.0f;
    header.glyph_count = 26;
    std::string file(reinterpret_cast<const char *>(&header), sizeof(header));
    for (std::uint32_t c = 'A'; c <= 'Z'; ++c)
    {
        const ff::Glyph glyph{c, 0, 0, 4, 4, 0.0f, -4.0f, 6.0f};
        file.append(reinterpret_cast<const char *>(&glyph), sizeof(glyph));
    }
    file.append(16, '\x80');
    gfx::Font font;
    font.load(file);
    return font;
}

// A name from a file or a server, as it is put in order and drawn.
void draw(std::string_view name)
{
    static const gfx::Font font = capitals();
    std::vector<gfx::GlyphQuad> quads;
    font.layout(name, 0.0f, 0.0f, 20.0f, gfx::Align::center, quads);
    font.fit(name, 20.0f, 60.0f);
    font.wrap(name, 20.0f, 60.0f);
    can_be_read(name);
    name_before(name.substr(name.size() / 2), name);
}

// What a sheet, a list of discs and ORION's list of a game's files name, and
// what the names in a folder say (a line each). Files are fetched and erased
// by it, so it must not lead out of the game's folder.
void read_games_files(std::string_view text)
{
    for (const char *file : {"Vale.cue", "Vale.gdi", "Vale.ccd", "Vale.mds", "Vale.m3u"})
    {
        for (const library::NamedFile &named : library::files_named(file, text))
            library::stays_below(named.name);
    }
    const std::string folder = "/x/";
    const std::string list = folder + "Vale.m3u";
    library::GameSet set;
    if (library::parse_set(list, text, &set))
    {
        for (const std::string &file : library::set_files(list, set))
        {
            if (!file.starts_with(folder + "Vale/") || file.find("/../") != std::string::npos ||
                file.ends_with("/.."))
                __builtin_trap();
        }
        library::set_start(list, set, [](const std::string &ending) { return ending == "cue"; });
        library::GameSet again;
        if (!library::parse_set(list, library::set_text(set), &again) ||
            again.starts != set.starts || again.others != set.others)
            __builtin_trap();
    }
    const std::string sheet(text.substr(0, 2000));
    std::vector<std::string> names;
    std::vector<library::Title> titles;
    while (!text.empty() && names.size() < 40)
    {
        const std::size_t end = std::min(text.find('\n'), text.size());
        const std::string name(text.substr(0, std::min<std::size_t>(end, 200)));
        text.remove_prefix(std::min(end + 1, text.size()));
        library::Title title;
        title.path = title.rom = folder + name;
        title.name = library::rom_display_name(name, "Nintendo - Nintendo DS");
        title.system = "Sony - PlayStation";
        title.launcher = "PPSA90120";
        title.source = library::Source::image;
        library::game_part(title.rom);
        library::later_part(name);
        titles.push_back(title);
        names.push_back(name);
    }
    const auto all = [](std::size_t, std::size_t) { return true; };
    library::sheets_of_tracks(names, all);
    library::sheets_of_tracks(names, all, [&](const std::string &) { return sheet; });
    library::tell_apart(&titles);
    library::keep_best_versions(titles, "PPSA90120");
}

// What the launch helper writes for ORION: the drives it saw and why it did not run.
void read_helper(std::string_view text)
{
    const auto space_of = orion::space_from_report(std::string(text));
    for (const orion::Drive &drive : orion::find_drives({}, space_of))
    {
        if (drive.space.free > drive.space.capacity)
            __builtin_trap();
        orion::drive_name(drive.path);
        orion::format_bytes(drive.space.free);
    }
    orion::unknown_firmware(text);
}

// What a program that tests ORION writes for it: the switch and a request.
void read_requests(std::string_view text)
{
    // Whatever stands there, ORION sends its programs to this machine alone.
    const orion::TestMode mode = orion::read_test_mode(text);
    if (net::set_own_address(mode.address) && !mode.address.starts_with("127."))
        __builtin_trap();
    const std::optional<orion::DevRequest> request = orion::read_dev_request(text);
    if (!request)
        return;
    if (request->verb.empty() || request->what.empty() || request->token.empty())
        __builtin_trap();
    const orion::TestPlace place = orion::read_test_place(request->what);
    orion::same_name(place.kind, place.name);
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size)
{
    const std::string_view text(reinterpret_cast<const char *>(data), size);
    draw(text.substr(0, 200));
    read_games_files(text);
    read_helper(text);
    read_requests(text);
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
    orion::without_desmume_mark(text);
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
    // An answer begins with the number of its question.
    const auto id = static_cast<std::uint16_t>(size < 2 ? 0 : data[0] << 8 | data[1]);
    netbios_question(id, text, NetbiosAsk::file_server);
    netbios_address(id, text, 0xc0a80129u);
    netbios_machine_name(id, text);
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
    library::parse_art_tree(text);
    library::art_link(text);
    net::redirect_target(text);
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
