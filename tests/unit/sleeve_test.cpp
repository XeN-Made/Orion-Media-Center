// ORION Media Center - Tests: a full cover put together from a back, a spine and a front.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/sleeve.hpp"

#include <gtest/gtest.h>

namespace hui
{
namespace
{

library::Image plain(int width, int height, std::uint8_t r, std::uint8_t g, std::uint8_t b)
{
    library::Image image;
    image.width = width;
    image.height = height;
    for (int i = 0; i < width * height; ++i)
    {
        image.rgba.push_back(r);
        image.rgba.push_back(g);
        image.rgba.push_back(b);
        image.rgba.push_back(255);
    }
    return image;
}

std::uint8_t red_at(const library::Image &image, int x, int y)
{
    return image.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width) +
                       static_cast<std::size_t>(x)) *
                      4];
}

TEST(Sleeve, IsLaidOutAsItsCaseIsMade)
{
    const library::CaseShape shape = library::case_shape_of("Sony - PlayStation 2");
    const library::Image sleeve = library::compose_sleeve(
        plain(24, 34, 200, 0, 0), plain(2, 24, 100, 0, 0), plain(51, 73, 50, 0, 0), shape, 380);
    ASSERT_EQ(sleeve.height, 380);
    // Back, spine and front at the case's widths: where sleeve_parts looks.
    const library::SleeveParts parts = library::sleeve_parts(shape);
    const auto column = [&](float fraction)
    { return static_cast<int>(fraction * static_cast<float>(sleeve.width)); };
    EXPECT_EQ(red_at(sleeve, column(parts.spine_from) - 3, 190), 200);
    EXPECT_EQ(red_at(sleeve, column((parts.spine_from + parts.spine_to) * 0.5f), 190), 100);
    EXPECT_EQ(red_at(sleeve, column(parts.spine_to) + 3, 190), 50);
    EXPECT_EQ(red_at(sleeve, 0, 0), 200);
    EXPECT_EQ(red_at(sleeve, sleeve.width - 1, 379), 50);
    EXPECT_EQ(sleeve.rgba.size(), static_cast<std::size_t>(sleeve.width) * 380u * 4u);
}

TEST(Sleeve, FillsAMissingSpineAndRefusesAMissingFace)
{
    const library::CaseShape shape = library::case_shape_of("Sony - PlayStation 2");
    const library::Image none;
    const library::Image sleeve =
        library::compose_sleeve(plain(8, 8, 200, 0, 0), none, plain(8, 8, 50, 0, 0), shape, 100);
    ASSERT_GT(sleeve.width, 0);
    EXPECT_EQ(red_at(sleeve, sleeve.width / 2, 50), 100); // the back's colour, halved
    EXPECT_EQ(library::compose_sleeve(none, none, plain(8, 8, 1, 1, 1), shape, 100).width, 0);
    EXPECT_EQ(library::compose_sleeve(plain(8, 8, 1, 1, 1), none, none, shape, 100).width, 0);
    EXPECT_EQ(
        library::compose_sleeve(plain(8, 8, 1, 1, 1), none, plain(8, 8, 1, 1, 1), shape, 0).width,
        0);
}

TEST(Sleeve, NamesAGameAsTheOplDatabaseDoes)
{
    EXPECT_EQ(library::opl_art_id("SLUS-21678"), "SLUS_216.78");
    EXPECT_EQ(library::opl_art_id("slus_216.78"), "SLUS_216.78");
    EXPECT_EQ(library::opl_art_id("SCES50000"), "SCES_500.00");
    EXPECT_EQ(library::opl_art_id(""), "");
    EXPECT_EQ(library::opl_art_id("ALZE01"), "");
    EXPECT_EQ(library::opl_art_id("SLUS-2167"), "");
    EXPECT_EQ(library::opl_art_id("SLUS-21678/../x"), "");
    EXPECT_EQ(library::opl_art_url("SLUS-21678", "COV2"),
              "https://raw.githubusercontent.com/Luden02/psx-ps2-opl-art-database/main/PS2/"
              "SLUS_216.78/SLUS_216.78_COV2.png");
    EXPECT_EQ(library::opl_art_url("nothing", "COV2"), "");
    EXPECT_EQ(library::opl_art_url("SCUS-94163", "LAB", "PS1"),
              "https://raw.githubusercontent.com/Luden02/psx-ps2-opl-art-database/main/PS1/"
              "SCUS_941.63/SCUS_941.63_LAB.png");
}

} // namespace
} // namespace hui
