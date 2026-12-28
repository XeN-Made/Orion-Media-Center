// ORION Media Center - Music streaming tests: Vorbis decode, loops, decks and mixing.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "audio/mixer.hpp"
#include "audio/music.hpp"
#include "audio/stream_ring.hpp"
#include "core/save_file.hpp"
#include "third_party/stb/vorbis.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#ifndef HUI_SOURCE_DIR
#define HUI_SOURCE_DIR "."
#endif

using namespace hui::audio;

namespace
{

const std::string kMusic = std::string(HUI_SOURCE_DIR) + "/tests/fixtures/music";

std::string fixture(const char *name)
{
    std::string data;
    EXPECT_TRUE(hui::save::read_file(kMusic + "/" + name, &data)) << name;
    return data;
}

// A song's comment header: where the length of its vendor text is, just
// past "\x03vorbis". After it come that text, the number of comments, and
// each comment behind its length.
std::size_t comment_header(const std::string &ogg)
{
    const std::size_t at = ogg.find(std::string("\x03vorbis", 7));
    EXPECT_NE(at, std::string::npos);
    return at == std::string::npos ? 0 : at + 7;
}

std::uint32_t get32(const std::string &bytes, std::size_t at)
{
    std::uint32_t value = 0;
    for (int i = 0; i < 4; ++i)
        value |= static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[at + i])) << (8 * i);
    return value;
}

void put32(std::string &bytes, std::size_t at, std::uint32_t value)
{
    for (int i = 0; i < 4; ++i)
        bytes[at + i] = static_cast<char>(value >> (8 * i));
}

// Opens it, and plays a little of what opens. The sanitizers are the judge.
bool plays(std::string data)
{
    MusicTrack track;
    if (!track.open(std::move(data)).empty())
        return false;
    track.set_looping(false);
    std::vector<float> out(4096 * 2);
    track.decode(out.data(), 4096);
    return true;
}

double peak(const std::vector<std::int16_t> &samples)
{
    double best = 0.0;
    for (std::int16_t s : samples)
        best = std::max(best, std::fabs(static_cast<double>(s) / 32767.0));
    return best;
}

} // namespace

TEST(StreamRing, WrapsAndReportsShortReads)
{
    StreamRing ring(8);
    float in[20];
    for (int i = 0; i < 20; ++i)
        in[i] = static_cast<float>(i);
    EXPECT_EQ(ring.write(in, 10), 8u); // only 8 frames fit
    float out[20] = {};
    EXPECT_EQ(ring.read(out, 5), 5u);
    EXPECT_EQ(out[9], 9.0f);
    EXPECT_EQ(ring.write(in, 4), 4u); // wraps around the end
    EXPECT_EQ(ring.available(), 7u);
    EXPECT_EQ(ring.read(out, 20), 7u);
    EXPECT_EQ(out[5], 15.0f); // frames 5..7 of the first write
    EXPECT_EQ(out[6], 0.0f);  // then frames 0..3 of the second
    EXPECT_EQ(out[13], 7.0f);
}

TEST(MusicTrack, ReadsLoopCommentsAndLoopsForever)
{
    MusicTrack track;
    ASSERT_EQ(track.open(fixture("puzzle_calm_02.ogg")), "");
    EXPECT_EQ(track.loop_start(), 12000u);
    EXPECT_EQ(track.loop_end(), 36000u);
    // Five seconds from a one-second file: the loop keeps it going.
    std::vector<float> out(48000 * 2);
    for (int second = 0; second < 5; ++second)
        EXPECT_EQ(track.decode(out.data(), 48000), 48000);
    float loudest = 0.0f;
    for (float s : out)
        loudest = std::max(loudest, std::fabs(s));
    EXPECT_GT(loudest, 0.08f); // ffmpeg's test sine peaks at 1/8
}

