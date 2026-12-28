// ORION Media Center - Uploads: how much of the pictures goes to the graphics chip in one frame.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "gfx/textures.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace hui::gfx
{

// The PS5's OpenGL puts every pixel of a texture in its place by itself, on
// the thread that draws: about 8 ms for a million of them, half of a frame's
// time (docs/PERFORMANCE.md). So what goes up in a frame is counted, and a
// large picture goes up over several.

// The bytes of pixels a frame has room for.
class UploadRoom
{
  public:
    static constexpr std::size_t kNoLimit = std::numeric_limits<std::size_t>::max();

    // The most for one frame. As it begins there is no limit: on a PC every
    // picture is whole at once.
    void limit(std::size_t a_frame)
    {
        a_frame_ = a_frame;
    }
    void next_frame()
    {
        sent_ = 0;
    }
    void sent(std::size_t bytes)
    {
        sent_ += bytes;
    }
    std::size_t left() const
    {
        return a_frame_ - std::min(a_frame_, sent_);
    }

  private:
    std::size_t a_frame_ = kNoLimit;
    std::size_t sent_ = 0;
};

// A picture on its way up, as many rows a frame as that has room for.
// Nothing may draw it before it is whole.
//
//   gfx::RisingTexture rising;
//   ...
//   // Each frame, with the same picture, until it says true:
//   if (rising.send(textures, image.width, image.height, image.rgba.data()))
//       shown = rising.take(); // 0 when no texture could be made
//   ...
//   textures.delete_texture(rising.take()); // half way up, and wanted no longer
class RisingTexture
{
  public:
    // Sends the next rows. True once all of them are there, or when there is
    // no memory for a texture.
    bool send(Textures &textures, int width, int height, const std::uint8_t *rgba);
    // Its name (0 for none), the caller's from now on: what is sent next
    // begins another.
    std::uint32_t take();
    bool begun() const
    {
        return texture_ != 0;
    }

  private:
    std::uint32_t texture_ = 0;
    int rows_ = 0; // sent so far
};

} // namespace hui::gfx
