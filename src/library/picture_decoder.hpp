// ORION Media Center - Picture decoder: pictures read and decoded off the thread that draws.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/stack_thread.hpp"
#include "library/icon.hpp"

#include <condition_variable>
#include <cstdint>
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
//   decoder.ask("i:" + id, path, 256);    // once; asking again while busy does nothing
//   decoder.wish({{"f:" + front, ...}});  // every frame: what is wished for now
//   for (auto &picture : decoder.take(2)) // every frame
//       upload(picture);
//
// Unthreaded (false, or a thread that could not be made) it decodes inside
// the call: for the PC preview, whose pictures must not depend on timing.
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

    // A picture wished for, decoded as ask() says.
    struct Wish
    {
        std::string key;
        std::string path;
        int max_size = 0;
    };

    // What is done to a picture once it is decoded.
    enum class Finish : std::uint8_t
    {
        none,
        trim, // without the clear margin it was cut out with (trim_clear)
        join, // its lower half says how solid its upper half is (join_cover)
    };

    explicit PictureDecoder(bool threaded);
    PictureDecoder(const PictureDecoder &) = delete;
    PictureDecoder &operator=(const PictureDecoder &) = delete;
    ~PictureDecoder();

    // The file at `path`, box-filtered down until neither side exceeds
    // max_size: it always comes. Nothing while `key` is being decoded or
    // waits to be taken. The newest asked for is decoded first.
    void ask(const std::string &key, const std::string &path, int max_size,
             Finish finish = Finish::none);
    // What is wished for now, what matters most first, in place of what was
    // wished for before: a shelf run through at speed leaves nothing behind
    // that would be decoded for nobody. Every frame, until they have come.
    // Those asked for and the wishes are decoded in turns, for either alone
    // would hold the other up: a launch's covers (hundreds) the one in front
    // of the player, the shelf the covers.
    void wish(const std::vector<Wish> &wishes);
    bool busy(const std::string &key) const;
    // Nothing asked is being decoded or waits to be taken.
    bool idle() const;
    // At most `budget` decoded pictures, oldest first.
    std::vector<Picture> take(int budget);
    // Held, the thread decodes only what it was asked for; the wishes wait.
    // For a caller that has more decoded pictures than it can send: each
    // takes up to 10 MB of a heap that is fixed.
    void hold_wishes(bool held);

  private:
    struct Job
    {
        std::string key;
        std::string path;
        int max_size = 0;
        Finish finish = Finish::none;
        bool wish = false;
    };
    static Picture decode(const Job &job);
    void run();

    mutable std::mutex mutex_;
    std::condition_variable wake_;
    std::vector<Job> jobs_; // of each kind, what comes next is the last
    std::vector<Picture> done_;
    std::unordered_set<std::string> keys_;
    bool stop_ = false;
    bool held_ = false;       // the wishes wait
    bool asked_next_ = false; // whose turn it is: one asked for, or a wish's
    bool wished_ = false;     // the last wish() wished for something; the caller's side
    bool threaded_ = false;
    StackThread thread_;
};

} // namespace hui::library
