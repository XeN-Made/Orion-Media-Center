// ORION Media Center - The launch scene: a game's case opens and its disc or cartridge goes in.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/launch_scene.hpp"

#include "core/tween.hpp"
#include "ui/components/component.hpp"
#include "ui/theme.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <span>

namespace hui::orion
{

namespace
{

using gfx::Color;
using gfx::Point;
using gfx::Rect;
using library::CaseKind;
using library::CaseShape;
using library::MediumKind;

// The case stands left of the middle; a box further left, for what slides out
// of its end.
constexpr float kCaseX = 700.0f;
constexpr float kBoxX = 570.0f;
constexpr float kCaseY = 470.0f;
// Where the machine stands: first right of the case, out of the way of what
// comes out of it, then in the middle, as large as there is room.
constexpr float kFloorY = 590.0f;
constexpr float kBesideCase = 1380.0f;
constexpr float kBesideBox = 1490.0f;
constexpr gfx::Point kSmall{620.0f, 440.0f};
constexpr gfx::Point kLarge{980.0f, 720.0f};
// The room a closed case has.
constexpr float kCaseWide = 520.0f;
constexpr float kCaseTall = 500.0f;
// When each part of it happens, in seconds: from, and for how long.
constexpr float kEnterFor = 0.3f;
constexpr float kOpenFrom = 0.3f;
constexpr float kOpenFor = 0.55f;
constexpr float kSlideFrom = 0.45f; // out of a box, once its end is open
constexpr float kSlideFor = 0.4f;
constexpr float kMachineFrom = 0.25f;
constexpr float kMachineFor = 0.5f;
constexpr float kWayFrom = 0.65f; // its lid opens, or its tray comes out
constexpr float kWayFor = 0.45f;
constexpr float kLiftFrom = 0.85f;
constexpr float kLiftFor = 0.75f;
constexpr float kCaseGoesFrom = 1.0f;
constexpr float kCaseGoesFor = 0.35f;
constexpr float kNearFrom = 1.0f; // the machine comes to the middle
constexpr float kNearFor = 0.7f;
constexpr float kInsertFrom = 1.6f;
constexpr float kLightFor = 0.25f;
constexpr float kShowFor = 0.4f; // lit, before it goes dark
constexpr float kDarkFor = 0.3f;
constexpr float kPictureFor = 0.25f; // a picture that comes late fades in
constexpr float kStayDark = 0.25f;   // after its end, until ORION has closed behind it
// How much quicker than it plays it is played back.
constexpr float kCloseSpeed = 1.5f;
constexpr float kGiveUpSpeed = 4.0f;
// A case opened to be looked at stops here: open, nothing lifted yet.
constexpr float kLookAt = kOpenFrom + kOpenFor;
// How far a box turns to show its open end.
constexpr float kBoxTurn = 0.5f;

const Color kBlack = Color::rgb(0x000000);
const Color kWhite = Color::rgb(0xffffff);

// What a machine does once the game is there: how long that goes in, when the
// lid or the tray shuts over it, and when its light comes on.
struct Times
{
    float insert_for = 0.4f;
    float shut_from = 0.0f;
    float shut_for = 0.0f;
    float light_from = 2.0f;
};

Times times_of(const MachinePicture *machine)
{
    if (machine == nullptr)
        return {};
    switch (machine->port)
    {
    case MachinePort::lid:
        return {0.28f, 1.9f, 0.32f, 2.16f};
    case MachinePort::tray:
        return {0.24f, 1.88f, 0.4f, 2.22f};
    case MachinePort::flap:
        return {0.38f, 2.0f, 0.24f, 2.18f};
    default:
        return {};
    }
}

float phase(float t, float from, float length)
{
    return tween::clamp01((t - from) / length);
}

// Four points as one surface, whichever side of it the eye sees.
void sheet(gfx::DrawList &list, const Point (&c)[4], Color top, Color bottom)
{
    if (facing(c))
    {
        list.quad(0u, c, gfx::kFullUv, top, bottom);
        return;
    }
    const Point turned[4] = {c[1], c[0], c[3], c[2]};
    list.quad(0u, turned, gfx::kFullUv, top, bottom);
}

// What stands on the ground has its shadow along its foot.
void ground_shadow(gfx::DrawList &list, const Rect &r)
{
    list.shadow({r.x + r.w * 0.03f, r.y + r.h - 14.0f, r.w * 0.94f, 26.0f}, 13.0f, 24.0f,
                Color::rgb(0x000000, 0.6f));
}

// A case that lies open hangs in the air: its shadow is all round it.
void case_shadow(gfx::DrawList &list, const Rect &r)
{
    list.shadow({r.x, r.y + 16.0f, r.w, r.h}, 10.0f, 44.0f, Color::rgb(0x000000, 0.55f));
}

// The outline of something flat, as its face is read: millimetres from its
// middle, clockwise from its top left, y down. Its corners are round, those
// at its foot by their own radius.
constexpr int kRound = 5; // points of one corner
using Outline = std::array<Point, 4 * kRound>;

Outline outline_of(float width, float height, float above, float below)
{
    const float x = width * 0.5f;
    const float y = height * 0.5f;
    above = std::min({above, x, y});
    below = std::min({below, x, y});
    const Point centres[4] = {{above - x, above - y},
                              {x - above, above - y},
                              {x - below, y - below},
                              {below - x, y - below}};
    Outline points{};
    for (std::size_t corner = 0; corner < 4; ++corner)
    {
        const float radius = corner < 2 ? above : below;
        for (std::size_t i = 0; i < kRound; ++i)
        {
            // From the corner's left end round to its right one.
            const float turn =
                1.5707963f * (static_cast<float>(corner) - 2.0f +
                              static_cast<float>(i) / static_cast<float>(kRound - 1));
            points[corner * kRound + i] = {centres[corner].x + radius * std::cos(turn),
                                           centres[corner].y + radius * std::sin(turn)};
        }
    }
    return points;
}

// The radii of a medium's corners, above and below.
Point corners_of(const library::MediumShape &shape)
{
    if (shape.kind == MediumKind::umd)
        return {shape.height * 0.5f, shape.corner};
    if (shape.moulding == library::Moulding::shoulders)
        return {shape.corner, 2.0f};
    return {shape.corner, shape.corner};
}

// What is still seen of something flat that goes in along `into`: `left` is
// how much further its middle could go before it is hidden, in the units of
// `flat`. What goes in first is hidden first: its foot, its head, or a side.
Rect still_out(const Rect &flat, const Pose &pose, const Vec3 &into, float left)
{
    Rect seen = flat;
    if (dot(into, pose.up) < -0.5f)
        seen.h = flat.h * 0.5f + left;
    else if (dot(into, pose.up) > 0.5f)
    {
        seen.y = flat.cy() - left;
        seen.h = flat.h * 0.5f + left;
    }
    else if (dot(into, pose.right) < -0.5f)
    {
        seen.x = flat.cx() - left;
        seen.w = flat.w * 0.5f + left;
    }
    else if (dot(into, pose.right) > 0.5f)
        seen.w = flat.w * 0.5f + left;
    return seen;
}

// A game's picture over a screen: whole, over a dimmed copy that fills it.
void picture_on(gfx::DrawList &list, const Rect &r, const MediumArt &art, Color tint)
{
    const float frame = r.w / r.h;
    const float picture = std::max(art.cover_aspect, 0.2f);
    // The part of it that fills the screen, more off its foot than its top.
    Rect part = art.cover_uv;
    Rect whole = r;
    if (picture > frame)
    {
        part.x += part.w * (1.0f - frame / picture) * 0.5f;
        part.w *= frame / picture;
        whole.h = r.h * frame / picture;
    }
    else
    {
        part.y += part.h * (1.0f - picture / frame) * 0.3f;
        part.h *= picture / frame;
        whole.w = r.w * picture / frame;
    }
    whole.x = r.cx() - whole.w * 0.5f;
    whole.y = r.cy() - whole.h * 0.5f;
    if (picture / frame > 0.8f && picture / frame < 1.25f)
    {
        list.image(art.cover, r, part, tint);
        return;
    }
    list.image(art.cover, r, part, gfx::mix(kBlack.with_alpha(tint.a), tint, 0.34f));
    list.image(art.cover, whole, art.cover_uv, tint);
}

// The colour a machine's screen shows pictures in.
Color screen_tint(std::string_view key)
{
    if (key == "gameboy" || key == "supervision")
        return Color::rgb(0xc4d24a);
    if (key == "pokemini" || key == "gamewatch")
        return Color::rgb(0xc3cbb0);
    if (key == "vectrex")
        return Color::rgb(0xbfe6ff);
    return kWhite;
}

} // namespace

// The machine at one moment: where its photograph is on the screen, and how
// far each thing that happens to it has come.
struct LaunchScene::Stage
{
    float scale = 1.0f; // a pixel of the photograph
    Point at;           // its top left corner
    MachineCamera camera;
    float here = 0.0f;   // it has come up out of the dark
    float way = 0.0f;    // its lid or tray, 0 shut to 1 open
    float lift = 0.0f;   // the medium on its way over
    float insert = 0.0f; // and on its way in
    float lit = 0.0f;
    float larger = 1.0f; // than it is, the disc or cartridge is drawn
};

void LaunchScene::begin(const LaunchGame &game)
{
    game_ = game;
    running_ = true;
    looking_ = false;
    closing_ = false;
    held_ = false;
    instant_ = false;
    alone_ = false;
    page_.reset();
    age_ = 0.0f;
    sheet_ = 0;
    lid_ = 0;
    machine_in_ = 0.0f;
}

void LaunchScene::open(const LaunchGame &game, bool instant)
{
    begin(game);
    looking_ = true;
    instant_ = instant;
    if (instant)
        age_ = kLookAt;
}

void LaunchScene::hold(bool held)
{
    held_ = held && running_ && !looking_;
}

void LaunchScene::give_up()
{
    closing_ = running_ && !looking_;
}

void LaunchScene::close()
{
    if (!running_ || !looking_)
        return;
    closing_ = true;
    if (instant_)
        running_ = false;
}

float LaunchScene::covered() const
{
    return running_ ? tween::smoothstep(phase(age_, 0.0f, kEnterFor)) : 0.0f;
}

void LaunchScene::come_from(const std::optional<Stand> &page)
{
    page_ = page;
}

// How far a picture that arrives now is in at once: wholly while the case is
// still shut over it, or where nothing moves.
float LaunchScene::in_place() const
{
    return instant_ || age_ <= kOpenFrom ? 1.0f : 0.0f;
}

void LaunchScene::set_cover(std::uint32_t texture, const gfx::Rect &uv, float aspect)
{
    game_.medium.cover = texture;
    game_.medium.cover_uv = uv;
    game_.medium.cover_aspect = aspect;
}

bool LaunchScene::takes(float aspect, bool round) const
{
    const library::MediumShape &made = game_.medium.shape;
    const bool seen =
        !looking_ && game_.machine != nullptr && game_.machine->port != MachinePort::behind;
    return seen ? library::goes_in(made, aspect, round) : library::can_be_medium(made, aspect);
}

void LaunchScene::set_picture(std::uint32_t texture, float aspect, Color plastic)
{
    MediumArt &art = game_.medium;
    if (texture != 0 && art.picture == 0)
        art.picture_in = in_place();
    art.picture = texture;
    art.picture_aspect = aspect;
    art.plastic = plastic;
}

void LaunchScene::set_print(std::uint32_t texture, float aspect)
{
    MediumArt &art = game_.medium;
    if (texture != 0 && art.print == 0)
        art.print_in = in_place();
    art.print = texture;
    art.print_aspect = aspect;
}

void LaunchScene::set_machine(std::uint32_t sheet, std::uint32_t lid)
{
    if (sheet != 0 && sheet_ == 0)
        machine_in_ = age_ <= kMachineFrom ? 1.0f : 0.0f;
    sheet_ = sheet;
    lid_ = lid;
}

bool LaunchScene::has_machine() const
{
    return game_.machine != nullptr && sheet_ != 0 && !alone_;
}

float LaunchScene::length() const
{
    return times_of(game_.machine).light_from + kLightFor + kShowFor + kDarkFor;
}

void LaunchScene::update(float dt)
{
    if (!running_)
        return;
    // A late frame moves it on by no more than a tenth of a second: a stall
    // must not skip the part that is the point of it.
    const float step = std::clamp(dt, 0.0f, 0.1f);
    game_.medium.picture_in = std::min(game_.medium.picture_in + step / kPictureFor, 1.0f);
    game_.medium.print_in = std::min(game_.medium.print_in + step / kPictureFor, 1.0f);
    if (closing_)
    {
        // Shut again, or back where it came from, it is over. Shutting is a
        // little quicker than opening: the player has seen it and wants to go
        // on. A start that came to nothing is gone back over in a moment.
        age_ -= step * (looking_ ? kCloseSpeed : kGiveUpSpeed);
        if (age_ <= 0.0f)
        {
            age_ = 0.0f;
            running_ = false;
        }
        return;
    }
    if (looking_)
    {
        age_ = std::min(age_ + step, kLookAt); // open, it waits
        return;
    }
    age_ += step;
    machine_in_ = std::min(machine_in_ + step / kPictureFor, 1.0f);
    // What is on its way does not turn round for a machine that comes late.
    if (age_ >= kLiftFrom && sheet_ == 0)
        alone_ = true;
    // It ends dark and stays so a moment longer: on a console ORION closes
    // behind it; anywhere else the library comes back.
    if (held_)
        age_ = std::min(age_, length());
    else if (age_ >= length() + kStayDark)
        running_ = false;
}

// Where the disc or cartridge goes: on its way in it stops just before the
// machine (`before` millimetres off), then goes in along `drop`.
struct LaunchScene::Way
{
    Pose home; // where it is once it is in, a tray's still shut
    Vec3 drop;
    float before = 0.0f;
    float width = 0.0f; // of it, in millimetres, as large as it is drawn
    float height = 0.0f;
};

LaunchScene::Way LaunchScene::way_in(float larger) const
{
    const MachinePicture &machine = *game_.machine;
    const library::MediumShape &shape = game_.medium.shape;
    Way way;
    way.width = shape.width * larger;
    way.height = way.width / std::max(medium_aspect(game_.medium), 0.1f);
    way.home = {machine.seat, cross(machine.top, machine.face), machine.top};
    // What lies flat has its label at the seat; what stands, its middle.
    if (machine.face.y < -0.5f)
        way.home.middle = way.home.middle + machine.face * (shape.depth * larger * 0.5f);
    way.drop = machine.into;
    if (machine.port == MachinePort::lid || machine.port == MachinePort::tray)
    {
        way.drop = machine.face * -1.0f;
        way.before = 62.0f;
        return way;
    }
    constexpr float kClear = 14.0f; // between it and the way in
    const bool upright = std::fabs(dot(machine.into, machine.top)) > 0.5f;
    if (machine.has_edge)
        way.before = dot(machine.seat - machine.edge[0], machine.into) +
                     (upright ? way.height : way.width) * 0.5f + kClear;
    else
        way.before = machine.out > 0.0f ? machine.out : way.height + kClear;
    return way;
}

LaunchScene::Stage LaunchScene::stage() const
{
    const MachinePicture &machine = *game_.machine;
    const Times times = times_of(&machine);
    const float t = age_;
    const Rect &rest = machine.rest;
    // Takes one more rectangle in.
    const auto with = [](const Rect &a, const Rect &b)
    {
        const float x = std::min(a.x, b.x);
        const float y = std::min(a.y, b.y);
        return Rect{x, y, std::max(a.x + a.w, b.x + b.w) - x, std::max(a.y + a.h, b.y + b.h) - y};
    };
    struct Place
    {
        float scale = 1.0f;
        Point at;
    };
    // The machine about `middle` as large as `room` lets it be, all of
    // `whole` on the screen.
    const auto place = [&](const Point &middle, const Point &room, const Rect &whole)
    {
        constexpr float kEdge = 40.0f;
        constexpr float kTall = gfx::kVirtualHeight - 2.0f * kEdge;
        Place it;
        it.scale = std::min({room.x / rest.w, room.y / rest.h, kTall / whole.h});
        const float foot = kEdge + kTall - (whole.y + whole.h) * it.scale;
        const float side = gfx::kVirtualWidth - kEdge - (whole.x + whole.w) * it.scale;
        it.at.x = std::min(middle.x - rest.cx() * it.scale, side);
        it.at.y =
            std::max(std::min(middle.y - rest.cy() * it.scale, foot), kEdge - whole.y * it.scale);
        return it;
    };
    // A small card is drawn larger than it is, or nobody would see it go in.
    const Rect opened = machine.open.empty() ? rest : with(rest, machine.open.to);
    const float usual = std::min(kLarge.x / rest.w, kLarge.y / rest.h);
    const float seen =
        game_.medium.shape.width * MachineCamera(machine.view, usual, {}).pixels(machine.seat);
    const float larger = std::clamp(104.0f / std::max(seen, 1.0f), 1.0f, 3.0f);
    // What there is of the medium in the photograph, off its seat by so much.
    const Way way = way_in(larger);
    const auto medium_at = [&](float off)
    {
        Pose pose = way.home;
        pose.middle = pose.middle - way.drop * off;
        if (machine.port == MachinePort::tray)
            pose.middle = pose.middle - machine.into * machine.out;
        Point c[4];
        MachineCamera(machine.view, 1.0f, {}).corners(pose, way.width, way.height, c);
        const auto [left, right] = std::minmax({c[0].x, c[1].x, c[2].x, c[3].x});
        const auto [top, foot] = std::minmax({c[0].y, c[1].y, c[2].y, c[3].y});
        return Rect{left, top, right - left, foot - top};
    };
    const bool boxed = game_.shape.kind == CaseKind::box;
    const Place beside = place({boxed ? kBesideBox : kBesideCase, kFloorY}, kSmall, opened);
    const Place taking =
        place({gfx::kVirtualWidth * 0.5f, kFloorY}, kLarge, with(opened, medium_at(way.before)));
    // What stands in the top of a machine is still seen when it is in.
    const Place playing =
        place({gfx::kVirtualWidth * 0.5f, gfx::kVirtualHeight * 0.5f},
              {kLarge.x * 1.06f, kLarge.y * 1.06f},
              machine.port == MachinePort::top ? with(rest, medium_at(0.0f)) : rest);
    const auto between_places = [](const Place &a, const Place &b, float by)
    {
        return Place{tween::lerp(a.scale, b.scale, by),
                     {tween::lerp(a.at.x, b.at.x, by), tween::lerp(a.at.y, b.at.y, by)}};
    };
    Place now = between_places(beside, taking, tween::cubic_in_out(phase(t, kNearFrom, kNearFor)));
    now = between_places(now, playing,
                         tween::cubic_in_out(phase(t, times.light_from - 0.12f, 0.75f)));
    const float here = tween::cubic_out(phase(t, kMachineFrom, kMachineFor));
    // It takes what is pushed into it with a nod.
    const bool pushed = machine.port == MachinePort::top || machine.port == MachinePort::behind ||
                        machine.port == MachinePort::flap || machine.port == MachinePort::side;
    const float taken = phase(t, kInsertFrom + times.insert_for * 0.9f, 0.2f);
    const float nod = pushed ? 5.0f * std::sin(taken * 3.14159265f) * (1.0f - taken) : 0.0f;
    now.at.y += 36.0f * (1.0f - here) + nod;
    Stage on{now.scale, now.at, MachineCamera(machine.view, now.scale, now.at)};
    on.here = here * machine_in_;
    on.way = tween::cubic_in_out(phase(t, kWayFrom, kWayFor));
    if (times.shut_for > 0.0f)
        on.way *= 1.0f - tween::cubic_in_out(phase(t, times.shut_from, times.shut_for));
    on.lift = tween::cubic_in_out(phase(t, kLiftFrom, kLiftFor));
    const float insert = phase(t, kInsertFrom, times.insert_for);
    // Laid down, or drawn in by a motor; pushed in, it stops where it is home.
    on.insert = pushed ? tween::cubic_in(insert) : tween::cubic_in_out(insert);
    on.lit = tween::smoothstep(phase(t, times.light_from, kLightFor));
    on.larger = larger;
    return on;
}

// A layer of the photograph, laid on the sheet the photograph is.
void LaunchScene::draw_layer(gfx::DrawList &list, const Stage &on, const MachineLayer &layer,
                             bool lid, float shown) const
{
    const std::uint32_t texture = lid ? lid_ : sheet_;
    if (layer.empty() || texture == 0 || shown <= 0.0f)
        return;
    const MachineSheet &sheet = lid ? game_.machine->lid_sheet : game_.machine->sheet;
    const float w = static_cast<float>(sheet.width);
    const float h = static_cast<float>(sheet.height);
    constexpr float kSide = 1000.0f;
    const Rect flat{0.0f, 0.0f, kSide, kSide};
    const float side = kSide * on.scale;
    const Point corners[4] = {on.at,
                              {on.at.x + side, on.at.y},
                              {on.at.x + side, on.at.y + side},
                              {on.at.x, on.at.y + side}};
    list.push_plane(flat, corners);
    list.image(texture, layer.to,
               {layer.from.x / w, layer.from.y / h, layer.from.w / w, layer.from.h / h},
               kWhite.with_alpha(shown));
    list.pop_plane();
}

// The machine's near edge of its way in: what is behind it is hidden.
Cover LaunchScene::front(const Stage &on) const
{
    const MachinePicture &machine = *game_.machine;
    return Cover::behind(on.camera.eye(), machine.edge[0], machine.edge[1] - machine.edge[0],
                         machine.into);
}

// A machine's lid or tray as far open as it is.
void LaunchScene::draw_way_in(gfx::DrawList &list, const Stage &on) const
{
    const MachinePicture &machine = *game_.machine;
    if (on.way <= 0.0f || machine.open.empty())
        return draw_layer(list, on, machine.shut, false);
    if (machine.port == MachinePort::tray)
    {
        // All of the tray lies on the plane of its bed, near enough: the
        // picture of it wholly out is pulled along that plane, and the
        // machine's front hides what is still inside.
        constexpr float kReach = 320.0f; // millimetres about its middle
        constexpr float kUnit = 3.0f;    // of the sheet, for one of them
        const Vec3 right = cross(machine.top, machine.face);
        const Vec3 out = machine.into * -1.0f;
        const Pose bed{machine.seat, right, machine.into};
        const Rect &to = machine.open.to;
        const Point patch[4] = {
            {to.x, to.y}, {to.x + to.w, to.y}, {to.x + to.w, to.y + to.h}, {to.x, to.y + to.h}};
        const float back = machine.out * (1.0f - on.way);
        Point lies[4];
        for (int i = 0; i < 4; ++i)
        {
            const Vec3 p = on.camera.on_plane(
                               {on.at.x + patch[i].x * on.scale, on.at.y + patch[i].y * on.scale},
                               machine.seat, machine.face) -
                           machine.seat;
            lies[i] = {dot(p, right) * kUnit, (dot(p, out) - back) * kUnit};
        }
        Point corners[4];
        on.camera.corners(bed, 2.0f * kReach, 2.0f * kReach, corners);
        constexpr float kSide = kReach * kUnit;
        list.push_plane({-kSide, -kSide, 2.0f * kSide, 2.0f * kSide}, corners);
        const float from = -front(on).room(machine.seat, machine.into) * kUnit;
        list.push_clip({-kSide * 4.0f, from, kSide * 8.0f, kSide * 4.0f});
        const MachineLayer &open = machine.open;
        const float w = static_cast<float>(machine.sheet.width);
        const float h = static_cast<float>(machine.sheet.height);
        list.quad(sheet_, lies,
                  {open.from.x / w, open.from.y / h, open.from.w / w, open.from.h / h}, kWhite,
                  kWhite);
        list.pop_clip();
        list.pop_plane();
        return;
    }
    if (on.way >= 1.0f)
        return draw_layer(list, on, machine.open, false);
    if (lid_ == 0 || machine.moves.empty())
        return draw_layer(list, on, on.way < 0.5f ? machine.shut : machine.open, false);
    const auto count = static_cast<float>(machine.moves.size());
    const int at = static_cast<int>(std::lround(on.way * (count + 1.0f)));
    if (at <= 0)
        draw_layer(list, on, machine.shut, false);
    else if (at > static_cast<int>(machine.moves.size()))
        draw_layer(list, on, machine.open, false);
    else
        draw_layer(list, on, machine.moves[static_cast<std::size_t>(at - 1)], true);
}

// The disc or cartridge as the solid thing it is, wherever it is in front of
// the machine: its face lies flat on a sheet of its own, its sides are drawn
// where the eye sees them, and what has gone in (goes_in) is hidden.
void LaunchScene::draw_solid(gfx::DrawList &list, const ui::Fonts &fonts, const Stage &on,
                             const Pose &pose, bool goes_in) const
{
    const MediumArt &art = game_.medium;
    const MachinePicture &machine = *game_.machine;
    const float width = art.shape.width * on.larger;
    const float height = width / std::max(medium_aspect(art), 0.1f);
    const float depth = art.shape.depth * on.larger;
    const Vec3 face = pose.face();
    const MachineCamera &camera = on.camera;
    std::array<Cover, 3> covers;
    std::size_t hides = 0; // its face: the near edge, the bottom of the way in
    std::size_t sides = 0; // its sides: the edge beside it too
    if (goes_in && machine.has_edge)
    {
        const Vec3 edge = machine.edge[1] - machine.edge[0];
        covers[hides++] = front(on);
        if (machine.floor > MachinePicture::kNoFloor)
            covers[hides++] = Cover::below(machine.floor);
        sides = hides;
        const Vec3 &beside =
            dot(edge, camera.eye() - pose.middle) > 0.0f ? machine.edge[1] : machine.edge[0];
        covers[sides++] = Cover::behind(camera.eye(), beside, machine.face, machine.into);
    }
    // How much further a point may go in before it is hidden.
    const auto room = [&](const Vec3 &p, std::size_t of)
    {
        float least = 1e6f;
        for (std::size_t i = 0; i < of; ++i)
            least = std::min(least, covers[i].room(p, machine.into));
        return least;
    };
    const auto place = [&](const Point &p, float back)
    {
        // Drawn a little into the face, which lies over it: no gap shows
        // between two smoothed edges.
        const Vec3 at = pose.middle + pose.right * p.x - pose.up * p.y - face * back;
        return camera.see(at + machine.into * std::min(room(at, sides), 0.0f));
    };
    const Color plastic =
        art.picture != 0 && art.plastic.a > 0.0f ? art.plastic : Color::rgb(art.shape.plastic);
    if (art.shape.kind == MediumKind::disc)
    {
        // Its rim: the clear plastic under the print catches the light.
        Pose under = pose;
        under.middle = under.middle - face * depth;
        Point corners[4];
        camera.corners(under, width, height, corners);
        const float left = room(under.middle, hides);
        if (left >= height * 0.5f)
            list.quad(0u, corners, gfx::kFullUv, Color::rgb(0xf0f4fa), Color::rgb(0x8f97a6),
                      {0.5f, 0.5f});
    }
    else if (depth > 2.0f)
    {
        const Point round = corners_of(art.shape);
        const Outline points = outline_of(width, height, round.x * on.larger, round.y * on.larger);
        // Lit from above and a little from the left, as the photographs are.
        constexpr Vec3 kSun{-0.36f, -0.45f, 0.82f};
        for (std::size_t i = 0; i < points.size(); ++i)
        {
            const Point &a = points[i];
            const Point &b = points[(i + 1) % points.size()];
            const float length = std::hypot(b.x - a.x, b.y - a.y);
            if (length < 0.01f)
                continue;
            const Vec3 out = pose.right * ((b.y - a.y) / length) + pose.up * ((b.x - a.x) / length);
            const Vec3 middle =
                pose.middle + pose.right * ((a.x + b.x) * 0.5f) - pose.up * ((a.y + b.y) * 0.5f);
            if (dot(out, camera.eye() - middle) <= 0.0f)
                continue;
            const float light = 0.5f + 0.75f * std::max(dot(out, kSun), 0.0f);
            const Color near = light > 1.0f ? gfx::mix(plastic, kWhite, (light - 1.0f) * 0.8f)
                                            : gfx::mix(kBlack, plastic, light);
            const Point corners[4] = {place(a, -0.2f), place(b, -0.2f), place(b, depth),
                                      place(a, depth)};
            sheet(list, corners, near, gfx::mix(near, kBlack, 0.22f));
        }
    }
    // Its face, laid out large enough for the fine print on it.
    const float unit = 640.0f / std::max(width, height);
    const Rect flat{0.0f, 0.0f, width * unit, height * unit};
    Point corners[4];
    camera.corners(pose, width, height, corners);
    list.push_plane(flat, corners);
    const Rect seen =
        still_out(flat, pose, machine.into, std::min(room(pose.middle, hides) * unit, 1e4f));
    const bool cut = hides > 0 && (seen.w < flat.w || seen.h < flat.h);
    if (!cut || (seen.w > 0.0f && seen.h > 0.0f))
    {
        if (cut)
            list.push_clip(seen);
        MediumArt turning = art;
        turning.light = art.light + 1.7f * on.lift + 0.5f * on.insert;
        draw_medium(list, fonts, flat, turning);
        if (cut)
            list.pop_clip();
    }
    list.pop_plane();
}

// The game comes on: its picture on the machine's screen, its name on a
// second one.
void LaunchScene::draw_screens(gfx::DrawList &list, const ui::Fonts &fonts, const Stage &on) const
{
    const MachinePicture &machine = *game_.machine;
    const MediumArt &art = game_.medium;
    const Color tint = screen_tint(machine.key).with_alpha(on.lit);
    for (int i = 0; i < machine.screens; ++i)
    {
        const Vec3 across = machine.screen[i][1] - machine.screen[i][0];
        const Vec3 down = machine.screen[i][3] - machine.screen[i][0];
        const float wide = std::max(std::sqrt(dot(across, across)), 1.0f);
        const float tall = std::max(std::sqrt(dot(down, down)), 1.0f);
        const float aspect = wide / tall;
        // A little over its edges, or the lit glass under it shines out all
        // round.
        const float over = 1.6f / on.camera.pixels(machine.screen[i][0]);
        const Vec3 right = across * (over / wide);
        const Vec3 foot = down * (over / tall);
        const Point corners[4] = {on.camera.see(machine.screen[i][0] - right - foot),
                                  on.camera.see(machine.screen[i][1] + right - foot),
                                  on.camera.see(machine.screen[i][2] + right + foot),
                                  on.camera.see(machine.screen[i][3] - right + foot)};
        const Rect r{0.0f, 0.0f, 480.0f * aspect, 480.0f};
        list.push_plane(r, corners);
        list.push_clip(r);
        if (i == 0 && art.cover != 0)
            picture_on(list, r, art, tint);
        else
        {
            const auto dyed = [&](const Color &c)
            { return Color{c.r * tint.r, c.g * tint.g, c.b * tint.b, tint.a}; };
            list.gradient_rect(r, 0.0f, dyed(art.top), dyed(art.bottom));
            const Color ink = ui::readable(kWhite, gfx::mix(art.top, art.bottom, 0.5f), 4.5f);
            const ui::ParagraphLines name =
                ui::name_lines(fonts.semibold, art.name, 54.0f, r.w * 0.86f, 3);
            float y = r.cy() - 32.0f * static_cast<float>(name.lines.size()) + 46.0f;
            for (const std::string &line : name.lines)
            {
                ui::text(list, fonts.semibold, line, r.cx(), y, 54.0f, ink.with_alpha(on.lit),
                         gfx::Align::center);
                y += 64.0f;
            }
        }
        // The glass over it.
        list.gradient_rect(r, 0.0f, kWhite.with_alpha(0.1f * on.lit), kWhite.with_alpha(0.0f));
        list.pop_clip();
        list.pop_plane();
    }
}

// The light the machine stands in: behind it and on the floor under it, so
// that a black one stands out from the dark and its shadow is seen. There is
// more of it once the game is in.
void LaunchScene::draw_light(gfx::DrawList &list, const Stage &on) const
{
    const Rect &rest = game_.machine->rest;
    const float wide = std::max(rest.w * on.scale, 420.0f);
    const float tall = rest.h * on.scale;
    const Point middle{on.at.x + rest.cx() * on.scale, on.at.y + rest.cy() * on.scale};
    const Color light = light_of(game_.medium.top, game_.medium.bottom);
    const float strong = on.here * (0.62f + 0.38f * on.lit);
    const auto pool = [&](float w, float h, float y, float soft, const Color &colour) {
        list.shadow({middle.x - w * 0.5f, y - h * 0.5f, w, h}, std::min(w, h) * 0.5f, soft, colour);
    };
    // Dark to the sides, as in a studio: the wall, then the floor.
    pool(wide * 1.5f, tall * 1.1f, middle.y - tall * 0.06f, 460.0f,
         gfx::mix(kBlack, light, 0.42f).with_alpha(0.75f * strong));
    pool(wide * 1.05f, tall * 0.5f, middle.y + tall * 0.24f, 230.0f,
         gfx::mix(kBlack, light, 0.8f).with_alpha(0.42f * strong));
}

// The machine, and the disc or cartridge once it is on its way to it: from
// where it lay beside its case (`from`, on the screen) to where the machine
// takes it, and in.
void LaunchScene::draw_machine(gfx::DrawList &list, const ui::Fonts &fonts, const Stage &on,
                               const Rect &from) const
{
    const MachinePicture &machine = *game_.machine;
    const bool lid = machine.port == MachinePort::lid || machine.port == MachinePort::flap;
    const bool lies_on = machine.port == MachinePort::lid || machine.port == MachinePort::tray;
    const bool moving = on.lift > 0.0f;
    const Way way = way_in(on.larger);
    Pose home = way.home;
    if (machine.port == MachinePort::tray)
        home.middle = home.middle - machine.into * (machine.out * on.way);
    Pose pose = home;
    pose.middle = home.middle - way.drop * (way.before * (1.0f - on.insert));
    if (on.lift < 1.0f)
    {
        const Pose start = on.camera.flat({from.cx(), from.cy()}, from.w / way.width);
        const Vec3 up = start.up;
        pose = between(start, pose, on.lift);
        // It rises on its way across.
        const float arc = 110.0f * std::sin(on.lift * 3.14159265f);
        pose.middle = pose.middle + up * (arc / on.camera.pixels(pose.middle));
    }
    const bool behind = machine.port == MachinePort::behind;
    const bool goes_in = on.insert > 0.0f && !lies_on;
    const bool through = machine.port == MachinePort::tray && on.insert >= 1.0f;
    const bool gone = on.insert >= 1.0f && on.way <= 0.0f && lies_on;
    const auto medium = [&]
    {
        if (!moving || gone)
            return;
        // Its shadow on what it is laid on.
        const float over = dot(pose.middle - home.middle, machine.face);
        if (lies_on && on.lift >= 0.7f && over < 80.0f)
        {
            Point corners[4];
            const Pose under{home.middle + (pose.middle - home.middle) - machine.face * over,
                             home.right, home.up};
            on.camera.corners(under, way.width * 1.6f, way.height * 1.6f, corners);
            list.push_plane({0.0f, 0.0f, 320.0f, 320.0f}, corners);
            const float soft = 8.0f + 0.5f * std::max(over, 0.0f);
            const Rect r = Rect{60.0f, 60.0f, 200.0f, 200.0f}.inset(-2.0f);
            const float round = game_.medium.shape.kind == MediumKind::disc ? 100.0f : 6.0f;
            // A tray takes it in with the disc.
            const bool tray = machine.port == MachinePort::tray;
            if (tray)
                list.push_clip(
                    still_out({0.0f, 0.0f, 320.0f, 320.0f}, under, machine.into,
                              front(on).room(under.middle, machine.into) * 200.0f / way.width));
            list.shadow(r, round, soft,
                        kBlack.with_alpha(0.55f * std::clamp(1.0f - over / 80.0f, 0.0f, 1.0f)));
            if (tray)
                list.pop_clip();
            list.pop_plane();
        }
        // The shadow of a lid falls on it little by little as it goes down.
        const float shade =
            machine.port == MachinePort::lid && on.insert < 1.0f ? machine.shade : 0.0f;
        list.push_light(1.0f - shade * phase(on.insert, 0.2f, 0.8f));
        draw_solid(list, fonts, on, pose, goes_in || through);
        list.pop_light();
    };
    // It comes out of the dark as the light falls on it. Its picture without
    // light, and its shadow on the floor, are black: they were there as a hole
    // in a library that still shone through the dark. So it is there no sooner
    // than its light, and solid before there is much of that to see it by.
    const auto light_it = [&]
    {
        list.push_light(on.here);
        list.push_opacity(std::min(on.here * 4.0f, 1.0f));
    };
    const auto leave_it = [&]
    {
        list.pop_opacity();
        list.pop_light();
    };
    light_it();
    if (behind && goes_in)
        medium();
    draw_layer(list, on, machine.base, false);
    // An open lid stands behind what is laid under it; on its way down it
    // comes before it, and so does its shadow, which is part of its picture.
    const bool covered = lid && on.insert >= 1.0f;
    if (!covered)
        draw_way_in(list, on);
    leave_it();
    if (!(behind && goes_in))
        medium();
    light_it();
    if (covered)
        draw_way_in(list, on);
    draw_layer(list, on, machine.lit, false, on.lit);
    leave_it();
    if (on.lit > 0.0f)
        draw_screens(list, fonts, on);
}

// The floor of an open case's tray, inside its walls and beside the strip the
// lid hangs from.
static Rect tray_floor(const CaseShape &shape, const Rect &front, float px)
{
    constexpr float kWall = 4.0f;
    Rect floor = front.inset(kWall * px);
    if (shape.hinged)
    {
        const float strip = (shape.rim_spine - kWall) * px;
        floor.x += strip;
        floor.w -= strip;
    }
    return floor;
}

// How large the disc or cartridge is beside its case: true to scale, though
// a card no larger than a stamp is shown large enough to be looked at, and a
// disc that is all but as wide as its tray leaves room for its hollow.
Point LaunchScene::medium_size(const Rect &front, float px) const
{
    const library::MediumShape &made = game_.medium.shape;
    Point size{made.width * px, made.height * px};
    const float share = std::max(size.x / front.w, size.y / front.h);
    const float scale = std::clamp(share, 0.42f, 0.93f) / std::max(share, 0.01f);
    size = {size.x * scale, size.y * scale};
    // Its own picture has its own shape, a little off the usual one.
    const float aspect = medium_aspect(game_.medium);
    if (aspect * size.y > size.x)
        size.y = size.x / aspect;
    else
        size.x = size.y * aspect;
    if (game_.shape.kind != CaseKind::box)
    {
        const float room = tray_floor(game_.shape, front, px).w - 5.0f * px;
        const float less = std::min(1.0f, room / std::max(size.x, 1.0f));
        size = {size.x * less, size.y * less};
    }
    return size;
}

void LaunchScene::draw_front(gfx::DrawList &list, const CaseBox &box, const Rect &front, float px,
                             const FrontPainter &painter) const
{
    if (painter)
    {
        painter(box, front, px);
        return;
    }
    // Nobody to draw it better: the plastic, and the cover inside its rims.
    const CaseShape &shape = game_.shape;
    const MediumArt &art = game_.medium;
    const Color plastic = Color::rgb(shape.plastic);
    const Point round{shape.corner / shape.width, shape.corner / shape.height};
    box.front(list, front, gfx::mix(plastic, kWhite, 0.08f), plastic, round);
    const Rect sleeve{front.x + shape.rim_spine * px, front.y + shape.rim_ends * px,
                      front.w - (shape.rim_spine + shape.rim_open) * px,
                      front.h - 2.0f * shape.rim_ends * px};
    if (art.cover != 0)
    {
        // Cut evenly to the sleeve's shape.
        const float keep = sleeve.w / sleeve.h / std::max(art.cover_aspect, 0.2f);
        Rect part = art.cover_uv;
        if (keep < 1.0f)
            part = {part.x + part.w * (1.0f - keep) * 0.5f, part.y, part.w * keep, part.h};
        else
            part = {part.x, part.y + part.h * (1.0f - 1.0f / keep) * 0.5f, part.w, part.h / keep};
        box.front(list, sleeve, art.cover, part, kWhite, kWhite);
    }
    else
        box.front(list, sleeve, art.top, art.bottom);
    box.front(list, front, Color::rgb(0xffffff, 0.12f), Color::rgb(0xffffff, 0.0f), round);
}

// The half of an open case that stays: its tray, and the place its disc or
// cartridge lies in.
void LaunchScene::draw_tray(gfx::DrawList &list, const Rect &front, float px,
                            const Rect &lies) const
{
    const CaseShape &shape = game_.shape;
    const Color plastic = Color::rgb(shape.plastic);
    const bool pale = ui::contrast_ratio(plastic, kBlack) > 6.0f;
    list.gradient_rect(front, shape.corner * px, gfx::mix(plastic, kWhite, 0.08f),
                       gfx::mix(plastic, kBlack, 0.24f));
    const Rect tray = tray_floor(shape, front, px);
    if (shape.hinged)
    {
        // The strip the lid hangs from, its ridges showing.
        const float wall = tray.y - front.y;
        const Rect strip{front.x + wall, tray.y, tray.x - front.x - wall, tray.h};
        for (const float at : {0.2f, 0.5f})
        {
            const Rect ridge{strip.x + strip.w * at, strip.y, strip.w * 0.16f, strip.h};
            list.gradient_rect_h(ridge, 1.0f, Color::rgb(0xffffff, 0.16f),
                                 Color::rgb(0xffffff, 0.04f));
        }
    }
    const Color floor = pale ? gfx::mix(plastic, kBlack, 0.16f) : gfx::mix(plastic, kWhite, 0.05f);
    list.gradient_rect(tray, 2.0f * px, gfx::mix(floor, kBlack, 0.1f), floor);
    list.rounded_rect({tray.x, tray.y, tray.w, std::max(2.0f, 0.8f * px)}, 0.0f,
                      Color::rgb(0x000000, 0.3f));
    const Color deep = gfx::mix(plastic, kBlack, pale ? 0.3f : 0.5f);
    if (game_.medium.shape.kind == MediumKind::disc)
    {
        const float r = lies.w * 0.5f + 2.0f * px;
        list.circle(lies.cx(), lies.cy() + 1.5f, r + 1.5f, Color::rgb(0xffffff, 0.16f));
        list.circle(lies.cx(), lies.cy(), r, deep);
        // The hub it is pressed onto.
        const float hub = 8.0f * px;
        list.circle(lies.cx(), lies.cy(), hub * 1.9f, gfx::mix(deep, floor, 0.6f));
        list.circle(lies.cx(), lies.cy() + 1.0f, hub, gfx::mix(floor, kWhite, 0.3f));
        list.circle(lies.cx(), lies.cy(), hub * 0.92f, gfx::mix(floor, kWhite, 0.12f));
        for (int i = 0; i < 6; ++i)
        {
            const float turn = 1.0471976f * static_cast<float>(i);
            list.circle(lies.cx() + hub * 0.5f * std::cos(turn),
                        lies.cy() + hub * 0.5f * std::sin(turn), hub * 0.14f, deep);
        }
        return;
    }
    const Rect bed = lies.inset(-2.5f * px);
    list.rounded_rect({bed.x, bed.y + 1.5f, bed.w, bed.h}, 2.5f * px, Color::rgb(0xffffff, 0.16f));
    // Room for a thumb beside it, then its place.
    const float thumb = std::min(bed.h * 0.16f, 9.0f * px);
    list.circle(bed.x, bed.cy(), thumb, deep);
    list.circle(bed.x + bed.w, bed.cy(), thumb, deep);
    list.gradient_rect(bed, 2.5f * px, deep, gfx::mix(deep, floor, 0.35f));
}

// The lid, hinged at the case's left: it swings toward the eye and over, its
// front the case's own.
void LaunchScene::draw_lid(gfx::DrawList &list, const Rect &front, float px, float open,
                           const FrontPainter &painter) const
{
    const float angle = open * 2.25f;
    CaseBox lid;
    lid.cx = front.x;
    lid.eye = 3000.0f;
    lid.middle = {front.x, front.cy()};
    lid.turn(-angle);
    const CaseShape &shape = game_.shape;
    const Point round{shape.corner / shape.width, shape.corner / shape.height};
    if (lid.cos_yaw >= 0.0f)
    {
        draw_front(list, lid, front, px, painter);
        const Color shade = Color::rgb(0x000000, 0.5f * std::sin(angle));
        lid.front(list, front, shade, shade, round);
        return;
    }
    // Its inside: the booklet, held by its clips.
    const MediumArt &art = game_.medium;
    const bool jewel = shape.kind == CaseKind::jewel;
    const Color plastic = gfx::mix(Color::rgb(shape.plastic), kBlack, 0.12f);
    if (jewel)
        lid.behind(list, front, Color::rgb(0xdfe6ee, 0.3f), Color::rgb(0xdfe6ee, 0.18f), round);
    else
        lid.behind(list, front, gfx::mix(plastic, kWhite, 0.1f), plastic, round);
    Rect page = front.inset(8.0f * px);
    if (jewel)
    {
        const float side = front.h - 6.0f * px;
        page = {front.x + front.w - side - 3.0f * px, front.y + 3.0f * px, side, side};
    }
    lid.behind(list, page, Color::rgb(0xf0f1f3), Color::rgb(0xcfd2d8));
    // What is printed on its last page: a band in the game's colours, a
    // picture's place, lines of words. The page is seen from behind: what
    // begins at its left begins at the lid's free edge.
    const auto print = [&](float u, float v, float w, float h, Color top, Color bottom)
    {
        lid.behind(list,
                   {page.x + page.w * (1.0f - u - w), page.y + page.h * v, page.w * w, page.h * h},
                   top, bottom);
    };
    print(0.0f, 0.0f, 1.0f, 0.13f, art.top, gfx::mix(art.top, art.bottom, 0.5f));
    print(0.08f, 0.2f, 0.38f, 0.2f, gfx::mix(art.top, art.bottom, 0.3f), art.bottom);
    const Color words = Color::rgb(0x30343d, 0.34f);
    for (int i = 0; i < 5; ++i)
        print(0.52f, 0.21f + 0.04f * static_cast<float>(i), i == 4 ? 0.22f : 0.4f, 0.013f, words,
              words);
    for (int i = 0; i < 9; ++i)
        print(0.08f, 0.48f + 0.044f * static_cast<float>(i), i % 4 == 3 ? 0.5f : 0.84f, 0.013f,
              words, words);
    // The light falls off it toward the hinge.
    lid.behind(list, {front.x, front.y, front.w * 0.16f, front.h}, Color::rgb(0x000000, 0.16f),
               Color::rgb(0x000000, 0.2f));
    for (const float at : {0.3f, 0.64f})
    {
        const Rect clip{front.x + front.w - 13.0f * px, front.y + front.h * at, 11.0f * px,
                        front.h * 0.06f};
        if (jewel)
            lid.behind(list, clip, Color::rgb(0xffffff, 0.5f), Color::rgb(0xffffff, 0.3f));
        else
            lid.behind(list, clip, gfx::mix(plastic, kWhite, 0.16f), plastic);
    }
}

// The open end of a cardboard box: the dark inside, and the flap folded back
// from it.
void LaunchScene::draw_end(gfx::DrawList &list, const CaseBox &box, const Rect &front,
                           float open) const
{
    const Color print = gfx::mix(game_.medium.top, kBlack, 0.35f);
    const Color card = Color::rgb(0xcac5b8);
    const float x = front.x + front.w;
    const float y0 = front.y;
    const float y1 = front.y + front.h;
    const float d = box.depth;
    box.side(list, x, false, 0.0f, d, y0, y1, 0u, gfx::kFullUv, card, gfx::mix(card, kBlack, 0.2f));
    const float thick = std::max(2.0f, d * 0.04f);
    box.side(list, x, false, thick, d - thick, y0 + thick, y1 - thick, 0u, gfx::kFullUv,
             Color::rgb(0x2a251d), Color::rgb(0x0e0c09));
    // The flap turns about the box's far edge, from shut to well past
    // straight out. Its end, which is tucked in behind the front, bends
    // less far, and its corners are cut so that it goes in.
    const float wide = tween::cubic_in_out(tween::clamp01(open * 1.6f));
    const float turn = wide * 2.2f;
    const float tucked = turn - tween::lerp(1.5707963f, 0.5f, wide);
    const float reach = std::min(d, front.h * 0.34f);
    const float tuck = reach * 0.34f;
    const Point fold{x + reach * std::sin(turn), d - reach * std::cos(turn)};
    const Point end{fold.x + tuck * std::sin(tucked), fold.y - tuck * std::cos(tucked)};
    const float cut = front.h * 0.045f;
    const auto panel = [&](const Point &from, const Point &to, float in, float shade)
    {
        const Point corners[4] = {box.at(to.x, y0 + in, to.y), box.at(from.x, y0, from.y),
                                  box.at(from.x, y1, from.y), box.at(to.x, y1 - in, to.y)};
        const Color side = gfx::mix(facing(corners) ? print : card, kBlack, shade);
        sheet(list, corners, gfx::mix(side, kWhite, 0.08f), gfx::mix(side, kBlack, 0.18f));
    };
    panel({x, d}, fold, 0.0f, 0.2f);
    panel(fold, end, cut, 0.04f);
}

void LaunchScene::draw(gfx::DrawList &list, const ui::Fonts &fonts, const FrontPainter &painter,
                       const CasePainter &closed) const
{
    if (!running_)
        return;
    const float t = age_;
    const float enter = tween::cubic_out(phase(t, 0.0f, kEnterFor));
    const float dark = phase(t, length() - kDarkFor, kDarkFor);
    list.rounded_rect({0.0f, 0.0f, gfx::kVirtualWidth, gfx::kVirtualHeight}, 0.0f,
                      Color::rgb(0x04050c, 0.93f * covered()));

    const CaseShape &shape = game_.shape;
    const bool boxed = shape.kind == CaseKind::box;
    float px =
        std::min(kCaseTall / std::max(shape.height, 1.0f), kCaseWide / std::max(shape.width, 1.0f));
    const float gone = tween::smoothstep(phase(t, kCaseGoesFrom, kCaseGoesFor));
    // By itself it comes up out of the dark, from a little below; the one the
    // page has is there already.
    const float solid = page_ ? 1.0f : enter;
    const float shown = solid * (1.0f - gone);
    const float open = tween::cubic_in_out(phase(t, kOpenFrom, kOpenFor));
    Rect front{0.0f, kCaseY + 30.0f * (1.0f - solid) - shape.height * px * 0.5f, shape.width * px,
               shape.height * px};
    const Point size = medium_size(front, px);
    // Between a box and what came out of it: its end turned to the eye, its
    // flap, and air.
    const float apart = shape.depth * px * 0.4f + 40.0f;
    // Looked into, it stands in the middle: a case moves right as its lid
    // swings out to the left, a box left as what is in it comes out.
    float case_x = boxed ? kBoxX : kCaseX;
    if (looking_)
        case_x =
            gfx::kVirtualWidth * 0.5f + (boxed ? -0.5f * (apart + size.x) : 0.34f * front.w) * open;
    front.x = case_x - front.w * 0.5f;
    // The page's sets off gently: it stood there.
    const float there = tween::smoothstep(phase(t, 0.0f, kEnterFor));
    if (page_)
    {
        const Rect &from = page_->front;
        front = {tween::lerp(from.x, front.x, there), tween::lerp(from.y, front.y, there),
                 tween::lerp(from.w, front.w, there), tween::lerp(from.h, front.h, there)};
        px = front.w / std::max(shape.width, 1.0f);
    }

    CaseBox box;
    box.cx = front.cx();
    box.depth = shape.depth * px;
    box.middle = {front.cx(), front.cy()};
    box.turn(boxed ? -kBoxTurn * open : 0.0f);
    // Where it lies in its tray, or stands beside its box, before it goes on
    // its way.
    const float slide = tween::cubic_in_out(phase(t, kSlideFrom, kSlideFor));
    Rect lies{0.0f, 0.0f, size.x, size.y};
    if (boxed)
    {
        const float inside = front.x + front.w - size.x - 6.0f;
        lies.x = tween::lerp(inside, front.x + front.w + apart, slide);
        lies.y = box.at(front.x + front.w, front.y + front.h, box.depth * 0.5f).y - size.y;
    }
    else
    {
        lies.x = tray_floor(shape, front, px).cx() - size.x * 0.5f;
        lies.y = front.cy() - size.y * 0.5f;
    }

    // On its way it is the machine's: what follows draws it in its case.
    const float lift = phase(t, kLiftFrom, kLiftFor);
    const auto draw_it = [&]
    {
        const float seen = boxed ? enter : enter * phase(t, kOpenFrom + 0.05f, 0.2f);
        if (seen <= 0.0f || lift > 0.0f || (boxed && open <= 0.0f))
            return;
        list.push_opacity(seen);
        if (boxed && slide >= 1.0f)
            ground_shadow(list, lies);
        draw_medium(list, fonts, lies, game_.medium);
        list.pop_opacity();
    };
    const auto draw_case = [&]
    {
        // On its way from the page or back it is shut, and turns: its sides
        // are seen as well.
        if (page_ && closed && open <= 0.0f)
        {
            const float turn = page_->turn * (1.0f - there);
            // As wide as it looks, turned like that.
            const float seen = px * (shape.width * std::fabs(std::cos(turn)) +
                                     shape.depth * std::fabs(std::sin(turn)));
            const Rect under{front.cx() - seen * 0.5f, front.y, seen, front.h};
            list.push_opacity(there);
            if (boxed)
                ground_shadow(list, under);
            else
                case_shadow(list, under);
            list.pop_opacity();
            closed({front, turn}, 1.0f - there);
            return;
        }
        if (boxed)
        {
            // What slides out comes from behind the front, over the open end.
            if (shown > 0.0f)
            {
                list.push_opacity(shown);
                ground_shadow(list, front);
                draw_end(list, box, front, open);
                list.pop_opacity();
            }
            draw_it();
            if (shown > 0.0f)
            {
                list.push_opacity(shown);
                draw_front(list, box, front, px, painter);
                list.pop_opacity();
            }
            return;
        }
        if (shown > 0.0f)
        {
            list.push_opacity(shown);
            case_shadow(list, front);
            if (open > 0.0f)
                draw_tray(list, front, px, lies);
            list.pop_opacity();
        }
        draw_it();
        if (shown > 0.0f)
        {
            list.push_opacity(shown);
            draw_lid(list, front, px, open, painter);
            list.pop_opacity();
        }
    };
    if (looking_)
    {
        draw_case();
        return;
    }
    if (has_machine())
    {
        const Stage on = stage();
        draw_light(list, on);
        // What comes out of a case passes before the machine; on its way the
        // case is behind both.
        if (lift <= 0.0f)
        {
            draw_machine(list, fonts, on, lies);
            draw_case();
        }
        else
        {
            draw_case();
            draw_machine(list, fonts, on, lies);
        }
    }
    else
    {
        draw_case();
        if (lift > 0.0f)
        {
            // No machine to go into: it comes to the middle by itself.
            const float there = tween::cubic_in_out(lift);
            const float larger = 1.0f + 0.3f * there;
            const Point size_now{size.x * larger, size.y * larger};
            const Point middle{tween::lerp(lies.cx(), gfx::kVirtualWidth * 0.5f, there),
                               tween::lerp(lies.cy(), gfx::kVirtualHeight * 0.5f, there)};
            const Rect r{middle.x - size_now.x * 0.5f, middle.y - size_now.y * 0.5f, size_now.x,
                         size_now.y};
            list.shadow({r.x, r.y + 16.0f, r.w, r.h},
                        game_.medium.shape.kind == MediumKind::disc ? r.h * 0.5f : 10.0f, 40.0f,
                        Color::rgb(0x000000, 0.45f));
            draw_medium(list, fonts, r, game_.medium);
        }
    }

    if (dark > 0.0f)
        list.rounded_rect({0.0f, 0.0f, gfx::kVirtualWidth, gfx::kVirtualHeight}, 0.0f,
                          Color::rgb(0x000000, dark));
}

} // namespace hui::orion
