// ORION Media Center - Tests: box art on its way to another folder, beside the screen.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/save_file.hpp"
#include "orion/art_move.hpp"
#include "slow_file.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <thread>

#include <unistd.h>

namespace
{

namespace fs = std::filesystem;
using hui::orion::ArtMove;
using hui::orion::TreeCopy;
using hui::testing::SlowFile;

constexpr float kFrame = 1.0f / 60.0f;

class ArtMoveTest : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        root_ = fs::temp_directory_path() / ("hui-art-move-" + std::to_string(::getpid()));
        fs::remove_all(root_);
        from_ = (root_ / "console/art").string();
        to_ = (root_ / "usb/art").string();
    }
    void TearDown() override
    {
        fs::remove_all(root_);
    }
    static void write(const std::string &file, const std::string &text)
    {
        fs::create_directories(fs::path(file).parent_path());
        std::ofstream(file) << text;
    }
    static std::string read(const std::string &file)
    {
        std::string text;
        hui::save::read_file(file, &text);
        return text;
    }
    // Asked no more once it is so: what it asks for may be said only once.
    template <typename Check> static bool until(Check so)
    {
        for (int tries = 0; tries < 5000; ++tries)
        {
            if (so())
                return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    }
    // A frame of the screen, which starts a round when one is due. True when it
    // did.
    bool frame(bool downloading = false, float dt = kFrame)
    {
        if (!move_->due(dt, downloading))
            return false;
        move_->start(from_, to_);
        return true;
    }
    // Frame after frame, until it says how it went.
    std::optional<TreeCopy> ends()
    {
        std::optional<TreeCopy> done;
        until(
            [&]()
            {
                frame();
                EXPECT_TRUE(move_->busy()); // until it has said so
                done = move_->take();
                return done.has_value();
            });
        return done;
    }
    // And that it never does.
    void expect_no_end()
    {
        for (int i = 0; i < 50; ++i)
        {
            EXPECT_FALSE(frame());
            EXPECT_FALSE(move_->take());
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    fs::path root_;
    std::string from_;
    std::string to_;
    std::unique_ptr<ArtMove> move_ = std::make_unique<ArtMove>();
};

// All of it comes, folders and all; what is there already is not replaced, and
// what it came from stays.
TEST_F(ArtMoveTest, EveryPictureComesAlong)
{
    write(from_ + "/GBA/Amber Vault.png", "gba");
    write(from_ + "/full/GBA/Amber Vault.png", "its case");
    write(from_ + "/disc-ids.tsv", "a list");
    write(to_ + "/GBA/Amber Vault.png", "the player's");
    EXPECT_FALSE(move_->busy());
    EXPECT_FALSE(frame());
    move_->ask(0.0f);
    EXPECT_TRUE(move_->busy());
    const std::optional<TreeCopy> done = ends();
    ASSERT_TRUE(done);
    EXPECT_TRUE(done->whole);
    EXPECT_EQ(done->copied, 2);
    EXPECT_EQ(done->left, 0);
    EXPECT_EQ(done->error, "");
    EXPECT_EQ(read(to_ + "/GBA/Amber Vault.png"), "the player's");
    EXPECT_EQ(read(to_ + "/full/GBA/Amber Vault.png"), "its case");
    EXPECT_EQ(read(to_ + "/disc-ids.tsv"), "a list");
    EXPECT_EQ(read(from_ + "/GBA/Amber Vault.png"), "gba");
    // It is said once, and nothing more is to do.
    EXPECT_FALSE(move_->busy());
    EXPECT_FALSE(move_->progress());
    expect_no_end();
}

// A choice stands a moment before anything is copied, and each new one stands
// as long: the folders passed by get nothing.
TEST_F(ArtMoveTest, AChoiceRestsFirst)
{
    write(from_ + "/a.png", "a");
    move_->ask(1.5f);
    EXPECT_FALSE(frame(false, 1.0f));
    move_->ask(1.5f);
    EXPECT_FALSE(frame(false, 1.0f));
    EXPECT_TRUE(move_->busy());
    EXPECT_FALSE(move_->progress());
    EXPECT_FALSE(move_->take());
    EXPECT_TRUE(frame(false, 0.6f));
    EXPECT_FALSE(frame(false, 9.0f)); // once
    ASSERT_TRUE(ends());
    // Back to the folder in use before the time is up: nothing at all.
    fs::remove_all(root_ / "usb");
    move_->ask(1.5f);
    move_->give_up();
    EXPECT_FALSE(move_->busy());
    EXPECT_FALSE(frame(false, 9.0f));
    EXPECT_FALSE(fs::exists(to_));
}

// How far it is: of all there are, and of none until they are counted.
TEST_F(ArtMoveTest, SaysHowFarItIs)
{
    write(from_ + "/a.png", "a");
    write(from_ + "/c.png", "c");
    write(to_ + "/a.png", "there already");
    SlowFile slow(from_ + "/b.png");
    if (!slow.made())
        GTEST_SKIP() << "no FIFOs in " << from_;
    move_->ask(0.0f);
    ASSERT_TRUE(frame());
    ASSERT_TRUE(until([&]() { return slow.being_read(); }));
    ASSERT_TRUE(move_->progress());
    EXPECT_EQ(move_->progress()->done, 1);
    EXPECT_EQ(move_->progress()->total, 3);
    EXPECT_TRUE(move_->busy());
    EXPECT_FALSE(move_->take());
    slow.finish("b");
    const std::optional<TreeCopy> done = ends();
    ASSERT_TRUE(done);
    EXPECT_EQ(done->copied, 2);
    EXPECT_EQ(read(to_ + "/b.png"), "b");
}

// A picture downloaded while the others are copied goes to the folder in use,
// where the copy may have been already: another round brings it along. That one
// waits until nothing is downloaded any more, and it is the last.
TEST_F(ArtMoveTest, WhatIsDownloadedMeanwhileComesToo)
{
    write(from_ + "/a.png", "a");
    write(from_ + "/c.png", "c");
    SlowFile slow(from_ + "/b.png");
    if (!slow.made())
        GTEST_SKIP() << "no FIFOs in " << from_;
    move_->ask(0.0f);
    ASSERT_TRUE(frame());
    ASSERT_TRUE(until([&]() { return slow.being_read(); }));
    EXPECT_FALSE(frame(true)); // a picture is on its way
    write(from_ + "/a new one.png", "new");
    slow.finish("b");
    EXPECT_FALSE(move_->last_round());
    ASSERT_TRUE(until(
        [&]()
        {
            EXPECT_FALSE(move_->take());
            return move_->last_round();
        }));
    EXPECT_TRUE(move_->busy());
    ASSERT_TRUE(move_->progress()); // all of it, as far as anybody counted
    EXPECT_EQ(move_->progress()->done, 3);
    EXPECT_EQ(move_->progress()->total, 3);
    EXPECT_FALSE(fs::exists(to_ + "/a new one.png"));
    for (int i = 0; i < 5; ++i)
        EXPECT_FALSE(frame(true)); // one more
    write(from_ + "/z.png", "z");
    EXPECT_TRUE(frame());
    const std::optional<TreeCopy> done = ends();
    ASSERT_TRUE(done);
    EXPECT_TRUE(done->whole);
    EXPECT_EQ(done->copied, 5);
    EXPECT_EQ(read(to_ + "/a new one.png"), "new");
    EXPECT_EQ(read(to_ + "/z.png"), "z");
    EXPECT_FALSE(move_->last_round());
    EXPECT_FALSE(move_->busy());
}

// One that was on its way as the copy began counts as well.
TEST_F(ArtMoveTest, ADownloadThatWasOnItsWayCounts)
{
    write(from_ + "/a.png", "a");
    move_->ask(0.0f);
    EXPECT_TRUE(frame(true));
    ASSERT_TRUE(until(
        [&]()
        {
            EXPECT_FALSE(move_->take());
            return move_->last_round();
        }));
    const std::optional<TreeCopy> done = ends();
    ASSERT_TRUE(done);
    EXPECT_EQ(done->copied, 1);
}

// The player goes back to the folder in use while pictures are copied: the one
// being copied is the last, and nobody is told anything.
TEST_F(ArtMoveTest, WhatIsGivenUpStops)
{
    write(from_ + "/a.png", "a");
    write(from_ + "/c.png", "c");
    SlowFile slow(from_ + "/b.png");
    if (!slow.made())
        GTEST_SKIP() << "no FIFOs in " << from_;
    move_->ask(0.0f);
    ASSERT_TRUE(frame());
    ASSERT_TRUE(until([&]() { return slow.being_read(); }));
    move_->give_up();
    EXPECT_FALSE(move_->busy());
    EXPECT_FALSE(move_->progress());
    slow.finish("b");
    ASSERT_TRUE(until([&]() { return fs::exists(to_ + "/b.png"); }));
    expect_no_end();
    EXPECT_FALSE(fs::exists(to_ + "/c.png"));
}

// Another folder is chosen while pictures are copied: the first copy stops at
// the picture it is at, and only then the other begins. What the first had to
// say is of no interest any more.
TEST_F(ArtMoveTest, AnotherFolderWaitsForThePictureBeingCopied)
{
    write(from_ + "/a.png", "a");
    write(from_ + "/c.png", "c");
    SlowFile slow(from_ + "/b.png");
    if (!slow.made())
        GTEST_SKIP() << "no FIFOs in " << from_;
    move_->ask(0.0f);
    ASSERT_TRUE(frame());
    ASSERT_TRUE(until([&]() { return slow.being_read(); }));
    const std::string first = to_;
    to_ = (root_ / "ext/art").string();
    move_->ask(0.0f);
    for (int i = 0; i < 5; ++i)
        EXPECT_FALSE(frame());
    EXPECT_FALSE(move_->progress()); // of the new one there is none yet
    EXPECT_TRUE(move_->busy());
    slow.finish("b");
    const std::optional<TreeCopy> done = ends();
    ASSERT_TRUE(done);
    EXPECT_TRUE(done->whole);
    EXPECT_EQ(done->copied, 3);
    EXPECT_TRUE(fs::exists(to_ + "/c.png"));
    EXPECT_TRUE(fs::exists(first + "/b.png"));
    EXPECT_FALSE(fs::exists(first + "/c.png"));
}

// Nothing has to come from a folder that is not there: ORION's own on a new
// console, or one on a drive the player took away.
TEST_F(ArtMoveTest, AFolderThatIsNotThereHoldsNothing)
{
    move_->ask(0.0f);
    const std::optional<TreeCopy> done = ends();
    ASSERT_TRUE(done);
    EXPECT_TRUE(done->whole);
    EXPECT_EQ(done->copied, 0);
    EXPECT_EQ(done->error, "");
    EXPECT_FALSE(fs::exists(to_)); // and nothing is made for it
}

// A copy that cannot go on says so, and why. It is no reason for another round,
// whatever was downloaded; chosen again, it is tried again.
TEST_F(ArtMoveTest, SaysWhyItCannotGoOn)
{
    write(from_ + "/GBA/a.png", "a");
    write(root_ / "usb", "a file, where the drive should be");
    move_->ask(0.0f);
    EXPECT_TRUE(frame(true));
    std::optional<TreeCopy> done;
    ASSERT_TRUE(until(
        [&]()
        {
            EXPECT_FALSE(frame(true));
            done = move_->take();
            return done.has_value();
        }));
    EXPECT_FALSE(done->whole);
    EXPECT_NE(done->error, "");
    EXPECT_FALSE(move_->busy());
    EXPECT_FALSE(move_->last_round());
    expect_no_end();
    fs::remove(root_ / "usb");
    move_->ask(0.0f);
    done = ends();
    ASSERT_TRUE(done);
    EXPECT_TRUE(done->whole);
    EXPECT_EQ(done->copied, 1);
}

// ORION closes: the picture being copied is finished, no other is begun.
TEST_F(ArtMoveTest, EndsWithThePictureItIsAt)
{
    write(from_ + "/a.png", "a");
    write(from_ + "/c.png", "c");
    SlowFile slow(from_ + "/b.png");
    if (!slow.made())
        GTEST_SKIP() << "no FIFOs in " << from_;
    move_->ask(0.0f);
    ASSERT_TRUE(frame());
    ASSERT_TRUE(until([&]() { return slow.being_read(); }));
    std::thread later(
        [&]()
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            slow.finish("b");
        });
    move_.reset();
    later.join();
    EXPECT_EQ(read(to_ + "/b.png"), "b");
    EXPECT_FALSE(fs::exists(to_ + "/c.png"));
}

} // namespace
