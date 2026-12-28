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

// Bytes of decoded pictures waiting to go up, from which on the decoder makes
// no more covers: the app's heap is a fixed 128 MiB (src/runtime/app_heap.c),
// and a full cover takes up to 10 MB of it.
constexpr std::size_t kMostWaiting = 16u << 20;

bool wanted(std::span<const std::string> ids, const std::string &id)
{
    return std::find(ids.begin(), ids.end(), id) != ids.end();
}

// A decoder's keys: the kind of picture ('i' icon, 's' sharp copy, 'w' wide
// copy, 'f' full cover) and the title's id, or 'd' and the disc's file, or
// 'm' (the machine) or 'l' (its lid) and the machine's name.
std::string key_of(char kind, const std::string &name)
{
    std::string key;
    key.reserve(name.size() + 2);
    key += kind;
    key += ':';
    key += name;
    return key;
}

int turn_of(std::span<const std::string> ids, const std::string &id)
{
    return static_cast<int>(std::find(ids.begin(), ids.end(), id) - ids.begin());
}

// Which of the large pictures goes up first, the lowest: what a start shows,
// the disc, the machine and then its lid; then the titles' in the order they
// are wished for, the sharp copy before the full cover, which takes longer.
int rank_of(const std::string &key, const Pictures::Wishes &wishes)
{
    const std::string id = key.substr(2);
    switch (key[0])
    {
    case 'd':
        return 0;
    case 'm':
        return 1;
    case 'l':
        return 2;
    case 's':
        return 3 + 3 * turn_of(wishes.sharp, id);
    case 'w':
        return 4 + 3 * turn_of(wishes.wide, id);
    default:
        return 5 + 3 * turn_of(wishes.full, id);
    }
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

template <class Gone> void Pictures::drop_rising(const Gone &gone)
{
    for (auto one = rising_.begin(); one != rising_.end();)
    {
        if (!gone(one->picture))
        {
            ++one;
            continue;
        }
        std::uint32_t texture = one->texture.take();
        release(&texture);
        one = rising_.erase(one);
    }
}

// Its file is another one now, or the same with something else in it.
void Pictures::forget(const std::string &key)
{
    drop_rising([&](const PictureDecoder::Picture &picture) { return picture.key == key; });
}

std::size_t Pictures::waiting() const
{
    std::size_t bytes = 0;
    for (const Rising &one : rising_)
        bytes += one.picture.image.rgba.size();
    return bytes;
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
        forget(key_of('s', id));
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

void Pictures::icons_downloaded(const std::vector<NewIcon> &icons)
{
    for (const NewIcon &icon : icons)
    {
        for (Title &title : library_.titles)
        {
            if (title.id != icon.id)
                continue;
            if (!icon.worn && !title.own_icon.empty())
            {
                title.own_icon = icon.path;
                continue;
            }
            // A picture already shown is replaced (Download HD picture); a
            // game's first one waits until it is wanted on screen.
            const bool shown = title.texture != 0;
            forget(key_of('s', title.id));
            release(&title.texture);
            release(&title.sharp_texture);
            title.sharp_width = title.sharp_height = 0;
            title.icon = icon.path;
            if (shown || !title.is_rom())
                icon_queue_.insert(icon_queue_.begin(), title.id);
        }
    }
}

void Pictures::drop_full(Title &title)
{
    forget(key_of('f', title.id));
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
            // The one it has stays (the player's own), unless this is the
            // same file, fetched anew.
            if (title.id != id || (!title.full_cover.empty() && title.full_cover != path))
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
    ask_large(wishes);
    // The disc's picture is asked for after the machine's and so decoded
    // before it: its case opens first, and it is the quicker one.
    ask_machine(wishes.machine);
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
            decoder_.ask(key, title->icon, kIconSize); // it leaves the queue: asked once
    }
    icon_queue_ = std::move(waiting);
}

// The large pictures of titles: those nobody shows large any more go, and
// those that are not there yet are wished for, what matters most first.
void Pictures::ask_large(const Wishes &wishes)
{
    std::vector<std::pair<int, PictureDecoder::Wish>> asks; // each with its rank
    const auto ask = [&](char kind, const std::string &id, const std::string &file, int size)
    {
        std::string key = key_of(kind, id);
        const auto read = [&](const Rising &one) { return one.picture.key == key; };
        if (std::any_of(rising_.begin(), rising_.end(), read))
            return; // on its way up
        const int rank = rank_of(key, wishes);
        asks.push_back({rank, {std::move(key), file, size}});
    };
    for (Title &title : library_.titles)
    {
        if (!wanted(wishes.sharp, title.id))
        {
            release(&title.sharp_texture);
            title.sharp_width = title.sharp_height = 0;
        }
        else if (title.sharp_texture == 0 && title.sharp_width >= 0 && !title.icon.empty())
        {
            ask('s', title.id, title.icon, kSharpSize);
        }
        if (!wanted(wishes.wide, title.id))
        {
            release(&title.wide_texture);
            if (title.wide_width > 0)
                title.wide_width = title.wide_height = 0;
        }
        else if (title.wide_texture == 0 && title.wide_width >= 0)
        {
            // A copy not made yet is no picture: asked again on the next frame.
            ask('w', title.id, wide_file(title.id), kWideSize);
        }
        if (!wanted(wishes.full, title.id))
        {
            release(&title.full_texture);
            if (title.full_width > 0)
                title.full_width = title.full_height = 0;
        }
        else if (title.full_texture == 0 && title.full_width >= 0 && !title.full_cover.empty())
        {
            ask('f', title.id, title.full_cover, kFullSize);
        }
    }
    std::stable_sort(asks.begin(), asks.end(),
                     [](const auto &a, const auto &b) { return a.first < b.first; });
    std::vector<PictureDecoder::Wish> in_order;
    in_order.reserve(asks.size());
    for (auto &one : asks)
        in_order.push_back(std::move(one.second));
    decoder_.wish(in_order);
}

void Pictures::ask_disc(std::string_view file)
{
    if (file == library_.disc_file)
        return;
    release(&library_.disc_texture);
    library_.disc_file = std::string(file);
    // By its file: one still being decoded for the disc before does not
    // stand in this one's way. Without its margin: a cartridge cut out in the
    // middle of a square would be drawn that much too small.
    if (!library_.disc_file.empty())
        decoder_.ask(key_of('d', library_.disc_file), library_.disc_file, kDiscSize,
                     PictureDecoder::Finish::trim);
}

void Pictures::ask_machine(std::string_view name)
{
    if (name == library_.machine)
        return;
    release(&library_.machine_texture);
    release(&library_.machine_lid_texture);
    library_.machine = std::string(name);
    if (library_.machine.empty() || options_.machines.empty())
        return;
    // The machine first: it stands there before its lid moves. Most have no
    // lid's picture, and are not looked for again. (The one asked last is
    // decoded first.)
    const std::string file = options_.machines + "/" + library_.machine;
    decoder_.ask(key_of('l', library_.machine), file + "-lid.jpg", kMachineSize,
                 PictureDecoder::Finish::join);
    decoder_.ask(key_of('m', library_.machine), file + ".jpg", kMachineSize,
                 PictureDecoder::Finish::join);
}

void Pictures::upload(const Wishes &wishes)
{
    // Nobody shows it any more: it goes, however far up it is.
    drop_rising([&](const PictureDecoder::Picture &picture)
                { return place_of(picture, wishes).texture == nullptr; });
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
        std::vector<PictureDecoder::Picture> ready = decoder_.take(static_cast<int>(room));
        if (ready.empty())
            break;
        taken += static_cast<long long>(ready.size());
        for (PictureDecoder::Picture &picture : ready)
            made += take(picture, wishes);
    }
    send_rising(wishes);
    decoder_.hold_wishes(waiting() >= kMostWaiting);
}

