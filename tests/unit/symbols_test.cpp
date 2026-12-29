// ORION Media Center - Tests: the symbols drawn from shapes.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/symbols.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <vector>

namespace
{

using hui::gfx::Color;
using hui::gfx::DrawList;
using hui::gfx::Rect;
using hui::ui::Symbol;

constexpr Symbol kAll[] = {Symbol::search, Symbol::settings, Symbol::play, Symbol::more};

// Each keeps to its box, in the middle of one that is not square, is as large
// as the box and in the colour it was given alone.
TEST(Symbols, FillTheirBoxInOneColour)
{
    const Color ink = Color::rgb(0x3366cc);
    for (const Symbol symbol : kAll)
    {
        SCOPED_TRACE(static_cast<int>(symbol));
        for (const float size : {16.0f, 30.0f, 200.0f})
        {
            SCOPED_TRACE(size);
            const Rect box{100.0f, 400.0f, size * 3.0f, size};
            const Rect square{box.cx() - size * 0.5f, box.y, size, size};
            DrawList list;
            hui::ui::draw_symbol(list, symbol, box, ink);
            ASSERT_FALSE(list.instances().empty());
            float left = 1e9f;
            float right = -1e9f;
            float top = 1e9f;
            float bottom = -1e9f;
            for (const hui::gfx::Instance &one : list.instances())
            {
                left = std::min(left, one.rect[0]);
                right = std::max(right, one.rect[0] + one.rect[2]);
                top = std::min(top, one.rect[1]);
                bottom = std::max(bottom, one.rect[1] + one.rect[3]);
                // A ring has its colour in its edge, the others in their fill.
                const bool ring = one.color_top[3] == 0.0f;
                const float *colour = ring ? one.border_color : one.color_top;
                EXPECT_FLOAT_EQ(colour[0], ink.r);
                EXPECT_FLOAT_EQ(colour[1], ink.g);
                EXPECT_FLOAT_EQ(colour[2], ink.b);
                EXPECT_FLOAT_EQ(colour[3], 1.0f);
            }
            EXPECT_GE(left, square.x - 1.0f);
            EXPECT_LE(right, square.x + square.w + 1.0f);
            EXPECT_GE(top, square.y - 1.0f);
            EXPECT_LE(bottom, square.y + square.h + 1.0f);
            EXPECT_GT(right - left, size * 0.75f);
            EXPECT_NEAR((left + right) * 0.5f, box.cx(), size * 0.08f);
            EXPECT_NEAR((top + bottom) * 0.5f, box.cy(), size * 0.08f);
        }
    }
}

// Among words that have a soft edge a symbol has one: itself, a little bolder
// on every side, in that colour and under it.
TEST(Symbols, HaveTheEdgeOfTheWordsBesideThem)
{
    const Color ink = Color::rgb(0xffffff);
    const Color edge = Color::rgb(0x0a0c14, 0.8f);
    const Rect box{100.0f, 400.0f, 30.0f, 30.0f};
    for (const Symbol symbol : kAll)
    {
        SCOPED_TRACE(static_cast<int>(symbol));
        DrawList plain;
        hui::ui::draw_symbol(plain, symbol, box, ink);
        DrawList edged;
        edged.push_text_halo(edge);
        hui::ui::draw_symbol(edged, symbol, box, ink);
        const std::size_t count = plain.instances().size();
        ASSERT_EQ(edged.instances().size(), 2 * count);
        for (std::size_t i = 0; i < count; ++i)
        {
            const hui::gfx::Instance &under = edged.instances()[i];
            const hui::gfx::Instance &over = edged.instances()[count + i];
            for (std::size_t side = 0; side < 4; ++side)
                EXPECT_FLOAT_EQ(over.rect[side], plain.instances()[i].rect[side]);
            EXPECT_LT(under.rect[0], over.rect[0] - 1.0f);
            EXPECT_LT(under.rect[1], over.rect[1] - 1.0f);
            EXPECT_GT(under.rect[0] + under.rect[2], over.rect[0] + over.rect[2] + 1.0f);
            EXPECT_GT(under.rect[1] + under.rect[3], over.rect[1] + over.rect[3] + 1.0f);
            const float *colour = under.color_top[3] == 0.0f ? under.border_color : under.color_top;
            EXPECT_FLOAT_EQ(colour[2], edge.b);
            EXPECT_FLOAT_EQ(colour[3], 0.8f);
        }
    }
}

// No two of them are the same shapes.
TEST(Symbols, AreToldApart)
{
    std::vector<std::vector<float>> seen;
    for (const Symbol symbol : kAll)
    {
        DrawList list;
        hui::ui::draw_symbol(list, symbol, {0.0f, 0.0f, 40.0f, 40.0f}, Color::rgb(0xffffff));
        std::vector<float> shapes;
        for (const hui::gfx::Instance &one : list.instances())
        {
            shapes.push_back(one.params[3]);
            shapes.insert(shapes.end(), one.rect, one.rect + 4);
        }
        EXPECT_EQ(std::count(seen.begin(), seen.end(), shapes), 0);
        seen.push_back(std::move(shapes));
    }
}

} // namespace
