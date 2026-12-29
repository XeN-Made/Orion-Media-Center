// ORION Media Center - Tests: files saved behind the frame, their order and reading them back.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/saver.hpp"

#include "core/save_file.hpp"
#include "slow_drive.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <cerrno>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <future>
#include <iterator>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace
{

using hui::testing::SlowDrive;
namespace save = hui::save;

class SaverTest : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        dir_ = ::testing::TempDir() + "orion-saver";
        std::filesystem::remove_all(dir_);
        ASSERT_TRUE(save::ensure_directory(dir_));
    }
    void TearDown() override
    {
        std::filesystem::remove_all(dir_);
    }
    std::string file(const std::string &name) const
    {
        return dir_ + "/" + name;
    }
    // What is on the drive, whatever is on its way there.
    static std::string on_drive(const std::string &path)
    {
        std::ifstream in(path, std::ios::binary);
        return in ? std::string(std::istreambuf_iterator<char>(in), {}) : "(not there)";
    }
    static std::string read(const std::string &path)
    {
        std::string text;
        return save::read_file(path, &text) ? text : "(not there)";
    }

    std::string dir_;
};

TEST_F(SaverTest, WithoutOneAllIsDoneOnTheSpot)
{
    const std::string tab = file("tab");
    EXPECT_EQ(save::write_soon(tab, "games"), "");
    EXPECT_EQ(on_drive(tab), "games");
    bool done = false;
    save::errand([&]() { done = true; });
    EXPECT_TRUE(done);
    save::remove_soon(tab);
    EXPECT_EQ(on_drive(tab), "(not there)");
    save::remove_soon(tab); // it was not there: nothing to say
    EXPECT_NE(save::write_soon(file("no folder/tab"), "games"), "");
    save::settle();
    save::finish();
}

// The frame that hands a file over does not wait for the drive, and whoever
// reads it from then on has what was handed over last.
TEST_F(SaverTest, WhatIsHandedOverIsReadBackAtOnce)
{
    const save::Saver saver;
    const std::string tab = file("tab");
    ASSERT_EQ(save::write_atomic(tab, "all"), "");
    SlowDrive slow(file("slow"));
    EXPECT_EQ(save::write_soon(tab, "games"), "");
    EXPECT_EQ(on_drive(tab), "all");
    EXPECT_EQ(read(tab), "games");
    save::write_soon(tab, "media");
    EXPECT_EQ(read(tab), "media");
    std::string text;
    EXPECT_FALSE(save::read_file(tab, &text, 4)); // it is longer
    EXPECT_TRUE(save::read_file(tab, &text, 5));
    save::remove_soon(tab);
    errno = 0;
    EXPECT_FALSE(save::read_file(tab, &text));
    EXPECT_EQ(errno, ENOENT);
    EXPECT_EQ(on_drive(tab), "all");
    save::write_soon(tab, "favourites");
    EXPECT_EQ(read(tab), "favourites");
    slow.go_on();
    save::settle();
    EXPECT_EQ(on_drive(tab), "favourites");
    save::remove_soon(tab);
    save::settle();
    EXPECT_EQ(on_drive(tab), "(not there)");
}

// While it is being written it is read as well, and a newer one comes after.
TEST_F(SaverTest, TheOneBeingWrittenIsReadToo)
{
    const save::Saver saver;
    SlowDrive slow(file("slow"));
    EXPECT_EQ(read(slow.path()), "slow");
    save::write_soon(slow.path(), "newer");
    EXPECT_EQ(read(slow.path()), "newer");
    slow.go_on();
    save::settle();
    EXPECT_EQ(on_drive(slow.path()), "newer");
}

// A slider saves at every step: only where it came to rest is written, once.
TEST_F(SaverTest, OnlyTheLastOfSeveralIsWritten)
{
    std::mutex mutex;
    std::vector<std::string> failed;
    const std::string nowhere = file("no folder/look");
    {
        const save::Saver saver(
            [&](const std::string &path, const std::string &error)
            {
                const std::lock_guard<std::mutex> lock(mutex);
                failed.push_back(path);
                EXPECT_NE(error, "");
            });
        SlowDrive slow(file("slow"));
        for (int step = 0; step < 20; ++step)
            save::write_soon(nowhere, std::to_string(step));
        EXPECT_EQ(read(nowhere), "19");
        save::remove_soon(file("never there")); // no failure
        slow.go_on();
        save::settle();
        const std::lock_guard<std::mutex> lock(mutex);
        // Told once each: of the slow one, a pipe, and of this one.
        EXPECT_EQ(failed, (std::vector<std::string>{slow.path(), nowhere}));
    }
    EXPECT_EQ(on_drive(nowhere), "(not there)");
}

// What waited for the drive when the file was written on the spot is older.
TEST_F(SaverTest, OneWrittenOnTheSpotIsNotWrittenOver)
{
    const save::Saver saver;
    const std::string tab = file("tab");
    SlowDrive slow(file("slow"));
    save::write_soon(tab, "older");
    EXPECT_EQ(save::write_atomic(tab, "newer"), "");
    EXPECT_EQ(on_drive(tab), "newer");
    EXPECT_EQ(read(tab), "newer");
    slow.go_on();
    save::settle();
    EXPECT_EQ(on_drive(tab), "newer");
}

// Nor does it overtake an older one that is being written just then.
TEST_F(SaverTest, OneWrittenOnTheSpotWaitsForTheOlderOne)
{
    const save::Saver saver;
    SlowDrive slow(file("slow"));
    std::atomic<bool> written{false};
    std::thread spot(
        [&]()
        {
            EXPECT_EQ(save::write_atomic(slow.path(), "newer"), "");
            written = true;
        });
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    EXPECT_FALSE(written);
    slow.go_on();
    spot.join();
    save::settle();
    EXPECT_EQ(on_drive(slow.path()), "newer");
}

