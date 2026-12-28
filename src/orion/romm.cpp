// ORION Media Center - RomM: the games on a RomM server, listed and downloaded.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/romm.hpp"

#include "core/i18n.hpp"
#include "core/letters.hpp"
#include "core/local_host.hpp"
#include "core/save_file.hpp"
#include "library/art_match.hpp"
#include "library/file_names.hpp"
#include "library/json.hpp"
#include "orion/reasons.hpp"
#include "orion/romm_saves.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <unordered_set>

#include <sys/stat.h>

namespace hui::orion
{

namespace
{

// A page of games comes with all their metadata (summaries, screenshots,
// every source's details): 50 of them stay well under the limit, which a
// page of 200 from a large library passed ("too large").
constexpr std::size_t kMaxAnswer = 24u << 20;
constexpr int kPage = 50;

std::string trimmed(std::string_view text)
{
    std::size_t start = 0;
    std::size_t end = text.size();
    while (start < end && std::isspace(static_cast<unsigned char>(text[start])) != 0)
        ++start;
    while (end > start && std::isspace(static_cast<unsigned char>(text[end - 1])) != 0)
        --end;
    return std::string(text.substr(start, end - start));
}

// A field of the catalogue: no tabs or new lines inside.
std::string field(std::string text)
{
    for (char &c : text)
    {
        if (c == '\t' || c == '\n' || c == '\r')
            c = ' ';
    }
    return text;
}

bool is_file(const std::string &path)
{
    struct stat info = {};
    return ::stat(path.c_str(), &info) == 0 && S_ISREG(info.st_mode) && info.st_size > 0;
}

// A name that is one entry of a folder: not empty, no slash, not "." or "..".
bool folder_name(std::string_view name)
{
    return !name.empty() && name.find('/') == std::string_view::npos && name != "." && name != "..";
}

// Whether a game is a folder on the server. Its versions say it differently: a
// folder with one file in it has said "one file" since there is a word for it,
// and one with folders in it only is neither one file nor several.
bool is_folder(const json::Value &item, const std::string &name)
{
    if (item["has_multiple_files"].bool_or(false) ||
        item["has_nested_single_file"].bool_or(false) || item["multi"].bool_or(false))
        return true;
    return !item["has_simple_single_file"].bool_or(true) &&
           item["fs_extension"].string_or(library::extension_of(name)).empty();
}

std::string picture_extension(std::string_view url)
{
    const std::size_t query = url.find('?');
    const std::string_view path = url.substr(0, query);
    const std::size_t dot = path.rfind('.');
    std::string extension = dot == std::string_view::npos ? "" : std::string(path.substr(dot));
    for (char &c : extension)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return extension == ".jpg" || extension == ".jpeg" ? ".jpg" : ".png";
}

} // namespace

std::string romm_base(std::string_view typed)
{
    std::string text = trimmed(typed);
    while (!text.empty() && text.back() == '/')
        text.pop_back();
    if (text.empty() || text.find_first_of(" \t\"'<>\\") != std::string::npos)
        return {};
    if (text.rfind("http://", 0) != 0 && text.rfind("https://", 0) != 0)
    {
        const std::string host = net::url_host("http://" + text);
        text = (net::is_local_host(host) ? "http://" : "https://") + text;
    }
    // The address alone: an /api the player typed too goes.
    if (text.size() > 4 && text.compare(text.size() - 4, 4, "/api") == 0)
        text.resize(text.size() - 4);
    return net::url_host(text).empty() ? std::string() : text;
}

std::string romm_platforms_url(const std::string &base)
{
    return base + "/api/platforms";
}

std::string romm_games_url(const std::string &base, long long platform_id, int offset, int limit)
{
    // platform_ids for RomM 4.4 and later, platform_id for the ones before.
    const std::string id = std::to_string(platform_id);
    return base + "/api/roms?platform_ids=" + id + "&platform_id=" + id +
           "&limit=" + std::to_string(limit) + "&offset=" + std::to_string(offset) +
           "&order_by=name&order_dir=asc&with_char_index=false&with_filter_values=false"
           "&with_rom_id_index=false";
}

std::string romm_content_url(const std::string &base, const RommGame &game)
{
    return base + "/api/roms/" + std::to_string(game.id) + "/content/" +
           library::url_encode(game.multi ? game.fs_name + ".zip" : game.fs_name);
}

// An address as RomM writes it, made one curl takes: its cover paths end
// "?ts=2026-10-05 03:40:07", and a space (or a name's own characters) is no
// part of an address until it is escaped. What is escaped already stays.
std::string escaped_url(std::string_view url)
{
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::string out;
    for (const char c : url)
    {
        const auto byte = static_cast<unsigned char>(c);
        if (byte <= 0x20 || byte >= 0x7f ||
            std::string_view("\"<>\\^`{|}").find(c) != std::string_view::npos)
        {
            out += '%';
            out += kHex[byte >> 4];
            out += kHex[byte & 15];
        }
        else
            out += c;
    }
    return out;
}

std::string romm_cover_url(const std::string &base, const RommGame &game)
{
    if (game.cover.empty())
        return {};
    if (game.cover.rfind("http://", 0) == 0 || game.cover.rfind("https://", 0) == 0)
        return escaped_url(game.cover);
    return base + (game.cover.front() == '/' ? "" : "/") + escaped_url(game.cover);
}

std::string romm_saves_url(const std::string &base)
{
    return base + "/api/saves";
}

std::string romm_states_url(const std::string &base)
{
    return base + "/api/states";
}

bool parse_romm_saves(std::string_view text, bool state, std::vector<RommSave> *saves)
{
    json::Value root;
    if (!json::parse(text, &root))
        return false;
    const json::Value &list = root.is_object() ? root["items"] : root;
    for (const json::Value &item : list.elements())
    {
        // Gone from the server's disk, or an upload that was cut off before
        // its first byte: there is nothing to bring.
        if (item["missing_from_fs"].bool_or(false) || item["file_size_bytes"].count_or(-1) == 0)
            continue;
        RommSave save;
        save.id = item["id"].count_or(0);
        save.rom_id = item["rom_id"].count_or(0);
        save.state = state;
        // The core that made a state, where the server says it beside the app.
        save.emulator = item["core"].string_or("");
        if (save.emulator.empty())
            save.emulator = item["emulator"].string_or("");
        save.slot = item["slot"].string_or("");
        save.file_name = item["file_name"].string_or("");
        save.size = static_cast<std::uint64_t>(item["file_size_bytes"].count_or(0));
        save.updated = item["updated_at"].string_or("");
        if (save.id > 0 && save.rom_id > 0 && !save.file_name.empty())
            saves->push_back(std::move(save));
    }
    return true;
}

std::string romm_saves_text(const std::vector<RommSave> &saves)
{
    std::string text = "# ORION's copy of the player's saves on RomM: id, game, state, size, "
                       "updated, emulator, slot, file\n";
    for (const RommSave &save : saves)
        text += std::to_string(save.id) + "\t" + std::to_string(save.rom_id) + "\t" +
                (save.state ? "1" : "0") + "\t" + std::to_string(save.size) + "\t" +
                field(save.updated) + "\t" + field(save.emulator) + "\t" + field(save.slot) + "\t" +
                field(save.file_name) + "\n";
    return text;
}

std::vector<RommSave> read_romm_saves(std::string_view text)
{
    std::vector<RommSave> saves;
    std::size_t start = 0;
    while (start < text.size())
    {
        std::size_t end = text.find('\n', start);
        if (end == std::string_view::npos)
            end = text.size();
        const std::string_view line = text.substr(start, end - start);
        start = end + 1;
        if (line.empty() || line.front() == '#')
            continue;
        std::vector<std::string> parts;
        std::size_t at = 0;
        while (parts.size() < 7)
        {
            const std::size_t tab = line.find('\t', at);
            if (tab == std::string_view::npos)
                break;
            parts.emplace_back(line.substr(at, tab - at));
            at = tab + 1;
        }
        if (parts.size() != 7)
            continue;
        parts.emplace_back(line.substr(at));
        RommSave save;
        save.id = std::atoll(parts[0].c_str());
        save.rom_id = std::atoll(parts[1].c_str());
        save.state = parts[2] == "1";
        save.size = std::strtoull(parts[3].c_str(), nullptr, 10);
        save.updated = parts[4];
        save.emulator = parts[5];
        save.slot = parts[6];
        save.file_name = parts[7];
        if (save.id > 0 && save.rom_id > 0 && !save.file_name.empty())
            saves.push_back(std::move(save));
    }
    return saves;
}

std::vector<std::string> romm_headers(const std::string &token)
{
    if (token.empty())
        return {};
    return {"Authorization: Bearer " + token};
}

std::vector<std::string> romm_headers_for(const std::string &base, const std::string &token,
                                          std::string_view url)
{
    const std::string own = base + "/";
    if (base.empty() || url.substr(0, own.size()) != own)
        return {};
    return romm_headers(token);
}

bool parse_romm_platforms(std::string_view text, std::vector<RommPlatform> *platforms)
{
    json::Value root;
    if (!json::parse(text, &root))
        return false;
    // An array of them; some versions wrap it in "items".
    const json::Value &list = root.is_object() ? root["items"] : root;
    if (list.is_object())
        return false;
    for (const json::Value &item : list.elements())
    {
        RommPlatform platform;
        platform.id = item["id"].count_or(0);
        platform.slug = item["slug"].string_or("");
        platform.fs_slug = item["fs_slug"].string_or(platform.slug);
        platform.name = item["display_name"].string_or(item["name"].string_or(platform.slug));
        platform.rom_count =
            static_cast<int>(std::min<long long>(item["rom_count"].count_or(0), 1'000'000));
        if (platform.id > 0 && !platform.fs_slug.empty())
            platforms->push_back(std::move(platform));
    }
    return true;
}

bool parse_romm_games(std::string_view text, const std::vector<RommPlatform> &platforms,
                      std::vector<RommGame> *games, long long *total, int *listed)
{
    json::Value root;
    *total = -1;
    if (listed != nullptr)
        *listed = 0;
    if (!json::parse(text, &root))
        return false;
    const json::Value &list = root.is_object() ? root["items"] : root;
    if (root.is_object())
        *total = root["total"].count_or(-1);
    for (const json::Value &item : list.elements())
    {
        if (listed != nullptr)
            ++*listed;
        // A game on a shelf at home, one RomM has only read about, one whose
        // file is gone: there is nothing of it to fetch.
        if (!item["has_file_on_disk"].bool_or(true) || item["missing_from_fs"].bool_or(false) ||
            item["is_physical"].bool_or(false) || item["is_metadata_only"].bool_or(false))
            continue;
        RommGame game;
        game.id = item["id"].count_or(0);
        game.platform_id = item["platform_id"].count_or(0);
        game.fs_slug = item["platform_fs_slug"].string_or("");
        for (const RommPlatform &platform : platforms)
        {
            if (game.fs_slug.empty() && platform.id == game.platform_id)
                game.fs_slug = platform.fs_slug;
        }
        game.fs_name = item["fs_name"].string_or("");
        // One it did not identify, or knows by a name that cannot be read
        // here, goes by its file's.
        game.name = name_to_show(
            {item["name"].string_or(""), item["fs_name_no_ext"].string_or(""), game.fs_name});
        game.size = static_cast<std::uint64_t>(item["fs_size_bytes"].count_or(0));
        game.cover = item["path_cover_large"].string_or(item["path_cover_small"].string_or(""));
        game.multi = is_folder(item, game.fs_name);
        // Both name a place under ORION's RomM folder: neither may be a path.
        if (game.id > 0 && folder_name(game.fs_name) && folder_name(game.fs_slug))
            games->push_back(std::move(game));
    }
    return true;
}

std::string parse_romm_pairing(std::string_view text)
{
    json::Value root;
    if (!json::parse(text, &root) || !root.is_object())
        return {};
    std::string token = root["raw_token"].string_or("");
    return token.find_first_of(" \t\r\n") == std::string::npos ? token : std::string();
}

std::string romm_catalogue_text(const std::vector<RommGame> &games)
{
    std::string text = "# ORION's copy of the RomM server's games: id, system id, system folder, "
                       "size, several files, name, file, cover\n";
    for (const RommGame &game : games)
        text += std::to_string(game.id) + "\t" + std::to_string(game.platform_id) + "\t" +
                field(game.fs_slug) + "\t" + std::to_string(game.size) + "\t" +
                (game.multi ? "1" : "0") + "\t" + field(game.name) + "\t" + field(game.fs_name) +
                "\t" + field(game.cover) + "\n";
    return text;
}

std::vector<RommGame> read_romm_catalogue(std::string_view text)
{
    std::vector<RommGame> games;
    std::unordered_set<std::string> folders; // the games that are one
    std::size_t start = 0;
    while (start < text.size())
    {
        std::size_t end = text.find('\n', start);
        if (end == std::string_view::npos)
            end = text.size();
        const std::string_view line = text.substr(start, end - start);
        start = end + 1;
        if (line.empty() || line.front() == '#')
            continue;
        std::vector<std::string> parts;
        std::size_t at = 0;
        while (parts.size() < 7)
        {
            const std::size_t tab = line.find('\t', at);
            if (tab == std::string_view::npos)
                break;
            parts.emplace_back(line.substr(at, tab - at));
            at = tab + 1;
        }
        if (parts.size() != 7)
            continue;
        parts.emplace_back(line.substr(at));
        RommGame game;
        game.id = std::atoll(parts[0].c_str());
        game.platform_id = std::atoll(parts[1].c_str());
        game.fs_slug = parts[2];
        game.size = std::strtoull(parts[3].c_str(), nullptr, 10);
        game.multi = parts[4] == "1";
        game.name = parts[5];
        game.fs_name = parts[6];
        game.cover = parts[7];
        if (game.id > 0 && folder_name(game.fs_slug) && folder_name(game.fs_name))
        {
            if (game.multi)
                folders.insert(game.fs_slug + "/" + game.fs_name);
            games.push_back(std::move(game));
        }
    }
    // "Vale.m3u" beside the folder "Vale", its discs in there: one game, and
    // the folder has all of it.
    std::erase_if(games,
                  [&folders](const RommGame &game)
                  {
                      return !game.multi && library::extension_of(game.fs_name) == "m3u" &&
                             folders.count(game.fs_slug + "/" +
                                           std::string(library::stem_of(game.fs_name))) != 0;
                  });
    return games;
}

std::string romm_pair(const HttpPost &post, const std::string &base, const std::string &code,
                      std::string *token)
{
    const std::string cleaned = trimmed(code);
    if (base.empty())
        return "no RomM address";
    if (cleaned.empty() || cleaned.find_first_of("\"\\\r\n") != std::string::npos)
        return "no pairing code";
    std::string answer;
    std::string error;
    if (!post(base + "/api/client-tokens/exchange", {"Content-Type: application/json"},
              "{\"code\": \"" + cleaned + "\"}", 64u << 10, &answer, &error))
        return error.empty() ? "the server did not answer" : error;
    *token = parse_romm_pairing(answer);
    return token->empty() ? "the server did not give a token" : std::string();
}

std::string romm_game_path(const std::string &folder, const RommGame &game)
{
    return folder + "/" + game.fs_slug + "/" + game.fs_name + (game.multi ? ".m3u" : "");
}

std::string romm_game_place(const std::string &folder, const RommGame &game, FilesHere *files)
{
    std::string path = romm_game_path(folder, game);
    if (!game.multi || files->has(path))
        return path;
    const std::string name = path.substr(0, path.size() - 4);
    if (files->has(name + ".zip"))
        return name + ".zip";
    return files->has(name) && is_file(name) ? name : path;
}

bool is_older_copy(const library::Title &title)
{
    return romm_id_from_url(title.remote) > 0 && title.remote.ends_with(".zip") &&
           library::extension_of(title.path) != "m3u" &&
           library::file_of(title.remote) != library::url_encode(library::file_of(title.path));
}

bool is_romm_copy(const std::string &state_dir, const std::string &file)
{
    return !state_dir.empty() && file.rfind(romm_folder(state_dir) + "/games/", 0) == 0;
}

std::string romm_folder(const std::string &state_dir)
{
    return state_dir + "/romm";
}

std::vector<library::RemoteGame> romm_remote_games(const std::vector<RommGame> &games,
                                                   const std::string &base,
                                                   const std::string &state_dir)
{
    std::vector<library::RemoteGame> out;
    const std::string folder = romm_folder(state_dir);
    FilesHere files; // a system's folder is read once, not asked for each game
    for (const RommGame &game : games)
    {
        library::RemoteGame remote;
        remote.system_folder = game.fs_slug;
        remote.name = game.name;
        remote.path = romm_game_place(folder + "/games", game, &files);
        remote.remote = romm_content_url(base, game);
        const std::string url = romm_cover_url(base, game);
        remote.cover = url;
        // One an older ORION downloaded: used when no emulator has art.
        if (!url.empty())
        {
            const std::string cover =
                folder + "/covers/" + std::to_string(game.id) + picture_extension(url);
            if (is_file(cover))
                remote.icon = cover;
        }
        out.push_back(std::move(remote));
    }
    return out;
}

RommSync::RommSync(HttpGetWith get) : get_(std::move(get))
{
}

RommSync::~RommSync()
{
    cancel_ = true;
    wait();
}

void RommSync::wait()
{
    if (worker_.joinable())
        worker_.join();
}

RommSync::Progress RommSync::progress() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return progress_;
}

