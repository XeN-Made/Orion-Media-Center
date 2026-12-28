// ORION Media Center - Components: what the overlay components share.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/components/overlay.hpp"

#include "ui/pixel_font.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace hui::ui
{

using gfx::Color;
using gfx::Rect;

namespace
{

bool stroke_only(const Theme &theme)
{
    return theme.style == SurfaceStyle::outline || theme.style == SurfaceStyle::glow;
}

// Frost needs a rounded shape (the blurred copy cannot be chamfered or
// notched) and a surface construction that is a plain fill.
bool can_frost(const Canvas &canvas, const Theme &theme)
{
    if (canvas.glass == 0 || theme.corner != Corner::round)
        return false;
    return theme.style == SurfaceStyle::glass || theme.style == SurfaceStyle::flat ||
           theme.style == SurfaceStyle::soft || theme.style == SurfaceStyle::outline ||
           theme.style == SurfaceStyle::glow;
}

// Removes whole UTF-8 characters from the end until the line and "..." fit.
std::string ellipsize(std::string line, float width,
                      const std::function<float(std::string_view)> &measure)
{
    while (!line.empty() && measure(line + "...") > width)
    {
        do
            line.pop_back();
        while (!line.empty() && (static_cast<unsigned char>(line.back()) & 0xc0) == 0x80);
        while (!line.empty() && line.back() == ' ')
            line.pop_back();
    }
    return line + "...";
}

// How much of a word wider than the column one line takes, in bytes: whole
// characters, as many as fit. A path is let go after a slash where one lies
// in the second half of what fits, so a folder's name stays in one piece.
// The widths of a word's beginnings rise with their lengths, so the place is
// searched for by halves: a measure for every character would be thousands
// of glyphs a frame for one long path. All of the word when not even its
// first character fits: there is nothing to break it into.
std::size_t fitting(std::string_view word, float width,
                    const std::function<float(std::string_view)> &measure)
{
    const auto after = [&word](std::size_t at)
    {
        ++at;
        while (at < word.size() && (static_cast<unsigned char>(word[at]) & 0xc0) == 0x80)
            ++at;
        return at;
    };
    std::size_t fits = after(0);
    if (measure(word.substr(0, fits)) > width)
        return word.size();
    std::size_t wide = word.size(); // too wide: the caller measured it
    while (after(fits) < wide)
    {
        std::size_t middle = fits + (wide - fits) / 2;
        while (middle > fits && (static_cast<unsigned char>(word[middle]) & 0xc0) == 0x80)
            --middle;
        if (middle == fits)
            middle = after(fits);
        if (measure(word.substr(0, middle)) <= width)
            fits = middle;
        else
            wide = middle;
    }
    const std::size_t slash = word.substr(0, fits).rfind('/');
    if (slash != std::string_view::npos && slash + 1 < fits && slash + 1 >= fits / 2)
        return slash + 1;
    return fits;
}

} // namespace

// Greedy word wrap. Measuring is the caller's, so one routine serves every
// face a theme may pick for its body, label and heading.
std::vector<std::string> wrap_text(std::string_view text, float width, int max_lines,
                                   const std::function<float(std::string_view)> &measure)
{
    std::vector<std::string> lines;
    if (max_lines <= 0)
        return lines;
    const std::size_t limit = static_cast<std::size_t>(max_lines);
    std::string line;
    bool cut = false; // text was left over after the last line
    std::size_t at = 0;
    while (at < text.size())
    {
        const char c = text[at];
        if (c == ' ')
        {
            ++at;
            continue;
        }
        if (c == '\n')
        {
            if (lines.size() + 1 >= limit)
            {
                cut = at + 1 < text.size();
                break;
            }
            lines.push_back(line);
            line.clear();
            ++at;
            continue;
        }
        std::size_t end = text.find_first_of(" \n", at);
        if (end == std::string_view::npos)
            end = text.size();
        if (const std::size_t group = gfx::group_end(text, at);
            group > end && measure(text.substr(at, group - at)) <= width)
            end = group;
        std::string_view word = text.substr(at, end - at);
        if (!line.empty())
        {
            const std::string candidate = line + " " + std::string(word);
            if (measure(candidate) <= width)
            {
                line = candidate;
                at = end;
                continue;
            }
            if (lines.size() + 1 >= limit)
            {
                cut = true;
                break;
            }
            lines.push_back(line);
            line.clear();
        }
        // The word starts a line. One wider than the column goes on over the
        // next lines, each taking what fits of it, as gfx::Font::wrap has
        // it. It was once cut to the one line, and a long path without a
        // space lost its end there: the name of the file a question asks
        // about.
        while (measure(word) > width)
        {
            const std::size_t fits = fitting(word, width, measure);
            if (fits >= word.size())
                break;
            if (lines.size() + 1 >= limit)
            {
                cut = true;
                break;
            }
            lines.emplace_back(word.substr(0, fits));
            word.remove_prefix(fits);
        }
        line = std::string(word);
        if (cut)
            break;
        at = end;
    }
    if (!line.empty() || cut)
        lines.push_back(line);
    for (std::size_t i = 0; i < lines.size(); ++i)
    {
        const bool last = i + 1 == lines.size();
        // A column narrower than a character leaves a line too wide: cut too.
        if ((last && cut) || measure(lines[i]) > width)
            lines[i] = ellipsize(lines[i], width, measure);
    }
    return lines;
}

Color status_color(const Theme &theme, StatusKind kind)
{
    switch (kind)
    {
    case StatusKind::success:
        return theme.success;
    case StatusKind::warning:
        return theme.warning;
    case StatusKind::danger:
        return theme.danger;
    default:
        return Color{theme.primary.r, theme.primary.g, theme.primary.b, 1.0f};
    }
}

Color opaque_over(Color base, Color color)
{
    const Color mixed = gfx::mix(base, color, tween::clamp01(color.a));
    return {mixed.r, mixed.g, mixed.b, 1.0f};
}

void draw_status_icon(Canvas &canvas, const Theme &theme, StatusKind kind, float cx, float cy,
                      float size)
{
    if (kind == StatusKind::none || size <= 0.0f)
        return;
    gfx::DrawList &list = canvas.list;
    Painter paint(list, canvas.fonts, theme, 0);
    const Color color = status_color(theme, kind);
    const bool strokes = stroke_only(theme);
    const float half = size * 0.5f;
    const float pen = std::max(3.0f, size * 0.085f);
    const float edge = std::max(2.5f, size * 0.06f);
    // On a filled plate the symbol takes whichever of black and white reads;
    // on an outlined one it is the status colour itself.
    const Color ink = strokes ? color : Painter::on(color);

    if (kind == StatusKind::warning)
    {
        // The triangle's centre of mass sits low: the mark moves with it.
        const Rect plate{cx - half, cy - size * 0.46f, size, size * 0.92f};
        list.triangle(plate, color, strokes ? edge : 0.0f);
        const float y = cy + size * 0.07f;
        list.line(cx, y - size * 0.16f, cx, y + size * 0.07f, pen, ink);
        list.circle(cx, y + size * 0.23f, pen * 0.62f, ink);
        return;
    }

    const bool square = theme.corner != Corner::round || theme.radius < 2.0f;
    if (square)
    {
        const Rect plate{cx - half, cy - half, size, size};
        const float radius = std::min(theme.radius, half);
        if (strokes)
            paint.stroke(plate, radius, edge, color);
        else
            paint.fill(plate, radius, color);
    }
    else if (strokes)
    {
        list.ring(cx, cy, half, edge, color);
    }
    else
    {
        list.circle(cx, cy, half, color);
    }

    switch (kind)
    {
    case StatusKind::info:
        list.circle(cx, cy - size * 0.21f, pen * 0.66f, ink);
        list.line(cx, cy - size * 0.03f, cx, cy + size * 0.23f, pen, ink);
        break;
    case StatusKind::success:
        list.line(cx - size * 0.21f, cy + size * 0.02f, cx - size * 0.06f, cy + size * 0.17f, pen,
                  ink);
        list.line(cx - size * 0.06f, cy + size * 0.17f, cx + size * 0.22f, cy - size * 0.15f, pen,
                  ink);
        break;
    case StatusKind::danger:
    {
        const float reach = size * 0.17f;
        list.line(cx - reach, cy - reach, cx + reach, cy + reach, pen, ink);
        list.line(cx + reach, cy - reach, cx - reach, cy + reach, pen, ink);
        break;
    }
    case StatusKind::question:
    {
        // A hook from nine o'clock round to five, a short stem and a dot.
        const float hook = size * 0.15f;
        const float hook_cy = cy - size * 0.11f;
        list.arc(cx, hook_cy, hook + pen * 0.5f, pen, 4.712389f, 4.1f, ink);
        list.line(cx + hook * 0.45f, hook_cy + hook * 0.9f, cx, cy + size * 0.11f, pen, ink);
        list.circle(cx, cy + size * 0.28f, pen * 0.66f, ink);
        break;
    }
    default:
        break;
    }
}

void draw_overlay_panel(Canvas &canvas, const Theme &theme, const Rect &r, bool frosted, float tint,
                        float radius)
{
    gfx::DrawList &list = canvas.list;
    const float corner =
        std::min(radius < 0.0f ? theme.radius_card : radius, std::min(r.w, r.h) * 0.5f);
    const bool frost = frosted && can_frost(canvas, theme);

    if (frost && theme.style == SurfaceStyle::glass)
    {
        // The theme's own surface already is frosted glass.
        Painter paint(list, canvas.fonts, theme, canvas.glass);
        paint.surface(r, corner, theme.surface, theme.outline, 1.0f);
        return;
    }

    Painter paint(list, canvas.fonts, theme, 0);
    const Color solid = opaque_over(theme.page, theme.surface);
    if (frost)
    {
        if (theme.shadow.a > 0.0f)
            list.shadow({r.x, r.y + theme.shadow_offset, r.w, r.h}, corner,
                        std::max(theme.shadow_blur, 24.0f), theme.shadow);
        list.glass(canvas.glass, r, corner, Color{1.0f, 1.0f, 1.0f, 1.0f});
        paint.fill(r, corner, solid.with_alpha(tween::clamp01(tint)));
        paint.stroke(r, corner, std::max(theme.border, 1.5f), theme.outline);
        return;
    }

    // Flat languages keep their buttons flat but may still float a card
    // (Painter::panel does the same).
    if (theme.style == SurfaceStyle::flat && theme.shadow.a > 0.0f && theme.shadow_blur > 0.0f)
        list.shadow({r.x, r.y + theme.shadow_offset, r.w, r.h}, corner, theme.shadow_blur,
                    theme.shadow);
    paint.surface(r, corner, solid, theme.outline, 1.0f);
}

float heading_width(const Canvas &canvas, const Theme &theme, std::string_view text, float size)
{
    // Mirrors Painter::heading, face by face.
    const Painter paint(canvas.list, canvas.fonts, theme, 0);
    if (theme.heading == FontRole::pixel)
    {
        if (canvas.fonts.pixel.font == nullptr)
            return pixel_text_width(text, size * 0.66f);
        return canvas.fonts.pixel.measure(text, Painter::pixel_em(size * 0.7f));
    }
    if (theme.heading == FontRole::hand)
        return paint.font(theme.heading).measure(text, size * 1.16f);
    return paint.font(theme.heading).measure(text, size);
}

std::vector<std::string> wrap_body(const Painter &paint, std::string_view text, float size,
                                   float width, int max_lines)
{
    return wrap_text(text, width, max_lines,
                     [&](std::string_view s) { return paint.body_width(s, size); });
}

std::vector<std::string> wrap_heading(const Canvas &canvas, const Theme &theme,
                                      std::string_view text, float size, float width, int max_lines)
{
    return wrap_text(text, width, max_lines,
                     [&](std::string_view s) { return heading_width(canvas, theme, s, size); });
}

} // namespace hui::ui
