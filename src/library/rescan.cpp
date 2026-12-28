// ORION Media Center - Rescan: the emulators' games looked for again, off the drawing thread.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/rescan.hpp"

#include <algorithm>
#include <iterator>
#include <memory>
#include <utility>

namespace hui::library
{
namespace
{

// The stack the start-up's reader has, which runs the same search: a
// console thread's own is too small for it.
constexpr std::size_t kStack = 4u << 20;

} // namespace

Rescan::Rescan(Find find, bool threaded, std::function<void()> on_thread)
    : find_(std::move(find)), on_thread_(std::move(on_thread)), threaded_(threaded)
{
}

void Rescan::ask()
{
    asked_ = true;
}

void Rescan::start(const std::vector<Title> &titles, const std::unordered_set<std::string> &gone)
{
    if (!asked_)
        return;
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        if (state_ != State::idle)
            return;
        state_ = State::running;
    }
    asked_ = false;
    // The thread's own copy: the library goes on changing under the caller.
    // Without the games, thousands of them on some consoles, which the
    // search would only pass over.
    const auto own = std::make_shared<std::vector<Title>>();
    std::copy_if(titles.begin(), titles.end(), std::back_inserter(*own), [&gone](const Title &title)
                 { return !title.is_rom() && gone.count(title.id) == 0; });
    if (threaded_ && thread_.start(
                         [this, own]
                         {
                             if (on_thread_)
                                 on_thread_();
                             finish(find_(*own));
                         },
                         kStack))
        return;
    finish(find_(*own));
}

void Rescan::finish(EmulatorGames found)
{
    const std::lock_guard<std::mutex> lock(mutex_);
    found_ = std::move(found);
    state_ = State::done;
}

std::optional<EmulatorGames> Rescan::take()
{
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        if (state_ != State::done)
            return std::nullopt;
    }
    // Done was the thread's last word: it has ended, or is about to.
    thread_.join();
    const std::lock_guard<std::mutex> lock(mutex_);
    state_ = State::idle;
    return std::exchange(found_, {});
}

bool Rescan::busy() const
{
    if (asked_)
        return true;
    const std::lock_guard<std::mutex> lock(mutex_);
    return state_ != State::idle;
}

} // namespace hui::library