// A loop said to be longer than numbers go ends with the song. Its end came
// before its start, and the song was over as it began.
TEST(MusicTrack, ALoopEndsWithItsSong)
{
    std::string song = fixture("puzzle_calm_02.ogg");
    const std::size_t vendor = comment_header(song);
    const std::size_t end = vendor + 4 + get32(song, vendor);
    ASSERT_LT(end, song.size());
    // Its comments written anew over the vendor's text and what follows,
    // with the bit that ends them; the rest of the packet is passed over.
    std::string comments(4, '\0'); // no vendor
    const auto add = [&comments](const std::string &text)
    {
        std::string size(4, '\0');
        put32(size, 0, static_cast<std::uint32_t>(text.size()));
        comments += size + text;
    };
    comments += std::string("\x02\0\0\0", 4);
    add("LOOPSTART=12000");
    add("LOOPLENGTH=4294955297"); // 1 past the largest number, from 12000
    comments += '\x01';
    song.replace(vendor, comments.size(), comments);
    MusicTrack track;
    ASSERT_EQ(track.open(song), "");
    EXPECT_EQ(track.loop_start(), 12000u);
    EXPECT_EQ(track.loop_end(), 48000u);
    std::vector<float> out(48000 * 2);
    EXPECT_EQ(track.decode(out.data(), 48000), 48000);
}

TEST(MusicTrack, DuplicatesMonoAndRejectsOtherRates)
{
    MusicTrack mono;
    ASSERT_EQ(mono.open(fixture("menu_main.ogg")), "");
    std::vector<float> out(4800 * 2);
    ASSERT_EQ(mono.decode(out.data(), 4800), 4800);
    EXPECT_FLOAT_EQ(out[2000], out[2001]);
    MusicTrack wrong;
    EXPECT_NE(wrong.open(fixture("wrong_rate.ogg")).find("48000"), std::string::npos);
    MusicTrack junk;
    EXPECT_NE(junk.open("not an ogg file"), "");
}

// A damaged song must not take ORION down with it. On headers like these
// the decoder ORION shipped until now (stb_vorbis 1.22) wrote past its
// buffers and freed what it never had; a song is whatever file the player
// puts in the music folder.
TEST(MusicTrack, RefusesASongWithDamagedHeaders)
{
    const std::string good = fixture("puzzle_calm_02.ogg");
    ASSERT_TRUE(plays(good));
    const std::size_t vendor = comment_header(good);
    ASSERT_LT(vendor + 4, good.size());
    const std::size_t count = vendor + 4 + get32(good, vendor);
    ASSERT_LT(count + 8, good.size());
    const auto with = [&good](std::size_t at, std::uint32_t value)
    {
        std::string bad = good;
        put32(bad, at, value);
        return bad;
    };
    // Lengths no memory holds, as a negative number or one that overflows
    // once it is made room for: refused.
    for (const std::uint32_t length :
         {0xffffffffu, 0xfffffff9u, 0x80000000u, 0x7fffffffu, 0x7ffffff9u})
    {
        EXPECT_FALSE(plays(with(vendor, length))) << "vendor text of " << length;
        EXPECT_FALSE(plays(with(count + 4, length))) << "comment of " << length;
    }
    EXPECT_FALSE(plays(with(count, 0x7fffffffu)));
    EXPECT_FALSE(plays(with(count, 0x7ffffff9u)));
    EXPECT_FALSE(plays(with(count, 0x000fffffu))); // more comments than the song has bytes
    // A text of a gigabyte in a song of seven kilobytes: the decoder would
    // make room for all of it and fill it in byte by byte (seconds, on the
    // thread that draws). It is given no more than the song's own size and
    // a few megabytes over (vorbis.c), and says so: 3 is its "out of memory".
    for (const std::size_t at : {vendor, count + 4})
    {
        for (const std::uint32_t length : {0x3a000012u, 0x02000000u, 0x01000000u, 0x00900000u})
        {
            MusicTrack track;
            EXPECT_NE(track.open(with(at, length)).find("error 3"), std::string::npos)
                << "a text of " << length << " at " << at;
        }
    }
    // A count below zero is taken for none, and a text longer than the song
    // ends where the song's header does: played or refused, as the decoder
    // sees fit, and safe either way.
    plays(with(count, 0xffffffffu));
    plays(with(count, 0x80000000u));
    plays(with(vendor, 0x000fffffu));
    plays(with(count + 4, 0x000fffffu));
    plays(with(count, 0));
}

