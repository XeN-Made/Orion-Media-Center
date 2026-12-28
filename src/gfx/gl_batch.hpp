// ORION Media Center - OpenGL backend for the 2D draw list.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "gfx/draw_list.hpp"
#include "gfx/font.hpp"
#include "gfx/textures.hpp"
#include "gfx/uploads.hpp"

#include <GL/glcorearb.h>

#include <cstddef>
#include <cstdint>

namespace hui::gfx
{

// Draws a DrawList with one instanced program: all instances are uploaded
// once per frame into an orphaned stream buffer, then each run is one
// glDrawArraysInstancedBaseInstance call (triangle lists only).
class GlBatch final : public Textures
{
  public:
    GlBatch() = default;
    GlBatch(const GlBatch &) = delete;
    GlBatch &operator=(const GlBatch &) = delete;
    ~GlBatch();

    bool init();
    // Deletes the programs, vertex arrays and buffers; init() recreates them.
    void release();
    // Uploads a font atlas as a single-level R8 texture and gives it one of
    // the font slots; returns the handle DrawList::text takes. With every
    // slot taken it returns a plain texture name, which also works but starts
    // a new draw call wherever that font is used.
    std::uint32_t create_font_texture(const Font &font);
    // Uploads RGBA8 pixels as a single-level texture; returns its name.
    std::uint32_t create_texture(int width, int height, const std::uint8_t *rgba) override;
    void send_rows(std::uint32_t texture, int width, int first, int rows,
                   const std::uint8_t *rgba) override;
    std::size_t room() const override
    {
        return uploads_.left();
    }
    // What goes up in a frame: the app sets the limit, Renderer::begin
    // begins the next frame's.
    UploadRoom &uploads()
    {
        return uploads_;
    }
    // Frees a texture create_texture made. Lists recorded with it must not be
    // drawn afterwards.
    void delete_texture(std::uint32_t texture) override;

    // Draws into the currently bound framebuffer of the given size.
    void draw(const DrawList &list, const Viewport &viewport, int surface_width,
              int surface_height);

    std::size_t last_draw_calls() const
    {
        return draw_calls_;
    }

  private:
    GLuint program_ = 0;
    GLuint vao_ = 0;
    GLuint buffer_ = 0;
    std::size_t capacity_ = 0; // instances
    GLuint mesh_program_ = 0;
    GLuint mesh_vao_ = 0;
    GLuint mesh_buffer_ = 0;
    std::size_t mesh_capacity_ = 0; // vertices
    std::size_t draw_calls_ = 0;
    GLuint font_textures_[kFontSlots] = {};
    std::uint32_t font_count_ = 0;
    UploadRoom uploads_;
};

} // namespace hui::gfx
