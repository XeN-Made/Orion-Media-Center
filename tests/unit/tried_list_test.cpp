// ORION Media Center - Tests: the games a search found no picture for, and for how long.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/save_file.hpp"
#include "orion/tried_list.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_set>
#include <vector>

namespace hui
{
namespace
{

constexpr std::int64_t kNow = 1800000000;
constexpr std::int64_t kDay = 24LL * 3600;

class TriedList : public ::testing::Test
{
  protected:
    std::string folder_ = ::testing::TempDir() + "hui-tried-list";
    std::string file_ = folder_ + "/tried.txt";

    void SetUp() override
    {
        std::filesystem::remove_all(folder_);
        std::filesystem::create_directories(folder_);
    }
    void TearDown() override
    {
        std::filesystem::remove_all(folder_);
    }
    std::string text() const
    {
        std::string all;
        save::read_file(file_, &all);
        return all;
    }
};

using Ids = std::unordered_set<std::string>;

TEST_F(TriedList, KeepsAGameOutForAMonth)
{
    EXPECT_TRUE(orion::read_tried(file_, kNow).empty()); // no list yet
    EXPECT_EQ(orion::add_tried(file_, {"rom-1", "PPSA90108"}, kNow), "");
    EXPECT_EQ(text(), "rom-1 1800000000\nPPSA90108 1800000000\n");
    EXPECT_EQ(orion::read_tried(file_, kNow), (Ids{"rom-1", "PPSA90108"}));
    EXPECT_EQ(orion::read_tried(file_, kNow + 30 * kDay - 1), (Ids{"rom-1", "PPSA90108"}));
    EXPECT_TRUE(orion::read_tried(file_, kNow + 30 * kDay).empty());

    // Another half a month later: the first ones keep their own time, and
    // are gone from the file once it is over.
    EXPECT_EQ(orion::add_tried(file_, {"rom-2", "rom-1", "rom-2", ""}, kNow + 15 * kDay), "");
    EXPECT_EQ(text(), "rom-1 1800000000\nPPSA90108 1800000000\nrom-2 1801296000\n");
    EXPECT_EQ(orion::read_tried(file_, kNow + 40 * kDay), (Ids{"rom-2"}));
    EXPECT_EQ(orion::add_tried(file_, {"rom-1"}, kNow + 40 * kDay), "");
    EXPECT_EQ(text(), "rom-2 1801296000\nrom-1 1803456000\n");
}

// What an older ORION wrote has no time: it noted every game a place had no
// answer for, also when that place was only out of reach, and those games
// were never asked for again.
TEST_F(TriedList, DoesNotBelieveALineWithoutItsTime)
{
    ASSERT_EQ(save::write_atomic(file_, "rom-1\nrom-2 1799999999\nrom-3 \nrom-4 1799999999x\n\n"
                                        " 1799999999\nrom-5 99999999999999999999\n"
                                        "rom-6 -5\nrom-7 1800000000 \nrom-8 1799999998\n"
                                        "rom-2 1799999990"),
              "");
    EXPECT_EQ(orion::read_tried(file_, kNow), (Ids{"rom-2", "rom-8"}));
    EXPECT_EQ(orion::add_tried(file_, {"rom-1"}, kNow), "");
    EXPECT_EQ(text(), "rom-2 1799999999\nrom-8 1799999998\nrom-1 1800000000\n");
}

// A console's clock may be set back, by hours; by years it was wrong before.
TEST_F(TriedList, BelievesATimeALittleAhead)
{
    ASSERT_EQ(orion::add_tried(file_, {"rom-1"}, kNow), "");
    EXPECT_EQ(orion::read_tried(file_, kNow - kDay), (Ids{"rom-1"}));
    EXPECT_TRUE(orion::read_tried(file_, kNow - kDay - 1).empty());
}

TEST_F(TriedList, SaysWhyItCouldNotBeWritten)
{
    EXPECT_NE(orion::add_tried(folder_ + "/gone/tried.txt", {"rom-1"}, kNow), "");
}

} // namespace
} // namespace hui
