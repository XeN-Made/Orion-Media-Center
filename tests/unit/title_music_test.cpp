// ORION Media Center - Tests: a title's own music, ATRAC9 decoded.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// ORION's own home-screen music (sce_sys/snd0.at9) is a real ATRAC9 file,
// the kind every game has: it is what these decode.

#include "audio/mixer.hpp"
#include "audio/music.hpp"
#include "audio/title_music.hpp"
#include "core/save_file.hpp"
#include "third_party/libatrac9/libatrac9.h"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace hui
{
namespace
{

std::string orion_song()
{
    std::string data;
    EXPECT_TRUE(
        save::read_file(std::string(HUI_SOURCE_DIR) + "/sce_sys/snd0.at9", &data, 8u << 20));
    return data;
}

// The first blocks of that song as a song of its own: what is said of it
// before its data stays.
std::string short_song(std::size_t blocks)
{
    const std::string song = orion_song();
    audio::At9Info info;
    std::string error;
    EXPECT_TRUE(audio::parse_at9(song, &info, &error)) << error;
    const std::size_t size = blocks * static_cast<std::size_t>(info.block_align);
    std::string bytes = song.substr(0, info.data + size);
    const auto put = [&bytes](std::size_t at, std::size_t value)
    {
        for (int i = 0; i < 4; ++i)
            bytes[at + static_cast<std::size_t>(i)] = static_cast<char>(value >> (8 * i));
    };
    put(info.data - 4, size);
    put(4, bytes.size() - 8);
    return bytes;
}

TEST(TitleMusic, ReadsAnAtrac9Header)
{
    audio::At9Info info;
    std::string error;
    ASSERT_TRUE(audio::parse_at9(orion_song(), &info, &error)) << error;
    EXPECT_EQ(info.sample_rate, 48000);
    EXPECT_GE(info.channels, 1);
    EXPECT_GT(info.block_align, 0);
    EXPECT_GT(info.data_size, 0u);

    EXPECT_FALSE(audio::parse_at9("RIFF\0\0\0\0WAVE", &info, &error));
    EXPECT_FALSE(audio::parse_at9("OggS not a wave", &info, &error));
    // A PCM wave is not ATRAC9.
    std::string pcm = "RIFF____WAVEfmt ";
    pcm += std::string("\x10\0\0\0\x01\0\x02\0\x80\xbb\0\0\0\xee\x02\0\x04\0\x10\0", 20);
    EXPECT_FALSE(audio::parse_at9(pcm, &info, &error));
}

TEST(TitleMusic, DecodesAndLoopsAnAtrac9Song)
{
    audio::At9Track track;
    ASSERT_EQ(track.open(orion_song()), "");
    // Ten seconds: past the end of a short song, so it loops; never silent
    // throughout, never out of range.
    std::vector<float> out(48000 * 2);
    double energy = 0.0;
    for (int second = 0; second < 10; ++second)
    {
        ASSERT_EQ(track.decode(out.data(), 48000), 48000);
        for (const float sample : out)
        {
            ASSERT_TRUE(std::isfinite(sample));
            ASSERT_LE(std::fabs(sample), 1.0f);
            energy += static_cast<double>(sample) * sample;
        }
    }
    EXPECT_GT(energy, 1.0);

    audio::At9Track broken;
    EXPECT_NE(broken.open("not a song"), "");
    EXPECT_EQ(broken.decode(out.data(), 100), 0);
}

// A song that was damaged, or cut short on its way to the console, is read
// no further than it goes. Its decoder takes what each frame says of itself
// at its word, and looks a few bytes ahead. The sanitizers are the judge.
TEST(TitleMusic, ADamagedSongIsReadNoFurtherThanItGoes)
{
    std::vector<float> out(8192 * 2);
    std::uint32_t state = 1;
    const auto next = [&state]() { return state = state * 1103515245u + 12345u; };
    for (std::size_t blocks = 1; blocks <= 3; ++blocks)
    {
        const std::string good = short_song(blocks);
        audio::At9Track whole;
        ASSERT_EQ(whole.open(good), "");
        EXPECT_EQ(whole.decode(out.data(), 8192), 8192); // it loops
        for (int round = 0; round < 60; ++round)
        {
            std::string bad = good;
            for (int i = 0; i < 1 + round % 9; ++i)
                bad[good.size() - 1 - (next() >> 8) % (blocks * 400)] =
                    static_cast<char>(next() >> 16);
            audio::At9Track track;
            if (track.open(bad).empty() && track.decode(out.data(), 8192) < 8192)
            {
                // It broke off, and that is its end.
                for (int again = 0; again < 3; ++again)
                    EXPECT_EQ(track.decode(out.data(), 8192), 0);
            }
        }
    }
    // Less than one block of it: no song.
    std::string cut = short_song(1);
    audio::At9Info info;
    std::string error;
    ASSERT_TRUE(audio::parse_at9(cut, &info, &error));
    cut[info.data - 4] = static_cast<char>(info.block_align - 1);
    cut[info.data - 3] = static_cast<char>((info.block_align - 1) >> 8);
    audio::At9Track track;
    if (track.open(cut).empty())
        track.decode(out.data(), 8192);
    EXPECT_EQ(audio::check_song(cut), audio::SongCheck::broken);
}

// A frame for the decoder of these songs, written bit by bit in the order
// UnpackStandardBlock reads it; what follows it is this byte throughout.
struct HandMade
{
    explicit HandMade(char rest) : bytes(4096, rest)
    {
    }
    HandMade &put(unsigned value, int bits)
    {
        for (int bit = bits - 1; bit >= 0; --bit, ++at)
        {
            char &byte = bytes[static_cast<std::size_t>(at / 8)];
            const int mask = 0x80 >> (at % 8);
            byte = static_cast<char>((value >> bit & 1u) != 0 ? byte | mask : byte & ~mask);
        }
        return *this;
    }
    // A scale factor for each of so many units, all the same.
    HandMade &factors(int units, unsigned value)
    {
        put(1, 2).put(3, 2); // each written out, in five bits
        for (int unit = 0; unit < units; ++unit)
            put(value, 5);
        return *this;
    }
    std::string bytes;
    int at = 0;
};

// The decoder is not ORION's own (src/third_party/libatrac9), and takes what
// a frame says at its word. These say what no encoder writes and a damaged
// song may: each led past the end of one of its tables.
class Atrac9Decoder : public ::testing::Test
{
  protected:
    Atrac9Decoder()
    {
        start_again();
    }
    ~Atrac9Decoder() override
    {
        Atrac9ReleaseHandle(decoder_);
    }
    // The first frame of a superframe: so many bands (3 to 18), extended to
    // another one or (0) not.
    static HandMade first(unsigned bands, unsigned extended, char rest = 0)
    {
        HandMade frame(rest);
        frame.put(0, 1).put(0, 1).put(bands - 3, 4).put(extended != 0 ? 1 : 0, 1);
        if (extended != 0)
            frame.put(extended - 3, 4);
        return frame;
    }
    // A decoder that has read nothing, in the place of the one there was.
    void start_again()
    {
        Atrac9ReleaseHandle(decoder_);
        decoder_ = Atrac9GetHandle();
        unsigned char config[] = {0xfe, 0x70, 0x0f, 0xf0}; // 48 kHz, one channel
        EXPECT_EQ(Atrac9InitDecoder(decoder_, config), 0);
    }
    int decode(const HandMade &frame)
    {
        short samples[256];
        int used = 0;
        return Atrac9Decode(decoder_, reinterpret_cast<const unsigned char *>(frame.bytes.data()),
                            samples, &used);
    }

    void *decoder_ = nullptr;
};

TEST_F(Atrac9Decoder, KnowsSixLayoutsOfChannels)
{
    for (unsigned layout = 0; layout < 8; ++layout)
    {
        void *decoder = Atrac9GetHandle();
        unsigned char config[] = {0xfe, static_cast<unsigned char>(0x70 | layout << 1), 0x0f, 0xf0};
        EXPECT_EQ(Atrac9InitDecoder(decoder, config) == 0, layout < 6) << layout;
        Atrac9ReleaseHandle(decoder);
    }
}

TEST_F(Atrac9Decoder, AGradientMayEndPastTheUnits)
{
    HandMade frame = first(3, 0);
    // From unit 0 to 47, from 5 to 20; there are 30 units.
    frame.put(0, 2).put(0, 6).put(46, 6).put(5, 5).put(20, 5).put(0, 4);
    frame.put(0, 1).factors(10, 9);
    EXPECT_EQ(decode(frame), 0);
}

// Bands 5 to 10 (units 13 to 20) are the ones it knows how to go on from.
TEST_F(Atrac9Decoder, ExtendsOnlyTheBandsItKnows)
{
    for (unsigned bands = 3; bands <= 18; ++bands)
    {
        start_again();
        HandMade frame = first(bands, 18);
        frame.put(0, 2).put(0, 6).put(0, 6).put(0, 5).put(0, 5).put(0, 4);
        frame.put(0, 1).put(0, 1).factors(30, 4);
        EXPECT_EQ(decode(frame) == 0, bands >= 5 && bands <= 10) << bands;
    }
}

// The second frame leaves the extension's values as the first one set them,
// and means them as places in a table a quarter as long.
TEST_F(Atrac9Decoder, KeepsAnExtensionsValuesWithinItsTables)
{
    const auto gradient = [](HandMade &frame)
    { frame.put(0, 2).put(0, 6).put(0, 6).put(0, 5).put(0, 5).put(0, 4); };
    HandMade frame = first(8, 18);
    gradient(frame);
    frame.put(0, 1).put(1, 1).put(2, 2).put(12, 5).put(63, 6).put(63, 6).factors(30, 4);
    ASSERT_EQ(decode(frame), 0);
    for (unsigned mode : {3u, 0u})
    {
        HandMade next(0);
        next.put(1, 1).put(1, 1); // not the first, with the bands of that one
        gradient(next);
        next.put(0, 1).put(1, 1).put(mode, 2).put(0, 5).factors(30, 4);
        EXPECT_EQ(decode(next), 0) << mode;
    }
}

TEST_F(Atrac9Decoder, KnowsNoFinerStepThanItsLast)
{
    HandMade frame = first(3, 0, '\xff');
    frame.put(0, 2).put(0, 6).put(0, 6).put(0, 5).put(0, 5).put(10, 4);
    frame.put(0, 1).factors(10, 31);
    EXPECT_EQ(decode(frame), 0);
}

// Asked before a song the player chose is kept: one ORION cannot play was
// "new music" nobody ever heard.
// The songs that found a fault in the decoder when it was fuzzed. Each is
// read to where it breaks off, and never again after that, however often it
// is asked for more: what a refused frame left behind is not to be used.
TEST(TitleMusic, ReadsTheSongsThatOnceFoundAFault)
{
    const std::string folder = std::string(HUI_SOURCE_DIR) + "/tests/fuzz/found/audio";
    int songs = 0;
    for (const std::string &name : save::list_files(folder))
    {
        if (!name.ends_with(".at9"))
            continue;
        ++songs;
        std::string bytes;
        ASSERT_TRUE(save::read_file(folder + "/" + name, &bytes, 1u << 20));
        audio::At9Track track;
        if (!track.open(bytes).empty())
            continue;
        std::vector<float> out(2 * 2048);
        bool over = false;
        for (int i = 0; i < 6; ++i)
        {
            const int frames = track.decode(out.data(), 2048);
            EXPECT_TRUE(!over || frames == 0) << name << " goes on";
            over = over || frames < 2048;
        }
    }
    EXPECT_GE(songs, 3);
}

TEST(TitleMusic, KnowsWhichSongsPlay)
{
    const auto song = [](const char *name)
    {
        std::string data;
        EXPECT_TRUE(save::read_file(std::string(HUI_SOURCE_DIR) + "/tests/fixtures/music/" + name,
                                    &data, 1u << 20));
        return data;
    };
    using audio::SongCheck;
    EXPECT_EQ(audio::check_song(orion_song()), SongCheck::plays);
    EXPECT_EQ(audio::check_song(song("menu_main.ogg")), SongCheck::plays);
    EXPECT_EQ(audio::check_song(song("wrong_rate.ogg")), SongCheck::rate);
    EXPECT_EQ(audio::check_song(song("menu_main.ogg").substr(0, 60)), SongCheck::broken);
    EXPECT_EQ(audio::check_song("OggS and nothing of a song"), SongCheck::broken);
    EXPECT_EQ(audio::check_song("a song"), SongCheck::broken);
    EXPECT_EQ(audio::check_song(""), SongCheck::broken);
    // The same for the kind the system keeps, at another rate.
    std::string slow = orion_song();
    const std::size_t format = slow.find("fmt ");
    ASSERT_NE(format, std::string::npos);
    slow[format + 12] = '\x44'; // 44100: AC 44, the low byte first
    slow[format + 13] = '\xac';
    EXPECT_EQ(audio::check_song(slow), SongCheck::rate);
}

// A title's song lowers the playlist under it. One that breaks off half way
// gives it back: the music stayed as quiet as under a song nobody heard.
TEST(TitleMusic, ThePlaylistComesBackWhenASongBreaksOff)
{
    const std::string file = ::testing::TempDir() + "orion-broken-song.at9";
    std::string song = short_song(200);
    audio::At9Info info;
    std::string error;
    ASSERT_TRUE(audio::parse_at9(song, &info, &error));
    // From its hundredth block on it holds nothing a frame begins with.
    song.replace(info.data + 100u * static_cast<std::size_t>(info.block_align), std::string::npos,
                 std::string(100u * static_cast<std::size_t>(info.block_align), '\xff'));
    ASSERT_TRUE(save::write_atomic(file, song).empty());
    audio::Mixer mixer;
    audio::MusicPlayer playlist;
    audio::TitleMusic music;
    music.init(mixer, playlist);
    music.play(file);
    std::vector<std::int16_t> out(800 * 2);
    const auto run = [&](int frames)
    {
        for (int frame = 0; frame < frames; ++frame)
        {
            music.pump(1.0f / 60.0f);
            mixer.render(out.data(), 800);
        }
    };
    run(30);
    EXPECT_EQ(music.error(), "");
    EXPECT_TRUE(playlist.lowered());
    run(60 * 5);
    EXPECT_FALSE(playlist.lowered());
    std::remove(file.c_str());
}

// A quiet preview is brought up, a loud one down, so every title's song
// plays about as loud; never so far up that its peak would clip.
TEST(TitleMusic, BringsEverySongToOneLoudness)
{
    std::vector<float> quiet(48000 * 2);
    std::vector<float> loud(48000 * 2);
    for (std::size_t i = 0; i < quiet.size(); ++i)
    {
        const float wave = std::sin(static_cast<float>(i) * 0.01f);
        quiet[i] = 0.05f * wave;
        loud[i] = 0.3f * wave;
    }
    const float up = audio::title_loudness_gain(quiet.data(), quiet.size());
    const float down = audio::title_loudness_gain(loud.data(), loud.size());
    EXPECT_GT(up, 1.5f);
    EXPECT_LT(down, 0.5f);
    // The same loudness after: within a few per cent.
    EXPECT_NEAR(0.05f * up, 0.3f * down, 0.005f);
    // A quiet song with one loud click: held below clipping.
    quiet[100] = 0.9f;
    EXPECT_LE(audio::title_loudness_gain(quiet.data(), quiet.size()) * 0.9f, 0.95f + 1e-4f);
    // Silence: left as it is.
    std::vector<float> silence(1000, 0.0f);
    EXPECT_FLOAT_EQ(audio::title_loudness_gain(silence.data(), silence.size()), 1.0f);
}

} // namespace
} // namespace hui
