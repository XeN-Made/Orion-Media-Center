// ORION Media Center - Tests: pictures decoded off the drawing thread.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/picture_decoder.hpp"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <thread>

namespace hui
{
namespace
{

namespace fs = std::filesystem;

// An uncompressed 2 x 2 TGA, which the decoder reads by its bytes.
std::string write_picture(const fs::path &file)
{
    const unsigned char header[18] = {0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 2, 0, 24, 0x20};
    std::ofstream out(file, std::ios::binary);
    out.write(reinterpret_cast<const char *>(header), sizeof(header));
    for (int i = 0; i < 4; ++i)
        out.write("\x10\x20\x30", 3);
    return file.string();
}

std::vector<library::PictureDecoder::Picture> wait_for(library::PictureDecoder &decoder,
                                                       std::size_t count)
{
    std::vector<library::PictureDecoder::Picture> all;
    for (int i = 0; i < 2000 && all.size() < count; ++i)
    {
        for (auto &picture : decoder.take(8))
            all.push_back(std::move(picture));
        if (all.size() < count)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return all;
}

class PictureDecoderTest : public testing::TestWithParam<bool>
{
  protected:
    void SetUp() override
    {
        root_ =
            fs::temp_directory_path() / ("hui-decoder-" + std::to_string(GetParam()) + "-" +
                                         std::to_string(reinterpret_cast<std::uintptr_t>(this)));
        fs::create_directories(root_);
    }
    void TearDown() override
    {
        fs::remove_all(root_);
    }
    fs::path root_;
};

TEST_P(PictureDecoderTest, DecodesWhatIsAskedOnce)
{
    const std::string file = write_picture(root_ / "a.tga");
    library::PictureDecoder decoder(GetParam());
    decoder.ask("i:one", file, 256);
    EXPECT_TRUE(decoder.busy("i:one"));
    decoder.ask("i:one", file, 256); // while busy: nothing more
    const auto pictures = wait_for(decoder, 1);
    ASSERT_EQ(pictures.size(), 1u);
    EXPECT_TRUE(pictures[0].ok);
    EXPECT_EQ(pictures[0].key, "i:one");
    EXPECT_EQ(pictures[0].path, file);
    EXPECT_EQ(pictures[0].image.width, 2);
    EXPECT_EQ(pictures[0].image.height, 2);
    EXPECT_FALSE(decoder.busy("i:one"));
    EXPECT_TRUE(decoder.take(8).empty());
    // Taken, it can be asked again.
    decoder.ask("i:one", file, 256);
    EXPECT_EQ(wait_for(decoder, 1).size(), 1u);
}

TEST_P(PictureDecoderTest, ReportsAFileItCannotRead)
{
    library::PictureDecoder decoder(GetParam());
    decoder.ask("f:gone", (root_ / "missing.png").string(), 256);
    const auto pictures = wait_for(decoder, 1);
    ASSERT_EQ(pictures.size(), 1u);
    EXPECT_FALSE(pictures[0].ok);
    EXPECT_EQ(pictures[0].image.width, 0);
}

TEST_P(PictureDecoderTest, HandsOverNoMoreThanTheBudget)
{
    const std::string file = write_picture(root_ / "b.tga");
    library::PictureDecoder decoder(GetParam());
    for (int i = 0; i < 5; ++i)
        decoder.ask("s:" + std::to_string(i), file, 256);
    std::size_t taken = 0;
    for (int i = 0; i < 2000 && taken < 5; ++i)
    {
        const auto some = decoder.take(2);
        EXPECT_LE(some.size(), 2u);
        taken += some.size();
        if (some.empty())
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_EQ(taken, 5u);
    EXPECT_TRUE(decoder.take(0).empty());
}

// A library of hundreds asks for its covers at once and only once: more
// than may wait, and each still comes.
TEST_P(PictureDecoderTest, NeverDropsAPictureAskedToBeKept)
{
    const std::string file = write_picture(root_ / "c.tga");
    library::PictureDecoder decoder(GetParam());
    for (int i = 0; i < 400; ++i)
        decoder.ask("i:" + std::to_string(i), file, 256, true);
    // A shelf run through at speed on top of them drops only its own.
    for (int i = 0; i < 400; ++i)
        decoder.ask("s:" + std::to_string(i), file, 256);
    std::size_t kept = 0;
    for (int i = 0; i < 4000 && kept < 400; ++i)
    {
        const auto some = decoder.take(8);
        for (const auto &picture : some)
            kept += picture.ok && picture.key[0] == 'i' ? 1 : 0;
        if (some.empty())
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_EQ(kept, 400u);
}

INSTANTIATE_TEST_SUITE_P(ThreadedAndNot, PictureDecoderTest, testing::Bool());

TEST(EdgeColour, IsTheMeanOfTheLeftEdgeWithoutWhatIsTransparent)
{
    // 24 x 2: the two left columns red and blue, the rest white.
    library::Image image;
    image.width = 24;
    image.height = 2;
    image.rgba.assign(24 * 2 * 4, 255);
    for (int y = 0; y < 2; ++y)
    {
        std::uint8_t *row = image.rgba.data() + y * 24 * 4;
        row[0] = 200, row[1] = 0, row[2] = 0;
        row[4] = 0, row[5] = 0, row[6] = 100;
    }
    EXPECT_EQ(library::edge_colour(image), 0x640032u);
    // A transparent pixel counts for nothing.
    image.rgba[4 + 3] = 0;
    image.rgba[24 * 4 + 4 + 3] = 0;
    EXPECT_EQ(library::edge_colour(image), 0xc80000u);
    EXPECT_EQ(library::edge_colour(library::Image{}), 0u);
}

} // namespace
} // namespace hui
