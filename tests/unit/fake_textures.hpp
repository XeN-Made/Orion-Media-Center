// ORION Media Center - Test support: textures that are only counted.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "gfx/textures.hpp"
#include "gfx/uploads.hpp"

#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace hui::testing
{

// gfx::Textures with no OpenGL. A name is given once and never again (OpenGL
// hands a freed name to the next texture), so a test sees a texture freed
// twice, one freed that was never made, and one a title still has after it
// was freed. A frame has room for everything until a test says otherwise:
//
//   textures.uploads.limit(100); // bytes of pixels
//   textures.uploads.next_frame();
class FakeTextures final : public gfx::Textures
{
  public:
    struct Made
    {
        int width = 0;
        int height = 0;
        std::uint32_t colour = 0; // its first pixel, 0xRRGGBB
        std::uint32_t foot = 0;   // the first of its last row
        int rows = 0;             // that have come
    };

    std::uint32_t create_texture(int width, int height, const std::uint8_t *rgba) override
    {
        if (refuse)
            return 0;
        Made made;
        made.width = width;
        made.height = height;
        if (rgba != nullptr && width > 0 && height > 0)
        {
            made.colour = first_of(rgba);
            made.foot = last_of(rgba, width, height);
            made.rows = height;
            count(width, height);
        }
        const std::uint32_t name = ++last_;
        live_.emplace(name, made);
        history_.push_back(made);
        ++created;
        return name;
    }
    void send_rows(std::uint32_t texture, int width, int first, int rows,
                   const std::uint8_t *rgba) override
    {
        const auto found = live_.find(texture);
        // From the top down, each once, and none past the end.
        if (found == live_.end() || width != found->second.width || rows <= 0 ||
            first != found->second.rows || first + rows > found->second.height)
        {
            ++bad_rows;
            return;
        }
        if (first == 0)
            found->second.colour = first_of(rgba);
        found->second.foot = last_of(rgba, width, rows);
        found->second.rows += rows;
        count(width, rows);
    }
    std::size_t room() const override
    {
        return uploads.left();
    }
    void delete_texture(std::uint32_t texture) override
    {
        if (texture == 0)
            return; // as OpenGL takes it
        if (live_.erase(texture) != 0)
            ++freed;
        else
            ++bad_frees;
    }

    bool live(std::uint32_t texture) const
    {
        return live_.count(texture) != 0;
    }
    // What a texture was made of; all zero for one that is not there.
    Made made(std::uint32_t texture) const
    {
        const auto found = live_.find(texture);
        return found == live_.end() ? Made() : found->second;
    }
    // How many textures there are now.
    std::size_t count() const
    {
        return live_.size();
    }
    // How many were ever made of a picture that begins with this colour.
    int made_of(std::uint32_t colour) const
    {
        int count = 0;
        for (const Made &made : history_)
            count += made.colour == colour ? 1 : 0;
        return count;
    }

    int created = 0;
    int freed = 0;
    int bad_frees = 0;    // freed twice, or never made
    int bad_rows = 0;     // sent twice, out of turn, or to a texture that is not there
    std::size_t sent = 0; // bytes of pixels, in all
    bool refuse = false;  // textures cannot be made (0), as when memory is short
    gfx::UploadRoom uploads;

  private:
    void count(int width, int rows)
    {
        const std::size_t bytes =
            static_cast<std::size_t>(width) * 4 * static_cast<std::size_t>(rows);
        sent += bytes;
        uploads.sent(bytes);
    }
    static std::uint32_t first_of(const std::uint8_t *rgba)
    {
        return (static_cast<std::uint32_t>(rgba[0]) << 16) |
               (static_cast<std::uint32_t>(rgba[1]) << 8) | rgba[2];
    }
    static std::uint32_t last_of(const std::uint8_t *rgba, int width, int rows)
    {
        return first_of(rgba +
                        static_cast<std::size_t>(width) * 4 * static_cast<std::size_t>(rows - 1));
    }

    std::unordered_map<std::uint32_t, Made> live_;
    std::vector<Made> history_;
    std::uint32_t last_ = 1000;
};

} // namespace hui::testing
