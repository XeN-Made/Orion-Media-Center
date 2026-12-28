// ORION Media Center - Tests: a line that stays on screen, said again in another language.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/i18n.hpp"
#include "orion/kept_line.hpp"

#include <gtest/gtest.h>

#include <string>

namespace hui
{
namespace
{

class KeptLine : public ::testing::Test
{
  protected:
    KeptLine()
    {
        other_.strings = {{"{0} game", "{0} Spiel"}, {"{0} games", "{0} Spiele"}};
    }
    ~KeptLine() override
    {
        i18n::use(nullptr);
    }
    i18n::Language other_;
};

// It is in the language in use as it is said, and stays so until it is asked
// for again.
TEST_F(KeptLine, IsSaidAgainInTheLanguageInUse)
{
    orion::KeptLine line;
    EXPECT_EQ(line.text(), "");
    line.say_again(); // nothing was said
    EXPECT_EQ(line.text(), "");
    {
        long long games = 2;
        line.say([games]() { return i18n::plural(games, "{0} game", "{0} games"); });
        games = 7; // the line keeps what it was said with
        EXPECT_EQ(games, 7);
    }
    EXPECT_EQ(line.text(), "2 games");
    i18n::use(&other_);
    EXPECT_EQ(line.text(), "2 games");
    line.say_again();
    EXPECT_EQ(line.text(), "2 Spiele");

    // Something newer takes its place, in the language in use at once.
    line.say([]() { return i18n::plural(1, "{0} game", "{0} games"); });
    EXPECT_EQ(line.text(), "1 Spiel");
    i18n::use(nullptr);
    line.say_again();
    EXPECT_EQ(line.text(), "1 game");
}

} // namespace
} // namespace hui
