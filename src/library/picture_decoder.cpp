// ORION Media Center - Picture decoder: pictures read and decoded off the thread that draws.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/picture_decoder.hpp"

#include "core/save_file.hpp"

#include <algorithm>
#include <utility>

namespace hui::library
{

namespace
{

// A cover is a few hundred kilobytes, a full one a megabyte or two.
constexpr std::size_t kMaxFile = 8u << 20;
// Asked and never taken (a shelf run through at speed): the oldest wishes
// are dropped rather than decoded for nobody, unless asked to be kept.
constexpr std::size_t kMaxWaiting = 96;

} // namespace

PictureDecoder::PictureDecoder(bool threaded)
{
    threaded_ = threaded && thread_.start([this] { run(); });
}

PictureDecoder::~PictureDecoder()
{
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        stop_ = true;
    }
    wake_.notify_all();
    thread_.join();
}

PictureDecoder::Picture PictureDecoder::decode(const Job &job)
{
    Picture picture;
    picture.key = job.key;
    picture.path = job.path;
    std::string bytes;
    picture.ok = save::read_file(job.path, &bytes, kMaxFile) &&
                 decode_png(bytes, job.max_size, &picture.image);
    if (!picture.ok)
        picture.image = Image();
    return picture;
}

void PictureDecoder::ask(const std::string &key, const std::string &path, int max_size, bool keep)
{
    Job job{key, path, max_size, keep};
    if (!threaded_)
    {
        if (keys_.insert(key).second)
            done_.push_back(decode(job));
        return;
    }
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        if (!keys_.insert(key).second)
            return;
        jobs_.push_back(std::move(job));
        // Only wishes that may be dropped count towards the limit. Counted
        // with the kept ones, a launch's covers (hundreds, all kept) made
        // every other wish the oldest droppable one the moment it came: the
        // cover in front of the player was dropped on each frame that asked
        // for it, until the launch's were done.
        const auto droppable = [](const Job &waiting) { return !waiting.keep; };
        if (!keep && static_cast<std::size_t>(
                         std::count_if(jobs_.begin(), jobs_.end(), droppable)) > kMaxWaiting)
        {
            const auto oldest = std::find_if(jobs_.begin(), jobs_.end(), droppable);
            keys_.erase(oldest->key);
            jobs_.erase(oldest);
        }
    }
    wake_.notify_one();
}

bool PictureDecoder::busy(const std::string &key) const
{
    const std::lock_guard<std::mutex> lock(mutex_);
    return keys_.count(key) != 0;
}

bool PictureDecoder::idle() const
{
    const std::lock_guard<std::mutex> lock(mutex_);
    return keys_.empty();
}

std::vector<PictureDecoder::Picture> PictureDecoder::take(int budget)
{
    std::vector<Picture> taken;
    const std::lock_guard<std::mutex> lock(mutex_);
    const std::size_t count = std::min(done_.size(), static_cast<std::size_t>(std::max(budget, 0)));
    for (std::size_t i = 0; i < count; ++i)
    {
        keys_.erase(done_[i].key);
        taken.push_back(std::move(done_[i]));
    }
    done_.erase(done_.begin(), done_.begin() + static_cast<std::ptrdiff_t>(count));
    return taken;
}

void PictureDecoder::run()
{
    for (;;)
    {
        Job job;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait(lock, [this] { return stop_ || !jobs_.empty(); });
            if (stop_)
                return;
            // The newest of the kind whose turn it is, or of the other kind
            // when none of that waits. In turns, because either alone holds
            // the other up: a launch's covers (kept, hundreds) the one in
            // front of the player, a shelf run through at speed the covers.
            std::size_t at = jobs_.size() - 1;
            for (std::size_t i = jobs_.size(); i-- > 0;)
            {
                if (jobs_[i].keep == kept_next_)
                {
                    at = i;
                    break;
                }
            }
            kept_next_ = !jobs_[at].keep;
            job = std::move(jobs_[at]);
            jobs_.erase(jobs_.begin() + static_cast<std::ptrdiff_t>(at));
        }
        Picture picture = decode(job);
        const std::lock_guard<std::mutex> lock(mutex_);
        done_.push_back(std::move(picture));
    }
}

} // namespace hui::library
