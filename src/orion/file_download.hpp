// ORION Media Center - One file fetched on a thread of its own, and the files that come with it.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace hui::orion
{

// The bytes of the files that come along with the one that is fetched (a
// disc's tracks with its sheet, orion/share_copy.hpp), counted as they are
// written.
struct CameAlong
{
    std::atomic<std::uint64_t> whole{0};   // of those that are here
    std::atomic<std::uint64_t> running{0}; // of the one on its way
};

// One file fetched on a thread of its own: a game from RomM or a network
// drive the first time it is played. The file grows at <path>.part until it
// is whole.
//
//   FileDownload download(fetch);
//   download.start(url, headers, "/data/orion/romm/games/gba/Moon Garden.gba");
//   ...every frame: if (download.take_finished()) download.error() or play it
class FileDownload
{
  public:
    using Fetch = std::function<bool(
        const std::string &url, const std::vector<std::string> &headers, const std::string &path,
        std::size_t limit, CameAlong *along, std::string *error)>;

    explicit FileDownload(Fetch fetch);
    ~FileDownload();
    FileDownload(const FileDownload &) = delete;
    FileDownload &operator=(const FileDownload &) = delete;

    // False while one is running, or when the folder cannot be made.
    bool start(std::string url, std::vector<std::string> headers, std::string path);
    // From start() until take_finished() has told its end. One that is done
    // and not told yet still counts: a queue that started its next file over
    // it took the end of the one before for that file's own.
    bool running() const
    {
        return state_.load() != State::idle;
    }
    // Once, after it ended.
    bool take_finished()
    {
        State ended = State::ended;
        return state_.compare_exchange_strong(ended, State::idle);
    }
    // Empty when the last one worked.
    std::string error() const;
    // The bytes written so far: the .part file's size, and what came along.
    std::uint64_t written() const;
    // Where the file on its way goes; empty with none (not running()).
    std::string path() const;
    void wait();

  private:
    enum class State : std::uint8_t
    {
        idle,
        running,
        ended, // and not told yet
    };

    Fetch fetch_;
    std::thread worker_;
    std::atomic<State> state_{State::idle};
    CameAlong along_;
    mutable std::mutex mutex_;
    std::string error_;
    std::string path_;
};

} // namespace hui::orion
