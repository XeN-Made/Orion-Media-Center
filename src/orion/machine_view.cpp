// ORION Media Center - Machine view: where things in front of a photographed machine are on screen.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/machine_view.hpp"

#include <algorithm>
#include <cmath>

namespace hui::orion
{

namespace
{

constexpr float kDegree = 3.14159265f / 180.0f;

Vec3 unit(const Vec3 &v)
{
    const float length = std::sqrt(dot(v, v));
    return length > 1e-6f ? v * (1.0f / length) : Vec3{0.0f, 0.0f, 1.0f};
}

// A turn as a quaternion: half way round is a point like any other there,
// where an axis and an angle have no answer.
struct Turn
{
    float w = 1.0f;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

// The turn that brings x to `right`, y to `up` and z to where they face.
Turn turn_of(const Pose &pose)
{
    const Vec3 a = pose.right;
    const Vec3 b = pose.up;
    const Vec3 c = pose.face();
    // Of the four ways to work it out, the one that divides by the largest.
    Turn q;
    const float trace = a.x + b.y + c.z;
    if (trace > 0.0f)
    {
        const float s = 2.0f * std::sqrt(trace + 1.0f);
        q = {0.25f * s, (b.z - c.y) / s, (c.x - a.z) / s, (a.y - b.x) / s};
    }
    else if (a.x > b.y && a.x > c.z)
    {
        const float s = 2.0f * std::sqrt(std::max(1.0f + a.x - b.y - c.z, 1e-6f));
        q = {(b.z - c.y) / s, 0.25f * s, (b.x + a.y) / s, (c.x + a.z) / s};
    }
    else if (b.y > c.z)
    {
        const float s = 2.0f * std::sqrt(std::max(1.0f + b.y - a.x - c.z, 1e-6f));
        q = {(c.x - a.z) / s, (b.x + a.y) / s, 0.25f * s, (c.y + b.z) / s};
    }
    else
    {
        const float s = 2.0f * std::sqrt(std::max(1.0f + c.z - a.x - b.y, 1e-6f));
        q = {(a.y - b.x) / s, (c.x + a.z) / s, (c.y + b.z) / s, 0.25f * s};
    }
    return q;
}

} // namespace

Pose between(const Pose &from, const Pose &to, float t)
{
    if (t <= 0.0f)
        return from;
    if (t >= 1.0f)
        return to;
    const Turn a = turn_of(from);
    Turn b = turn_of(to);
    float close = a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z;
    if (close < 0.0f) // the same turn, reached the longer way round
    {
        b = {-b.w, -b.x, -b.y, -b.z};
        close = -close;
    }
    float of_a = 1.0f - t;
    float of_b = t;
    if (close < 0.9995f)
    {
        const float angle = std::acos(close);
        const float whole = std::sin(angle);
        of_a = std::sin((1.0f - t) * angle) / whole;
        of_b = std::sin(t * angle) / whole;
    }
    Turn q{a.w * of_a + b.w * of_b, a.x * of_a + b.x * of_b, a.y * of_a + b.y * of_b,
           a.z * of_a + b.z * of_b};
    const float length = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
    q = {q.w / length, q.x / length, q.y / length, q.z / length};
    Pose pose;
    pose.middle = from.middle + (to.middle - from.middle) * t;
    pose.right = {1.0f - 2.0f * (q.y * q.y + q.z * q.z), 2.0f * (q.x * q.y + q.w * q.z),
                  2.0f * (q.x * q.z - q.w * q.y)};
    pose.up = {2.0f * (q.x * q.y - q.w * q.z), 1.0f - 2.0f * (q.x * q.x + q.z * q.z),
               2.0f * (q.y * q.z + q.w * q.x)};
    return pose;
}

MachineCamera::MachineCamera(const MachineView &view, float scale, const gfx::Point &at)
{
    const float yaw = view.yaw * kDegree;
    const float pitch = view.pitch * kDegree;
    const Vec3 out{std::sin(yaw) * std::cos(pitch), -std::cos(yaw) * std::cos(pitch),
                   std::sin(pitch)};
    eye_ = view.look + out * view.away;
    ahead_ = out * -1.0f;
    right_ = {std::cos(yaw), std::sin(yaw), 0.0f};
    up_ = cross(right_, ahead_);
    focal_ = view.focal * scale;
    middle_ = {view.middle.x * scale + at.x, view.middle.y * scale + at.y};
}

gfx::Point MachineCamera::see(const Vec3 &p) const
{
    const Vec3 v = p - eye_;
    const float per = focal_ / std::max(dot(v, ahead_), 1.0f);
    return {middle_.x + dot(v, right_) * per, middle_.y - dot(v, up_) * per};
}

float MachineCamera::pixels(const Vec3 &p) const
{
    return focal_ / std::max(dot(p - eye_, ahead_), 1.0f);
}

Pose MachineCamera::flat(const gfx::Point &at, float pixels) const
{
    const float per = 1.0f / std::max(pixels, 1e-3f);
    Pose pose;
    pose.middle = eye_ + ahead_ * (focal_ * per) + right_ * ((at.x - middle_.x) * per) -
                  up_ * ((at.y - middle_.y) * per);
    pose.right = right_;
    pose.up = up_;
    return pose;
}

void MachineCamera::corners(const Pose &pose, float width, float height, gfx::Point (&out)[4]) const
{
    const Vec3 x = pose.right * (width * 0.5f);
    const Vec3 y = pose.up * (height * 0.5f);
    out[0] = see(pose.middle - x + y);
    out[1] = see(pose.middle + x + y);
    out[2] = see(pose.middle + x - y);
    out[3] = see(pose.middle - x - y);
}

Vec3 MachineCamera::on_plane(const gfx::Point &at, const Vec3 &on, const Vec3 &face) const
{
    const Vec3 ray =
        ahead_ + right_ * ((at.x - middle_.x) / focal_) - up_ * ((at.y - middle_.y) / focal_);
    const float toward = dot(ray, face);
    if (std::fabs(toward) < 1e-5f) // along the plane: it is hit nowhere
        return on;
    return eye_ + ray * (dot(on - eye_, face) / toward);
}

Cover Cover::behind(const Vec3 &eye, const Vec3 &a, const Vec3 &edge, const Vec3 &into)
{
    Cover cover;
    cover.past = unit(cross(edge, eye - a));
    if (dot(cover.past, into) < 0.0f)
        cover.past = cover.past * -1.0f;
    cover.at = dot(cover.past, eye);
    return cover;
}

Cover Cover::below(float z)
{
    Cover cover;
    cover.past = {0.0f, 0.0f, -1.0f};
    cover.at = -z;
    return cover;
}

float Cover::room(const Vec3 &p, const Vec3 &into) const
{
    const float along = dot(past, into);
    // Something that goes along the edge of what hides it is never hidden.
    return along > 1e-4f ? (at - dot(past, p)) / along : 1e6f;
}

} // namespace hui::orion
