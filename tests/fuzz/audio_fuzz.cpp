// ORION Media Center - Fuzz program: the decoders of music and sound effects.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "audio/music.hpp"
#include "audio/title_music.hpp"
#include "audio/wav.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

using namespace hui;

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size)
{
    const std::string_view bytes(reinterpret_cast<const char *>(data), size);
    std::vector<float> out(2 * 2048);
    audio::At9Info info;
    std::string error;
    audio::parse_at9(bytes, &info, &error);
    {
        audio::At9Track track;
        if (track.open(std::string(bytes)).empty())
        {
            for (int i = 0; i < 6; ++i)
                track.decode(out.data(), 2048);
        }
    }
    {
        audio::MusicTrack track;
        if (track.open(std::string(bytes)).empty())
        {
            for (int i = 0; i < 6; ++i)
                track.decode(out.data(), 2048);
        }
    }
    audio::decode_wav(bytes);
    return 0;
}
