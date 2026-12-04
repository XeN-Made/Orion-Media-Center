// ORION Media Center - The launch scene: a game's case opens and its disc or cartridge goes in.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "gfx/draw_list.hpp"

#include <cstdint>
#include <functional>
#include <string_view>

namespace hui::orion
{

// What a system's games are sold on, and what plays them.
enum class Medium : std::uint8_t
{
    disc,
    cartridge,
};
enum class Machine : std::uint8_t
{
    disc_console,      // a slot in its front
    cartridge_console, // a slot in its top
    handheld,          // a screen between its controls, the game in at the top
};

// By the libretro database name ("Nintendo - Game Boy Advance"); an empty
// name is a console title of the PS5's own, which is a disc.
Medium medium_of(std::string_view system);
Machine machine_of(std::string_view system);
// The usual colour of the system's machine: pale or dark.
std::uint32_t machine_colour(std::string_view system);

// What the scene shows of the game being started.
struct LaunchGame
{
    std::uint32_t cover = 0; // the case's front; 0: the gradient below
    gfx::Rect cover_uv = gfx::kFullUv;
    gfx::Color top = gfx::Color::rgb(0x2a3350);
    gfx::Color bottom = gfx::Color::rgb(0x151a2c);
    float aspect = 0.71f; // the case's front, width / height
    gfx::Color plastic = gfx::Color::rgb(0x14161b);
    Medium medium = Medium::disc;
    Machine machine = Machine::disc_console;
    gfx::Color machine_body = gfx::Color::rgb(0x2b2e36);
    // What is printed on the disc (a square of the cover) or on the
    // cartridge's label (LaunchScene::kLabelAspect wide).
    std::uint32_t print = 0;
    gfx::Rect print_uv = gfx::kFullUv;
    // A picture of the disc itself (round, its hole clear), shown in place
    // of the print when there is one; 0 for none.
    std::uint32_t disc_art = 0;
    gfx::Color cartridge = gfx::Color::rgb(0x8b8e94);
    float cartridge_aspect = 0.62f; // its height / width
};

// Played between a game being started and ORION closing for it: the case
// stands up and opens, the disc or cartridge lifts out of it and goes into
// its machine, whose light comes on; then the screen goes dark.
//
//   scene.begin(game);                      // when the launch is accepted
//   scene.update(dt);                       // every frame
//   scene.draw(list);                       // over everything else
//   if (!scene.running()) ...               // LaunchScene::kLength seconds later
//
// The same case opened only to look inside it, nothing started:
//
//   scene.open(game);                       // it opens and stays open
//   if (scene.looking() && back) scene.close();   // it shuts, then ends
class LaunchScene
{
  public:
    static constexpr float kLength = 2.7f;
    static constexpr float kLabelAspect = 2.2f;
    // Draws the cartridge in a rectangle, for a system whose cartridge the
    // caller can draw better than the plain one here.
    using CartridgePainter = std::function<void(gfx::DrawList &, const gfx::Rect &)>;

    void begin(const LaunchGame &game);
    // Opens the case and leaves it open, its disc or cartridge in it, until
    // close(); no machine comes. With instant, nothing moves: it is open at
    // once and close() ends it at once (reduced motion).
    void open(const LaunchGame &game, bool instant = false);
    void close();
    // Open to be looked at (open()), and not yet shut again.
    bool looking() const
    {
        return running_ && looking_ && !closing_;
    }
    // The disc's own picture, which may arrive after the scene began (it
    // is read as the game starts); 0 goes back to the print.
    void set_disc_art(std::uint32_t texture)
    {
        game_.disc_art = texture;
    }
    void update(float dt);
    void draw(gfx::DrawList &list, const CartridgePainter &painter = {}) const;

    bool running() const
    {
        return running_;
    }
    float age() const
    {
        return age_;
    }

  private:
    void draw_machine(gfx::DrawList &list, float cx, float cy, float lit) const;
    void draw_disc(gfx::DrawList &list, float cx, float cy, float rx, float ry) const;
    void draw_cartridge(gfx::DrawList &list, const gfx::Rect &r) const;

    LaunchGame game_;
    bool running_ = false;
    bool looking_ = false; // opened by open(): it stops once open
    bool closing_ = false; // close() was asked: it plays backwards
    bool instant_ = false;
    float age_ = 0.0f;
};

} // namespace hui::orion
