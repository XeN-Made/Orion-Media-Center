// ORION Media Center - 2D draw list tests.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "font_loader.hpp"
#include "gfx/draw_list.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace
{

using hui::gfx::Color;
using hui::gfx::DrawList;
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

TEST(DrawList, ClearResetsEverything)
{
    DrawList list;
    list.push_transform(2.0f, 0, 0, 0, 0);
    list.push_clip({0, 0, 1, 1});
    list.rounded_rect({0, 0, 1, 1}, 0, Color{});
    list.clear();
    list.rounded_rect({1, 1, 1, 1}, 0, Color{});
    EXPECT_EQ(list.instances().size(), 1u);
    EXPECT_FALSE(list.runs()[0].clipped);
    EXPECT_FLOAT_EQ(list.instances()[0].rect[0], 1.0f);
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

    list.clear();
    EXPECT_TRUE(list.kept_text_at().empty());
    list.text(font, 1, "the next frame", 12.0f, 34.0f, 20.0f, Color{});
    ASSERT_EQ(list.kept_text_at().size(), 1u);
    EXPECT_FLOAT_EQ(list.kept_text_at()[0].x, 12.0f);
    EXPECT_FLOAT_EQ(list.kept_text_at()[0].y, 34.0f);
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
