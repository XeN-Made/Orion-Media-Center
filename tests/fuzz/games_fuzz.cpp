// ORION Media Center - Fuzz program: the readers that look into a game's own file for its ID.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/emulators.hpp"
#include "scratch.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

using namespace hui;

namespace
{

constexpr long kSector = 2048;
constexpr long kRawSector = 2352;

// A kind of game file. What comes before its first header says nothing on a
// disc, and a run would hardly get past those 32 KB: the input is what follows.
struct Kind
{
    const char *file;
    long header;
    std::string (*read)(const std::string &file);
};
constexpr Kind kKinds[] = {
    {"/disc.iso", 16 * kSector, library::read_ps1_serial},
    {"/disc.bin", 16 * kRawSector, library::read_ps1_serial},
    {"/disc.cue", 0, library::read_ps1_serial},
    {"/disc.pbp", 0, library::read_ps1_serial},
    {"/disc.iso", 16 * kSector, library::read_ps3_serial},
    {"/disc.iso", 32 * kSector, library::xbox360_title_id},
    {"/default.xex", 0, library::xbox360_title_id},
    {"/package", 0, library::xbox360_title_id},
    {"/card.nds", 0, library::read_handheld_code},
    {"/card.zip", 0, library::read_handheld_code},
    {"/card.3ds", 0, library::read_handheld_code},
    {"/card.cxi", 0, library::read_handheld_code},
    {"/meta/meta.xml", 0, nullptr},
};

} // namespace

// The first byte says which kind of file the others are.
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size)
{
    static const std::string dir = fuzz::scratch_folder("games");
    static const bool made = ::mkdir(dir.c_str(), 0777) == 0 &&
                             ::mkdir((dir + "/code").c_str(), 0777) == 0 &&
                             ::mkdir((dir + "/meta").c_str(), 0777) == 0;
    if (!made || size == 0)
        return 0;
    const Kind &kind = kKinds[data[0] % std::size(kKinds)];
    const std::string path = dir + kind.file;
    std::FILE *out = std::fopen(path.c_str(), "wb");
    if (out == nullptr)
        return 0;
    std::fseek(out, kind.header, SEEK_SET);
    std::fwrite(data + 1, 1, size - 1, out);
    std::fclose(out);
    if (kind.read != nullptr)
        kind.read(path);
    else // a Wii U game's description, beside the program it is asked for by
        library::read_wiiu_id(dir + "/code/game.rpx");
    return 0;
}
