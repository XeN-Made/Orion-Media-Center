// ORION Media Center - Tests: what the kit's surfaces are put together from.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "component_fixture.hpp"
#include "ui/theme.hpp"
#include "ui/widgets.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace
{

using hui::gfx::Color;
using hui::gfx::Instance;
using hui::gfx::Point;
using hui::gfx::Rect;
using hui::gfx::Shape;
using hui::ui::Corner;
using hui::ui::Painter;
using hui::ui::SurfaceStyle;
using hui::ui::Theme;

// How far a point lies inside a rectangle with these corners; outside it is
// less than nothing.
float depth_in(const Rect &r, float corner, bool cut, Point at)
{
    const float x = std::min(at.x - r.x, r.x + r.w - at.x);
    const float y = std::min(at.y - r.y, r.y + r.h - at.y);
    const float radius = std::min(corner, std::min(r.w, r.h) * 0.5f);
    const float edge = std::min(x, y);
    if (cut)
        return std::min(edge, (x + y - radius) / std::sqrt(2.0f));
    if (x >= radius || y >= radius)
        return edge;
    return radius - std::hypot(radius - x, radius - y);
}

float depth_in(const Instance &one, Point at)
{
    const bool cut = static_cast<Shape>(static_cast<int>(one.params[3])) == Shape::chamfer;
    return depth_in({one.rect[0], one.rect[1], one.rect[2], one.rect[3]}, one.params[0], cut, at);
}

bool is(const float (&seen)[4], Color wanted)
{
    return std::fabs(seen[0] - wanted.r) < 0.004f && std::fabs(seen[1] - wanted.g) < 0.004f &&
           std::fabs(seen[2] - wanted.b) < 0.004f && std::fabs(seen[3] - wanted.a) < 0.004f;
}

// Points along the edge of a rounded rectangle.
std::vector<Point> along(const Rect &r, float corner)
{
    const float radius = std::min(corner, std::min(r.w, r.h) * 0.5f);
    std::vector<Point> points = {
        {r.cx(), r.y}, {r.cx(), r.y + r.h}, {r.x, r.cy()}, {r.x + r.w, r.cy()}};
    for (int step = 0; step <= 8; ++step)
    {
        const float angle = static_cast<float>(step) / 8.0f * 1.5707963f;
        const float x = radius * (1.0f - std::sin(angle));
        const float y = radius * (1.0f - std::cos(angle));
        points.push_back({r.x + x, r.y + y});
        points.push_back({r.x + r.w - x, r.y + y});
        points.push_back({r.x + x, r.y + r.h - y});
        points.push_back({r.x + r.w - x, r.y + r.h - y});
    }
    return points;
}

class Widgets : public hui::testing::ComponentFixture
{
  protected:
    static Theme drawn_as(SurfaceStyle style)
    {
        for (const Theme &one : hui::ui::themes())
        {
            if (one.style == style)
                return one;
        }
        ADD_FAILURE() << "no theme has this style";
        return hui::ui::themes()[0];
    }
};

} // namespace

// Half as high as the surface it can be half as round, and stuck out of a
// pill's corners as two pale shoulders.
TEST_F(Widgets, TheLightOnAGlossySurfaceStaysInsideIt)
{
    const Theme gloss = drawn_as(SurfaceStyle::gloss);
    const struct
    {
        const char *what;
        Rect at;
        float radius;
    } places[] = {{"a panel", {100.0f, 100.0f, 600.0f, 400.0f}, 16.0f},
                  {"a button", {100.0f, 100.0f, 240.0f, 64.0f}, 12.0f},
                  {"a pill", {100.0f, 100.0f, 400.0f, 76.0f}, 38.0f},
                  {"a pill by a radius larger than it", {100.0f, 100.0f, 400.0f, 76.0f}, 999.0f},
                  {"a disc", {100.0f, 100.0f, 60.0f, 60.0f}, 30.0f},
                  {"a small disc", {100.0f, 100.0f, 22.0f, 22.0f}, 11.0f},
                  {"an upright pill", {100.0f, 100.0f, 40.0f, 200.0f}, 20.0f}};
    for (const auto &place : places)
    {
        SCOPED_TRACE(place.what);
        canvas();
        Painter paint(list_, fonts_, gloss);
        paint.surface(place.at, place.radius, gloss.surface, gloss.outline, 1.0f);
        const Instance *light = nullptr;
        for (const Instance &one : list_.instances())
        {
            if (is(one.color_top, gloss.light))
                light = &one;
        }
        ASSERT_NE(light, nullptr);
        const Rect lit{light->rect[0], light->rect[1], light->rect[2], light->rect[3]};
        EXPECT_GT(lit.w, place.at.w * 0.6f);
        EXPECT_GT(lit.h, place.at.h * 0.4f);
        for (const Point &at : along(lit, light->params[0]))
            EXPECT_GT(depth_in(place.at, place.radius, false, at), 0.9f) << at.x << ", " << at.y;
    }
}

