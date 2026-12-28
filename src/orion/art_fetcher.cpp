// ORION Media Center - ORION's box art downloader: covers, whole sleeves, discs and cartridges.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/art_fetcher.hpp"

#include "core/save_file.hpp"
#include "core/zip.hpp"
#include "library/art_match.hpp"
#include "library/medium_shapes.hpp"
#include "library/json.hpp"
#include "library/sleeve.hpp"
#include "orion/wide_copies.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <ctime>
#include <fcntl.h>
#include <map>
#include <set>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>

namespace hui::orion
{

namespace
{

// A list of every picture of a system: a few hundred kilobytes for the big
// sets, some megabytes as GitHub sends it.
constexpr std::size_t kMaxIndex = 16u << 20;
constexpr std::size_t kMaxPicture = ArtSources::kMaxPicture;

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

// What the pages asked for look like: GitHub's list of a folder, a JSON
// object, and a file of a folder where some are links to others.
bool is_tree(const std::string &body)
{
    return body.find("\"tree\"") != std::string::npos;
}

bool is_object(const std::string &body)
{
    const std::size_t first = body.find_first_not_of(" \t\r\n");
    return first != std::string::npos && body[first] == '{';
}

bool is_picture_or_link(const std::string &body)
{
    return is_picture(body) || !library::art_link(body).empty();
}

// A picture of one flat colour is no scan: ScreenScraper sends a green sheet
// for a back it lists and has not.
bool one_colour(const library::Image &image)
{
    for (std::size_t at = 4; at + 3 < image.rgba.size(); at += 4)
    {
        if (!std::equal(image.rgba.begin(), image.rgba.begin() + 4,
                        image.rgba.begin() + static_cast<std::ptrdiff_t>(at)))
            return false;
    }
    return true;
}

// XboxUnity, where PS5X360 (and Aurora) find covers, by the game's title ID.
constexpr const char *kXboxUnity = "https://xboxunity.net/Resources/Lib/";
constexpr const char *kXbox360 = "Microsoft - Xbox 360";
constexpr const char *kPs2 = "Sony - PlayStation 2";
constexpr const char *kPs1 = "Sony - PlayStation";
// The places, as the log names them. GitHub's lists and its files come from
// two servers of its own, which fail apart; the files are libretro's covers
// and the PlayStations' (library/sleeve.hpp).
constexpr const char *kAtLibretro = "libretro";
constexpr const char *kAtGitHub = "GitHub";
constexpr const char *kAtGitHubLists = "GitHub's lists";
constexpr const char *kAtGameTdb = "GameTDB";
constexpr const char *kAtXboxUnity = "XboxUnity";
constexpr const char *kAtArtServer = "art server";
constexpr const char *kAtGrid = "SteamGridDB";
constexpr const char *kAtOwnServer = "its own server";
// How tall a full cover put together here is, in pixels.
constexpr int kSleeveHeight = 560;

// GameTDB's Switch list: about 3.5 MB zipped, read once, then kept as a
// small index beside the Switch covers.
constexpr const char *kSwitchList = "https://www.gametdb.com/switchtdb.zip?LANG=EN";
constexpr std::size_t kMaxSwitchIndex = 4u << 20;
// What is kept of it says in its first line which keys its names have (an
// older ORION's were others), and is fetched anew when it is a month old:
// games are added to the list.
constexpr std::string_view kSwitchHead = "# plain names\n";
constexpr std::time_t kSwitchAge = 30 * 24 * 3600;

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
        if (!save::make_directory(path.substr(0, at)))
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

std::vector<std::string> ArtFetcher::take_missing_medium()
{
    const std::lock_guard<std::mutex> lock(mutex_);
    return std::exchange(missing_medium_, {});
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

// One run: each of its games asked of one place after another, until one has
// what it lacks. A game no place has a picture for is remembered as missing;
// one that some place could not answer for is not, it is looked for again
// another day.
class ArtFetcher::Run
{
  public:
    Run(ArtFetcher &owner, std::string log_path)
        : owner_(owner), log_path_(std::move(log_path)),
          sources_(owner.get_, owner.grid_get_, owner.cancel_), server_(owner.art_server_),
          grid_key_(owner.grid_key_), grid_square_(owner.grid_square_)
    {
        sources_.on_failure = [this](std::string_view place, const std::string &why)
        { note(std::string(place) + ": " + why); };
        made_ = folder_there();
    }

    // Nothing more could be kept.
    bool over() const
    {
        return over_;
    }

    void take(const ArtJob &job)
    {
        job_ = &job;
        reason_.clear();
        sleeve_ = {};
        known_as_.clear();
        if (!job.full_only && !take_front())
            return;
        // With its box art just found, a game's case back is asked in the
        // same go: a new game does not wait for the next run for it.
        if (!job.full_target.empty())
            take_full();
        if (!job.medium_target.empty() && !over_)
            take_medium();
        if (job.full_only)
        {
            const std::lock_guard<std::mutex> lock(owner_.mutex_);
            ++owner_.progress_.done;
        }
    }

  private:
    // A picture as it came, and from where, for the log.
    struct Got
    {
        std::string bytes;
        std::string from;
    };
    // What there is for a system, by file name.
    struct List
    {
        Said said = Said::none; // here: it has pictures
        std::vector<std::string> pictures;
        bool github = false; // its pictures come from there too
    };

    // ---- asking ----

    void note(const std::string &text) const
    {
        append_line(log_path_, job_->system + "/" +
                                   (job_->rom_file.empty() ? job_->name : job_->rom_file) + ": " +
                                   text);
    }

    // What the game is called where its file is called otherwise, else empty:
    // an arcade game's file has a short name of a few letters, and
    // RetroArch's playlist says which game that is.
    std::string shown_name() const
    {
        const std::string &file = job_->rom_file;
        if (file.empty() ||
            library::art_key(job_->name) == library::art_key(file.substr(0, file.rfind('.'))))
            return "";
        return job_->name;
    }

    Said ask(const ArtSources::Question &question, std::string *body)
    {
        const Said said = sources_.ask(question, body);
        if (said > Said::none && reason_.empty())
            reason_ = sources_.why();
        return said;
    }

    Said picture(std::string_view place, const std::string &url, Got *got)
    {
        if (url.empty())
            return Said::none;
        ArtSources::Question question;
        question.place = place;
        question.url = url;
        got->from = std::string(place) + ": " + url;
        return ask(question, &got->bytes);
    }

    // The first of these the place has.
    Said first_of(std::string_view place, const std::vector<std::string> &urls, Got *got)
    {
        for (const std::string &url : urls)
        {
            if (const Said said = picture(place, url, got); said != Said::none)
                return said;
        }
        return Said::none;
    }

    // ---- the box art ----

    // The box art, found and kept. False when there is none to go on with.
    bool take_front()
    {
        // The player's own server first, then the places that go by the
        // game's ID, then by its name; what costs a key or the art server's
        // allowance comes last.
        using Place = Said (Run::*)(Got *);
        constexpr Place kPlaces[] = {
            &Run::own_server,  &Run::xboxunity_front, &Run::gametdb_front, &Run::libretro_front,
            &Run::front_by_id, &Run::server_front,    &Run::grid_front,
        };
        Got front;
        Said all = Said::none;
        for (const Place place : kPlaces)
        {
            const Said said = (this->*place)(&front);
            if (said == Said::here)
                return keep_front(front);
            all = std::max(all, said);
        }
        // Stopped on the way: it was not looked for everywhere.
        if (owner_.cancel_.load())
            return false;
        if (all == Said::none)
        {
            settle(&Progress::missing, "no picture");
            const std::lock_guard<std::mutex> lock(owner_.mutex_);
            owner_.missing_.push_back(job_->id);
        }
        else if (all == Said::later)
            settle(&Progress::missing, "none for now: " + reason_);
        else
            settle(&Progress::failed,
                   sources_.offline() ? "skipped (no network)" : "none for now: " + reason_);
        return false;
    }

    // A RomM game's own cover, on its server. One in a format the console
    // cannot show stays so.
    Said own_server(Got *front)
    {
        if (job_->first_url.empty() || !owner_.grid_get_)
            return Said::none;
        ArtSources::Question question;
        question.place = kAtOwnServer;
        question.url = job_->first_url;
        question.headers = &job_->first_headers;
        question.unfit_means = Said::none;
        front->from = "server: " + job_->first_url;
        const Said said = ask(question, &front->bytes);
        if (said == Said::none)
            note("server cover: " + sources_.why());
        return said;
    }

    // XboxUnity's sleeve for an Xbox 360 game (back, spine and front), by
    // its title ID.
    Said xboxunity_sleeve(Got *sleeve)
    {
        if (job_->system != kXbox360 || job_->serial.empty())
            return Said::none;
        ArtSources::Question question;
        question.place = kAtXboxUnity;
        question.url = std::string(kXboxUnity) + "CoverInfo.php?titleid=" + job_->serial;
        question.limit = kMaxIndex;
        question.fits = is_object;
        question.unfit = "not a list of covers";
        std::string info;
        if (const Said said = ask(question, &info); said != Said::here)
            return said;
        const std::string cover = pick_xboxunity_cover(info);
        if (cover.empty())
        {
            note("XboxUnity has no cover for " + job_->serial);
            return Said::none;
        }
        const Said said = picture(
            kAtXboxUnity, std::string(kXboxUnity) + "Cover.php?size=large&cid=" + cover, sleeve);
        sleeve->from = "XboxUnity: cover " + cover;
        return said;
    }

    // The front cut out of a whole sleeve, which stays at hand for the case's
    // full cover. The decoder goes by the bytes (see is_picture).
    Said cut_front(Got sleeve, Got *front)
    {
        library::Image whole;
        library::Image part;
        if (!library::decode_png(sleeve.bytes, 2048, &whole) || !front_of_sleeve(whole, &part))
            return Said::none;
        front->bytes = encode_tga(part);
        front->from = sleeve.from;
        sleeve_ = std::move(sleeve);
        return Said::here;
    }

    Said xboxunity_front(Got *front)
    {
        Got sleeve;
        const Said said = xboxunity_sleeve(&sleeve);
        return said == Said::here ? cut_front(std::move(sleeve), front) : said;
    }

    // The game's ID at GameTDB: the one its emulator knows it by, or a
    // Switch game's, found by its name.
    Said gametdb_id(std::string_view platform, std::string *id)
    {
        *id = job_->serial;
        if (!id->empty())
            return Said::here;
        if (platform != "switch")
            return Said::none;
        const Said list = switch_list();
        *id = library::gametdb_id(switch_index_, job_->name);
        if (!id->empty())
            return Said::here;
        if (list == Said::none)
            note("no GameTDB ID for \"" + job_->name + "\"");
        return list;
    }

    // GameTDB by the game's ID: what PS5-ECAM names its games by, and the
    // surest covers for Switch games.
    Said gametdb_front(Got *front)
    {
        const std::string platform = library::gametdb_platform(job_->system);
        std::string id;
        if (platform.empty())
            return Said::none;
        if (const Said said = gametdb_id(platform, &id); said != Said::here)
            return said;
        return first_of(kAtGameTdb, library::gametdb_covers(platform, id), front);
    }

    // What libretro has for a system, asked for once a run. Its server can
    // be up and empty (it was, for weeks): an empty or missing folder is
    // believed of a server that has given a list in this run, else the
    // repositories it is filled from are asked.
    const List &list_of(const std::string &system)
    {
        const auto [at, fresh] = lists_.try_emplace(system);
        List &list = at->second;
        if (!fresh)
            return list;
        ArtSources::Question question;
        question.limit = kMaxIndex;
        std::string page;
        Said server = Said::none;
        if (!libretro_empty_)
        {
            question.place = kAtLibretro;
            question.url = libretro_folder(system);
            question.fits = is_anything;
            server = ask(question, &page);
            if (server == Said::here)
            {
                list.pictures = library::parse_art_index(page);
                if (!list.pictures.empty())
                {
                    libretro_well_ = true;
                    list.said = Said::here;
                    return list;
                }
                server = Said::none;
            }
            if (server == Said::none && libretro_well_)
            {
                append_line(log_path_, system + ": libretro has no covers");
                return list;
            }
        }
        question.place = kAtGitHubLists;
        question.url = library::github_art_list(system);
        question.fits = is_tree;
        question.unfit = "not a list of files";
        list.said = ask(question, &page);
        if (list.said != Said::here)
            return list;
        list.github = true;
        list.pictures = library::parse_art_tree(page);
        append_line(log_path_, system + ": " + std::to_string(list.pictures.size()) +
                                   " covers in libretro's repository");
        if (list.pictures.empty())
            list.said = Said::none;
        else if (server == Said::none)
            libretro_empty_ = true;
        return list;
    }

    static std::string libretro_folder(const std::string &system)
    {
        return std::string(kBase) + "/" + library::url_encode(system) + "/Named_Boxarts/";
    }

    // libretro's cover, by the game's file name, or by its own where that
    // one says nothing: from its server, or from the repository where the
    // server cannot give it.
    Said libretro_front(Got *front)
    {
        if (job_->rom_file.empty())
            return Said::none;
        const List &list = list_of(job_->system);
        if (list.said != Said::here)
            return list.said;
        std::string name = library::match_art(job_->rom_file, list.pictures);
        if (name.empty()) // a name has no extension: the dot is where one would be
            name = library::match_art(shown_name() + ".", list.pictures);
        if (name.empty())
            return Said::none;
        Said server = Said::none;
        if (!list.github)
        {
            server = picture(kAtLibretro, libretro_folder(job_->system) + library::url_encode(name),
                             front);
            if (server == Said::here)
                return server;
        }
        // Some files there are links to another of the folder, now and then
        // one more: followed a few steps.
        for (int step = 0; step < 4; ++step)
        {
            ArtSources::Question question;
            question.place = kAtGitHub;
            question.url = library::github_art_url(job_->system, name);
            question.fits = is_picture_or_link;
            front->from = std::string(kAtGitHub) + ": " + question.url;
            if (const Said said = ask(question, &front->bytes); said != Said::here)
                return std::max(server, said);
            if (is_picture(front->bytes))
                return Said::here;
            name = library::art_link(front->bytes);
        }
        return Said::none;
    }

    // A front from where the full covers come from, by the game's ID: what
    // a file of any name is found by. (GameTDB draws the fronts of the other
    // systems wider than they are.)
    Said front_by_id(Got *front)
    {
        if (job_->serial.empty())
            return Said::none;
        if (plays_playstation())
            return picture(kAtGitHub, library::opl_art_url(job_->serial, "COV", opl_folder()),
                           front);
        if (library::gametdb_full_platform(job_->system) != "wii")
            return Said::none;
        Got sleeve;
        const Said said =
            first_of(kAtGameTdb, library::gametdb_full_covers("wii", job_->serial), &sleeve);
        return said == Said::here ? cut_front(std::move(sleeve), front) : said;
    }

    // The art server said that it has no such pictures, of any game.
    bool server_lacks(const char *kind) const
    {
        return server_lacks_.count({job_->system, kind}) != 0;
    }

    // The art server's picture of a kind, by the system and the name of the
    // game's file, or its own where the server knows nothing by that one. The
    // name it had one picture by is the one to ask for the others by.
    Said server_picture(const char *kind, Got *got, library::Image *image)
    {
        if (server_.empty())
            return Said::none;
        std::vector<std::string> names = {known_as_};
        if (known_as_.empty())
            names = {job_->rom_file.empty() ? job_->name : job_->rom_file, shown_name()};
        Said all = Said::none;
        for (const std::string &name : names)
        {
            if (name.empty() || server_lacks(kind))
                continue;
            const Said said = server_picture_by(name, kind, got, image);
            if (said == Said::here)
                known_as_ = name;
            if (said == Said::here || said == Said::unsure)
                return said;
            all = std::max(all, said);
        }
        return all;
    }

    Said server_picture_by(const std::string &name, const char *kind, Got *got,
                           library::Image *image)
    {
        // "sure": it says so when a source of its own could not answer,
        // rather than that there is none.
        const Said said =
            picture(kAtArtServer,
                    server_ + "/v1/cover?system=" + library::url_encode(job_->system) +
                        "&name=" + library::url_encode(name) + "&kind=" + kind + "&sure=1",
                    got);
        // A system it does not know, or a kind of picture (one with an older
        // program): its other games are not asked for.
        if (said == Said::none && sources_.why().starts_with("HTTP 400"))
            server_lacks_.insert({job_->system, kind});
        if (said != Said::here)
            return said;
        if (!library::decode_png(got->bytes, 1024, image) || one_colour(*image))
            return Said::none;
        return Said::here;
    }

    Said server_front(Got *front)
    {
        library::Image image;
        const Said said = server_picture("front", front, &image);
        front->from = "art server";
        return said;
    }

    // The last place: SteamGridDB, by the game's name, when the player has a
    // key. One it refuses finds nothing, today or tomorrow.
    Said grid_front(Got *front)
    {
        if (grid_key_.empty() || !owner_.grid_get_ || grid_refused_)
            return Said::none;
        const std::string name =
            !job_->name.empty() ? job_->name : job_->rom_file.substr(0, job_->rom_file.rfind('.'));
        Said last = Said::none;
        const HttpGetWith get = [&](const std::string &url, const std::vector<std::string> &headers,
                                    std::size_t limit, std::string *body, std::string *error)
        {
            ArtSources::Question question;
            question.place = kAtGrid;
            question.url = url;
            question.limit = limit;
            question.headers = &headers;
            question.fits = is_anything;
            last = ask(question, body);
            if (last != Said::here)
                *error = sources_.why();
            return last == Said::here;
        };
        std::vector<GridCover> covers;
        std::string error;
        if (!find_grid_covers(get, grid_key_, name, 1, &covers, &error, grid_square_))
        {
            grid_refused_ = error.starts_with("HTTP 401") || error.starts_with("HTTP 403");
            if (last > Said::none)
                return grid_refused_ ? Said::none : last;
            note("SteamGridDB: " + error);
            // It answered, and not with covers: no answer either.
            return last == Said::here ? Said::unsure : Said::none;
        }
        return covers.empty() ? Said::none
                              : picture("SteamGridDB's pictures", covers.front().url, front);
    }

    // Counted, and logged with what became of it.
    void settle(int Progress::*counter, const std::string &text)
    {
        {
            const std::lock_guard<std::mutex> lock(owner_.mutex_);
            ++owner_.progress_.done;
            ++(owner_.progress_.*counter);
            if (counter == &Progress::failed && owner_.progress_.error.empty())
                owner_.progress_.error = reason_;
        }
        note(text);
    }

    bool folder_there() const
    {
        struct stat info = {};
        return !owner_.folder_.empty() && ::stat(owner_.folder_.c_str(), &info) == 0;
    }

    // Written, whole or not at all, in a folder made for it. Empty when it
    // worked, else why not. What keeps one picture out keeps out every other,
    // but for a name its drive does not take ("Who is it?"): the run is over, or
    // it would ask for thousands and lose each.
    std::string write(const std::string &path, const std::string &bytes)
    {
        std::string error = written(path, bytes);
        const auto is = [&](int code) { return error.ends_with(save::error_text(code)); };
        if (error.empty() || is(EINVAL) || is(EILSEQ) || is(ENAMETOOLONG))
            return error;
        over_ = true;
        const std::lock_guard<std::mutex> lock(owner_.mutex_);
        owner_.progress_.over = true;
        if (owner_.progress_.error.empty())
            owner_.progress_.error = error;
        return error;
    }

    std::string written(const std::string &path, const std::string &bytes)
    {
        // Two runs may bring the same file at once: the library's, and the
        // one for the game being looked at.
        static std::mutex one_at_a_time;
        const std::lock_guard<std::mutex> lock(one_at_a_time);
        const std::string folder = path.substr(0, path.rfind('/'));
        if ((made_ && !folder_there()) || !make_directories(folder))
            return "could not make " + folder + " (errno " + std::to_string(errno) + ")";
        made_ = folder_there();
        return save::write_atomic(path, bytes);
    }

    // The box art, where the library looks for it, and reported.
    bool keep_front(const Got &front)
    {
        reason_ = write(job_->target, front.bytes);
        if (!reason_.empty())
        {
            settle(&Progress::failed, "cannot write " + job_->target + ": " + reason_);
            return false;
        }
        {
            const std::lock_guard<std::mutex> lock(owner_.mutex_);
            owner_.found_.push_back({job_->id, job_->target, ArtKind::front});
        }
        settle(&Progress::found, front.from);
        return true;
    }

    // ---- the case's full cover ----

    void take_full()
    {
        Said said = free_full();
        // The art server once no free place has it: a place that could not
        // say may have it, and is asked again another day.
        if (said == Said::none)
            said = server_full();
        if (said == Said::here || owner_.cancel_.load())
            return;
        note(said == Said::none ? "no full cover" : "full cover: none for now: " + reason_);
        if (said == Said::none)
        {
            const std::lock_guard<std::mutex> lock(owner_.mutex_);
            owner_.missing_full_.push_back(job_->id);
        }
    }

    // Beside the box art's folder, and reported.
    Said keep_full(const std::string &bytes, const std::string &from)
    {
        if (const std::string error = write(job_->full_target, bytes); !error.empty())
        {
            reason_ = error;
            return Said::unsure;
        }
        {
            const std::lock_guard<std::mutex> lock(owner_.mutex_);
            ++owner_.progress_.full;
            owner_.found_.push_back({job_->id, job_->full_target, ArtKind::full});
        }
        note("full cover: " + from);
        return Said::here;
    }

    Said free_full()
    {
        // The sleeve its front was cut from, when it was.
        if (!sleeve_.bytes.empty())
            return keep_full(sleeve_.bytes, sleeve_.from);
        if (plays_playstation())
            return opl_full();
        Got sleeve;
        Said said = xboxunity_sleeve(&sleeve);
        if (const std::string platform = library::gametdb_full_platform(job_->system);
            said == Said::none && !platform.empty())
        {
            std::string id;
            said = gametdb_id(platform, &id);
            if (said == Said::here)
                said = first_of(kAtGameTdb, library::gametdb_full_covers(platform, id), &sleeve);
        }
        return said == Said::here ? keep_full(sleeve.bytes, sleeve.from) : said;
    }

    bool plays_playstation() const
    {
        return job_->system == kPs1 || job_->system == kPs2;
    }
    // The database keeps the two PlayStations apart.
    const char *opl_folder() const
    {
        return job_->system == kPs1 ? "PS1" : "PS2";
    }

    // The front of the game's own box art, or of another place's.
    Said front_for_sleeve(library::Image *front, const std::function<Said(library::Image *)> &other)
    {
        std::string file;
        if (!job_->front_file.empty() && save::read_file(job_->front_file, &file, kMaxPicture) &&
            library::decode_png(file, 1024, front))
            return Said::here;
        return other(front);
    }

    // A PlayStation game's: its back and spine from the OPL Manager art
    // database, by its serial, put together with the front the player sees
    // (or the database's).
    Said opl_full()
    {
        // A game whose file said no serial is the art server's to find.
        if (job_->serial.empty())
            return Said::none;
        const auto fetch = [&](const char *kind, library::Image *out)
        {
            Got got;
            const Said said =
                picture(kAtGitHub, library::opl_art_url(job_->serial, kind, opl_folder()), &got);
            if (said != Said::here)
                return said;
            return library::decode_png(got.bytes, 1024, out) ? Said::here : Said::none;
        };
        library::Image back;
        if (const Said said = fetch("COV2", &back); said != Said::here)
            return said;
        // Without its spine for good is one thing, without it for now
        // another: the sleeve is put together once.
        library::Image spine;
        if (const Said said = fetch("LAB", &spine); said > Said::none)
            return said;
        library::Image front;
        if (const Said said =
                front_for_sleeve(&front, [&](library::Image *out) { return fetch("COV", out); });
            said > Said::none)
            return said;
        return keep_sleeve(back, spine, front, case_for(front),
                           "OPL art: " + library::opl_art_url(job_->serial, "COV2", opl_folder()));
    }

    // The art server's: the back and the spine it has for the game, by the
    // system and its name, put together with the front.
    Said server_full()
    {
        const auto fetch = [&](const char *kind, library::Image *out)
        {
            Got got;
            return server_picture(kind, &got, out);
        };
        library::Image back;
        if (const Said said = fetch("back", &back); said != Said::here)
            return said;
        library::Image spine;
        if (const Said said = fetch("side", &spine); said > Said::none)
            return said;
        // A console title's picture is its home-screen icon, not a cover:
        // the server's front is asked for.
        library::Image front;
        const auto ask_front = [&](library::Image *out) { return fetch("front", out); };
        if (const Said said =
                job_->console ? ask_front(&front) : front_for_sleeve(&front, ask_front);
            said != Said::here)
            return said;
        return keep_sleeve(back, spine, front, case_for(front), "art server");
    }

    // The case a game with this front is in: what library::case_shape says
    // of it once it is on the shelf.
    library::CaseShape case_for(const library::Image &front) const
    {
        if (job_->console)
            return library::console_case_shape();
        return library::case_shape_of(job_->system, front.height > 0
                                                        ? static_cast<float>(front.width) /
                                                              static_cast<float>(front.height)
                                                        : 0.0f);
    }

    Said keep_sleeve(const library::Image &back, const library::Image &spine,
                     const library::Image &front, const library::CaseShape &shape,
                     const std::string &from)
    {
        // A game's back in another region, whose case has another shape.
        if (back.height > 0 &&
            !library::suits(static_cast<float>(back.width) / static_cast<float>(back.height),
                            shape.width / shape.height))
        {
            note("the back is another case's: " + from);
            return Said::none;
        }
        const library::Image sleeve =
            library::compose_sleeve(back, spine, front, shape, kSleeveHeight);
        return sleeve.width > 0 ? keep_full(encode_tga(sleeve), from) : Said::none;
    }

    // ---- the disc or the cartridge itself ----

    void take_medium()
    {
        Got got;
        const Said said = medium(&got);
        if (owner_.cancel_.load() && said != Said::here)
            return;
        if (said == Said::here)
        {
            if (const std::string error = write(job_->medium_target, got.bytes); !error.empty())
            {
                note("cannot write " + job_->medium_target + ": " + error);
                return;
            }
            note("disc or cartridge: " + got.from);
            const std::lock_guard<std::mutex> lock(owner_.mutex_);
            owner_.found_.push_back({job_->id, job_->medium_target, ArtKind::medium});
            return;
        }
        note(said == Said::none ? "no picture of its disc or cartridge"
                                : "disc or cartridge: none for now: " + reason_);
        if (said == Said::none)
        {
            const std::lock_guard<std::mutex> lock(owner_.mutex_);
            owner_.missing_medium_.push_back(job_->id);
        }
    }

    // GameTDB's goes first, as it costs nothing and is found by the game's
    // ID. Not for the GameCube and the Wii: the discs it has of theirs are 160
    // pixels across, and one is drawn several times as large.
    Said medium(Got *got)
    {
        if (library::gametdb_medium_platform(job_->system) != "wii")
        {
            const Said said = gametdb_medium(got);
            return said == Said::none ? server_medium(got) : said;
        }
        const Said server = server_medium(got);
        // While it is only busy nothing half as good is kept.
        if (server != Said::none && !server_lacks("media"))
            return server;
        const Said said = gametdb_medium(got);
        return said == Said::here ? said : std::max(said, server);
    }

    Said server_medium(Got *got)
    {
        library::Image image;
        const Said said = server_picture("media", got, &image);
        if (said == Said::here)
        {
            library::trim_clear(&image);
            const float aspect = image.height > 0 ? static_cast<float>(image.width) /
                                                        static_cast<float>(image.height)
                                                  : 0.0f;
            // A console's own titles are on discs (medium_shape_of).
            if (library::can_be_medium(
                    library::medium_shape_of(job_->console ? std::string_view() : job_->system),
                    aspect))
                return said;
            note("the art server's picture is not one of a disc");
            return Said::none;
        }
        if (said != Said::none || !server_lacks("media"))
            return said;
        // It may know them after its next update, and then this game's.
        reason_ = "the art server knows no such pictures";
        return Said::later;
    }

    // GameTDB's picture of it, by the game's ID.
    Said gametdb_medium(Got *got)
    {
        const std::string platform = library::gametdb_medium_platform(job_->system);
        std::string id;
        if (platform.empty())
            return Said::none;
        if (const Said said = gametdb_id(platform, &id); said != Said::here)
            return said;
        return first_of(kAtGameTdb, library::gametdb_media(platform, id), got);
    }

    // ---- GameTDB's Switch list ----

    // Loaded once a run into switch_index_, from its copy beside the box art
    // or from the web. "None" when it is as new as it should be: what it
    // does not name, GameTDB does not have. "Unsure" while it is missing, or
    // too old and there is no newer.
    Said switch_list()
    {
        if (switch_known_)
            return switch_said_;
        switch_known_ = true;
        switch_said_ = Said::none;
        const std::size_t slash = job_->target.rfind('/');
        const std::string folder = slash == std::string::npos ? "." : job_->target.substr(0, slash);
        const std::string cache = folder + "/gametdb-switch.tsv";
        if (save::read_file(cache, &switch_index_, kMaxSwitchIndex) &&
            switch_index_.starts_with(kSwitchHead) && save::is_recent(cache, kSwitchAge))
            return switch_said_;
        // One that is too old still serves while there is no newer.
        ArtSources::Question question;
        question.place = kAtGameTdb;
        question.url = kSwitchList;
        question.limit = kMaxIndex;
        question.fits = is_anything;
        std::string archive;
        if (ask(question, &archive) != Said::here)
        {
            append_line(log_path_, "GameTDB's Switch list: " + sources_.why());
            return switch_said_ = Said::unsure;
        }
        std::string index;
        std::string error;
        unzip(
            archive,
            [&](const std::string &name, std::string_view data)
            {
                if (name == "switchtdb.xml")
                    index = library::gametdb_title_index(data);
                return true;
            },
            &error);
        std::string().swap(archive);
        append_line(log_path_, "GameTDB's Switch list: " +
                                   std::to_string(std::count(index.begin(), index.end(), '\n')) +
                                   " titles" + (error.empty() ? "" : " (" + error + ")"));
        if (index.empty())
            return switch_said_ = Said::unsure;
        switch_index_ = std::string(kSwitchHead) + index;
        write(cache, switch_index_);
        return switch_said_;
    }

    ArtFetcher &owner_;
    const std::string log_path_;
    ArtSources sources_;
    const std::string server_;   // the art server's address, or empty
    const std::string grid_key_; // the player's key for SteamGridDB, or empty
    const bool grid_square_;
    bool grid_refused_ = false; // it does not take that key
    bool made_ = false;         // the box art folder is there
    bool over_ = false;         // a picture could not be kept in it

    // The game in hand: why it was not found everywhere, the whole sleeve
    // its front was cut from, and the name the art server knows it by.
    const ArtJob *job_ = nullptr;
    std::string reason_;
    Got sleeve_;
    std::string known_as_;

    std::map<std::string, List> lists_; // by system
    bool libretro_well_ = false;        // it gave a list in this run
    bool libretro_empty_ = false;       // it lacks what its repositories have
    std::set<std::pair<std::string, std::string>> server_lacks_; // system and kind
    std::string switch_index_;
    Said switch_said_ = Said::none;
    bool switch_known_ = false;
};

void ArtFetcher::run(std::vector<ArtJob> jobs, std::string log_path)
{
    append_line(log_path, "art thread running: " + std::to_string(jobs.size()) + " games");
    Run run(*this, std::move(log_path));
    for (const ArtJob &job : jobs)
    {
        if (cancel_.load() || run.over())
            break;
        run.take(job);
    }
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        finished_ = true;
    }
    running_ = false;
}

} // namespace hui::orion
