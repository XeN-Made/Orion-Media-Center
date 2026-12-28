// ORION Media Center - Box art on its way to the folder the player chose, beside the screen.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/art_move.hpp"

#include <algorithm>
#include <utility>

#include <sys/stat.h>

namespace hui::orion
{

ArtMove::~ArtMove()
{
    stop_ = true;
    if (worker_.joinable())
        worker_.join();
}

void ArtMove::give_up()
{
    stop_ = true;
    asked_ = last_ = wanted_ = false;
    copied_ = 0;
}

void ArtMove::ask(float seconds)
{
    give_up();
    asked_ = true;
    rest_ = seconds;
}

bool ArtMove::due(float dt, bool downloading)
{
    downloaded_ = downloaded_ || downloading;
    if (!asked_)
        return false;
    rest_ -= dt;
    // The copy to the folder before may still be at its last picture.
    if (rest_ > 0.0f || running_.load() || (last_ && downloading))
        return false;
    asked_ = false;
    downloaded_ = downloading;
    return true;
}

void ArtMove::start(std::string from, std::string to)
{
    if (worker_.joinable())
        worker_.join();
    result_.reset(); // of a copy given up
    // A round that brings along what is new counts nothing: the screen goes
    // on saying that all of it is there.
    const bool count = !last_;
    if (count)
        seen_ = total_ = 0;
    stop_ = false;
    wanted_ = true;
    running_ = true;
    worker_ = std::thread([this, count, from = std::move(from), to = std::move(to)]()
                          { run(from, to, count); });
}

void ArtMove::run(const std::string &from, const std::string &to, bool count)
{
    TreeCopy result;
    struct stat info = {};
    // Nothing has to come from a folder that was never made, or whose drive
    // was taken away before.
    if (::stat(from.c_str(), &info) == 0)
    {
        if (count)
            total_ = count_files(from);
        result = copy_tree(from, to, &stop_, count ? &seen_ : nullptr);
    }
    const std::lock_guard<std::mutex> lock(mutex_);
    result_ = std::move(result);
    running_ = false;
}

std::optional<ArtMove::Progress> ArtMove::progress() const
{
    // Between two rounds it is on its way as well.
    if (!last_round() && !(wanted_ && running_.load()))
        return std::nullopt;
    const int total = total_.load();
    return Progress{std::min(seen_.load(), total), total};
}

std::optional<TreeCopy> ArtMove::take()
{
    if (asked_ || !wanted_ || running_.load())
        return std::nullopt;
    const std::lock_guard<std::mutex> lock(mutex_);
    std::optional<TreeCopy> done = std::exchange(result_, std::nullopt);
    if (!done)
        return std::nullopt;
    copied_ += done->copied;
    if (done->whole && downloaded_)
    {
        asked_ = last_ = true;
        rest_ = 0.0f;
        return std::nullopt;
    }
    done->copied = copied_;
    copied_ = 0;
    last_ = wanted_ = false;
    return done;
}

} // namespace hui::orion
