// ORION Media Center - Files saved behind the frame, on a thread of their own.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/saver.hpp"

#include "core/save_file.hpp"

#include <algorithm>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <limits>
#include <mutex>
#include <optional>
#include <utility>

namespace hui::save
{

namespace
{

struct File
{
    std::string path;
    std::string data;
    bool removed = false;
    std::uint64_t number = 0;
};
struct Errand
{
    std::function<void()> work;
    std::uint64_t after = 0; // the file it waits for, and all before that
    std::uint64_t number = 0;
};

constexpr std::uint64_t kNone = std::numeric_limits<std::uint64_t>::max();

// What was handed over. It outlives every Saver, and threads that still save
// something as the app ends: it is never destroyed.
struct Queue
{
    std::mutex mutex;
    std::condition_variable changed;

    bool takes_files = false;
    bool takes_errands = false;
    bool ending = false; // what is left is done, then the threads end
    Saver::Failed failed;

    std::deque<File> files;
    std::optional<File> writing;
    std::uint64_t last_file = 0;
    std::deque<Errand> errands;
    std::uint64_t running = kNone;
    std::uint64_t last_errand = 0;

    // The oldest that is not done.
    std::uint64_t oldest_file() const
    {
        return writing ? writing->number : files.empty() ? kNone : files.front().number;
    }
    std::uint64_t oldest_errand() const
    {
        return running != kNone ? running : errands.empty() ? kNone : errands.front().number;
    }
};

Queue &queue()
{
    static Queue &one = *new Queue;
    return one;
}

void write_files()
{
    Queue &all = queue();
    std::unique_lock<std::mutex> lock(all.mutex);
    for (;;)
    {
        all.changed.wait(lock, [&all]() { return !all.files.empty() || all.ending; });
        if (all.files.empty())
        {
            all.takes_files = false; // what an errand saves yet, it writes on the spot
            return;
        }
        all.writing = std::move(all.files.front());
        all.files.pop_front();
        // Others only read it while it is being written.
        const File &file = *all.writing;
        lock.unlock();
        const std::string error =
            file.removed ? remove_now(file.path) : write_now(file.path, file.data);
        if (!error.empty() && all.failed)
            all.failed(file.path, error);
        lock.lock();
        all.writing.reset();
        all.changed.notify_all();
    }
}

void run_errands()
{
    Queue &all = queue();
    std::unique_lock<std::mutex> lock(all.mutex);
    for (;;)
    {
        all.changed.wait(lock, [&all]() { return !all.errands.empty() || all.ending; });
        if (all.errands.empty())
        {
            all.takes_errands = false;
            return;
        }
        const Errand errand = std::move(all.errands.front());
        all.errands.pop_front();
        all.running = errand.number;
        all.changed.wait(lock, [&]() { return all.oldest_file() > errand.after; });
        lock.unlock();
        errand.work();
        lock.lock();
        all.running = kNone;
        all.changed.notify_all();
    }
}

// Whether a file was handed over. Of one that waits already there is one place
// in the row, with the newest in it.
bool hand_over(const std::string &path, std::string *data, bool removed)
{
    Queue &all = queue();
    const std::lock_guard<std::mutex> lock(all.mutex);
    if (!all.takes_files)
        return false;
    auto file = std::find_if(all.files.begin(), all.files.end(),
                             [&path](const File &one) { return one.path == path; });
    if (file == all.files.end())
    {
        all.files.emplace_back();
        file = std::prev(all.files.end());
        file->path = path;
        file->number = ++all.last_file;
    }
    file->data = std::move(*data);
    file->removed = removed;
    all.changed.notify_all();
    return true;
}

} // namespace

Saver::Saver(Failed failed)
{
    Queue &all = queue();
    {
        const std::lock_guard<std::mutex> lock(all.mutex);
        if (all.takes_files)
            return; // there is one
        all.takes_files = all.takes_errands = true;
        all.ending = false;
        all.failed = std::move(failed);
    }
    files_ = std::thread(write_files);
    errands_ = std::thread(run_errands);
}

Saver::~Saver()
{
    if (!files_.joinable())
        return;
    Queue &all = queue();
    {
        const std::lock_guard<std::mutex> lock(all.mutex);
        all.ending = true;
        all.changed.notify_all();
    }
    errands_.join();
    files_.join();
}

std::string write_soon(const std::string &path, std::string data)
{
    if (hand_over(path, &data, false))
        return {};
    return write_atomic(path, data);
}

void remove_soon(const std::string &path)
{
    std::string nothing;
    if (!hand_over(path, &nothing, true))
        remove_now(path);
}

void errand(std::function<void()> work)
{
    Queue &all = queue();
    {
        const std::lock_guard<std::mutex> lock(all.mutex);
        if (all.takes_errands)
        {
            all.errands.push_back({std::move(work), all.last_file, ++all.last_errand});
            all.changed.notify_all();
            return;
        }
    }
    work();
}

void settle()
{
    Queue &all = queue();
    std::unique_lock<std::mutex> lock(all.mutex);
    all.changed.wait(lock, [&all, last = all.last_file]() { return all.oldest_file() > last; });
}

void finish()
{
    Queue &all = queue();
    std::unique_lock<std::mutex> lock(all.mutex);
    all.changed.wait(lock, [&all, last = all.last_errand]() { return all.oldest_errand() > last; });
    all.changed.wait(lock, [&all, last = all.last_file]() { return all.oldest_file() > last; });
}

Waiting waiting(const std::string &path, std::string *data)
{
    Queue &all = queue();
    const std::lock_guard<std::mutex> lock(all.mutex);
    const File *newest = nullptr;
    if (all.writing && all.writing->path == path)
        newest = &*all.writing;
    for (const File &file : all.files)
    {
        if (file.path == path)
            newest = &file;
    }
    if (newest == nullptr)
        return Waiting::no;
    if (newest->removed)
        return Waiting::removed;
    *data = newest->data;
    return Waiting::text;
}

void make_way(const std::string &path)
{
    Queue &all = queue();
    std::unique_lock<std::mutex> lock(all.mutex);
    if (std::erase_if(all.files, [&path](const File &file) { return file.path == path; }) > 0)
        all.changed.notify_all();
    all.changed.wait(lock, [&]() { return !all.writing || all.writing->path != path; });
}

bool being_written(const std::string &path)
{
    Queue &all = queue();
    const std::lock_guard<std::mutex> lock(all.mutex);
    return all.writing && all.writing->path == path;
}

} // namespace hui::save
