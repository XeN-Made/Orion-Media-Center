// ORION Media Center - Title icons and case pictures: what a start reads, decodes and uploads.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/save_file.hpp"
#include "gfx/textures.hpp"
#include "library/case_templates.hpp"
#include "library/icon.hpp"

#include <algorithm>
#include <cctype>
#include <string>

namespace hui::library
{

namespace
{

// A launcher icon is a few hundred kilobytes; refuse anything absurd.
constexpr std::size_t kMaxFile = 8u << 20;

bool load_icon(Title &title, gfx::Textures &textures)
{
    if (title.icon.empty() || title.texture != 0)
        return false;
    std::string bytes;
    Image image;
    if (!save::read_file(title.icon, &bytes, kMaxFile) || !decode_png(bytes, kIconSize, &image))
        return false;
    title.texture = textures.create_texture(image.width, image.height, image.rgba.data());
    title.icon_width = image.width;
    title.icon_height = image.height;
    title.edge_colour = edge_colour(image);
    title.edge_known = true;
    return title.texture != 0;
}

// One picture in a cases folder, read and decoded: false unless it decodes
// and has a window.
bool decode_case_template(const std::string &folder, const save::DirectoryEntry &entry, bool sleeve,
                          DecodedPictures::Case *out)
{
    const std::string &name = entry.name;
    const std::size_t dot = name.rfind('.');
    if (entry.directory || dot == std::string::npos || dot == 0)
        return false;
    // PNG, WebP, or JPEG (no transparency: its window is a flat colour).
    std::string extension = name.substr(dot);
    for (char &c : extension)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (extension != ".png" && extension != ".jpg" && extension != ".jpeg" && extension != ".webp")
        return false;
    std::string bytes;
    Image &picture = out->picture;
    CaseWindow window;
    if (!save::read_file(folder + "/" + name, &bytes, kMaxFile) ||
        !decode_png(bytes, kSharpSize, &picture) || !find_case_window(picture, &window))
        return false;
    CaseTemplate &shell = out->shell;
    shell = {};
    for (const char c : name.substr(0, dot))
        shell.key += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    shell.width = picture.width;
    shell.height = picture.height;
    shell.window_x = window.x;
    shell.window_y = window.y;
    shell.window_w = window.w;
    shell.window_h = window.h;
    shell.window_solid = window.solid;
    shell.sleeve = sleeve;
    return true;
}

// Uploads a decoded case picture; one of the same name taken before (ORION's
// own) gives way to it.
void take_case_template(Library &library, DecodedPictures::Case &decoded, gfx::Textures &textures)
{
    if (library.cases.size() >= 48)
        return;
    CaseTemplate shell = std::move(decoded.shell);
    const Image &picture = decoded.picture;
    shell.texture = textures.create_texture(picture.width, picture.height, picture.rgba.data());
    if (shell.texture == 0)
        return;
    for (auto at = library.cases.begin(); at != library.cases.end(); ++at)
    {
        if (at->key == shell.key)
        {
            textures.delete_texture(at->texture);
            library.cases.erase(at);
            break;
        }
    }
    library.cases.push_back(std::move(shell));
}

} // namespace

int load_icons(Library &library, gfx::Textures &textures)
{
    int uploaded = 0;
    for (Title &title : library.titles)
    {
        if (!title.is_rom())
            uploaded += load_icon(title, textures) ? 1 : 0;
    }
    return uploaded;
}

int load_case_templates(Library &library, const std::vector<std::string> &folders,
                        gfx::Textures &textures)
{
    for (const CaseTemplate &shell : library.cases)
    {
        if (shell.texture != 0)
            textures.delete_texture(shell.texture);
    }
    library.cases.clear();
    // The first of several folders is ORION's own: printed sleeves.
    for (std::size_t i = 0; i < folders.size(); ++i)
    {
        const bool sleeve = i == 0 && folders.size() > 1;
        for (const save::DirectoryEntry &entry : save::list_directory(folders[i]))
        {
            DecodedPictures::Case decoded;
            if (decode_case_template(folders[i], entry, sleeve, &decoded))
                take_case_template(library, decoded, textures);
        }
    }
    return static_cast<int>(library.cases.size());
}

void decode_pictures(const Library &library, const std::vector<std::string> &case_folders,
                     DecodedPictures *out)
{
    for (std::size_t i = 0; i < library.titles.size(); ++i)
    {
        const Title &title = library.titles[i];
        if (title.is_rom() || title.icon.empty() || title.texture != 0)
            continue;
        std::string bytes;
        DecodedPictures::Icon icon;
        icon.title = i;
        if (save::read_file(title.icon, &bytes, kMaxFile) &&
            decode_png(bytes, kIconSize, &icon.picture))
            out->icons.push_back(std::move(icon));
    }
    for (std::size_t i = 0; i < case_folders.size(); ++i)
    {
        const bool sleeve = i == 0 && case_folders.size() > 1;
        for (const save::DirectoryEntry &entry : save::list_directory(case_folders[i]))
        {
            DecodedPictures::Case decoded;
            if (out->cases.size() < 64 &&
                decode_case_template(case_folders[i], entry, sleeve, &decoded))
                out->cases.push_back(std::move(decoded));
        }
    }
    // upload_decoded takes from the back: the first found goes first.
    std::reverse(out->icons.begin(), out->icons.end());
    std::reverse(out->cases.begin(), out->cases.end());
}

std::size_t upload_decoded(Library &library, DecodedPictures *decoded, gfx::Textures &textures,
                           int budget)
{
    for (; budget > 0 && !decoded->icons.empty(); --budget)
    {
        const DecodedPictures::Icon &icon = decoded->icons.back();
        if (icon.title < library.titles.size() && library.titles[icon.title].texture == 0)
        {
            Title &title = library.titles[icon.title];
            title.texture = textures.create_texture(icon.picture.width, icon.picture.height,
                                                    icon.picture.rgba.data());
            title.icon_width = icon.picture.width;
            title.icon_height = icon.picture.height;
            title.edge_colour = edge_colour(icon.picture);
            title.edge_known = true;
        }
        decoded->icons.pop_back();
    }
    for (; budget > 0 && !decoded->cases.empty(); --budget)
    {
        take_case_template(library, decoded->cases.back(), textures);
        decoded->cases.pop_back();
    }
    return decoded->icons.size() + decoded->cases.size();
}

} // namespace hui::library
