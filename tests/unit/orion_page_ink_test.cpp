// ORION Media Center - Tests: words on the page can be read over any picture, in every look.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/page_ink.hpp"

#include "gfx/backdrop_spec.hpp"
#include "gfx/draw_list.hpp"
#include "reading.hpp"
#include "ui/theme.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace
{

using hui::gfx::backdrop_tones;
using hui::gfx::BackdropMode;
using hui::gfx::BackdropSpec;
using hui::gfx::BackdropTones;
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
    int edged = 0;
    for (const Theme &look : hui::ui::themes())
    {
        SCOPED_TRACE(look.id);
        ink.set_look(look);
        // Few have a backdrop that is hard on their words somewhere.
        if (ink.inks().halo.a > 0.0f)
        {
            ++edged;
        }
        else
        {
            EXPECT_TRUE(same(ink.inks().text, own_text(look)));
            EXPECT_TRUE(same(ink.inks().muted, own_muted(look)));
        }
        EXPECT_TRUE(same(ink.inks().ground, page_of(look)));
        EXPECT_TRUE(same(ink.inks().focus, look.focus));
        EXPECT_GE(reads(ink.inks().accent, page_of(look)), 2.99f);
        EXPECT_TRUE(same(ink.on_panel(look.text_muted, look.surface_high), look.text_muted));
        EXPECT_EQ(ink.own_veil(), kOwnVeil);
        EXPECT_EQ(ink.title_veil(), kTitleVeil);
    }
    EXPECT_LT(edged, 6);
}

// Every background there is, in the colours of a night, a day, a neon sign and
// a meadow: a player may put any of them behind any look.
std::vector<BackdropTones> any_backdrop()
{
    constexpr std::uint32_t kPalettes[][4] = {
        {0x000000, 0x02040b, 0x16285e, 0x0a4a66},
        {0xf4f7fb, 0xe6eef8, 0xffffff, 0xffe9c8},
        {0x12041f, 0x6a1166, 0xff4fc8, 0xffd75a},
        {0x4a90d9, 0xbfe0ff, 0x3c9a50, 0x1c6a38},
    };
    std::vector<BackdropTones> all;
    for (int mode = static_cast<int>(BackdropMode::none);
         mode <= static_cast<int>(BackdropMode::vista); ++mode)
    {
        for (const auto &palette : kPalettes)
        {
            BackdropSpec spec;
            spec.mode = static_cast<BackdropMode>(mode);
            for (int i = 0; i < 4; ++i)
                spec.colors[i] = Color::rgb(palette[i]);
            all.push_back(backdrop_tones(spec));
        }
    }
    return all;
}
bool brighter(Color a, Color b)
{
    const Color black = Color::rgb(0x000000);
    return contrast_of(a, black) > contrast_of(b, black);
}

// Words on a backdrop are read where it is darkest and where it is lightest,
// in every look: as well as they have to be, or six parts of ten of how they
// are on the look's own page. Their letters are told from the edge round them,
// and are light ones or dark ones as on that page. So are those on a
// see-through panel over it.
TEST(PageInk, EveryWordIsReadOnAnyBackdrop)
{
    const std::vector<BackdropTones> backdrops = any_backdrop();
    PageInk ink;
    for (const Theme &look : hui::ui::themes())
    {
        const Color page = page_of(look);
        const auto wanted = [](float least, float own)
        { return std::min(least, 1.0f + 0.6f * (own - 1.0f)) * 0.98f; };
        // White on the teal of classic is no more than 5 to 1 as it is.
        const float names = std::max(wanted(6.5f, reads(own_text(look), page)),
                                     look.id == std::string_view("classic") ? 3.3f : 4.5f);
        const float small = wanted(4.5f, reads(own_muted(look), page));
        const bool light = furthest(look).r > 0.5f;
        const Color glass = look.surface.with_alpha(0.4f);
        const float panel = wanted(4.5f, reads(look.text, mix(page, glass, glass.a)));
        for (const BackdropTones &behind : backdrops)
        {
            ink.set_look(look, behind);
            const PageInks &inks = ink.inks();
            for (const Color tone : {behind.dark, behind.light})
            {
                const Color round = mix(tone, page, inks.halo.a);
                ASSERT_GE(reads(inks.text, round), names) << look.id;
                ASSERT_GE(reads(inks.muted, round), small) << look.id;
                const Color title = mix(tone, page, inks.halo_large.a);
                ASSERT_GE(reads(inks.text, title), std::min(names, 4.4f)) << look.id;
                ASSERT_LE(inks.halo_large.a, inks.halo.a) << look.id;
                ASSERT_GE(reads(inks.accent, round), std::min(2.9f, names)) << look.id;
                ASSERT_EQ(brighter(mix(round, inks.text, inks.text.a), round), light) << look.id;
                const Color backed = ink.backed(glass, look.text);
                ASSERT_GE(reads(look.text, mix(tone, backed, backed.a)), panel) << look.id;
            }
        }
    }
}

// The quiet words stay behind the names there: nothing else tells the open tab
// of the full screen view from the others.
TEST(PageInk, NamesStandOutFromWhatIsSmallOnAnyBackdrop)
{
    const std::vector<BackdropTones> backdrops = any_backdrop();
    PageInk ink;
    int told = 0;
    for (const Theme &look : hui::ui::themes())
    {
        const Color page = page_of(look);
        const float usual = reads(own_text(look), page) / reads(own_muted(look), page);
        if (usual < 1.25f)
            continue; // the two are nearly one on the look's own page
        for (const BackdropTones &behind : backdrops)
        {
            ink.set_look(look, behind);
            const PageInks &inks = ink.inks();
            for (const Color tone : {behind.dark, behind.light})
            {
                const Color round = mix(tone, page, inks.halo.a);
                ASSERT_GE(reads(inks.text, round), reads(inks.muted, round) * 1.2f) << look.id;
                ++told;
            }
        }
    }
    EXPECT_GT(told, 1000);
}

