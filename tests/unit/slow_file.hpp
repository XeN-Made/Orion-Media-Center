// ORION Media Center - Tests: a file that takes as long to read as the test likes.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdio>
#include <fstream>
#include <string>
#include <utility>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace hui::testing
{

// A FIFO under the file's name: whoever reads it waits for what the test has to
// say, caught in the middle of what it does. Declared after what reads it, so
// that it ends first, however the test ends: what waits would never end.
class SlowFile
{
  public:
    explicit SlowFile(std::string path)
        : path_(std::move(path)), made_(::mkfifo(path_.c_str(), 0600) == 0)
    {
    }
    ~SlowFile()
    {
        finish({});
    }
    SlowFile(const SlowFile &) = delete;
    SlowFile &operator=(const SlowFile &) = delete;

    bool made() const
    {
        return made_;
    }
    // Somebody has it open, and waits.
    bool being_read()
    {
        if (gate_ < 0)
            gate_ = ::open(path_.c_str(), O_WRONLY | O_NONBLOCK);
        return gate_ >= 0;
    }
    // This is in it: for who waits, and as a file like any other for who comes
    // later. At most as much as a pipe holds.
    void finish(const std::string &bytes)
    {
        if (!std::exchange(made_, false))
            return;
        const bool waiting = being_read();
        // Held open, or who opens it just now would wait for ever.
        const int open = ::open(path_.c_str(), O_RDWR | O_NONBLOCK);
        if (waiting)
        {
            static_cast<void>(::write(gate_, bytes.data(), bytes.size()) == 0);
            ::close(gate_);
        }
        std::ofstream(path_ + ".new", std::ios::binary) << bytes;
        std::rename((path_ + ".new").c_str(), path_.c_str());
        ::close(open);
    }

  private:
    std::string path_;
    bool made_ = false;
    int gate_ = -1;
};

} // namespace hui::testing
