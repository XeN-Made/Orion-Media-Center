// ORION Media Center - Tests: the letters a cover wears while its title has no picture.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "component_fixture.hpp"
#include "orion/monogram.hpp"

#include <gtest/gtest.h>
#include <string>

namespace
{

class Monogram : public hui::testing::ComponentFixture
{
  protected:
    std::string of(const std::string &name)
    {
        return hui::orion::monogram(name, *canvas().fonts.display.font);
    }
};

TEST_F(Monogram, IsTheInitialsOfTheFirstTwoWords)
{
    EXPECT_EQ(of("Moth and Lantern"), "MA");
    EXPECT_EQ(of("brasswork"), "B");
    EXPECT_EQ(of("Lantern Row 3: The Long Way"), "LR");
    EXPECT_EQ(of("3D Harbour"), "3H");
    EXPECT_EQ(of("(The) Kiln"), "TK");
    EXPECT_EQ(of("Low-Tide Radio"), "LT");
    EXPECT_EQ(of(""), "");
    EXPECT_EQ(of(" ... !"), "");
}

TEST_F(Monogram, WhichDiscItIsIsNoPartOfTheName)
{
    EXPECT_EQ(of("Quiet Bay (Disc 2)"), "QB");
    EXPECT_EQ(of("Kiln (Europe) (Disc 1)"), "K");
    EXPECT_EQ(of("Kiln [b1]"), "K");
    EXPECT_EQ(of("Kiln (Reef) Moth"), "KR");
    EXPECT_EQ(of("(Kiln)"), "K");
}

// "Kestrél Bay" wore "KL": the "é" counted as the word's end.
TEST_F(Monogram, AnAccentOrAnApostropheDoesNotEndAWord)
{
    EXPECT_EQ(of("Kestr\xC3\xA9l Bay"), "KB");
    EXPECT_EQ(of("\xC3\x89lan Vital"), "\xC3\x89V");
    EXPECT_EQ(of("\xC3\xB6sszes j\xC3\xA1t\xC3\xA9k"), "\xC3\x96J") << "in capitals";
    EXPECT_EQ(of("Ember's Run"), "ER");
    EXPECT_EQ(of("Ember\xE2\x80\x99s Run"), "ER") << "the printed apostrophe";
    EXPECT_EQ(of("'Neath the Pines"), "NT");
    EXPECT_EQ(of("O'Hara Bridge"), "OB");
}

TEST_F(Monogram, SignsAreNotLetters)
{
    EXPECT_EQ(of("Farlight \xE2\x80\x93 Reef"), "FR") << "a dash";
    EXPECT_EQ(of("\xE2\x80\x9CKiln\xE2\x80\x9D Reef"), "KR") << "quotation marks";
    EXPECT_EQ(of("Kiln\xE2\x84\xA2 Reef\xC2\xAE"), "KR") << "trade marks";
    EXPECT_EQ(of("Reef \xC3\x97 Kiln"), "RK") << "a times sign";
    EXPECT_EQ(of("Tide Ⅱ： The Long Night"), "TT") << "a colon as wide as a Kanji";
    EXPECT_EQ(of("［Reef］ ｜Kiln～"), "RK") << "wide brackets";
    EXPECT_EQ(of("Reef ꞉ Kiln"), "RK") << "a colon for file names";
}

TEST_F(Monogram, OtherScriptsHaveInitialsTooWhereTheFaceHasThem)
{
    EXPECT_EQ(of("\xD0\xBC\xD0\xBE\xD1\x80\xD0\xB5 \xD0\xBE\xD0\xB3\xD0\xBD\xD0\xB8"),
              "\xD0\x9C\xD0\x9E")
        << "Cyrillic";
    // Romanian's letters are drawn with another accent than their own, and a
    // letter's accent may be a character of its own.
    EXPECT_EQ(of("șoim Țară"), "ȘȚ");
    EXPECT_EQ(of("e\u0301lan V\u0301ital"), "EV");
    // A face without the letter would draw a "?" for it.
    const std::uint32_t no_such = 0x13000; // a hieroglyph
    ASSERT_FALSE(canvas().fonts.display.font->has_glyph(no_such));
    EXPECT_EQ(of("\xF0\x93\x80\x80 Reef"), "R");
    EXPECT_EQ(of("\xF0\x93\x80\x80"), "");
}

} // namespace
