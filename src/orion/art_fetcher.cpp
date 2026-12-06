// ORION Media Center - ORION's box art downloader: libretro thumbnails for RetroArch's games.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/art_fetcher.hpp"

#include "core/save_file.hpp"
#include "core/zip.hpp"
#include "library/art_match.hpp"
#include "library/json.hpp"
#include "library/sleeve.hpp"
#include "orion/wide_copies.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <map>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>

namespace hui::orion
{

namespace
{

// An index page lists every picture of a system: a few hundred kilobytes for
// the big sets. A box is rarely over a megabyte.
constexpr std::size_t kMaxIndex = 16u << 20;
constexpr std::size_t kMaxPicture = 8u << 20;
// After this many failures in a row the network is taken to be gone.
constexpr int kGiveUpAfter = 3;

void append_line(const std::string &path, const std::string &line)
{
    if (path.empty())
        return;
    const int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (fd < 0)
        return;
    const std::string text = line + "\n";
    const ssize_t written = ::write(fd, text.data(), text.size());
    (void)written;
    ::close(fd);
}

bool is_png(const std::string &bytes)
{
    return bytes.size() > 8 && bytes.compare(0, 8, "\x89PNG\r\n\x1a\n", 8) == 0;
}

// GameTDB's covers are JPEG. They keep the target's .png name, where
// attach_rom_art looks; the decoder goes by the bytes, not the name.
bool is_picture(const std::string &bytes)
{
    return is_png(bytes) || (bytes.size() > 3 && bytes.compare(0, 3, "\xff\xd8\xff", 3) == 0);
}

// XboxUnity, where PS5X360 (and Aurora) find covers, by the game's title ID.
constexpr const char *kXboxUnity = "https://xboxunity.net/Resources/Lib/";
constexpr const char *kXbox360 = "Microsoft - Xbox 360";
constexpr const char *kPs2 = "Sony - PlayStation 2";
constexpr const char *kPs1 = "Sony - PlayStation";
// How tall a full cover put together here is, in pixels.
constexpr int kSleeveHeight = 560;

// GameTDB's Switch list: about 3.5 MB zipped, read once, then kept as a
// small index beside the Switch covers.
constexpr const char *kSwitchList = "https://www.gametdb.com/switchtdb.zip?LANG=EN";
constexpr std::size_t kMaxSwitchIndex = 4u << 20;

// The server answered that it has no such page (404, 403...): the network
// works, the source has nothing there.
bool not_there(const std::string &error)
{
    return error.rfind("HTTP 4", 0) == 0;
}

// The art server built in (docs/platform/ART_SERVER.md). A player's own
// goes in <state_dir>/art-server.txt; "off" there asks none.
constexpr const char *kArtServer = "https://art.orion.gripe";

} // namespace

std::string art_server_address(const std::string &state_dir)
{
    std::string address;
    if (!state_dir.empty() && save::read_file(state_dir + "/art-server.txt", &address, 512))
    {
        // Its first line, nothing round it, no slash at its end.
        address = address.substr(0, address.find_first_of("\r\n"));
        while (!address.empty() && (address.back() == ' ' || address.back() == '/'))
            address.pop_back();
        if (address.rfind("https://", 0) == 0 || address.rfind("http://", 0) == 0)
            return address;
        if (address == "off")
            return {};
    }
    return kArtServer;
}

std::string pick_xboxunity_cover(std::string_view json)
{
    json::Value root;
    if (!json::parse(json, &root) || !root.is_object())
        return "";
    std::string best;
    int best_score = -1;
    for (const json::Value &cover : root["Covers"].elements())
    {
        const std::string id = cover["CoverID"].string_or("");
        if (id.empty() || id.find_first_not_of("0123456789") != std::string::npos)
            continue;
        // Ratings are 1 to 5; an official scan outranks any of them.
        const std::string rating = cover["Rating"].string_or("");
        int score =
            rating.size() == 1 && rating[0] >= '0' && rating[0] <= '9' ? rating[0] - '0' : 0;
        if (cover["Official"].string_or("") == "1")
            score += 10;
        if (score > best_score)
        {
            best = id;
            best_score = score;
        }
    }
    return best;
}

bool front_of_sleeve(const library::Image &sleeve, library::Image *front)
{
    *front = library::Image();
    if (sleeve.width <= 0 || sleeve.height <= 0 ||
        sleeve.rgba.size() != static_cast<std::size_t>(sleeve.width) * sleeve.height * 4)
        return false;
    if (sleeve.width <= sleeve.height)
    {
        *front = sleeve;
        return true;
    }
    // A case's front is 13.5 by 19 cm.
    const int width = std::min(sleeve.width, (sleeve.height * 135 + 95) / 190);
    front->width = width;
    front->height = sleeve.height;
    front->rgba.resize(static_cast<std::size_t>(width) * sleeve.height * 4);
    const std::size_t row = static_cast<std::size_t>(width) * 4;
    const std::size_t from = static_cast<std::size_t>(sleeve.width - width) * 4;
    for (int y = 0; y < sleeve.height; ++y)
    {
        const std::size_t line = static_cast<std::size_t>(y) * sleeve.width * 4;
        std::copy_n(sleeve.rgba.begin() + static_cast<std::ptrdiff_t>(line + from), row,
                    front->rgba.begin() + static_cast<std::ptrdiff_t>(y * row));
    }
    return true;
}

bool make_directories(const std::string &path)
{
    for (std::size_t at = 1; at <= path.size(); ++at)
    {
        if (at != path.size() && path[at] != '/')
            continue;
        const std::string part = path.substr(0, at);
        if (::mkdir(part.c_str(), 0777) != 0 && errno != EEXIST)
            return false;
    }
    struct stat info = {};
    return ::stat(path.c_str(), &info) == 0 && S_ISDIR(info.st_mode);
}

ArtFetcher::ArtFetcher(HttpGet get) : get_(std::move(get))
{
}

ArtFetcher::~ArtFetcher()
{
    cancel();
}

bool ArtFetcher::start(std::vector<ArtJob> jobs, std::string log_path)
{
    if (running_.load())
        return false;
    if (worker_.joinable())
        worker_.join();
    cancel_ = false;
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        progress_ = Progress();
        // A job for a full cover alone is not box art: not counted.
        progress_.total = static_cast<int>(std::count_if(
            jobs.begin(), jobs.end(), [](const ArtJob &job) { return !job.full_only; }));
        progress_.jobs = static_cast<int>(jobs.size());
        finished_ = false;
        names_.clear();
        for (const ArtJob &job : jobs)
            names_.push_back(!job.name.empty() ? job.name
                                               : job.rom_file.substr(0, job.rom_file.rfind('.')));
    }
    running_ = true;
    worker_ = std::thread([this, jobs = std::move(jobs), log = std::move(log_path)]() mutable
                          { run(std::move(jobs), std::move(log)); });
    return true;
}

