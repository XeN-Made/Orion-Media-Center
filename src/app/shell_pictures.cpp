// ORION Media Center - The shell's large pictures on their way to the graphics chip.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/shell.hpp"

#include <algorithm>
#include <mutex>
#include <utility>

namespace hui::app
{

void Shell::upload_picture(PictureLoad &load, gfx::Textures &textures, bool let_go,
                           std::uint32_t *texture, float *aspect, library::PictureTones *tones)
{
    for (const std::uint32_t old : load.retired)
        textures.delete_texture(old);
    load.retired.clear();
    const auto retire = [&]
    {
        if (load.textures.empty() && *texture != 0)
            load.retired.push_back(*texture);
        load.retired.insert(load.retired.end(), load.textures.begin(), load.textures.end());
        load.textures.clear();
        load.clock = library::AnimationClock();
        *texture = 0;
    };
    const auto stop = [&]
    {
        if (const std::uint32_t half = load.rising.take(); half != 0)
            load.retired.push_back(half);
        load.going_up = library::Image();
        load.replaces = false;
    };
    if (let_go)
    {
        // Let go: the texture goes, and the same picture asked for again
        // is read again.
        retire();
        stop();
        load.moves = false; // a frame its worker still queues is nobody's
        if (!load.busy.load())
            load.decoding.clear();
        const std::lock_guard<std::mutex> lock(load.mutex);
        load.frames.clear();
        load.frame_bytes = 0;
        load.image = library::Image();
        load.ready = false;
        return;
    }
    {
        const std::lock_guard<std::mutex> lock(load.mutex);
        if (load.ready)
        {
            // Another picture. What is shown stays until this one is whole;
            // one that could not be read leaves nothing at once.
            load.ready = false;
            stop();
            load.moves = load.moving;
            load.coming = load.made;
            load.replaces = true;
            load.going_up = std::exchange(load.image, library::Image());
            if (!load.moves && load.going_up.rgba.empty())
            {
                retire();
                load.shown = load.coming;
                load.replaces = false;
            }
        }
    }
    for (;;)
    {
        if (load.going_up.rgba.empty())
        {
            // The next frame of one that moves, if it is decoded.
            const std::lock_guard<std::mutex> lock(load.mutex);
            if (!load.moves || load.frames.empty())
                break;
            load.going_up = std::move(load.frames.front().first);
            load.going_up_delay = load.frames.front().second;
            load.frame_bytes -= load.going_up.rgba.size();
            load.frames.pop_front();
        }
        const library::Image &image = load.going_up;
        if (!load.rising.send(textures, image.width, image.height, image.rgba.data()))
            break; // the next call goes on with it
        if (std::exchange(load.replaces, false))
        {
            retire();
            load.shown = load.coming;
            *tones = {};
        }
        *aspect = static_cast<float>(image.width) / static_cast<float>(image.height);
        *tones = library::widest(*tones, library::picture_tones(image, library::kScreenShape));
        if (load.moves)
        {
            load.textures.push_back(load.rising.take());
            load.clock.delays.push_back(load.going_up_delay);
        }
        else
        {
            *texture = load.rising.take();
        }
        load.going_up = library::Image();
    }
    if (load.textures.empty())
        return;
    *texture = load.textures[std::min(load.clock.frame, load.textures.size() - 1)];
    if (load.replaces)
        return; // these are the last one's still, and so is the clock
    const std::lock_guard<std::mutex> lock(load.mutex);
    load.clock.complete = load.moving_done && load.frames.empty() && load.going_up.rgba.empty();
}

void Shell::upload_backdrop(gfx::Textures &textures)
{
    // A game's picture stays up until another replaces it; the player's own
    // goes when its path is emptied.
    upload_picture(backdrop_, textures, false, &context_.backdrop_texture,
                   &context_.backdrop_aspect, &context_.backdrop_tones);
    context_.backdrop_shown = backdrop_.shown.substr(0, backdrop_.shown.find('\n'));
    upload_picture(wallpaper_, textures, context_.wallpaper_path.empty(),
                   &context_.wallpaper_texture, &context_.wallpaper_aspect,
                   &context_.wallpaper_tones);
}

} // namespace hui::app
