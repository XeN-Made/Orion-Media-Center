// ORION Media Center - Tests: how a game's disc, cartridge, card or disk is drawn.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/medium_art.hpp"

#include "font_loader.hpp"
#include "reading.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

namespace hui
{
namespace
{

using gfx::Rect;
using orion::MediumArt;

constexpr std::uint32_t kCover = 70;
constexpr std::uint32_t kPrint = 71;
constexpr std::uint32_t kPicture = 72;

// One system for each way of drawing one, and the console titles' disc.
constexpr const char *kSystems[] = {
    "",
    "Nintendo - GameCube",
    "Sony - PlayStation Portable",
    "Sony - PlayStation Vita",
    "Nintendo - Nintendo 3DS",
    "Nintendo - Nintendo Entertainment System",
    "Nintendo - Family Computer Disk System",
    "Nintendo - Super Nintendo Entertainment System",
    "Nintendo - Nintendo 64",
    "Nintendo - Game Boy",
    "Nintendo - Game Boy Advance",
    "Sega - SG-1000",
    "NEC - PC Engine - TurboGrafx 16",
    "Commodore - 64",
    "Commodore - Amiga",
    "Sinclair - ZX Spectrum",
    "Atari - Lynx",
    "FBNeo - Arcade Games",
    "Something - Else",
};

class MediumArtTest : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        list_.keep_text(true);
    }
    // The shapes of a list that show this texture. (A plain one joins the
    // run it is drawn in, whatever texture that has.)
    int shows(std::uint32_t texture) const
    {
        int count = 0;
        for (const gfx::Run &run : list_.runs())
        {
            for (std::uint32_t i = run.first; i < run.first + run.count; ++i)
            {
                const gfx::Instance &shape = list_.instances()[i];
                const bool quad =
                    static_cast<gfx::Shape>(static_cast<int>(shape.params[3])) == gfx::Shape::quad;
                count += run.texture == texture && quad && shape.params[0] > 0.5f ? 1 : 0;
            }
        }
        return count;
    }
    bool writes(const std::string &text) const
    {
        const std::vector<std::string> &all = list_.kept_text();
        return std::find(all.begin(), all.end(), text) != all.end();
    }
    void draw(const MediumArt &art, const Rect &r)
    {
        list_.clear();
        orion::draw_medium(list_, fonts_, r, art);
    }
    // Upright, 300 pixels wide.
    void draw(const MediumArt &art)
    {
        draw(art, {400.0f, 300.0f, 300.0f, 300.0f / orion::medium_aspect(art)});
    }
    static MediumArt art_of(const char *system)
    {
        MediumArt art;
        art.shape = library::medium_shape_of(system);
        art.name = "Amber Vault";
        art.mark = orion::medium_mark(system);
        return art;
    }

    gfx::Font regular_ = testing::load_font("inter-regular");
    gfx::Font semibold_ = testing::load_font("inter-semibold");
    gfx::Font hand_ = testing::load_font("patrick-hand");
    ui::Fonts fonts_{{&regular_, 10}, {&semibold_, 11}, {&semibold_, 11},
                     {&regular_, 10}, {&regular_, 10},  {&hand_, 12}};
    gfx::DrawList list_;
};

// A disc wore the cover once: the front of the case it lay in, a second time.
TEST_F(MediumArtTest, ADiscNeverWearsTheCoverAndACartridgeDoes)
{
    for (const char *system : kSystems)
    {
        SCOPED_TRACE(system);
        MediumArt art = art_of(system);
        art.cover = kCover;
        draw(art);
        const bool disc = art.shape.kind == library::MediumKind::disc ||
                          art.shape.kind == library::MediumKind::umd;
        EXPECT_EQ(shows(kCover) == 0, disc);
        // It says which game it is all the same.
        if (disc)
            EXPECT_TRUE(writes("Amber Vault"));
    }
}

