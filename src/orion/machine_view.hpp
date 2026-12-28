// ORION Media Center - Machine view: where things in front of a photographed machine are on screen.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
//   const orion::MachineCamera camera(picture.view, 0.7f, {120.0f, 80.0f});
//   const orion::Pose lies = orion::between(in_its_case, in_the_slot, 0.4f);
//   gfx::Point corners[4];
//   camera.corners(lies, 120.0f, 120.0f, corners);     // a disc, in millimetres
//   list.push_plane({0.0f, 0.0f, 600.0f, 600.0f}, corners);

#pragma once

#include "gfx/draw_list.hpp"

namespace hui::orion
{

// A point or a direction in a machine's own space, in millimetres: x to its
// right, y to its back, z up.
struct Vec3
{
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

constexpr Vec3 operator+(const Vec3 &a, const Vec3 &b)
{
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
constexpr Vec3 operator-(const Vec3 &a, const Vec3 &b)
{
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
constexpr Vec3 operator*(const Vec3 &a, float by)
{
    return {a.x * by, a.y * by, a.z * by};
}
constexpr float dot(const Vec3 &a, const Vec3 &b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
constexpr Vec3 cross(const Vec3 &a, const Vec3 &b)
{
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

// How something flat lies in space: its middle, and which way its right side
// and its top point as its face is read (both one long, at right angles).
struct Pose
{
    Vec3 middle;
    Vec3 right{1.0f, 0.0f, 0.0f};
    Vec3 up{0.0f, 0.0f, 1.0f};

    // Where its face looks.
    Vec3 face() const
    {
        return cross(right, up);
    }
};
// Part of the way from one to the other: it moves straight and turns the
// shorter way round.
Pose between(const Pose &from, const Pose &to, float t);

// Where the camera stood that photographed a machine.
struct MachineView
{
    float yaw = 0.0f;      // degrees round to the machine's right
    float pitch = 0.0f;    // degrees above it
    float away = 1000.0f;  // millimetres from what it looks at
    float focal = 5000.0f; // in pixels of the photograph
    Vec3 look;
    gfx::Point middle; // where what it looks at is in the photograph
};

// That camera, once the photograph is on the screen: enlarged by `scale`,
// with its top left corner at `at`.
class MachineCamera
{
  public:
    MachineCamera(const MachineView &view, float scale, const gfx::Point &at);

    // Where a point is on the screen.
    gfx::Point see(const Vec3 &p) const;
    // How many pixels of the screen a millimetre has there.
    float pixels(const Vec3 &p) const;
    // What lies upright and flat to the screen about this point of it, so
    // near that a millimetre of it has this many pixels.
    Pose flat(const gfx::Point &at, float pixels) const;
    // The corners on the screen of something this wide and tall, clockwise
    // from its top left.
    void corners(const Pose &pose, float width, float height, gfx::Point (&out)[4]) const;
    // Where the plane through `on` that looks along `face` is hit by the ray
    // to this point of the screen.
    Vec3 on_plane(const gfx::Point &at, const Vec3 &on, const Vec3 &face) const;
    const Vec3 &eye() const
    {
        return eye_;
    }

  private:
    Vec3 eye_;
    Vec3 right_;
    Vec3 up_;
    Vec3 ahead_;
    float focal_ = 1.0f;
    gfx::Point middle_;
};

// What an edge of the machine hides from the eye: everything past the plane
// through the eye and that edge.
struct Cover
{
    Vec3 past; // the way things disappear, across the plane
    float at = 0.0f;

    // The edge runs through `a` along `edge`; what goes in along `into`
    // disappears behind it.
    static Cover behind(const Vec3 &eye, const Vec3 &a, const Vec3 &edge, const Vec3 &into);
    // What is below this height.
    static Cover below(float z);
    // How much further along `into` a point can go before it is hidden;
    // negative for one that is.
    float room(const Vec3 &p, const Vec3 &into) const;
};

} // namespace hui::orion
