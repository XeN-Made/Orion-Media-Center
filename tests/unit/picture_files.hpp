// ORION Media Center - Test support: picture files of one colour.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace hui::testing
{

// An uncompressed TGA whose pixels are colour(x, y), 0xRRGGBB, top row first.
// The decoders tell a picture by its bytes, so the file may go by any name.
// Its folder is made when it is not there. Returns the file's path.
template <typename Colour>
std::string write_picture_of(const std::filesystem::path &file, int width, int height,
                             const Colour &colour)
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
    for (int i = 0; i < width * height; ++i)
    {
        const std::uint32_t rgb = colour(i % width, i / width);
        const char pixel[3] = {static_cast<char>(rgb & 255), static_cast<char>((rgb >> 8) & 255),
                               static_cast<char>((rgb >> 16) & 255)};
        bytes.append(pixel, 3);
    }
    std::ofstream(file, std::ios::binary)
        .write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    return file.string();
}

// The same of one colour.
//
//   title.icon = testing::write_picture(folder / "cover.tga", 2, 2, 0xc02020);
inline std::string write_picture(const std::filesystem::path &file, int width, int height,
                                 std::uint32_t rgb)
{
    return write_picture_of(file, width, height, [rgb](int, int) { return rgb; });
}

// A file that is no picture.
inline std::string write_rubbish(const std::filesystem::path &file)
{
    std::filesystem::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << "this is not a picture";
    return file.string();
}

// A GIF that moves: a frame of each of these colours (at most 127), a tenth of
// a second each. Its codes are not packed, only started anew before they
// would grow longer than a byte.
inline std::string moving_gif(int width, int height, const std::vector<std::uint32_t> &colours)
{
    const auto two = [](int value)
    { return std::string{static_cast<char>(value & 255), static_cast<char>((value >> 8) & 255)}; };
    std::string bytes = "GIF89a" + two(width) + two(height) + std::string("\xf6\0\0", 3);
    for (std::size_t i = 0; i < 128; ++i)
    {
        const std::uint32_t rgb = i < colours.size() ? colours[i] : 0;
        bytes += static_cast<char>((rgb >> 16) & 255);
        bytes += static_cast<char>((rgb >> 8) & 255);
        bytes += static_cast<char>(rgb & 255);
    }
    constexpr int kPixels = 120; // to a block
    for (std::size_t i = 0; i < colours.size(); ++i)
    {
        bytes += std::string("\x21\xf9\x04\x04", 4) + two(10) + std::string("\0\0", 2);
        bytes += "\x2c" + two(0) + two(0) + two(width) + two(height) + std::string("\0\x07", 2);
        for (int left = width * height; left > 0; left -= kPixels)
        {
            const int count = std::min(left, kPixels);
            bytes += static_cast<char>(count + 1);
            bytes += '\x80';
            bytes += std::string(static_cast<std::size_t>(count), static_cast<char>(i));
        }
        bytes += std::string("\x01\x81\0", 3);
    }
    return bytes + ';';
}

// A PNG of 4 x 4 pixels in two colours: what a server sends for a picture (a
// sheet of a single colour is how it says that it has none).
inline std::string small_png()
{
    constexpr unsigned char kPixels[] = {
        0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48,
        0x44, 0x52, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x04, 0x08, 0x02, 0x00, 0x00,
        0x00, 0x26, 0x93, 0x09, 0x29, 0x00, 0x00, 0x00, 0x18, 0x49, 0x44, 0x41, 0x54, 0x78,
        0xda, 0x63, 0x78, 0x30, 0x41, 0xc1, 0x20, 0xe1, 0x00, 0x84, 0x64, 0x80, 0xb3, 0x80,
        0x24, 0x03, 0x4e, 0x19, 0x00, 0x57, 0xd2, 0x17, 0x01, 0x59, 0x4f, 0xf6, 0xd6, 0x00,
        0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82};
    return {reinterpret_cast<const char *>(kPixels), sizeof(kPixels)};
}

// A PNG of this size (small: its bytes are kept as they are), its upper half
// in one colour and its lower in another: a scan of the back of a case, which
// has to have the shape of one.
inline std::string png_picture(int width, int height)
{
    const auto number = [](std::uint32_t value)
    {
        std::string bytes;
        for (int shift = 24; shift >= 0; shift -= 8)
            bytes += static_cast<char>((value >> shift) & 255);
        return bytes;
    };
    const auto chunk = [&number](const std::string &name_and_data)
    {
        std::uint32_t crc = 0xffffffffu;
        for (const char byte : name_and_data)
        {
            crc ^= static_cast<unsigned char>(byte);
            for (int bit = 0; bit < 8; ++bit)
                crc = (crc & 1) != 0 ? 0xedb88320u ^ (crc >> 1) : crc >> 1;
        }
        return number(static_cast<std::uint32_t>(name_and_data.size() - 4)) + name_and_data +
               number(~crc);
    };
    std::string rows;
    for (int y = 0; y < height; ++y)
    {
        rows += '\0'; // no filter
        for (int x = 0; x < width; ++x)
            rows += y * 2 < height ? "\x30\x60\xa0" : "\xe0\xc0\x40";
    }
    std::uint32_t low = 1;
    std::uint32_t high = 0;
    for (const char byte : rows)
    {
        low = (low + static_cast<unsigned char>(byte)) % 65521;
        high = (high + low) % 65521;
    }
    const auto size = static_cast<std::uint32_t>(rows.size());
    std::string packed("\x78\x01\x01", 3); // one block, stored as it is
    for (const std::uint32_t half : {size, ~size})
    {
        packed += static_cast<char>(half & 255);
        packed += static_cast<char>((half >> 8) & 255);
    }
    packed += rows + number(high << 16 | low);
    return std::string("\x89PNG\r\n\x1a\n", 8) +
           chunk("IHDR" + number(static_cast<std::uint32_t>(width)) +
                 number(static_cast<std::uint32_t>(height)) + std::string("\x08\x02\0\0\0", 5)) +
           chunk("IDAT" + packed) + chunk("IEND");
}

} // namespace hui::testing