// Its own picture, once it is in, is all there is of it: at its own shape.
TEST_F(MediumArtTest, ItsOwnPictureTakesTheDrawnOnesPlace)
{
    for (const char *system : kSystems)
    {
        SCOPED_TRACE(system);
        MediumArt art = art_of(system);
        art.cover = kCover;
        art.print = kPrint;
        const float made = art.shape.width / art.shape.height;
        EXPECT_FLOAT_EQ(orion::medium_aspect(art), made);
        art.picture = kPicture;
        art.picture_aspect = made * 1.1f;
        art.picture_in = 0.5f; // on its way: both
        EXPECT_NEAR(orion::medium_aspect(art), made * 1.05f, 0.001f);
        draw(art);
        EXPECT_EQ(shows(kPicture), 1);
        const std::size_t both = list_.instances().size();
        art.picture_in = 1.0f;
        EXPECT_NEAR(orion::medium_aspect(art), made * 1.1f, 0.001f);
        draw(art);
        EXPECT_EQ(shows(kPicture), 1);
        // A cartridge's is all there is. A disc's lies on the metal, for the
        // pictures whose rim is clear, and has its hole and its light.
        if (art.shape.kind == library::MediumKind::disc)
        {
            const gfx::Run &first = list_.runs().front();
            const gfx::Instance &metal = list_.instances()[first.first];
            EXPECT_LT(metal.params[0], 0.5f); // no picture on it
            EXPECT_GT(metal.color_top[3], 0.9f);
            EXPECT_NEAR(metal.border_color[0] - metal.rect[0], 300.0f, 8.0f);
        }
        else
            EXPECT_EQ(list_.instances().size(), 1u);
        EXPECT_EQ(shows(kCover), 0);
        EXPECT_EQ(shows(kPrint), 0);
        EXPECT_TRUE(list_.kept_text().empty());
        EXPECT_LT(list_.instances().size(), both);
    }
}

// A console title's disc wears the picture the home screen shows behind it;
// the name it had without one goes.
TEST_F(MediumArtTest, APrintCoversADiscAndNothingElse)
{
    for (const char *system : kSystems)
    {
        SCOPED_TRACE(system);
        MediumArt art = art_of(system);
        art.print = kPrint;
        const bool disc = art.shape.kind == library::MediumKind::disc ||
                          art.shape.kind == library::MediumKind::umd;
        draw(art);
        EXPECT_EQ(shows(kPrint), disc ? 1 : 0);
        EXPECT_EQ(list_.kept_text().empty(), disc);
        art.print_in = 0.0f; // not come in yet
        draw(art);
        EXPECT_EQ(shows(kPrint), 0);
        EXPECT_FALSE(list_.kept_text().empty());
    }
}

// Every kind, upright and lying nearly flat, small and large, with pictures
// and without: something is drawn, all of it numbers, and all of it where it
// was asked for (a disc's hub, a cartridge's step out by no more than a hair).
TEST_F(MediumArtTest, StaysWhereItIsAskedFor)
{
    for (const char *system : kSystems)
    {
        for (const std::uint32_t cover : {0u, kCover})
        {
            for (const Rect &r :
                 {Rect{100.0f, 200.0f, 420.0f, 0.0f}, Rect{900.0f, 40.0f, 60.0f, 0.0f},
                  Rect{300.0f, 500.0f, 320.0f, 68.0f}})
            {
                SCOPED_TRACE(std::string(system) + ", " + std::to_string(cover) + ", " +
                             std::to_string(r.w));
                MediumArt art = art_of(system);
                art.cover = cover;
                art.cover_aspect = 0.72f;
                Rect in = r;
                if (in.h <= 0.0f)
                    in.h = in.w / orion::medium_aspect(art);
                draw(art, in);
                ASSERT_FALSE(list_.empty());
                const float slack = std::max(6.0f, in.w * 0.05f);
                for (const gfx::Instance &shape : list_.instances())
                {
                    for (const float number : shape.rect)
                        ASSERT_TRUE(std::isfinite(number));
                    const auto kind = static_cast<gfx::Shape>(static_cast<int>(shape.params[3]));
                    if (kind == gfx::Shape::arc)
                        continue; // its rect is the whole circle's
                    ASSERT_GE(shape.rect[0], in.x - slack);
                    ASSERT_GE(shape.rect[1], in.y - slack);
                    ASSERT_LE(shape.rect[0], in.x + in.w + slack);
                    ASSERT_LE(shape.rect[1], in.y + in.h + slack);
                }
            }
        }
    }
    // Nothing to draw on.
    draw(art_of(""), {10.0f, 10.0f, 0.4f, 40.0f});
    EXPECT_TRUE(list_.empty());
}

