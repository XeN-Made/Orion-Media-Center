// ORION Media Center - Uploads: a large picture sent a few rows a frame.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gfx/uploads.hpp"

#include <utility>

namespace hui::gfx
{

bool RisingTexture::send(Textures &textures, int width, int height, const std::uint8_t *rgba)
{
    if (width <= 0 || height <= 0 || (begun() && rows_ >= height))
        return true;
    const std::size_t row = static_cast<std::size_t>(width) * 4;
    const std::size_t fit = textures.room() / row;
    if (fit == 0)
        return false; // others filled this frame
    if (!begun())
    {
        // Where there is room for all of it, it is one call as ever.
        const bool whole = fit >= static_cast<std::size_t>(height);
        texture_ = textures.create_texture(width, height, whole ? rgba : nullptr);
        rows_ = whole ? height : 0;
        if (whole || !begun())
            return true;
    }
    const int rows = static_cast<int>(std::min(fit, static_cast<std::size_t>(height - rows_)));
    textures.send_rows(texture_, width, rows_, rows, rgba + row * static_cast<std::size_t>(rows_));
    rows_ += rows;
    return rows_ >= height;
}

std::uint32_t RisingTexture::take()
{
    return std::exchange(texture_, 0u);
}

} // namespace hui::gfx