// However close they are: the older one has been taken up, or has not, or is in
// between.
TEST_F(SaverTest, TheOlderOneNeverComesLast)
{
    using Clock = std::chrono::steady_clock;
    const save::Saver saver;
    const std::string tab = file("tab");
    for (int round = 0; round < 400; ++round)
    {
        save::write_soon(tab, "older");
        const Clock::time_point then = Clock::now() + std::chrono::microseconds(round % 80);
        while (Clock::now() < then)
        {
        }
        save::write_atomic(tab, "newer");
        save::settle();
        ASSERT_EQ(on_drive(tab), "newer") << round;
    }
}

// A program is sent once the files it reads are there, and before the next.
TEST_F(SaverTest, AnErrandComesAfterTheFilesBeforeIt)
{
    const save::Saver saver;
    const std::string request = file("request");
    std::mutex mutex;
    std::vector<std::string> seen;
    const auto look = [&](const std::string &who)
    {
        return [&, who]()
        {
            const std::lock_guard<std::mutex> lock(mutex);
            seen.push_back(who + ": " + on_drive(request));
        };
    };
    SlowDrive slow(file("slow"));
    save::write_soon(request, "a game");
    save::errand(look("first"));
    save::errand(look("second"));
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    {
        const std::lock_guard<std::mutex> lock(mutex);
        EXPECT_TRUE(seen.empty());
    }
    slow.go_on();
    save::finish();
    EXPECT_EQ(seen, (std::vector<std::string>{"first: a game", "second: a game"}));
}

// It does not wait for files of later, which may keep coming.
TEST_F(SaverTest, AnErrandWaitsForNoFileOfLater)
{
    const save::Saver saver;
    std::promise<void> answer;
    std::promise<void> done;
    save::errand([came = answer.get_future().share()]() { came.wait(); });
    save::errand([&done]() { done.set_value(); });
    SlowDrive slow(file("slow"));
    answer.set_value();
    EXPECT_EQ(done.get_future().wait_for(std::chrono::seconds(10)), std::future_status::ready);
    slow.go_on();
    save::finish();
}

// One that waits for its answer keeps no file from being written, only the next
// errand; and what it saves itself is written too.
TEST_F(SaverTest, AnErrandHoldsUpNoFile)
{
    const save::Saver saver;
    std::promise<void> answer;
    std::atomic<bool> next{false};
    save::errand(
        [&, came = answer.get_future().share()]()
        {
            came.wait();
            save::write_soon(file("answer"), "taken");
        });
    save::errand([&]() { next = true; });
    save::write_soon(file("tab"), "games");
    save::settle();
    EXPECT_EQ(on_drive(file("tab")), "games");
    EXPECT_FALSE(next);
    answer.set_value();
    save::finish();
    EXPECT_TRUE(next);
    EXPECT_EQ(on_drive(file("answer")), "taken");
}

// Its end is not that of what was handed over, and after it all is done on the
// spot again. A second one beside it does nothing.
TEST_F(SaverTest, ItsEndWaitsForWhatIsLeft)
{
    std::atomic<int> errands{0};
    {
        const save::Saver saver;
        {
            const save::Saver second;
        }
        SlowDrive slow(file("slow"));
        for (int i = 0; i < 40; ++i)
            save::write_soon(file("file " + std::to_string(i)), std::to_string(i));
        // The first is at its work as the end comes, the second has not begun.
        save::errand(
            [&]()
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
                ++errands;
                save::write_soon(file("of an errand"), "saved");
            });
        save::errand([&]() { ++errands; });
        EXPECT_EQ(errands, 0);
        EXPECT_EQ(on_drive(file("file 39")), "(not there)");
    }
    EXPECT_EQ(errands, 2);
    for (int i = 0; i < 40; ++i)
        EXPECT_EQ(on_drive(file("file " + std::to_string(i))), std::to_string(i));
    EXPECT_EQ(on_drive(file("of an errand")), "saved");
    save::write_soon(file("tab"), "games");
    EXPECT_EQ(on_drive(file("tab")), "games");
}

// Whoever saves, on whichever thread: each reads its own last text at any time,
// and of what they share there is one whole text at the end.
TEST_F(SaverTest, ManyThreadsSaveAtOnce)
{
    constexpr int kThreads = 4;
    constexpr int kRounds = 60;
    std::optional<save::Saver> saver;
    saver.emplace();
    std::vector<std::thread> threads;
    for (int thread = 0; thread < kThreads; ++thread)
    {
        threads.emplace_back(
            [this, thread]()
            {
                const std::string own = file("own " + std::to_string(thread));
                for (int round = 0; round < kRounds; ++round)
                {
                    const std::string text(static_cast<std::size_t>(round + 1),
                                           static_cast<char>('a' + thread));
                    if (round % 7 == 3)
                        save::write_atomic(own, text);
                    else
                        save::write_soon(own, text);
                    EXPECT_EQ(read(own), text);
                    save::write_soon(file("shared"), text);
                    if (round % 20 == 10)
                        save::settle();
                    if (round % 25 == 5)
                        save::errand([this, text]() { save::write_soon(file("errand"), text); });
                }
            });
    }
    for (std::thread &thread : threads)
        thread.join();
    saver.reset();
    for (int thread = 0; thread < kThreads; ++thread)
        EXPECT_EQ(on_drive(file("own " + std::to_string(thread))),
                  std::string(kRounds, static_cast<char>('a' + thread)));
    EXPECT_EQ(on_drive(file("shared")).size(), static_cast<std::size_t>(kRounds));
    EXPECT_NE(on_drive(file("errand")), "(not there)");
}

} // namespace
