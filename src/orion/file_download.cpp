// ORION Media Center - One file fetched on a thread of its own, and the files that come with it.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/file_download.hpp"

#include "core/save_file.hpp"

#include <cstdio>
#include <utility>

#include <sys/stat.h>

namespace hui::orion
{

namespace
{

// A folder and the ones above it, as needed.
bool make_folders(const std::string &path)
{
    for (std::size_t at = path.find('/', 1); at != std::string::npos; at = path.find('/', at + 1))
        save::ensure_directory(path.substr(0, at));
    return save::ensure_directory(path);
}

} // namespace

FileDownload::FileDownload(Fetch fetch) : fetch_(std::move(fetch))
{
}

FileDownload::~FileDownload()
{
    wait();
}

void FileDownload::wait()
{
    if (worker_.joinable())
        worker_.join();
}

std::string FileDownload::error() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return error_;
}

std::uint64_t FileDownload::written() const
{
    std::string part;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        part = path_ + ".part";
    }
    struct stat info = {};
    const std::uint64_t own =
        ::stat(part.c_str(), &info) == 0 ? static_cast<std::uint64_t>(info.st_size) : 0;
    return own + along_.whole + along_.running;
}

std::string FileDownload::path() const
{
    if (!running())
        return {};
    std::lock_guard<std::mutex> lock(mutex_);
    return path_;
}

bool FileDownload::start(std::string url, std::vector<std::string> headers, std::string path)
{
    if (running())
        return false;
    const std::size_t slash = path.rfind('/');
    if (slash == std::string::npos || !make_folders(path.substr(0, slash)))
        return false;
    wait();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        error_.clear();
        path_ = path;
    }
    along_.whole = 0;
    along_.running = 0;
    state_ = State::running;
    worker_ = std::thread(
        [this, url = std::move(url), headers = std::move(headers), path = std::move(path)]()
        {
            // A game can be several gigabytes (a PS2 disc): the limit is only
            // there so a server answering forever cannot fill the drive.
            constexpr std::size_t kMaxGame = static_cast<std::size_t>(32) << 30;
            std::string error;
            bool came = fetch_(url, headers, path, kMaxGame, &along_, &error);
            // What an upload that was cut off leaves there: a game that starts
            // nothing, or a save that takes the place of the player's own.
            struct stat info = {};
            if (came && ::stat(path.c_str(), &info) == 0 && info.st_size == 0)
            {
                std::remove(path.c_str());
                error = "the file on the server is empty";
                came = false;
            }
            if (!came)
            {
                std::lock_guard<std::mutex> lock(mutex_);
                error_ = error.empty() ? std::string("the download failed") : error;
            }
            state_ = State::ended;
        });
    return true;
}

} // namespace hui::orion
