// ORION Media Center - Tests: decoding title icons.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/save_file.hpp"
#include "library/icon.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <thread>
#include <vector>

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

// A JPEG of 37 bytes whose frame header claims width x height pixels, its
// colours at half the size each way (as cameras write them) or at the full.
std::string claiming_jpeg(int width, int height, bool progressive = false, bool whole = false)
{
    std::string file("\xff\xd8\xff\xc0\x00\x11\x08", 7);
    if (progressive)
        file[3] = '\xc2';
    for (const int side : {height, width})
    {
        file.push_back(static_cast<char>(side >> 8));
        file.push_back(static_cast<char>(side & 255));
    }
    file += std::string("\x03\x01\x22\x00\x02\x11\x00\x03\x11\x00", 10);
    if (whole)
        file[13] = '\x11';
    file += std::string("\xff\xda\x00\x0c\x03\x01\x00\x02\x00\x03\x00\x00\x3f\x00\xff\xd9", 16);
    return file;
}

// A PNG with no pixels in it whose header claims width x height of them.
std::string claiming_png(int width, int height, int depth, int colour)
{
    std::string file("\x89PNG\r\n\x1a\n\0\0\0\x0dIHDR", 16);
    for (const int side : {width, height})
    {
        for (const int shift : {24, 16, 8, 0})
            file.push_back(static_cast<char>((side >> shift) & 255));
    }
    file.push_back(static_cast<char>(depth));
    file.push_back(static_cast<char>(colour));
    file += std::string("\0\0\0sum.\0\0\0\0IDATsum.", 19);
    return file;
}

