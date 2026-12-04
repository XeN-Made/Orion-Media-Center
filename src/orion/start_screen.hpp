// ORION Media Center - The start screen: ORION's mark drawing itself while the library loads.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "gfx/draw_list.hpp"
#include "orion/weather.hpp"
#include "ui/fonts.hpp"

#include <cstdint>

namespace hui::orion
{

// From December 1 to January 6 (by the console's clock, in UTC): ORION's
// Christmas look, snow over the sky and the wreath on the start screen.
bool christmas_season(std::int64_t unix_seconds);

// What the player sees while ORION reads its library, after the console's
// own still picture: the O-ring of ORION's mark drawn round in one sweep,
// its moon rising onto it, the name, and a pulse that says it is working.
// At Christmas the ring is a wreath with berries and a bow, the moon wears
// a hat and snow falls.
//
//   orion::StartScreen start(orion::christmas_season(std::time(nullptr)), reduced_motion);
//   while (loading)
//   {
//       start.update(dt);
//       renderer.backdrop(sky);           // ORION's own sky first
//       start.draw(list, fonts);
//   }
class StartScreen
{
  public:
    StartScreen(bool christmas, bool reduced_motion);

    void update(float dt);
    // opacity below 1: fading out over the library as it gives way.
    void draw(gfx::DrawList &list, const ui::Fonts &fonts, float opacity = 1.0f) const;

    // The mark is whole: what the screen should reach before it gives way,
    // however soon the library is read (a blink of a half-drawn ring looks
    // like a fault).
    bool settled() const;
    bool christmas() const
    {
        return christmas_;
    }
    float age() const
    {
        return age_;
    }

  private:
    void draw_wreath(gfx::DrawList &list, float cx, float cy, float r, float drawn) const;
    void draw_hat(gfx::DrawList &list, float mx, float my, float r) const;

    bool christmas_ = false;
    bool reduced_motion_ = false;
    float age_ = 0.0f;
    Weather snow_;
};

} // namespace hui::orion