// Laid down to go into a slot, what is written on it is gone before it
// would stand up from it.
TEST_F(MediumArtTest, TheLightWandersOverADiscAsItTurns)
{
    const auto drawn = [this](const char *system, float light)
    {
        MediumArt art = art_of(system);
        art.light = light;
        draw(art);
        return list_.instances();
    };
    const auto moved = [&](const char *system)
    {
        const auto before = drawn(system, -0.95f);
        const auto after = drawn(system, 0.4f);
        EXPECT_EQ(before.size(), after.size());
        int count = 0;
        for (std::size_t i = 0; i < before.size() && i < after.size(); ++i)
            count += std::memcmp(&before[i], &after[i], sizeof(gfx::Instance)) != 0 ? 1 : 0;
        return count;
    };
    // The two wedges, and nothing that is printed on it.
    const int wedges = moved("");
    EXPECT_GT(wedges, 4);
    EXPECT_LT(wedges, static_cast<int>(drawn("", 0.0f).size()) / 2);
    EXPECT_EQ(moved("Nintendo - Nintendo 64"), 0);
}

TEST_F(MediumArtTest, WhatIsWrittenFadesAsItLiesDown)
{
    for (const char *system : {"", "Commodore - Amiga", "Nintendo - Nintendo 64"})
    {
        SCOPED_TRACE(system);
        const MediumArt art = art_of(system);
        const float whole = 300.0f / orion::medium_aspect(art);
        draw(art, {400.0f, 300.0f, 300.0f, whole * 0.9f});
        ASSERT_TRUE(writes("Amber Vault"));
        const auto alpha = [&]
        {
            const gfx::DrawList::Glyphs glyphs = list_.kept_text_glyphs().front();
            return list_.instances()[glyphs.first].color_top[3];
        };
        const float upright = alpha();
        draw(art, {400.0f, 300.0f, 300.0f, whole * 0.7f});
        ASSERT_TRUE(writes("Amber Vault"));
        EXPECT_LT(alpha(), upright * 0.7f);
        draw(art, {400.0f, 300.0f, 300.0f, whole * 0.5f});
        EXPECT_TRUE(list_.kept_text().empty());
    }
}

// The name of a game with no picture at all is read on whatever colours it
// has, on a disc as on a label.
TEST_F(MediumArtTest, TheNameIsReadOnEveryColour)
{
    for (const std::uint32_t colour :
         {0xf5f5f0u, 0xffd84au, 0x7fc8ffu, 0x808080u, 0xb03030u, 0x203a7au, 0x0b0c10u})
    {
        for (const char *system : {"", "Sony - PlayStation 2", "Nintendo - Nintendo 64",
                                   "Nintendo - Switch", "NEC - PC Engine - TurboGrafx 16"})
        {
            SCOPED_TRACE(std::string(system) + ", " + std::to_string(colour));
            MediumArt art = art_of(system);
            art.top = gfx::Color::rgb(colour);
            art.bottom = gfx::mix(gfx::Color::rgb(colour), gfx::Color::rgb(0x000000), 0.35f);
            draw(art);
            int read = 0;
            for (const testing::Reading &text :
                 testing::FrameReader(list_, gfx::Color::rgb(0x04050c)).read())
            {
                if (text.text != "Amber Vault")
                    continue;
                ++read;
                EXPECT_GT(text.contrast, 3.0f);
                EXPECT_GT(text.box.x, 400.0f);
                EXPECT_LT(text.box.x + text.box.w, 700.0f);
            }
            EXPECT_EQ(read, 1);
        }
    }
}

// Box art of about the label's shape fills it, a little cut; a square cover
// on a wide label stands on it whole, over a dimmed copy of itself.
TEST_F(MediumArtTest, ACoverOfAnotherShapeIsWholeOnItsLabel)
{
    const auto shapes = [&]
    {
        std::vector<gfx::Instance> all;
        for (const gfx::Run &run : list_.runs())
        {
            for (std::uint32_t i = run.first; i < run.first + run.count; ++i)
            {
                if (run.texture == kCover && list_.instances()[i].params[0] > 0.5f)
                    all.push_back(list_.instances()[i]);
            }
        }
        return all;
    };
    MediumArt art = art_of("Nintendo - Game Boy Advance");
    art.cover = kCover;
    art.cover_aspect = 1.0f;
    draw(art);
    std::vector<gfx::Instance> covers = shapes();
    ASSERT_EQ(covers.size(), 2u);
    EXPECT_LT(covers[0].color_top[0], 0.5f); // the copy behind it
    EXPECT_FLOAT_EQ(covers[1].color_top[0], 1.0f);
    EXPECT_FLOAT_EQ(covers[1].extra[0], 0.0f);
    EXPECT_FLOAT_EQ(covers[1].extra[1], 0.0f);
    EXPECT_FLOAT_EQ(covers[1].extra[2], 1.0f);
    EXPECT_FLOAT_EQ(covers[1].extra[3], 1.0f);
    EXPECT_NEAR(covers[1].border_color[0] - covers[1].rect[0],
                covers[1].border_color[1] - covers[1].rect[1], 0.5f);
    art.cover_aspect = 1.9f;
    draw(art);
    covers = shapes();
    ASSERT_EQ(covers.size(), 1u);
    EXPECT_FLOAT_EQ(covers[0].color_top[0], 1.0f);
}

