// ORION Media Center - Tests: decoding title icons.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/save_file.hpp"
#include "library/icon.hpp"

#include <gtest/gtest.h>

#include <string>

namespace hui
{
namespace
{

// A 256 x 256 RGB PNG: a vertical gradient from (24, 18, 64) with an amber
// disc of (255, 196, 92) in the middle.
std::string starfall_icon()
{
    std::string bytes;
    EXPECT_TRUE(save::read_file(std::string(HUI_SOURCE_DIR) +
                                    "/tests/fixtures/library/homebrew/PPSA90101/sce_sys/icon0.png",
                                &bytes));
    return bytes;
}

const std::uint8_t *pixel(const library::Image &image, int x, int y)
{
    return image.rgba.data() + (static_cast<std::size_t>(y) * image.width + x) * 4;
}

// A GIF of 29 bytes whose header claims side x side pixels (it holds one).
std::string claiming_gif(int side)
{
    std::string file = "GIF89a";
    for (int i = 0; i < 2; ++i)
    {
        file.push_back(static_cast<char>(side & 255));
        file.push_back(static_cast<char>(side >> 8));
    }
    file += std::string("\0\0\0", 3);
    file += std::string(",\0\0\0\0\1\0\1\0\0\2\2\x44\1\0;", 16);
    return file;
}

// A JPEG of 37 bytes whose frame header claims side x side pixels.
std::string claiming_jpeg(int side)
{
    std::string file("\xff\xd8\xff\xc0\x00\x11\x08", 7);
    for (int i = 0; i < 2; ++i)
    {
        file.push_back(static_cast<char>(side >> 8));
        file.push_back(static_cast<char>(side & 255));
    }
    file += std::string("\x03\x01\x22\x00\x02\x11\x00\x03\x11\x00", 10);
    file += std::string("\xff\xda\x00\x0c\x03\x01\x00\x02\x00\x03\x00\x00\x3f\x00\xff\xd9", 16);
    return file;
}

TEST(Icon, DecodesToOpaqueRgbaTopRowFirst)
{
    library::Image image;
    ASSERT_TRUE(library::decode_png(starfall_icon(), 256, &image));
    EXPECT_EQ(image.width, 256);
    EXPECT_EQ(image.height, 256);
    ASSERT_EQ(image.rgba.size(), 256u * 256u * 4u);
    const std::uint8_t *corner = pixel(image, 0, 0);
    EXPECT_EQ(corner[0], 24);
    EXPECT_EQ(corner[1], 18);
    EXPECT_EQ(corner[2], 64);
    EXPECT_EQ(corner[3], 255); // RGB gains an opaque alpha
    const std::uint8_t *centre = pixel(image, 128, 128);
    EXPECT_EQ(centre[0], 255);
    EXPECT_EQ(centre[1], 196);
    EXPECT_EQ(centre[2], 92);
}

TEST(Icon, ShrinksByAWholeFactor)
{
    library::Image half;
    ASSERT_TRUE(library::decode_png(starfall_icon(), 128, &half));
    EXPECT_EQ(half.width, 128);
    EXPECT_EQ(half.height, 128);
    EXPECT_EQ(pixel(half, 64, 64)[0], 255);

    // 256 does not fit in 100 at a factor of 2; 3 gives 85.
    library::Image third;
    ASSERT_TRUE(library::decode_png(starfall_icon(), 100, &third));
    EXPECT_EQ(third.width, 85);
    EXPECT_EQ(third.height, 85);
}

// PS5SX2's covers are JPEGs (covers/<serial>.jpg): they decode too.
TEST(Icon, DecodesAJpeg)
{
    std::string bytes;
    ASSERT_TRUE(
        save::read_file(std::string(HUI_SOURCE_DIR) + "/tests/fixtures/images/cover.jpg", &bytes));
    library::Image image;
    ASSERT_TRUE(library::decode_png(bytes, 256, &image));
    EXPECT_EQ(image.width, 32);
    EXPECT_EQ(image.height, 16);
    const std::uint8_t *middle = pixel(image, 16, 8);
    EXPECT_NEAR(middle[0], 48, 4);
    EXPECT_NEAR(middle[1], 112, 4);
    EXPECT_NEAR(middle[2], 208, 4);
    EXPECT_EQ(middle[3], 255);
}

TEST(Icon, RefusesWhatIsNotAPng)
{
    library::Image image;
    EXPECT_FALSE(library::decode_png("", 256, &image));
    EXPECT_FALSE(library::decode_png("not a picture at all", 256, &image));
    std::string truncated = starfall_icon();
    truncated.resize(truncated.size() / 3);
    EXPECT_FALSE(library::decode_png(truncated, 256, &image));
    EXPECT_TRUE(image.rgba.empty());
    EXPECT_EQ(image.width, 0);
}

// The decoders allocate for the size a header claims before they read a
// pixel: these few bytes used to cost 0.76 GB (the JPEG, which then counted
// as decoded) and 0.55 GB (the GIF).
TEST(Icon, RefusesAPictureThatClaimsMorePixelsThanAnyHas)
{
    library::Image image;
    EXPECT_FALSE(library::decode_png(claiming_jpeg(12000), 256, &image));
    EXPECT_STREQ(library::png_failure(), "claims too many pixels");
    EXPECT_TRUE(image.rgba.empty());
    // A GIF costs more for each pixel, so it is held to less.
    EXPECT_FALSE(library::decode_png(claiming_gif(8000), 256, &image));
    EXPECT_STREQ(library::png_failure(), "claims too many pixels");
    // The reason is the last picture's, not one before it.
    ASSERT_TRUE(library::decode_png(starfall_icon(), 256, &image));
    EXPECT_STRNE(library::png_failure(), "claims too many pixels");
    EXPECT_FALSE(library::decode_png("not a picture at all", 256, &image));
    EXPECT_STRNE(library::png_failure(), "claims too many pixels");
}

} // namespace
} // namespace hui