// The edge is as strong as the backdrop is hard, and there is none where the
// words are read as they are: no more than that is done to a look.
TEST(PageInk, AnEdgeIsAsStrongAsTheBackdropIsHard)
{
    for (const Theme &look : hui::ui::themes())
    {
        SCOPED_TRACE(look.id);
        const Color page = page_of(look);
        const Color hard = furthest(look).r > 0.5f ? Color::rgb(0xffffff) : Color::rgb(0x000000);
        PageInk ink;
        ink.set_look(look, {page, page});
        EXPECT_FLOAT_EQ(ink.inks().halo.a, 0.0f);
        EXPECT_FLOAT_EQ(ink.inks().halo_large.a, 0.0f);
        const Color glass = look.surface.with_alpha(0.4f);
        EXPECT_TRUE(same(ink.backed(glass, look.text), glass));
        float last = 0.0f;
        for (int step = 1; step <= 20; ++step)
        {
            const Color tone = mix(page, hard, static_cast<float>(step) / 20.0f);
            ink.set_look(look, {tone, tone});
            const Color halo = ink.inks().halo;
            EXPECT_GE(halo.a, last - 0.03f);
            EXPECT_TRUE(same({halo.r, halo.g, halo.b, 1.0f}, page));
            last = halo.a;
        }
        EXPECT_GT(last, 0.6f);
    }
}

// Over a picture that hides it a backdrop counts for nothing: the inks and the
// veils are what the picture asks for, and the edge goes as that comes.
TEST(PageInk, OverAPictureTheBackdropIsNotSeen)
{
    for (const Theme &look : hui::ui::themes())
    {
        SCOPED_TRACE(look.id);
        const Color hard = furthest(look).r > 0.5f ? Color::rgb(0xffffff) : Color::rgb(0x000000);
        const Color page = page_of(look);
        const Color glass = look.surface.with_alpha(0.4f);
        for (const PictureTones &tones : {kNight, kSnow, kBoth, kDusk})
        {
            PageInk plain;
            plain.set_look(look, {page, page});
            PageInk ink;
            ink.set_look(look, {hard, hard});
            const PagePicture title{tones, 1.0f, kTitleVeil};
            float last = ink.inks().halo.a;
            EXPECT_GT(last, 0.0f);
            for (int step = 1; step <= 10; ++step)
            {
                ink.set_pictures(std::nullopt, title, static_cast<float>(step) / 10.0f);
                EXPECT_LE(ink.inks().halo.a, last);
                last = ink.inks().halo.a;
            }
            EXPECT_FLOAT_EQ(last, 0.0f);
            EXPECT_FLOAT_EQ(ink.inks().halo_large.a, 0.0f);
            plain.set_pictures(std::nullopt, title, 1.0f);
            EXPECT_TRUE(same(ink.inks().text, plain.inks().text));
            EXPECT_TRUE(same(ink.inks().muted, plain.inks().muted));
            EXPECT_EQ(ink.title_veil(), plain.title_veil());
            EXPECT_TRUE(same(ink.backed(glass, look.text), plain.backed(glass, look.text)));
            // Through a faint one it is seen still.
            ink.set_pictures(std::nullopt, PagePicture{tones, 0.2f, kTitleVeil}, 1.0f);
            EXPECT_GT(ink.inks().halo.a, 0.0f);
            // The player's own picture hides it as well, there from the start.
            const PagePicture own{tones, 1.0f, kOwnVeil};
            ink.set_pictures(own, std::nullopt, 0.0f);
            plain.set_pictures(own, std::nullopt, 0.0f);
            EXPECT_FLOAT_EQ(ink.inks().halo.a, 0.0f);
            EXPECT_TRUE(same(ink.inks().text, plain.inks().text));
            EXPECT_TRUE(same(ink.backed(glass, look.text), plain.backed(glass, look.text)));
        }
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
        const Color glass = look.surface.with_alpha(0.4f);
        const float panel =
            std::min(4.5f, 1.0f + 0.6f * (reads(look.text, mix(page, glass, glass.a)) - 1.0f)) *
            0.98f;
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
                            const Color backed = ink.backed(glass, look.text);
                            ASSERT_GE(reads(look.text, mix(ground, backed, backed.a)), panel)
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

// A grey that is a light one on its page is read on white as well, as a dark
// one, and on the greys between them not at all: it does not change sides.
TEST(PageInk, AVeilKeepsAnInkOnItsSide)
{
    const Color grey = Color::rgb(0x7a7a7a);
    const Color night = Color::rgb(0x000000);
    const Color snow = Color::rgb(0xffffff);
    ASSERT_GT(contrast_of(grey, snow), 4.2f);
    const float needed = hui::orion::veil_needed(grey, night, snow, 4.2f);
    EXPECT_GT(needed, 0.8f);
    EXPECT_GE(contrast_of(grey, mix(snow, night, needed)), 4.2f);
    // On a see-through panel it is the panel's colour there that counts.
    const Color glass = Color::rgb(0xffffff, 0.1f);
    const float on_glass = hui::orion::veil_needed(snow, night, snow, 4.5f, 0.0f, glass);
    const Color there = mix(mix(snow, night, on_glass), glass, glass.a);
    EXPECT_GE(contrast_of(snow, there), 4.5f);
    EXPECT_GT(on_glass, hui::orion::veil_needed(snow, night, snow, 4.5f));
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
