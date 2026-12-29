// ORION Media Center - Test helper: which texts of a frame can be read, and which are cut.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "app/concept.hpp"
#include "gfx/draw_list.hpp"
#include "ui/fonts.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace hui::testing
{

// A text as it is on screen: where, in what colour, and on what.
struct Reading
{
    std::string text;
    gfx::Rect box;         // its glyphs' cells, a little more than the ink
    gfx::Rect clip;        // what it is cut to: the screen, or less
    gfx::Color ink;        // as drawn: faded texts have a low alpha
    gfx::Color edge;       // the soft one round its letters; alpha 0: none
    gfx::Color ground;     // what lies under it, all along it, its edge too
    float contrast = 1.0f; // of the ink, were it not faded, on that ground
    float seen = 1.0f;     // how much of it shows through what is drawn over it
    bool overlay = false;  // drawn over the glass capture
    gfx::Point along;      // from its first letter to its last, on the screen
    gfx::Point upward;     // from its first letter's foot to its head
};

// Where a text's letters are in its box: their cells have a margin, which an
// H has under it, for it stands on the line.
inline gfx::Rect ink_of(const Reading &one, const ui::FontRef &font)
{
    const auto cells = [&](std::string_view text)
    {
        std::vector<gfx::GlyphQuad> quads;
        font.font->layout(text, 0.0f, 0.0f, 100.0f, gfx::Align::left, quads);
        std::pair<float, float> tall{0.0f, 0.0f};
        for (const gfx::GlyphQuad &quad : quads)
            tall = {std::min(tall.first, quad.y0), std::max(tall.second, quad.y1)};
        return tall;
    };
    const auto [top, bottom] = cells(one.text);
    return one.box.inset(cells("H").second * one.box.h / (bottom - top));
}

// How well one colour is told from another, as the web's accessibility
// guidelines count it: 1 is not at all, 21 black on white.
inline float contrast_of(gfx::Color a, gfx::Color b)
{
    const auto light = [](gfx::Color c)
    {
        const auto linear = [](float v)
        {
            v = std::clamp(v, 0.0f, 1.0f);
            return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
        };
        return 0.2126f * linear(c.r) + 0.7152f * linear(c.g) + 0.0722f * linear(c.b);
    };
    const float one = light(a) + 0.05f;
    const float two = light(b) + 0.05f;
    return std::max(one, two) / std::min(one, two);
}

// How much wider than this text the shape it stands on is: a label's pill.
// Of the places it is drawn at, the closest fit (a list names a label beside
// its pill); negative where nothing drawn before it holds it. For what was
// drawn with keep_text(true).
inline float room_beside(const app::Frame &frame, const std::string &text)
{
    float room = -1.0f;
    for (const gfx::DrawList *list : {&frame.scene, &frame.overlay})
    {
        for (std::size_t i = 0; i < list->kept_text().size(); ++i)
        {
            const gfx::DrawList::Glyphs glyphs = list->kept_text_glyphs()[i];
            if (list->kept_text()[i] != text || glyphs.count == 0)
                continue;
            const gfx::Instance &first = list->instances()[glyphs.first];
            const gfx::Instance &last = list->instances()[glyphs.first + glyphs.count - 1];
            const float left = first.rect[0];
            const float right = last.rect[0] + last.rect[2];
            const auto holds = [&](const gfx::Instance &shape)
            {
                return static_cast<gfx::Shape>(static_cast<int>(shape.params[3])) ==
                           gfx::Shape::rounded_rect &&
                       shape.rect[0] <= left && shape.rect[0] + shape.rect[2] >= right &&
                       shape.rect[1] <= first.rect[1] + first.rect[3] &&
                       shape.rect[1] + shape.rect[3] >= first.rect[1];
            };
            for (std::uint32_t at = glyphs.first; at-- > 0;)
            {
                const gfx::Instance &shape = list->instances()[at];
                if (!holds(shape))
                    continue;
                const float here = shape.rect[2] - (right - left);
                room = room < 0.0f ? here : std::min(room, here);
                break;
            }
        }
    }
    return room;
}

// Reads what was drawn with keep_text(true): a frame, or one list. The
// ground is worked out as the graphics chip would: every shape under a text
// laid over the page's colour, in order, at points along the text, and over
// them the edge its letters have (DrawList::push_text_halo()). Pictures
// are not known here and count for nothing (a text on a cover is read as on
// what lies under it) unless they are said to be of one colour
// (set_picture); neither does the blur of frosted glass, whose tint does. A
// text too small to see is left out, and one that something was drawn over
// says how much of it is left (`seen`).
class FrameReader
{
  public:
    FrameReader(const app::Frame &frame, gfx::Color page)
        : lists_{&frame.scene, &frame.overlay}, page_(page)
    {
    }
    FrameReader(const gfx::DrawList &list, gfx::Color page) : lists_{&list}, page_(page)
    {
    }
    // Wherever this texture is drawn, whole, it is this colour.
    void set_picture(std::uint32_t texture, gfx::Color colour)
    {
        picture_ = texture;
        picture_colour_ = colour;
    }

    std::vector<Reading> read() const
    {
        std::vector<Reading> all;
        for (std::size_t at = 0; at < lists_.size(); ++at)
        {
            const gfx::DrawList &list = *lists_[at];
            for (std::size_t i = 0; i < list.kept_text().size(); ++i)
            {
                const gfx::DrawList::Glyphs glyphs = list.kept_text_glyphs()[i];
                if (glyphs.count == 0)
                    continue;
                const Reading one = read(at, list.kept_text()[i], glyphs);
                if (one.box.w > 2.0f && one.box.h > 2.0f)
                    all.push_back(one);
            }
        }
        return all;
    }

    // The colour a point of the finished screen has, letters and pictures
    // aside.
    gfx::Color at(float x, float y) const
    {
        gfx::Color ground{page_.r, page_.g, page_.b, 1.0f};
        for (const gfx::DrawList *list : lists_)
            ground = ground_at(*list, 0, kAll, ground, x, y);
        return ground;
    }

  private:
    static gfx::Color color_of(const float *color)
    {
        return {color[0], color[1], color[2], color[3]};
    }
    static gfx::Color over(gfx::Color ground, gfx::Color top)
    {
        const float a = std::clamp(top.a, 0.0f, 1.0f);
        return {ground.r + (top.r - ground.r) * a, ground.g + (top.g - ground.g) * a,
                ground.b + (top.b - ground.b) * a, 1.0f};
    }
    // How far a point is outside a rounded rectangle; negative inside it.
    static float outside(const float *rect, float radius, float x, float y)
    {
        const float half_w = rect[2] * 0.5f;
        const float half_h = rect[3] * 0.5f;
        const float r = std::min(radius, std::min(half_w, half_h));
        const float dx = std::fabs(x - rect[0] - half_w) - half_w + r;
        const float dy = std::fabs(y - rect[1] - half_h) - half_h + r;
        return std::hypot(std::max(dx, 0.0f), std::max(dy, 0.0f)) +
               std::min(std::max(dx, dy), 0.0f) - r;
    }
    gfx::Color lay(gfx::Color ground, const gfx::Instance &shape, std::uint32_t texture, float x,
                   float y) const
    {
        const auto kind = static_cast<gfx::Shape>(static_cast<int>(shape.params[3]));
        // Most shapes are nowhere near (a quad's rect is two of its corners).
        const float room = std::max(shape.rect[2], shape.rect[3]) + 2.0f * shape.params[2];
        if (kind != gfx::Shape::quad &&
            (std::fabs(x - shape.rect[0]) > room || std::fabs(y - shape.rect[1]) > room))
            return ground;
        const gfx::Color top = color_of(shape.color_top);
        const gfx::Color bottom = color_of(shape.color_bottom);
        switch (kind)
        {
        case gfx::Shape::rounded_rect:
        case gfx::Shape::chamfer:
        {
            float px = x;
            float py = y;
            if (kind == gfx::Shape::rounded_rect && shape.extra[0] != 0.0f)
            {
                const float cx = shape.rect[0] + shape.rect[2] * 0.5f;
                const float cy = shape.rect[1] + shape.rect[3] * 0.5f;
                const float s = std::sin(-shape.extra[0]);
                const float c = std::cos(-shape.extra[0]);
                px = cx + (x - cx) * c - (y - cy) * s;
                py = cy + (x - cx) * s + (y - cy) * c;
            }
            const float away = outside(shape.rect, shape.params[0], px, py);
            if (away > 0.0f)
                return ground;
            const bool across = shape.extra[1] == 1.0f;
            const float t = across ? (px - shape.rect[0]) / std::max(shape.rect[2], 1.0f)
                                   : (py - shape.rect[1]) / std::max(shape.rect[3], 1.0f);
            ground = over(ground, gfx::mix(top, bottom, std::clamp(t, 0.0f, 1.0f)));
            if (shape.params[1] > 0.0f && -away < shape.params[1])
                ground = over(ground, color_of(shape.border_color));
            return ground;
        }
        case gfx::Shape::shadow:
        {
            const float soft = std::max(shape.params[2], 0.5f);
            const float away = outside(shape.rect, shape.params[0], x, y);
            const float t = std::clamp(0.5f - away / (2.0f * soft), 0.0f, 1.0f);
            return over(ground, top.with_alpha(t * t * (3.0f - 2.0f * t)));
        }
        case gfx::Shape::capsule:
        {
            const float along_x = shape.extra[2] - shape.extra[0];
            const float along_y = shape.extra[3] - shape.extra[1];
            const float length = along_x * along_x + along_y * along_y;
            const float t =
                length > 0.0f
                    ? std::clamp(((x - shape.extra[0]) * along_x + (y - shape.extra[1]) * along_y) /
                                     length,
                                 0.0f, 1.0f)
                    : 0.0f;
            const float away =
                std::hypot(x - shape.extra[0] - along_x * t, y - shape.extra[1] - along_y * t);
            return away <= shape.params[1] * 0.5f ? over(ground, top) : ground;
        }
        case gfx::Shape::quad:
        {
            if (shape.params[0] != 0.0f)
                return ground; // a picture
            const float xs[] = {shape.rect[0], shape.rect[2], shape.border_color[0],
                                shape.border_color[2]};
            const float ys[] = {shape.rect[1], shape.rect[3], shape.border_color[1],
                                shape.border_color[3]};
            bool in = false;
            for (int i = 0, j = 3; i < 4; j = i++)
            {
                if ((ys[i] > y) != (ys[j] > y) &&
                    x < (xs[j] - xs[i]) * (y - ys[i]) / (ys[j] - ys[i]) + xs[i])
                    in = !in;
            }
            return in ? over(ground, gfx::mix(top, bottom, 0.5f)) : ground;
        }
        case gfx::Shape::image:
            return texture == picture_ && outside(shape.rect, shape.params[0], x, y) <= 0.0f
                       ? over(ground, picture_colour_.with_alpha(top.a))
                       : ground;
        default:
            return ground;
        }
    }
    static bool holds(const gfx::Rect &r, float x, float y)
    {
        return x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h;
    }
    static bool within(const gfx::Run &run, float x, float y)
    {
        return !run.clipped || holds(run.clip, x, y);
    }
    // Where a point of the screen is on a sheet seen in perspective
    // (DrawList::push_plane): its map the other way round.
    static gfx::Point on_sheet(const gfx::Plane &sheet, float x, float y)
    {
        const auto &m = sheet.map;
        const float u = (m[1][1] * m[2][2] - m[1][2] * m[2][1]) * x +
                        (m[0][2] * m[2][1] - m[0][1] * m[2][2]) * y +
                        (m[0][1] * m[1][2] - m[0][2] * m[1][1]);
        const float v = (m[1][2] * m[2][0] - m[1][0] * m[2][2]) * x +
                        (m[0][0] * m[2][2] - m[0][2] * m[2][0]) * y +
                        (m[0][2] * m[1][0] - m[0][0] * m[1][2]);
        const float w = (m[1][0] * m[2][1] - m[1][1] * m[2][0]) * x +
                        (m[0][1] * m[2][0] - m[0][0] * m[2][1]) * y +
                        (m[0][0] * m[1][1] - m[0][1] * m[1][0]);
        return {u / w, v / w};
    }
    static constexpr std::uint32_t kAll = std::numeric_limits<std::uint32_t>::max();
    // The colour a point has once a stretch of a list's shapes is laid on it.
    gfx::Color ground_at(const gfx::DrawList &list, std::uint32_t from, std::uint32_t before,
                         gfx::Color ground, float x, float y) const
    {
        bool begun = from == 0;
        for (const gfx::Run &run : list.runs())
        {
            if (!run.mesh && run.first >= before)
                break;
            begun = begun || (!run.mesh && run.first + run.count > from);
            if (!begun || !within(run, x, y))
                continue;
            gfx::Point on{x, y};
            if (run.plane != 0)
            {
                const gfx::Plane &sheet = list.planes()[run.plane - 1];
                on = on_sheet(sheet, x, y);
                if (!sheet.seen || (run.cut && !holds(run.inside, on.x, on.y)))
                    continue;
            }
            for (std::uint32_t i = run.first; i < run.first + run.count; ++i)
            {
                if (run.mesh)
                {
                    if (i + 2 < run.first + run.count && (i - run.first) % 3 == 0)
                        ground = lay_triangle(list, i, ground, x, y);
                }
                else if (i >= from && i < before)
                    ground = lay(ground, list.instances()[i], run.texture, on.x, on.y);
            }
        }
        return ground;
    }
    // How much of a point drawn with shape `after` of list `at` still shows
    // at the end: what tells black from white there once the rest is laid.
    float through(std::size_t at, std::uint32_t after, float x, float y) const
    {
        gfx::Color black{0.0f, 0.0f, 0.0f, 1.0f};
        gfx::Color white{1.0f, 1.0f, 1.0f, 1.0f};
        for (std::size_t i = at; i < lists_.size(); ++i)
        {
            black = ground_at(*lists_[i], i == at ? after : 0, kAll, black, x, y);
            white = ground_at(*lists_[i], i == at ? after : 0, kAll, white, x, y);
        }
        return white.g - black.g;
    }
    static gfx::Color lay_triangle(const gfx::DrawList &list, std::uint32_t i, gfx::Color ground,
                                   float x, float y)
    {
        const gfx::MeshVertex *v = &list.mesh_vertices()[i];
        const auto side = [&](const gfx::MeshVertex &a, const gfx::MeshVertex &b)
        { return (b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x); };
        const float one = side(v[0], v[1]);
        const float two = side(v[1], v[2]);
        const float three = side(v[2], v[0]);
        const bool in = (one >= 0.0f && two >= 0.0f && three >= 0.0f) ||
                        (one <= 0.0f && two <= 0.0f && three <= 0.0f);
        return in ? over(ground, {v[0].r, v[0].g, v[0].b, v[0].a}) : ground;
    }

    // Right before a text's letters come those of its edge, if it has one.
    static gfx::Color edge_of(const gfx::DrawList &list, gfx::DrawList::Glyphs glyphs)
    {
        if (glyphs.first < glyphs.count)
            return {0.0f, 0.0f, 0.0f, 0.0f};
        const gfx::Instance &one = list.instances()[glyphs.first - glyphs.count];
        const bool halo =
            static_cast<gfx::Shape>(static_cast<int>(one.params[3])) == gfx::Shape::glyph &&
            one.params[1] == 1.0f;
        return halo ? color_of(one.color_top) : gfx::Color{0.0f, 0.0f, 0.0f, 0.0f};
    }

    Reading read(std::size_t at, const std::string &text, gfx::DrawList::Glyphs glyphs) const
    {
        const gfx::DrawList &list = *lists_[at];
        Reading one;
        one.text = text;
        one.overlay = at > 0;
        one.clip = {0.0f, 0.0f, gfx::kVirtualWidth, gfx::kVirtualHeight};
        const gfx::Plane *sheet = nullptr; // it lies on one, seen in perspective
        for (const gfx::Run &run : list.runs())
        {
            if (run.mesh || glyphs.first < run.first || glyphs.first >= run.first + run.count)
                continue;
            if (run.clipped)
                one.clip = run.clip;
            if (run.plane != 0)
                sheet = &list.planes()[run.plane - 1];
        }
        float x0 = std::numeric_limits<float>::max();
        float y0 = x0;
        float x1 = -x0;
        float y1 = -x0;
        for (std::uint32_t i = glyphs.first; i < glyphs.first + glyphs.count; ++i)
        {
            const gfx::Instance &glyph = list.instances()[i];
            const float edge = glyph.params[0] * 0.5f; // the distance field round the ink
            const float left = glyph.rect[0] + edge;
            const float top = glyph.rect[1] + edge;
            const float right = glyph.rect[0] + glyph.rect[2] - edge;
            const float bottom = glyph.rect[1] + glyph.rect[3] - edge;
            for (gfx::Point corner : {gfx::Point{left, top}, gfx::Point{right, top},
                                      gfx::Point{right, bottom}, gfx::Point{left, bottom}})
            {
                if (sheet != nullptr)
                    corner = sheet->at(corner.x, corner.y);
                x0 = std::min(x0, corner.x);
                y0 = std::min(y0, corner.y);
                x1 = std::max(x1, corner.x);
                y1 = std::max(y1, corner.y);
            }
        }
        one.box = {x0, y0, x1 - x0, y1 - y0};
        const auto put = [&](float x, float y)
        { return sheet != nullptr ? sheet->at(x, y) : gfx::Point{x, y}; };
        const float *first = list.instances()[glyphs.first].rect;
        const float *last = list.instances()[glyphs.first + glyphs.count - 1].rect;
        const gfx::Point head = put(first[0], first[1]);
        const gfx::Point foot = put(first[0], first[1] + first[3]);
        const gfx::Point end = put(last[0] + last[2], first[1]);
        one.along = {end.x - head.x, end.y - head.y};
        one.upward = {head.x - foot.x, head.y - foot.y};
        one.ink = color_of(list.instances()[glyphs.first].color_top);
        one.edge = edge_of(list, glyphs);
        // Along the text, the points where it is hardest to read count: a
        // word half on a button and half beside it is half a word.
        constexpr int kPoints = 9;
        std::vector<std::pair<float, gfx::Color>> grounds;
        for (int i = 0; i < kPoints; ++i)
        {
            const float x = one.box.x + one.box.w * (static_cast<float>(i) + 0.5f) / kPoints;
            const float y = one.box.cy();
            gfx::Color ground{page_.r, page_.g, page_.b, 1.0f};
            for (std::size_t under = 0; under < at; ++under)
                ground = ground_at(*lists_[under], 0, kAll, ground, x, y);
            ground = over(ground_at(list, 0, glyphs.first, ground, x, y), one.edge);
            grounds.emplace_back(contrast_of(one.ink, ground), ground);
        }
        std::sort(grounds.begin(), grounds.end(),
                  [](const auto &a, const auto &b) { return a.first < b.first; });
        one.contrast = grounds[kPoints / 4].first;
        one.ground = grounds[kPoints / 4].second;
        one.seen = 0.0f;
        for (const float along : {0.2f, 0.5f, 0.8f})
            one.seen = std::max(one.seen, through(at, glyphs.first + glyphs.count,
                                                  one.box.x + one.box.w * along, one.box.cy()));
        return one;
    }

    std::vector<const gfx::DrawList *> lists_;
    gfx::Color page_;
    std::uint32_t picture_ = std::numeric_limits<std::uint32_t>::max(); // none
    gfx::Color picture_colour_ = gfx::Color::rgb(0x000000);
};

} // namespace hui::testing