// Two shapes that end on the same edge show the lower one's colour in the
// pixels the upper one covers in part. A white face was a hairline round its
// black border, on a dark page.
TEST_F(Widgets, NoFaceShowsRoundTheBorderOverIt)
{
    const Color face{0.9f, 0.2f, 0.4f, 1.0f};
    const Color edge{0.1f, 0.3f, 0.1f, 1.0f};
    const Rect at{100.5f, 100.5f, 300.0f, 80.0f};
    int looked_at = 0;
    for (Theme one : hui::ui::themes())
    {
        const bool drawn_by_hand = one.style == SurfaceStyle::sketch;
        const bool other = one.style == SurfaceStyle::bevel || one.style == SurfaceStyle::glass ||
                           one.style == SurfaceStyle::neumorphic ||
                           one.style == SurfaceStyle::gloss;
        if (drawn_by_hand || other)
            continue;
        SCOPED_TRACE(one.id);
        one.border = std::max(one.border, 1.0f);
        one.outline = edge;
        for (const float radius : {0.0f, 12.0f, 40.0f})
        {
            for (const bool sunk : {false, true})
            {
                SCOPED_TRACE(::testing::Message()
                             << (sunk ? "a well" : "a surface") << ", corners " << radius);
                canvas();
                Painter paint(list_, fonts_, one);
                if (sunk)
                    paint.well(at, radius, face);
                else
                    paint.surface(at, radius, face, edge, 1.0f);
                std::vector<Instance> faces;
                for (const Instance &shape : list_.instances())
                {
                    if (is(shape.color_top, face))
                        faces.push_back(shape);
                }
                ASSERT_FALSE(faces.empty());
                const auto covered = [&faces](Point point)
                {
                    float deepest = -1000.0f;
                    for (const Instance &shape : faces)
                        deepest = std::max(deepest, depth_in(shape, point));
                    return deepest;
                };
                const bool pixel = one.corner == Corner::pixel;
                const bool cut = one.corner == Corner::chamfer;
                const float n = one.border;
                // Nothing of it on the outer edge...
                std::vector<Point> outer = {{at.cx(), at.y}, {at.x, at.cy()}};
                if (pixel)
                    outer.insert(outer.end(),
                                 {{at.x + n, at.y + 0.5f * n}, {at.x + 0.5f * n, at.y + n}});
                else if (!cut)
                    outer = along(at, radius);
                for (const Point &point : outer)
                    EXPECT_LT(covered(point), -0.3f) << point.x << ", " << point.y;
                // ... and no gap between it and the border: it goes on under
                // that wherever it can be seen beside it.
                int beside = 0;
                for (int y = 0; y < 160; ++y)
                {
                    for (int x = 0; x < 120; ++x)
                    {
                        const Point point{at.x + static_cast<float>(x) * 0.5f + 0.25f,
                                          at.y + static_cast<float>(y) * 0.5f + 0.25f};
                        const float in_x = point.x - at.x;
                        const float in_y = std::min(point.y - at.y, at.y + at.h - point.y);
                        const bool open =
                            pixel ? in_x > n && in_y > n : depth_in(at, radius, cut, point) > n;
                        if (!open)
                            continue;
                        ++beside;
                        EXPECT_GT(covered(point), pixel ? -0.01f : 0.2f)
                            << point.x << ", " << point.y;
                    }
                }
                EXPECT_GT(beside, 5000);
                ++looked_at;
            }
        }
    }
    EXPECT_GT(looked_at, 60);
}