// A name a little too long for its place is made smaller before any of it is
// left out.
TEST_F(MediumArtTest, ANameIsMadeSmallerBeforeItIsCut)
{
    for (const char *system : {"", "Nintendo - Nintendo 64", "Nintendo - Switch"})
    {
        SCOPED_TRACE(system);
        MediumArt art = art_of(system);
        art.name = "Captain Merriweather and the Clockwork Sea";
        draw(art);
        std::string all;
        for (const std::string &line : list_.kept_text())
            all += (all.empty() ? "" : " ") + line;
        EXPECT_NE(all.find(art.name), std::string::npos) << all;
    }
}

// Which disc it is, is written on it: neither cut off a long name nor broken
// over two lines.
TEST_F(MediumArtTest, ADiscSaysWhichOneItIs)
{
    for (const char *system : {"", "Sony - PlayStation", "Nintendo - GameCube"})
    {
        for (const char *name :
             {"Quiet Bay (Disc 2)", "Long Evening on the Northern Railway (Disc 2)",
              "The Extraordinary Expedition of Captain Merriweather and the Clockwork Sea, Told "
              "Again from Its Beginning (Disc 2)"})
        {
            SCOPED_TRACE(std::string(system) + ": " + name);
            MediumArt art = art_of(system);
            art.name = name;
            draw(art);
            const std::vector<std::string> &all = list_.kept_text();
            EXPECT_TRUE(std::any_of(all.begin(), all.end(), [](const std::string &line)
                                    { return line.ends_with("(Disc 2)"); }))
                << ::testing::PrintToString(all);
        }
    }
}

// A long name is made smaller and set in lines, not run over the edge.
TEST_F(MediumArtTest, ALongNameStaysOnIt)
{
    for (const char *system : kSystems)
    {
        SCOPED_TRACE(system);
        MediumArt art = art_of(system);
        art.name = "The Extraordinary Expedition of Captain Merriweather and the Clockwork Sea";
        draw(art);
        ASSERT_FALSE(list_.kept_text().empty());
        for (const testing::Reading &text :
             testing::FrameReader(list_, gfx::Color::rgb(0x04050c)).read())
        {
            EXPECT_GE(text.box.x, 400.0f) << text.text;
            EXPECT_LE(text.box.x + text.box.w, 700.0f) << text.text;
        }
    }
}

// A disc is narrower toward its top: of a name in two lines the upper one
// ran out over its silver rim. Every letter is on the print, and none on the
// clear ring round the hole.
TEST_F(MediumArtTest, ANameStaysInsideItsDisc)
{
    for (const char *system : {"", "Nintendo - GameCube", "Sony - PlayStation Portable"})
    {
        for (const char *name :
             {"Amber", "Amber Vault", "Amber Vault - Road to Ember", "Kestrel Dunes Quartet",
              "Kestrel Dunes Quartet - Vault of Farlight", "Wanderer - Willows / Evolved",
              "The Extraordinary Expedition of Captain Merriweather and the Clockwork Sea"})
        {
            SCOPED_TRACE(std::string(system) + ", " + name);
            MediumArt art = art_of(system);
            art.name = name;
            draw(art);
            // 300 pixels wide at (400, 300); the PSP's disc lies in a shell.
            const bool shell = art.shape.kind == library::MediumKind::umd;
            const float mm = 300.0f / art.shape.width;
            const float middle_y = 300.0f + art.shape.height * 0.5f * mm;
            const float radius = (art.shape.height * 0.5f - (shell ? 3.0f : 0.0f)) * mm;
            const float hub = (shell ? 10.5f : 20.0f) * mm;
            int lines = 0;
            for (const testing::Reading &text :
                 testing::FrameReader(list_, gfx::Color::rgb(0x04050c)).read())
            {
                if (text.text == art.mark)
                    continue;
                ++lines;
                const Rect ink = testing::ink_of(text, fonts_.semibold);
                EXPECT_GT(ink.h, 8.0f) << text.text;
                for (const float x : {ink.x, ink.x + ink.w})
                {
                    for (const float y : {ink.y, ink.y + ink.h})
                        EXPECT_LT(std::hypot(x - 550.0f, y - middle_y), radius - 1.0f) << text.text;
                }
                EXPECT_LT(ink.y + ink.h, middle_y - hub + 1.0f) << text.text;
            }
            EXPECT_GE(lines, 1);
            EXPECT_LE(lines, 2);
        }
    }
}

