// ORION Media Center - Pictures: which of the titles' pictures are textures now, and when they go.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/pictures.hpp"

#include <algorithm>
#include <functional>
#include <unordered_set>

namespace hui::library
{

namespace
{

// Decoded pictures taken in one update, for each texture it may make. One
// that makes no texture is still looked for among the titles: hundreds at
// once (a library of titles whose icons cannot be read) are spread over
// frames.
constexpr long long kTakenPerUpload = 8;

bool wanted(std::span<const std::string> ids, const std::string &id)
{
    return std::find(ids.begin(), ids.end(), id) != ids.end();
}

// A decoder's keys: the kind of picture ('i' icon, 's' sharp copy, 'w' wide
// copy, 'f' full cover) and the title's id, or 'd' and the disc's file.
std::string key_of(char kind, const std::string &name)
{
    std::string key;
    key.reserve(name.size() + 2);
    key += kind;
    key += ':';
    key += name;
    return key;
}

} // namespace

Pictures::Pictures(Library &library, gfx::Textures &textures, const Options &options)
    : library_(library), textures_(textures), options_(options), decoder_(options.threaded)
{
}

void Pictures::release(std::uint32_t *texture)
{
    if (*texture != 0)
        let_go_.push_back(std::exchange(*texture, 0u));
}

std::uint32_t Pictures::make(const Image &image)
{
    return textures_.create_texture(image.width, image.height, image.rgba.data());
}

std::string Pictures::wide_file(const std::string &id) const
{
    return library_.state_dir + "/wide/" + id + ".tga";
}

void Pictures::let_go(const std::vector<std::uint32_t> &textures)
{
    for (const std::uint32_t texture : textures)
    {
        if (texture != 0)
            let_go_.push_back(texture);
    }
}

void Pictures::titles_joined()
{
    for (const Title &title : library_.titles)
    {
        if (!title.is_rom() && title.texture == 0 && !title.icon.empty())
            icon_queue_.push_back(title.id);
    }
}

void Pictures::icons_changed(const std::vector<std::string> &ids)
{
    for (const std::string &id : ids)
    {
        for (Title &title : library_.titles)
        {
            if (title.id != id)
                continue;
            release(&title.texture);
            release(&title.sharp_texture);
            title.sharp_width = title.sharp_height = 0; // also one that could not be read
            if (!title.icon.empty())
                icon_queue_.insert(icon_queue_.begin(), id);
        }
    }
}

void Pictures::icons_downloaded(const std::vector<std::pair<std::string, std::string>> &icons)
{
    for (const auto &[id, path] : icons)
    {
        for (Title &title : library_.titles)
        {
            if (title.id != id)
                continue;
            // A picture already shown is replaced (Download HD picture); a
            // game's first one waits until it is wanted on screen.
            const bool shown = title.texture != 0;
            release(&title.texture);
            release(&title.sharp_texture);
            title.sharp_width = title.sharp_height = 0;
            title.icon = path;
            if (shown || !title.is_rom())
                icon_queue_.insert(icon_queue_.begin(), id);
        }
    }
}

void Pictures::drop_full(Title &title)
{
    release(&title.full_texture);
    title.full_width = title.full_height = 0; // also one that could not be read
}

void Pictures::full_covers_changed(const std::vector<std::string> &ids)
{
    for (const std::string &id : ids)
    {
        for (Title &title : library_.titles)
        {
            if (title.id == id)
                drop_full(title);
        }
    }
}

void Pictures::full_covers_downloaded(
    const std::vector<std::pair<std::string, std::string>> &covers)
{
    for (const auto &[id, path] : covers)
    {
        for (Title &title : library_.titles)
        {
            if (title.id != id || !title.full_cover.empty())
                continue;
            title.full_cover = path;
            drop_full(title);
        }
    }
}

void Pictures::update(const Wishes &wishes)
{
    ++frame_;
    // Every design has had an update since these were let go.
    for (const std::uint32_t texture : doomed_)
        textures_.delete_texture(texture);
    doomed_.clear();
    doomed_.swap(let_go_);

    // The newest wishes go first: after a quick run through the tabs, the
    // cover on screen loads before those passed on the way.
    icon_queue_.insert(icon_queue_.begin(), wishes.icons.begin(), wishes.icons.end());
    ask_icons();
    for (const int index : wishes.in_view)
    {
        if (index >= 0 && static_cast<std::size_t>(index) < library_.titles.size())
            library_.titles[static_cast<std::size_t>(index)].cover_seen = frame_;
    }
    ask_sharp(wishes.sharp);
    ask_wide(wishes.wide);
    ask_full(wishes.full);
    ask_disc(wishes.disc);
    upload(wishes);
    trim_covers();
}

void Pictures::ask_icons()
{
    if (icon_queue_.empty())
        return;
    std::vector<std::string> waiting;
    std::unordered_set<std::string_view> met; // an id queued twice is asked once
    for (const std::string &id : icon_queue_)
    {
        if (!met.insert(id).second)
            continue;
        const auto title = std::find_if(library_.titles.begin(), library_.titles.end(),
                                        [&](const Title &each) { return each.id == id; });
        if (title == library_.titles.end() || title->texture != 0 || title->icon.empty())
            continue;
        const std::string key = key_of('i', id);
        // One being decoded may be an older picture of it: asked again after.
        if (decoder_.busy(key))
            waiting.push_back(id);
        else
            decoder_.ask(key, title->icon, kIconSize, true); // it leaves the queue: asked once
    }
    icon_queue_ = std::move(waiting);
}

void Pictures::ask_sharp(std::span<const std::string> ids)
{
    for (Title &title : library_.titles)
    {
        if (!wanted(ids, title.id))
        {
            release(&title.sharp_texture);
            title.sharp_width = title.sharp_height = 0;
        }
        else if (title.sharp_texture == 0 && title.sharp_width >= 0 && !title.icon.empty())
        {
            decoder_.ask(key_of('s', title.id), title.icon, kSharpSize);
        }
    }
}

void Pictures::ask_wide(std::span<const std::string> ids)
{
    for (Title &title : library_.titles)
    {
        if (!wanted(ids, title.id))
        {
            release(&title.wide_texture);
            if (title.wide_width > 0)
                title.wide_width = title.wide_height = 0;
        }
        else if (title.wide_texture == 0 && title.wide_width >= 0)
        {
            // A copy not made yet is no picture: asked again on the next frame.
            decoder_.ask(key_of('w', title.id), wide_file(title.id), kWideSize);
        }
    }
}

void Pictures::ask_full(std::span<const std::string> ids)
{
    for (Title &title : library_.titles)
    {
        if (!wanted(ids, title.id))
        {
            release(&title.full_texture);
            if (title.full_width > 0)
                title.full_width = title.full_height = 0;
        }
        else if (title.full_texture == 0 && title.full_width >= 0 && !title.full_cover.empty())
        {
            decoder_.ask(key_of('f', title.id), title.full_cover, kFullSize);
        }
    }
}

void Pictures::ask_disc(std::string_view file)
{
    if (file == library_.disc_file)
        return;
    release(&library_.disc_texture);
    library_.disc_file = std::string(file);
    // By its file: one still being decoded for the disc before does not
    // stand in this one's way. Kept: it is asked for this once.
    if (!library_.disc_file.empty())
        decoder_.ask(key_of('d', library_.disc_file), library_.disc_file, kDiscSize, true);
}

void Pictures::upload(const Wishes &wishes)
{
    // What could not be read, or is wanted no longer, makes no texture and
    // does not count as one.
    const long long most = options_.uploads * kTakenPerUpload;
    long long taken = 0;
    int made = 0;
    for (;;)
    {
        const long long room = std::min<long long>(options_.uploads - made, most - taken);
        if (room <= 0)
            break;
        const std::vector<PictureDecoder::Picture> ready = decoder_.take(static_cast<int>(room));
        if (ready.empty())
            break;
        taken += static_cast<long long>(ready.size());
        for (const PictureDecoder::Picture &picture : ready)
            made += take(picture, wishes);
    }
}

int Pictures::take(const PictureDecoder::Picture &picture, const Wishes &wishes)
{
    if (picture.key.size() < 3)
        return 0;
    const char kind = picture.key[0];
    const std::string id = picture.key.substr(2);
    const Image &image = picture.image;
    if (kind == 'd')
    {
        if (!picture.ok || library_.disc_texture != 0 || picture.path != library_.disc_file)
            return 0;
        library_.disc_texture = make(image);
        return 1;
    }
    // A wide copy that is not made yet comes back every frame while its
    // title is in view: no title to look for.
    if (kind == 'w' && !picture.ok)
        return 0;
    int made = 0;
    for (Title &title : library_.titles)
    {
        if (title.id != id)
            continue;
        // A picture of a file the title no longer shows is dropped; what
        // it shows now is asked for on the next frame.
        switch (kind)
        {
        case 'i':
            if (title.texture != 0 || title.icon != picture.path || !picture.ok)
                break;
            title.texture = make(image);
            title.icon_width = image.width;
            title.icon_height = image.height;
            title.edge_colour = edge_colour(image);
            title.edge_known = true;
            title.cover_seen = frame_;
            cover_made_ = cover_made_ || title.is_rom();
            ++made;
            break;
        case 's':
            if (title.sharp_texture != 0 || title.sharp_width < 0 || title.icon != picture.path ||
                !wanted(wishes.sharp, id))
                break;
            if (picture.ok)
                title.sharp_texture = make(image);
            title.sharp_width = title.sharp_texture != 0 ? image.width : -1;
            title.sharp_height = image.height;
            made += picture.ok ? 1 : 0;
            break;
        case 'w':
            if (title.wide_texture != 0 || title.wide_width < 0 || !wanted(wishes.wide, id))
                break;
            title.wide_texture = make(image);
            title.wide_width = title.wide_texture != 0 ? image.width : -1;
            title.wide_height = image.height;
            ++made;
            break;
        case 'f':
            if (title.full_texture != 0 || title.full_width < 0 ||
                title.full_cover != picture.path || !wanted(wishes.full, id))
                break;
            if (picture.ok)
                title.full_texture = make(image);
            title.full_width = title.full_texture != 0 ? image.width : -1;
            title.full_height = image.height;
            made += picture.ok ? 1 : 0;
            break;
        default:
            break;
        }
    }
    return made;
}

void Pictures::trim_covers()
{
    // Only a new cover makes them more.
    if (!std::exchange(cover_made_, false))
        return;
    std::size_t held = 0;
    std::vector<Title *> out_of_view;
    for (Title &title : library_.titles)
    {
        if (!title.is_rom() || title.texture == 0)
            continue;
        ++held;
        if (title.cover_seen != frame_) // in view, or made just now
            out_of_view.push_back(&title);
    }
    if (held <= options_.max_covers)
        return;
    // Down to an eighth under the limit, so that this is done once in many
    // covers and not for each one.
    const std::size_t keep = options_.max_covers - options_.max_covers / 8;
    const std::size_t go = std::min(out_of_view.size(), held - keep);
    if (go == 0)
        return;
    const auto longer_unseen = [](const Title *a, const Title *b)
    {
        return a->cover_seen != b->cover_seen ? a->cover_seen < b->cover_seen
                                              : std::less<const Title *>()(a, b);
    };
    std::partial_sort(out_of_view.begin(), out_of_view.begin() + static_cast<std::ptrdiff_t>(go),
                      out_of_view.end(), longer_unseen);
    // Their sizes and edge colours stay: the shelf keeps its shape.
    for (std::size_t i = 0; i < go; ++i)
        release(&out_of_view[i]->texture);
    ++library_.covers_let_go;
}

} // namespace hui::library