bool RommSync::start(std::string base, std::string token, std::string state_dir, bool saves_only)
{
    if (running_.load() || base.empty() || token.empty() || state_dir.empty())
        return false;
    wait();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        progress_ = Progress();
        progress_.saves_only = saves_only;
    }
    cancel_ = false;
    running_ = true;
    worker_ = std::thread([this, base = std::move(base), token = std::move(token),
                           state_dir = std::move(state_dir), saves_only]()
                          { run(base, token, state_dir, saves_only); });
    return true;
}

void RommSync::run(std::string base, std::string token, std::string state_dir, bool saves_only)
{
    const std::vector<std::string> headers = romm_headers(token);
    const auto fail = [&](const std::string &error)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (progress_.error.empty())
            progress_.error = error;
    };
    // The player's saves and save states: a short list, read whole each time.
    const auto read_saves = [&]()
    {
        std::string body;
        std::string error;
        std::vector<RommSave> saves;
        const bool read = get_(romm_saves_url(base), headers, kMaxAnswer, &body, &error) &&
                          parse_romm_saves(body, false, &saves) &&
                          get_(romm_states_url(base), headers, kMaxAnswer, &body, &error) &&
                          parse_romm_saves(body, true, &saves);
        if (!read)
        {
            // Kept apart from the games' failures: the list is written
            // without the saves, and the library reads it.
            std::lock_guard<std::mutex> lock(mutex_);
            progress_.saves_error = error.empty() ? std::string("not a list") : error;
            return;
        }
        save::write_atomic(state_dir + "/romm-saves.tsv", romm_saves_text(saves));
        std::lock_guard<std::mutex> lock(mutex_);
        progress_.saves = static_cast<int>(saves.size());
    };
    const auto work = [&]()
    {
        std::string body;
        std::string error;
        std::vector<RommPlatform> platforms;
        if (!get_(romm_platforms_url(base), headers, kMaxAnswer, &body, &error))
            return fail(error);
        if (!parse_romm_platforms(body, &platforms))
            return fail("the server's answer is not a list of systems");
        {
            std::lock_guard<std::mutex> lock(mutex_);
            progress_.platforms = static_cast<int>(platforms.size());
            progress_.total = 0;
            for (const RommPlatform &platform : platforms)
                progress_.total += platform.rom_count;
        }
        std::vector<RommGame> games;
        // A system that cannot be read keeps what the last sync had of it;
        // the others go on.
        std::string old_text;
        save::read_file(state_dir + "/romm-games.tsv", &old_text, 32u << 20);
        const std::vector<RommGame> old = read_romm_catalogue(old_text);
        // A sync that stopped part way (ORION closed, the server went away)
        // goes on from the systems it had read: a large library is not read
        // again from the start. Its progress is the systems done and their
        // games, kept for two days and for this server only.
        const std::string done_path = state_dir + "/romm-sync-done.txt";
        const std::string part_path = state_dir + "/romm-sync-games.tsv";
        std::vector<long long> done;
        {
            std::string text;
            if (save::read_file(done_path, &text, 1u << 20) &&
                save::is_recent(done_path, 2 * 24 * 3600) && text.rfind(base + "\n", 0) == 0)
            {
                for (std::size_t at = text.find('\n') + 1; at < text.size();)
                {
                    std::size_t end = text.find('\n', at);
                    if (end == std::string::npos)
                        end = text.size();
                    const long long id = std::atoll(text.substr(at, end - at).c_str());
                    if (id > 0)
                        done.push_back(id);
                    at = end + 1;
                }
                std::string part;
                save::read_file(part_path, &part, 32u << 20);
                for (RommGame &game : read_romm_catalogue(part))
                {
                    if (std::find(done.begin(), done.end(), game.platform_id) != done.end())
                        games.push_back(std::move(game));
                }
            }
        }
        {
            std::lock_guard<std::mutex> lock(mutex_);
            progress_.resumed = static_cast<int>(done.size());
            progress_.games = static_cast<int>(games.size());
        }
        const auto keep_progress = [&]()
        {
            std::string text = base + "\n";
            for (const long long id : done)
                text += std::to_string(id) + "\n";
            save::write_atomic(part_path, romm_catalogue_text(games));
            save::write_atomic(done_path, text);
        };
        for (const RommPlatform &platform : platforms)
        {
            if (platform.rom_count == 0 ||
                std::find(done.begin(), done.end(), platform.id) != done.end())
                continue;
            const std::size_t first = games.size();
            bool read = true;
            // A server that answers every offset with a full page would go on
            // for ever: no system has this many games.
            constexpr int kMostGames = 200000;
            for (int offset = 0; !cancel_.load() && offset < kMostGames; offset += kPage)
            {
                long long total = -1;
                int listed = 0;
                const bool got_page = get_(romm_games_url(base, platform.id, offset, kPage),
                                           headers, kMaxAnswer, &body, &error);
                if (!got_page || !parse_romm_games(body, platforms, &games, &total, &listed))
                {
                    fail(platform.name + ": " +
                         (got_page ? std::string("the answer is not a list of games") : error));
                    games.resize(first);
                    for (const RommGame &game : old)
                    {
                        if (game.platform_id == platform.id)
                            games.push_back(game);
                    }
                    // Counted too: the sync's line says how many the list holds.
                    std::lock_guard<std::mutex> lock(mutex_);
                    progress_.games = static_cast<int>(games.size());
                    read = false;
                    break;
                }
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    progress_.games = static_cast<int>(games.size());
                }
                // A short page, or as many as the server counts: the last. By
                // what the page held, not what was kept of it: a full page
                // with a game left out is not the end of the system.
                if (listed < kPage || (total >= 0 && offset + listed >= total))
                    break;
            }
            if (read && !cancel_.load())
            {
                done.push_back(platform.id);
                keep_progress();
            }
        }
        if (cancel_.load())
            return fail("stopped");
        // Whole: the progress is not needed any more.
        std::remove(done_path.c_str());
        std::remove(part_path.c_str());
        // Without the saves the games are listed all the same.
        read_saves();
        const std::string written =
            save::write_atomic(state_dir + "/romm-games.tsv", romm_catalogue_text(games));
        if (!written.empty())
            return fail(written);
        {
            std::lock_guard<std::mutex> lock(mutex_);
            progress_.listed = true;
        }
        // No covers here: most of a large library's games are on the
        // console already, with their emulators' art. The box art downloader
        // fetches RomM's cover for a game listed without any (ArtJob::first_url).
    };
    if (saves_only)
        read_saves();
    else
        work();
    running_ = false;
    finished_ = true;
}

