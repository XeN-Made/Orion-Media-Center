// ORION Media Center - Tests: pictures decoded off the drawing thread.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/picture_decoder.hpp"

#include "picture_files.hpp"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <thread>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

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

class PictureDecoderTest : public ::testing::TestWithParam<bool>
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

// A picture whose lower half says how solid its upper half is comes as one
// with that as its alpha.
TEST_P(PictureDecoderTest, JoinsAPictureWithHowSolidItIs)
{
    const std::string file =
        testing::write_picture_of(root_ / "joined.tga", 2, 4, [](int x, int y) -> std::uint32_t
                                  { return y < 2 ? 0x102030 : (x == 0 ? 0xffffff : 0x808080); });
    library::PictureDecoder decoder(GetParam());
    decoder.ask("m:one", file, 64, library::PictureDecoder::Finish::join);
    decoder.ask("i:one", file, 64);
    const auto pictures = wait_for(decoder, 2);
    ASSERT_EQ(pictures.size(), 2u);
    for (const auto &picture : pictures)
    {
        ASSERT_TRUE(picture.ok);
        EXPECT_EQ(picture.image.width, 2);
        if (picture.key == "i:one")
        {
            EXPECT_EQ(picture.image.height, 4); // nobody asked for it
            continue;
        }
        ASSERT_EQ(picture.image.height, 2);
        EXPECT_EQ(picture.image.rgba[0], 0x10);
        EXPECT_EQ(picture.image.rgba[3], 255);
        EXPECT_NEAR(picture.image.rgba[7], 0x80, 2);
    }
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

// A library of hundreds asks for its covers at once and only once: each
// comes, whatever a shelf run through at speed wishes for meanwhile.
TEST_P(PictureDecoderTest, WhatIsAskedForAlwaysComes)
{
    const std::string file = write_picture(root_ / "c.tga");
    library::PictureDecoder decoder(GetParam());
    for (int i = 0; i < 400; ++i)
        decoder.ask("i:" + std::to_string(i), file, 256);
    std::size_t asked = 0;
    std::size_t wished = 0;
    for (int i = 0; i < 6000 && (asked < 400 || !decoder.idle()); ++i)
    {
        // The three in front, another three on every frame.
        std::vector<library::PictureDecoder::Wish> wishes;
        for (int j = i; i < 200 && j < i + 3; ++j)
            wishes.push_back({"s:" + std::to_string(j), file, 256});
        decoder.wish(wishes);
        const auto some = decoder.take(8);
        for (const auto &picture : some)
        {
            EXPECT_TRUE(picture.ok);
            (picture.key[0] == 'i' ? asked : wished) += 1;
        }
        if (some.empty())
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_EQ(asked, 400u);
    EXPECT_TRUE(decoder.idle());
    EXPECT_LE(wished, 600u);
}

// The cover in front of the player is wished for while a launch's covers
// still wait: all of them come. (WishesAndWhatIsAskedForTakeTurns has the order.)
TEST_P(PictureDecoderTest, ALaunchDoesNotHoldUpAWish)
{
    const std::string file = write_picture(root_ / "c.tga");
    library::PictureDecoder decoder(GetParam());
    for (int i = 0; i < 400; ++i)
        decoder.ask("i:" + std::to_string(i), file, 256);
    decoder.wish({{"s:focused", file, 1024}});
    EXPECT_TRUE(decoder.busy("s:focused"));
    const auto all = wait_for(decoder, 401);
    ASSERT_EQ(all.size(), 401u);
    int wished = 0;
    for (const library::PictureDecoder::Picture &picture : all)
        wished += picture.key == "s:focused" && picture.ok ? 1 : 0;
    EXPECT_EQ(wished, 1);
}

// Decoded in the call, they come in the order they matter in; one that has
// not been taken yet is not decoded again.
TEST_P(PictureDecoderTest, AWishThatHasComeIsNotDecodedAgain)
{
    const std::string file = write_picture(root_ / "c.tga");
    library::PictureDecoder decoder(GetParam());
    const std::vector<library::PictureDecoder::Wish> wishes = {
        {"s:front", file, 1024}, {"f:front", (root_ / "gone.tga").string(), 1024}};
    for (int i = 0; i < 3; ++i)
    {
        decoder.wish(wishes);
        std::this_thread::sleep_for(std::chrono::milliseconds(10)); // they come meanwhile
    }
    const auto all = wait_for(decoder, 2);
    ASSERT_EQ(all.size(), 2u);
    EXPECT_EQ(all[0].key, "s:front");
    EXPECT_TRUE(all[0].ok);
    EXPECT_EQ(all[1].key, "f:front");
    EXPECT_FALSE(all[1].ok);
    EXPECT_TRUE(decoder.idle());
    // Taken, it is decoded again if it is still wished for.
    decoder.wish(wishes);
    EXPECT_EQ(wait_for(decoder, 2).size(), 2u);
}

INSTANTIATE_TEST_SUITE_P(ThreadedAndNot, PictureDecoderTest, ::testing::Bool());

// The order things are decoded in, with the decoder held on a first file (a
// FIFO it reads until the test closes its end) while the rest is asked.
TEST(PictureDecoderOrder, WishesAndWhatIsAskedForTakeTurns)
{
    const fs::path root =
        fs::temp_directory_path() / ("hui-decoder-order-" + std::to_string(::getpid()));
    fs::create_directories(root);
    const std::string held = (root / "held").string();
    if (::mkfifo(held.c_str(), 0600) != 0)
    {
        fs::remove_all(root);
        GTEST_SKIP() << "no FIFOs in " << root;
    }
    const std::string file = write_picture(root / "c.tga");
    std::vector<std::string> order;
    {
        library::PictureDecoder decoder(true);
        decoder.ask("held", held, 256);
        // Opens once the decoder has the FIFO open to read: it is busy now.
        int gate = -1;
        for (int i = 0; i < 5000 && gate < 0; ++i)
        {
            gate = ::open(held.c_str(), O_WRONLY | O_NONBLOCK);
            if (gate < 0)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        ASSERT_GE(gate, 0);
        // The cover in front of the player and its neighbour, then a
        // launch's covers (a flood), then another in front.
        decoder.wish({{"s:before", file, 1024}, {"s:beside", file, 1024}});
        for (int i = 0; i < 300; ++i)
            decoder.ask("i:" + std::to_string(i), file, 256);
        decoder.wish({{"s:after", file, 1024}, {"s:before", file, 1024}});
        EXPECT_FALSE(decoder.busy("s:beside")); // for nobody now
        ::close(gate);
        for (const auto &picture : wait_for(decoder, 303))
            order.push_back(picture.key);
    }
    fs::remove_all(root);
    ASSERT_EQ(order.size(), 303u);
    // Neither wish waits the flood out.
    const std::vector<std::string> first(order.begin(), order.begin() + 6);
    EXPECT_EQ(first,
              (std::vector<std::string>{"held", "s:after", "i:299", "s:before", "i:298", "i:297"}));
    EXPECT_EQ(order.back(), "i:0");
}

// A shelf wishes on every frame for the covers it shows, the one in front
// first: they come in that order, and what was passed on the way does not.
TEST(PictureDecoderOrder, TheWishesOfTheLastFrameComeInTheirOrder)
{
    const fs::path root =
        fs::temp_directory_path() / ("hui-decoder-wishes-" + std::to_string(::getpid()));
    fs::create_directories(root);
    const std::string file = write_picture(root / "c.tga");
    const std::string newer = write_picture(root / "d.tga");
    std::vector<library::PictureDecoder::Picture> all;
    {
        library::PictureDecoder decoder(true);
        decoder.hold_wishes(true);
        decoder.wish({{"s:passed", file, 1024}, {"s:front", file, 1024}, {"s:left", file, 1024}});
        EXPECT_TRUE(decoder.busy("s:passed"));
        // The next frame's, one with another file by now.
        decoder.wish({{"s:front", newer, 1024}, {"s:right", file, 1024}, {"s:left", file, 1024}});
        EXPECT_FALSE(decoder.busy("s:passed"));
        EXPECT_TRUE(decoder.take(8).empty());
        decoder.hold_wishes(false);
        all = wait_for(decoder, 3);
        EXPECT_TRUE(decoder.idle());
        // And none once nothing is wished for.
        decoder.hold_wishes(true);
        decoder.wish({{"s:front", file, 1024}});
        EXPECT_FALSE(decoder.idle());
        decoder.wish({});
        EXPECT_TRUE(decoder.idle());
    }
    fs::remove_all(root);
    ASSERT_EQ(all.size(), 3u);
    EXPECT_EQ(all[0].key, "s:front");
    EXPECT_EQ(all[0].path, newer);
    EXPECT_EQ(all[1].key, "s:right");
    EXPECT_EQ(all[2].key, "s:left");
}

// Held, it goes on with what it was asked for: a start's pictures come
// however many covers wait.
TEST(PictureDecoderOrder, HeldItDecodesOnlyWhatItWasAskedFor)
{
    const fs::path root =
        fs::temp_directory_path() / ("hui-decoder-hold-" + std::to_string(::getpid()));
    fs::create_directories(root);
    const std::string file = write_picture(root / "c.tga");
    {
        library::PictureDecoder decoder(true);
        decoder.hold_wishes(true);
        decoder.wish({{"f:a", file, 1024}, {"f:b", file, 1024}});
        for (const char *key : {"m:grey", "l:grey", "d:one"})
            decoder.ask(key, file, 1024);
        const auto asked = wait_for(decoder, 3);
        ASSERT_EQ(asked.size(), 3u);
        for (const auto &picture : asked)
            EXPECT_NE(picture.key[0], 'f') << picture.key;
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        EXPECT_TRUE(decoder.take(8).empty());
        EXPECT_TRUE(decoder.busy("f:a"));
        EXPECT_FALSE(decoder.idle());
        decoder.hold_wishes(false);
        EXPECT_EQ(wait_for(decoder, 2).size(), 2u);
        EXPECT_TRUE(decoder.idle());
    }
    fs::remove_all(root);
}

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
