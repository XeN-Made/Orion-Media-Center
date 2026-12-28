// ORION Media Center - Picture decoder: pictures read and decoded off the thread that draws.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/picture_decoder.hpp"

#include "core/save_file.hpp"

#include <algorithm>
#include <utility>

namespace hui::library
{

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
    picture.ok = save::read_file(job.path, &bytes, kPictureFile) &&
                 decode_png(bytes, job.max_size, &picture.image);
    if (!picture.ok)
        picture.image = Image();
    else if (job.finish == Finish::trim)
        trim_clear(&picture.image);
    else if (job.finish == Finish::join)
    {
        join_cover(&picture.image);
        picture.ok = !picture.image.rgba.empty();
    }
    return picture;
}

void PictureDecoder::ask(const std::string &key, const std::string &path, int max_size,
                         Finish finish)
{
    Job job{key, path, max_size, finish};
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
    }
    wake_.notify_one();
}

void PictureDecoder::wish(const std::vector<Wish> &wishes)
{
    if (wishes.empty() && !wished_)
        return; // most frames
    wished_ = !wishes.empty();
    const auto job_of = [](const Wish &wish)
    { return Job{wish.key, wish.path, wish.max_size, Finish::none, true}; };
    if (!threaded_)
    {
        for (const Wish &one : wishes)
        {
            if (keys_.insert(one.key).second)
                done_.push_back(decode(job_of(one)));
        }
        return;
    }
    {
        // All of them under one lock: the thread woken by the first would
        // begin with that one, whatever comes after it.
        const std::lock_guard<std::mutex> lock(mutex_);
        std::erase_if(jobs_,
                      [&](const Job &waiting)
                      {
                          if (waiting.wish)
                              keys_.erase(waiting.key);
                          return waiting.wish;
                      });
        for (auto one = wishes.rbegin(); one != wishes.rend(); ++one)
        {
            if (keys_.insert(one->key).second)
                jobs_.push_back(job_of(*one));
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

void PictureDecoder::hold_wishes(bool held)
{
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        if (std::exchange(held_, held) == held)
            return;
    }
    wake_.notify_one();
}

void PictureDecoder::run()
{
    for (;;)
    {
        Job job;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            const auto has_its_turn = [this](const Job &waiting)
            { return !waiting.wish || !held_; };
            wake_.wait(lock, [&]
                       { return stop_ || std::any_of(jobs_.begin(), jobs_.end(), has_its_turn); });
            if (stop_)
                return;
            // The next of the kind whose turn it is, or of the other kind when
            // none of that waits.
            const bool wish_turn = !held_ && !asked_next_;
            std::size_t at = jobs_.size() - 1;
            for (std::size_t i = jobs_.size(); i-- > 0;)
            {
                if (jobs_[i].wish == wish_turn)
                {
                    at = i;
                    break;
                }
            }
            asked_next_ = jobs_[at].wish;
            job = std::move(jobs_[at]);
            jobs_.erase(jobs_.begin() + static_cast<std::ptrdiff_t>(at));
        }
        Picture picture = decode(job);
        const std::lock_guard<std::mutex> lock(mutex_);
        done_.push_back(std::move(picture));
    }
}

} // namespace hui::library
