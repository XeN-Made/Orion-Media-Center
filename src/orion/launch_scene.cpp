// ORION Media Center - The launch scene: a game's case opens and its disc or cartridge goes in.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/launch_scene.hpp"

#include "core/tween.hpp"

#include <algorithm>
#include <cmath>

namespace hui::orion
{

namespace
{

using gfx::Color;
using gfx::Point;
using gfx::Rect;

// The case stands left of the middle, the machine right of it.
constexpr float kCaseX = 700.0f;
constexpr float kCaseY = 470.0f;
constexpr float kMachineX = 1330.0f;
constexpr float kMachineY = 600.0f;
// When each part of it happens, in seconds: from, and for how long.
constexpr float kEnterFor = 0.3f;
constexpr float kOpenFrom = 0.3f;
constexpr float kOpenFor = 0.55f;
constexpr float kMachineFrom = 0.55f;
constexpr float kMachineFor = 0.5f;
constexpr float kLiftFrom = 0.85f;
constexpr float kLiftFor = 0.65f;
constexpr float kCaseGoesFrom = 1.0f;
constexpr float kCaseGoesFor = 0.4f;
constexpr float kInsertFrom = 1.55f;
constexpr float kInsertFor = 0.45f;
constexpr float kLightFrom = 2.0f;
constexpr float kLightFor = 0.3f;
constexpr float kDarkFor = 0.3f;
// A case opened to be looked at stops here: open, nothing lifted yet.
constexpr float kLookAt = kOpenFrom + kOpenFor;

const Color kBlack = Color::rgb(0x000000);
const Color kWhite = Color::rgb(0xffffff);
const Color kLight = Color::rgb(0x6dffa8);

float phase(float t, float from, float length)
{
    return tween::clamp01((t - from) / length);
}

bool has(std::string_view system, std::string_view part)
{
    return system.find(part) != std::string_view::npos;
}

// A rectangle as the four corners quad() takes.
void fill(gfx::DrawList &list, const Rect &r, Color top, Color bottom, Point round = {},
          std::uint32_t texture = 0, const Rect &uv = gfx::kFullUv)
{
    const Point corners[4] = {
        {r.x, r.y}, {r.x + r.w, r.y}, {r.x + r.w, r.y + r.h}, {r.x, r.y + r.h}};
    list.quad(texture, corners, uv, top, bottom, round);
}

} // namespace

Medium medium_of(std::string_view system)
{
    if (system.empty())
        return Medium::disc;
    // The Vita's games are cards; every other PlayStation's are discs.
    if (has(system, "Vita"))
        return Medium::cartridge;
    for (const std::string_view part :
         {"PlayStation", "Wii", "GameCube", "Xbox", "Saturn", "Dreamcast", "CD", "3DO"})
    {
        if (has(system, part))
            return Medium::disc;
    }
    return Medium::cartridge;
}

Machine machine_of(std::string_view system)
{
    for (const std::string_view part :
         {"Game Boy", "Nintendo DS", "Nintendo 3DS", "Portable", "Vita", "Switch", "Game Gear",
          "Lynx", "Pocket", "WonderSwan"})
    {
        if (has(system, part))
            return Machine::handheld;
    }
    return medium_of(system) == Medium::disc ? Machine::disc_console : Machine::cartridge_console;
}

std::uint32_t machine_colour(std::string_view system)
{
    if (system.empty())
        return 0xe6e8ec;
    if (system == "Sony - PlayStation" || system == "Nintendo - Wii" ||
        system == "Nintendo - Game Boy" || has(system, "Nintendo DS") ||
        has(system, "Entertainment System") || has(system, "Dreamcast"))
        return 0xc9ccd2;
    return 0x2b2e36;
}

void LaunchScene::begin(const LaunchGame &game)
{
    game_ = game;
    running_ = true;
    looking_ = false;
    closing_ = false;
    instant_ = false;
    age_ = 0.0f;
}

void LaunchScene::open(const LaunchGame &game, bool instant)
{
    begin(game);
    looking_ = true;
    instant_ = instant;
    if (instant)
        age_ = kLookAt;
}

void LaunchScene::close()
{
    if (!running_ || !looking_)
        return;
    closing_ = true;
    if (instant_)
        running_ = false;
}

void LaunchScene::update(float dt)
{
    if (!running_)
        return;
    if (looking_)
    {
        // Open, it waits; shut again, it is over. Shutting is a little
        // quicker than opening: the player has seen it and wants to go on.
        const float step = std::clamp(dt, 0.0f, 0.1f);
        age_ = closing_ ? age_ - step * 1.5f : std::min(age_ + step, kLookAt);
        if (closing_ && age_ <= 0.0f)
        {
            age_ = 0.0f;
            running_ = false;
        }
        return;
    }
    // A late frame moves it on by no more than a tenth of a second: a stall
    // must not skip the part that is the point of it.
    age_ += std::clamp(dt, 0.0f, 0.1f);
    // It ends dark and stays so a moment longer: on a console ORION closes
    // behind it; anywhere else the library comes back.
    if (age_ >= kLength + 0.25f)
        running_ = false;
}

void LaunchScene::draw_disc(gfx::DrawList &list, float cx, float cy, float rx, float ry) const
{
    const auto ellipse = [&](float scale, Color top, Color bottom, std::uint32_t texture = 0,
                             const Rect &uv = gfx::kFullUv)
    {
        fill(list, {cx - rx * scale, cy - ry * scale, 2.0f * rx * scale, 2.0f * ry * scale}, top,
             bottom, {0.5f, 0.5f}, texture, uv);
    };
    // Its own picture has the rim, the hub and the hole in it: only the
    // light across it is added.
    if (game_.disc_art != 0)
    {
        ellipse(0.985f, Color::rgb(0xe3e7ee), Color::rgb(0xaab0bb));
        ellipse(1.0f, kWhite, Color::rgb(0xe2e2e2), game_.disc_art);
        ellipse(0.965f, Color::rgb(0xffffff, 0.14f), Color::rgb(0xffffff, 0.0f));
        ellipse(0.11f, Color::rgb(0x0b0d12), Color::rgb(0x0b0d12));
        return;
    }
    // Its rim, the print on it, the clear ring round the hub and the hole.
    ellipse(1.0f, Color::rgb(0xe3e7ee), Color::rgb(0xaab0bb));
    if (game_.print != 0)
        ellipse(0.965f, kWhite, Color::rgb(0xd8d8d8), game_.print, game_.print_uv);
    else
        ellipse(0.965f, game_.top, game_.bottom);
    ellipse(0.965f, Color::rgb(0xffffff, 0.2f), Color::rgb(0xffffff, 0.0f));
    ellipse(0.33f, Color::rgb(0xdfe4ec, 0.92f), Color::rgb(0xb7bdc9, 0.92f));
    ellipse(0.26f, Color::rgb(0xf4f6fa, 0.9f), Color::rgb(0xcdd2dc, 0.9f));
    ellipse(0.125f, Color::rgb(0x0b0d12), Color::rgb(0x0b0d12));
}

void LaunchScene::draw_cartridge(gfx::DrawList &list, const Rect &r) const
{
    const Color plastic = game_.cartridge;
    const float u = r.w / 100.0f; // a hundredth of its width
    list.gradient_rect(r, 5.0f * u, plastic, gfx::mix(plastic, kBlack, 0.16f));
    // Light along its top edge, the step where it goes into the machine.
    list.rounded_rect({r.x + 6.0f * u, r.y, r.w - 12.0f * u, std::max(1.5f, u)}, 0.0f,
                      Color::rgb(0xffffff, 0.3f));
    list.rounded_rect({r.x + 2.0f * u, r.y + 4.5f * u, r.w - 4.0f * u, std::max(1.0f, 0.8f * u)},
                      0.0f, Color::rgb(0x000000, 0.3f));
    const Rect recess{r.x + 7.0f * u, r.y + 9.0f * u, r.w - 14.0f * u, r.h * 0.64f};
    list.rounded_rect(recess, 2.0f * u, gfx::mix(plastic, kBlack, 0.4f));
    Rect label = recess.inset(1.2f * u);
    // The label keeps the shape its picture was cut to.
    const float tall = label.w / kLabelAspect;
    if (tall < label.h)
    {
        label.y += (label.h - tall) * 0.5f;
        label.h = tall;
    }
    if (game_.print != 0)
        list.image(game_.print, label, game_.print_uv, kWhite, 1.5f * u);
    else
        list.gradient_rect(label, 1.5f * u, game_.top, game_.bottom);
    // The grip along the bottom, ridges at its ends.
    const float grip = r.y + r.h * 0.82f;
    list.rounded_rect({r.x + 2.0f * u, grip, r.w - 4.0f * u, std::max(1.0f, 0.7f * u)}, 0.0f,
                      Color::rgb(0xffffff, 0.16f));
    for (int i = 0; i < 4; ++i)
    {
        for (const float at : {r.x + 6.0f * u, r.x + r.w - 15.0f * u})
            list.rounded_rect({at + static_cast<float>(i) * 2.4f * u, grip + 3.0f * u,
                               std::max(1.0f, 0.9f * u), r.h * 0.09f},
                              0.0f, Color::rgb(0x000000, 0.3f));
    }
}

void LaunchScene::draw_machine(gfx::DrawList &list, float cx, float cy, float lit) const
{
    const Color body = game_.machine_body;
    const Color shade = gfx::mix(body, kBlack, 0.3f);
    const Color slot = Color::rgb(0x07080b);
    if (game_.machine == Machine::handheld)
    {
        const Rect shell{cx - 290.0f, cy - 110.0f, 580.0f, 300.0f};
        list.shadow({shell.x, shell.y + 18.0f, shell.w, shell.h}, 44.0f, 50.0f,
                    Color::rgb(0x000000, 0.5f));
        list.gradient_rect(shell, 44.0f, gfx::mix(body, kWhite, 0.08f), shade);
        list.rounded_rect({shell.x + 40.0f, shell.y + 3.0f, shell.w - 80.0f, 3.0f}, 1.5f,
                          Color::rgb(0xffffff, 0.3f));
        // Where the game goes in, along its top.
        list.rounded_rect({cx - 130.0f, shell.y - 3.0f, 260.0f, 12.0f}, 4.0f, slot);
        // The screen, lit once the game is in.
        const Rect bezel{cx - 162.0f, shell.y + 44.0f, 324.0f, 212.0f};
        list.rounded_rect(bezel, 14.0f, Color::rgb(0x0c0d11));
        const Rect screen = bezel.inset(12.0f);
        list.gradient_rect(screen, 4.0f, gfx::mix(Color::rgb(0x12151c), Color::rgb(0x9fe8ff), lit),
                           gfx::mix(Color::rgb(0x0d0f14), Color::rgb(0x3d7dd8), lit));
        if (lit > 0.0f)
            list.glow(screen, 4.0f, 40.0f * lit, Color::rgb(0x8fe3ff, 0.35f * lit));
        // A direction pad on its left, two buttons on its right.
        const Color key = gfx::mix(body, kBlack, 0.55f);
        const float px = shell.x + 66.0f;
        const float py = shell.y + 150.0f;
        list.rounded_rect({px - 34.0f, py - 11.0f, 68.0f, 22.0f}, 5.0f, key);
        list.rounded_rect({px - 11.0f, py - 34.0f, 22.0f, 68.0f}, 5.0f, key);
        list.circle(shell.x + shell.w - 86.0f, py + 14.0f, 17.0f, key);
        list.circle(shell.x + shell.w - 46.0f, py - 14.0f, 17.0f, key);
        list.circle(shell.x + shell.w - 40.0f, shell.y + 262.0f, 4.0f,
                    gfx::mix(Color::rgb(0x30333a), kLight, lit));
        return;
    }
    // A console seen from a little above: its top, then its front.
    const bool disc = game_.machine == Machine::disc_console;
    const Rect front{cx - 280.0f, cy - 40.0f, 560.0f, 150.0f};
    const float rise = disc ? 46.0f : 64.0f;
    list.shadow({front.x, front.y + 24.0f, front.w, front.h}, 16.0f, 50.0f,
                Color::rgb(0x000000, 0.5f));
    const Point top[4] = {{front.x + 44.0f, front.y - rise},
                          {front.x + front.w - 44.0f, front.y - rise},
                          {front.x + front.w, front.y},
                          {front.x, front.y}};
    list.quad(0u, top, gfx::kFullUv, gfx::mix(body, kWhite, 0.05f), gfx::mix(body, kWhite, 0.16f));
    list.gradient_rect(front, 10.0f, body, shade);
    list.rounded_rect({front.x + 10.0f, front.y, front.w - 20.0f, 2.5f}, 1.0f,
                      Color::rgb(0xffffff, 0.28f));
    if (disc)
        list.rounded_rect({cx - 172.0f, front.y + 48.0f, 344.0f, 9.0f}, 4.0f, slot);
    else
        list.rounded_rect({cx - 136.0f, front.y - rise * 0.5f - 9.0f, 272.0f, 18.0f}, 5.0f, slot);
    // A line across the front, and its light.
    list.rounded_rect({front.x + 24.0f, front.y + 98.0f, front.w - 48.0f, 2.0f}, 1.0f,
                      Color::rgb(0x000000, 0.25f));
    const Rect lamp{front.x + front.w - 62.0f, front.y + 116.0f, 22.0f, 7.0f};
    if (lit > 0.0f)
        list.glow(lamp, 3.5f, 22.0f * lit, Color::rgb(0x6dffa8, 0.6f * lit));
    list.rounded_rect(lamp, 3.5f, gfx::mix(Color::rgb(0x30333a), kLight, lit));
}

void LaunchScene::draw(gfx::DrawList &list, const CartridgePainter &painter) const
{
    if (!running_)
        return;
    const float t = age_;
    const float enter = tween::cubic_out(phase(t, 0.0f, kEnterFor));
    const float dark = phase(t, kLength - kDarkFor, kDarkFor);
    list.rounded_rect({0.0f, 0.0f, gfx::kVirtualWidth, gfx::kVirtualHeight}, 0.0f,
                      Color::rgb(0x04050c, 0.93f * tween::smoothstep(phase(t, 0.0f, kEnterFor))));

    // The machine comes up from below as the case opens.
    const float arrive = tween::cubic_out(phase(t, kMachineFrom, kMachineFor));
    const float lit = tween::smoothstep(phase(t, kLightFrom, kLightFor));
    const float my = kMachineY + 70.0f * (1.0f - arrive);
    // A case only looked into has no machine to go to.
    if (arrive > 0.0f && !looking_)
    {
        list.push_opacity(arrive);
        draw_machine(list, kMachineX, my, lit);
        list.pop_opacity();
    }

    // The case: its tray, what lies in it, its lid over that.
    float h = 500.0f;
    float w = h * std::clamp(game_.aspect, 0.4f, 2.0f);
    if (w > 520.0f)
    {
        h *= 520.0f / w;
        w = 520.0f;
    }
    const float gone = tween::smoothstep(phase(t, kCaseGoesFrom, kCaseGoesFor));
    const float shown = enter * (1.0f - gone);
    const float open = tween::cubic_in_out(phase(t, kOpenFrom, kOpenFor));
    // Looked into, it stands in the middle and moves right as its lid
    // swings out to the left, so that the open case is centred.
    const float case_x =
        looking_ ? gfx::kVirtualWidth * 0.5f + 0.34f * w * open : static_cast<float>(kCaseX);
    const float cx = case_x - 70.0f * gone;
    const float cy = kCaseY + 30.0f * (1.0f - enter);
    const float x0 = cx - w * 0.5f;
    const float y0 = cy - h * 0.5f;
    if (shown > 0.0f)
    {
        list.push_opacity(shown);
        list.shadow({x0, y0 + 16.0f, w, h}, 10.0f, 44.0f, Color::rgb(0x000000, 0.55f));
        if (open > 0.0f)
        {
            list.gradient_rect({x0, y0, w, h}, 9.0f, gfx::mix(game_.plastic, kWhite, 0.06f),
                               gfx::mix(game_.plastic, kBlack, 0.3f));
            list.gradient_rect({x0 + 12.0f, y0 + 12.0f, w - 24.0f, h - 24.0f}, 6.0f,
                               gfx::mix(game_.plastic, kBlack, 0.5f),
                               gfx::mix(game_.plastic, kBlack, 0.36f));
        }
        list.pop_opacity();
    }

    // The disc or cartridge: in the tray, then across to the machine, then in.
    const bool cartridge = game_.medium == Medium::cartridge;
    const bool drops = game_.machine != Machine::disc_console;
    const float lift = tween::cubic_in_out(phase(t, kLiftFrom, kLiftFor));
    const float insert = tween::cubic_in(phase(t, kInsertFrom, kInsertFor));
    const float medium_shown = enter * phase(t, kOpenFrom + 0.05f, 0.2f);
    if (medium_shown > 0.0f && insert < 1.0f)
    {
        const float ratio = std::clamp(game_.cartridge_aspect, 0.3f, 1.6f);
        // Half its width and height at rest, and as it meets the machine.
        float rest_w = std::min(w, h) * 0.4f;
        float rest_h = rest_w;
        float near_w = drops ? 104.0f : 160.0f;
        float near_h = drops ? 104.0f : 34.0f; // a disc lies flat to go in at the front
        if (cartridge)
        {
            rest_w = std::min(w * 0.36f, h * 0.36f / ratio);
            rest_h = rest_w * ratio;
            near_w = 112.0f;
            near_h = near_w * ratio;
        }
        const float half_w = tween::lerp(rest_w, near_w, lift);
        const float half_h = tween::lerp(rest_h, near_h, lift);
        // The line it disappears behind: the slot.
        const float top_rise = game_.machine == Machine::handheld ? 107.0f : 72.0f;
        const float slot_y = drops ? my - top_rise : my + 12.0f;
        const float near_y = drops ? slot_y - near_h - 34.0f : slot_y + near_h + 26.0f;
        const float travel = drops ? 2.0f * near_h + 34.0f : -(2.0f * near_h + 26.0f);
        const float mx = tween::lerp(case_x, kMachineX, lift);
        // It rises out of the tray on its way across.
        const float arc = -90.0f * std::sin(lift * 3.14159265f);
        const float my_now = tween::lerp(kCaseY, near_y, lift) + arc + travel * insert;
        const bool clipped = insert > 0.0f;
        if (clipped)
        {
            if (drops)
                list.push_clip({0.0f, 0.0f, gfx::kVirtualWidth, slot_y});
            else
                list.push_clip({0.0f, slot_y, gfx::kVirtualWidth, gfx::kVirtualHeight - slot_y});
        }
        list.push_opacity(medium_shown);
        if (lift > 0.0f && lift < 1.0f)
            list.shadow({mx - half_w, my_now - half_h + 14.0f, 2.0f * half_w, 2.0f * half_h},
                        cartridge ? 8.0f : half_h, 30.0f, Color::rgb(0x000000, 0.4f));
        if (!cartridge)
            draw_disc(list, mx, my_now, half_w, half_h);
        else if (painter)
            painter(list, {mx - half_w, my_now - half_h, 2.0f * half_w, 2.0f * half_h});
        else
            draw_cartridge(list, {mx - half_w, my_now - half_h, 2.0f * half_w, 2.0f * half_h});
        list.pop_opacity();
        if (clipped)
            list.pop_clip();
    }

    // The lid, hinged at the case's left: it swings toward the eye and over.
    if (shown > 0.0f)
    {
        constexpr float kEye = 3000.0f;
        const float angle = open * 2.25f;
        const float c = std::cos(angle);
        const float s = std::sin(angle);
        const float near = kEye / (kEye - w * s);
        const float ex = x0 + w * c * near;
        const float half_edge = h * 0.5f * near;
        // A point of the lid: u from its hinge to its free edge, v down it.
        const auto at = [&](float u, float v)
        {
            return Point{tween::lerp(x0, ex, u),
                         cy + (v * 2.0f - 1.0f) * tween::lerp(h * 0.5f, half_edge, u)};
        };
        const auto part = [&](float u0, float v0, float u1, float v1, std::uint32_t texture,
                              const Rect &uv, Color top_tint, Color bottom_tint, Point round)
        {
            // Left to right on screen whichever way the lid faces.
            const float ua = c >= 0.0f ? u0 : u1;
            const float ub = c >= 0.0f ? u1 : u0;
            const Point corners[4] = {at(ua, v0), at(ub, v0), at(ub, v1), at(ua, v1)};
            list.quad(texture, corners, uv, top_tint, bottom_tint, round);
        };
        list.push_opacity(shown);
        const Color plastic = gfx::mix(game_.plastic, kBlack, 0.25f * s);
        part(0.0f, 0.0f, 1.0f, 1.0f, 0u, gfx::kFullUv, gfx::mix(plastic, kWhite, 0.08f), plastic,
             {0.02f, 0.02f});
        if (c >= 0.0f)
        {
            // Its front: the cover, darker as it turns away.
            const Color tint = gfx::mix(kWhite, kBlack, 0.5f * s);
            if (game_.cover != 0)
                part(0.015f, 0.012f, 0.985f, 0.988f, game_.cover, game_.cover_uv, tint, tint, {});
            else
                part(0.015f, 0.012f, 0.985f, 0.988f, 0u, gfx::kFullUv,
                     gfx::mix(game_.top, kBlack, 0.5f * s),
                     gfx::mix(game_.bottom, kBlack, 0.5f * s), {});
            part(0.015f, 0.012f, 0.985f, 0.3f, 0u, gfx::kFullUv, Color::rgb(0xffffff, 0.12f),
                 Color::rgb(0xffffff, 0.0f), {});
        }
        else
        {
            // Its inside: the booklet under its clips.
            part(0.08f, 0.06f, 0.94f, 0.94f, 0u, gfx::kFullUv, Color::rgb(0xe9ebef, 0.9f),
                 Color::rgb(0xc3c7cf, 0.9f), {});
            part(0.9f, 0.3f, 0.97f, 0.36f, 0u, gfx::kFullUv, plastic, plastic, {});
            part(0.9f, 0.64f, 0.97f, 0.7f, 0u, gfx::kFullUv, plastic, plastic, {});
        }
        list.pop_opacity();
    }

    if (dark > 0.0f)
        list.rounded_rect({0.0f, 0.0f, gfx::kVirtualWidth, gfx::kVirtualHeight}, 0.0f,
                          Color::rgb(0x000000, dark));
}

} // namespace hui::orion
