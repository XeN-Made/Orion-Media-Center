// ORION Media Center - Medium art: a game's disc, cartridge, card or disk as its system's is made.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
//   orion::MediumArt art;
//   art.shape = library::medium_shape_of(title.system);
//   art.name = title.name;
//   orion::draw_medium(list, fonts, {x, y, w, w / orion::medium_aspect(art)}, art);

#pragma once

#include "gfx/draw_list.hpp"
#include "library/medium_shapes.hpp"
#include "ui/fonts.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace hui::orion
{

// What a game's medium is drawn from: a picture of the very disc or
// cartridge where there is one, else what is known of the game.
struct MediumArt
{
    library::MediumShape shape;
    // Its own picture, cut out along its edge (a disc's hole is clear);
    // 0 for none. in: how far it has taken the drawn one's place, 0 to 1.
    std::uint32_t picture = 0;
    float picture_aspect = 1.0f; // width over height
    float picture_in = 1.0f;
    // The box art, for the label of a cartridge or a card: they wear it. A
    // disc does not: that would be the front of its case a second time.
    std::uint32_t cover = 0;
    gfx::Rect cover_uv = gfx::kFullUv;
    float cover_aspect = 1.0f;
    // What is printed on a disc: a picture that is no cover (a console
    // title's background). Without one, the game's colours and its name.
    std::uint32_t print = 0;
    float print_aspect = 1.0f;
    float print_in = 1.0f; // as picture_in
    gfx::Color top = gfx::Color::rgb(0x2a3350);
    gfx::Color bottom = gfx::Color::rgb(0x151a2c);
    std::string name;
    std::string mark; // the system's name, as the plastic has it (medium_mark)
    // Where the light falls on a disc, in radians from its top: it wanders as
    // the disc turns.
    float light = -0.95f;
    // The plastic of its picture, for the sides of one that is seen turned;
    // unknown (alpha 0), the usual one of its system.
    gfx::Color plastic{0.0f, 0.0f, 0.0f, 0.0f};
};

// The system's name as it is pressed into its plastic: "GAME BOY ADVANCE",
// "NES". By the libretro database name.
std::string medium_mark(std::string_view system);

// The light a game brings: its own colours, as bright as light is however
// dark its cover may be.
gfx::Color light_of(gfx::Color top, gfx::Color bottom);

// Its width over its height, as it is drawn: its picture's own once that is in.
float medium_aspect(const MediumArt &art);

// Draws it into r. Where r is flatter than its shape (a disc laid down to go
// into a slot) it is foreshortened, and what is written on it fades.
void draw_medium(gfx::DrawList &list, const ui::Fonts &fonts, const gfx::Rect &r,
                 const MediumArt &art);

} // namespace hui::orion
