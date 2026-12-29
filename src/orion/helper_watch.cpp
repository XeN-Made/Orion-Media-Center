// ORION Media Center - Whether the launch helper runs, before ORION closes for it.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/helper_watch.hpp"

#include "core/save_file.hpp"

#include <cstdio>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>

namespace hui::orion
{
namespace
{

// Around the firmware's number in the line payload/start/firmware.patch writes
// (tests/test_payload_start.py compares the two).
constexpr char kFirmware[] = "  start   firmware ";
constexpr char kNotKnown[] = " is not known to this program";

constexpr float kLookEvery = 0.1f;
constexpr std::size_t kMaxNews = 4096; // a helper writes a few lines in this time

// -1: it is not there.
std::int64_t size_of(const std::string &path)
{
    struct stat info = {};
    return ::stat(path.c_str(), &info) == 0 ? static_cast<std::int64_t>(info.st_size) : -1;
}

// Made for the helper, open to every user: where it may not make a file in ORION's
// folder, it may still write in one that is there.
void make_log(const std::string &path)
{
    const int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (fd < 0)
        return;
    ::fchmod(fd, 0666); // the process's own mask took some of it away
    ::close(fd);
}

// What was added to a file since it had this size.
std::string added(const std::string &path, std::int64_t from)
{
    std::string news;
    std::FILE *file = std::fopen(path.c_str(), "rb");
    if (file == nullptr)
        return news;
    if (std::fseek(file, static_cast<long>(from), SEEK_SET) == 0)
    {
        news.resize(kMaxNews);
        news.resize(std::fread(news.data(), 1, news.size(), file));
    }
    std::fclose(file);
    return news;
}

} // namespace

std::string unknown_firmware(std::string_view line)
{
    const std::size_t before = line.find(kFirmware);
    if (before == std::string_view::npos)
        return {};
    line.remove_prefix(before + sizeof(kFirmware) - 1);
    const std::size_t after = line.find(kNotKnown);
    if (after == std::string_view::npos)
        return {};
    std::string firmware(line.substr(0, after));
    if (firmware.size() > 1 && firmware[0] == '0') // "09.60"
        firmware.erase(0, 1);
    return firmware;
}

HelperWatch::Before HelperWatch::look_before(const std::string &state_dir,
                                             const std::string &app_dir)
{
    Before before;
    before.request = state_dir + "/launch-request.txt";
    save::set_mode(before.request, 0666, false);
    before.logs[0].path = state_dir + "/launch-helper.txt";
    before.logs[1].path = app_dir + "/launch-helper.txt";
    make_log(before.logs[0].path);
    for (Log &log : before.logs)
        log.size = size_of(log.path);
    return before;
}

void HelperWatch::expect(Before before)
{
    state_ = State::waiting;
    before_ = std::move(before);
    firmware_.clear();
    waited_ = 0.0f;
    since_look_ = 0.0f;
}

void HelperWatch::update(float dt)
{
    if (state_ != State::waiting)
        return;
    waited_ += dt;
    since_look_ += dt;
    if (since_look_ < kLookEvery)
        return;
    since_look_ = 0.0f;
    look();
    if (state_ == State::waiting && waited_ >= kHelperWait)
        state_ = State::silent;
}

void HelperWatch::look()
{
    for (const Log &log : before_.logs)
    {
        if (size_of(log.path) <= log.size)
            continue;
        const std::string news = added(log.path, log.size < 0 ? 0 : log.size);
        for (std::size_t start = 0, end; (end = news.find('\n', start)) != std::string::npos;
             start = end + 1)
        {
            const std::string firmware =
                unknown_firmware(std::string_view(news).substr(start, end - start));
            if (!firmware.empty())
            {
                firmware_ = firmware;
                state_ = State::refused;
                return;
            }
            state_ = State::runs;
        }
    }
    if (size_of(before_.request) <= 0)
        state_ = State::runs;
}

} // namespace hui::orion
