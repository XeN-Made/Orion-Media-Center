// ORION Media Center - Tests: case pictures, their cover windows and the names they go by.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/case_templates.hpp"

#include "core/save_file.hpp"
#include "font_loader.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

namespace hui
{
namespace
{

// A case picture: opaque all over, with a clear rectangle (x0..x1, y0..y1).
library::Image case_picture(int width, int height, int x0, int y0, int x1, int y1)
{
    library::Image picture;
    picture.width = width;
    picture.height = height;
    picture.rgba.assign(static_cast<std::size_t>(width) * height * 4, 255);
    for (int y = y0; y < y1; ++y)
    {
        for (int x = x0; x < x1; ++x)
            picture.rgba[(static_cast<std::size_t>(y) * width + x) * 4 + 3] = 0;
    }
    return picture;
}

// The window is the clear rectangle around the middle, as fractions.
TEST(CaseTemplates, FindTheCoverWindow)
{
    library::CaseWindow window;
    ASSERT_TRUE(library::find_case_window(case_picture(100, 200, 4, 30, 96, 196), &window));
    EXPECT_FLOAT_EQ(window.x, 0.04f);
    EXPECT_FLOAT_EQ(window.y, 0.15f);
    EXPECT_FLOAT_EQ(window.w, 0.92f);
    EXPECT_FLOAT_EQ(window.h, 0.83f);
    EXPECT_FALSE(window.solid);
    // Opaque and one colour all over: that colour is the window (here all of
    // it). A clear spot too small for a cover: none.
    ASSERT_TRUE(library::find_case_window(case_picture(100, 200, 0, 0, 0, 0), &window));
    EXPECT_TRUE(window.solid);
    EXPECT_FALSE(library::find_case_window(case_picture(100, 200, 45, 95, 55, 105), &window));
    // A white sleeve under a coloured header, saved without transparency.
    library::Image white = case_picture(100, 200, 0, 0, 0, 0);
    for (int y = 0; y < 200; ++y)
    {
        for (int x = 0; x < 100; ++x)
        {
            const bool header = y < 30;
            std::uint8_t *pixel = &white.rgba[(static_cast<std::size_t>(y) * 100 + x) * 4];
            pixel[0] = header ? 20 : 250;
            pixel[1] = header ? 60 : 250;
            pixel[2] = header ? 200 : 252;
        }
    }
    ASSERT_TRUE(library::find_case_window(white, &window));
    EXPECT_TRUE(window.solid);
    EXPECT_FLOAT_EQ(window.y, 0.15f);
    EXPECT_FLOAT_EQ(window.h, 0.85f);
    library::Image broken;
    broken.width = 100;
    broken.height = 100;
    EXPECT_FALSE(library::find_case_window(broken, &window));
}

// The Wii U's band is curved at its foot: the clear part of its picture is
// higher beside its middle, and the art goes up to it there.
TEST(CaseTemplates, AWindowMayRiseBesideItsMiddle)
{
    library::Image curved = case_picture(100, 200, 4, 30, 96, 196);
    for (int x = 4; x < 96; ++x)
    {
        for (int y = 30 - std::abs(x - 50) * 20 / 46; y < 30; ++y)
            curved.rgba[(static_cast<std::size_t>(y) * 100 + x) * 4 + 3] = 0;
    }
    library::CaseWindow window;
    ASSERT_TRUE(library::find_case_window(curved, &window));
    EXPECT_FLOAT_EQ(window.y, 0.15f);
    EXPECT_FLOAT_EQ(window.h, 0.83f);
    EXPECT_NEAR(window.rise, 0.1f, 0.006f);
    ASSERT_TRUE(library::find_case_window(case_picture(100, 200, 4, 30, 96, 196), &window));
    EXPECT_FLOAT_EQ(window.rise, 0.0f);
    // A sleeve left white has the art laid over it: a header would be hidden.
    library::Image white = case_picture(100, 200, 0, 0, 0, 0);
    for (int x = 0; x < 100; ++x)
    {
        for (int y = 0; y < 30 - std::abs(x - 50) * 20 / 50; ++y)
            white.rgba[(static_cast<std::size_t>(y) * 100 + x) * 4] = 20;
    }
    ASSERT_TRUE(library::find_case_window(white, &window));
    EXPECT_TRUE(window.solid);
    EXPECT_FLOAT_EQ(window.rise, 0.0f);
    // ORION's own picture of it.
    std::string file;
    library::Image picture;
    ASSERT_TRUE(
        save::read_file(std::string(HUI_SOURCE_DIR) + "/assets/cases/wiiu.png", &file, 8u << 20));
    ASSERT_TRUE(library::decode_png(file, 2048, &picture));
    ASSERT_TRUE(library::find_case_window(picture, &window));
    EXPECT_FALSE(window.solid);
    EXPECT_GT(window.rise, 0.04f);
    EXPECT_LT(window.rise, window.y);
}

// ORION's own pictures: what a spine shows of a header has nothing of the
// console's mark on it. (The Wii's and the Wii U's have a curve there.)
TEST(CaseTemplates, ASpineShowsNothingOfTheMark)
{
    for (const char *name : {"ps2", "ps4", "ps5", "psvita", "xbox", "xbox360"})
    {
        SCOPED_TRACE(name);
        std::string file;
        library::Image picture;
        library::CaseWindow window;
        ASSERT_TRUE(save::read_file(std::string(HUI_SOURCE_DIR) + "/assets/cases/" + name + ".png",
                                    &file, 8u << 20));
        ASSERT_TRUE(library::decode_png(file, 2048, &picture));
        ASSERT_TRUE(library::find_case_window(picture, &window));
        ASSERT_GT(window.y, 0.05f);
        const auto width = static_cast<std::size_t>(picture.width);
        const int header = static_cast<int>(window.y * static_cast<float>(picture.height)) - 8;
        const int shown =
            static_cast<int>(std::ceil(library::kPlainEdge * static_cast<float>(picture.width)));
        const auto off = [&](int x, int y)
        {
            const std::uint8_t *row = &picture.rgba[static_cast<std::size_t>(y) * width * 4];
            int most = 0;
            for (int c = 0; c < 3; ++c)
                most = std::max(most, std::abs(row[x * 4 + c] - row[6 * 4 + c]));
            return most;
        };
        for (int y = 4; y < header; ++y)
        {
            for (int x = 3; x <= shown; ++x)
                ASSERT_LT(off(x, y), 24) << x << ", " << y;
        }
    }
}

// ps5 and ps4 for console titles, homebrew and media, and a game's system
// by its short name, with ES-DE's as the second to try.
TEST(CaseTemplates, NameEachKindOfCase)
{
    library::Title game;
    game.platform = library::Platform::ps5;
    EXPECT_EQ(library::case_key(game), "ps5");
    game.platform = library::Platform::ps4;
    EXPECT_EQ(library::case_key(game), "ps4");
    library::Title homebrew;
    homebrew.homebrew = true;
    EXPECT_EQ(library::case_key(homebrew), "homebrew");
    library::Title rom;
    rom.system = "Nintendo - Wii U";
    std::string alias;
    EXPECT_EQ(library::case_key(rom, &alias), "wiiu");
    EXPECT_EQ(alias, "wiiu");
    rom.system = "Nintendo - GameCube";
    EXPECT_EQ(library::case_key(rom, &alias), "ngc");
    EXPECT_EQ(alias, "gc");
    rom.system = "Sony - PlayStation 2";
    EXPECT_EQ(library::case_key(rom, &alias), "ps2");
}

} // namespace
} // namespace hui
