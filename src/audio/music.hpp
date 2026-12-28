// ORION Media Center - Background music: a shuffled playlist of OGG Vorbis songs.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "audio/mixer.hpp"
#include "audio/stream_ring.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

struct stb_vorbis;

namespace hui::audio
{

// One Vorbis file decoded from memory. By default it loops forever (LOOPSTART
// / LOOPLENGTH comments pick the loop, else the whole file); a playlist song
// plays once instead and decode() reports the end by returning short.
class MusicTrack
{
  public:
    ~MusicTrack();

    // Takes the whole file; returns an error, or "" on success. 48 kHz only.
    std::string open(std::string data);
    // Its own rate, whether or not it could be opened at it; 0 for no song.
    int rate() const
    {
        return rate_;
    }
    void set_looping(bool looping)
    {
        looping_ = looping;
    }
    // Decodes stereo frames into out (mono is duplicated). Returns fewer than
    // frames only at the end of a non-looping song or on a broken stream.
    int decode(float *out, int frames);

    unsigned loop_start() const
    {
        return loop_start_;
    }
    unsigned loop_end() const
    {
        return loop_end_;
    }

  private:
    std::string data_;
    stb_vorbis *vorbis_ = nullptr;
    int channels_ = 0;
    int rate_ = 0;
    bool looping_ = true;
    unsigned position_ = 0; // sample frames decoded so far
    unsigned loop_start_ = 0;
    unsigned loop_end_ = 0; // exclusive
    std::vector<float> scratch_;
};

// Plays every song in the music folder one after another, with a short pause
// between them, then starts over. The order is shuffled once per app launch.
// Decoding runs on the caller's thread (pump, once per frame) about 0.7 s
// ahead of the audio thread; completion stings duck the music by 6 dB.
class MusicPlayer
{
  public:
    MusicPlayer();

    // Lists the songs in directory (.ogg files, in a shuffled order from seed) and
    // attaches the music stream to the mixer (call before the audio thread
    // starts). Returns how many songs were found.
    int init(Mixer &mixer, const std::string &directory, std::uint64_t seed);
    // The same over several folders: the app's songs and the player's own.
    // Folders that do not exist add nothing.
    int init(Mixer &mixer, const std::vector<std::string> &directories, std::uint64_t seed);

    // Lowers the music under a sting for a moment.
    void duck();
    // Lowers it for as long as a title's own song plays over it
    // (audio/title_music.hpp), and brings it back.
    void set_lowered(bool lowered);
    bool lowered() const
    {
        return lowered_;
    }
    // Ends the song playing now; the next one starts after the usual breath
    // (what is already decoded, under a second, still plays).
    void skip();
    void pump(float dt);

    // The song playing now (file name without .ogg), or "".
    const std::string &current() const
    {
        return current_;
    }
    int songs() const
    {
        return static_cast<int>(playlist_.size());
    }
    // The shuffled play order (file names without .ogg). A song that could
    // not be played when its turn came is no longer in it.
    const std::vector<std::string> &playlist() const
    {
        return playlist_;
    }

  private:
    // Opens the next playable song, dropping from the list any that cannot be
    // played; false when none is left.
    bool next_song();
    void apply_gain(float seconds);

    Mixer *mixer_ = nullptr;
    std::vector<std::string> playlist_; // names, in play order
    std::vector<std::string> files_;    // the same songs' files, in the same order
    std::size_t next_ = 0;              // index in playlist_ of the song after this one
    StreamRing ring_{1u << 16};
    std::unique_ptr<MusicTrack> track_;
    std::string current_;
    int gap_frames_ = 0;   // silence still to write before the next song
    float duck_ = 0.0f;    // seconds of ducking left
    bool lowered_ = false; // a title's song plays over it
    std::vector<float> buffer_;
};

} // namespace hui::audio
