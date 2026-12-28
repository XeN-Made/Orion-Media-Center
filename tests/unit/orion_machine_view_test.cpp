// ORION Media Center - Tests: where things in front of a photographed machine are on screen.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/machine_view.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>

namespace hui
{
namespace
{

using gfx::Point;
using orion::Cover;
using orion::MachineCamera;
using orion::MachineView;
using orion::Pose;
using orion::Vec3;

// Where the camera stands for most of them: before the machine, a little to
// its right and above it.
MachineView view_of()
{
    MachineView view;
    view.yaw = 34.0f;
    view.pitch = 33.0f;
    view.away = 1250.0f;
    view.focal = 5400.0f;
    view.look = {4.0f, -4.0f, 18.0f};
    view.middle = {910.0f, 960.0f};
    return view;
}

void expect_at(const Point &point, float x, float y, float close = 0.05f)
{
    EXPECT_NEAR(point.x, x, close);
    EXPECT_NEAR(point.y, y, close);
}

void expect_same(const Vec3 &a, const Vec3 &b, float close = 0.02f)
{
    EXPECT_NEAR(a.x, b.x, close);
    EXPECT_NEAR(a.y, b.y, close);
    EXPECT_NEAR(a.z, b.z, close);
}

float length(const Vec3 &v)
{
    return std::sqrt(dot(v, v));
}

TEST(MachineView, SeesTheMachineAsItsPhotographShowsIt)
{
    const MachineView view = view_of();
    const MachineCamera camera(view, 1.0f, {});
    expect_at(camera.see(view.look), 910.0f, 960.0f);
    // To its right is right, up is up, and its front is nearer than its back.
    EXPECT_GT(camera.see(view.look + Vec3{10.0f, 0.0f, 0.0f}).x, 911.0f);
    EXPECT_LT(camera.see(view.look + Vec3{0.0f, 0.0f, 10.0f}).y, 959.0f);
    EXPECT_GT(camera.pixels({0.0f, -100.0f, 0.0f}), camera.pixels({0.0f, 100.0f, 0.0f}) * 1.05f);
    EXPECT_NEAR(camera.pixels(view.look), 5400.0f / 1250.0f, 0.01f);
    // The photograph smaller, and elsewhere.
    const MachineCamera half(view, 0.5f, {100.0f, 50.0f});
    expect_at(half.see(view.look), 100.0f + 455.0f, 50.0f + 480.0f);
    const Vec3 corner{120.0f, -90.0f, 40.0f};
    const Point there = camera.see(corner);
    expect_at(half.see(corner), 100.0f + there.x * 0.5f, 50.0f + there.y * 0.5f);
}

// What comes out of a case is flat on the screen before it turns to the
// machine: upright, its face to the eye, as large as it was.
TEST(MachineView, WhatLiesFlatIsAnUprightRectangle)
{
    const MachineCamera camera(view_of(), 0.6f, {300.0f, 20.0f});
    const Pose pose = camera.flat({700.0f, 470.0f}, 2.5f);
    expect_at(camera.see(pose.middle), 700.0f, 470.0f);
    EXPECT_NEAR(camera.pixels(pose.middle), 2.5f, 0.001f);
    Point corners[4];
    camera.corners(pose, 120.0f, 80.0f, corners);
    expect_at(corners[0], 550.0f, 370.0f);
    expect_at(corners[1], 850.0f, 370.0f);
    expect_at(corners[2], 850.0f, 570.0f);
    expect_at(corners[3], 550.0f, 570.0f);
    EXPECT_GT(dot(pose.face(), camera.eye() - pose.middle), 0.0f);
}

TEST(MachineView, FindsAPointOfAPlaneAgainFromTheScreen)
{
    const MachineCamera camera(view_of(), 0.7f, {120.0f, -40.0f});
    const Vec3 seat{10.0f, -30.0f, 44.0f};
    struct Lies
    {
        Vec3 face;
        Vec3 along;
        Vec3 across;
    };
    for (const Lies &plane : {Lies{{0.0f, 0.0f, 1.0f}, {1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}},
                              Lies{{0.0f, -1.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}},
                              Lies{{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}}})
    {
        for (const Point &by : {Point{0.0f, 0.0f}, Point{80.0f, 35.0f}, Point{-60.0f, 90.0f}})
        {
            const Vec3 p = seat + plane.along * by.x + plane.across * by.y;
            expect_same(camera.on_plane(camera.see(p), seat, plane.face), p, 0.05f);
        }
    }
}

// A disc turns over on its way without losing its shape, the shorter way
// round, and ends exactly where it goes in.
TEST(MachineView, TurnsFromOnePoseToAnother)
{
    const Pose flat{{0.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
    const Pose lying{{60.0f, -20.0f, 40.0f}, {1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}};
    const Pose sideways{{10.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
    const Pose behind{{0.0f, 9.0f, 0.0f}, {-1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
    const Pose upside{{0.0f, 9.0f, 0.0f}, {-1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -1.0f}};
    for (const Pose &to : {lying, sideways, behind, upside})
    {
        expect_same(between(flat, to, 0.0f).right, flat.right);
        expect_same(between(flat, to, 0.0f).middle, flat.middle);
        expect_same(between(flat, to, 1.0f).up, to.up);
        expect_same(between(flat, to, 1.0f).middle, to.middle);
        float turned = 0.0f;
        for (int i = 1; i < 20; ++i)
        {
            const Pose now = between(flat, to, static_cast<float>(i) / 20.0f);
            EXPECT_NEAR(length(now.right), 1.0f, 1e-3f);
            EXPECT_NEAR(length(now.up), 1.0f, 1e-3f);
            EXPECT_NEAR(dot(now.right, now.up), 0.0f, 1e-3f);
            // Straight there, and further round with every step.
            expect_same(now.middle, to.middle * (static_cast<float>(i) / 20.0f));
            const float cosine = (dot(now.right, flat.right) + dot(now.up, flat.up) +
                                  dot(now.face(), flat.face()) - 1.0f) *
                                 0.5f;
            const float angle = std::acos(std::clamp(cosine, -1.0f, 1.0f));
            EXPECT_GT(angle, turned);
            turned = angle;
        }
        EXPECT_LT(turned, 3.1416f);
    }
    // Half of a quarter turn.
    const Pose half = between(flat, sideways, 0.5f);
    expect_same(half.right, {0.7071f, 0.7071f, 0.0f});
    expect_same(half.up, {0.0f, 0.0f, 1.0f});
    // The shorter way round: from a hundred degrees to the left to a hundred
    // to the right it turns its back, not its face.
    const auto turned_by = [](float degrees)
    {
        const float a = degrees * 3.14159265f / 180.0f;
        return Pose{{}, {std::cos(a), std::sin(a), 0.0f}, {0.0f, 0.0f, 1.0f}};
    };
    const Pose round = between(turned_by(100.0f), turned_by(-100.0f), 0.5f);
    expect_same(round.right, {-1.0f, 0.0f, 0.0f});
    expect_same(round.up, {0.0f, 0.0f, 1.0f});
    // And where the two poses are nearly half a turn each to its own side.
    const Pose right_of_it = between(turned_by(-80.0f), turned_by(-100.0f), 0.5f);
    expect_same(right_of_it.right, {0.0f, -1.0f, 0.0f});
    expect_same(right_of_it.up, {0.0f, 0.0f, 1.0f});
    // The same way it faces already: it only moves.
    Pose there = flat;
    there.middle = {5.0f, 6.0f, 7.0f};
    expect_same(between(flat, there, 0.5f).right, flat.right);
}

// What goes into a slot is hidden from the point on where the eye sees it
// pass the slot's edge.
TEST(MachineView, AnEdgeHidesWhatIsPastIt)
{
    const MachineCamera camera(view_of(), 1.0f, {});
    const Vec3 left{-60.0f, -110.0f, 30.0f};
    const Vec3 right{60.0f, -110.0f, 30.0f};
    const Vec3 into{0.0f, 1.0f, 0.0f};
    const Cover front = Cover::behind(camera.eye(), left, right - left, into);
    EXPECT_NEAR(front.room(left, into), 0.0f, 0.01f);
    EXPECT_NEAR(front.room(right, into), 0.0f, 0.01f);
    EXPECT_GT(front.room({0.0f, -150.0f, 30.0f}, into), 39.0f);
    EXPECT_LT(front.room({0.0f, -60.0f, 30.0f}, into), -49.0f);
    // So far on its edge comes up to the slot's on the screen, whatever its
    // height: it is what the eye sees, not what is above what.
    const Point a = camera.see(left);
    const Point b = camera.see(right);
    for (const Vec3 &p : {Vec3{0.0f, -150.0f, 36.0f}, Vec3{-30.0f, -140.0f, 24.0f}})
    {
        const Point at = camera.see(p + into * front.room(p, into));
        const float across = (b.x - a.x) * (at.y - a.y) - (b.y - a.y) * (at.x - a.x);
        EXPECT_NEAR(across / std::hypot(b.x - a.x, b.y - a.y), 0.0f, 0.05f);
    }
    // Named from its other end it hides the same.
    const Cover turned = Cover::behind(camera.eye(), right, left - right, into);
    EXPECT_NEAR(turned.room({0.0f, -150.0f, 30.0f}, into), front.room({0.0f, -150.0f, 30.0f}, into),
                0.01f);
    // Along itself nothing ever gets behind it.
    EXPECT_GT(front.room({0.0f, -150.0f, 30.0f}, {1.0f, 0.0f, 0.0f}), 1e5f);

    // The bottom of a way in that opens upward.
    const Cover floor = Cover::below(20.0f);
    const Vec3 down{0.0f, 0.0f, -1.0f};
    EXPECT_NEAR(floor.room({5.0f, 5.0f, 50.0f}, down), 30.0f, 1e-3f);
    EXPECT_NEAR(floor.room({5.0f, 5.0f, 5.0f}, down), -15.0f, 1e-3f);
}

} // namespace
} // namespace hui