void Pictures::send_rising(const Wishes &wishes)
{
    if (rising_.empty())
        return;
    // One that has begun goes on: its rows are for nothing until the last.
    const auto next = rising_.begin() + (rising_.front().texture.begun() ? 1 : 0);
    std::stable_sort(next, rising_.end(), [&](const Rising &a, const Rising &b)
                     { return rank_of(a.picture.key, wishes) < rank_of(b.picture.key, wishes); });
    while (!rising_.empty())
    {
        Rising &one = rising_.front();
        const Image &image = one.picture.image;
        if (!one.texture.send(textures_, image.width, image.height, image.rgba.data()))
            return; // the next frame goes on with it
        show(one, wishes);
        rising_.pop_front();
    }
}

// All of it is there, or there was no memory for it.
void Pictures::show(Rising &one, const Wishes &wishes)
{
    const Image &image = one.picture.image;
    std::uint32_t texture = one.texture.take();
    const Place place = place_of(one.picture, wishes);
    if (place.texture == nullptr)
    {
        release(&texture);
        return;
    }
    *place.texture = texture;
    if (place.width != nullptr)
    {
        *place.width = texture != 0 ? image.width : -1; // not asked for again
        *place.height = image.height;
    }
    if (one.picture.key[0] == 'd')
    {
        library_.disc_width = image.width;
        library_.disc_height = image.height;
        library_.disc_edge = edge_colour(image);
        library_.disc_round = round_cut(image);
    }
}

