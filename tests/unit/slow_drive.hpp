// ORION Media Center - Tests: a drive that takes as long to write to as the test likes.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/saver.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
#include <utility>

namespace hui::testing
{

// A file handed over to the save::Saver (there has to be one) that is being
// written until go_on() or the end of this: whatever is handed over after it
// waits as well. (Where a file is written first there is a pipe, which opens
// once someone reads it. A pipe is no file to keep: this one is never there, and
// counts as not written.)
class SlowDrive
{
  public:
    explicit SlowDrive(std::string path) : path_(std::move(path))
    {
        EXPECT_EQ(::mkfifo((path_ + ".tmp").c_str(), 0600), 0);
        save::write_soon(path_, "slow");
        while (!save::being_written(path_))
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ~SlowDrive()
    {
        go_on();
        save::settle();
        ::close(reader_);
    }
    SlowDrive(const SlowDrive &) = delete;
    SlowDrive &operator=(const SlowDrive &) = delete;

    void go_on()
    {
        if (reader_ < 0)
            reader_ = ::open((path_ + ".tmp").c_str(), O_RDONLY | O_NONBLOCK);
    }
    const std::string &path() const
    {
        return path_;
    }

  private:
    std::string path_;
    int reader_ = -1;
};

} // namespace hui::testing
