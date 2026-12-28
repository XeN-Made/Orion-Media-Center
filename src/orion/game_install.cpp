// ORION Media Center - PS5 games installed off a network drive: what, where to, and the job.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/game_install.hpp"

#include "core/i18n.hpp"
#include "core/letters.hpp"
#include "core/save_file.hpp"
#include "library/library.hpp"
#include "orion/art_fetcher.hpp"
#include "orion/reasons.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <sys/stat.h>
#include <utility>

namespace hui::orion
{

namespace
{

std::string lower(std::string_view text)
{
    std::string out(text);
    for (char &c : out)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

bool ends(std::string_view text, std::string_view end)
{
    return text.size() > end.size() && text.substr(text.size() - end.size()) == end;
}

bool digits(std::string_view text, std::size_t least, std::size_t most, int *number)
{
    if (text.size() < least || text.size() > most)
        return false;
    int value = 0;
    for (const char c : text)
    {
        if (c < '0' || c > '9')
            return false;
        value = value * 10 + (c - '0');
    }
    *number = value;
    return true;
}

// The ways an archive comes in volumes, on a name in lower case: "x.part3.rar"
// (base "x", 3), "x.r07" (base "x", 7; its first volume is "x.rar") and
// "x.7z.002" (base "x.7z", 2; the same for .zip and .rar).
bool part_rar(const std::string &name, std::string *base, int *number)
{
    if (!ends(name, ".rar"))
        return false;
    const std::string stem = name.substr(0, name.size() - 4);
    const std::size_t part = stem.rfind(".part");
    if (part == std::string::npos || !digits(stem.substr(part + 5), 1, 4, number))
        return false;
    *base = stem.substr(0, part);
    return true;
}

bool old_rar(const std::string &name, std::string *base, int *number)
{
    const std::size_t n = name.size();
    if (n < 5 || name[n - 4] != '.' || name[n - 3] != 'r' ||
        !digits(std::string_view(name).substr(n - 2), 2, 2, number))
        return false;
    *base = name.substr(0, n - 4);
    return true;
}

bool split(const std::string &name, std::string *base, int *number)
{
    const std::size_t dot = name.rfind('.');
    if (dot == std::string::npos || !digits(std::string_view(name).substr(dot + 1), 3, 3, number))
        return false;
    const std::string stem = name.substr(0, dot);
    if (!ends(stem, ".7z") && !ends(stem, ".zip") && !ends(stem, ".rar"))
        return false;
    *base = stem;
    return true;
}

std::string last_part(std::string_view path)
{
    const std::size_t slash = path.find_last_of('/');
    return std::string(slash == std::string_view::npos ? path : path.substr(slash + 1));
}

// The folder a place is in: "/mnt/usb0" of "/mnt/usb0/homebrew".
std::string folder_of(const std::string &place)
{
    return place.substr(0, place.find_last_of('/'));
}

// The hidden folder a game is made in before it moves to its place.
constexpr const char *kStaging = "/.orion-install";

bool exists(const std::string &path)
{
    struct stat info = {};
    return ::stat(path.c_str(), &info) == 0;
}

// Every file under a folder, as paths below it.
void files_under(const std::string &folder, const std::string &prefix,
                 std::vector<std::string> *files)
{
    for (const save::DirectoryEntry &entry : save::list_directory(folder))
    {
        const std::string path = prefix.empty() ? entry.name : prefix + "/" + entry.name;
        if (entry.directory)
            files_under(folder + "/" + entry.name, path, files);
        else
            files->push_back(path);
    }
}

} // namespace

sys::GameSourceKind install_kind(std::string_view name)
{
    const std::string low = lower(last_part(name));
    if (ends(low, ".ffpkg") || ends(low, ".ffpfs") || ends(low, ".exfat"))
        return sys::GameSourceKind::file;
    std::string base;
    int number = 0;
    if (part_rar(low, &base, &number) || split(low, &base, &number))
        return number == 1 ? sys::GameSourceKind::archive : sys::GameSourceKind::none;
    if (old_rar(low, &base, &number))
        return sys::GameSourceKind::none;
    if (ends(low, ".zip") || ends(low, ".7z") || ends(low, ".rar"))
        return sys::GameSourceKind::archive;
    return sys::GameSourceKind::none;
}

std::vector<std::string> archive_volumes(const std::vector<std::string> &names,
                                         const std::string &first)
{
    const std::string low = lower(first);
    std::string base;
    int number = 0;
    // Each name of the same kind and base, with its number.
    std::vector<std::pair<int, std::string>> found;
    const auto gather = [&](bool (*kind)(const std::string &, std::string *, int *))
    {
        for (const std::string &name : names)
        {
            std::string other;
            int at = 0;
            if (kind(lower(name), &other, &at) && other == base)
                found.emplace_back(at, name);
        }
    };
    if (part_rar(low, &base, &number))
        gather(part_rar);
    else if (split(low, &base, &number))
        gather(split);
    else if (ends(low, ".rar"))
    {
        // x.rar, then x.r00, x.r01...
        base = low.substr(0, low.size() - 4);
        gather(old_rar);
        found.emplace_back(-1, first);
    }
    if (found.empty())
        return {first};
    std::sort(found.begin(), found.end());
    std::vector<std::string> volumes;
    volumes.reserve(found.size());
    for (auto &[at, name] : found)
        volumes.push_back(std::move(name));
    return volumes;
}

bool game_root(const std::vector<std::string> &files, std::string *root)
{
    constexpr std::string_view kParam = "sce_sys/param.json";
    bool found = false;
    std::size_t best = 0;
    for (const std::string &file : files)
    {
        std::string folder;
        if (file == kParam)
            folder.clear();
        else if (ends(file, "/" + std::string(kParam)))
            folder = file.substr(0, file.size() - kParam.size() - 1);
        else
            continue;
        const std::size_t depth =
            folder.empty()
                ? 0
                : 1 + static_cast<std::size_t>(std::count(folder.begin(), folder.end(), '/'));
        if (!found || depth < best)
        {
            found = true;
            best = depth;
            *root = folder;
        }
    }
    return found;
}

std::string install_name(std::string_view source)
{
    std::string name = last_part(source);
    std::string base;
    int number = 0;
    std::string low = lower(name);
    if (split(low, &base, &number))
        name.resize(base.size());
    low = lower(name);
    if (part_rar(low, &base, &number))
        name.resize(base.size());
    low = lower(name);
    for (const std::string_view end : {".rar", ".zip", ".7z"})
    {
        if (ends(low, end))
            name.resize(name.size() - end.size());
    }
    for (char &c : name)
    {
        const unsigned char u = static_cast<unsigned char>(c);
        if (u < 0x20 || std::string_view("<>:\"/\\|?*").find(c) != std::string_view::npos)
            c = '_';
    }
    while (!name.empty() && (name.back() == ' ' || name.back() == '.'))
        name.pop_back();
    while (!name.empty() && (name.front() == ' ' || name.front() == '.'))
        name.erase(name.begin());
    return name.empty() ? std::string("Game") : name;
}

std::vector<InstallPlace> install_places(const SpaceOf &space_of, const std::string &root,
                                         const std::vector<std::string> &looked_in)
{
    constexpr std::uint64_t kEmptySlot = 1ull << 30;
    const std::vector<std::string> folders =
        looked_in.empty() ? library::console_defaults().roots : looked_in;
    std::vector<std::string> drives = {"/data", "/mnt/ext0", "/mnt/ext1"};
    for (int i = 0; i < 8; ++i)
        drives.push_back("/mnt/usb" + std::to_string(i));
    std::vector<InstallPlace> places;
    for (const std::string &drive : drives)
    {
        struct stat info = {};
        DriveSpace space;
        if (::stat((root + drive).c_str(), &info) != 0 || !S_ISDIR(info.st_mode) || !space_of ||
            !space_of(drive, &space) || space.capacity < kEmptySlot)
            continue;
        const auto folder =
            std::find_if(folders.begin(), folders.end(),
                         [&drive](const std::string &looked) { return drive_of(looked) == drive; });
        if (folder == folders.end())
            continue;
        InstallPlace place;
        place.drive = drive;
        place.path = root + *folder;
        place.free = space.free;
        places.push_back(std::move(place));
    }
    return places;
}

namespace
{

class SharePackage : public PackageSource
{
  public:
    long long read(std::uint64_t offset, void *buffer, std::size_t count) override
    {
        return file.read(offset, buffer, count);
    }
    std::string said() const override
    {
        return file.said();
    }
    sys::SmbFile file;
};

} // namespace

bool read_share_head(const sys::SmbLogin &login, const std::string &path, std::uint64_t offset,
                     std::size_t most, std::string *bytes)
{
    bytes->clear();
    sys::SmbFile file;
    std::string error;
    if (!file.open(login, path, &error) || offset >= file.size())
        return false;
    bytes->resize(static_cast<std::size_t>(std::min<std::uint64_t>(most, file.size() - offset)));
    std::size_t have = 0;
    while (have < bytes->size())
    {
        const long long got = file.read(offset + have, bytes->data() + have, bytes->size() - have);
        if (got <= 0)
            break;
        have += static_cast<std::size_t>(got);
    }
    bytes->resize(have);
    return have > 0;
}

std::unique_ptr<PackageSource> open_share_package(const sys::SmbLogin &login,
                                                  const std::string &path, std::string *error)
{
    auto package = std::make_unique<SharePackage>();
    if (!package->file.open(login, path, error))
        return nullptr;
    return package;
}

ShareListing::ShareListing(SmbLister list, ShareHeadReader heads)
    : list_(std::move(list)), heads_(std::move(heads))
{
}

void ShareListing::wait()
{
    question_.wait();
}

void ShareListing::start(sys::SmbLogin login, std::string folder)
{
    question_.ask([this, login = std::move(login), folder = std::move(folder)]()
                  { return list(login, folder); });
}

ShareListing::Listed ShareListing::list(const sys::SmbLogin &login, const std::string &folder) const
{
    Listed listed;
    // What it says of a link that leads nowhere is no error of the list.
    if (list_(login, folder, 0, 4000, &listed.entries, &listed.error))
        listed.error.clear();
    else if (listed.error.empty())
        listed.error = "no answer";
    std::stable_sort(listed.entries.begin(), listed.entries.end(),
                     [](const sys::SmbEntry &a, const sys::SmbEntry &b)
                     {
                         if (a.directory != b.directory)
                             return a.directory;
                         return name_before(a.path, b.path);
                     });
    // Each package's head, for what it is and whether it is in.
    for (const sys::SmbEntry &entry : listed.entries)
    {
        if (!heads_ || entry.directory || !ends(lower(entry.path), ".pkg") ||
            listed.packages.size() >= 60)
            continue;
        const std::string path = folder.empty() ? entry.path : folder + "/" + entry.path;
        std::string head;
        PackageId id;
        if (heads_(login, path, 0, kPackageHead, &head) && !read_package(head, &id) &&
            is_ps5_package(head) && heads_(login, path, kPs5Header, kPs5HeaderSize, &head))
            read_ps5_header(head, &id);
        listed.packages[entry.path] = id;
    }
    return listed;
}

bool ShareListing::take_finished(std::vector<sys::SmbEntry> *entries, std::string *error)
{
    Listed listed;
    if (!question_.take(&listed))
        return false;
    taken_packages_ = std::move(listed.packages);
    *entries = std::move(listed.entries);
    *error = std::move(listed.error);
    return true;
}

GameInstall::GameInstall(Copier copy) : copy_(std::move(copy))
{
}

GameInstall::~GameInstall()
{
    progress_.cancel = true;
    wait();
    if (sweeper_.joinable())
        sweeper_.join();
}

void GameInstall::clear_leftovers(std::vector<std::string> places)
{
    sweeper_ = std::thread(
        [this, places = std::move(places)]()
        {
            bool any = false;
            for (const std::string &place : places)
            {
                // Beside the place or in it, as run() chose.
                for (const std::string &folder : {folder_of(place), place})
                {
                    const std::string staging = folder + kStaging;
                    if (!exists(staging))
                        continue;
                    const bool gone = save::remove_tree(staging);
                    if (log_)
                        log_((gone ? "install: cleared " : "install: could not clear ") + staging);
                    any = any || gone;
                }
            }
            // Said once, of all of them: the drives are asked for their space then.
            cleared_ = any;
        });
}

void GameInstall::wait()
{
    if (worker_.joinable())
        worker_.join();
}

bool GameInstall::start(sys::GameSource source, std::string name, std::string place)
{
    if (running_.load())
        return false;
    wait();
    name_ = std::move(name);
    started_ = std::chrono::steady_clock::now();
    progress_.done = 0;
    progress_.total = 0;
    progress_.cancel = false;
    running_ = true;
    progress_.note = log_;
    const bool started = worker_.start(
        [this, source = std::move(source), place = std::move(place), name = name_]()
        {
            Result result = run(source, place, name);
            {
                const std::lock_guard<std::mutex> lock(mutex_);
                result_ = std::move(result);
                finished_ = true;
            }
            running_ = false;
        });
    if (!started)
        running_ = false;
    return started;
}

std::string install_end_text(const std::string &name, const GameInstall::Result &done)
{
    using i18n::trf;
    using Problem = GameInstall::Problem;
    switch (done.problem)
    {
    case Problem::none:
        break;
    case Problem::stopped:
        return trf("Stopped installing {0}", {name});
    case Problem::no_game:
        return trf("{0} has no PS5 game in it (no sce_sys/param.json)", {name});
    case Problem::already_there:
        return trf("{0} is already there: {1}", {name, done.detail});
    case Problem::cannot_write:
        return trf("Could not install {0}: {1}", {name, reason("could not write " + done.detail)});
    case Problem::copy:
        return trf("Could not install {0}: {1}", {name, reason(done.detail)});
    }
    return trf("Installed {0}", {name});
}

bool GameInstall::take_finished(Result *result)
{
    const std::lock_guard<std::mutex> lock(mutex_);
    if (!finished_)
        return false;
    finished_ = false;
    *result = result_;
    return true;
}

GameInstall::Result GameInstall::run(const sys::GameSource &source, const std::string &place,
                                     const std::string &name)
{
    Result result;
    // What an earlier one left is out of the way first.
    if (sweeper_.joinable())
        sweeper_.join();
    // The game's folder, unpacked or copied whole, is made in here and moved
    // out once it is all there: beside the place, outside what ShadowMountPlus
    // watches (it would see a game half copied), when that is the same drive
    // (a move must be a rename); /data/homebrew can be a mount of its own,
    // and then it is made inside, hidden by its dot.
    const std::string parent = folder_of(place);
    make_directories(parent); // where ShadowMountPlus is told to look may not be there yet
    save::ensure_directory(place);
    struct stat here = {};
    struct stat above = {};
    const bool beside = ::stat(place.c_str(), &here) == 0 && ::stat(parent.c_str(), &above) == 0 &&
                        here.st_dev == above.st_dev;
    const std::string staging = (beside ? parent : place) + kStaging;
    if (log_)
        log_("install " + name + " into " + place + " (staging " + staging + ")");
    save::remove_tree(staging);
    if (!save::ensure_directory(staging))
    {
        result.problem = Problem::cannot_write;
        result.detail = place;
        return result;
    }
    std::string error;
    const bool copied = copy_(source, staging, &progress_, &error);
    if (log_)
        log_(copied ? std::string("install: copied") : "install: failed: " + error);
    if (!copied)
    {
        save::remove_tree(staging);
        result.problem = progress_.cancel.load() ? Problem::stopped : Problem::copy;
        result.detail = error;
        return result;
    }
    std::vector<std::string> files;
    files_under(staging, "", &files);
    // What goes where: the game's folder, or the images in it.
    std::vector<std::pair<std::string, std::string>> moves;
    std::string root;
    if (source.kind != sys::GameSourceKind::file && game_root(files, &root))
    {
        const std::string folder = install_name(root.empty() ? name : last_part(root));
        moves.emplace_back(root.empty() ? staging : staging + "/" + root, place + "/" + folder);
    }
    else
    {
        for (const std::string &file : files)
        {
            if (install_kind(file) == sys::GameSourceKind::file)
                moves.emplace_back(staging + "/" + file, place + "/" + last_part(file));
        }
    }
    if (moves.empty())
    {
        save::remove_tree(staging);
        result.problem = Problem::no_game;
        return result;
    }
    for (const auto &[from, to] : moves)
    {
        if (exists(to))
        {
            save::remove_tree(staging);
            result.problem = Problem::already_there;
            result.detail = to;
            return result;
        }
    }
    for (const auto &[from, to] : moves)
    {
        if (std::rename(from.c_str(), to.c_str()) != 0)
        {
            // Before the rest is removed, which has errors of its own.
            result.detail = to + " (errno " + std::to_string(errno) + ")";
            result.problem = Problem::cannot_write;
            save::remove_tree(staging);
            return result;
        }
        save::open_up_tree(to);
        result.installed.push_back(to);
    }
    save::remove_tree(staging);
    result.ok = true;
    return result;
}

} // namespace hui::orion
