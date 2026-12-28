// ORION Media Center - Tests: where the parts of a turned game case land on screen.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/case_box.hpp"

#include <gtest/gtest.h>

namespace hui
{
namespace
{

using gfx::Point;
using gfx::Rect;
using orion::CaseBox;

const Rect kFront{800.0f, 300.0f, 300.0f, 400.0f};

// Whether the one surface in a list has its corners clockwise on screen, as
// a quad's have to be: its picture is not mirrored then.
bool faces_the_eye(const gfx::DrawList &list)
{
    const gfx::Instance &quad = list.instances().back();
    const Point corners[4] = {{quad.rect[0], quad.rect[1]},
                              {quad.rect[2], quad.rect[3]},
                              {quad.border_color[0], quad.border_color[1]},
                              {quad.border_color[2], quad.border_color[3]}};
    return orion::facing(corners);
}

CaseBox box_of(float yaw, float depth = 30.0f)
{
    CaseBox box;
    box.cx = kFront.cx();
    box.depth = depth;
    box.turn(yaw);
    return box;
}

TEST(CaseBoxTest, AnUnturnedFrontLiesOnTheScreen)
{
    const CaseBox box = box_of(0.0f);
    const Point corner = box.at(kFront.x, kFront.y);
    EXPECT_NEAR(corner.x, kFront.x, 0.01f);
    EXPECT_NEAR(corner.y, kFront.y, 0.01f);
    EXPECT_NEAR(box.scale_at(kFront.cx(), kFront.cy()), 1.0f, 0.001f);
    // What lies behind it is smaller.
    EXPECT_LT(box.scale_at(kFront.cx(), kFront.cy(), box.depth), 1.0f);
    EXPECT_FLOAT_EQ(box.legible(), 1.0f);
    EXPECT_NEAR(box.foot_for(900.0f, kFront.w), 900.0f, 0.01f);
}

// Turned to the right its left side comes nearer, and the other way round;
// the side that shows is the nearer one's.
TEST(CaseBoxTest, TheNearerSideIsTheTallerOne)
{
    for (const float yaw : {-0.6f, -0.2f, 0.2f, 0.6f})
    {
        const CaseBox box = box_of(yaw);
        const auto tall = [&](float x)
        { return box.at(x, kFront.y + kFront.h).y - box.at(x, kFront.y).y; };
        const float left = tall(kFront.x);
        const float right = tall(kFront.x + kFront.w);
        EXPECT_EQ(left > right, yaw > 0.0f) << yaw;
        const auto shows = [&](bool on_left)
        {
            gfx::DrawList list;
            const float x = on_left ? kFront.x : kFront.x + kFront.w;
            box.side(list, x, on_left, 0.0f, box.depth, kFront.y, kFront.y + kFront.h, 0u,
                     gfx::kFullUv, gfx::Color::rgb(0xffffff), gfx::Color::rgb(0xffffff));
            return faces_the_eye(list);
        };
        EXPECT_EQ(shows(true), yaw > 0.0f) << yaw;
        EXPECT_EQ(shows(false), yaw < 0.0f) << yaw;
    }
}

// However it is turned, it can be made to stand on a line.
TEST(CaseBoxTest, StandsOnTheLineItIsAskedTo)
{
    for (const float yaw : {-1.2f, -0.4f, 0.3f, 0.9f})
    {
        const CaseBox box = box_of(yaw);
        const float foot = box.foot_for(900.0f, kFront.w);
        float lowest = 0.0f;
        for (const float x : {kFront.x, kFront.x + kFront.w})
        {
            for (const float z : {0.0f, box.depth})
                lowest = std::max(lowest, box.at(x, foot, z).y);
        }
        EXPECT_NEAR(lowest, 900.0f, 1.5f) << yaw;
    }
}

// A lid turned past the upright shows its inside, and its marks fade before
// it stands on edge.
TEST(CaseBoxTest, ALidShowsItsInsideOnceItIsPastTheUpright)
{
    const auto seen = [](const CaseBox &box, bool behind)
    {
        gfx::DrawList list;
        const gfx::Color white = gfx::Color::rgb(0xffffff);
        if (behind)
            box.behind(list, kFront, white, white);
        else
            box.front(list, kFront, white, white);
        return faces_the_eye(list);
    };
    const CaseBox shut = box_of(-0.5f, 0.0f);
    EXPECT_TRUE(seen(shut, false));
    EXPECT_FALSE(seen(shut, true));
    const CaseBox open = box_of(-2.2f, 0.0f);
    EXPECT_FALSE(seen(open, false));
    EXPECT_TRUE(seen(open, true));
    EXPECT_FLOAT_EQ(shut.legible(), 1.0f);
    EXPECT_FLOAT_EQ(box_of(-1.5f, 0.0f).legible(), 0.0f);
    EXPECT_GT(open.legible(), 0.9f); // a back is read as a front is
}

// Text drawn after push_at lands where that point of the front is seen.
TEST(CaseBoxTest, MarksLandWhereTheFrontShowsThem)
{
    const CaseBox box = box_of(0.5f);
    const Point at{kFront.x + 40.0f, kFront.y + 60.0f};
    gfx::DrawList list;
    box.push_at(list, at.x, at.y);
    list.rounded_rect({at.x, at.y, 10.0f, 10.0f}, 0.0f, gfx::Color::rgb(0xffffff));
    list.pop_transform();
    ASSERT_EQ(list.instances().size(), 1u);
    const Point seen = box.at(at.x, at.y);
    EXPECT_NEAR(list.instances()[0].rect[0], seen.x, 0.01f);
    EXPECT_NEAR(list.instances()[0].rect[1], seen.y, 0.01f);
    EXPECT_NEAR(list.instances()[0].rect[3], 10.0f * box.scale_at(at.x, at.y), 0.01f);
}

// They are not narrowed as a turned front is, so there is less room for them.
TEST(CaseBoxTest, ATurnedFrontHasLessRoomForMarks)
{
    const float right = kFront.x + kFront.w;
    const float y = kFront.cy();
    EXPECT_NEAR(box_of(0.0f).room(kFront.x, right, y), kFront.w, 0.1f);
    float last = kFront.w;
    for (const float yaw : {0.3f, 0.6f, 0.9f, 1.2f})
    {
        const CaseBox box = box_of(yaw);
        const float room = box.room(kFront.x, right, y);
        EXPECT_LT(room, last) << yaw;
        last = room;
        // A mark that long ends at the front's other edge, and one asked to
        // be half its size half way there.
        for (const float fit : {1.0f, 0.5f})
        {
            gfx::DrawList list;
            box.push_at(list, kFront.x, y, 0.0f, fit);
            list.rounded_rect({kFront.x, y, room, 10.0f}, 0.0f, gfx::Color::rgb(0xffffff));
            list.pop_transform();
            const float *mark = list.instances()[0].rect;
            EXPECT_NEAR(mark[0], box.at(kFront.x, y).x, 0.1f) << yaw;
            EXPECT_NEAR(mark[2], (box.at(right, y).x - box.at(kFront.x, y).x) * fit, 0.1f) << yaw;
        }
    }
    // On the back, which is read from the front's right to its left.
    const CaseBox round = box_of(3.14159265f);
    EXPECT_NEAR(round.room(right, kFront.x, y, round.depth), kFront.w, 0.5f);
}

// They are level, and a band across a turned front slants: what they have of
// it is the strip that is inside it from their one end to their other.
TEST(CaseBoxTest, ALevelMarkKeepsInsideASlantingBand)
{
    const gfx::Rect band{kFront.x + 10.0f, kFront.y + 12.0f, kFront.w - 20.0f, 56.0f};
    const CaseBox::Strip facing = box_of(0.0f).level(band, 20.0f, 200.0f);
    EXPECT_NEAR(facing.top, band.y, 0.1f);
    EXPECT_NEAR(facing.bottom, band.y + band.h, 0.1f);
    for (const float yaw : {-0.9f, -0.5f, -0.2f, 0.2f, 0.5f, 0.9f, 2.8f, 3.4f})
    {
        SCOPED_TRACE(yaw);
        const CaseBox box = box_of(yaw);
        // The back is read from the front's right to its left.
        const bool back = std::cos(yaw) < 0.0f;
        const float z = back ? box.depth : 0.0f;
        const gfx::Rect on = back ? gfx::Rect{band.x + band.w, band.y, -band.w, band.h} : band;
        const float room = box.room(on.x, on.x + on.w, on.cy(), z);
        const float from = room * 0.1f;
        const float to = room * 0.8f;
        const CaseBox::Strip strip = box.level(on, from, to, z);
        ASSERT_GT(strip.bottom, strip.top);
        EXPECT_LT(strip.bottom - strip.top, band.h);
        gfx::DrawList list;
        box.push_at(list, on.x, on.cy(), z);
        list.rounded_rect({on.x + from, strip.top, to - from, strip.bottom - strip.top}, 0.0f,
                          gfx::Color::rgb(0xffffff));
        list.pop_transform();
        const float *mark = list.instances()[0].rect;
        // Along the band: nowhere is the mark outside it, and somewhere it
        // touches either edge.
        float above = 1000.0f;
        float below = 1000.0f;
        for (int step = 0; step <= 400; ++step)
        {
            const float x = on.x + on.w * static_cast<float>(step) / 400.0f;
            const gfx::Point top = box.at(x, band.y, z);
            const gfx::Point bottom = box.at(x, band.y + band.h, z);
            if (top.x < mark[0] || top.x > mark[0] + mark[2])
                continue;
            above = std::min(above, mark[1] - top.y);
            below = std::min(below, bottom.y - mark[1] - mark[3]);
        }
        EXPECT_NEAR(above, 0.0f, 0.4f);
        EXPECT_NEAR(below, 0.0f, 0.4f);
    }
}

} // namespace
} // namespace hui