// A byte of a song gone wrong, or a song cut short: refused or played,
// never a crash. A sample of the places (every byte of two songs, tried
// while this was written, takes ten seconds and found nothing more).
TEST(MusicTrack, TheDecoderIsGivenOnlySoMuchToOpenASong)
{
    // Every song tried took about 200 KiB to open, whatever its length: far
    // under what a track allows. With less than it needs the decoder gives
    // up as it does without memory, and gives back what it had (the leak
    // check sees to that).
    for (const char *name : {"puzzle_calm_02.ogg", "game_net.ogg", "menu_main.ogg"})
    {
        const std::string song = fixture(name);
        const auto *bytes = reinterpret_cast<const unsigned char *>(song.data());
        const int size = static_cast<int>(song.size());
        for (const std::size_t most : {std::size_t{0}, std::size_t{4096}, std::size_t{64} << 10})
        {
            int error = 0;
            EXPECT_EQ(hui_vorbis_open(bytes, size, most, &error), nullptr)
                << name << " in " << most;
            EXPECT_EQ(error, VORBIS_outofmem) << name << " in " << most;
        }
        int error = 0;
        stb_vorbis *roomy = hui_vorbis_open(bytes, size, std::size_t{512} << 10, &error);
        ASSERT_NE(roomy, nullptr) << name << ": error " << error;
        // Playing takes no more: a limit long used up is no hindrance to it.
        std::vector<float> out(4096 * 2);
        EXPECT_GT(stb_vorbis_get_samples_float_interleaved(roomy, 2, out.data(), 4096 * 2), 0);
        int spent = 0;
        EXPECT_EQ(hui_vorbis_open(bytes, size, 0, &spent), nullptr);
        EXPECT_GT(stb_vorbis_get_samples_float_interleaved(roomy, 2, out.data(), 4096 * 2), 0);
        stb_vorbis_close(roomy);
    }
}

TEST(MusicTrack, SurvivesASongDamagedAnywhere)
{
    const std::string good = fixture("puzzle_calm_02.ogg");
    for (std::size_t at = 0; at < good.size(); at += 23)
    {
        std::string bad = good;
        bad[at] = static_cast<char>(~static_cast<unsigned char>(bad[at]));
        plays(std::move(bad));
    }
    for (std::size_t size = 0; size < good.size(); size += 97)
        plays(good.substr(0, size));
}

TEST(Mixer, StreamsPlayOnTheMusicBusAndRampGain)
{
    Mixer mixer;
    StreamRing ring(4096);
    mixer.attach_stream(0, &ring);
    std::vector<float> constant(2048 * 2, 0.5f);
    ring.write(constant.data(), 2048);
    std::vector<std::int16_t> out(256 * 2);
    mixer.render(out.data(), 256);
    EXPECT_EQ(peak(out), 0.0); // gain starts at zero
    mixer.set_stream_gain(0, 1.0f, 0.0f);
    mixer.render(out.data(), 256);
    EXPECT_NEAR(peak(out), 0.5, 0.02);
    mixer.set_bus_gain(Bus::music, 0.0f);
    for (int i = 0; i < 12; ++i) // past the 2048 buffered frames
        mixer.render(out.data(), 256);
    EXPECT_LT(peak(out), 0.05);              // the music bus fader applies to streams
    EXPECT_GT(mixer.stream_underruns(), 0u); // the ring ran dry along the way
}

