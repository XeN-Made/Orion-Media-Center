// ORION Media Center - Deletes the folders of games that are folders, beside the screen.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/folder_delete.hpp"

#include "core/save_file.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <string_view>
#include <utility>

#include <sys/stat.h>
#include <unistd.h>

namespace hui::orion
{

namespace
{

// A drive may not tell the two cases of a letter apart, and lists a file as
// it was once written.
bool alike(std::string_view a, std::string_view b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(),
                      [](char x, char y)
                      {
                          return std::tolower(static_cast<unsigned char>(x)) ==
                                 std::tolower(static_cast<unsigned char>(y));
                      });
}

} // namespace

bool may_be_erased(const std::string &folder)
{
    int parts = 0;
    for (std::size_t at = 0; at < folder.size(); ++parts)
    {
        if (folder[at] != '/')
            return false;
        const std::size_t end = std::min(folder.find('/', at + 1), folder.size());
        const std::string_view part = std::string_view(folder).substr(at + 1, end - at - 1);
        if (part.empty() || part == "." || part == "..")
            return false;
        at = end;
    }
    // "/mnt/usb0" and "/user/data" are drives; "/data" is one by itself.
    return parts > 2 || (parts == 2 && folder.starts_with("/data/"));
}

library::Erased erase_folder(const std::string &folder, const std::string &last,
                             const std::atomic<bool> *stop)
{
    library::Erased result;
    const auto failed = [&result](const std::string &path, int error)
    {
        result.failed = path;
        result.error = error;
        return result;
    };
    if (!may_be_erased(folder) || !last.starts_with(folder + "/"))
        return failed(folder, EINVAL);
    // What is there is the game that was asked about, and not what another
    // drive has under that name.
    struct stat info = {};
    if (::stat(last.c_str(), &info) != 0)
        return failed(last, errno);
    std::vector<std::string> kept; // last, as the drive spells it
    std::vector<std::string> folders = {folder};
    for (std::size_t at = 0; at < folders.size(); ++at)
    {
        const std::string here = folders[at];
        save::ListingStats seen;
        for (const save::DirectoryEntry &entry : save::list_directory(here, &seen))
        {
            if (stop != nullptr && stop->load())
                return failed(here, EINTR);
            std::string path = here + "/" + entry.name;
            if (alike(path, last))
            {
                kept.push_back(std::move(path));
                continue;
            }
            // Asked of a folder too: it is refused one, and takes a link to
            // one, which must not be walked into. (lstat, which tells the
            // two apart, does not work in every title's sandbox.)
            if (::unlink(path.c_str()) == 0)
                ++result.files;
            else if (entry.directory)
                folders.push_back(std::move(path));
            else if (const int error = errno; error != ENOENT)
                return failed(path, error);
        }
        // What is in it is not known to its end: nothing more is done, as
        // long as the game is still listed.
        for (const int error : {seen.open_error, seen.read_error, seen.stat_error})
        {
            if (error != 0)
                return failed(here, error);
        }
    }
    for (const std::string &path : kept)
    {
        if (::unlink(path.c_str()) == 0)
            ++result.files;
        else if (errno != ENOENT)
            return failed(path, errno);
    }
    for (std::size_t at = folders.size(); at-- > 0;)
    {
        // The game's own can be a link to where it is kept.
        if (::rmdir(folders[at].c_str()) != 0 && errno != ENOENT &&
            (errno != ENOTDIR || ::unlink(folders[at].c_str()) != 0))
            return failed(folders[at], errno);
    }
    return result;
}

FolderDelete::~FolderDelete()
{
    stop_ = true;
    wait();
}

void FolderDelete::wait()
{
    if (worker_.joinable())
        worker_.join();
}

void FolderDelete::add(Game game)
{
    const std::lock_guard<std::mutex> lock(mutex_);
    games_.push_back(std::move(game));
    if (busy_)
        return;
    busy_ = true;
    wait(); // it has let go of the lock for the last time
    worker_ = std::thread([this]() { run(); });
}

void FolderDelete::run()
{
    for (;;)
    {
        Game game;
        {
            const std::lock_guard<std::mutex> lock(mutex_);
            if (games_.empty() || stop_.load())
            {
                busy_ = false;
                return;
            }
            game = games_.front();
        }
        library::Erased erased = erase_folder(game.folder, game.file, &stop_);
        const std::lock_guard<std::mutex> lock(mutex_);
        games_.pop_front();
        done_.push_back({std::move(game), std::move(erased)});
    }
}

std::vector<FolderDelete::Game> FolderDelete::games() const
{
    const std::lock_guard<std::mutex> lock(mutex_);
    return {games_.begin(), games_.end()};
}

std::optional<FolderDelete::Done> FolderDelete::take()
{
    const std::lock_guard<std::mutex> lock(mutex_);
    if (done_.empty())
        return std::nullopt;
    Done done = std::move(done_.front());
    done_.pop_front();
    return done;
}

} // namespace hui::orion
