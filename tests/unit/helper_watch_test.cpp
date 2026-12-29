// ORION Media Center - Tests of the watch for the launch helper.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/helper_watch.hpp"

#include "core/save_file.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <string>
#include <sys/stat.h>

namespace
{

using hui::orion::HelperWatch;
using State = hui::orion::HelperWatch::State;

constexpr const char *kRefusal =
    "1798381537  start   firmware 14.60 is not known to this program: it did not run\n";

class HelperWatchTest : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        std::string name = (std::filesystem::temp_directory_path() / "orion-watch-XXXXXX").string();
        ASSERT_NE(::mkdtemp(name.data()), nullptr);
        dir_ = name;
        std::filesystem::create_directories(state_ = dir_ + "/state");
        std::filesystem::create_directories(app_ = dir_ + "/app");
        add(state_ + "/launch-request.txt", "PPSA90108\n");
    }
    void TearDown() override
    {
        std::filesystem::remove_all(dir_);
    }
    static void add(const std::string &path, const std::string &text)
    {
        std::ofstream(path, std::ios::app | std::ios::binary) << text;
    }
    // Sent, and this long ago by now.
    State after(float seconds)
    {
        for (int tenth = 0; tenth < static_cast<int>(seconds * 10.0f); ++tenth)
            watch_.update(0.1f);
        return watch_.state();
    }

    std::string dir_;
    std::string state_;
    std::string app_;
    HelperWatch watch_;
};

TEST_F(HelperWatchTest, NoneIsWaitedForBeforeOneWasSent)
{
    EXPECT_EQ(after(20.0f), State::idle);
}

TEST_F(HelperWatchTest, AHelperThatTookItsRequestRuns)
{
    watch_.expect(HelperWatch::look_before(state_, app_));
    EXPECT_EQ(after(1.0f), State::waiting);
    std::filesystem::remove(state_ + "/launch-request.txt");
    EXPECT_EQ(after(0.2f), State::runs);
    EXPECT_EQ(after(20.0f), State::runs);
}

// Another user than ORION may write to a file of ORION's folder and not take it
// out of the folder.
TEST_F(HelperWatchTest, ARequestThatWasEmptiedWasTakenToo)
{
    const std::string request = state_ + "/launch-request.txt";
    std::filesystem::permissions(request, std::filesystem::perms(0644));
    watch_.expect(HelperWatch::look_before(state_, app_));
    struct stat info = {};
    ASSERT_EQ(::stat(request.c_str(), &info), 0);
    EXPECT_EQ(info.st_mode & 0777, 0666u);
    EXPECT_EQ(after(1.0f), State::waiting);
    std::filesystem::resize_file(request, 0);
    EXPECT_EQ(after(0.2f), State::runs);
}

// It writes in its log what it was asked, in ORION's data folder or in ORION's
// own.
TEST_F(HelperWatchTest, ALineMoreInEitherLogIsASignOfIt)
{
    for (const std::string &folder : {state_, app_})
    {
        add(folder + "/launch-helper.txt", "1798380000  helper  done\n");
        watch_.expect(HelperWatch::look_before(state_, app_));
        EXPECT_EQ(after(1.0f), State::waiting) << folder;
        add(folder + "/launch-helper.txt", "1798381537  helper  asked");
        EXPECT_EQ(after(0.3f), State::waiting) << "half a line in " << folder;
        add(folder + "/launch-helper.txt", " to start PPSA90108\n");
        EXPECT_EQ(after(0.2f), State::runs) << folder;
    }
}

TEST_F(HelperWatchTest, AFirmwareItDoesNotKnowIsTheAnswer)
{
    for (const std::string &folder : {state_, app_})
    {
        watch_.expect(HelperWatch::look_before(state_, app_));
        add(folder + "/launch-helper.txt", kRefusal);
        EXPECT_EQ(after(0.2f), State::refused) << folder;
        EXPECT_EQ(watch_.firmware(), "14.60") << folder;
    }
}

// The console was updated since, or ORION was: what the log says of an earlier
// start is not the answer to this one.
TEST_F(HelperWatchTest, WhatAnEarlierOneSaidIsNotItsAnswer)
{
    add(state_ + "/launch-helper.txt", kRefusal);
    add(app_ + "/launch-helper.txt", kRefusal);
    watch_.expect(HelperWatch::look_before(state_, app_));
    EXPECT_EQ(after(1.0f), State::waiting);
    std::filesystem::remove(state_ + "/launch-request.txt");
    EXPECT_EQ(after(0.2f), State::runs);
}

TEST_F(HelperWatchTest, OneThatNeverShowsItselfIsGivenUp)
{
    watch_.expect(HelperWatch::look_before(state_, app_));
    EXPECT_EQ(after(hui::orion::kHelperWait - 0.5f), State::waiting);
    EXPECT_EQ(after(1.0f), State::silent);
    // The next one is waited for as long again.
    watch_.expect(HelperWatch::look_before(state_, app_));
    EXPECT_EQ(after(hui::orion::kHelperWait - 0.5f), State::waiting);
    watch_.forget();
    EXPECT_EQ(after(20.0f), State::idle);
}

// The helper runs as another user than ORION, and may not make files in
// ORION's folder everywhere.
TEST_F(HelperWatchTest, ItsLogIsMadeForItAndOpenToEveryUser)
{
    const mode_t mask = ::umask(022);
    watch_.expect(HelperWatch::look_before(state_, app_));
    ::umask(mask);
    struct stat info = {};
    ASSERT_EQ(::stat((state_ + "/launch-helper.txt").c_str(), &info), 0);
    EXPECT_EQ(info.st_mode & 0777, 0666u);
    EXPECT_EQ(info.st_size, 0);
    EXPECT_FALSE(std::filesystem::exists(app_ + "/launch-helper.txt"));
    // One that is there keeps what it holds.
    add(state_ + "/launch-helper.txt", "1798380000  helper  done\n");
    watch_.expect(HelperWatch::look_before(state_, app_));
    std::string log;
    ASSERT_TRUE(hui::save::read_file(state_ + "/launch-helper.txt", &log));
    EXPECT_EQ(log, "1798380000  helper  done\n");
}

TEST(UnknownFirmware, IsReadFromTheLineOfTheStartUpCodeAlone)
{
    using hui::orion::unknown_firmware;
    EXPECT_EQ(unknown_firmware(kRefusal), "14.60");
    EXPECT_EQ(unknown_firmware("0000000000  start   firmware 09.99 is not known to this program"),
              "9.99");
    EXPECT_EQ(unknown_firmware("1798381537  helper  asked to start PPSA90108"), "");
    EXPECT_EQ(unknown_firmware("1798381537  start   firmware 14.6"), "");
    EXPECT_EQ(unknown_firmware(""), "");
    // A game called so is no answer.
    EXPECT_EQ(unknown_firmware("1798381537  helper  notification \"firmware 14.60 is not known "
                               "to this program\": 0x00000000"),
              "");
}

} // namespace
