// ORION Media Center - Sleeves: a case's full cover put together from its back, spine and front.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/sleeve.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>

namespace hui::library
{

namespace
{

constexpr const char *kOplArt =
    "https://raw.githubusercontent.com/Luden02/psx-ps2-opl-art-database/main/";

bool has_pixels(const Image &image)
{
    return image.width > 0 && image.height > 0 &&
           image.rgba.size() >=
               static_cast<std::size_t>(image.width) * static_cast<std::size_t>(image.height) * 4;
}

// `from` stretched over the columns [x0, x0 + wide) of `to`, each pixel the
// blend of the four nearest it.
void stretch(const Image &from, Image *to, int x0, int wide)
{
    for (int y = 0; y < to->height; ++y)
    {
        const float fy = (static_cast<float>(y) + 0.5f) * static_cast<float>(from.height) /
                             static_cast<float>(to->height) -
                         0.5f;
        const int ya = std::clamp(static_cast<int>(std::floor(fy)), 0, from.height - 1);
        const int yb = std::min(ya + 1, from.height - 1);
        const float ty = std::clamp(fy - static_cast<float>(ya), 0.0f, 1.0f);
        for (int x = 0; x < wide; ++x)
        {
            const float fx = (static_cast<float>(x) + 0.5f) * static_cast<float>(from.width) /
                                 static_cast<float>(wide) -
                             0.5f;
            const int xa = std::clamp(static_cast<int>(std::floor(fx)), 0, from.width - 1);
            const int xb = std::min(xa + 1, from.width - 1);
            const float tx = std::clamp(fx - static_cast<float>(xa), 0.0f, 1.0f);
            const auto at = [&](int px, int py)
            {
                return &from.rgba[(static_cast<std::size_t>(py) *
                                       static_cast<std::size_t>(from.width) +
                                   static_cast<std::size_t>(px)) *
                                  4];
            };
            const std::uint8_t *corners[4] = {at(xa, ya), at(xb, ya), at(xa, yb), at(xb, yb)};
            std::uint8_t *out =
                &to->rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(to->width) +
                           static_cast<std::size_t>(x0 + x)) *
                          4];
            for (int c = 0; c < 3; ++c)
            {
                const float top = static_cast<float>(corners[0][c]) * (1.0f - tx) +
                                  static_cast<float>(corners[1][c]) * tx;
                const float bottom = static_cast<float>(corners[2][c]) * (1.0f - tx) +
                                     static_cast<float>(corners[3][c]) * tx;
                out[c] = static_cast<std::uint8_t>(
                    std::clamp(top * (1.0f - ty) + bottom * ty + 0.5f, 0.0f, 255.0f));
            }
            out[3] = 255;
        }
    }
}

} // namespace

Image compose_sleeve(const Image &back, const Image &spine, const Image &front,
                     const CaseShape &shape, int height)
{
    Image sleeve;
    if (!has_pixels(back) || !has_pixels(front) || height < 1 || shape.height <= 0.0f ||
        shape.width <= 0.0f)
        return sleeve;
    const float per_mm = static_cast<float>(height) / shape.height;
    const int face = std::max(1, static_cast<int>(std::lround(shape.width * per_mm)));
    const int edge = std::max(1, static_cast<int>(std::lround(shape.depth * per_mm)));
    sleeve.width = 2 * face + edge;
    sleeve.height = height;
    sleeve.rgba.assign(
        static_cast<std::size_t>(sleeve.width) * static_cast<std::size_t>(sleeve.height) * 4, 255);
    stretch(back, &sleeve, 0, face);
    stretch(front, &sleeve, face + edge, face);
    if (has_pixels(spine))
        stretch(spine, &sleeve, face, edge);
    else
    {
        // No spine came: the back's own colour, darker, as plain spines are.
        std::uint64_t sum[3] = {0, 0, 0};
        const std::size_t pixels =
            static_cast<std::size_t>(back.width) * static_cast<std::size_t>(back.height);
        for (std::size_t i = 0; i < pixels; ++i)
        {
            for (std::size_t c = 0; c < 3; ++c)
                sum[c] += back.rgba[i * 4 + c];
        }
        for (int y = 0; y < height; ++y)
        {
            for (int x = face; x < face + edge; ++x)
            {
                std::uint8_t *out = &sleeve.rgba[(static_cast<std::size_t>(y) *
                                                      static_cast<std::size_t>(sleeve.width) +
                                                  static_cast<std::size_t>(x)) *
                                                 4];
                for (std::size_t c = 0; c < 3; ++c)
                    out[c] =
                        static_cast<std::uint8_t>(sum[c] / std::max<std::size_t>(pixels, 1) / 2);
            }
        }
    }
    return sleeve;
}

std::string opl_art_id(std::string_view serial)
{
    // "SLUS-21678", "SLUS_216.78" and "SLUS21678" are all the one game.
    std::string letters;
    std::string digits;
    for (const char c : serial)
    {
        const auto u = static_cast<unsigned char>(c);
        if (std::isalpha(u) != 0 && digits.empty())
            letters += static_cast<char>(std::toupper(u));
        else if (std::isdigit(u) != 0)
            digits += c;
        else if (c != '-' && c != '_' && c != '.' && c != ' ')
            return {};
    }
    if (letters.size() != 4 || digits.size() != 5)
        return {};
    return letters + "_" + digits.substr(0, 3) + "." + digits.substr(3);
}

std::string opl_art_url(std::string_view serial, std::string_view kind, std::string_view folder)
{
    const std::string id = opl_art_id(serial);
    if (id.empty())
        return {};
    return std::string(kOplArt) + std::string(folder) + "/" + id + "/" + id + "_" +
           std::string(kind) + ".png";
}

} // namespace hui::library
