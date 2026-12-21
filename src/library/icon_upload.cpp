// ORION Media Center - Title icons: uploading them as textures (needs OpenGL).
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/save_file.hpp"
#include "gfx/gl_batch.hpp"
#include "library/case_templates.hpp"
#include "library/icon.hpp"
#include "library/picture_decoder.hpp"

#include <algorithm>
#include <cctype>
#include <string>

namespace hui::library
{

namespace
{

// A launcher icon is a few hundred kilobytes; refuse anything absurd.
constexpr std::size_t kMaxFile = 8u << 20;

bool load_icon(Title &title, gfx::GlBatch &batch)
{
    if (title.icon.empty() || title.texture != 0)
        return false;
    std::string bytes;
    Image image;
    if (!save::read_file(title.icon, &bytes, kMaxFile) || !decode_png(bytes, kIconSize, &image))
        return false;
    title.texture = batch.create_texture(image.width, image.height, image.rgba.data());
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
void take_case_template(Library &library, DecodedPictures::Case &decoded, gfx::GlBatch &batch)
{
    if (library.cases.size() >= 48)
        return;
    CaseTemplate shell = std::move(decoded.shell);
    const Image &picture = decoded.picture;
    shell.texture = batch.create_texture(picture.width, picture.height, picture.rgba.data());
    if (shell.texture == 0)
        return;
    for (auto at = library.cases.begin(); at != library.cases.end(); ++at)
    {
        if (at->key == shell.key)
        {
            batch.delete_texture(at->texture);
            library.cases.erase(at);
            break;
        }
    }
    library.cases.push_back(std::move(shell));
}

} // namespace

int load_icons(Library &library, gfx::GlBatch &batch)
{
    int uploaded = 0;
    for (Title &title : library.titles)
    {
        if (!title.is_rom())
            uploaded += load_icon(title, batch) ? 1 : 0;
    }
    return uploaded;
}

int load_wanted_icons(Library &library, std::vector<std::string> *ids, gfx::GlBatch &batch,
                      int budget)
{
    int uploaded = 0;
    std::size_t done = 0;
    for (; done < ids->size() && uploaded < budget; ++done)
    {
        const std::string &id = (*ids)[done];
        const auto title = std::find_if(library.titles.begin(), library.titles.end(),
                                        [&](const Title &t) { return t.id == id; });
        if (title != library.titles.end() && title->texture == 0)
            uploaded += load_icon(*title, batch) ? 1 : 0;
    }
    ids->erase(ids->begin(), ids->begin() + static_cast<std::ptrdiff_t>(done));
    return uploaded;
}

int load_sharp_icons(Library &library, const std::vector<std::string> &ids, gfx::GlBatch &batch,
                     int budget)
{
    int uploaded = 0;
    for (Title &title : library.titles)
    {
        const bool wanted = std::find(ids.begin(), ids.end(), title.id) != ids.end();
        if (!wanted)
        {
            if (title.sharp_texture != 0)
                batch.delete_texture(title.sharp_texture);
            title.sharp_texture = 0;
            title.sharp_width = title.sharp_height = 0;
            continue;
        }
        if (title.sharp_texture != 0 || title.sharp_width < 0 || title.icon.empty() ||
            uploaded >= budget)
            continue;
        std::string bytes;
        Image image;
        if (!save::read_file(title.icon, &bytes, kMaxFile) ||
            !decode_png(bytes, kSharpSize, &image))
        {
            title.sharp_width = -1;
            continue;
        }
        title.sharp_texture = batch.create_texture(image.width, image.height, image.rgba.data());
        title.sharp_width = title.sharp_texture != 0 ? image.width : -1;
        title.sharp_height = image.height;
        ++uploaded;
    }
    return uploaded;
}

int load_case_templates(Library &library, const std::vector<std::string> &folders,
                        gfx::GlBatch &batch)
{
    for (const CaseTemplate &shell : library.cases)
    {
        if (shell.texture != 0)
            batch.delete_texture(shell.texture);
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
                take_case_template(library, decoded, batch);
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

std::size_t upload_decoded(Library &library, DecodedPictures *decoded, gfx::GlBatch &batch,
                           int budget)
{
    for (; budget > 0 && !decoded->icons.empty(); --budget)
    {
        const DecodedPictures::Icon &icon = decoded->icons.back();
        if (icon.title < library.titles.size() && library.titles[icon.title].texture == 0)
        {
            Title &title = library.titles[icon.title];
            title.texture = batch.create_texture(icon.picture.width, icon.picture.height,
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
        take_case_template(library, decoded->cases.back(), batch);
        decoded->cases.pop_back();
    }
    return decoded->icons.size() + decoded->cases.size();
}

int load_wide_icons(Library &library, const std::vector<std::string> &ids,
                    const std::string &folder, gfx::GlBatch &batch, int budget)
{
    int uploaded = 0;
    for (Title &title : library.titles)
    {
        const bool wanted = std::find(ids.begin(), ids.end(), title.id) != ids.end();
        if (!wanted)
        {
            if (title.wide_texture != 0)
                batch.delete_texture(title.wide_texture);
            title.wide_texture = 0;
            if (title.wide_width > 0)
                title.wide_width = title.wide_height = 0;
            continue;
        }
        if (title.wide_texture != 0 || title.wide_width < 0 || uploaded >= budget)
            continue;
        std::string bytes;
        Image image;
        if (!save::read_file(folder + "/" + title.id + ".tga", &bytes, kMaxFile) ||
            !decode_png(bytes, 1024, &image))
            continue; // not made yet: asked again next frame
        title.wide_texture = batch.create_texture(image.width, image.height, image.rgba.data());
        title.wide_width = title.wide_texture != 0 ? image.width : -1;
        title.wide_height = image.height;
        ++uploaded;
    }
    return uploaded;
}

int load_full_covers(Library &library, const std::vector<std::string> &ids, gfx::GlBatch &batch,
                     int budget)
{
    int uploaded = 0;
    for (Title &title : library.titles)
    {
        const bool wanted = std::find(ids.begin(), ids.end(), title.id) != ids.end();
        if (!wanted)
        {
            if (title.full_texture != 0)
                batch.delete_texture(title.full_texture);
            title.full_texture = 0;
            if (title.full_width > 0)
                title.full_width = title.full_height = 0;
            continue;
        }
        if (title.full_texture != 0 || title.full_width < 0 || title.full_cover.empty() ||
            uploaded >= budget)
            continue;
        std::string bytes;
        Image image;
        if (!save::read_file(title.full_cover, &bytes, kMaxFile) ||
            !decode_png(bytes, kFullSize, &image))
        {
            title.full_width = -1;
            continue;
        }
        title.full_texture = batch.create_texture(image.width, image.height, image.rgba.data());
        title.full_width = title.full_texture != 0 ? image.width : -1;
        title.full_height = image.height;
        ++uploaded;
    }
    return uploaded;
}

void load_disc(Library &library, const std::string &file, gfx::GlBatch &batch)
{
    if (file == library.disc_file)
        return;
    if (library.disc_texture != 0)
        batch.delete_texture(library.disc_texture);
    library.disc_texture = 0;
    library.disc_file = file;
    std::string bytes;
    Image image;
    if (file.empty() || !save::read_file(file, &bytes, kMaxFile) ||
        !decode_png(bytes, kDiscSize, &image))
        return;
    library.disc_texture = batch.create_texture(image.width, image.height, image.rgba.data());
}

// A decoder's keys: the kind of picture ('i' icon, 's' sharp copy, 'f' full
// cover), a colon, the title's id.
void ask_wanted_icons(Library &library, std::vector<std::string> *ids, PictureDecoder &decoder)
{
    std::vector<std::string> waiting;
    for (const std::string &id : *ids)
    {
        const auto title = std::find_if(library.titles.begin(), library.titles.end(),
                                        [&](const Title &t) { return t.id == id; });
        if (title == library.titles.end() || title->texture != 0 || title->icon.empty())
            continue;
        const std::string key = "i:" + id;
        // One being decoded may be an older picture of it: asked again after.
        if (decoder.busy(key))
            waiting.push_back(id);
        else
            decoder.ask(key, title->icon, kIconSize, true); // it leaves *ids: asked once
    }
    *ids = std::move(waiting);
}

void ask_sharp_icons(Library &library, const std::vector<std::string> &ids, gfx::GlBatch &batch,
                     PictureDecoder &decoder)
{
    for (Title &title : library.titles)
    {
        if (std::find(ids.begin(), ids.end(), title.id) == ids.end())
        {
            if (title.sharp_texture != 0)
                batch.delete_texture(title.sharp_texture);
            title.sharp_texture = 0;
            title.sharp_width = title.sharp_height = 0;
            continue;
        }
        if (title.sharp_texture == 0 && title.sharp_width >= 0 && !title.icon.empty())
            decoder.ask("s:" + title.id, title.icon, kSharpSize);
    }
}

void ask_full_covers(Library &library, const std::vector<std::string> &ids, gfx::GlBatch &batch,
                     PictureDecoder &decoder)
{
    for (Title &title : library.titles)
    {
        if (std::find(ids.begin(), ids.end(), title.id) == ids.end())
        {
            if (title.full_texture != 0)
                batch.delete_texture(title.full_texture);
            title.full_texture = 0;
            if (title.full_width > 0)
                title.full_width = title.full_height = 0;
            continue;
        }
        if (title.full_texture == 0 && title.full_width >= 0 && !title.full_cover.empty())
            decoder.ask("f:" + title.id, title.full_cover, kFullSize);
    }
}

int upload_pictures(Library &library, PictureDecoder &decoder, gfx::GlBatch &batch, int budget)
{
    int uploaded = 0;
    for (const PictureDecoder::Picture &picture : decoder.take(budget))
    {
        if (picture.key.size() < 3)
            continue;
        const std::string id = picture.key.substr(2);
        const Image &image = picture.image;
        for (Title &title : library.titles)
        {
            if (title.id != id)
                continue;
            // A picture of a file the title no longer shows is dropped; what
            // it shows now is asked for on the next frame.
            switch (picture.key[0])
            {
            case 'i':
                if (title.texture != 0 || title.icon != picture.path || !picture.ok)
                    break;
                title.texture = batch.create_texture(image.width, image.height, image.rgba.data());
                title.icon_width = image.width;
                title.icon_height = image.height;
                title.edge_colour = edge_colour(image);
                title.edge_known = true;
                ++uploaded;
                break;
            case 's':
                if (title.sharp_texture != 0 || title.sharp_width < 0 || title.icon != picture.path)
                    break;
                if (picture.ok)
                    title.sharp_texture =
                        batch.create_texture(image.width, image.height, image.rgba.data());
                title.sharp_width = title.sharp_texture != 0 ? image.width : -1;
                title.sharp_height = image.height;
                ++uploaded;
                break;
            case 'f':
                if (title.full_texture != 0 || title.full_width < 0 ||
                    title.full_cover != picture.path)
                    break;
                if (picture.ok)
                    title.full_texture =
                        batch.create_texture(image.width, image.height, image.rgba.data());
                title.full_width = title.full_texture != 0 ? image.width : -1;
                title.full_height = image.height;
                ++uploaded;
                break;
            default:
                break;
            }
        }
    }
    return uploaded;
}

} // namespace hui::library