// A title's own song: off the music bus (the Music volume does not touch
// it), and turned up past 1 for a quiet one.
TEST(Mixer, AStreamOfItsOwnIgnoresTheMusicVolumeAndCanBeTurnedUp)
{
    Mixer mixer;
    StreamRing ring(4096);
    mixer.attach_stream(1, &ring, false);
    std::vector<float> quiet(2048 * 2, 0.1f);
    ring.write(quiet.data(), 2048);
    mixer.set_bus_gain(Bus::music, 0.0f);
    mixer.set_stream_gain(1, 3.0f, 0.0f);
    std::vector<std::int16_t> out(256 * 2);
    for (int i = 0; i < 3; ++i) // the music fader ramps to zero meanwhile
        mixer.render(out.data(), 256);
    EXPECT_NEAR(peak(out), 0.3, 0.03);
}

TEST(MusicPlayer, PlaysEverySongInTurnThenStartsOver)
{
    Mixer mixer;
    MusicPlayer player;
    // Four files; wrong_rate.ogg is listed but skipped when its turn comes.
    ASSERT_EQ(player.init(mixer, kMusic, 7), 4);
    std::vector<std::string> playable;
    for (const std::string &song : player.playlist())
        if (song != "wrong_rate")
            playable.push_back(song);
    ASSERT_EQ(playable.size(), 3u);

    // About 20 s of playback, pumped once per 60 Hz frame like the app.
    std::vector<std::string> heard;
    std::vector<std::int16_t> out(800 * 2);
    double loudest = 0.0;
    for (int frame = 0; frame < 60 * 20; ++frame)
    {
        player.pump(1.0f / 60.0f);
        mixer.render(out.data(), 800);
        loudest = std::max(loudest, peak(out));
        if (!player.current().empty() && (heard.empty() || heard.back() != player.current()))
            heard.push_back(player.current());
    }
    EXPECT_GT(loudest, 0.02); // Audible at the 40% background level.
    // Songs follow the shuffled order and the list starts over after the last.
    ASSERT_GE(heard.size(), 5u);
    for (std::size_t i = 0; i < heard.size(); ++i)
        EXPECT_EQ(heard[i], playable[i % playable.size()]) << "song " << i;
    player.duck();
    player.pump(0.5f);
}

TEST(MusicPlayer, ShuffleChangesWithTheSeed)
{
    Mixer mixer;
    MusicPlayer a;
    MusicPlayer b;
    a.init(mixer, kMusic, 1);
    b.init(mixer, kMusic, 1);
    EXPECT_EQ(a.playlist(), b.playlist()); // same launch seed, same order
    bool differs = false;
    for (std::uint64_t seed = 2; seed < 40 && !differs; ++seed)
    {
        MusicPlayer c;
        c.init(mixer, kMusic, seed);
        differs = c.playlist() != a.playlist();
    }
    EXPECT_TRUE(differs); // another launch gets another order
}

// The app's songs and the player's own folder share one playlist; a folder
// that is not there adds nothing.
TEST(MusicPlayer, SeveralFoldersShareOnePlaylist)
{
    Mixer mixer;
    MusicPlayer both;
    EXPECT_EQ(both.init(mixer, std::vector<std::string>{kMusic, kMusic, "/nonexistent"}, 5), 8);
    MusicPlayer one;
    EXPECT_EQ(one.init(mixer, std::vector<std::string>{"/nonexistent", kMusic}, 5), 4);
}

// A song that cannot be played leaves the playlist when its turn comes: it
// used to be loaded again at every turn, on the thread that draws.
TEST(MusicPlayer, ASongThatCannotBePlayedLeavesThePlaylist)
{
    Mixer mixer;
    MusicPlayer player;
    ASSERT_EQ(player.init(mixer, kMusic, 7), 4);
    std::vector<std::string> playable;
    for (const std::string &song : player.playlist())
        if (song != "wrong_rate")
            playable.push_back(song);
    std::vector<std::string> heard;
    std::vector<std::int16_t> out(800 * 2);
    for (int frame = 0; frame < 60 * 20; ++frame)
    {
        player.pump(1.0f / 60.0f);
        mixer.render(out.data(), 800);
        if (!player.current().empty() && (heard.empty() || heard.back() != player.current()))
            heard.push_back(player.current());
    }
    EXPECT_EQ(player.songs(), 3);
    EXPECT_EQ(player.playlist(), playable); // the others, in the order they had
    ASSERT_GE(heard.size(), 5u);
    for (std::size_t i = 0; i < heard.size(); ++i)
        EXPECT_EQ(heard[i], playable[i % playable.size()]) << "song " << i;
}

