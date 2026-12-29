// ORION Media Center - 2D draw list tests.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "font_loader.hpp"
#include "gfx/draw_list.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace
{

using hui::gfx::Color;
using hui::gfx::DrawList;
using hui::gfx::Plane;
using hui::gfx::Point;
using hui::gfx::Rect;
using hui::gfx::Shape;

TEST(DrawList, BatchesUntexturedShapesIntoOneRun)
{
    DrawList list;
    list.rounded_rect({0, 0, 10, 10}, 2, Color{});
    list.circle(50, 50, 5, Color{});
    list.line(0, 0, 10, 10, 2, Color{});
    ASSERT_EQ(list.runs().size(), 1u);
    EXPECT_EQ(list.runs()[0].count, 3u);
    EXPECT_EQ(list.instances()[2].params[3], static_cast<float>(Shape::capsule));
}

// The smoothing of a shape's edges gives half a pixel to one that has no
// width: the line under a button without a label was a dot, and a bar at 0 %
// began with a hair.
TEST(DrawList, AShapeWithoutWidthOrHeightIsNotDrawn)
{
    DrawList list;
    const auto count = [&list] { return list.instances().size(); };
    list.rounded_rect({10, 10, 4, 4}, 0, Color::rgb(0xffffff));
    ASSERT_EQ(count(), 1u);
    const hui::gfx::Instance before = list.instances()[0];
    for (const Rect &none : {Rect{0, 0, 0, 10}, Rect{0, 0, 10, 0}, Rect{0, 0, 0, 0},
                             Rect{0, 0, -4, 10}, Rect{0, 0, 10, -4}})
    {
        list.rounded_rect(none, 2, Color{});
        list.gradient_rect(none, 2, Color{}, Color{});
        list.gradient_rect_h(none, 2, Color{}, Color{});
        list.bordered_rect(none, 2, Color{}, 1, Color{});
        list.chamfer_rect(none, 2, Color{}, 1, Color{});
        list.rotated_rect(none, 2, 0.5f, Color{});
        list.triangle(none, Color{}, 0, 0.5f);
        EXPECT_EQ(count(), 1u) << none.w << " x " << none.h;
    }
    list.circle(5, 5, 0, Color{});
    list.ring(5, 5, 0, 2, Color{});
    list.star(5, 5, 0, Color{});
    list.push_transform(0.0f, 0, 0, 0, 0); // shrunk to nothing
    list.rounded_rect({0, 0, 10, 10}, 2, Color{});
    list.pop_transform();
    EXPECT_EQ(count(), 1u);
    ASSERT_EQ(list.runs().size(), 1u);
    EXPECT_EQ(list.runs()[0].count, 1u);
    // What was drawn before them is as it was: not turned, nor blended aside.
    EXPECT_EQ(list.instances()[0].extra[0], before.extra[0]);
    EXPECT_EQ(list.instances()[0].extra[1], before.extra[1]);

    // The thinnest there is counts, and the shadow of something edge on.
    list.rounded_rect({0, 0, 0.25f, 10}, 2, Color{});
    list.shadow({0, 0, 0, 10}, 2, 8, Color{});
    EXPECT_EQ(count(), 3u);
}

TEST(DrawList, SplitsRunsOnTextureAndClipChanges)
{
    DrawList list;
    list.image(7, {0, 0, 10, 10}, {0, 0, 1, 1}, Color{});
    list.rounded_rect({0, 0, 10, 10}, 0, Color{}); // joins the textured run
    list.image(9, {0, 0, 10, 10}, {0, 0, 1, 1}, Color{});
    list.push_clip({0, 0, 100, 100});
    list.rounded_rect({0, 0, 10, 10}, 0, Color{});
    list.pop_clip();
    list.rounded_rect({0, 0, 10, 10}, 0, Color{});
    ASSERT_EQ(list.runs().size(), 4u);
    EXPECT_EQ(list.runs()[0].texture, 7u);
    EXPECT_EQ(list.runs()[0].count, 2u);
    EXPECT_EQ(list.runs()[1].texture, 9u);
    EXPECT_TRUE(list.runs()[2].clipped);
    EXPECT_FALSE(list.runs()[3].clipped);
}

TEST(DrawList, NestedClipsIntersect)
{
    DrawList list;
    list.push_clip({0, 0, 100, 100});
    list.push_clip({50, 50, 100, 100});
    list.rounded_rect({0, 0, 1, 1}, 0, Color{});
    const Rect clip = list.runs().back().clip;
    EXPECT_FLOAT_EQ(clip.x, 50);
    EXPECT_FLOAT_EQ(clip.w, 50);
    EXPECT_FLOAT_EQ(clip.h, 50);
}

TEST(DrawList, TransformsScaleAboutOriginAndCompose)
{
    DrawList list;
    list.push_transform(2.0f, 100.0f, 100.0f, 10.0f, 0.0f);
    list.rounded_rect({100, 100, 10, 10}, 4, Color{});
    list.push_transform(0.5f, 0.0f, 0.0f, 0.0f, 0.0f);
    list.rounded_rect({100, 100, 10, 10}, 4, Color{});
    list.pop_transform();
    list.pop_transform();
    list.rounded_rect({100, 100, 10, 10}, 4, Color{});
    const auto &i = list.instances();
    EXPECT_FLOAT_EQ(i[0].rect[0], 110.0f);
    EXPECT_FLOAT_EQ(i[0].rect[2], 20.0f);
    EXPECT_FLOAT_EQ(i[0].params[0], 8.0f); // radius scales too
    EXPECT_FLOAT_EQ(i[1].rect[2], 10.0f);  // 2 * 0.5
    EXPECT_FLOAT_EQ(i[1].rect[0], 10.0f);  // inner 100*0.5 = 50; outer 100 + (50-100)*2 + 10
    EXPECT_FLOAT_EQ(i[2].rect[0], 100.0f);
}

TEST(DrawList, QuadCarriesItsFourCornersAndPicture)
{
    DrawList list;
    list.push_transform(2.0f, 0.0f, 0.0f, 5.0f, 0.0f);
    const hui::gfx::Point corners[4] = {{10, 10}, {40, 12}, {38, 60}, {12, 58}};
    list.quad(7, corners, {0.0f, 0.0f, 1.0f, 0.5f}, Color{1, 1, 1, 1}, Color{0, 0, 0, 0.5f});
    list.pop_transform();
    list.quad(0, corners, hui::gfx::kFullUv, Color{}, Color{}, {0.1f, 0.9f});
    ASSERT_EQ(list.runs().size(), 1u); // the flat one joins the picture's run
    EXPECT_EQ(list.runs()[0].texture, 7u);
    const auto &i = list.instances();
    EXPECT_EQ(i[0].params[3], static_cast<float>(Shape::quad));
    EXPECT_FLOAT_EQ(i[0].params[0], 1.0f); // textured
    EXPECT_FLOAT_EQ(i[1].params[0], 0.0f); // the tint alone
    // Top left, top right in rect; bottom right, bottom left in the border slot.
    EXPECT_FLOAT_EQ(i[0].rect[0], 25.0f); // 10 * 2 + 5
    EXPECT_FLOAT_EQ(i[0].rect[3], 24.0f);
    EXPECT_FLOAT_EQ(i[0].border_color[0], 81.0f);
    EXPECT_FLOAT_EQ(i[0].border_color[3], 116.0f);
    EXPECT_FLOAT_EQ(i[0].extra[3], 0.5f);
    EXPECT_FLOAT_EQ(i[0].color_bottom[3], 0.5f);
    EXPECT_FLOAT_EQ(i[1].rect[0], 10.0f);
    // Square corners unless asked; a rounding is at most half the side.
    EXPECT_FLOAT_EQ(i[0].params[1], 0.0f);
    EXPECT_FLOAT_EQ(i[1].params[1], 0.1f);
    EXPECT_FLOAT_EQ(i[1].params[2], 0.5f);
}

TEST(DrawList, OpacityMultipliesAlpha)
{
    DrawList list;
    list.push_opacity(0.5f);
    list.push_opacity(0.5f);
    list.rounded_rect({0, 0, 1, 1}, 0, Color{1, 1, 1, 0.8f});
    list.pop_opacity();
    list.pop_opacity();
    list.rounded_rect({0, 0, 1, 1}, 0, Color{1, 1, 1, 0.8f});
    EXPECT_FLOAT_EQ(list.instances()[0].color_top[3], 0.2f);
    EXPECT_FLOAT_EQ(list.instances()[1].color_top[3], 0.8f);
}

// What is drawn in little light is darker and as solid as it was.
TEST(DrawList, LightDimsColoursAndLeavesTheirAlpha)
{
    constexpr float kTriangle[] = {0, 0, 10, 0, 0, 10};
    const Color paint{1.0f, 0.8f, 0.4f, 0.8f};
    DrawList list;
    list.push_light(0.5f);
    list.push_light(0.5f);
    list.bordered_rect({0, 0, 1, 1}, 0, paint, 1, Color{0.4f, 1, 1, 0.6f});
    list.polygon(kTriangle, 3, paint);
    list.pop_light();
    list.pop_light();
    list.push_light(7.0f); // no more than there is
    list.rounded_rect({0, 0, 1, 1}, 0, paint);
    const hui::gfx::Instance &dark = list.instances()[0];
    EXPECT_FLOAT_EQ(dark.color_top[0], 0.25f);
    EXPECT_FLOAT_EQ(dark.color_bottom[1], 0.2f);
    EXPECT_FLOAT_EQ(dark.color_top[2], 0.1f);
    EXPECT_FLOAT_EQ(dark.color_top[3], 0.8f);
    EXPECT_FLOAT_EQ(dark.border_color[0], 0.1f);
    EXPECT_FLOAT_EQ(dark.border_color[3], 0.6f);
    ASSERT_EQ(list.mesh_vertices().size(), 3u);
    EXPECT_FLOAT_EQ(list.mesh_vertices()[0].r, 0.25f);
    EXPECT_FLOAT_EQ(list.mesh_vertices()[0].b, 0.1f);
    EXPECT_FLOAT_EQ(list.mesh_vertices()[0].a, 0.8f);
    EXPECT_FLOAT_EQ(list.instances()[1].color_top[1], 0.8f);
}

// A sheet that leans back: its far edge is the shorter one.
constexpr Point kLeaning[4] = {{300, 100}, {700, 100}, {800, 400}, {200, 400}};

TEST(Plane, PutsItsCornersWhereTheyAreWanted)
{
    const Rect flat{10, 20, 100, 50};
    const Plane plane = Plane::of(flat, kLeaning);
    ASSERT_TRUE(plane.seen);
    const Point flats[4] = {{10, 20}, {110, 20}, {110, 70}, {10, 70}};
    for (int i = 0; i < 4; ++i)
    {
        const Point at = plane.at(flats[i].x, flats[i].y);
        EXPECT_NEAR(at.x, kLeaning[i].x, 0.01f);
        EXPECT_NEAR(at.y, kLeaning[i].y, 0.01f);
    }
    // Its middle is where its diagonals meet, nearer the far edge: not the
    // middle of the four points.
    const Point middle = plane.at(60, 45);
    EXPECT_NEAR(middle.x, 500.0f, 0.01f);
    EXPECT_NEAR(middle.y, 220.0f, 0.01f);
}

TEST(Plane, IsAPlainRectangleWhereItsCornersAreOne)
{
    const Plane plane =
        Plane::of({0, 0, 50, 100}, {{100, 200}, {200, 200}, {200, 400}, {100, 400}});
    ASSERT_TRUE(plane.seen);
    EXPECT_NEAR(plane.at(25, 25).x, 150.0f, 0.001f);
    EXPECT_NEAR(plane.at(25, 25).y, 250.0f, 0.001f);
    // Twice its size: a pixel is half a unit of it.
    EXPECT_NEAR(plane.spread, 0.5f, 0.001f);
}

TEST(Plane, KnowsHowMuchOfItAPixelCovers)
{
    // Three times as wide and a third as tall: the most is up and down.
    const Plane squeezed = Plane::of({0, 0, 90, 90}, {{0, 0}, {270, 0}, {270, 30}, {0, 30}});
    EXPECT_NEAR(squeezed.spread, 3.0f, 0.01f);
    // It covers more where the sheet is farther away.
    const Plane leaning = Plane::of({0, 0, 400, 400}, kLeaning);
    EXPECT_GT(leaning.spread, 400.0f / 300.0f);
    // And never more than the sheet, however flat it lies.
    const Plane flat = Plane::of({0, 0, 40, 40}, {{0, 0}, {900, 0}, {900, 0.01f}, {0, 0.01f}});
    EXPECT_LE(flat.spread, 40.0f);
}

TEST(Plane, IsNotSeenEdgeOnOrFoldedOver)
{
    const Rect flat{0, 0, 10, 10};
    EXPECT_FALSE(Plane::of(flat, {{0, 0}, {100, 0}, {100, 0}, {0, 0}}).seen);
    EXPECT_FALSE(Plane::of(flat, {{0, 0}, {100, 100}, {100, 0}, {0, 100}}).seen); // crossed
    EXPECT_FALSE(Plane::of(flat, {{0, 0}, {100, 0}, {20, 20}, {0, 100}}).seen);   // dented
    EXPECT_FALSE(Plane::of({0, 0, 0, 10}, {{0, 0}, {9, 0}, {9, 9}, {0, 9}}).seen);
    // From behind it is mirrored, and still there.
    const Plane behind = Plane::of(flat, {{100, 0}, {0, 0}, {0, 100}, {100, 100}});
    ASSERT_TRUE(behind.seen);
    EXPECT_NEAR(behind.at(2, 5).x, 80.0f, 0.01f);
}

TEST(DrawList, WhatIsDrawnOnASheetIsLaidOutFlat)
{
    DrawList list;
    list.push_transform(2.0f, 0.0f, 0.0f, 100.0f, 0.0f);
    list.rounded_rect({0, 0, 10, 10}, 1, Color{});
    list.push_plane({0, 0, 100, 100}, {{0, 0}, {50, 0}, {50, 50}, {0, 50}});
    list.rounded_rect({5, 6, 7, 8}, 1, Color{});
    list.circle(50, 50, 5, Color{});
    list.pop_plane();
    list.rounded_rect({0, 0, 10, 10}, 1, Color{});
    // Before, on the sheet, and after: three runs.
    ASSERT_EQ(list.runs().size(), 3u);
    EXPECT_EQ(list.runs()[0].plane, 0u);
    EXPECT_EQ(list.runs()[1].plane, 1u);
    EXPECT_EQ(list.runs()[1].count, 2u);
    EXPECT_EQ(list.runs()[2].plane, 0u);
    // Its own places on the sheet, whatever the transform outside it...
    EXPECT_FLOAT_EQ(list.instances()[1].rect[0], 5.0f);
    EXPECT_FLOAT_EQ(list.instances()[1].rect[2], 7.0f);
    EXPECT_FLOAT_EQ(list.instances()[1].params[0], 1.0f);
    // ...which moves the sheet, and is back after it.
    ASSERT_EQ(list.planes().size(), 1u);
    EXPECT_NEAR(list.planes()[0].at(100, 100).x, 200.0f, 0.01f);
    EXPECT_NEAR(list.planes()[0].at(100, 100).y, 100.0f, 0.01f);
    EXPECT_FLOAT_EQ(list.instances()[3].rect[0], 100.0f);
    EXPECT_FLOAT_EQ(list.instances()[3].rect[2], 20.0f);
}

TEST(DrawList, AClipOnASheetIsTheSheetsOwn)
{
    DrawList list;
    list.push_clip({0, 0, 300, 300});
    list.push_plane({0, 0, 100, 100}, kLeaning);
    list.rounded_rect({0, 0, 1, 1}, 0, Color{});
    list.push_clip({20, 30, 40, 50});
    list.push_clip({10, 40, 30, 10});
    list.rounded_rect({0, 0, 1, 1}, 0, Color{});
    list.pop_clip();
    list.pop_clip();
    list.rounded_rect({0, 0, 1, 1}, 0, Color{});
    list.pop_plane();
    list.rounded_rect({0, 0, 1, 1}, 0, Color{});
    ASSERT_EQ(list.runs().size(), 4u);
    // The clip from outside stays a rectangle of the screen on every run.
    for (const hui::gfx::Run &run : list.runs())
    {
        EXPECT_TRUE(run.clipped);
        EXPECT_FLOAT_EQ(run.clip.w, 300.0f);
    }
    EXPECT_FALSE(list.runs()[0].cut);
    ASSERT_TRUE(list.runs()[1].cut);
    EXPECT_FLOAT_EQ(list.runs()[1].inside.x, 20.0f);
    EXPECT_FLOAT_EQ(list.runs()[1].inside.y, 40.0f);
    EXPECT_FLOAT_EQ(list.runs()[1].inside.w, 20.0f);
    EXPECT_FLOAT_EQ(list.runs()[1].inside.h, 10.0f);
    EXPECT_FALSE(list.runs()[2].cut);
    EXPECT_EQ(list.runs()[3].plane, 0u);
}

TEST(DrawList, ASheetLeavesNothingBehind)
{
    DrawList list;
    list.push_transform(3.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    list.push_clip({0, 0, 10, 10});
    list.push_plane({0, 0, 100, 100}, kLeaning);
    // Popped more often than pushed: what was there before stays.
    list.pop_clip();
    list.pop_transform();
    // Pushed and never popped: gone with the sheet.
    list.push_clip({0, 0, 1, 1});
    list.push_transform(5.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    list.rounded_rect({0, 0, 1, 1}, 0, Color{});
    EXPECT_FLOAT_EQ(list.instances().back().rect[2], 5.0f);
    list.pop_plane();
    list.rounded_rect({0, 0, 1, 1}, 0, Color{});
    EXPECT_FLOAT_EQ(list.instances().back().rect[2], 3.0f);
    EXPECT_FALSE(list.runs().back().cut);
    EXPECT_FLOAT_EQ(list.runs().back().clip.w, 30.0f);
    list.pop_clip();
    list.pop_transform();
    list.pop_plane(); // none: nothing to put back
    list.rounded_rect({0, 0, 1, 1}, 0, Color{});
    EXPECT_FLOAT_EQ(list.instances().back().rect[2], 1.0f);
    EXPECT_FALSE(list.runs().back().clipped);
}

TEST(DrawList, ASheetOnASheetLiesOnIt)
{
    DrawList list;
    list.push_plane({0, 0, 100, 100}, kLeaning);
    list.push_plane({0, 0, 1, 1}, {{0, 0}, {50, 0}, {50, 50}, {0, 50}});
    list.rounded_rect({0, 0, 1, 1}, 0, Color{});
    list.pop_plane();
    list.rounded_rect({0, 0, 1, 1}, 0, Color{});
    ASSERT_EQ(list.planes().size(), 2u);
    ASSERT_EQ(list.runs().size(), 2u);
    EXPECT_EQ(list.runs()[0].plane, 2u);
    EXPECT_EQ(list.runs()[1].plane, 1u);
    // Its far corner is the middle of the sheet under it.
    const Point corner = list.planes()[1].at(1, 1);
    const Point middle = list.planes()[0].at(50, 50);
    EXPECT_NEAR(corner.x, middle.x, 0.01f);
    EXPECT_NEAR(corner.y, middle.y, 0.01f);
}

TEST(DrawList, APolygonOnASheetIsPutInItsPlace)
{
    DrawList list;
    list.push_plane({0, 0, 100, 100}, kLeaning);
    const float corners[] = {0, 0, 100, 0, 100, 100, 0, 100};
    list.polygon(corners, 4, Color::rgb(0xffffff));
    list.pop_plane();
    ASSERT_EQ(list.mesh_vertices().size(), 6u);
    float left = 1e9f;
    float right = -1e9f;
    for (const hui::gfx::MeshVertex &vertex : list.mesh_vertices())
    {
        left = std::min(left, vertex.x);
        right = std::max(right, vertex.x);
        EXPECT_TRUE(std::abs(vertex.y - 100.0f) < 0.01f || std::abs(vertex.y - 400.0f) < 0.01f);
    }
    EXPECT_NEAR(left, 200.0f, 0.01f);
    EXPECT_NEAR(right, 800.0f, 0.01f);
}

TEST(DrawList, ClearResetsEverything)
{
    DrawList list;
    list.push_transform(2.0f, 0, 0, 0, 0);
    list.push_clip({0, 0, 1, 1});
    list.push_opacity(0.5f);
    list.push_light(0.5f);
    list.push_plane({0, 0, 10, 10}, kLeaning);
    list.push_clip({0, 0, 1, 1});
    list.rounded_rect({0, 0, 1, 1}, 0, Color{});
    list.clear();
    list.rounded_rect({1, 1, 1, 1}, 0, Color{1, 1, 1, 1});
    EXPECT_EQ(list.instances().size(), 1u);
    EXPECT_TRUE(list.planes().empty());
    EXPECT_FALSE(list.runs()[0].clipped);
    EXPECT_FALSE(list.runs()[0].cut);
    EXPECT_EQ(list.runs()[0].plane, 0u);
    EXPECT_FLOAT_EQ(list.instances()[0].rect[0], 1.0f);
    EXPECT_FLOAT_EQ(list.instances()[0].color_top[0], 1.0f);
    EXPECT_FLOAT_EQ(list.instances()[0].color_top[3], 1.0f);
}

// A list that was asked to keeps the text it is given, as it was drawn and
// in that order, for a test to read what a screen says. One that was not
// asked keeps none.
TEST(DrawList, KeepsItsTextOnlyWhenAsked)
{
    const hui::gfx::Font font = hui::testing::load_font("inter-regular");
    DrawList list;
    list.text(font, 1, "nobody asked", 0.0f, 20.0f, 20.0f, Color{});
    EXPECT_FALSE(list.empty());
    EXPECT_TRUE(list.kept_text().empty());

    list.keep_text(true);
    list.text(font, 1, "Delete 2 titles?", 0.0f, 20.0f, 20.0f, Color{});
    const std::string cut = "Hold Cross to d...";
    list.text(font, 1, std::string_view(cut).substr(0, 4), 0.0f, 20.0f, 20.0f, Color{});
    list.text(font, 1, cut, 0.0f, 20.0f, 20.0f, Color{});
    EXPECT_EQ(list.kept_text(),
              (std::vector<std::string>{"Delete 2 titles?", "Hold", "Hold Cross to d..."}));

    // A frame starts with clear(): the last one's text goes, the asking stays.
    list.clear();
    EXPECT_TRUE(list.kept_text().empty());
    list.text(font, 1, "the next frame", 0.0f, 20.0f, 20.0f, Color{});
    EXPECT_EQ(list.kept_text(), (std::vector<std::string>{"the next frame"}));
    list.keep_text(false);
    list.text(font, 1, "no longer", 0.0f, 20.0f, 20.0f, Color{});
    EXPECT_EQ(list.kept_text().size(), 1u);
}

// With each text it keeps where it was put: the x it was aligned to and its
// baseline, as drawn, so a test can tell the texts of one row from the next.
TEST(DrawList, KeepsWhereItsTextWasPut)
{
    const hui::gfx::Font font = hui::testing::load_font("inter-regular");
    DrawList list;
    list.text(font, 1, "nobody asked", 40.0f, 80.0f, 20.0f, Color{});
    EXPECT_TRUE(list.kept_text_at().empty());

    list.keep_text(true);
    list.text(font, 1, "Launch", 40.0f, 120.0f, 20.0f, Color{});
    // Beside it, set against the row's right edge: the same baseline.
    list.text(font, 1, "Square", 400.0f, 120.0f, 16.0f, Color{}, hui::gfx::Align::right);
    // Twice the size about the corner, then 10 right and 5 down.
    list.push_transform(2.0f, 0.0f, 0.0f, 10.0f, 5.0f);
    list.text(font, 1, "Details", 40.0f, 160.0f, 20.0f, Color{});
    list.pop_transform();
    ASSERT_EQ(list.kept_text().size(), 3u);
    ASSERT_EQ(list.kept_text_at().size(), 3u);
    EXPECT_FLOAT_EQ(list.kept_text_at()[0].x, 40.0f);
    EXPECT_FLOAT_EQ(list.kept_text_at()[0].y, 120.0f);
    EXPECT_FLOAT_EQ(list.kept_text_at()[1].x, 400.0f);
    EXPECT_FLOAT_EQ(list.kept_text_at()[1].y, 120.0f);
    EXPECT_FLOAT_EQ(list.kept_text_at()[2].x, 90.0f);
    EXPECT_FLOAT_EQ(list.kept_text_at()[2].y, 325.0f);

    // On a sheet: where that puts it on the screen.
    list.push_plane({0, 0, 100, 100}, kLeaning);
    list.text(font, 1, "", 50.0f, 50.0f, 20.0f, Color{});
    list.pop_plane();
    ASSERT_EQ(list.kept_text_at().size(), 4u);
    EXPECT_NEAR(list.kept_text_at()[3].x, 500.0f, 0.01f);
    EXPECT_NEAR(list.kept_text_at()[3].y, 220.0f, 0.01f);

    // And which shapes it was drawn as: a glyph for each letter, between
    // whatever else is drawn.
    list.rounded_rect({0.0f, 0.0f, 10.0f, 10.0f}, 0.0f, Color{});
    list.text(font, 1, "Two words", 40.0f, 200.0f, 20.0f, Color::rgb(0xff0000));
    ASSERT_EQ(list.kept_text_glyphs().size(), 5u);
    EXPECT_EQ(list.kept_text_glyphs()[0].first, 11u); // after "nobody asked"
    EXPECT_EQ(list.kept_text_glyphs()[0].count, 6u);
    EXPECT_EQ(list.kept_text_glyphs()[1].first, 17u);
    EXPECT_EQ(list.kept_text_glyphs()[4].first, 31u); // 6, 7 and the square on
    EXPECT_EQ(list.kept_text_glyphs()[4].count, 8u);  // no shape for the space
    EXPECT_FLOAT_EQ(list.instances()[31].color_top[0], 1.0f);
    EXPECT_FLOAT_EQ(list.instances()[31].color_top[1], 0.0f);

    list.clear();
    EXPECT_TRUE(list.kept_text_at().empty());
    EXPECT_TRUE(list.kept_text_glyphs().empty());
    list.text(font, 1, "the next frame", 12.0f, 34.0f, 20.0f, Color{});
    ASSERT_EQ(list.kept_text_at().size(), 1u);
    EXPECT_FLOAT_EQ(list.kept_text_at()[0].x, 12.0f);
    EXPECT_FLOAT_EQ(list.kept_text_at()[0].y, 34.0f);
}

// Words on a ground that is dark here and bright there have a soft edge: a
// glyph of its own for each letter, and all of them under all of the letters,
// or one letter's edge would lie on the letter before it.
TEST(DrawList, AHaloLiesUnderTheLettersItIsRound)
{
    const hui::gfx::Font font = hui::testing::load_font("inter-regular");
    const Color ink = Color::rgb(0xffffff);
    const Color halo = Color::rgb(0x102030, 0.5f);
    DrawList list;
    list.keep_text(true);
    // How many shapes a text of three letters is.
    const auto shapes = [&](Color color)
    {
        const std::size_t before = list.instances().size();
        list.text(font, 1, "abc", 40.0f, 80.0f, 20.0f, color);
        return list.instances().size() - before;
    };
    EXPECT_EQ(shapes(ink), 3u);
    list.push_text_halo(halo);
    EXPECT_FLOAT_EQ(list.text_halo().a, 0.5f);
    ASSERT_EQ(shapes(ink), 6u);
    for (std::size_t i = 3; i < 6; ++i)
    {
        const hui::gfx::Instance &edge = list.instances()[i];
        const hui::gfx::Instance &letter = list.instances()[i + 3];
        EXPECT_FLOAT_EQ(edge.params[1], 1.0f);
        EXPECT_FLOAT_EQ(letter.params[1], 0.0f);
        for (std::size_t side = 0; side < 4; ++side)
        {
            EXPECT_FLOAT_EQ(edge.rect[side], letter.rect[side]);
            EXPECT_FLOAT_EQ(edge.extra[side], letter.extra[side]);
        }
        EXPECT_FLOAT_EQ(edge.color_top[2], halo.b);
        EXPECT_FLOAT_EQ(edge.color_top[3], 0.5f);
        EXPECT_FLOAT_EQ(letter.color_top[2], 1.0f);
        EXPECT_FLOAT_EQ(letter.color_top[3], 1.0f);
    }
    // The text a test looks for is the letters.
    ASSERT_EQ(list.kept_text_glyphs().size(), 2u);
    EXPECT_EQ(list.kept_text_glyphs()[1].first, 6u);
    EXPECT_EQ(list.kept_text_glyphs()[1].count, 3u);

    // It fades with them. An ink that is quiet by being see-through has all of
    // it still, one that is hardly there does not.
    const auto edge_now = [&]()
    { return list.instances()[list.instances().size() - 6].color_top[3]; };
    list.push_opacity(0.5f);
    shapes(ink);
    EXPECT_FLOAT_EQ(edge_now(), 0.25f);
    list.pop_opacity();
    shapes(ink.with_alpha(0.6f));
    EXPECT_FLOAT_EQ(edge_now(), 0.5f);
    shapes(ink.with_alpha(0.2f));
    EXPECT_FLOAT_EQ(edge_now(), 0.2f);

    // None inside one, and then that one again.
    list.push_text_halo(Color::rgb(0x102030, 0.0f));
    EXPECT_EQ(shapes(ink), 3u);
    list.pop_text_halo();
    EXPECT_EQ(shapes(ink), 6u);
    list.pop_text_halo();
    EXPECT_EQ(shapes(ink), 3u);
    list.pop_text_halo(); // one too many
    EXPECT_EQ(shapes(ink), 3u);
    // The next frame starts without, and none is left to come back in it.
    list.push_text_halo(halo);
    list.push_text_halo(halo);
    list.clear();
    EXPECT_EQ(shapes(ink), 3u);
    list.pop_text_halo();
    EXPECT_EQ(shapes(ink), 3u);
}

// Two see-through layers in one colour look as they do one over the other.
TEST(Color, TwoLayersAsOne)
{
    const Color under = Color::rgb(0x0a0c14, 0.6f);
    const Color top = Color::rgb(0xffffff, 0.25f);
    const Color one = hui::gfx::laid_over(under, top);
    for (const std::uint32_t tone : {0x000000u, 0xffffffu, 0x4a90d9u})
    {
        const Color ground = Color::rgb(tone);
        const Color both = hui::gfx::mix(hui::gfx::mix(ground, under, under.a), top, top.a);
        const Color once = hui::gfx::mix(ground, one, one.a);
        EXPECT_NEAR(once.r, both.r, 1e-5f);
        EXPECT_NEAR(once.g, both.g, 1e-5f);
        EXPECT_NEAR(once.b, both.b, 1e-5f);
    }
    // Over nothing a layer is what it was, to the last bit.
    const Color alone = hui::gfx::laid_over(Color::rgb(0x0a0c14, 0.0f), top);
    EXPECT_EQ(alone.r, top.r);
    EXPECT_EQ(alone.a, top.a);
}

TEST(Viewport, LetterboxesToAspect)
{
    const auto exact = hui::gfx::fit_viewport(3840, 2160);
    EXPECT_FLOAT_EQ(exact.scale, 2.0f);
    EXPECT_FLOAT_EQ(exact.offset_x, 0.0f);
    const auto wide = hui::gfx::fit_viewport(2560, 1080);
    EXPECT_FLOAT_EQ(wide.scale, 1.0f);
    EXPECT_FLOAT_EQ(wide.offset_x, 320.0f);
    EXPECT_FLOAT_EQ(wide.offset_y, 0.0f);
}

TEST(Color, ParsesHex)
{
    const Color c = Color::rgb(0xff8000, 0.5f);
    EXPECT_FLOAT_EQ(c.r, 1.0f);
    EXPECT_NEAR(c.g, 0.502f, 0.001f);
    EXPECT_FLOAT_EQ(c.b, 0.0f);
    EXPECT_FLOAT_EQ(c.a, 0.5f);
}

} // namespace