ArtFetcher::Progress ArtFetcher::progress() const
{
    const std::lock_guard<std::mutex> lock(mutex_);
    return progress_;
}

std::vector<std::string> ArtFetcher::waiting(std::size_t most) const
{
    const std::lock_guard<std::mutex> lock(mutex_);
    const auto from = std::min(names_.size(), static_cast<std::size_t>(progress_.done));
    const auto to = std::min(names_.size(), from + most);
    return {names_.begin() + static_cast<std::ptrdiff_t>(from),
            names_.begin() + static_cast<std::ptrdiff_t>(to)};
}

std::vector<ArtFound> ArtFetcher::take_found()
{
    const std::lock_guard<std::mutex> lock(mutex_);
    return std::exchange(found_, {});
}

bool ArtFetcher::take_finished()
{
    const std::lock_guard<std::mutex> lock(mutex_);
    return std::exchange(finished_, false);
}

std::vector<std::string> ArtFetcher::take_missing()
{
    const std::lock_guard<std::mutex> lock(mutex_);
    return std::exchange(missing_, {});
}

std::vector<std::string> ArtFetcher::take_missing_full()
{
    const std::lock_guard<std::mutex> lock(mutex_);
    return std::exchange(missing_full_, {});
}

std::vector<std::string> ArtFetcher::take_missing_disc()
{
    const std::lock_guard<std::mutex> lock(mutex_);
    return std::exchange(missing_disc_, {});
}

