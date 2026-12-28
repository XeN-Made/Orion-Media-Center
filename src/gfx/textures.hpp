// ORION Media Center - Textures: making a picture drawable, and letting it go again.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>

namespace hui::gfx
{

// The calls that code which decides what pictures to keep needs from
// whatever draws them. gfx::GlBatch is the one that draws; a test has one
// that only counts, so such code runs, and is tested, with no OpenGL.
//
//   void show(gfx::Textures &textures, const library::Image &image)
//   {
//       const std::uint32_t texture =
//           textures.create_texture(image.width, image.height, image.rgba.data());
//       ...
//       textures.delete_texture(texture);
//   }
class Textures
{
  public:
    // RGBA8 pixels, top row first, as a single-level texture: its name.
    // Without pixels (null) they are sent afterwards, by send_rows.
    virtual std::uint32_t create_texture(int width, int height, const std::uint8_t *rgba) = 0;
    // The next rows of such a texture, `first` of them down from its top: a
    // large picture goes up over several frames, and none waits for all of
    // it (gfx::RisingTexture). Nothing may draw it before it has every row.
    virtual void send_rows(std::uint32_t texture, int width, int first, int rows,
                           const std::uint8_t *rgba) = 0;
    // The bytes of pixels this frame has room for still. Only what goes up
    // in parts keeps to it: a small picture is sent whole all the same, and
    // counted.
    virtual std::size_t room() const = 0;
    // Frees a texture create_texture made (0 is none, and is ignored). Lists
    // recorded with it must not be drawn afterwards.
    virtual void delete_texture(std::uint32_t texture) = 0;

  protected:
    // Never destroyed through this type.
    ~Textures() = default;
};

} // namespace hui::gfx
