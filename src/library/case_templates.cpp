// ORION Media Center - Case templates: a player's case picture with the cover in its window.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/case_templates.hpp"

#include "library/game_machines.hpp"

#include "library/emulators.hpp"

#include <algorithm>
#include <cctype>

namespace hui::library
{

namespace
{

constexpr std::uint8_t kClear = 64; // alpha below this is the window

bool clear(const Image &picture, int x, int y)
{
    const std::size_t pixel =
        static_cast<std::size_t>(y) * static_cast<std::size_t>(picture.width) +
        static_cast<std::size_t>(x);
    return picture.rgba[pixel * 4 + 3] < kClear; // its alpha
}

// The middle's colour, for a window that is a flat colour: a pixel is in it
// when no channel differs by more than this.
constexpr int kSameColour = 24;

bool same_colour(const Image &picture, int x, int y, const std::uint8_t *middle)
{
    const std::size_t pixel =
        static_cast<std::size_t>(y) * static_cast<std::size_t>(picture.width) +
        static_cast<std::size_t>(x);
    for (int channel = 0; channel < 4; ++channel)
    {
        const int difference =
            static_cast<int>(picture.rgba[pixel * 4 + channel]) - static_cast<int>(middle[channel]);
        if (difference > kSameColour || difference < -kSameColour)
            return false;
    }
    return true;
}

std::string simple(std::string_view name)
{
    std::string key;
    for (const char c : name)
    {
        if (std::isalnum(static_cast<unsigned char>(c)) != 0)
            key += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return key;
}

} // namespace

bool find_case_window(const Image &picture, CaseWindow *window)
{
    *window = CaseWindow();
    if (picture.width < 8 || picture.height < 8 ||
        picture.rgba.size() != static_cast<std::size_t>(picture.width) * picture.height * 4)
        return false;
    const int cx = picture.width / 2;
    const int cy = picture.height / 2;
    const bool solid = !clear(picture, cx, cy);
    std::uint8_t middle[4] = {};
    for (int channel = 0; channel < 4; ++channel)
        middle[channel] = picture.rgba[(static_cast<std::size_t>(cy) * picture.width + cx) * 4 +
                                       static_cast<std::size_t>(channel)];
    const auto inside = [&](int x, int y)
    { return solid ? same_colour(picture, x, y, middle) : clear(picture, x, y); };
    int left = cx;
    int right = cx;
    int top = cy;
    int bottom = cy;
    while (left > 0 && inside(left - 1, cy))
        --left;
    while (right < picture.width - 1 && inside(right + 1, cy))
        ++right;
    while (top > 0 && inside(cx, top - 1))
        --top;
    while (bottom < picture.height - 1 && inside(cx, bottom + 1))
        ++bottom;
    const int w = right - left + 1;
    const int h = bottom - top + 1;
    if (w * 3 < picture.width || h * 3 < picture.height)
        return false;
    const float width = static_cast<float>(picture.width);
    const float height = static_cast<float>(picture.height);
    window->x = static_cast<float>(left) / width;
    window->y = static_cast<float>(top) / height;
    window->w = static_cast<float>(w) / width;
    window->h = static_cast<float>(h) / height;
    window->solid = solid;
    int highest = top;
    for (int x = left; x <= right && !solid; ++x)
    {
        int y = top;
        while (y > 0 && inside(x, y) && inside(x, y - 1))
            --y;
        highest = std::min(highest, y);
    }
    window->rise = static_cast<float>(top - highest) / height;
    return true;
}

std::string case_key(const Title &title, std::string *alias)
{
    if (alias != nullptr)
        alias->clear();
    if (const std::string &system = look_system(title); !system.empty())
    {
        if (alias != nullptr)
            *alias = esde_system_name(system);
        return simple(short_system_name(system));
    }
    switch (shelf_of(title))
    {
    case Shelf::homebrew:
        return "homebrew";
    case Shelf::media:
        return "media";
    case Shelf::games:
        break;
    }
    return title.platform == Platform::ps4 ? "ps4" : "ps5";
}

} // namespace hui::library
