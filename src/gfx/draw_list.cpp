// ORION Media Center - 2D draw list: instanced shapes, glyphs and images.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gfx/draw_list.hpp"

#include "gfx/triangulate.hpp"

#include <algorithm>
#include <cmath>

namespace hui::gfx
{

namespace
{

Rect intersect(const Rect &a, const Rect &b)
{
    const float x0 = std::max(a.x, b.x);
    const float y0 = std::max(a.y, b.y);
    const float x1 = std::min(a.x + a.w, b.x + b.w);
    const float y1 = std::min(a.y + a.h, b.y + b.h);
    return {x0, y0, std::max(0.0f, x1 - x0), std::max(0.0f, y1 - y0)};
}

bool same(const Rect &a, const Rect &b)
{
    return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}

// Whether what is drawn in one place can join a run of the other: the same
// clip, plane and cut.
bool same_place(const Run &a, const Run &b)
{
    return a.clipped == b.clipped && a.plane == b.plane && a.cut == b.cut &&
           (!a.clipped || same(a.clip, b.clip)) && (!a.cut || same(a.inside, b.inside));
}

float cross(const Point &a, const Point &b, const Point &c)
{
    return (b.x - a.x) * (c.y - b.y) - (b.y - a.y) * (c.x - b.x);
}

void set4(float *out, float a, float b, float c, float d)
{
    out[0] = a;
    out[1] = b;
    out[2] = c;
    out[3] = d;
}

} // namespace

// Heckbert's map from the unit square to four points, after the one from the
// sheet to the unit square.
Plane Plane::of(const Rect &flat, const Point (&corners)[4])
{
    Plane plane;
    const auto &p = corners;
    // Convex, whichever way round (a sheet seen from behind is mirrored), and
    // some part of a pixel at least.
    const float turns[4] = {cross(p[0], p[1], p[2]), cross(p[1], p[2], p[3]),
                            cross(p[2], p[3], p[0]), cross(p[3], p[0], p[1])};
    const float side = turns[0] < 0.0f ? -1.0f : 1.0f;
    for (const float turn : turns)
    {
        if (turn * side < 0.25f)
            return plane;
    }
    if (flat.w <= 0.0f || flat.h <= 0.0f)
        return plane;
    const float dx1 = p[1].x - p[2].x;
    const float dy1 = p[1].y - p[2].y;
    const float dx2 = p[3].x - p[2].x;
    const float dy2 = p[3].y - p[2].y;
    const float sx = p[0].x - p[1].x + p[2].x - p[3].x;
    const float sy = p[0].y - p[1].y + p[2].y - p[3].y;
    const float den = dx1 * dy2 - dx2 * dy1; // the turn at its bottom right corner
    const float g = (sx * dy2 - dx2 * sy) / den;
    const float h = (dx1 * sy - sx * dy1) / den;
    const float unit[3][3] = {
        {p[1].x - p[0].x + g * p[1].x, p[3].x - p[0].x + h * p[3].x, p[0].x},
        {p[1].y - p[0].y + g * p[1].y, p[3].y - p[0].y + h * p[3].y, p[0].y},
        {g, h, 1.0f},
    };
    for (int row = 0; row < 3; ++row)
    {
        plane.map[row][0] = unit[row][0] / flat.w;
        plane.map[row][1] = unit[row][1] / flat.h;
        plane.map[row][2] =
            unit[row][2] - unit[row][0] * flat.x / flat.w - unit[row][1] * flat.y / flat.h;
    }
    // How much of the sheet a pixel covers where it covers the most: one over
    // the smaller stretch of the map there.
    plane.spread = 0.0f;
    const auto &m = plane.map;
    for (const Point corner :
         {Point{flat.x, flat.y}, Point{flat.x + flat.w, flat.y},
          Point{flat.x + flat.w, flat.y + flat.h}, Point{flat.x, flat.y + flat.h}})
    {
        const float w = m[2][0] * corner.x + m[2][1] * corner.y + m[2][2];
        if (w <= 0.0f)
            return plane;
        const Point at = plane.at(corner.x, corner.y);
        const float xx = (m[0][0] - at.x * m[2][0]) / w;
        const float xy = (m[0][1] - at.x * m[2][1]) / w;
        const float yx = (m[1][0] - at.y * m[2][0]) / w;
        const float yy = (m[1][1] - at.y * m[2][1]) / w;
        const float area = std::max(std::fabs(xx * yy - xy * yx), 1e-6f);
        const float all = xx * xx + xy * xy + yx * yx + yy * yy;
        const float larger =
            std::sqrt(0.5f * (all + std::sqrt(std::max(all * all - 4.0f * area * area, 0.0f))));
        plane.spread = std::max(plane.spread, larger / area);
    }
    // A sheet almost edge on: no pixel needs more than the whole of it.
    plane.spread = std::min(plane.spread, std::max(flat.w, flat.h));
    plane.seen = true;
    return plane;
}

Point Plane::at(float x, float y) const
{
    const float w = map[2][0] * x + map[2][1] * y + map[2][2];
    return {(map[0][0] * x + map[0][1] * y + map[0][2]) / w,
            (map[1][0] * x + map[1][1] * y + map[1][2]) / w};
}

void DrawList::clear()
{
    instances_.clear();
    mesh_.clear();
    runs_.clear();
    planes_.clear();
    under_.clear();
    place_ = Run{};
    clips_.clear();
    transforms_.clear();
    opacities_.clear();
    lights_.clear();
    halos_.clear();
    transform_ = Transform{};
    opacity_ = 1.0f;
    light_ = 1.0f;
    halo_ = {0.0f, 0.0f, 0.0f, 0.0f};
    kept_text_.clear();
    kept_text_at_.clear();
    kept_text_glyphs_.clear();
}

void DrawList::start_run(std::uint32_t first, std::uint32_t texture, bool mesh)
{
    runs_.push_back(place_);
    Run &run = runs_.back();
    run.first = first;
    run.texture = texture;
    run.mesh = mesh;
}

Instance &DrawList::append(std::uint32_t texture)
{
    if (runs_.empty() || runs_.back().mesh ||
        (runs_.back().texture != texture && texture != 0 && runs_.back().texture != 0) ||
        !same_place(runs_.back(), place_))
        start_run(static_cast<std::uint32_t>(instances_.size()), texture, false);
    Run &run = runs_.back();
    if (texture != 0)
        run.texture = texture; // untextured instances can share a textured run
    ++run.count;
    instances_.push_back(Instance{});
    return instances_.back();
}

void DrawList::polygon(const float *xy, int count, Color fill)
{
    index_scratch_.clear();
    triangulate(xy, count, index_scratch_);
    if (index_scratch_.empty())
        return;
    if (runs_.empty() || !runs_.back().mesh || !same_place(runs_.back(), place_))
        start_run(static_cast<std::uint32_t>(mesh_.size()), 0, true);
    for (std::uint32_t index : index_scratch_)
    {
        const Point at = on_screen(xy[2 * index], xy[2 * index + 1]);
        mesh_.push_back(
            {at.x, at.y, fill.r * light_, fill.g * light_, fill.b * light_, fill.a * opacity_});
    }
    runs_.back().count += static_cast<std::uint32_t>(index_scratch_.size());
}

Point DrawList::on_screen(float x, float y) const
{
    const Point at{apply_x(x), apply_y(y)};
    return place_.plane != 0 ? planes_[place_.plane - 1].at(at.x, at.y) : at;
}

Rect DrawList::apply(const Rect &r) const
{
    return {apply_x(r.x), apply_y(r.y), r.w * transform_.scale, r.h * transform_.scale};
}

void DrawList::set_color(float *out, Color c) const
{
    set4(out, c.r * light_, c.g * light_, c.b * light_, c.a * opacity_);
}

// A shape with no width or no height is not drawn. The smoothing of its edges
// would give it half a pixel all the same: a bar at 0 % began with a hair, and
// a line under no words was a dot. (A shadow is soft however thin what throws
// it is, and has one.)
static bool nothing(const Rect &r)
{
    return r.w <= 0.0f || r.h <= 0.0f;
}

void DrawList::rounded_rect(const Rect &r, float radius, Color fill)
{
    gradient_rect(r, radius, fill, fill);
}

void DrawList::gradient_rect(const Rect &r, float radius, Color top, Color bottom)
{
    const Rect t = apply(r);
    if (nothing(t))
        return;
    Instance &i = append(0);
    set4(i.rect, t.x, t.y, t.w, t.h);
    set_color(i.color_top, top);
    set_color(i.color_bottom, bottom);
    set4(i.params, radius * transform_.scale, 0.0f, 0.0f, static_cast<float>(Shape::rounded_rect));
}

void DrawList::gradient_rect_h(const Rect &r, float radius, Color left, Color right)
{
    if (nothing(apply(r)))
        return;
    gradient_rect(r, radius, left, right);
    instances_.back().extra[1] = 1.0f; // the shader blends along x instead of y
}

void DrawList::chamfer_rect(const Rect &r, float cut, Color fill, float border, Color border_color)
{
    const Rect t = apply(r);
    if (nothing(t))
        return;
    Instance &i = append(0);
    set4(i.rect, t.x, t.y, t.w, t.h);
    set_color(i.color_top, fill);
    set_color(i.color_bottom, fill);
    set_color(i.border_color, border_color);
    set4(i.params, cut * transform_.scale, border * transform_.scale, 0.0f,
         static_cast<float>(Shape::chamfer));
}

void DrawList::rotated_rect(const Rect &r, float radius, float angle, Color fill)
{
    if (nothing(apply(r)))
        return;
    gradient_rect(r, radius, fill, fill);
    instances_.back().extra[0] = angle;
}

void DrawList::glow(const Rect &r, float radius, float spread, Color color)
{
    shadow(r, radius, spread, color);
}

void DrawList::arc(float cx, float cy, float radius, float thickness, float start, float sweep,
                   Color color, bool round_caps)
{
    if (sweep <= 0.0f || thickness <= 0.0f)
        return;
    Instance &i = append(0);
    const Rect t = apply({cx - radius, cy - radius, radius * 2.0f, radius * 2.0f});
    set4(i.rect, t.x, t.y, t.w, t.h);
    set_color(i.color_top, color);
    set_color(i.color_bottom, color);
    set4(i.params, start, thickness * transform_.scale, 0.0f, static_cast<float>(Shape::arc));
    set4(i.extra, std::min(sweep, 6.2831853f), round_caps ? 0.0f : 1.0f, 0.0f, 0.0f);
}

void DrawList::glass(std::uint32_t texture, const Rect &r, float radius, Color tint)
{
    // The glass texture holds the whole virtual canvas, bottom row first.
    const Rect t = apply(r);
    const Rect uv{t.x / kVirtualWidth, 1.0f - t.y / kVirtualHeight, t.w / kVirtualWidth,
                  -t.h / kVirtualHeight};
    Instance &i = append(texture);
    set4(i.rect, t.x, t.y, t.w, t.h);
    set_color(i.color_top, tint);
    set_color(i.color_bottom, tint);
    set4(i.params, radius * transform_.scale, 0.0f, 0.0f, static_cast<float>(Shape::image));
    set4(i.extra, uv.x, uv.y, uv.x + uv.w, uv.y + uv.h);
}

void DrawList::bordered_rect(const Rect &r, float radius, Color fill, float border,
                             Color border_color)
{
    const Rect t = apply(r);
    if (nothing(t))
        return;
    Instance &i = append(0);
    set4(i.rect, t.x, t.y, t.w, t.h);
    set_color(i.color_top, fill);
    set_color(i.color_bottom, fill);
    set_color(i.border_color, border_color);
    set4(i.params, radius * transform_.scale, border * transform_.scale, 0.0f,
         static_cast<float>(Shape::rounded_rect));
}

void DrawList::shadow(const Rect &r, float radius, float softness, Color color)
{
    Instance &i = append(0);
    const Rect t = apply(r);
    set4(i.rect, t.x, t.y, t.w, t.h);
    set_color(i.color_top, color);
    set_color(i.color_bottom, color);
    set4(i.params, radius * transform_.scale, 0.0f, std::max(0.5f, softness * transform_.scale),
         static_cast<float>(Shape::shadow));
}

void DrawList::circle(float cx, float cy, float radius, Color fill)
{
    rounded_rect({cx - radius, cy - radius, radius * 2.0f, radius * 2.0f}, radius, fill);
}

void DrawList::ring(float cx, float cy, float radius, float thickness, Color color)
{
    bordered_rect({cx - radius, cy - radius, radius * 2.0f, radius * 2.0f}, radius,
                  Color{color.r, color.g, color.b, 0.0f}, thickness, color);
}

void DrawList::line(float x1, float y1, float x2, float y2, float thickness, Color color)
{
    Instance &i = append(0);
    const float half = thickness * 0.5f;
    const Rect bounds{std::min(x1, x2) - half, std::min(y1, y2) - half,
                      std::fabs(x2 - x1) + thickness, std::fabs(y2 - y1) + thickness};
    const Rect t = apply(bounds);
    set4(i.rect, t.x, t.y, t.w, t.h);
    set_color(i.color_top, color);
    set_color(i.color_bottom, color);
    set4(i.params, 0.0f, thickness * transform_.scale, 0.0f, static_cast<float>(Shape::capsule));
    set4(i.extra, apply_x(x1), apply_y(y1), apply_x(x2), apply_y(y2));
}

void DrawList::triangle(const Rect &r, Color fill, float outline, float angle)
{
    const Rect t = apply(r);
    if (nothing(t))
        return;
    Instance &i = append(0);
    set4(i.rect, t.x, t.y, t.w, t.h);
    set_color(i.color_top, fill);
    set_color(i.color_bottom, fill);
    set4(i.params, 0.0f, outline * transform_.scale, 0.0f, static_cast<float>(Shape::triangle));
    i.extra[0] = angle;
}

void DrawList::image_gradient(std::uint32_t texture, const Rect &r, const Rect &uv, Color top,
                              Color bottom, float radius)
{
    image(texture, r, uv, top, radius);
    set_color(instances_.back().color_bottom, bottom);
}

void DrawList::star(float cx, float cy, float radius, Color fill, float outline)
{
    const Rect t = apply({cx - radius, cy - radius, radius * 2.0f, radius * 2.0f});
    if (nothing(t))
        return;
    Instance &i = append(0);
    set4(i.rect, t.x, t.y, t.w, t.h);
    set_color(i.color_top, fill);
    set_color(i.color_bottom, fill);
    set4(i.params, 0.0f, outline * transform_.scale, 0.0f, static_cast<float>(Shape::star));
}

void DrawList::image(std::uint32_t texture, const Rect &r, const Rect &uv, Color tint, float radius)
{
    Instance &i = append(texture);
    const Rect t = apply(r);
    set4(i.rect, t.x, t.y, t.w, t.h);
    set_color(i.color_top, tint);
    set_color(i.color_bottom, tint);
    set4(i.params, radius * transform_.scale, 0.0f, 0.0f, static_cast<float>(Shape::image));
    set4(i.extra, uv.x, uv.y, uv.x + uv.w, uv.y + uv.h);
}

void DrawList::quad(std::uint32_t texture, const Point (&corners)[4], const Rect &uv, Color top,
                    Color bottom, Point round)
{
    Instance &i = append(texture);
    // The corners ride in the rectangle and border slots, which a quad has
    // no other use for; the shader finds each corner's depth from them.
    set4(i.rect, apply_x(corners[0].x), apply_y(corners[0].y), apply_x(corners[1].x),
         apply_y(corners[1].y));
    set4(i.border_color, apply_x(corners[2].x), apply_y(corners[2].y), apply_x(corners[3].x),
         apply_y(corners[3].y));
    set_color(i.color_top, top);
    set_color(i.color_bottom, bottom);
    set4(i.params, texture != 0 ? 1.0f : 0.0f, std::clamp(round.x, 0.0f, 0.5f),
         std::clamp(round.y, 0.0f, 0.5f), static_cast<float>(Shape::quad));
    set4(i.extra, uv.x, uv.y, uv.x + uv.w, uv.y + uv.h);
}

float DrawList::text(const Font &font, std::uint32_t font_texture, std::string_view text, float x,
                     float baseline, float size, Color color, Align align, float tracking)
{
    glyph_scratch_.clear();
    const float width = font.layout(text, x, baseline, size, align, glyph_scratch_, tracking);
    // A font handle names a slot the shader samples by itself: such glyphs
    // join the current run. Any other texture is bound per run, as images are.
    // A glyph from a fallback face brings that face's atlas and spread.
    const auto lay = [&](Color ink, float halo)
    {
        for (const GlyphQuad &q : glyph_scratch_)
        {
            const std::uint32_t texture = q.texture != 0 ? q.texture : font_texture;
            const bool slotted = is_font_handle(texture);
            const float slot = slotted ? static_cast<float>(texture & 0xfu) : 0.0f;
            Instance &i = append(slotted ? 0u : texture);
            const Rect t = apply({q.x0, q.y0, q.x1 - q.x0, q.y1 - q.y0});
            set4(i.rect, t.x, t.y, t.w, t.h);
            set_color(i.color_top, ink);
            set_color(i.color_bottom, ink);
            set4(i.params, q.range * transform_.scale, halo, slot,
                 static_cast<float>(Shape::glyph));
            set4(i.extra, q.u0, q.v0, q.u1, q.v1);
        }
    };
    // All of the halo first: a letter's own would lie on the letter before it.
    // It fades with its text, though not before a quiet ink is half gone.
    if (halo_.a > 0.0f)
        lay(halo_.with_alpha(std::min(1.0f, 2.0f * color.a)), 1.0f);
    if (keep_text_)
    {
        kept_text_.emplace_back(text);
        kept_text_at_.push_back(on_screen(x, baseline));
        kept_text_glyphs_.push_back({static_cast<std::uint32_t>(instances_.size()),
                                     static_cast<std::uint32_t>(glyph_scratch_.size())});
    }
    lay(color, 0.0f);
    return width;
}

void DrawList::push_clip(const Rect &r)
{
    const Rect transformed = apply(r);
    const std::size_t outside = under_.empty() ? 0 : under_.back().clips;
    clips_.push_back(clips_.size() <= outside ? transformed
                                              : intersect(clips_.back(), transformed));
    clip_changed();
}

void DrawList::pop_clip()
{
    // On a plane only the clips pushed there.
    if (clips_.size() <= (under_.empty() ? 0 : under_.back().clips))
        return;
    clips_.pop_back();
    clip_changed();
}

void DrawList::clip_changed()
{
    const std::size_t outside = under_.empty() ? 0 : under_.back().clips;
    const bool any = clips_.size() > outside;
    const Rect clip = any ? clips_.back() : Rect{};
    if (place_.plane != 0)
    {
        place_.cut = any;
        place_.inside = clip;
        return;
    }
    place_.clipped = any;
    place_.clip = clip;
}

void DrawList::push_plane(const Rect &flat, const Point (&corners)[4])
{
    const Point put[4] = {
        on_screen(corners[0].x, corners[0].y), on_screen(corners[1].x, corners[1].y),
        on_screen(corners[2].x, corners[2].y), on_screen(corners[3].x, corners[3].y)};
    under_.push_back({place_, transform_, clips_.size(), transforms_.size()});
    planes_.push_back(Plane::of(flat, put));
    place_.plane = static_cast<std::uint32_t>(planes_.size());
    place_.cut = false;
    place_.inside = Rect{};
    transform_ = Transform{};
}

void DrawList::pop_plane()
{
    if (under_.empty())
        return;
    const Under &under = under_.back();
    place_ = under.place;
    transform_ = under.transform;
    clips_.resize(under.clips);
    transforms_.resize(under.transforms);
    under_.pop_back();
}

void DrawList::push_transform(float scale, float origin_x, float origin_y, float dx, float dy)
{
    transforms_.push_back(transform_);
    // New local mapping: p -> origin + (p - origin) * scale + d, then the parent.
    const float local_dx = origin_x - origin_x * scale + dx;
    const float local_dy = origin_y - origin_y * scale + dy;
    Transform next;
    next.scale = transform_.scale * scale;
    next.dx = transform_.dx + transform_.scale * local_dx;
    next.dy = transform_.dy + transform_.scale * local_dy;
    transform_ = next;
}

void DrawList::pop_transform()
{
    // On a plane only the transforms pushed there.
    if (transforms_.size() > (under_.empty() ? 0 : under_.back().transforms))
    {
        transform_ = transforms_.back();
        transforms_.pop_back();
    }
}

void DrawList::push_opacity(float opacity)
{
    opacities_.push_back(opacity_);
    opacity_ *= std::clamp(opacity, 0.0f, 1.0f);
}

void DrawList::pop_opacity()
{
    if (!opacities_.empty())
    {
        opacity_ = opacities_.back();
        opacities_.pop_back();
    }
}

void DrawList::push_light(float light)
{
    lights_.push_back(light_);
    light_ *= std::clamp(light, 0.0f, 1.0f);
}

void DrawList::pop_light()
{
    if (!lights_.empty())
    {
        light_ = lights_.back();
        lights_.pop_back();
    }
}

void DrawList::push_text_halo(Color color)
{
    halos_.push_back(halo_);
    halo_ = color;
}

void DrawList::pop_text_halo()
{
    if (!halos_.empty())
    {
        halo_ = halos_.back();
        halos_.pop_back();
    }
}

Viewport fit_viewport(int surface_width, int surface_height, float virtual_width,
                      float virtual_height)
{
    Viewport viewport;
    const float sx = static_cast<float>(surface_width) / virtual_width;
    const float sy = static_cast<float>(surface_height) / virtual_height;
    viewport.scale = std::min(sx, sy);
    viewport.offset_x = (static_cast<float>(surface_width) - virtual_width * viewport.scale) * 0.5f;
    viewport.offset_y =
        (static_cast<float>(surface_height) - virtual_height * viewport.scale) * 0.5f;
    return viewport;
}

} // namespace hui::gfx
