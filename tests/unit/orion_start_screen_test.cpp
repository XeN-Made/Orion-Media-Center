// ORION Media Center - Tests: the start screen and the Christmas season.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "concept_fixture.hpp"
#include "orion/start_screen.hpp"

#include <gtest/gtest.h>

namespace hui
{
namespace
{

// Midnight UTC on a day of 2026, and a moment before it.
constexpr std::int64_t kNov30 = 1795996800;
constexpr std::int64_t kDec1 = kNov30 + 86400;
constexpr std::int64_t kJan6 = 1799193600;
constexpr std::int64_t kJan7 = kJan6 + 86400;

TEST(OrionChristmas, SeasonRunsFromDecemberFirstToTwelfthNight)
{
    EXPECT_FALSE(orion::christmas_season(kNov30));
    EXPECT_FALSE(orion::christmas_season(kDec1 - 1));
    EXPECT_TRUE(orion::christmas_season(kDec1));
    EXPECT_TRUE(orion::christmas_season(kDec1 + 24 * 86400));
    EXPECT_TRUE(orion::christmas_season(kJan6));
    EXPECT_TRUE(orion::christmas_season(kJan7 - 1));
    EXPECT_FALSE(orion::christmas_season(kJan7));
    EXPECT_FALSE(orion::christmas_season(1784000000)); // July
    // A console whose clock was never set: no season.
    EXPECT_FALSE(orion::christmas_season(0));
    EXPECT_FALSE(orion::christmas_season(-5));
}

class OrionStartScreen : public testing::ConceptFixture
{
  protected:
    std::size_t shapes(const orion::StartScreen &start)
    {
        gfx::DrawList list;
        start.draw(list, fonts_);
        return list.instances().size();
    }
};

TEST_F(OrionStartScreen, DrawsItselfThenSettles)
{
    orion::StartScreen start(false, false);
    EXPECT_FALSE(start.settled());
    const std::size_t early = shapes(start);
    for (int i = 0; i < 30; ++i)
        start.update(1.0f / 60.0f);
    EXPECT_FALSE(start.settled());
    for (int i = 0; i < 60; ++i)
        start.update(1.0f / 60.0f);
    EXPECT_TRUE(start.settled());
    // The moon and the name have come up since the first frame.
    EXPECT_GT(shapes(start), early);
}

TEST_F(OrionStartScreen, ALongStallDoesNotSkipTheSweep)
{
    // A late frame moves the animation on by as long as it took; a stall of
    // a second by a quarter at most, so the sweep is still seen.
    orion::StartScreen start(false, false);
    start.update(0.05f);
    EXPECT_FLOAT_EQ(start.age(), 0.05f);
    start.update(1.0f);
    EXPECT_LE(start.age(), 0.3f + 1e-6f);
    EXPECT_FALSE(start.settled());
}

TEST_F(OrionStartScreen, ReducedMotionStartsWhole)
{
    orion::StartScreen start(true, true);
    EXPECT_TRUE(start.settled());
}

TEST_F(OrionStartScreen, ChristmasAddsTheWreathAndSnow)
{
    orion::StartScreen plain(false, false);
    orion::StartScreen christmas(true, false);
    EXPECT_FALSE(plain.christmas());
    EXPECT_TRUE(christmas.christmas());
    for (int i = 0; i < 120; ++i)
    {
        plain.update(1.0f / 60.0f);
        christmas.update(1.0f / 60.0f);
    }
    EXPECT_GT(shapes(christmas), shapes(plain) + 40);
}

} // namespace
} // namespace hui
