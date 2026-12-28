// ORION Media Center - Tests: a large picture sent to the graphics chip a few rows a frame.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gfx/uploads.hpp"

#include "fake_textures.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <map>
#include <random>
#include <vector>

namespace hui
{
namespace
{

using gfx::RisingTexture;
using gfx::UploadRoom;

// Textures that keep their pixels, with room for so much a frame.
class KeptTextures : public gfx::Textures
{
  public:
    std::uint32_t create_texture(int width, int height, const std::uint8_t *rgba) override
    {
        const std::size_t bytes =
            static_cast<std::size_t>(width) * 4 * static_cast<std::size_t>(height);
        std::vector<std::uint8_t> &pixels = kept[++last_];
        if (rgba != nullptr)
        {
            pixels.assign(rgba, rgba + bytes);
            uploads.sent(bytes);
        }
        return last_;
    }
    void send_rows(std::uint32_t texture, int width, int first, int rows,
                   const std::uint8_t *rgba) override
    {
        const std::size_t row = static_cast<std::size_t>(width) * 4;
        std::vector<std::uint8_t> &pixels = kept[texture];
        ASSERT_EQ(pixels.size(), row * static_cast<std::size_t>(first));
        pixels.insert(pixels.end(), rgba, rgba + row * static_cast<std::size_t>(rows));
        uploads.sent(row * static_cast<std::size_t>(rows));
    }
    std::size_t room() const override
    {
        return uploads.left();
    }
    void delete_texture(std::uint32_t texture) override
    {
        kept.erase(texture);
    }

    UploadRoom uploads;
    std::map<std::uint32_t, std::vector<std::uint8_t>> kept;

  private:
    std::uint32_t last_ = 0;
};

std::vector<std::uint8_t> noise(int width, int height, std::mt19937 &random)
{
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width) * 4 *
                                     static_cast<std::size_t>(height));
    for (std::uint8_t &one : pixels)
        one = static_cast<std::uint8_t>(random());
    return pixels;
}

TEST(UploadRoom, CountsWhatAFrameSendsAgainstItsLimit)
{
    UploadRoom room;
    room.sent(5u << 20);
    EXPECT_EQ(room.left(), UploadRoom::kNoLimit - (5u << 20)); // no limit to speak of
    room.limit(100);
    EXPECT_EQ(room.left(), 0u); // more was sent already
    room.next_frame();
    EXPECT_EQ(room.left(), 100u);
    room.sent(60);
    EXPECT_EQ(room.left(), 40u);
    room.sent(60); // a small picture goes whole all the same
    EXPECT_EQ(room.left(), 0u);
    room.next_frame();
    EXPECT_EQ(room.left(), 100u);
}

// Whatever room each frame has, what is there in the end is the picture.
TEST(RisingTexture, IsThePictureHoweverItWentUp)
{
    std::mt19937 random(20261227);
    const auto below = [&](int count) { return static_cast<int>(random() % count); };
    for (int run = 0; run < 200; ++run)
    {
        SCOPED_TRACE(run);
        const int width = 1 + below(9);
        const int height = 1 + below(40);
        const std::vector<std::uint8_t> picture = noise(width, height, random);
        KeptTextures textures;
        RisingTexture rising;
        std::size_t sent = 0;
        int frames = 0;
        for (bool whole = false; !whole; ++frames)
        {
            ASSERT_LT(frames, 400);
            const std::size_t limit = static_cast<std::size_t>(below(200));
            textures.uploads.limit(limit);
            textures.uploads.next_frame();
            whole = rising.send(textures, width, height, picture.data());
            ASSERT_LE(textures.kept.size(), 1u);
            const std::size_t now =
                textures.kept.empty() ? 0 : textures.kept.begin()->second.size();
            EXPECT_LE(now - sent, limit);
            // As much as there was room for: no frame is wasted.
            if (!whole)
                EXPECT_EQ(now - sent, limit / static_cast<std::size_t>(width * 4) *
                                          static_cast<std::size_t>(width * 4));
            EXPECT_EQ(whole, now == picture.size());
            sent = now;
        }
        const std::uint32_t texture = rising.take();
        ASSERT_NE(texture, 0u);
        EXPECT_EQ(textures.kept[texture], picture);
        EXPECT_FALSE(rising.begun());
    }
}