// Every song of the player's own folder is in the list, however many there
// are and whatever capitals a PC gave their names: it ended at the 64th.
TEST(MusicPlayer, TakesEverySongOfAFolder)
{
    const std::string folder = ::testing::TempDir() + "hui-music-many";
    ASSERT_TRUE(hui::save::ensure_directory(folder));
    std::vector<std::string> names;
    for (int i = 0; i < 200; ++i)
        names.push_back("song-" + std::to_string(i) + ".ogg");
    names.emplace_back("LOUD.OGG");
    names.emplace_back("cover.png");
    for (const std::string &name : names)
        ASSERT_TRUE(hui::save::write_atomic(folder + "/" + name, "a song").empty());
    Mixer mixer;
    MusicPlayer player;
    EXPECT_EQ(player.init(mixer, {kMusic, folder}, 7), 4 + 201);
    const std::vector<std::string> &list = player.playlist();
    EXPECT_EQ(std::count(list.begin(), list.end(), "LOUD"), 1);
    EXPECT_EQ(std::count(list.begin(), list.end(), "song-199"), 1);
    EXPECT_EQ(std::count(list.begin(), list.end(), "cover"), 0);
    for (const std::string &name : names)
        std::remove((folder + "/" + name).c_str());
    std::remove(folder.c_str());
}

// With nothing playable the list empties, and the player falls silent
// without reading the folder over and over.
TEST(MusicPlayer, AFolderOfUnplayableSongsEndsInSilence)
{
    const std::string folder = ::testing::TempDir() + "hui-music-unplayable";
    ASSERT_TRUE(hui::save::ensure_directory(folder));
    ASSERT_TRUE(hui::save::write_atomic(folder + "/noise.ogg", "not an ogg file").empty());
    ASSERT_TRUE(hui::save::write_atomic(folder + "/cut.ogg", fixture("game_net.ogg").substr(0, 900))
                    .empty());
    Mixer mixer;
    MusicPlayer player;
    ASSERT_EQ(player.init(mixer, folder, 3), 2);
    for (int frame = 0; frame < 30; ++frame)
        player.pump(1.0f / 60.0f);
    EXPECT_EQ(player.songs(), 0);
    EXPECT_EQ(player.current(), "");
    std::remove((folder + "/noise.ogg").c_str());
    std::remove((folder + "/cut.ogg").c_str());
}

// Skip ends the song playing now and the next in the playlist follows.
TEST(MusicPlayer, SkipGoesToTheNextSong)
{
    Mixer mixer;
    MusicPlayer player;
    ASSERT_EQ(player.init(mixer, kMusic, 7), 4);
    std::vector<std::int16_t> out(800 * 2);
    std::string first;
    for (int frame = 0; frame < 30 && first.empty(); ++frame)
    {
        player.pump(1.0f / 60.0f);
        mixer.render(out.data(), 800);
        first = player.current();
    }
    ASSERT_FALSE(first.empty());
    player.skip();
    EXPECT_EQ(player.current(), "");
    std::string next;
    for (int frame = 0; frame < 120 && next.empty(); ++frame)
    {
        player.pump(1.0f / 60.0f);
        mixer.render(out.data(), 800);
        next = player.current();
    }
    EXPECT_FALSE(next.empty());
    EXPECT_NE(next, first);
    player.skip();
    player.skip(); // nothing playing: nothing to do
}

TEST(MusicPlayer, SilentWithoutSongs)
{
    Mixer mixer;
    MusicPlayer player;
    EXPECT_EQ(player.init(mixer, "/nonexistent", 3), 0);
    player.pump(0.016f);
    EXPECT_EQ(player.current(), "");
}
