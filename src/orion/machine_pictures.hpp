// ORION Media Center - Machine pictures: photographs of the consoles and handhelds games go into.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// assets/machines/<key>.jpg is a photograph of a model of the machine
// (tools/machines), taken apart into layers: the machine as it stands, its
// lid or tray shut and open, its light on, each only where it changes what is
// under it. The colours are in the upper half of the file, how solid they are
// in the lower half. <key>-lid.jpg has the lid on its way.
//
//   const std::string_view key = orion::machine_of("Sony - PlayStation 2");   // "ps2"
//   if (const orion::MachinePicture *machine = orion::machine_picture(key))
//       ...

#pragma once

#include "gfx/draw_list.hpp"
#include "orion/machine_view.hpp"

#include <cstdint>
#include <span>
#include <string_view>

namespace hui::orion
{

// How a game goes into a machine.
enum class MachinePort : std::uint8_t
{
    slot,   // lying down, into a slot in its front or its side
    tray,   // onto a tray that comes out for it
    lid,    // from above, under a lid
    flap,   // through a door in its front
    top,    // standing up, into a slot in its top
    side,   // into a slot in its right side
    behind, // into its back, which the picture does not show
};

// A part of the photograph: where it is in its sheet, and where it goes.
struct MachineLayer
{
    gfx::Rect from; // pixels of the sheet
    gfx::Rect to;   // pixels of the photograph

    constexpr bool empty() const
    {
        return to.w <= 0.0f;
    }
};

struct MachineSheet
{
    int width = 0;
    int height = 0; // of its colours: the file is twice as tall
};

struct MachinePicture
{
    static constexpr float kNoFloor = -1000.0f;

    std::string_view key;
    MachineSheet sheet;
    MachineSheet lid_sheet;              // 0 x 0: nothing of it moves
    gfx::Rect rest;                      // the machine itself in the photograph, shut
    MachineLayer base;                   // the machine, and its shadow on the floor
    MachineLayer shut;                   // its lid or the front of its tray, shut; may be none
    MachineLayer open;                   // the same, open
    MachineLayer lit;                    // what its light changes
    std::span<const MachineLayer> moves; // its lid, from nearly shut to nearly open
    MachineView view;
    // Where a game's disc or cartridge is once it is in, in the machine's
    // space: its middle, where its label looks, where the label's top points,
    // and which way it goes in.
    MachinePort port = MachinePort::slot;
    Vec3 seat;
    Vec3 face;
    Vec3 top;
    Vec3 into;
    float out = 0.0f;   // how far a tray comes out for it
    float shade = 0.0f; // how dark the shadow of its open lid is on a disc
    // What hides it as it goes in: the machine's near edge of the way in, and
    // the lowest that is seen of one that opens upward.
    float floor = kNoFloor;
    bool has_edge = false;
    Vec3 edge[2];
    // Its screens, each by its corners, clockwise from the top left.
    int screens = 0;
    Vec3 screen[2][4];
};

// Every machine there is a picture of (machine_table.cpp, written by
// tools/machines/pack.py together with the pictures).
std::span<const MachinePicture> machine_pictures();
// The one of this name; null where there is none.
const MachinePicture *machine_picture(std::string_view key);
// The name of what plays a system's games, by the libretro database name
// ("Nintendo - Game Boy Advance" is "gba"); an empty name is a console title
// of the PS5's own. A system nobody took a picture for has a machine of no
// make, which takes what its games are on.
std::string_view machine_of(std::string_view system);

} // namespace hui::orion