// A TGA of width x height pixels, all of one colour.
std::string plain_tga(int width, int height)
{
    std::string file(18, '\0');
    file[2] = 2;
    file[12] = static_cast<char>(width & 255);
    file[13] = static_cast<char>(width >> 8);
    file[14] = static_cast<char>(height & 255);
    file[15] = static_cast<char>(height >> 8);
    file[16] = 24;
    file.append(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 3, '\x55');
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
TEST(Icon, RefusesAPictureThatWouldTakeTooMuchMemory)
{
    library::Image image;
    EXPECT_FALSE(library::decode_png(claiming_jpeg(12000, 12000), 256, &image));
    EXPECT_STREQ(library::png_failure(), "needs too much memory");
    EXPECT_TRUE(image.rgba.empty());
    EXPECT_FALSE(library::decode_png(claiming_gif(8000), 256, &image));
    EXPECT_STREQ(library::png_failure(), "needs too much memory");
    // The reason is the last picture's, not one before it.
    ASSERT_TRUE(library::decode_png(starfall_icon(), 256, &image));
    EXPECT_STRNE(library::png_failure(), "needs too much memory");
    EXPECT_FALSE(library::decode_png("not a picture at all", 256, &image));
    EXPECT_STRNE(library::png_failure(), "needs too much memory");
}

// Pixels alone do not say what a picture costs: a progressive JPEG with its
// colours whole takes more than twice what a camera's does.
TEST(Icon, KnowsWhatAPictureCostsByItsFormat)
{
    using library::decode_cost;
    constexpr long long kPixels = 4000LL * 3000;
    EXPECT_EQ(decode_cost(claiming_jpeg(4000, 3000)), kPixels * 11 / 2);
    EXPECT_EQ(decode_cost(claiming_jpeg(4000, 3000, false, true)), kPixels * 7);
    EXPECT_EQ(decode_cost(claiming_jpeg(4000, 3000, true)), kPixels * 17 / 2);
    EXPECT_EQ(decode_cost(claiming_jpeg(4000, 3000, true, true)), kPixels * 13);
    EXPECT_EQ(decode_cost(claiming_png(4000, 3000, 8, 2)), kPixels * 7);   // RGB
    EXPECT_EQ(decode_cost(claiming_png(4000, 3000, 8, 6)), kPixels * 8);   // and alpha
    EXPECT_EQ(decode_cost(claiming_png(4000, 3000, 8, 0)), kPixels * 5);   // grey
    EXPECT_EQ(decode_cost(claiming_png(4000, 3000, 16, 0)), kPixels * 12); // of 16 bits
    EXPECT_EQ(decode_cost(claiming_png(4000, 3000, 16, 6)), kPixels * 16);
    EXPECT_EQ(decode_cost(claiming_gif(1000)), 9'000'000);
    EXPECT_EQ(decode_cost(plain_tga(40, 30)), 40 * 30 * 7);
    EXPECT_EQ(decode_cost(""), 0);
    EXPECT_EQ(decode_cost("not a picture at all"), 0);

    // An 8K wallpaper and a 50-megapixel photograph are within the limit.
    EXPECT_LE(decode_cost(claiming_png(7680, 4320, 8, 6)), library::kDecodeBytes);
    EXPECT_LE(decode_cost(claiming_jpeg(7680, 4320, true)), library::kDecodeBytes);
    EXPECT_LE(decode_cost(claiming_jpeg(8160, 6120)), library::kDecodeBytes);
    EXPECT_GT(decode_cost(claiming_png(7680, 4320, 16, 6)), library::kDecodeBytes);
    EXPECT_GT(decode_cost(claiming_jpeg(12000, 9000)), library::kDecodeBytes);
}

// Each thread asks why its own picture failed. There was one reason for all
// of them, and the start's log could name another picture's.
TEST(Icon, EachThreadIsToldWhyItsOwnPictureFailed)
{
    const auto why = [](const std::string &bytes)
    {
        library::Image image;
        return std::string(library::decode_png(bytes, 256, &image) ? "" : library::png_failure());
    };
    const auto meanwhile = [&](const std::string &bytes)
    {
        std::string told;
        std::thread([&] { told = why(bytes); }).join();
        return told;
    };
    const std::string junk = "not a picture at all";
    const std::string half(starfall_icon().substr(0, starfall_icon().size() / 2));
    const std::string huge = claiming_jpeg(12000, 12000);
    const std::string is_junk = why(junk);
    const std::string is_half = why(half);
    ASSERT_FALSE(is_junk.empty());
    ASSERT_FALSE(is_half.empty());
    ASSERT_NE(is_junk, is_half);

    ASSERT_EQ(why(junk), is_junk);
    EXPECT_EQ(meanwhile(half), is_half);
    EXPECT_EQ(library::png_failure(), is_junk);
    EXPECT_EQ(meanwhile(huge), "needs too much memory");
    EXPECT_EQ(library::png_failure(), is_junk);
    ASSERT_EQ(why(huge), "needs too much memory");
    EXPECT_EQ(meanwhile(junk), is_junk);
    EXPECT_STREQ(library::png_failure(), "needs too much memory");
}

// The wallpaper, the home-screen picture and the covers are decoded on
// threads of their own. Large ones at the same moment took the memory of all
// of them; now each waits for the one before it.
TEST(Icon, LargePicturesAreDecodedOneAtATime)
{
    const std::string large = plain_tga(3000, 2000);
    const long long cost = library::decode_cost(large);
    ASSERT_GT(cost, library::kLargePicture);
    library::decode_peak();
    std::atomic<int> waiting{4};
    std::atomic<int> right{0};
    std::vector<std::thread> threads;
    for (int i = 0; i < 4; ++i)
    {
        threads.emplace_back(
            [&]
            {
                --waiting;
                while (waiting.load() > 0)
                    std::this_thread::yield();
                library::Image image;
                if (library::decode_png(large, 1000, &image) && image.width == 1000 &&
                    image.height == 666)
                    ++right;
            });
    }
    for (std::thread &thread : threads)
        thread.join();
    EXPECT_EQ(right.load(), 4);
    const long long most = static_cast<long long>(library::decode_peak());
    EXPECT_GE(most, cost * 9 / 10); // what it was said to cost
    EXPECT_LE(most, cost * 11 / 10);
    EXPECT_EQ(library::decode_peak(), 0u); // and all of it given back
}

// Pixels of one alpha each, from rows of digits: '0' clear, '9' solid, '1'
// too faint to count.
library::Image cut_out(const std::vector<std::string> &rows)
{
    library::Image image;
    image.height = static_cast<int>(rows.size());
    image.width = static_cast<int>(rows.front().size());
    int number = 0;
    for (const std::string &row : rows)
    {
        for (const char c : row)
        {
            const std::uint8_t alpha = c == '0' ? 0 : c == '1' ? 15 : c == '2' ? 16 : 255;
            image.rgba.insert(image.rgba.end(), {static_cast<std::uint8_t>(++number), 0, 0, alpha});
        }
    }
    return image;
}

std::string reds_of(const library::Image &image)
{
    std::string reds;
    for (std::size_t i = 0; i < image.rgba.size(); i += 4)
        reds += std::to_string(image.rgba[i]) + " ";
    return reds;
}

// A cover whose left part, up to this share of its width, is a strip of one
// colour with pale letters down its middle; the art beside it has every
// colour. 0: art all over.
library::Image cover_with_strip(int side, float ends, std::uint32_t strip)
{
    library::Image image;
    image.width = side;
    image.height = side;
    for (int i = 0; i < side * side; ++i)
    {
        const float x = static_cast<float>(i % side) / static_cast<float>(side);
        const float y = static_cast<float>(i / side) / static_cast<float>(side);
        std::uint32_t colour = strip;
        if (x >= ends)
            colour = static_cast<std::uint32_t>(40.0f + 200.0f * y) << 16 |
                     static_cast<std::uint32_t>(60.0f + 190.0f * x) << 8 | (i % 7 < 3 ? 40u : 210u);
        else if (x > 0.04f && x < 0.11f && static_cast<int>(y * 40.0f) % 3 != 0)
            colour = 0xf2f2f2;
        image.rgba.insert(image.rgba.end(), {static_cast<std::uint8_t>(colour >> 16),
                                             static_cast<std::uint8_t>(colour >> 8),
                                             static_cast<std::uint8_t>(colour), 255});
    }
    return image;
}

// The booklets of America's PS1 games have a black strip down their left, a
// seventh of the width; a cheap reissue's is green. It is told by where its
// colour ends.
TEST(SideStrip, IsOneColourThatEndsASeventhIn)
{
    for (const std::uint32_t colour : {0x000000u, 0x0c111bu, 0x1c8a4bu, 0xf4f4f4u})
    {
        for (const int side : {200, 250, 256, 512})
        {
            SCOPED_TRACE(std::to_string(colour) + ", " + std::to_string(side));
            for (const float ends : {0.14f, 0.148f, 0.156f})
                EXPECT_TRUE(library::side_strip(cover_with_strip(side, ends, colour))) << ends;
            // Art from edge to edge, and a frame round it.
            EXPECT_FALSE(library::side_strip(cover_with_strip(side, 0.0f, colour)));
            EXPECT_FALSE(library::side_strip(cover_with_strip(side, 0.03f, colour)));
            // The ground of a plain cover, a third of the way in or all over:
            // of black ones that cannot be told.
            const bool black = colour < 0x101820u;
            EXPECT_EQ(library::side_strip(cover_with_strip(side, 0.33f, colour)), black);
            EXPECT_EQ(library::side_strip(cover_with_strip(side, 2.0f, colour)), black);
        }
    }
}

// Beside art as dark as itself nothing says where a black strip ends: a
// cover that is black down its left is taken to have one.
TEST(SideStrip, IsSeenBesideDarkArtToo)
{
    library::Image cover = cover_with_strip(256, 0.146f, 0x000000);
    for (std::size_t i = 0; i < cover.rgba.size(); i += 4)
    {
        if (i / 4 % 256 < 38 || i / 4 % 256 > 60)
            continue;
        for (std::size_t c = 0; c < 3; ++c)
            cover.rgba[i + c] = static_cast<std::uint8_t>(cover.rgba[i + c] / 12);
    }
    EXPECT_TRUE(library::side_strip(cover));
    // Dark, and not black: no strip that anyone would see.
    for (std::uint8_t &value : cover.rgba)
        value = static_cast<std::uint8_t>(std::min(255, value + 60));
    EXPECT_FALSE(library::side_strip(cover));
}

TEST(SideStrip, IsNothingAPictureTooSmallHas)
{
    EXPECT_FALSE(library::side_strip(library::Image{}));
    EXPECT_FALSE(library::side_strip(cover_with_strip(32, 0.146f, 0x000000)));
    library::Image cut = cover_with_strip(256, 0.146f, 0x000000);
    cut.rgba.resize(cut.rgba.size() / 2);
    EXPECT_FALSE(library::side_strip(cut));
}

// A picture of these colours, each pixel's by its place.
template <class ColourAt> library::Image painted(int width, int height, ColourAt colour_at)
{
    library::Image image;
    image.width = width;
    image.height = height;
    for (int i = 0; i < width * height; ++i)
    {
        const std::uint32_t colour = colour_at(i % width, i / width); // 0xAARRGGBB
        image.rgba.insert(image.rgba.end(), {static_cast<std::uint8_t>(colour >> 16),
                                             static_cast<std::uint8_t>(colour >> 8),
                                             static_cast<std::uint8_t>(colour),
                                             static_cast<std::uint8_t>(colour >> 24)});
    }
    return image;
}
constexpr library::PictureTones kNoTones;

TEST(PictureTones, AreOfItsDarkestAndItsLightestPart)
{
    // Two thirds of it blue, a dark corner and a light one.
    const library::Image image =
        painted(320, 180,
                [](int x, int y)
                {
                    if (y < 60)
                        return x < 80 ? 0xff101808u : x >= 240 ? 0xfff0e8d0u : 0xff3050a0u;
                    return 0xff3050a0u;
                });
    EXPECT_EQ(library::picture_tones(image, 16.0f / 9.0f),
              (library::PictureTones{0x101808, 0xf0e8d0}));
    EXPECT_EQ(library::picture_tones(painted(1, 1, [](int, int) { return 0xff123456u; }), 1.0f),
              (library::PictureTones{0x123456, 0x123456}));
}

// A star in the night is no light ground, nor a wire before the sky a dark one.
TEST(PictureTones, LeaveOutWhatNoWordStandsOn)
{
    const library::PictureTones night = library::picture_tones(
        painted(640, 360, [](int x, int y) { return x % 160 < 6 && y == 100 ? ~0u : 0xff000000u; }),
        16.0f / 9.0f);
    EXPECT_EQ(night.dark, 0x000000u);
    EXPECT_LT(night.light, 0x101010u);
    const library::PictureTones sky = library::picture_tones(
        painted(640, 360, [](int, int y) { return y == 100 ? 0xff000000u : ~0u; }), 16.0f / 9.0f);
    EXPECT_GT(sky.dark, 0xd0d0d0u);
    EXPECT_EQ(sky.light, 0xffffffu);
}

// A square picture that fills the screen loses a strip above and one below, a
// long one its ends; and what is clear in it is not seen.
TEST(PictureTones, AreOfWhatIsSeen)
{
    const library::Image square =
        painted(320, 320, [](int, int y) { return y < 60 || y >= 260 ? ~0u : 0xff204020u; });
    EXPECT_EQ(library::picture_tones(square, 16.0f / 9.0f),
              (library::PictureTones{0x204020, 0x204020}));
    EXPECT_EQ(library::picture_tones(square, 1.0f), (library::PictureTones{0x204020, 0xffffff}));
    const library::Image strip = painted(
        600, 90, [](int x, int) { return x < 200 || x >= 400 ? 0xff000000u : 0xffc0c0c0u; });
    EXPECT_EQ(library::picture_tones(strip, 16.0f / 9.0f),
              (library::PictureTones{0xc0c0c0, 0xc0c0c0}));
    const library::Image cut_out =
        painted(320, 180, [](int x, int) { return x < 160 ? 0x00ffffffu : 0xff406080u; });
    EXPECT_EQ(library::picture_tones(cut_out, 16.0f / 9.0f),
              (library::PictureTones{0x406080, 0x406080}));
    EXPECT_EQ(library::picture_tones(painted(32, 18, [](int, int) { return 0x00ffffffu; }), 1.0f),
              kNoTones);
}

TEST(PictureTones, AreNoneOfAPictureThatIsNotAllThere)
{
    EXPECT_EQ(library::picture_tones(library::Image{}, 1.0f), kNoTones);
    library::Image cut = painted(32, 18, [](int, int) { return 0xff406080u; });
    EXPECT_EQ(library::picture_tones(cut, 0.0f), kNoTones);
    cut.rgba.resize(cut.rgba.size() / 2);
    EXPECT_EQ(library::picture_tones(cut, 1.0f), kNoTones);
}

TEST(PictureTones, OfPicturesByTurnsAreTheWidest)
{
    const library::PictureTones red{0x800000, 0xff4040};
    const library::PictureTones green{0x104010, 0x60ff60};
    EXPECT_EQ(library::widest(red, green), (library::PictureTones{0x800000, 0x60ff60}));
    EXPECT_EQ(library::widest(green, red), (library::PictureTones{0x800000, 0x60ff60}));
    EXPECT_EQ(library::widest(kNoTones, red), red);
    EXPECT_EQ(library::widest(green, kNoTones), green);
}

// A cover's are kept with its title: blurred, it may fill the screen behind it.
TEST(PictureTones, OfACoverAreItsTitles)
{
    library::Title title;
    EXPECT_EQ(title.tones, kNoTones);
    library::describe_icon(
        painted(64, 64, [](int x, int) { return x < 32 ? 0xff000000u : 0xffffffffu; }), &title);
    EXPECT_EQ(title.tones, (library::PictureTones{0x000000, 0xffffff}));
}

// A photograph with soft edges in a JPEG: colours above, how solid below. The
// noise a JPEG has where nothing is, and where all of it is, is taken off.
TEST(TitleIcon, JoinsAPictureWithHowSolidItIs)
{
    library::Image image;
    image.width = 3;
    image.height = 4;
    const std::uint8_t solid[2][3] = {{0, 6, 255}, {249, 128, 40}};
    for (int y = 0; y < 4; ++y)
    {
        for (int x = 0; x < 3; ++x)
        {
            const std::uint8_t grey =
                y < 2 ? static_cast<std::uint8_t>(10 * (y * 3 + x) + 5) : solid[y - 2][x];
            image.rgba.insert(image.rgba.end(), {grey, grey, grey, 255});
        }
    }
    library::join_cover(&image);
    ASSERT_EQ(image.width, 3);
    ASSERT_EQ(image.height, 2);
    ASSERT_EQ(image.rgba.size(), 3u * 2u * 4u);
    std::string solidness;
    for (std::size_t at = 3; at < image.rgba.size(); at += 4)
        solidness += std::to_string(image.rgba[at]) + " ";
    EXPECT_TRUE(solidness.starts_with("0 0 255 255 ")) << solidness;
    EXPECT_NEAR(image.rgba[19], 128, 3);
    EXPECT_NEAR(image.rgba[23], 40, 6);
    EXPECT_EQ(image.rgba[0], 5);
    EXPECT_EQ(image.rgba[20], 55);

    // Of an odd height it is no such picture; and nothing stays nothing.
    library::Image odd;
    odd.width = 1;
    odd.height = 3;
    odd.rgba.assign(12, 200);
    library::join_cover(&odd);
    EXPECT_EQ(odd.width, 0);
    EXPECT_EQ(odd.height, 0);
    EXPECT_TRUE(odd.rgba.empty());
    library::Image none;
    library::join_cover(&none);
    EXPECT_EQ(none.height, 0);
}

// A disc's picture is clear in all four corners, and no other medium's is: not
// one with round shoulders, nor one whose cut is a little ragged in a corner.
TEST(TitleIcon, KnowsAPictureCutOutRound)
{
    constexpr int kSide = 200;
    // Solid where it is asked to be; a hole in the middle, as a disc has.
    const auto cut = [](int width, int height, const std::function<int(float, float)> &alpha)
    {
        library::Image image;
        image.width = width;
        image.height = height;
        for (int y = 0; y < height; ++y)
        {
            for (int x = 0; x < width; ++x)
            {
                const float across = static_cast<float>(x) + 0.5f;
                const float down = static_cast<float>(y) + 0.5f;
                image.rgba.insert(image.rgba.end(),
                                  {90, 90, 90, static_cast<std::uint8_t>(alpha(across, down))});
            }
        }
        return image;
    };
    const auto disc = [](float x, float y)
    {
        const float far = std::hypot(x - 100.0f, y - 100.0f);
        return far > 13.0f && far < 100.0f ? 255 : 0;
    };
    EXPECT_TRUE(library::round_cut(cut(kSide, kSide, disc)));
    // On the soft shadow it was photographed with.
    EXPECT_TRUE(library::round_cut(
        cut(kSide, kSide, [&disc](float x, float y) { return std::max(disc(x, y), 40); })));
    // A shell whose corners are round by so much of its width.
    const auto shell = [](float part)
    {
        return [part](float x, float y)
        {
            const float round = part * 200.0f;
            const float dx = std::max(std::fabs(x - 100.0f) - (100.0f - round), 0.0f);
            const float dy = std::max(std::fabs(y - 70.0f) - (70.0f - round), 0.0f);
            return std::hypot(dx, dy) <= round ? 255 : 0;
        };
    };
    for (const float part : {0.0f, 0.02f, 0.1f, 0.16f})
        EXPECT_FALSE(library::round_cut(cut(kSide, 140, shell(part)))) << part;
    // One solid corner is enough.
    for (const int corner : {0, 1, 2, 3})
    {
        library::Image image = cut(kSide, kSide, disc);
        for (int y = 0; y < 30; ++y)
        {
            for (int x = 0; x < 30; ++x)
            {
                const int column = (corner & 1) != 0 ? kSide - 1 - x : x;
                const int row = (corner & 2) != 0 ? kSide - 1 - y : y;
                image.rgba[static_cast<std::size_t>(row * kSide + column) * 4 + 3] = 255;
            }
        }
        EXPECT_FALSE(library::round_cut(image)) << corner;
    }
    // The smallest, one that ends early, and none.
    EXPECT_FALSE(library::round_cut(cut(1, 1, [](float, float) { return 255; })));
    library::Image torn = cut(kSide, kSide, disc);
    torn.rgba.resize(torn.rgba.size() / 2);
    EXPECT_FALSE(library::round_cut(torn));
    EXPECT_FALSE(library::round_cut(library::Image()));
}

// A disc or a cartridge cut out with room around it loses that room, and
// nothing of itself: not its faint edge, not a hole.
TEST(TitleIcon, TrimsTheClearMarginOfACutOut)
{
    library::Image image = cut_out({"000000", //
                                    "001000", //
                                    "009920", //
                                    "009090", //
                                    "010000"});
    library::trim_clear(&image);
    EXPECT_EQ(image.width, 3);
    EXPECT_EQ(image.height, 2);
    EXPECT_EQ(image.rgba.size(), 3u * 2u * 4u);
    EXPECT_EQ(reds_of(image), "15 16 17 21 22 23 ");
    EXPECT_EQ(image.rgba[(1 * 3 + 1) * 4 + 3], 0); // the hole

    // One side alone.
    library::Image right = cut_out({"900", "900"});
    library::trim_clear(&right);
    EXPECT_EQ(right.width, 1);
    EXPECT_EQ(right.height, 2);
    EXPECT_EQ(reds_of(right), "1 4 ");

    // No margin, nothing in it, and no picture: as they were.
    library::Image whole = cut_out({"09", "90"});
    library::trim_clear(&whole);
    EXPECT_EQ(whole.width, 2);
    EXPECT_EQ(reds_of(whole), "1 2 3 4 ");
    library::Image clear = cut_out({"010", "000"});
    library::trim_clear(&clear);
    EXPECT_EQ(clear.width, 3);
    EXPECT_EQ(clear.height, 2);
    library::Image none;
    library::trim_clear(&none);
    EXPECT_EQ(none.width, 0);
}

} // namespace
} // namespace hui
