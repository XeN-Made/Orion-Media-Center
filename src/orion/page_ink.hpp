// ORION Media Center - Inks and veils: words on the page, whatever picture is behind it.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "library/library.hpp"
#include "ui/theme.hpp"

#include <optional>

namespace hui::orion
{

// The page's colour over a picture that is all there: how much of it at the top
// of the screen and at its foot, evenly more from the one to the other.
struct Veil
{
    float top = 0.0f;
    float foot = 0.0f;
    bool operator==(const Veil &) const = default;
};
// What each picture behind the library has at least, a faint one that much less:
// the player's own, to be seen; a title's, which comes and goes with the focus;
// and the blur of its cover, for a title that has none.
inline constexpr Veil kOwnVeil{0.25f, 0.6f};
inline constexpr Veil kTitleVeil{0.55f, 0.9f};
inline constexpr Veil kCoverVeil{0.62f, 0.93f};

// A picture that fills the screen behind the library.
struct PagePicture
{
    library::PictureTones tones;
    float solid = 1.0f; // below 1 it is faint: what is under it shows through
    Veil veil;          // the least it has
    bool operator==(const PagePicture &) const = default;
};

// What stands on the page itself is drawn in these.
struct PageInks
{
    gfx::Color ground; // what it stands on, where that is hardest to read on
    gfx::Color text;   // names, titles, the open tab
    gfx::Color muted;  // the other tabs, what is said in small letters
    gfx::Color accent; // words and marks in the look's accent
    gfx::Color focus;  // the ring round what has the focus
};

// How much of the page's colour it takes over a ground, `from` at least, for an
// ink to stand out that well there.
float veil_needed(gfx::Color ink, gfx::Color page, gfx::Color ground, float least,
                  float from = 0.0f);

// Keeps the words on the page readable over the pictures behind it: the
// player's own, and over that the one of the title in focus.
//
// A look's page and its inks go together. A picture can be as dark as the ink
// of a light look or as light as a dark look's, all over or in one corner. So
// each picture is taken where it is hardest to write on (PictureTones): its
// veil is made as strong as it takes for black, in a light look, or white, in
// a dark one, to be read there, and the look's inks are drawn toward that as
// far as they need to be read there and everywhere else. Where a look and a
// picture go together, as a dark look and most games' pictures do, nothing is
// changed.
//
//   orion::PageInk ink;
//   ink.set_look(theme);
//   if (ink.set_pictures(own, title, faded_in))
//       wear(ink.inks());
class PageInk
{
  public:
    void set_look(const ui::Theme &look);
    // The pictures there are, and how much of the title's is there yet, 0 to
    // 1: the inks go along with it. True when something of it is new.
    bool set_pictures(const std::optional<PagePicture> &own,
                      const std::optional<PagePicture> &title, float seen);

    // What each picture's veil has to be. The title's fades in with it.
    Veil own_veil() const
    {
        return own_veil_;
    }
    Veil title_veil() const
    {
        return title_veil_;
    }
    const PageInks &inks() const
    {
        return inks_;
    }
    // Another ink of the look, for a mark on the page: a line, a bar, a ring.
    gfx::Color mark(gfx::Color ink) const;
    // An ink of the look on a panel of this colour that lets through what is
    // behind it: to be read there as well as on the look's own page.
    gfx::Color on_panel(gfx::Color ink, gfx::Color panel) const;

  private:
    // All a word may stand on is between these two: where it is hardest to be
    // read, and where it is easiest. The page itself is too, which most of it
    // is at the foot of the screen, under the veils.
    struct Grounds
    {
        gfx::Color hard;
        gfx::Color easy;
    };

    Grounds of(const PagePicture &picture) const;
    Veil veil_over(gfx::Color ground, const PagePicture &picture) const;
    float least_of(gfx::Color mark) const;
    static gfx::Color read_on(const Grounds &grounds, gfx::Color end, gfx::Color ink, float least);
    Grounds under(const Grounds &below, const PagePicture &picture, Veil veil) const;
    PageInks inks_on(const Grounds &grounds) const;
    void settle();
    void blend();

    PageInks look_; // the look's own, on its own page
    gfx::Color accent_;
    gfx::Color end_; // black or white: the furthest its inks can go
    std::optional<PagePicture> own_;
    std::optional<PagePicture> title_;
    float seen_ = 0.0f;
    Veil own_veil_ = kOwnVeil;
    Veil title_veil_ = kTitleVeil;
    Grounds bare_; // without the title's picture, and once it is all there
    Grounds covered_;
    PageInks before_;
    PageInks after_;
    PageInks inks_;
};

} // namespace hui::orion
