// ORION Media Center - Inks and veils: words on the page, whatever picture is behind it.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/page_ink.hpp"

#include "gfx/draw_list.hpp"

#include <algorithm>
#include <cstdint>

namespace hui::orion
{

namespace
{

using gfx::Color;

const Color kWhite = Color::rgb(0xffffff);
const Color kBlack = Color::rgb(0x000000);

// What each kind of ink is to stand out by over a picture. The web's
// guidelines ask 4.5 of small letters and 3 of large ones and of marks, which
// have a little to spare: between two grounds a colour can be a shade harder to
// tell than on either. Names have a good deal more: in the full screen view
// nothing else tells the open tab from the others.
constexpr float kText = 6.5f;
constexpr float kMuted = 4.5f;
constexpr float kMark = 3.2f;
// A page of a middle tone gives neither black nor white that much of a
// stand. Over a picture it is this share of what the page itself gives: more
// would leave nothing of the picture.
constexpr float kShare = 0.6f;

Color over(Color ground, Color top)
{
    const Color c = gfx::mix(ground, top, std::clamp(top.a, 0.0f, 1.0f));
    return {c.r, c.g, c.b, 1.0f};
}

// How well an ink that may be see-through is read on a ground.
float stands_out(Color ink, Color ground)
{
    return ui::contrast_ratio(over(ground, ink), ground);
}

bool lighter(Color a, Color b)
{
    return ui::contrast_ratio(a, kBlack) > ui::contrast_ratio(b, kBlack);
}

} // namespace

float veil_needed(Color ink, Color page, Color ground, float least, float from, Color panel)
{
    // On the side it has on the page: a grey is told from black as well as from
    // white, and not at all from what lies between them.
    const Color own = over(page, panel);
    const bool light = lighter(over(own, ink), own);
    constexpr int kSteps = 100;
    float needed = from;
    for (int step = 1; step <= kSteps; ++step)
    {
        const Color laid = over(gfx::mix(ground, page, needed), panel);
        if (stands_out(ink, laid) >= least && lighter(over(laid, ink), laid) == light)
            break;
        needed = from + (1.0f - from) * static_cast<float>(step) / kSteps;
    }
    return needed;
}

void PageInk::set_look(const ui::Theme &look, const gfx::BackdropTones &behind)
{
    const auto own = [](Color on_page, Color ink) { return on_page.a > 0.0f ? on_page : ink; };
    look_.ground = {look.page.r, look.page.g, look.page.b, 1.0f};
    look_.text = own(look.page_text, look.text);
    look_.muted = own(look.page_text_muted, look.text_muted);
    look_.accent = ui::readable(look.accent, look_.ground);
    look_.focus = look.focus;
    look_.halo = look_.halo_large = look_.ground.with_alpha(0.0f);
    accent_ = look.accent;
    end_ = lighter(look_.text, look_.ground) ? kWhite : kBlack;
    behind_ = of(behind.dark, behind.light);
    settle();
    blend();
}

bool PageInk::set_pictures(const std::optional<PagePicture> &own,
                           const std::optional<PagePicture> &title, float seen)
{
    seen = title ? std::clamp(seen, 0.0f, 1.0f) : 0.0f;
    const bool same = own == own_ && title == title_;
    if (same && seen == seen_)
        return false;
    own_ = own;
    title_ = title;
    seen_ = seen;
    if (!same)
        settle();
    blend();
    return true;
}

PageInk::Grounds PageInk::of(Color dark, Color light) const
{
    return end_.r > 0.5f ? Grounds{light, dark} : Grounds{dark, light};
}

PageInk::Grounds PageInk::of(const PagePicture &picture) const
{
    return of(Color::rgb(picture.tones.dark), Color::rgb(picture.tones.light));
}

Veil PageInk::veil_over(Color ground, const PagePicture &picture) const
{
    const Color laid = gfx::mix(ground, of(picture).hard, picture.solid);
    const float most = ui::contrast_ratio(end_, look_.ground);
    const float least = std::min(kText, 1.0f + kShare * (most - 1.0f));
    const float needed =
        veil_needed(end_, look_.ground, laid, least, picture.veil.top * picture.solid);
    return {needed, std::max(picture.veil.foot * picture.solid, needed)};
}

PageInk::Grounds PageInk::under(const Grounds &below, const PagePicture &picture, Veil veil) const
{
    // A veil is at its weakest at the top of the screen. Further down there is
    // more of the page, which may be the harder to read on, or the easier.
    const auto laid = [&](Color ground, Color tone)
    { return gfx::mix(gfx::mix(ground, tone, picture.solid), look_.ground, veil.top); };
    const Grounds tones = of(picture);
    const Color hard = laid(below.hard, tones.hard);
    const Color easy = laid(below.easy, tones.easy);
    const bool white = end_.r > 0.5f;
    return {lighter(hard, look_.ground) == white ? hard : look_.ground,
            lighter(easy, look_.ground) == white ? look_.ground : easy};
}

// The ink, drawn toward an end, black or white, no further than it takes to be
// read wherever it stands. It is on the same side of both grounds, or somewhere
// between them, where a picture goes from dark to light, it would be the very
// colour it stands on.
Color PageInk::read_on(const Grounds &grounds, Color end, Color ink, float least)
{
    const auto reads = [&](Color c)
    {
        return stands_out(c, grounds.hard) >= least && stands_out(c, grounds.easy) >= least &&
               lighter(over(grounds.hard, c), grounds.hard) ==
                   lighter(over(grounds.easy, c), grounds.easy);
    };
    if (reads(ink))
        return ink;
    const Color drawn = over(grounds.hard, ink);
    constexpr int kSteps = 20;
    for (int step = 1; step < kSteps; ++step)
    {
        const Color c = gfx::mix(drawn, end, static_cast<float>(step) / kSteps);
        if (reads(c))
            return c;
    }
    return end;
}

// A look may have a ring, or a line, that is hardly seen on its own page.
float PageInk::least_of(Color mark) const
{
    return std::min(kMark, stands_out(mark, look_.ground));
}

PageInks PageInk::inks_on(const Grounds &grounds) const
{
    const auto read = [&](Color ink, float least) { return read_on(grounds, end_, ink, least); };
    return {grounds.hard,
            read(look_.text, kText),
            read(look_.muted, kMuted),
            read(accent_, kMark),
            read(look_.focus, least_of(look_.focus)),
            look_.halo,
            look_.halo_large};
}

// The page's colour round the letters: as much of it as they need to be read on
// a ground, and a third more, for an edge is narrow. The stronger it is, the
// further the letters are drawn on too: grey ones on a grey ground look hollow
// in it. The quiet words stay behind the names, or no one could tell which tab
// is open.
void PageInk::give_halo(PageInks *inks, Color ground) const
{
    const auto needed = [&](Color ink, float least)
    {
        const float most = stands_out(ink, look_.ground);
        return veil_needed(ink, look_.ground, ground,
                           std::min(least, 1.0f + kShare * (most - 1.0f)));
    };
    const float much =
        std::min(1.0f, 1.33f * std::max(needed(inks->text, kText), needed(inks->muted, kMuted)));
    inks->halo = look_.ground.with_alpha(much);
    inks->halo_large = look_.ground.with_alpha(needed(inks->text, kMuted));
    const Grounds laid{gfx::mix(ground, look_.ground, much), look_.ground};
    inks->accent = read_on(laid, end_, inks->accent, kMark);
    if (much <= 0.0f)
        return;
    const float more = much * much;
    inks->text = read_on(laid, end_, inks->text, kText + 6.0f * more);
    const float names =
        std::min(stands_out(inks->text, laid.hard), stands_out(inks->text, laid.easy));
    inks->muted =
        read_on(laid, inks->text, inks->muted, std::min(kMuted + 4.5f * more, 0.7f * names));
}

void PageInk::settle()
{
    bare_ = {look_.ground, look_.ground};
    before_ = look_;
    uncovered_ = behind_; // a picture may be faint
    own_veil_ = kOwnVeil;
    if (own_)
    {
        own_veil_ = veil_over(look_.ground, *own_);
        bare_ = under(bare_, *own_, own_veil_);
        uncovered_ = under(uncovered_, *own_, own_veil_);
        before_ = inks_on(bare_);
    }
    give_halo(&before_, uncovered_.hard);
    shaded_ = uncovered_;
    covered_ = bare_;
    after_ = before_;
    title_veil_ = kTitleVeil;
    if (title_)
    {
        title_veil_ = veil_over(bare_.hard, *title_);
        covered_ = under(bare_, *title_, title_veil_);
        after_ = inks_on(covered_);
        shaded_ = under(uncovered_, *title_, title_veil_);
        give_halo(&after_, shaded_.hard);
    }
}

void PageInk::blend()
{
    const auto now = [this](Color PageInks::*ink)
    { return gfx::mix(before_.*ink, after_.*ink, seen_); };
    inks_ = {now(&PageInks::ground),    now(&PageInks::text),  now(&PageInks::muted),
             now(&PageInks::accent),    now(&PageInks::focus), now(&PageInks::halo),
             now(&PageInks::halo_large)};
}

Color PageInk::mark(Color ink) const
{
    const float least = least_of(ink);
    return gfx::mix(read_on(bare_, end_, ink, least), read_on(covered_, end_, ink, least), seen_);
}

Color PageInk::on_panel(Color ink, Color panel) const
{
    const Color own = over(look_.ground, panel);
    const Color end = lighter(over(own, ink), own) ? kWhite : kBlack;
    const float least = std::min(kMuted, stands_out(ink, own));
    const auto on = [&](const Grounds &grounds)
    { return read_on({over(grounds.hard, panel), over(grounds.easy, panel)}, end, ink, least); };
    return gfx::mix(on(bare_), on(covered_), seen_);
}

Color PageInk::backed(Color panel, Color ink) const
{
    const float most = stands_out(ink, over(look_.ground, panel));
    const float least = std::min(kMuted, 1.0f + kShare * (most - 1.0f));
    // The letters on a panel may be dark ones where those on the page are light:
    // what is hard for the one is easy for the other.
    const auto on = [&](const Grounds &grounds)
    {
        return std::max(veil_needed(ink, look_.ground, grounds.hard, least, 0.0f, panel),
                        veil_needed(ink, look_.ground, grounds.easy, least, 0.0f, panel));
    };
    const float before = on(uncovered_);
    const float much = before + (on(shaded_) - before) * seen_;
    return gfx::laid_over(look_.ground.with_alpha(much), panel);
}

} // namespace hui::orion
