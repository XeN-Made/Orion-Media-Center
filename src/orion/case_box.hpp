// ORION Media Center - Case box: where the parts of a game's case land on screen as it turns.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
//   orion::CaseBox box;
//   box.cx = art.cx();                     // the line it turns about
//   box.depth = 30.0f;
//   box.turn(-0.4f);                       // its opening side comes nearer
//   box.front(list, art, texture, uv, white, white);

#pragma once

#include "gfx/draw_list.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace hui::orion
{

// Whether four corners on screen go round clockwise: a face turned toward
// the eye (y grows downward).
inline bool facing(const gfx::Point (&c)[4])
{
    float area = 0.0f;
    for (int i = 0; i < 4; ++i)
    {
        const gfx::Point &a = c[i];
        const gfx::Point &b = c[(i + 1) % 4];
        area += a.x * b.y - b.x * a.y;
    }
    return area > 2.0f;
}

// A case as a box, seen by an eye in front of the screen: its front lies on
// the screen until it is turned about an upright line, its depth goes into
// the screen. A lid is a box with no depth, turned about its hinge.
struct CaseBox
{
    float cx = 0.0f; // the line it turns about: the middle of its front, a lid's hinge
    float depth = 0.0f;
    float cos_yaw = 1.0f;
    float sin_yaw = 0.0f;
    float eye = 1500.0f; // the eye's distance from the screen, and what it looks at
    gfx::Point middle{gfx::kVirtualWidth * 0.5f, gfx::kVirtualHeight * 0.5f};

    // Positive turns its front toward the right: its left side comes nearer.
    void turn(float yaw)
    {
        cos_yaw = std::cos(yaw);
        sin_yaw = std::sin(yaw);
    }
    // Where a point of the box lands on screen: x and y as on the unturned
    // front, z how far behind the front.
    gfx::Point at(float x, float y, float z = 0.0f) const
    {
        const float dx = x - cx;
        const float dz = z - depth * 0.5f;
        const float rx = dx * cos_yaw - dz * sin_yaw;
        const float rz = dx * sin_yaw + dz * cos_yaw + depth * 0.5f;
        const float scale = eye / (eye + rz);
        return {middle.x + (cx + rx - middle.x) * scale, middle.y + (y - middle.y) * scale};
    }
    // How low the unturned front has to end for the box's nearest corner to
    // land at `bottom`: what comes closer also moves away from the middle of
    // the view.
    float foot_for(float bottom, float width) const
    {
        const float nearer =
            width * 0.5f * std::fabs(sin_yaw) - depth * 0.5f * (1.0f - std::fabs(cos_yaw));
        return middle.y + (bottom - middle.y) * (eye - nearer) / eye;
    }
    // A rectangle of the front as the screen shows it.
    void front(gfx::DrawList &list, const gfx::Rect &r, std::uint32_t texture, const gfx::Rect &uv,
               gfx::Color top, gfx::Color bottom, gfx::Point round = {}) const
    {
        const gfx::Point corners[4] = {at(r.x, r.y), at(r.x + r.w, r.y), at(r.x + r.w, r.y + r.h),
                                       at(r.x, r.y + r.h)};
        list.quad(texture, corners, uv, top, bottom, round);
    }
    void front(gfx::DrawList &list, const gfx::Rect &r, gfx::Color top, gfx::Color bottom,
               gfx::Point round = {}) const
    {
        front(list, r, 0u, gfx::kFullUv, top, bottom, round);
    }
    // The same rectangle seen from behind: a lid's inside, once it is past
    // the upright.
    void behind(gfx::DrawList &list, const gfx::Rect &r, gfx::Color top, gfx::Color bottom,
                gfx::Point round = {}) const
    {
        const gfx::Point corners[4] = {at(r.x + r.w, r.y), at(r.x, r.y), at(r.x, r.y + r.h),
                                       at(r.x + r.w, r.y + r.h)};
        list.quad(0u, corners, gfx::kFullUv, top, bottom, round);
    }
    // Part of a side (x on the front's left or right edge) between two
    // depths and two heights, wound so that it faces out.
    void side(gfx::DrawList &list, float x, bool left, float z0, float z1, float y0, float y1,
              std::uint32_t texture, const gfx::Rect &uv, gfx::Color top, gfx::Color bottom) const
    {
        const float z_near = left ? z1 : z0;
        const float z_far = left ? z0 : z1;
        const gfx::Point corners[4] = {at(x, y0, z_near), at(x, y0, z_far), at(x, y1, z_far),
                                       at(x, y1, z_near)};
        list.quad(texture, corners, uv, top, bottom);
    }
    // How much a length on the front near (x, y) is drawn larger or smaller
    // (z: on its back, say).
    float scale_at(float x, float y, float z = 0.0f) const
    {
        return (at(x, y + 50.0f, z).y - at(x, y - 50.0f, z).y) / 100.0f;
    }
    // Moves the flat drawing that follows so that (x, y) lands where the
    // front shows it, at that point's size (times `fit`): text and marks,
    // which stay upright rather than turn with the case.
    void push_at(gfx::DrawList &list, float x, float y, float z = 0.0f, float fit = 1.0f) const
    {
        const gfx::Point to = at(x, y, z);
        list.push_transform(scale_at(x, y, z) * fit, x, y, to.x - x, to.y - y);
    }
    // How long the stretch of the front from (x, y) to x2 is for such marks:
    // a turned front is seen narrower, and they are not.
    float room(float x, float x2, float y, float z = 0.0f) const
    {
        return std::fabs(at(x2, y, z).x - at(x, y, z).x) / scale_at(x, y, z);
    }
    // They are level too, and a turned front's edges slant. Between which two
    // heights such a mark lies inside a band across the front all along: it
    // begins `from` after the band's end at band.x and stops `to` after it,
    // in lengths as push_at(band.x, band.cy()) draws them.
    struct Strip
    {
        float top = 0.0f;
        float bottom = 0.0f;
    };
    Strip level(const gfx::Rect &band, float from, float to, float z = 0.0f) const
    {
        const gfx::Point start = at(band.x, band.cy(), z);
        const float scale = scale_at(band.x, band.cy(), z);
        const auto edge = [&](float y, float along)
        {
            const gfx::Point one = at(band.x, y, z);
            const gfx::Point other = at(band.x + band.w, y, z);
            const float seen = other.x - one.x; // nothing, where it stands on edge
            const float part =
                std::fabs(seen) < 0.01f ? 0.0f : (start.x + along * scale - one.x) / seen;
            return band.cy() + (one.y + (other.y - one.y) * part - start.y) / scale;
        };
        return {std::max(edge(band.y, from), edge(band.y, to)),
                std::min(edge(band.y + band.h, from), edge(band.y + band.h, to))};
    }
    // How clearly such marks are read: they fade as the side they are on
    // turns away from the eye, before they would hang over its edges.
    float legible() const
    {
        const float seen = (std::fabs(cos_yaw) - 0.3f) / 0.25f;
        return seen < 0.0f ? 0.0f : seen > 1.0f ? 1.0f : seen;
    }
};

} // namespace hui::orion