void ArtFetcher::cancel()
{
    cancel_ = true;
    wait();
}

void ArtFetcher::wait()
{
    if (worker_.joinable())
        worker_.join();
}

const std::string &ArtFetcher::switch_ids(const ArtJob &job, const std::string &log_path)
{
    if (switch_loaded_)
        return switch_index_;
    switch_loaded_ = true;
    const std::size_t slash = job.target.rfind('/');
    const std::string folder = slash == std::string::npos ? "." : job.target.substr(0, slash);
    const std::string cache = folder + "/gametdb-switch.tsv";
    if (save::read_file(cache, &switch_index_, kMaxSwitchIndex) && !switch_index_.empty())
        return switch_index_;
    switch_index_.clear();
    std::string archive;
    std::string error;
    if (!get_(kSwitchList, kMaxIndex, &archive, &error))
    {
        append_line(log_path, "GameTDB's Switch list: " + error);
        return switch_index_;
    }
    unzip(
        archive,
        [&](const std::string &name, std::string_view data)
        {
            if (name == "switchtdb.xml")
                switch_index_ = library::gametdb_title_index(data);
            return true;
        },
        &error);
    std::string().swap(archive);
    if (!switch_index_.empty() && make_directories(folder))
        save::write_atomic(cache, switch_index_);
    append_line(log_path,
                "GameTDB's Switch list: " +
                    std::to_string(std::count(switch_index_.begin(), switch_index_.end(), '\n')) +
                    " titles" + (error.empty() ? "" : " (" + error + ")"));
    return switch_index_;
}

