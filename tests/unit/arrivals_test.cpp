// ORION Media Center - Tests: titles installed a moment ago, until the console has them.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/arrivals.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace
{

using hui::orion::Arrivals;

// When the system is asked again, frame after frame until `until`: the times,
// to the second.
std::vector<int> looks(Arrivals &arrivals, float from, float until)
{
    std::vector<int> times;
    for (int frame = 0; from + static_cast<float>(frame) * 0.25f < until; ++frame)
    {
        const float now = from + static_cast<float>(frame) * 0.25f;
        if (arrivals.look_due(now))
            times.push_back(static_cast<int>(now));
    }
    return times;
}

TEST(Arrivals, TheSystemIsAskedSoonThenLessAndLess)
{
    Arrivals arrivals;
    EXPECT_TRUE(arrivals.empty());
    EXPECT_TRUE(looks(arrivals, 0.0f, 100.0f).empty()) << "nothing was installed";
    arrivals.await("PPSA90150", 100.0f);
    EXPECT_FALSE(arrivals.empty());
    EXPECT_EQ(looks(arrivals, 100.0f, 2000.0f),
              (std::vector<int>{105, 110, 120, 140, 180, 260, 420, 740}));
    EXPECT_TRUE(arrivals.empty()) << "it has had time enough";
}

// An image whose file name says no title ID: that it came cannot be told, only
// that by then it should have.
TEST(Arrivals, WhatHasNoNameIsNotAwaitedForLong)
{
    Arrivals arrivals;
    arrivals.await("", 0.0f);
    EXPECT_TRUE(arrivals.listed("PPSA90150\t0\t0\t0\tMoon Garden\n").empty());
    EXPECT_EQ(looks(arrivals, 0.0f, 2000.0f), (std::vector<int>{5, 10, 20, 40, 80}));
    EXPECT_TRUE(arrivals.empty());
    EXPECT_FALSE(arrivals.on_its_way("", 1.0f));
}

TEST(Arrivals, WhatTheSystemHasIsAwaitedNoMore)
{
    Arrivals arrivals;
    arrivals.await("PPSA90150", 0.0f);
    arrivals.await("CUSA90151", 0.0f);
    EXPECT_TRUE(arrivals.listed("").empty());
    // Only by its own ID, and only once.
    EXPECT_TRUE(arrivals.listed("PPSA90177\t0\t0\t0\tPPSA90150\nPPSA9015\t0\t0\t0\tx\n").empty());
    const std::string titles = "PPSA90101\t0\t0\t0\tStarfall\nPPSA90150\t0\t0\t0\tMoon Garden\n";
    EXPECT_EQ(arrivals.listed(titles), std::vector<std::string>{"PPSA90150"});
    EXPECT_TRUE(arrivals.listed(titles).empty());
    // The other is still asked for; its line may be the last, with no end.
    EXPECT_FALSE(looks(arrivals, 0.0f, 6.0f).empty());
    EXPECT_EQ(arrivals.listed("CUSA90151"), std::vector<std::string>{"CUSA90151"});
    EXPECT_TRUE(arrivals.empty());
    EXPECT_TRUE(looks(arrivals, 6.0f, 900.0f).empty());
}

// It does not start before the system has it. Where nothing can be asked (no
// FTP server, no ELF loader), it is tried after a while all the same.
// The system has nothing of a title it has not registered, however long that
// takes: what it says of its pictures until then is no answer.
TEST(Arrivals, ATitleIsAwaitedUntilTheSystemHasIt)
{
    Arrivals arrivals;
    arrivals.await("PPSA90150", 0.0f);
    arrivals.await("", 0.0f);
    EXPECT_TRUE(arrivals.awaited("PPSA90150"));
    EXPECT_FALSE(arrivals.awaited("PPSA90151"));
    EXPECT_FALSE(arrivals.awaited(""));
    EXPECT_FALSE(arrivals.on_its_way("PPSA90150", 60.0f)); // a start waits no longer
    EXPECT_TRUE(arrivals.awaited("PPSA90150"));
    EXPECT_EQ(arrivals.listed("PPSA90150\t0\t0\t0\tMoon Garden\n").size(), 1u);
    EXPECT_FALSE(arrivals.awaited("PPSA90150"));
}

TEST(Arrivals, AStartWaitsForTheSystemButNotForEver)
{
    Arrivals arrivals;
    EXPECT_FALSE(arrivals.on_its_way("PPSA90150", 0.0f));
    arrivals.await("PPSA90150", 10.0f);
    EXPECT_TRUE(arrivals.on_its_way("PPSA90150", 10.0f));
    EXPECT_TRUE(arrivals.on_its_way("PPSA90150", 39.0f));
    EXPECT_FALSE(arrivals.on_its_way("PPSA90151", 11.0f)) << "another title";
    EXPECT_FALSE(arrivals.on_its_way("PPSA90150", 40.5f));
    // Installed again: from then on, once more.
    arrivals.await("PPSA90150", 50.0f);
    EXPECT_TRUE(arrivals.on_its_way("PPSA90150", 60.0f));
    EXPECT_EQ(looks(arrivals, 50.0f, 62.0f), (std::vector<int>{55, 60}));
    EXPECT_EQ(arrivals.listed("PPSA90150\n").size(), 1u) << "awaited once, not twice";
    EXPECT_FALSE(arrivals.on_its_way("PPSA90150", 60.0f));
}

} // namespace
