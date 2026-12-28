// ORION Media Center - How large games are by their files, discs in several files among them.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/game_sizes.hpp"

#include "library/game_files.hpp"

#include <utility>

namespace hui::orion
{

GameSizes::~GameSizes()
{
    stop_ = true;
    wait();
}

void GameSizes::wait()
{
    if (worker_.joinable())
        worker_.join();
}

std::uint64_t GameSizes::of(const std::string &file)
{
    const std::lock_guard<std::mutex> lock(mutex_);
    const auto [at, fresh] = known_.try_emplace(file, 0);
    if (!fresh)
        return at->second;
    if (!library::in_several_files(file))
        return at->second = library::game_bytes(file);
    asked_.push_back(file);
    if (!busy_)
    {
        busy_ = true;
        wait(); // it has let go of the lock for the last time
        worker_ = std::thread([this]() { run(); });
    }
    return 0;
}

void GameSizes::run()
{
    for (;;)
    {
        std::string file;
        {
            const std::lock_guard<std::mutex> lock(mutex_);
            if (asked_.empty() || stop_.load())
            {
                busy_ = false;
                new_ = true;
                return;
            }
            file = std::move(asked_.front());
            asked_.pop_front();
        }
        const std::uint64_t bytes = library::game_bytes(file);
        const std::lock_guard<std::mutex> lock(mutex_);
        // Forgotten meanwhile, it may be another file by now.
        if (const auto at = known_.find(file); at != known_.end())
            at->second = bytes;
    }
}

bool GameSizes::take_new()
{
    const std::lock_guard<std::mutex> lock(mutex_);
    return std::exchange(new_, false);
}

void GameSizes::forget(const std::string &file)
{
    const std::lock_guard<std::mutex> lock(mutex_);
    known_.erase(file);
}

void GameSizes::forget_all()
{
    const std::lock_guard<std::mutex> lock(mutex_);
    known_.clear();
}

} // namespace hui::orion
