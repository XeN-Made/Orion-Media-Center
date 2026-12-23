// ORION Media Center - Test support: picture files of one colour.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>

namespace hui::testing
{

// An uncompressed TGA of one colour (0xRRGGBB), top row first. The decoders
// tell a picture by its bytes, so the file may go by any name. Its folder is
// made when it is not there. Returns the file's path.
//
//   title.icon = testing::write_picture(folder / "cover.tga", 2, 2, 0xc02020);
inline std::string write_picture(const std::filesystem::path &file, int width, int height,
                                 std::uint32_t rgb)
{
    std::filesystem::create_directories(file.parent_path());
    const unsigned char header[18] = {0,
                                      0,
                                      2, // true colour, not compressed
                                      0,
                                      0,
                                      0,
                                      0,
                                      0,
                                      0,
                                      0,
                                      0,
                                      0,
                                      static_cast<unsigned char>(width & 255),
                                      static_cast<unsigned char>(width >> 8),
                                      static_cast<unsigned char>(height & 255),
                                      static_cast<unsigned char>(height >> 8),
                                      24,
                                      0x20};
    std::string bytes(reinterpret_cast<const char *>(header), sizeof(header));
    const char pixel[3] = {static_cast<char>(rgb & 255), static_cast<char>((rgb >> 8) & 255),
                           static_cast<char>((rgb >> 16) & 255)};
    for (int i = 0; i < width * height; ++i)
        bytes.append(pixel, 3);
    std::ofstream(file, std::ios::binary)
        .write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    return file.string();
}

// A file that is no picture.
inline std::string write_rubbish(const std::filesystem::path &file)
{
    std::filesystem::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << "this is not a picture";
    return file.string();
}

} // namespace hui::testing
