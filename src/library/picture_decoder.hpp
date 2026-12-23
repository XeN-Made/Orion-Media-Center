// ORION Media Center - Picture decoder: pictures read and decoded off the thread that draws.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/stack_thread.hpp"
#include "library/icon.hpp"

#include <condition_variable>
#include <mutex>
#include <string>
#include <unordered_set>
#include <vector>

namespace hui::library
{

// Reading a cover from a drive and decoding it takes from a few
// milliseconds to over a hundred (a full cover): done on the frame that
// draws, the shelf stalls as it slides. This does both on a thread of its
// own; the drawing thread asks, and takes what is ready to upload it.
//
//   library::PictureDecoder decoder(true);
//   decoder.ask("f:" + id, path, 1600);            // once; asking again while busy does nothing
//   for (auto &picture : decoder.take(2))          // every frame
//       upload(picture);
//
// Unthreaded (false, or a thread that could not be made) it decodes inside
// ask(): for the PC preview, whose pictures must not depend on timing.
class PictureDecoder
{
  public:
    struct Picture
    {
        std::string key;
        std::string path;
        Image image; // empty when it could not be read or decoded
        bool ok = false;
    };

    explicit PictureDecoder(bool threaded);
    PictureDecoder(const PictureDecoder &) = delete;
    PictureDecoder &operator=(const PictureDecoder &) = delete;
    ~PictureDecoder();

    // The file at `path`, box-filtered down until neither side exceeds
    // max_size. Nothing while `key` is being decoded or waits to be taken.
    // The newest asked is decoded first: what is on screen now, before what
    // was passed on the way. When too many wait the oldest is dropped, for a
    // caller that asks again on every frame it still wants the picture; one
    // that asks once says keep, and its picture always comes. Kept pictures
    // do not count as waiting, and the two kinds are decoded in turns:
    // however many are kept, the newest wish stays and comes next but one.
    void ask(const std::string &key, const std::string &path, int max_size, bool keep = false);
    bool busy(const std::string &key) const;
    // Nothing asked is being decoded or waits to be taken.
    bool idle() const;
    // At most `budget` decoded pictures, oldest first.
    std::vector<Picture> take(int budget);

  private:
    struct Job
    {
        std::string key;
        std::string path;
        int max_size = 0;
        bool keep = false;
    };
    static Picture decode(const Job &job);
    void run();

    mutable std::mutex mutex_;
    std::condition_variable wake_;
    std::vector<Job> jobs_;
    std::vector<Picture> done_;
    std::unordered_set<std::string> keys_;
    bool stop_ = false;
    bool kept_next_ = false; // whose turn it is: a kept picture's, or a wish's
    bool threaded_ = false;
    StackThread thread_;
};

} // namespace hui::library
