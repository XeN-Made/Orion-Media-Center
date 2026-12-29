// ORION Media Center - Tests: the darkest and the lightest tone of every backdrop.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gfx/backdrop_spec.hpp"

#include "orion/look.hpp"
#include "reading.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>

namespace
{

using hui::gfx::backdrop_tones;
using hui::gfx::BackdropMode;
using hui::gfx::BackdropSpec;
using hui::gfx::BackdropTones;
using hui::gfx::Color;

using Colours = std::array<std::uint32_t, 4>;

// A night, a day, a neon sign and a meadow.
constexpr Colours kPalettes[] = {
    {0x000000, 0x02040b, 0x16285e, 0x0a4a66},
    {0xf4f7fb, 0xe6eef8, 0xffffff, 0xffe9c8},
    {0x12041f, 0x6a1166, 0xff4fc8, 0xffd75a},
    {0x4a90d9, 0xbfe0ff, 0x3c9a50, 0x1c6a38},
};

BackdropSpec painted(BackdropMode mode, const Colours &colours)
{
    BackdropSpec spec;
    spec.mode = mode;
    for (std::size_t i = 0; i < colours.size(); ++i)
        spec.colors[i] = Color::rgb(colours[i]);
    return spec;
}

// How much light a colour gives off: 1 is black, 21 white.
float light_of(Color c)
{
    return hui::testing::contrast_of(c, Color::rgb(0x000000));
}

void expect_tone(Color tone, std::uint32_t wanted)
{
    const Color c = Color::rgb(wanted);
    EXPECT_NEAR(tone.r, c.r, 0.01f);
    EXPECT_NEAR(tone.g, c.g, 0.01f);
    EXPECT_NEAR(tone.b, c.b, 0.01f);
    EXPECT_FLOAT_EQ(tone.a, 1.0f);
}

// The colours a mode paints as they are somewhere on the screen are between its
// two tones, whatever they are.
TEST(BackdropTones, HoldEveryColourThatIsPaintedWhole)
{
    const struct
    {
        BackdropMode mode;
        std::array<bool, 4> whole;
    } modes[] = {
        {BackdropMode::gradient, {true, true, false, false}},
        {BackdropMode::aurora, {true, true, false, false}},
        {BackdropMode::grid, {true, true, true, true}}, // the lines and the sun
        {BackdropMode::stars, {true, true, false, false}},
        {BackdropMode::waves, {true, true, false, false}},
        {BackdropMode::bokeh, {true, true, false, false}},
        {BackdropMode::paper, {true, true, false, false}},
        {BackdropMode::dots, {true, true, false, false}},
        {BackdropMode::vista, {true, true, false, true}}, // the nearest ridge
    };
    for (const auto &one : modes)
    {
        for (const Colours &colours : kPalettes)
        {
            const BackdropTones tones = backdrop_tones(painted(one.mode, colours));
            for (std::size_t i = 0; i < colours.size(); ++i)
            {
                if (!one.whole[i])
                    continue;
                const float light = light_of(Color::rgb(colours[i]));
                EXPECT_LE(light_of(tones.dark), light + 0.01f)
                    << static_cast<int>(one.mode) << ", " << std::hex << colours[i];
                EXPECT_GE(light_of(tones.light), light - 0.01f)
                    << static_cast<int>(one.mode) << ", " << std::hex << colours[i];
            }
        }
    }
}

// And so is what its lights add to them: white ones on a black page say how
// much of it there is.
TEST(BackdropTones, HoldTheLightsOnThePage)
{
    BackdropSpec highlight = painted(BackdropMode::gradient, {0, 0, 0xffffff, 0});
    expect_tone(backdrop_tones(highlight).light, 0x000000);
    highlight.params[2] = 0.5f;
    expect_tone(backdrop_tones(highlight).light, 0x808080);
    expect_tone(backdrop_tones(highlight).dark, 0x000000);

    const auto lightest = [](BackdropMode mode, const Colours &colours)
    { return backdrop_tones(painted(mode, colours)).light; };
    expect_tone(lightest(BackdropMode::aurora, {0, 0, 0xffffff, 0}), 0x9e9e9e);
    expect_tone(lightest(BackdropMode::stars, {0, 0, 0xffffff, 0xffffff}), 0x999999);
    expect_tone(lightest(BackdropMode::paper, {0, 0, 0xffffff, 0}), 0x808080);
    expect_tone(lightest(BackdropMode::dots, {0, 0, 0xffffff, 0}), 0x595959);
    // The screen of a tube glows in its middle, and a little in its corners.
    const BackdropTones tube = backdrop_tones(painted(BackdropMode::phosphor, {0, 0xffffff, 0, 0}));
    expect_tone(tube.light, 0xffffff);
    expect_tone(tube.dark, 0x303030);
    // Where two ribbons cross, and discs lie over one another, in either colour.
    EXPECT_GT(light_of(lightest(BackdropMode::waves, {0, 0, 0xffffff, 0xffffff})), 7.0f);
    expect_tone(lightest(BackdropMode::bokeh, {0, 0, 0xffffff, 0}), 0x3d3d3d);
    expect_tone(lightest(BackdropMode::bokeh, {0, 0, 0, 0xffffff}), 0x3d3d3d);
}

// What takes light away counts as much: a white sky is grey in its corners, and
// black lines on a white floor are black.
TEST(BackdropTones, HoldTheShadesOnThePage)
{
    const auto darkest = [](BackdropMode mode, const Colours &colours)
    { return backdrop_tones(painted(mode, colours)).dark; };
    constexpr std::uint32_t kWhite = 0xffffff;
    expect_tone(darkest(BackdropMode::aurora, {kWhite, kWhite, kWhite, kWhite}), 0xa6a6a6);
    expect_tone(darkest(BackdropMode::grid, {kWhite, kWhite, kWhite, kWhite}), 0x666666);
    expect_tone(darkest(BackdropMode::grid, {kWhite, kWhite, 0, kWhite}), 0x000000);
}

// A vista has a sun of its own, whatever its colours are, and that has a light
// round it which on a blue sky is brighter still.
TEST(BackdropTones, HoldTheSun)
{
    const Colours dark = {0x101020, 0x101020, 0x101020, 0x101020};
    expect_tone(backdrop_tones(painted(BackdropMode::vista, dark)).light, 0xfff5d6);
    const Colours day = {0x4a90d9, 0xbfe0ff, 0x3c9a50, 0x1c6a38};
    EXPECT_GT(light_of(backdrop_tones(painted(BackdropMode::vista, day)).light),
              light_of(Color::rgb(0xfff5d6)));
}

// Without lights a page of one colour has that alone.
TEST(BackdropTones, AreOneOnAPlainPage)
{
    for (const BackdropMode mode : {BackdropMode::gradient, BackdropMode::stars,
                                    BackdropMode::bokeh, BackdropMode::paper, BackdropMode::dots})
    {
        SCOPED_TRACE(static_cast<int>(mode));
        const BackdropTones tones = backdrop_tones(painted(mode, {0x334455, 0x334455, 0, 0}));
        expect_tone(tones.dark, 0x334455);
        expect_tone(tones.light, 0x334455);
    }
}

// Every background a look can have is known here, one added later too: in white
// it is white somewhere. It is the same while it moves.
TEST(BackdropTones, AreKnownForEveryBackground)
{
    for (const hui::orion::Background &one : hui::orion::backgrounds())
    {
        SCOPED_TRACE(one.id);
        const BackdropTones white =
            backdrop_tones(painted(one.mode, {0xffffff, 0xffffff, 0xffffff, 0xffffff}));
        expect_tone(white.light, 0xffffff);
        BackdropSpec spec = painted(one.mode, kPalettes[2]);
        const BackdropTones still = backdrop_tones(spec);
        spec.time = 41.7f;
        const BackdropTones later = backdrop_tones(spec);
        EXPECT_EQ(light_of(still.dark), light_of(later.dark));
        EXPECT_EQ(light_of(still.light), light_of(later.light));
    }
}

// Where nothing is painted the screen is black.
TEST(BackdropTones, AreBlackWithoutABackdrop)
{
    for (const BackdropMode mode :
         {BackdropMode::none, BackdropMode::scanlines, BackdropMode::vignette})
    {
        const BackdropTones tones = backdrop_tones(painted(mode, kPalettes[1]));
        expect_tone(tones.dark, 0x000000);
        expect_tone(tones.light, 0x000000);
    }
}

} // namespace