namespace
{

// "120 games on 3 systems", each count in its own number: a server with one
// system read "on 1 systems".
struct SyncCounts
{
    std::string games;
    std::string systems;
};

SyncCounts sync_counts(const RommSync::Progress &sync)
{
    return {i18n::plural(sync.games, "{0} game", "{0} games"),
            i18n::plural(sync.platforms, "on {0} system", "on {0} systems")};
}

// A token without the right to read saves gets 401 or 403.
bool refused(const std::string &error)
{
    return error.find("HTTP 401") != std::string::npos ||
           error.find("HTTP 403") != std::string::npos;
}

std::string saves_failure(const RommSync::Progress &done)
{
    return done.saves_error.empty()
               ? std::string()
               : i18n::trf("RomM saves could not be read: {0}", {reason(done.saves_error)});
}

} // namespace

std::string romm_progress_text(const RommSync::Progress &now)
{
    const SyncCounts counts = sync_counts(now);
    if (now.resumed > 0)
        return i18n::trf("{0} {1} so far, going on from {2} read before…",
                         {counts.games, counts.systems, std::to_string(now.resumed)});
    return i18n::trf("{0} {1} so far…", {counts.games, counts.systems});
}

std::string romm_result_text(const RommSync::Progress &done)
{
    const std::string saves =
        done.saves >= 0 ? i18n::plural(done.saves, "{0} save", "{0} saves") : std::string();
    const std::string hint =
        refused(done.error) || refused(done.saves_error)
            ? "  ·  " + i18n::tr("Pair again with a token that may read saves "
                                 "(RomM: Client tokens, the assets.read permission)")
            : std::string();
    if (done.saves_only)
        return (done.saves >= 0 ? i18n::trf("{0} on RomM", {saves}) : saves_failure(done)) + hint;
    if (!done.listed)
        return i18n::trf("Last sync failed: {0}", {reason(done.error)}) + hint;
    // Listed: what could not be read comes after the counts, not in place of
    // them ("failed" was said of a sync whose games are there).
    const SyncCounts counts = sync_counts(done);
    std::string text =
        done.saves >= 0
            ? i18n::trf("Last sync: {0} {1}, {2}", {counts.games, counts.systems, saves})
            : i18n::trf("Last sync: {0} {1}", {counts.games, counts.systems});
    if (!done.error.empty())
        text += "  ·  " + reason(done.error);
    // The row is one line, cut where it ends. Saves the token may not read
    // are said by what to do about them, which is the longer and the more
    // useful (the note has the server's answer); others by the reason.
    if (!hint.empty())
        return text + hint;
    if (const std::string no_saves = saves_failure(done); !no_saves.empty())
        text += "  ·  " + no_saves;
    return text;
}

std::string romm_failure_note(const RommSync::Progress &done)
{
    if (!done.error.empty())
        return i18n::trf("RomM: {0}", {reason(done.error)});
    return saves_failure(done);
}

} // namespace hui::orion