// Nowhere for a picture nobody shows any more, and for one of a file that its
// title shows no longer: what it shows now is asked for on the next frame.
Pictures::Place Pictures::place_of(const PictureDecoder::Picture &picture, const Wishes &wishes)
{
    Place place;
    const char kind = picture.key[0];
    const std::string id = picture.key.substr(2);
    if (kind == 'd')
    {
        if (library_.disc_texture == 0 && picture.path == library_.disc_file)
            place.texture = &library_.disc_texture;
        return place;
    }
    if (kind == 'm' || kind == 'l')
    {
        std::uint32_t &texture =
            kind == 'm' ? library_.machine_texture : library_.machine_lid_texture;
        if (texture == 0 && id == library_.machine)
            place.texture = &texture;
        return place;
    }
    if (!wanted(kind == 's' ? wishes.sharp : kind == 'w' ? wishes.wide : wishes.full, id))
        return place;
    for (Title &title : library_.titles)
    {
        if (title.id != id)
            continue;
        if (kind == 's' && title.sharp_texture == 0 && title.sharp_width >= 0 &&
            title.icon == picture.path)
            return {&title.sharp_texture, &title.sharp_width, &title.sharp_height};
        if (kind == 'w' && title.wide_texture == 0 && title.wide_width >= 0)
            return {&title.wide_texture, &title.wide_width, &title.wide_height};
        if (kind == 'f' && title.full_texture == 0 && title.full_width >= 0 &&
            title.full_cover == picture.path)
            return {&title.full_texture, &title.full_width, &title.full_height};
    }
    return place;
}

// A decoded picture: an icon or a cover becomes a texture at once, being
// small; the others go up in parts. How many textures it made.
int Pictures::take(PictureDecoder::Picture &picture, const Wishes &wishes)
{
    if (picture.key.size() < 3)
        return 0;
    if (picture.key[0] == 'i')
        return show_icon(picture);
    // A wide copy that is not made yet comes back every frame while its
    // title is in view: no title to look for.
    if (picture.key[0] == 'w' && !picture.ok)
        return 0;
    const Place place = place_of(picture, wishes);
    if (place.texture == nullptr)
        return 0;
    if (picture.ok)
    {
        rising_.push_back({std::move(picture), {}});
    }
    else if (place.width != nullptr)
    {
        *place.width = -1; // not asked for again
        *place.height = 0;
    }
    return 0;
}

int Pictures::show_icon(const PictureDecoder::Picture &picture)
{
    if (!picture.ok)
        return 0;
    const std::string id = picture.key.substr(2);
    const Image &image = picture.image;
    int made = 0;
    for (Title &title : library_.titles)
    {
        if (title.id != id || title.texture != 0 || title.icon != picture.path)
            continue;
        title.texture = textures_.create_texture(image.width, image.height, image.rgba.data());
        describe_icon(image, &title);
        title.cover_seen = frame_;
        cover_made_ = cover_made_ || title.is_rom();
        ++made;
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
