// ORION Media Center - Tests: the weather over the player's background picture.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/prefs.hpp"
#include "orion/weather.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <utility>

namespace hui
{
namespace
{

using Kind = orion::Weather::Kind;

// The middle of every shape drawn, summed: changes when anything moves.
float centre_sum(const gfx::DrawList &list)
{
    float sum = 0.0f;
    for (const gfx::Instance &instance : list.instances())
        sum +=
            instance.rect[0] + instance.rect[2] * 0.5f + instance.rect[1] + instance.rect[3] * 0.5f;
    return sum;
}

TEST(OrionWeather, KindsFollowThePrefsKeys)
{
    // The Settings row stores a kPictureEffects key; the design casts its
    // place to a Kind, so the two orders must agree.
    EXPECT_EQ(static_cast<Kind>(orion::picture_effect_index("none")), Kind::none);
    EXPECT_EQ(static_cast<Kind>(orion::picture_effect_index("snow")), Kind::snow);
    EXPECT_EQ(static_cast<Kind>(orion::picture_effect_index("rain")), Kind::rain);
    EXPECT_EQ(static_cast<Kind>(orion::picture_effect_index("fireflies")), Kind::fireflies);
    EXPECT_EQ(orion::picture_effect_index("hail"), 0);
}

TEST(OrionWeather, NoneDrawsNothing)
{
    orion::Weather weather;
    weather.update(0.5f, false);
    gfx::DrawList list;
    weather.draw(list);
    EXPECT_TRUE(list.empty());
}

TEST(OrionWeather, EveryKindIsOnScreenAtOnceAndCheap)
{
    for (const Kind kind : {Kind::snow, Kind::rain, Kind::fireflies})
    {
        orion::Weather weather;
        weather.set_kind(kind);
        gfx::DrawList list;
        weather.draw(list);
        // Scattered over the whole screen, not falling in from the top.
        int low = 0;
        for (const gfx::Instance &instance : list.instances())
            low += instance.rect[1] > gfx::kVirtualHeight * 0.5f ? 1 : 0;
        EXPECT_GT(low, 0) << static_cast<int>(kind);
        // One to five quads a particle (a snow crystal is five): a few
        // hundred, one batch.
        const auto count = static_cast<int>(list.instances().size());
        EXPECT_GE(count, orion::Weather::count(kind));
        EXPECT_LE(count, 5 * orion::Weather::count(kind));
        EXPECT_LE(count, 700);
    }
}

// Rain falls to the right, and what leaves there comes back at the left, at
// the height it left at. Dropped in anew at the top, as it was, it left the
// lower left corner without any.
TEST(OrionWeather, TheWindLeavesNoCornerEmpty)
{
    orion::Weather weather;
    weather.set_kind(Kind::rain);
    int left = 0;
    int right = 0;
    for (int i = 0; i < 60 * 60; ++i)
    {
        weather.update(1.0f / 60.0f, false);
        if (i % 7 != 0)
            continue;
        gfx::DrawList list;
        weather.draw(list);
        for (const gfx::Instance &instance : list.instances())
        {
            const float x = instance.rect[0] + instance.rect[2] * 0.5f;
            const float y = instance.rect[1] + instance.rect[3] * 0.5f;
            if (y < gfx::kVirtualHeight - 200.0f || y > gfx::kVirtualHeight)
                continue;
            left += x > 0.0f && x < 90.0f ? 1 : 0;
            right += x > gfx::kVirtualWidth - 90.0f && x < gfx::kVirtualWidth ? 1 : 0;
        }
    }
    EXPECT_GT(right, 100);
    EXPECT_GT(left, right / 2) << right << " at the right";
}

// What leaves by an edge comes back in out of sight. A firefly that left by
// the foot appeared from nothing in the middle of the picture. (Rain and
// fireflies draw as many shapes each time, so each keeps its place in the
// list; a flake of snow does not.)
TEST(OrionWeather, NothingAppearsOrGoesWhereItCanBeSeen)
{
    // On the screen, and by more than `edge` from where it ends.
    const auto seen = [](const gfx::Instance &shape, float edge)
    {
        const float soft = shape.params[2];
        return shape.rect[0] + shape.rect[2] + soft > edge &&
               shape.rect[0] - soft < gfx::kVirtualWidth - edge &&
               shape.rect[1] + shape.rect[3] + soft > edge &&
               shape.rect[1] - soft < gfx::kVirtualHeight - edge;
    };
    for (const Kind kind : {Kind::rain, Kind::fireflies})
    {
        // The last step to where it goes from is not seen, only the one
        // before: a drop of rain falls up to 2000 points a second.
        const float step = kind == Kind::rain ? 2000.0f / 60.0f : 3.0f;
        orion::Weather weather;
        weather.set_kind(kind);
        gfx::DrawList before;
        weather.draw(before);
        int came_back = 0;
        int in_sight = 0;
        for (int i = 0; i < (kind == Kind::rain ? 1200 : 6000); ++i)
        {
            weather.update(kind == Kind::rain ? 1.0f / 60.0f : 0.1f, false);
            gfx::DrawList now;
            weather.draw(now);
            ASSERT_EQ(now.instances().size(), before.instances().size());
            for (std::size_t at = 0; at < now.instances().size(); ++at)
            {
                const gfx::Instance &was = before.instances()[at];
                const gfx::Instance &is = now.instances()[at];
                if (std::fabs(was.rect[0] - is.rect[0]) < 200.0f &&
                    std::fabs(was.rect[1] - is.rect[1]) < 200.0f)
                    continue;
                ++came_back;
                in_sight += seen(was, step) || seen(is, 0.0f) ? 1 : 0;
            }
            std::swap(before, now);
        }
        EXPECT_GT(came_back, 0) << static_cast<int>(kind);
        EXPECT_EQ(in_sight, 0) << static_cast<int>(kind) << ", of " << came_back;
    }
}

TEST(OrionWeather, ParticlesStayAroundTheScreen)
{
    for (const Kind kind : {Kind::snow, Kind::rain, Kind::fireflies})
    {
        orion::Weather weather;
        weather.set_kind(kind);
        for (int i = 0; i < 60 * 60; ++i)
            weather.update(1.0f / 60.0f, false);
        gfx::DrawList list;
        weather.draw(list);
        for (const gfx::Instance &instance : list.instances())
        {
            EXPECT_GT(instance.rect[0] + instance.rect[2], -200.0f);
            EXPECT_LT(instance.rect[0], gfx::kVirtualWidth + 200.0f);
            EXPECT_GT(instance.rect[1] + instance.rect[3], -200.0f);
            EXPECT_LT(instance.rect[1], gfx::kVirtualHeight + 200.0f);
        }
    }
}

TEST(OrionWeather, ReducedMotionIsNearlyStill)
{
    // How far everything moves in a tenth of a second.
    const auto travel = [](bool reduced)
    {
        orion::Weather weather;
        weather.set_kind(Kind::snow);
        weather.update(0.0f, reduced);
        gfx::DrawList before;
        weather.draw(before);
        weather.update(0.1f, reduced);
        gfx::DrawList after;
        weather.draw(after);
        return std::fabs(centre_sum(after) - centre_sum(before));
    };
    const float moved = travel(false);
    const float crept = travel(true);
    EXPECT_GT(moved, 0.0f);
    EXPECT_GT(crept, 0.0f);
    EXPECT_LT(crept, moved * 0.3f);
}

TEST(OrionWeather, ChangingKindStartsAfreshAndTheSameKindKeepsGoing)
{
    orion::Weather weather;
    weather.set_kind(Kind::rain);
    weather.update(0.2f, false);
    gfx::DrawList first;
    weather.draw(first);
    weather.set_kind(Kind::rain); // asked every frame: nothing changes
    gfx::DrawList again;
    weather.draw(again);
    EXPECT_FLOAT_EQ(centre_sum(first), centre_sum(again));
    weather.set_kind(Kind::fireflies);
    EXPECT_EQ(weather.kind(), Kind::fireflies);
    weather.set_kind(Kind::none);
    gfx::DrawList none;
    weather.draw(none);
    EXPECT_TRUE(none.empty());
}

} // namespace
} // namespace hui
