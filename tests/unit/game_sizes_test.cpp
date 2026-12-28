// ORION Media Center - Tests: how large games are, asked once each and beside the screen.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/game_sizes.hpp"

#include "core/save_file.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <string>

#include <unistd.h>

namespace
{

namespace fs = std::filesystem;
using hui::orion::GameSizes;

class GameSizesTest : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        root_ = ::testing::TempDir() + "orion-game-sizes-" + std::to_string(::getpid());
        fs::remove_all(root_);
        ASSERT_TRUE(hui::save::ensure_directory(root_));
    }
    void TearDown() override
    {
        fs::remove_all(root_);
    }
    std::string put(const std::string &name, const std::string &text) const
    {
        const std::string path = root_ + "/" + name;
        EXPECT_TRUE(hui::save::write_atomic(path, text).empty()) << path;
        return path;
    }
    std::string put(const std::string &name, std::size_t size) const
    {
        return put(name, std::string(size, 'x'));
    }
    // A disc of one track; returns its sheet.
    std::string disc(const std::string &name, std::size_t size) const
    {
        put(name + ".bin", size);
        return put(name + ".cue", "FILE \"" + name + ".bin\" BINARY\n");
    }
    static std::uint64_t sheet(const std::string &path)
    {
        return fs::file_size(path);
    }

    std::string root_;
};

// One file is asked of its drive once: a list by size asks for every game
// each time it is made.
TEST_F(GameSizesTest, OneFileIsAskedAtOnceAndOnce)
{
    GameSizes sizes;
    const std::string reef = put("Reef.iso", 5000);
    EXPECT_EQ(sizes.of(reef), 5000u);
    put("Reef.iso", 70);
    EXPECT_EQ(sizes.of(reef), 5000u);
    EXPECT_FALSE(sizes.take_new()); // nothing was looked into
    sizes.forget(reef);
    EXPECT_EQ(sizes.of(reef), 70u);
    // One that is not here yet has a size once it is.
    const std::string vale = root_ + "/Vale.iso";
    EXPECT_EQ(sizes.of(vale), 0u);
    put("Vale.iso", 900);
    EXPECT_EQ(sizes.of(vale), 0u);
    sizes.forget_all();
    EXPECT_EQ(sizes.of(vale), 900u);
    EXPECT_FALSE(sizes.take_new());
}

// A disc in several files is looked into beside the screen, and what came of
// it is told once, with the last of them.
TEST_F(GameSizesTest, ADiscInSeveralFilesHasItsSizeAMomentLater)
{
    GameSizes sizes;
    const std::string reef = disc("Reef", 5000);
    const std::string vale = disc("Vale", 300);
    const std::string both = put("Both.m3u", "Reef.cue\nVale.cue\n");
    EXPECT_EQ(sizes.of(reef), 0u);
    sizes.of(vale);
    sizes.of(both);
    sizes.wait();
    EXPECT_TRUE(sizes.take_new());
    EXPECT_FALSE(sizes.take_new());
    EXPECT_EQ(sizes.of(reef), sheet(reef) + 5000);
    EXPECT_EQ(sizes.of(vale), sheet(vale) + 300);
    EXPECT_EQ(sizes.of(both), sheet(both) + sheet(reef) + 5000 + sheet(vale) + 300);
    EXPECT_FALSE(sizes.take_new());
    // Again after it changed, by the thread's next run.
    put("Vale.bin", 40);
    sizes.forget(vale);
    EXPECT_EQ(sizes.of(vale), 0u);
    sizes.wait();
    EXPECT_TRUE(sizes.take_new());
    EXPECT_EQ(sizes.of(vale), sheet(vale) + 40);
}

// It changed while it waited for its turn.
TEST_F(GameSizesTest, AForgottenOneIsAskedAboutAgain)
{
    std::string tracks; // none of which are there: a question each
    for (int i = 0; i < 1000; ++i)
        tracks += "FILE \"" + std::to_string(i) + ".bin\" BINARY\n";
    GameSizes sizes;
    for (int i = 0; i < 20; ++i)
        sizes.of(put("Long " + std::to_string(i) + ".cue", tracks));
    const std::string reef = disc("Reef", 5000);
    sizes.of(reef);
    sizes.forget(reef);
    sizes.wait();
    EXPECT_EQ(sizes.of(reef), 0u);
    sizes.wait();
    EXPECT_EQ(sizes.of(reef), sheet(reef) + 5000);
}

// Let go of with much still to look into, it ends with the one it is at.
TEST_F(GameSizesTest, LetGoOfItEnds)
{
    const std::string reef = disc("Reef", 5000);
    GameSizes sizes;
    for (int i = 0; i < 2000; ++i)
        sizes.of(root_ + "/" + std::to_string(i) + ".cue");
    sizes.forget_all();
    sizes.of(reef);
}

} // namespace
