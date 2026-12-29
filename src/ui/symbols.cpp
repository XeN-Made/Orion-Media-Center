// ORION Media Center - Symbols in one colour, drawn from shapes.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/symbols.hpp"

#include <algorithm>
#include <cmath>

namespace hui::ui
{
namespace
{

constexpr float kPi = 3.14159265f;

// A ring and a handle, from the ring's edge at the top left to the handle's
// round end at the bottom right. `bold`: that much further out on every side.
void draw_magnifier(gfx::DrawList &list, const gfx::Rect &box, float size, float bold,
                    gfx::Color ink)
{
    const float r = size / kMagnifierBox; // the lens
    const float pen = std::max(2.0f, r * 0.3f);
    const float cx = box.cx() - size * 0.5f + r;
    const float cy = box.cy() - size * 0.5f + r;
    list.ring(cx, cy, r + bold, pen + 2.0f * bold, ink);
    list.line(cx + r * 0.8f, cy + r * 0.8f, cx + r * 1.5f, cy + r * 1.5f, pen * 1.15f + 2.0f * bold,
              ink);
}

// A wheel with a hole in it, and eight teeth.
void draw_gear(gfx::DrawList &list, float cx, float cy, float size, float bold, gfx::Color ink)
{
    constexpr int kTeeth = 8;
    const float wheel = size * 0.35f;
    const float tooth = size * 0.15f;
    list.ring(cx, cy, wheel + bold, std::max(2.0f, size * 0.17f) + 2.0f * bold, ink);
    for (int i = 0; i < kTeeth; ++i)
    {
        const float angle = 2.0f * kPi * static_cast<float>(i) / static_cast<float>(kTeeth);
        const float x = std::sin(angle);
        const float y = -std::cos(angle);
        const float from = wheel - tooth * 0.5f;
        const float to = size * 0.5f - tooth * 0.5f;
        list.line(cx + x * from, cy + y * from, cx + x * to, cy + y * to, tooth + 2.0f * bold, ink);
    }
}

void draw_shapes(gfx::DrawList &list, Symbol symbol, const gfx::Rect &box, float bold,
                 gfx::Color ink)
{
    const float size = std::min(box.w, box.h);
    const float cx = box.cx();
    const float cy = box.cy();
    switch (symbol)
    {
    case Symbol::search:
        draw_magnifier(list, box, size, bold, ink);
        break;
    case Symbol::settings:
        draw_gear(list, cx, cy, size, bold, ink);
        break;
    case Symbol::play:
    {
        // The weight of a triangle lies nearer to its flat side: a little to
        // the right of the middle it looks to be in it.
        const float side = size * 0.8f + 2.0f * bold;
        list.triangle({cx - side * 0.5f + size * 0.06f, cy - side * 0.5f, side, side}, ink, 0.0f,
                      kPi * 0.5f);
        break;
    }
    case Symbol::more:
        for (int i = -1; i <= 1; ++i)
            list.circle(cx + static_cast<float>(i) * size * 0.32f, cy, size * 0.1f + bold, ink);
        break;
    }
}

} // namespace

void draw_symbol(gfx::DrawList &list, Symbol symbol, const gfx::Rect &box, gfx::Color ink)
{
    if (list.text_halo().a > 0.0f)
        draw_shapes(list, symbol, box, 0.09f * std::min(box.w, box.h), list.text_halo());
    draw_shapes(list, symbol, box, 0.0f, ink);
}

} // namespace hui::ui
