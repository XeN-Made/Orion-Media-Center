// ORION Media Center - Case shapes: each system's game case as it is made, in millimetres.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/case_shapes.hpp"

namespace hui::library
{

namespace
{

CaseShape keep_case(float width, float height, float depth, std::uint32_t plastic, bool clear)
{
    CaseShape shape;
    shape.width = width;
    shape.height = height;
    shape.depth = depth;
    shape.plastic = plastic;
    shape.clear = clear;
    return shape;
}

// A CD jewel case: the sleeve is a square booklet under the lid, the hinge
// and the tray's printed spine strip to its left.
CaseShape jewel(std::uint32_t tray)
{
    CaseShape shape;
    shape.kind = CaseKind::jewel;
    shape.width = 142.0f;
    shape.height = 125.0f;
    shape.depth = 10.0f;
    shape.plastic = tray;
    shape.clear = true;
    shape.corner = 1.0f;
    shape.rim_spine = 20.0f;
    shape.rim_open = 2.5f;
    shape.rim_ends = 3.0f;
    return shape;
}

// A cardboard box: printed all over, square edges.
CaseShape box(float width, float height, float depth)
{
    CaseShape shape;
    shape.kind = CaseKind::box;
    shape.width = width;
    shape.height = height;
    shape.depth = depth;
    shape.corner = 0.6f;
    shape.rim_spine = 0.0f;
    shape.rim_open = 0.0f;
    shape.rim_ends = 0.0f;
    return shape;
}

// A cartridge on its own, label to the front: plastic all round, small
// round corners.
CaseShape cartridge(float width, float height, float depth, std::uint32_t plastic)
{
    CaseShape shape;
    shape.kind = CaseKind::cartridge;
    shape.width = width;
    shape.height = height;
    shape.depth = depth;
    shape.plastic = plastic;
    shape.corner = 2.0f;
    shape.rim_spine = 3.0f;
    shape.rim_open = 3.0f;
    shape.rim_ends = 3.0f;
    return shape;
}

struct Known
{
    std::string_view system;
    CaseShape shape;
};

} // namespace

SleeveParts sleeve_parts(const CaseShape &shape)
{
    const float flat = 2.0f * shape.width + shape.depth;
    const float spine = flat > 0.0f ? shape.depth / flat : 0.0f;
    return {0.5f - spine * 0.5f, 0.5f + spine * 0.5f};
}

CaseShape case_shape_of(std::string_view system)
{
    // Where cases of one system differ by region, the North American one.
    static const Known kKnown[] = {
        {"Sony - PlayStation", jewel(0x111214)},
        {"Sony - PlayStation 2", keep_case(135.0f, 190.0f, 14.0f, 0x111214, false)},
        {"Sony - PlayStation 3", keep_case(135.0f, 170.0f, 14.0f, 0xdfe4ea, true)},
        {"Sony - PlayStation Portable", keep_case(105.0f, 175.0f, 14.0f, 0xdfe4ea, true)},
        {"Sony - PlayStation Vita", keep_case(105.0f, 135.0f, 11.0f, 0xdfe4ea, true)},
        {"Nintendo - Switch", keep_case(105.0f, 170.0f, 11.0f, 0xd5121e, false)},
        {"Nintendo - Wii", keep_case(135.0f, 190.0f, 14.0f, 0xf2f4f6, false)},
        {"Nintendo - Wii U", keep_case(135.0f, 190.0f, 14.0f, 0x1f86d4, false)},
        {"Nintendo - GameCube", keep_case(130.0f, 184.0f, 14.0f, 0x16171b, false)},
        // Wider than tall: the front's logo band is part of its width.
        {"Nintendo - Nintendo DS", keep_case(136.0f, 124.0f, 15.0f, 0xdfe4ea, true)},
        {"Nintendo - Nintendo 3DS", keep_case(136.0f, 124.0f, 13.0f, 0xeceef1, false)},
        {"Nintendo - Nintendo Entertainment System", box(127.0f, 178.0f, 32.0f)},
        {"Nintendo - Super Nintendo Entertainment System", box(178.0f, 127.0f, 38.0f)},
        {"Nintendo - Nintendo 64", box(178.0f, 127.0f, 38.0f)},
        // The Game Boys' square boxes, the system's band down the left of
        // the print.
        {"Nintendo - Game Boy", box(127.0f, 127.0f, 22.0f)},
        {"Nintendo - Game Boy Color", box(127.0f, 127.0f, 22.0f)},
        {"Nintendo - Game Boy Advance", box(127.0f, 127.0f, 22.0f)},
        {"Microsoft - Xbox", keep_case(135.0f, 190.0f, 14.0f, 0x16171b, false)},
        {"Microsoft - Xbox 360", keep_case(135.0f, 190.0f, 14.0f, 0x3f9a2e, false)},
        {"Sega - Mega Drive - Genesis", keep_case(140.0f, 188.0f, 26.0f, 0x111214, false)},
        {"Sega - Master System - Mark III", keep_case(140.0f, 188.0f, 26.0f, 0x111214, false)},
        {"Sega - Mega-CD - Sega CD", jewel(0x111214)},
        {"Sega - Saturn", jewel(0x111214)},
        {"Sega - Dreamcast", jewel(0x111214)},
        {"NEC - PC Engine CD - TurboGrafx-CD", jewel(0x111214)},
        {"SNK - Neo Geo CD", jewel(0x111214)},
    };
    for (const Known &known : kKnown)
    {
        if (known.system == system)
            return known.shape;
    }
    return keep_case(135.0f, 190.0f, 14.0f, 0x111214, false);
}

CaseShape cartridge_of(std::string_view system)
{
    if (system == "Nintendo - Game Boy Advance")
        return cartridge(57.5f, 35.5f, 8.0f, 0x4a4d53);
    return {};
}

CaseShape console_case_shape()
{
    // The PS5's and PS4's Blu-ray cases are slimmer than a DVD case, and
    // moulded in the same blue (homebrew and media stand in one too).
    // More of the moulding shows round a Blu-ray case's sleeve.
    CaseShape shape = keep_case(135.0f, 170.0f, 13.0f, 0x1b62e6, false);
    shape.corner = 4.0f;
    shape.rim_spine = 2.5f;
    shape.rim_open = 3.5f;
    shape.rim_ends = 4.0f;
    return shape;
}

CaseShape case_shape(const Title &title)
{
    return title.is_rom() ? case_shape_of(title.system) : console_case_shape();
}

} // namespace hui::library