// Where there is room for all of it, it is one call, as for a small picture.
TEST(RisingTexture, GoesUpAtOnceWhereThereIsRoom)
{
    std::mt19937 random(1);
    const std::vector<std::uint8_t> picture = noise(4, 6, random); // 96 bytes
    testing::FakeTextures textures;
    RisingTexture rising;
    for (const std::size_t room : {UploadRoom::kNoLimit, std::size_t{96}})
    {
        textures.uploads.limit(room);
        textures.uploads.next_frame();
        EXPECT_FALSE(rising.begun());
        ASSERT_TRUE(rising.send(textures, 4, 6, picture.data()));
        EXPECT_TRUE(rising.begun());
        EXPECT_EQ(textures.made(rising.take()).rows, 6);
    }
    EXPECT_EQ(textures.created, 2);
    // One byte short, and it takes two frames.
    textures.uploads.limit(95);
    textures.uploads.next_frame();
    EXPECT_FALSE(rising.send(textures, 4, 6, picture.data()));
    textures.uploads.next_frame();
    EXPECT_TRUE(rising.send(textures, 4, 6, picture.data()));
    EXPECT_EQ(textures.made(rising.take()).rows, 6);
    EXPECT_EQ(textures.bad_rows, 0);
}

// Taken half way up it is the caller's to delete, and the next one begins at
// its top.
TEST(RisingTexture, TakenHalfWayTheNextBeginsAnew)
{
    std::mt19937 random(2);
    const std::vector<std::uint8_t> first = noise(4, 6, random);
    const std::vector<std::uint8_t> second = noise(2, 3, random);
    KeptTextures textures;
    textures.uploads.limit(32);
    RisingTexture rising;
    EXPECT_EQ(rising.take(), 0u); // none yet
    EXPECT_FALSE(rising.send(textures, 4, 6, first.data()));
    const std::uint32_t half = rising.take();
    ASSERT_NE(half, 0u);
    EXPECT_EQ(textures.kept[half].size(), 32u);
    textures.delete_texture(half);
    EXPECT_FALSE(rising.begun());
    textures.uploads.next_frame();
    ASSERT_TRUE(rising.send(textures, 2, 3, second.data()));
    EXPECT_EQ(textures.kept[rising.take()], second);
}

TEST(RisingTexture, WithoutMemoryThereIsNothingToWaitFor)
{
    std::mt19937 random(3);
    const std::vector<std::uint8_t> picture = noise(4, 6, random);
    testing::FakeTextures textures;
    textures.refuse = true;
    RisingTexture rising;
    for (const std::size_t room : {UploadRoom::kNoLimit, std::size_t{32}})
    {
        textures.uploads.limit(room);
        EXPECT_TRUE(rising.send(textures, 4, 6, picture.data()));
        EXPECT_FALSE(rising.begun());
        EXPECT_EQ(rising.take(), 0u);
    }
    // Nor for a picture with nothing in it.
    textures.refuse = false;
    EXPECT_TRUE(rising.send(textures, 0, 0, nullptr));
    EXPECT_EQ(rising.take(), 0u);
    EXPECT_EQ(textures.created, 0);
}

// A frame others have filled sends nothing, and makes no texture either.
TEST(RisingTexture, WaitsForAFrameWithRoom)
{
    std::mt19937 random(4);
    const std::vector<std::uint8_t> picture = noise(4, 6, random);
    testing::FakeTextures textures;
    textures.uploads.limit(100);
    textures.uploads.sent(90); // a row of it takes 16
    RisingTexture rising;
    EXPECT_FALSE(rising.send(textures, 4, 6, picture.data()));
    EXPECT_FALSE(rising.begun());
    EXPECT_EQ(textures.created, 0);
    textures.uploads.next_frame();
    EXPECT_TRUE(rising.send(textures, 4, 6, picture.data()));
}

} // namespace
} // namespace hui
