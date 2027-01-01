// ORION Media Center - Case shapes: each system's game case as it is made, in millimetres.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/case_shapes.hpp"

#include "library/game_machines.hpp"

#include "library/medium_shapes.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <vector>

namespace hui::library
{

namespace
{

// The blue the PS4's, the PS5's and the Vita's cases are moulded in.
constexpr std::uint32_t kSonyBlue = 0x1b62e6;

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
    shape.hinged = true;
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

// The tall case of Saturn and Sega CD games in North America, and of the
// PlayStation's first year there: a jewel case's black tray, hinge and clear
// lid, half as tall again. A Saturn game's in Europe is as tall, and printed
// over all of the front.
CaseShape tall_case(bool hinged)
{
    CaseShape shape = keep_case(hinged ? 140.0f : 134.0f, 208.0f, 19.0f, 0x111214, false);
    shape.corner = 1.0f;
    shape.hinged = hinged;
    if (hinged)
        shape.rim_spine = 17.0f;
    return shape;
}

// A case whose sleeve leaves this much of the plastic at its top and its foot.
CaseShape with_ends(CaseShape shape, float ends)
{
    shape.rim_ends = ends;
    return shape;
}

// A picture this near to a print's shape is a scan of it that was not cut
// exactly.
constexpr float kScan = 0.04f;

// A cardboard box made for this cover, where none of its system's that are
// known is: one with a wide cover lost up to half of it in a tall box. It
// keeps the longer side of the box it is most like, for a wide one not to be
// a giant beside the others.
CaseShape made_for(CaseShape shape, float cover)
{
    constexpr float kNarrowest = 0.5f;
    constexpr float kWidest = 1.8f;
    if (cover <= 0.0f || std::fabs(std::log(cover * shape.height / shape.width)) <= kScan)
        return shape;
    const float print = std::clamp(cover, kNarrowest, kWidest);
    const float longer = std::max(shape.width, shape.height);
    shape.width = longer * std::min(print, 1.0f);
    shape.height = longer / std::max(print, 1.0f);
    return shape;
}

// How far a cover is from the print of a case, by their shapes: 0 for the
// same one. A jewel case's is its booklet, a square; a scan of the whole
// front, the hinge beside it, is still nearer to that than to any box.
float unlike(const CaseShape &shape, float cover)
{
    const float print = shape.kind == CaseKind::jewel
                            ? 1.0f
                            : (shape.width - shape.rim_spine - shape.rim_open) /
                                  (shape.height - 2.0f * shape.rim_ends);
    return std::fabs(std::log(cover / print));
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

CaseShape case_shape_of(std::string_view system, float cover)
{
    // Rounded from the retail cases; for the rarer ones, the height a case
    // of its kind has and the width its box art gives it. A system with more
    // than one: North America's first, then Japan's, then Europe's.
    static const Known kKnown[] = {
        // A long box in its first year in America, of plastic or cardboard.
        {"Sony - PlayStation", jewel(0x111214)},
        {"Sony - PlayStation", tall_case(true)},
        {"Sony - PlayStation", box(142.0f, 208.0f, 28.0f)},
        {"Sony - PlayStation 2", keep_case(135.0f, 190.0f, 14.0f, 0x111214, false)},
        // The clear plastic shows above and below its sleeve.
        {"Sony - PlayStation 3", with_ends(keep_case(135.0f, 170.0f, 14.0f, 0xdfe4ea, true), 8.0f)},
        {"Sony - PlayStation Portable",
         with_ends(keep_case(105.0f, 178.0f, 14.0f, 0xdfe4ea, true), 1.0f)},
        {"Sony - PlayStation Vita", keep_case(105.0f, 135.0f, 11.0f, kSonyBlue, false)},
        // Clear: the red is the sleeve's. The Switch 2's are red themselves.
        {"Nintendo - Switch", keep_case(105.0f, 170.0f, 11.0f, 0xdfe4ea, true)},
        {"Nintendo - Switch 2", keep_case(105.0f, 170.0f, 11.0f, 0xd3151f, false)},
        {"Nintendo - Wii", keep_case(135.0f, 190.0f, 14.0f, 0xf2f4f6, false)},
        {"Nintendo - Wii U", keep_case(135.0f, 190.0f, 14.0f, 0x1f86d4, false)},
        {"Nintendo - GameCube", keep_case(130.0f, 184.0f, 14.0f, 0x16171b, false)},
        // Wider than tall: the front's logo band is part of its width. Black
        // in America and Japan (Europe's are clear).
        {"Nintendo - Nintendo DS", keep_case(136.0f, 124.0f, 15.0f, 0x16171b, false)},
        {"Nintendo - Nintendo 3DS", keep_case(136.0f, 124.0f, 13.0f, 0xeceef1, false)},
        {"Nintendo - Nintendo Entertainment System", box(127.0f, 178.0f, 32.0f)},
        {"Nintendo - Nintendo Entertainment System", box(148.0f, 108.0f, 26.0f)},
        {"Nintendo - Family Computer Disk System", box(98.0f, 99.0f, 14.0f)},
        {"Nintendo - Super Nintendo Entertainment System", box(178.0f, 127.0f, 38.0f)},
        {"Nintendo - Super Nintendo Entertainment System", box(105.0f, 190.0f, 32.0f)},
        {"Nintendo - Nintendo 64", box(178.0f, 127.0f, 38.0f)},
        {"Nintendo - Nintendo 64", box(130.0f, 178.0f, 32.0f)},
        // The Game Boys' square boxes, the system's band down the left of
        // the print; Japan's are tall, and the Advance's wide.
        {"Nintendo - Game Boy", box(127.0f, 127.0f, 22.0f)},
        {"Nintendo - Game Boy", box(93.0f, 127.0f, 24.0f)},
        {"Nintendo - Game Boy Color", box(127.0f, 127.0f, 22.0f)},
        {"Nintendo - Game Boy Color", box(109.0f, 127.0f, 22.0f)},
        {"Nintendo - Game Boy Advance", box(127.0f, 127.0f, 22.0f)},
        {"Nintendo - Game Boy Advance", box(127.0f, 79.0f, 22.0f)},
        {"Nintendo - Virtual Boy", box(127.0f, 127.0f, 30.0f)},
        {"Nintendo - Pokemon Mini", box(102.0f, 102.0f, 22.0f)},
        {"Microsoft - Xbox", keep_case(135.0f, 190.0f, 14.0f, 0x5aa82c, false)},
        {"Microsoft - Xbox 360", keep_case(135.0f, 190.0f, 14.0f, 0x3f9a2e, false)},
        {"Sega - Mega Drive - Genesis", keep_case(133.0f, 187.0f, 26.0f, 0x111214, false)},
        {"Sega - Master System - Mark III", keep_case(133.0f, 187.0f, 26.0f, 0x111214, false)},
        {"Sega - 32X", box(133.0f, 187.0f, 26.0f)},
        {"Sega - Game Gear", box(127.0f, 173.0f, 24.0f)},
        {"Sega - Game Gear", box(110.0f, 126.0f, 22.0f)},
        {"Sega - SG-1000", box(125.0f, 172.0f, 28.0f)},
        // The first ones of the Sega CD came in cardboard, as Brazil's did.
        {"Sega - Mega-CD - Sega CD", tall_case(true)},
        {"Sega - Mega-CD - Sega CD", jewel(0x111214)},
        {"Sega - Mega-CD - Sega CD", box(133.0f, 187.0f, 26.0f)},
        {"Sega - Saturn", tall_case(true)},
        {"Sega - Saturn", jewel(0x111214)},
        {"Sega - Saturn", tall_case(false)},
        {"Sega - Saturn", box(133.0f, 187.0f, 26.0f)},
        {"Sega - Dreamcast", jewel(0x111214)},
        {"Sega - Naomi", box(138.0f, 188.0f, 30.0f)},
        {"NEC - PC Engine - TurboGrafx 16", box(145.0f, 170.0f, 25.0f)},
        {"NEC - PC Engine - TurboGrafx 16", jewel(0x111214)},
        {"NEC - PC Engine SuperGrafx", jewel(0x111214)},
        {"NEC - PC Engine CD - TurboGrafx-CD", jewel(0x111214)},
        {"NEC - PC Engine CD - TurboGrafx-CD", box(145.0f, 170.0f, 25.0f)},
        {"NEC - PC-FX", keep_case(143.0f, 189.0f, 20.0f, 0x111214, false)},
        {"NEC - PC-FX", jewel(0x111214)},
        {"SNK - Neo Geo Pocket", box(109.0f, 125.0f, 26.0f)},
        {"SNK - Neo Geo Pocket Color", box(126.0f, 126.0f, 26.0f)},
        {"SNK - Neo Geo Pocket Color", box(109.0f, 126.0f, 26.0f)},
        {"SNK - Neo Geo CD", jewel(0x111214)},
        // The American long box was half as tall again as a DVD case: shown
        // so, it would make every other case on its shelf small.
        {"The 3DO Company - 3DO", box(113.0f, 215.0f, 28.0f)},
        {"The 3DO Company - 3DO", jewel(0x111214)},
        {"The 3DO Company - 3DO", box(135.0f, 190.0f, 28.0f)},
        {"Bandai - WonderSwan", box(88.0f, 120.0f, 20.0f)},
        {"Bandai - WonderSwan", box(98.0f, 120.0f, 20.0f)},
        {"Bandai - WonderSwan Color", box(86.0f, 124.0f, 20.0f)},
        {"Commodore - 64", box(140.0f, 210.0f, 28.0f)},
        {"Commodore - 64", box(127.0f, 127.0f, 22.0f)},
        {"Commodore - 64", box(150.0f, 189.0f, 28.0f)},
        {"Commodore - Amiga", box(163.0f, 188.0f, 34.0f)},
        {"Commodore - CD32", jewel(0x111214)},
        {"Commodore - CD32", box(150.0f, 188.0f, 34.0f)},
        {"Commodore - CDTV", jewel(0x111214)},
        {"Commodore - CDTV", box(150.0f, 188.0f, 34.0f)},
        {"Atari - Lynx", box(115.0f, 141.0f, 20.0f)},
    };
    // Any other system's.
    static const CaseShape kBox = box(135.0f, 188.0f, 30.0f);
    static const CaseShape kDiscs[] = {keep_case(135.0f, 190.0f, 14.0f, 0x111214, false),
                                       jewel(0x111214)};
    const CaseShape *best = nullptr;
    const auto consider = [&best, cover](const CaseShape &shape)
    {
        if (best == nullptr || (cover > 0.0f && unlike(shape, cover) < unlike(*best, cover)))
            best = &shape;
    };
    for (const Known &known : kKnown)
    {
        if (known.system == system)
            consider(known.shape);
    }
    if (best == nullptr && medium_shape_of(system).kind != MediumKind::disc)
        consider(kBox);
    if (best == nullptr)
    {
        for (const CaseShape &shape : kDiscs)
            consider(shape);
    }
    return best->kind == CaseKind::box ? made_for(*best, cover) : *best;
}

// A title's picture, width over height; 0 while that is not known.
static float picture_shape(const Title &title)
{
    return title.icon_width > 0 && title.icon_height > 0
               ? static_cast<float>(title.icon_width) / static_cast<float>(title.icon_height)
               : 0.0f;
}

ShelfCase shelf_case(std::span<const Title *const> shelf)
{
    struct System
    {
        std::string_view name;
        // The cases of its games whose covers are known.
        std::vector<float> widths;
        std::vector<float> heights;
    };
    std::vector<System> systems;
    std::size_t at = 0;
    ShelfCase all;
    const auto holds = [&all](float width, float height)
    {
        all.width = std::max(all.width, width);
        all.height = std::max(all.height, height);
    };
    for (const Title *title : shelf)
    {
        const std::string &system = look_system(*title);
        if (system.empty())
        {
            const CaseShape made = console_case_shape();
            holds(made.width, made.height);
            continue;
        }
        // A system's games mostly stand together.
        if (at >= systems.size() || systems[at].name != system)
        {
            const auto known =
                std::find_if(systems.begin(), systems.end(),
                             [&system](const System &each) { return each.name == system; });
            at = static_cast<std::size_t>(known - systems.begin());
            if (known == systems.end())
                systems.push_back({system, {}, {}});
        }
        if (title->icon_width > 0)
        {
            const CaseShape made = case_shape(*title);
            systems[at].widths.push_back(made.width);
            systems[at].heights.push_back(made.height);
        }
    }
    // The largest that is not one of a few: fewer than one in six stand out.
    const auto largest = [](std::vector<float> &seen)
    {
        const auto it = seen.begin() + static_cast<std::ptrdiff_t>(seen.size() / 6);
        std::nth_element(seen.begin(), it, seen.end(), std::greater<>());
        return *it;
    };
    for (System &system : systems)
    {
        if (system.heights.empty())
        {
            const CaseShape made = case_shape_of(system.name);
            holds(made.width, made.height);
        }
        else
        {
            holds(largest(system.widths), largest(system.heights));
        }
    }
    return all;
}

bool shows_whole_front(const CaseShape &shape, float cover)
{
    return cover > 0.0f && unlike(shape, cover) <= kScan;
}

bool suits(float picture, float place)
{
    constexpr float kMost = 1.3f;
    return picture < place * kMost && place < picture * kMost;
}

CaseShape console_case_shape()
{
    // The PS5's and PS4's Blu-ray cases are slimmer than a DVD case, and
    // moulded in the same blue (homebrew and media stand in one too).
    // More of the moulding shows round a Blu-ray case's sleeve.
    CaseShape shape = keep_case(135.0f, 170.0f, 13.0f, kSonyBlue, false);
    shape.corner = 4.0f;
    shape.rim_spine = 2.5f;
    shape.rim_open = 3.5f;
    shape.rim_ends = 4.0f;
    return shape;
}

CaseShape case_shape(const Title &title)
{
    const std::string &system = look_system(title);
    if (system.empty())
        return console_case_shape();
    return case_shape_of(system, shows_box_art(title) ? picture_shape(title) : 0.0f);
}

bool shows_box_art(const Title &title)
{
    if (title.is_rom())
        return true;
    const float picture = picture_shape(title);
    if (title.made_for.empty() || title.own_icon.empty() || picture <= 0.0f)
        return false;
    // The player's may be a square one all the same, as most are that are made
    // for a home screen: a booklet where the case is a jewel case, and no box.
    constexpr float kSquare = 0.1f;
    return std::abs(std::log(picture)) > kSquare ||
           case_shape_of(title.made_for, picture).kind == CaseKind::jewel;
}

} // namespace hui::library
