// ORION Media Center - Tests: words on the page can be read over any picture, in every look.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/page_ink.hpp"

#include "gfx/draw_list.hpp"
#include "reading.hpp"
#include "ui/theme.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <optional>
#include <string>
#include <vector>

namespace
{

using hui::gfx::Color;
using hui::gfx::mix;
using hui::library::PictureTones;
using hui::orion::kCoverVeil;
using hui::orion::kOwnVeil;
using hui::orion::kTitleVeil;
using hui::orion::PageInk;
using hui::orion::PageInks;
using hui::orion::PagePicture;
using hui::orion::Veil;
using hui::testing::contrast_of;
using hui::ui::Theme;

// Pictures: a night, a snowfield, one with both, and one with neither.
constexpr PictureTones kNight{0x000000, 0x181c24};
constexpr PictureTones kSnow{0xe4e8ec, 0xffffff};
constexpr PictureTones kBoth{0x000000, 0xffffff};
constexpr PictureTones kDusk{0x604838, 0xa08068};

Color page_of(const Theme &look)
{
    return {look.page.r, look.page.g, look.page.b, 1.0f};
}
Color own_text(const Theme &look)
{
    return look.page_text.a > 0.0f ? look.page_text : look.text;
}
Color own_muted(const Theme &look)
{
    return look.page_text_muted.a > 0.0f ? look.page_text_muted : look.text_muted;
}
// How well an ink reads on a ground, see-through as it may be.
float reads(Color ink, Color ground)
{
    return contrast_of(mix(ground, ink, ink.a), ground);
}
bool same(Color a, Color b)
{
    return std::fabs(a.r - b.r) + std::fabs(a.g - b.g) + std::fabs(a.b - b.b) +
               std::fabs(a.a - b.a) <
           1e-5f;
}
// The letters of a look are light ones, or dark ones, and the furthest they can
// go is white, or black.
Color furthest(const Theme &look)
{
    const Color white = Color::rgb(0xffffff);
    const Color black = Color::rgb(0x000000);
    return contrast_of(own_text(look), black) > contrast_of(page_of(look), black) ? white : black;
}

// What is behind a word as the library draws it, `down` the screen (0 to 1): a
// picture where it has this tone over what is under it, and its veil over that.
Color behind(Color under, const PagePicture &picture, std::uint32_t tone, Veil veil, Color page,
             float down)
{
    return mix(mix(under, Color::rgb(tone), picture.solid), page,
               veil.top + (veil.foot - veil.top) * down);
}
std::vector<std::uint32_t> tones_of(const std::optional<PagePicture> &picture)
{
    return picture ? std::vector<std::uint32_t>{picture->tones.dark, picture->tones.light}
                   : std::vector<std::uint32_t>{0};
}

TEST(PageInk, LeavesALookAsItIsWithoutAPicture)
{
    PageInk ink;
    for (const Theme &look : hui::ui::themes())
    {
        SCOPED_TRACE(look.id);
        ink.set_look(look);
        EXPECT_TRUE(same(ink.inks().ground, page_of(look)));
        EXPECT_TRUE(same(ink.inks().text, own_text(look)));
        EXPECT_TRUE(same(ink.inks().muted, own_muted(look)));
        EXPECT_TRUE(same(ink.inks().focus, look.focus));
        EXPECT_TRUE(same(ink.inks().accent, hui::ui::readable(look.accent, look.page)));
        EXPECT_TRUE(same(ink.on_panel(look.text_muted, look.surface_high), look.text_muted));
        EXPECT_EQ(ink.own_veil(), kOwnVeil);
        EXPECT_EQ(ink.title_veil(), kTitleVeil);
    }
}

// Whatever is behind them, in every look: the player's own picture, a title's,
// one over the other, as strong as they come or faint, at the top of the screen
// and at its foot, where the picture is dark and where it is light.
TEST(PageInk, EveryWordIsReadOverAnyPicture)
{
    std::vector<std::optional<PagePicture>> owns{std::nullopt};
    std::vector<std::optional<PagePicture>> titles{std::nullopt};
    for (const PictureTones &tones : {kNight, kSnow, kBoth, kDusk})
    {
        owns.push_back(PagePicture{tones, 1.0f, kOwnVeil});
        for (const float solid : {1.0f, 0.6f, 0.2f})
        {
            titles.push_back(PagePicture{tones, solid, kTitleVeil});
            titles.push_back(PagePicture{tones, solid, kCoverVeil});
        }
    }
    PageInk ink;
    for (const Theme &look : hui::ui::themes())
    {
        const Color page = page_of(look);
        // A page of a middle tone gives its letters less of a stand to begin with.
        const float most = contrast_of(furthest(look), page);
        const float names = std::min(6.5f, 1.0f + 0.6f * (most - 1.0f)) * 0.98f;
        const float small = std::min(4.5f, names);
        const float marks = std::min(3.0f, names);
        ink.set_look(look);
        for (const std::optional<PagePicture> &own : owns)
        {
            for (const std::optional<PagePicture> &title : titles)
            {
                if (!own && !title)
                    continue;
                ink.set_pictures(own, title, 1.0f);
                const PageInks &inks = ink.inks();
                for (const std::uint32_t under : tones_of(own))
                {
                    for (const std::uint32_t over : tones_of(title))
                    {
                        for (const float down : {0.0f, 0.5f, 1.0f})
                        {
                            Color ground = page;
                            if (own)
                                ground = behind(ground, *own, under, ink.own_veil(), page, down);
                            if (title)
                                ground = behind(ground, *title, over, ink.title_veil(), page, down);
                            ASSERT_GE(reads(inks.text, ground), names)
                                << look.id << ", " << std::hex << under << " and " << over;
                            ASSERT_GE(reads(inks.muted, ground), small)
                                << look.id << ", " << std::hex << under << " and " << over;
                            ASSERT_GE(reads(inks.accent, ground), marks)
                                << look.id << ", " << std::hex << under << " and " << over;
                        }
                    }
                }
            }
        }
    }
}

// A dark look over a dark picture, a light one over a bright one: the veils are
// the usual ones, and a look whose letters stand out well keeps them.
TEST(PageInk, NothingChangesWhereALookAndAPictureGoTogether)
{
    int kept = 0;
    for (const Theme &look : hui::ui::themes())
    {
        SCOPED_TRACE(look.id);
        const PictureTones tones = furthest(look).r > 0.5f ? kNight : kSnow;
        PageInk ink;
        ink.set_look(look);
        ink.set_pictures(PagePicture{tones, 1.0f, kOwnVeil}, PagePicture{tones, 1.0f, kTitleVeil},
                         1.0f);
        EXPECT_EQ(ink.own_veil(), kOwnVeil);
        EXPECT_EQ(ink.title_veil(), kTitleVeil);
        if (reads(own_text(look), page_of(look)) > 8.0f)
            EXPECT_TRUE(same(ink.inks().text, own_text(look)));
        if (reads(own_muted(look), page_of(look)) > 5.5f)
        {
            EXPECT_TRUE(same(ink.inks().muted, own_muted(look)));
            ++kept;
        }
    }
    EXPECT_GT(kept, 10);
}

// As much of a picture is left as the words on it allow: not a page of the
// look's colour, whatever the two are. A faint one has a veil as faint.
TEST(PageInk, APictureIsStillSeen)
{
    PageInk ink;
    for (const Theme &look : hui::ui::themes())
    {
        ink.set_look(look);
        ink.set_pictures(PagePicture{kBoth, 1.0f, kOwnVeil}, std::nullopt, 0.0f);
        EXPECT_LT(ink.own_veil().top, 0.8f) << look.id;
        EXPECT_GE(ink.own_veil().foot, ink.own_veil().top) << look.id;
        ink.set_pictures(std::nullopt, PagePicture{kBoth, 1.0f, kTitleVeil}, 1.0f);
        EXPECT_LT(ink.title_veil().top, 0.8f) << look.id;
        EXPECT_GE(ink.title_veil().foot, kTitleVeil.foot) << look.id;
        const PictureTones easy = furthest(look).r > 0.5f ? kNight : kSnow;
        ink.set_pictures(std::nullopt, PagePicture{easy, 0.4f, kTitleVeil}, 1.0f);
        EXPECT_FLOAT_EQ(ink.title_veil().top, kTitleVeil.top * 0.4f) << look.id;
        EXPECT_FLOAT_EQ(ink.title_veil().foot, kTitleVeil.foot * 0.4f) << look.id;
    }
}

// The open tab of the full screen view is told from the others by its ink.
TEST(PageInk, NamesStandOutFromWhatIsSmall)
{
    PageInk ink;
    for (const Theme &look : hui::ui::themes())
    {
        // On a middle tone black and white are all there is; and in a look for
        // the most contrast the two are one.
        const float usual =
            reads(own_text(look), page_of(look)) / reads(own_muted(look), page_of(look));
        if (contrast_of(furthest(look), page_of(look)) < 8.0f || usual < 1.25f)
            continue;
        for (const PictureTones &tones : {kNight, kSnow, kBoth, kDusk})
        {
            ink.set_look(look);
            ink.set_pictures(std::nullopt, PagePicture{tones, 1.0f, kTitleVeil}, 1.0f);
            const Color ground = ink.inks().ground;
            EXPECT_GT(reads(ink.inks().text, ground), reads(ink.inks().muted, ground) * 1.25f)
                << look.id;
        }
    }
}

// A line or a ring in a colour of the look is seen over any picture as well as
// on the look's own page, or as well as a mark has to be.
TEST(PageInk, MarksAreSeenOverAnyPicture)
{
    PageInk ink;
    for (const Theme &look : hui::ui::themes())
    {
        const Color page = page_of(look);
        ink.set_look(look);
        EXPECT_TRUE(same(ink.mark(look.primary), look.primary)) << look.id;
        const float usual = std::min(3.0f, reads(look.primary, page) * 0.98f);
        for (const PictureTones &tones : {kNight, kSnow, kBoth, kDusk})
        {
            const PagePicture title{tones, 1.0f, kTitleVeil};
            ink.set_pictures(std::nullopt, title, 1.0f);
            for (const std::uint32_t tone : {tones.dark, tones.light})
            {
                for (const float down : {0.0f, 0.5f, 1.0f})
                {
                    const Color ground = behind(page, title, tone, ink.title_veil(), page, down);
                    EXPECT_GE(reads(ink.mark(look.primary), ground), usual)
                        << look.id << ", " << std::hex << tone;
                    EXPECT_GE(reads(ink.inks().focus, ground),
                              std::min(3.0f, reads(look.focus, page) * 0.98f))
                        << look.id << ", " << std::hex << tone;
                }
            }
        }
        ink.set_pictures(std::nullopt, std::nullopt, 0.0f);
    }
}

// How much of the page a ground takes: none where the ink stands out as it is,
// as little as does it where not, and all of it where even that is not enough.
TEST(PageInk, AVeilIsAsStrongAsItHasToBe)
{
    const Color white = Color::rgb(0xffffff);
    const Color night = Color::rgb(0x0a0c14);
    EXPECT_FLOAT_EQ(hui::orion::veil_needed(white, night, Color::rgb(0x202020), 4.5f), 0.0f);
    EXPECT_FLOAT_EQ(hui::orion::veil_needed(white, night, Color::rgb(0x202020), 4.5f, 0.3f), 0.3f);
    const float needed = hui::orion::veil_needed(white, night, Color::rgb(0xf0f0f0), 4.5f, 0.3f);
    EXPECT_GE(contrast_of(white, mix(Color::rgb(0xf0f0f0), night, needed)), 4.5f);
    EXPECT_LT(contrast_of(white, mix(Color::rgb(0xf0f0f0), night, needed - 0.02f)), 4.5f);
    EXPECT_FLOAT_EQ(hui::orion::veil_needed(white, white, night, 40.0f), 1.0f);
}

// A title's picture comes and goes with the focus: the inks go along, from
// those of the page to those over it, and never jump.
TEST(PageInk, InksFadeWithThePicture)
{
    for (const Theme &look : hui::ui::themes())
    {
        SCOPED_TRACE(look.id);
        PageInk ink;
        ink.set_look(look);
        const PageInks page = ink.inks();
        const PagePicture title{kBoth, 1.0f, kTitleVeil};
        ink.set_pictures(std::nullopt, title, 0.0f);
        EXPECT_TRUE(same(ink.inks().text, page.text));
        EXPECT_TRUE(same(ink.inks().muted, page.muted));
        Color last = page.muted;
        for (int step = 1; step <= 20; ++step)
        {
            EXPECT_TRUE(ink.set_pictures(std::nullopt, title, static_cast<float>(step) / 20.0f));
            const Color now = ink.inks().muted;
            EXPECT_LT(std::max({std::fabs(now.r - last.r), std::fabs(now.g - last.g),
                                std::fabs(now.b - last.b)}),
                      0.06f);
            last = now;
        }
        EXPECT_FALSE(ink.set_pictures(std::nullopt, title, 1.0f)) << "nothing is new";
        // Gone, and the look's own are back.
        EXPECT_TRUE(ink.set_pictures(std::nullopt, std::nullopt, 0.0f));
        EXPECT_TRUE(same(ink.inks().text, page.text));
        EXPECT_TRUE(same(ink.inks().muted, page.muted));
        EXPECT_EQ(ink.title_veil(), kTitleVeil);
    }
}

// The names of tabs on their track, and what a picker says in its field: a
// panel that lets the picture through does not take their stand from them, and
// one that does not is as the look has it.
TEST(PageInk, OnAPanelAnInkReadsAsOnTheLooksPage)
{
    int through = 0;
    for (const Theme &look : hui::ui::themes())
    {
        SCOPED_TRACE(look.id);
        const Color panel = look.surface_high;
        const auto on = [&](Color ground) { return mix(ground, panel, panel.a); };
        const float usual = reads(look.text_muted, on(page_of(look)));
        PageInk ink;
        ink.set_look(look);
        for (const PictureTones &tones : {kNight, kSnow, kBoth, kDusk})
        {
            ink.set_pictures(PagePicture{tones, 1.0f, kOwnVeil},
                             PagePicture{tones, 1.0f, kTitleVeil}, 1.0f);
            const Color muted = ink.on_panel(look.text_muted, panel);
            if (panel.a >= 1.0f)
            {
                EXPECT_TRUE(same(muted, look.text_muted));
                continue;
            }
            ++through;
            EXPECT_GE(reads(muted, on(ink.inks().ground)), std::min(usual, 4.5f) - 0.01f);
        }
    }
    EXPECT_GT(through, 3);
}

} // namespace