void ArtFetcher::run(std::vector<ArtJob> jobs, std::string log_path)
{
    switch_loaded_ = false;
    switch_index_.clear();
    // One index per system, fetched when its first game comes up.
    append_line(log_path, "art thread running: " + std::to_string(jobs.size()) + " games");
    std::map<std::string, std::vector<std::string>> indexes;
    std::map<std::string, std::string> index_errors;
    int failures_in_a_row = 0;
    const auto settle = [&](const ArtJob &job, int ArtFetcher::Progress::*counter,
                            const std::string &note, const std::string &error)
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        ++progress_.done;
        ++(progress_.*counter);
        if (!error.empty() && progress_.error.empty())
            progress_.error = error;
        if (counter == &Progress::missing)
            missing_.push_back(job.id);
        append_line(log_path, job.system + "/" + job.rom_file + ": " + note);
    };
    // A picture downloaded: written where the library looks, and reported.
    const auto keep = [&](const ArtJob &job, const std::string &bytes, const std::string &note)
    {
        const std::size_t slash = job.target.rfind('/');
        if (slash == std::string::npos || !make_directories(job.target.substr(0, slash)))
        {
            settle(job, &Progress::failed, "cannot make " + job.target,
                   "cannot write the art folder");
            return;
        }
        const std::string written = save::write_atomic(job.target, bytes);
        if (!written.empty())
        {
            settle(job, &Progress::failed, "write: " + written, written);
            return;
        }
        {
            const std::lock_guard<std::mutex> lock(mutex_);
            found_.push_back({job.id, job.target});
        }
        settle(job, &Progress::found, note, "");
    };
    // A full cover: written beside the box art's folder, and reported.
    const auto keep_full = [&](const ArtJob &job, const std::string &bytes, const std::string &note)
    {
        const std::size_t slash = job.full_target.rfind('/');
        if (slash == std::string::npos || !make_directories(job.full_target.substr(0, slash)) ||
            !save::write_atomic(job.full_target, bytes).empty())
        {
            append_line(log_path,
                        job.system + "/" + job.rom_file + ": cannot write " + job.full_target);
            return false;
        }
        const std::lock_guard<std::mutex> lock(mutex_);
        ++progress_.full;
        found_.push_back({job.id, job.full_target, true});
        append_line(log_path, job.system + "/" + job.rom_file + ": full cover: " + note);
        return true;
    };
    // The art server's sleeve: the back and the spine it has for the
    // game (ScreenScraper's, by the system and the game's name), put
    // together with the front. 1 when kept, 0 when it has none, -1 when it
    // could not say (busy, asked too often, no network). One failure is a
    // hiccup; after three in a row it is left alone for the rest of the run.
    constexpr int kServerFailures = 3;
    int server_failed = 0;
    bool server_off = art_server_.empty();
    const auto full_from_server = [&](const ArtJob &job)
    {
        if (server_off)
            return art_server_.empty() ? 0 : -1;
        const std::string base =
            art_server_ + "/v1/cover?system=" + library::url_encode(job.system) + "&name=" +
            library::url_encode(job.console || job.rom_file.empty() ? job.name : job.rom_file) +
            "&kind=";
        // 1 with the picture decoded, 0 for none there (404, or a system
        // the server does not know: 400), -1 otherwise.
        const auto fetch = [&](const char *kind, library::Image *out)
        {
            std::string bytes;
            std::string error;
            if (get_(base + kind, kMaxPicture, &bytes, &error) && is_picture(bytes))
            {
                if (!library::decode_png(bytes, 1024, out))
                    return 0;
                // One flat colour is no scan: ScreenScraper sends a green
                // sheet for a back it lists and has not.
                bool flat = true;
                for (std::size_t at = 4; flat && at + 3 < out->rgba.size(); at += 4)
                    flat = std::equal(out->rgba.begin(), out->rgba.begin() + 4,
                                      out->rgba.begin() + static_cast<std::ptrdiff_t>(at));
                server_failed = 0;
                return flat ? 0 : 1;
            }
            if (error.rfind("HTTP 404", 0) == 0 || error.rfind("HTTP 400", 0) == 0)
            {
                server_failed = 0;
                return 0;
            }
            append_line(log_path, job.system + "/" + job.name + ": art server: " +
                                      (error.empty() ? std::string("not a picture") : error));
            server_off = ++server_failed >= kServerFailures;
            return -1;
        };
        library::Image back;
        if (const int got = fetch("back", &back); got <= 0)
            return got;
        library::Image spine;
        if (fetch("side", &spine) < 0)
            return -1;
        // The front: the box art the game has; a console title's picture
        // is its home-screen icon, not a cover, so the server's is asked.
        library::Image front;
        std::string file;
        if (job.console || job.front_file.empty() ||
            !save::read_file(job.front_file, &file, kMaxPicture) ||
            !library::decode_png(file, 1024, &front))
        {
            if (const int got = fetch("front", &front); got <= 0)
                return got;
        }
        const library::Image sleeve = library::compose_sleeve(
            back, spine, front,
            job.console ? library::console_case_shape() : library::case_shape_of(job.system),
            kSleeveHeight);
        return sleeve.width > 0 && keep_full(job, encode_tga(sleeve), "art server") ? 1 : 0;
    };
    // No full cover from a free source: the art server is asked before the
    // game is given up. A source with none is remembered (missing_full_);
    // the network failing, or the server not saying, is not.
    const auto no_full = [&](const ArtJob &job, bool offline)
    {
        if (!offline)
        {
            const int got = full_from_server(job);
            if (got > 0)
                return true;
            offline = got < 0;
        }
        append_line(log_path, job.system + "/" + (job.console ? job.name : job.rom_file) +
                                  (offline ? ": full cover: no network" : ": no full cover"));
        if (!offline)
        {
            const std::lock_guard<std::mutex> lock(mutex_);
            missing_full_.push_back(job.id);
        }
        return false;
    };
    // GameTDB's full cover, by the game's ID.
    const auto full_from_gametdb = [&](const ArtJob &job)
    {
        const std::string platform = library::gametdb_full_platform(job.system);
        std::string id = job.serial;
        if (id.empty() && platform == "switch")
            id = library::gametdb_id(switch_ids(job, log_path), job.name);
        bool offline = false;
        if (!platform.empty() && !id.empty())
        {
            for (const std::string &url : library::gametdb_full_covers(platform, id))
            {
                std::string bytes;
                std::string error;
                if (get_(url, kMaxPicture, &bytes, &error) && is_picture(bytes))
                    return keep_full(job, bytes, url);
                if (!error.empty() && !not_there(error))
                {
                    offline = true;
                    break;
                }
            }
        }
        return no_full(job, offline);
    };
    // A PS2 game's full cover: its back and spine from the OPL Manager art
    // database, by its serial, put together with the front the player sees
    // (or the database's). A game it has no back for is remembered.
    const auto full_from_opl = [&](const ArtJob &job)
    {
        bool offline = false;
        const auto fetch = [&](const std::string &url, library::Image *out)
        {
            std::string bytes;
            std::string error;
            if (url.empty())
                return false;
            if (get_(url, kMaxPicture, &bytes, &error) && is_picture(bytes))
                return library::decode_png(bytes, 1024, out);
            if (!error.empty() && !not_there(error))
                offline = true;
            return false;
        };
        // The database goes by the serial: a game whose file said none is
        // the art server's to find, by its name.
        if (job.serial.empty())
            return no_full(job, false);
        // The database keeps the two PlayStations apart.
        const char *folder = job.system == kPs1 ? "PS1" : "PS2";
        const std::string back_url = library::opl_art_url(job.serial, "COV2", folder);
        library::Image back;
        if (fetch(back_url, &back))
        {
            library::Image spine;
            library::Image front;
            fetch(library::opl_art_url(job.serial, "LAB", folder), &spine);
            std::string file;
            if (job.front_file.empty() || !save::read_file(job.front_file, &file, kMaxPicture) ||
                !library::decode_png(file, 1024, &front))
                fetch(library::opl_art_url(job.serial, "COV", folder), &front);
            const library::Image sleeve = library::compose_sleeve(
                back, spine, front, library::case_shape_of(job.system), kSleeveHeight);
            // The decoder goes by the bytes (see is_picture).
            if (sleeve.width > 0)
                return keep_full(job, encode_tga(sleeve), "OPL art: " + back_url);
        }
        return no_full(job, offline);
    };
    const auto fetch_full = [&](const ArtJob &job) {
        return job.system == kPs2 || job.system == kPs1 ? full_from_opl(job)
                                                        : full_from_gametdb(job);
    };
    // GameTDB's picture of the game's disc, by its ID, for the launch scene.
    // Nothing reports it: the scene looks for the file when the game starts.
    const auto fetch_disc = [&](const ArtJob &job)
    {
        const std::string platform = library::gametdb_disc_platform(job.system);
        if (job.disc_target.empty() || platform.empty() || job.serial.empty())
            return;
        bool offline = false;
        for (const std::string &url : library::gametdb_discs(platform, job.serial))
        {
            std::string bytes;
            std::string error;
            if (get_(url, kMaxPicture, &bytes, &error) && is_picture(bytes))
            {
                const std::size_t slash = job.disc_target.rfind('/');
                const bool kept = slash != std::string::npos &&
                                  make_directories(job.disc_target.substr(0, slash)) &&
                                  save::write_atomic(job.disc_target, bytes).empty();
                append_line(log_path,
                            job.system + "/" + job.rom_file +
                                (kept ? ": disc: " + url : ": cannot write " + job.disc_target));
                return;
            }
            if (!error.empty() && !not_there(error))
            {
                offline = true;
                break;
            }
        }
        append_line(log_path, job.system + "/" + job.rom_file +
                                  (offline ? ": disc: no network" : ": no disc picture"));
        if (!offline)
        {
            const std::lock_guard<std::mutex> lock(mutex_);
            missing_disc_.push_back(job.id);
        }
    };
    // XboxUnity's sleeve for an Xbox 360 game (back, spine and front), by
    // its title ID. False, logged, when it has none.
    const auto xboxunity_sleeve = [&](const ArtJob &job, std::string *bytes, std::string *cover)
    {
        std::string info;
        std::string error;
        if (!get_(std::string(kXboxUnity) + "CoverInfo.php?titleid=" + job.serial, kMaxIndex, &info,
                  &error))
        {
            append_line(log_path, job.system + "/" + job.rom_file + ": XboxUnity: " + error);
            return false;
        }
        *cover = pick_xboxunity_cover(info);
        if (cover->empty())
        {
            append_line(log_path, job.system + "/" + job.rom_file +
                                      ": XboxUnity has no cover for " + job.serial);
            return false;
        }
        if (get_(std::string(kXboxUnity) + "Cover.php?size=large&cid=" + *cover, kMaxPicture, bytes,
                 &error) &&
            is_picture(*bytes))
            return true;
        append_line(log_path, job.system + "/" + job.rom_file + ": XboxUnity cover " + *cover +
                                  ": " + (error.empty() ? std::string("not a picture") : error));
        return false;
    };
    // With its box art just found, a game's case back and disc picture are
    // asked in the same go: "Download box art again" on one game brings all
    // of it, and a new game does not wait for the next run for its back.
    const auto after_front = [&](const ArtJob &job)
    {
        if (!job.full_target.empty())
            fetch_full(job);
        fetch_disc(job);
    };
    // The last source: SteamGridDB, by the game's name, when the player has
    // a key. True when it had a cover (written and reported by keep).
    const std::string grid_key = grid_key_;
    const HttpGetWith grid_get = grid_get_;
    const bool grid_square = grid_square_;
    const auto from_grid = [&](const ArtJob &job)
    {
        if (grid_key.empty() || !grid_get)
            return false;
        const std::size_t dot = job.rom_file.rfind('.');
        const std::string name = job.name.empty() ? job.rom_file.substr(0, dot) : job.name;
        std::vector<GridCover> covers;
        std::string error;
        std::string bytes;
        if (!find_grid_covers(grid_get, grid_key, name, 1, &covers, &error, grid_square) ||
            covers.empty() || !get_(covers.front().url, kMaxPicture, &bytes, &error) ||
            !is_picture(bytes))
        {
            append_line(log_path, job.system + "/" + job.rom_file + ": SteamGridDB: " +
                                      (error.empty() ? std::string("no cover") : error));
            return false;
        }
        keep(job, bytes, "SteamGridDB: " + covers.front().url);
        after_front(job);
        return true;
    };
    for (const ArtJob &job : jobs)
    {
        if (cancel_.load())
            break;
        if (failures_in_a_row >= kGiveUpAfter)
        {
            settle(job, &Progress::failed, "skipped (no network)", "");
            continue;
        }
        // Only the full cover and the disc: the box art is there already.
        if (job.full_only)
        {
            fetch_disc(job);
            const bool sleeve = job.system == kXbox360 && !job.serial.empty();
            if (!job.full_target.empty() && sleeve)
            {
                std::string bytes;
                std::string cover;
                if (!(xboxunity_sleeve(job, &bytes, &cover) &&
                      keep_full(job, bytes, "XboxUnity: cover " + cover)))
                {
                    const std::lock_guard<std::mutex> lock(mutex_);
                    missing_full_.push_back(job.id);
                }
            }
            else if (!job.full_target.empty())
                fetch_full(job);
            const std::lock_guard<std::mutex> lock(mutex_);
            ++progress_.done;
            continue;
        }
        // Its own server's cover first (a RomM game); a miss goes on.
        if (!job.first_url.empty() && grid_get)
        {
            std::string bytes;
            std::string error;
            if (grid_get(job.first_url, job.first_headers, kMaxPicture, &bytes, &error) &&
                is_picture(bytes))
            {
                failures_in_a_row = 0;
                keep(job, bytes, "server: " + job.first_url);
                continue;
            }
            append_line(log_path, job.system + "/" + job.rom_file + ": server cover: " +
                                      (error.empty() ? std::string("not a picture") : error));
        }
        // XboxUnity by the Xbox 360 game's title ID; a miss goes on to the
        // other sources.
        if (job.system == kXbox360 && !job.serial.empty())
        {
            std::string bytes;
            std::string cover;
            library::Image sleeve;
            library::Image front;
            if (xboxunity_sleeve(job, &bytes, &cover) &&
                library::decode_png(bytes, 2048, &sleeve) && front_of_sleeve(sleeve, &front))
            {
                failures_in_a_row = 0;
                // The whole sleeve is the full cover as it came.
                if (!job.full_target.empty())
                    keep_full(job, bytes, "XboxUnity: cover " + cover);
                // The decoder goes by the bytes (see is_picture).
                keep(job, encode_tga(front), "XboxUnity: cover " + cover);
                continue;
            }
        }
        // GameTDB by the game's ID: what PS5-ECAM names its games by, and the
        // only covers for Switch games (found by name, see switch_ids).
        if (const std::string platform = library::gametdb_platform(job.system);
            !platform.empty() && (!job.serial.empty() || platform == "switch"))
        {
            std::string id = job.serial;
            if (id.empty())
                id = library::gametdb_id(switch_ids(job, log_path), job.name);
            if (id.empty())
            {
                if (!from_grid(job))
                    settle(job, &Progress::missing, "no GameTDB ID for \"" + job.name + "\"", "");
                continue;
            }
            std::string bytes;
            std::string used;
            for (const std::string &url : library::gametdb_covers(platform, id))
            {
                std::string error;
                if (get_(url, kMaxPicture, &bytes, &error) && is_picture(bytes))
                {
                    used = url;
                    break;
                }
            }
            if (used.empty())
            {
                if (!from_grid(job))
                    settle(job, &Progress::missing, "GameTDB has no cover for " + id, "");
                continue;
            }
            failures_in_a_row = 0;
            keep(job, bytes, used);
            if (!job.full_target.empty())
                fetch_full(job);
            fetch_disc(job);
            continue;
        }
        const std::string folder =
            std::string(kBase) + "/" + library::url_encode(job.system) + "/Named_Boxarts/";
        if (indexes.find(job.system) == indexes.end() &&
            index_errors.find(job.system) == index_errors.end())
        {
            std::string page;
            std::string error;
            if (get_(folder, kMaxIndex, &page, &error))
            {
                indexes[job.system] = library::parse_art_index(page);
                failures_in_a_row = 0;
            }
            else if (not_there(error))
            {
                // libretro keeps no covers for this system: an empty index.
                append_line(log_path, job.system + ": libretro has no covers (" + error + ")");
                indexes[job.system] = {};
                failures_in_a_row = 0;
            }
            else
            {
                index_errors[job.system] = error.empty() ? std::string("no index") : error;
                ++failures_in_a_row;
            }
        }
        if (const auto bad = index_errors.find(job.system); bad != index_errors.end())
        {
            settle(job, &Progress::failed, "index: " + bad->second, bad->second);
            continue;
        }
        const std::string picture = library::match_art(job.rom_file, indexes[job.system]);
        if (picture.empty())
        {
            if (!from_grid(job))
                settle(job, &Progress::missing, "no picture", "");
            continue;
        }
        std::string bytes;
        std::string error;
        if (!get_(folder + library::url_encode(picture), kMaxPicture, &bytes, &error))
        {
            if (not_there(error))
            {
                failures_in_a_row = 0;
                if (!from_grid(job))
                    settle(job, &Progress::missing, picture + ": " + error, "");
                continue;
            }
            ++failures_in_a_row;
            settle(job, &Progress::failed, picture + ": " + error, error);
            continue;
        }
        failures_in_a_row = 0;
        if (!is_png(bytes))
        {
            settle(job, &Progress::failed, picture + ": not a PNG", "not a PNG");
            continue;
        }
        keep(job, bytes, picture);
        after_front(job);
    }
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        finished_ = true;
    }
    running_ = false;
}

} // namespace hui::orion