// A low one, as a track is, has little left between its borders: no gap opens
// there, and nothing is drawn inside out.
TEST_F(Widgets, ALowSurfaceHasNoGapInsideItsBorder)
{
    const Color face{0.9f, 0.2f, 0.4f, 1.0f};
    const Color edge{0.1f, 0.3f, 0.1f, 1.0f};
    int looked_at = 0;
    for (Theme one : hui::ui::themes())
    {
        const bool filled = one.style == SurfaceStyle::flat || one.style == SurfaceStyle::soft ||
                            one.style == SurfaceStyle::hard || one.style == SurfaceStyle::outline ||
                            one.style == SurfaceStyle::glow || one.style == SurfaceStyle::pixel;
        if (!filled || one.border <= 0.0f)
            continue;
        SCOPED_TRACE(one.id);
        one.outline = edge;
        for (const float high : {4.0f, 8.0f, 10.0f, 14.0f, 20.0f})
        {
            SCOPED_TRACE(high);
            const Rect at{100.0f, 100.0f, 200.0f, high};
            canvas();
            Painter paint(list_, fonts_, one);
            paint.well(at, 40.0f, face);
            // Down the middle, where neither corner has a say.
            for (int step = 0; step < static_cast<int>(high * 2.0f); ++step)
            {
                const float y = at.y + 0.25f + 0.5f * static_cast<float>(step);
                bool covered = false;
                for (const Instance &shape : list_.instances())
                {
                    EXPECT_GT(shape.rect[2], 0.0f);
                    EXPECT_GT(shape.rect[3], 0.0f);
                    const float in = std::min(y - shape.rect[1], shape.rect[1] + shape.rect[3] - y);
                    const bool rim = shape.params[1] > 0.0f && shape.color_top[3] <= 0.0f;
                    covered = covered || (rim ? in >= 0.0f && in <= shape.params[1] : in >= 0.0f);
                }
                EXPECT_TRUE(covered) << y;
            }
            ++looked_at;
        }
    }
    EXPECT_GT(looked_at, 60);
}

// A look of the player's own may have no border at all: its labels are as
// large as they were asked for.
TEST_F(Widgets, ALabelWithoutABorderIsAsLargeAsAsked)
{
    Theme bare = drawn_as(SurfaceStyle::hard);
    bare.border = 0.0f;
    const Rect at{100.0f, 100.0f, 120.0f, 40.0f};
    for (const bool pill : {false, true})
    {
        SCOPED_TRACE(pill ? "a pill" : "a label");
        bare.pill_chips = pill;
        canvas();
        Painter paint(list_, fonts_, bare);
        paint.chip(at, "A", 0.0f, {});
        const Instance *found = nullptr;
        for (const Instance &one : list_.instances())
        {
            if (is(one.color_top, bare.surface_high) && found == nullptr)
                found = &one;
        }
        ASSERT_NE(found, nullptr);
        EXPECT_FLOAT_EQ(found->rect[0], at.x);
        EXPECT_FLOAT_EQ(found->rect[1], at.y);
        EXPECT_FLOAT_EQ(found->rect[2], at.w);
        EXPECT_FLOAT_EQ(found->rect[3], at.h);
    }
}

// Glossy surfaces draw theirs with a gradient, which ends inside its rim too.
TEST_F(Widgets, AGlossyFaceEndsInsideItsRim)
{
    const Theme gloss = drawn_as(SurfaceStyle::gloss);
    const Rect at{100.0f, 100.0f, 300.0f, 80.0f};
    for (const bool sunk : {false, true})
    {
        SCOPED_TRACE(sunk ? "a well" : "a surface");
        canvas();
        Painter paint(list_, fonts_, gloss);
        if (sunk)
            paint.well(at, 40.0f, gloss.surface);
        else
            paint.surface(at, 40.0f, gloss.surface, gloss.outline, 1.0f);
        int faces = 0;
        for (const Instance &one : list_.instances())
        {
            const bool filled = one.color_top[3] >= 1.0f && one.params[1] <= 0.0f;
            if (static_cast<Shape>(static_cast<int>(one.params[3])) != Shape::rounded_rect ||
                !filled || is(one.color_top, gloss.light))
                continue;
            ++faces;
            for (const Point &point : along(at, 40.0f))
                EXPECT_LT(depth_in(one, point), -0.3f) << point.x << ", " << point.y;
        }
        EXPECT_EQ(faces, 1);
    }
}

// A border one can see through is drawn over the face, as before: that ends
// where it does.
TEST_F(Widgets, AFaceGoesOnUnderABorderOneCanSeeThrough)
{
    const Theme flat = drawn_as(SurfaceStyle::flat);
    const Rect at{100.0f, 100.0f, 300.0f, 80.0f};
    const Color face{0.9f, 0.2f, 0.4f, 1.0f};
    for (const float seen : {0.5f, 1.0f})
    {
        SCOPED_TRACE(seen);
        canvas();
        Painter paint(list_, fonts_, flat);
        paint.surface(at, 8.0f, face, {0.0f, 0.0f, 0.0f, seen}, 1.0f, 2.0f);
        const Instance *found = nullptr;
        for (const Instance &one : list_.instances())
        {
            if (is(one.color_top, face))
                found = &one;
        }
        ASSERT_NE(found, nullptr);
        EXPECT_FLOAT_EQ(found->rect[0], seen < 1.0f ? at.x : at.x + 1.0f);
        EXPECT_FLOAT_EQ(found->rect[2], seen < 1.0f ? at.w : at.w - 2.0f);
    }
}