// One line stands in the middle of what is printed over the hub. Two stand as
// much lower as the upper one needs to be as wide, and as large as the one.
TEST_F(MediumArtTest, TwoLinesOfANameStandLowerNotSmaller)
{
    struct Lines
    {
        int count = 0;
        float up = 0.0f; // their middle, above the disc's, in millimetres
        float size = 0.0f;
    };
    const auto set = [&](const char *name)
    {
        MediumArt art = art_of("");
        art.name = name;
        draw(art);
        const float mm = 300.0f / art.shape.width;
        const float middle = 300.0f + art.shape.height * 0.5f * mm;
        Lines lines;
        float top = 1e9f;
        float bottom = 0.0f;
        for (const testing::Reading &text :
             testing::FrameReader(list_, gfx::Color::rgb(0x04050c)).read())
        {
            if (text.text == art.mark)
                continue;
            const Rect ink = testing::ink_of(text, fonts_.semibold);
            top = std::min(top, ink.y);
            bottom = std::max(bottom, ink.y + ink.h);
            lines.size = text.box.h;
            ++lines.count;
        }
        lines.up = (middle - (top + bottom) * 0.5f) / mm;
        return lines;
    };
    const Lines one = set("Amber Vault");
    const Lines two = set("Amber Vault Amber Vault"); // (the same letters)
    ASSERT_EQ(one.count, 1);
    ASSERT_EQ(two.count, 2);
    EXPECT_NEAR(one.up, (20.0f + 58.2f) * 0.52f, 1.5f);
    EXPECT_LT(two.up, one.up - 3.0f);
    EXPECT_NEAR(two.size, one.size, 0.1f);
}

// Nothing lies over what is written on it: a tape's window hid the game's
// name, and two grooves ran through the system's on a card with a long label.
// And the game's name stands on it once.
TEST_F(MediumArtTest, NothingLiesOverWhatIsWrittenOnIt)
{
    for (const char *system : kSystems)
    {
        for (const std::uint32_t cover : {0u, kCover})
        {
            SCOPED_TRACE(std::string(system) + ", " + std::to_string(cover));
            MediumArt art = art_of(system);
            art.cover = cover;
            for (const char *name : {"Amber Vault", "The Thousand Lanterns of the Northern Shore"})
            {
                art.name = name;
                draw(art);
                for (const testing::Reading &text :
                     testing::FrameReader(list_, gfx::Color::rgb(0x04050c)).read())
                    EXPECT_GT(text.seen, 0.8f) << text.text;
            }
            art.name = "Amber Vault";
            draw(art);
            EXPECT_LE(std::count(list_.kept_text().begin(), list_.kept_text().end(), art.name), 1);
        }
    }
}

TEST_F(MediumArtTest, PlasticHasTheMachinesName)
{
    EXPECT_EQ(orion::medium_mark("Nintendo - Game Boy Advance"), "GAME BOY ADVANCE");
    EXPECT_EQ(orion::medium_mark("Sega - Mega Drive - Genesis"), "GENESIS");
    EXPECT_EQ(orion::medium_mark("Nintendo - Nintendo Entertainment System"), "NES");
    EXPECT_EQ(orion::medium_mark("Nintendo - Super Nintendo Entertainment System"), "SUPER NES");
    EXPECT_EQ(orion::medium_mark("Nintendo - Family Computer Disk System"), "DISK SYSTEM");
    EXPECT_EQ(orion::medium_mark("Sega - Master System - Mark III"), "MASTER SYSTEM");
    EXPECT_EQ(orion::medium_mark("MAME"), "MAME");
    EXPECT_EQ(orion::medium_mark(""), "");
    draw(art_of("Nintendo - Game Boy Advance"));
    EXPECT_TRUE(writes("GAME BOY ADVANCE"));
    draw(art_of("Sony - PlayStation 2"));
    EXPECT_TRUE(writes("PLAYSTATION 2"));
}

} // namespace
} // namespace hui
