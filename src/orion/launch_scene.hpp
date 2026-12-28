// ORION Media Center - The launch scene: a game's case opens and its disc or cartridge goes in.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "gfx/draw_list.hpp"
#include "library/case_shapes.hpp"
#include "orion/case_box.hpp"
#include "orion/machine_pictures.hpp"
#include "orion/machine_view.hpp"
#include "orion/medium_art.hpp"
#include "ui/fonts.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>

namespace hui::orion
{

// What the scene shows of the game being started.
struct LaunchGame
{
    library::CaseShape shape;                // the case it is sold in
    MediumArt medium;                        // what is in it
    const MachinePicture *machine = nullptr; // what plays it (machine_picture)
};

// Played between a game being started and ORION closing for it: the case
// stands up and opens, the disc or cartridge comes out of it and goes into
// its machine, the way it goes into the real one: onto the tray that comes
// out for it, under a lid, into a slot. The machine's light comes on, then the
// screen goes dark. A moulded case swings open on its tray; a cardboard box
// opens at its end and what is in it slides out.
//
// The machine is a photograph (orion/machine_pictures.hpp), and what goes
// into it is drawn from where that photograph's camera stood: it turns and
// tilts on its way as the real one would, and what the machine hides of it
// is hidden.
//
//   scene.begin(game);                      // when the launch is accepted
//   scene.set_machine(sheet, lid);          // every frame: its pictures, once they are loaded
//   scene.update(dt);                       // every frame
//   scene.draw(list, fonts, front);         // over everything else
//   if (!scene.running()) ...               // scene.length() seconds later
//
// A start that is not sure yet when the scene begins: it stays dark at its end
// until that is, or is played back to where the case came from.
//
//   scene.hold(true);                       // right after begin()
//   if (sure) scene.hold(false);            // it ends by itself
//   if (nothing came of it) scene.give_up();
//
// The same case opened only to look inside it, nothing started:
//
//   scene.open(game);                       // it opens and stays open
//   if (scene.looking() && back) scene.close();   // it shuts, then ends
//
// Where the page the game was chosen on shows that case too, there is one and
// not two: it leaves the page for the scene, and comes back.
//
//   scene.begin(game);
//   scene.come_from(stand);                 // and again before close()
//   if (!scene.running()) ...               // the page draws it
class LaunchScene
{
  public:
    // Draws the front of the closed case: `front` is where it lies before it
    // turns, `box` where its points land on screen, px how many pixels a
    // millimetre of it has. For a caller whose library shows the same case.
    using FrontPainter = std::function<void(const CaseBox &box, const gfx::Rect &front, float px)>;

    // A closed case where it stands: its front as it is when it faces the eye,
    // and how far it is turned (CaseBox::turn).
    struct Stand
    {
        gfx::Rect front;
        float turn = 0.0f;
    };
    // Draws all of a closed case, its sides too. on_page: 1 where the page has
    // it, 0 where it opens, for what only the page puts on it.
    using CasePainter = std::function<void(const Stand &at, float on_page)>;

    void begin(const LaunchGame &game);
    void hold(bool held);
    void give_up();
    // Opens the case and leaves it open, its disc or cartridge in it, until
    // close(); no machine comes. With instant, nothing moves: it is open at
    // once and close() ends it at once (reduced motion).
    void open(const LaunchGame &game, bool instant = false);
    void close();
    // Where the page shows the case now, asked for as the scene begins and as
    // it is closed: it is taken from there, as solid as it stands, and put
    // back there. Nowhere: it comes up out of the dark, and goes so.
    void come_from(const std::optional<Stand> &page);
    // Open to be looked at (open()), and not yet shut again.
    bool looking() const
    {
        return running_ && looking_ && !closing_;
    }
    // Its pictures as they are loaded now, for every frame: each is read
    // when the game is chosen and may come after the scene began, or be let
    // go. A texture of 0 is none. The picture of its own disc or cartridge
    // takes the place of the drawn one, a print the place of a plain disc.
    void set_cover(std::uint32_t texture, const gfx::Rect &uv, float aspect);
    // Whether a picture can be shown as what is in the case: its width over
    // its height, and whether it was cut out round. One of another edition's (a
    // cassette's, where the machine has a disk drive) lies in a case that is
    // looked into, and does not go into the machine where that is seen.
    bool takes(float aspect, bool round) const;
    void set_picture(std::uint32_t texture, float aspect,
                     gfx::Color plastic = {0.0f, 0.0f, 0.0f, 0.0f});
    void set_print(std::uint32_t texture, float aspect);
    // The machine's picture, and the one of its lid on its way (0 where it has
    // none). One that is not there when the disc or cartridge sets off is not
    // waited for: that comes to the middle by itself, and the screen goes
    // dark with it.
    void set_machine(std::uint32_t sheet, std::uint32_t lid);
    // How long it plays, until the screen is dark: a machine that has to shut
    // over a game takes a little longer.
    float length() const;
    void update(float dt);
    // closed: for a case that comes from a page and is turned there; without
    // it, it faces the eye all the way.
    void draw(gfx::DrawList &list, const ui::Fonts &fonts, const FrontPainter &front = {},
              const CasePainter &closed = {}) const;

    bool running() const
    {
        return running_;
    }
    float age() const
    {
        return age_;
    }
    // How far the page behind it has gone into the dark, 0..1. What a caller
    // writes over the scene where the page has words of its own waits for it.
    float covered() const;
    const MediumArt &medium() const
    {
        return game_.medium;
    }

  private:
    struct Stage;
    struct Way;

    float in_place() const;
    bool has_machine() const;
    gfx::Point medium_size(const gfx::Rect &front, float px) const;
    Way way_in(float larger) const;
    Stage stage() const;
    void draw_layer(gfx::DrawList &list, const Stage &on, const MachineLayer &layer, bool lid,
                    float shown = 1.0f) const;
    Cover front(const Stage &on) const;
    void draw_way_in(gfx::DrawList &list, const Stage &on) const;
    void draw_light(gfx::DrawList &list, const Stage &on) const;
    void draw_screens(gfx::DrawList &list, const ui::Fonts &fonts, const Stage &on) const;
    void draw_machine(gfx::DrawList &list, const ui::Fonts &fonts, const Stage &on,
                      const gfx::Rect &from) const;
    void draw_solid(gfx::DrawList &list, const ui::Fonts &fonts, const Stage &on, const Pose &pose,
                    bool goes_in) const;
    void draw_front(gfx::DrawList &list, const CaseBox &box, const gfx::Rect &front, float px,
                    const FrontPainter &painter) const;
    void draw_tray(gfx::DrawList &list, const gfx::Rect &front, float px,
                   const gfx::Rect &lies) const;
    void draw_lid(gfx::DrawList &list, const gfx::Rect &front, float px, float open,
                  const FrontPainter &painter) const;
    void draw_end(gfx::DrawList &list, const CaseBox &box, const gfx::Rect &front,
                  float open) const;

    LaunchGame game_;
    bool running_ = false;
    bool looking_ = false; // opened by open(): it stops once open
    bool closing_ = false; // close() or give_up() was asked: it plays backwards
    bool held_ = false;    // hold(true): it does not end by itself
    bool instant_ = false;
    bool alone_ = false;        // it set off before its machine's picture was there
    std::optional<Stand> page_; // where the page has the case
    float age_ = 0.0f;
    std::uint32_t sheet_ = 0;
    std::uint32_t lid_ = 0;
    float machine_in_ = 0.0f; // how far a picture that came late has come up
};

} // namespace hui::orion
