// ORION Media Center - Pictures: which of the titles' pictures are textures now, and when they go.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "gfx/textures.hpp"
#include "gfx/uploads.hpp"
#include "library/icon.hpp"
#include "library/library.hpp"
#include "library/picture_decoder.hpp"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace hui::library
{

// Games' covers kept as textures at the most. One is 256 x 256 at the most,
// a quarter of a megabyte: every cover of four thousand games, which is what
// looking through them all once used to leave behind, came to a gigabyte.
// This many is 130 MB at the worst, and some twenty screens of covers.
constexpr std::size_t kMaxCovers = 512;

// The textures of the titles' pictures while the app runs, for the console
// and the PC preview alike: icons and covers, the sharp copies of the ones
// shown large, wide copies, the full covers of 3D cases, and the disc of the
// game being started. The designs say what they show (app::Context); this
// reads, decodes and uploads it, and lets go what nobody shows any more.
//
//   library::Pictures pictures(titles, renderer.batch(), {.threaded = true});
//   for (;;) // each frame
//   {
//       if (new_titles)
//           pictures.titles_joined();
//       shell.update(input, dt);
//       pictures.update(shell.take_picture_wishes()); // after the designs' update
//       ...
//   }
//
// What holds, whatever the order of the calls:
//  - Nothing is read or decoded on the thread that draws when threaded: a
//    frame only makes textures of what is ready, at most Options::uploads
//    icons and covers.
//  - Everything larger goes up in as many frames as it takes, each with no
//    more than it has room for (gfx::Textures::room), and is shown once it
//    is whole: what a start shows first, then the titles in the order they
//    are wished for. One nobody shows any more is let go half way up.
//  - A texture let go leaves its title at once and is freed two updates
//    later. A design copies a texture's name into the card it draws and drops
//    it on its next update; freed at once, the frame in between drew a
//    texture that was gone, or the next picture to take its name.
//  - A picture decoded for a file its title shows no longer, or for a title
//    nobody shows any more, is dropped; what the title shows now is asked for.
//  - Of games' covers at most Options::max_covers stay: the ones longest out
//    of view go first, never one in view (Wishes::in_view), and
//    Library::covers_let_go grows so that a design asks for them again.
class Pictures
{
  public:
    struct Options
    {
        // Read and decode on a thread of the decoder's own (the console).
        // Off, a picture is decoded as it is asked for, inside the call: the
        // PC preview and the tests, whose results must not depend on timing.
        bool threaded = false;
        // Icons and covers made textures in one update at the most: each is
        // an upload the frame waits for.
        int uploads = 3;
        // Games' covers kept at the most.
        std::size_t max_covers = kMaxCovers;
        // The folder of the machines' pictures: <name>.jpg, and <name>-lid.jpg
        // for one with a lid (orion/machine_pictures.hpp).
        std::string machines = {};
    };

    // What the designs want this frame (app::Shell::take_picture_wishes).
    // The lists are looked at during update() only.
    struct Wishes
    {
        // Games whose covers came into view since the last frame (ids).
        std::vector<std::string> icons;
        // The games whose covers are in view or near it now, by their place
        // in Library::titles: their covers stay whatever else goes.
        std::span<const int> in_view;
        // Titles shown large, in a tab of wide covers, and as 3D cases
        // (ids): their sharp copies, wide copies (<state_dir>/wide/<id>.tga,
        // orion/wide_copies.hpp) and full covers are kept, and only theirs.
        // The first of each list come first: what the player looks at.
        std::span<const std::string> sharp;
        std::span<const std::string> wide;
        std::span<const std::string> full;
        // The picture of the disc or cartridge shown now, or of what is
        // printed on it (a file; empty for none), kept as
        // Library::disc_texture.
        std::string_view disc;
        // The machine a game goes into now (its name; empty for none), kept
        // as Library::machine_texture, and its lid with it.
        std::string_view machine;
    };

    Pictures(Library &library, gfx::Textures &textures, const Options &options);
    Pictures(const Pictures &) = delete;
    Pictures &operator=(const Pictures &) = delete;

    // Titles joined the library (a scan, the system's list, a download):
    // those that are not games for an emulator get their icons, behind what
    // is wanted on screen now. A game's cover waits until it is in view.
    void titles_joined();
    // These titles show another picture now (library::apply_custom_art's
    // answer): the old one goes, the new one comes first.
    void icons_changed(const std::vector<std::string> &ids);
    // Pictures a design downloaded, or tries on. One already shown is
    // replaced; a game's first waits until it is in view.
    void icons_downloaded(const std::vector<NewIcon> &icons);
    // These titles' full covers changed (library::attach_full_covers' answer).
    void full_covers_changed(const std::vector<std::string> &ids);
    // Full covers a design downloaded (title id, file), for titles with none.
    void full_covers_downloaded(const std::vector<std::pair<std::string, std::string>> &covers);
    // Textures no title has any more (library::return_rom_pictures' answer).
    void let_go(const std::vector<std::uint32_t> &textures);
    // Once a frame, after the designs' update.
    void update(const Wishes &wishes);

    // Nothing asked for is still on its way: every icon wanted has been asked
    // of the decoder, it has decoded and handed over all it was asked, and
    // no picture is half way up.
    bool idle() const
    {
        return icon_queue_.empty() && decoder_.idle() && rising_.empty();
    }
    // Textures let go and not freed yet.
    std::size_t leaving() const
    {
        return let_go_.size() + doomed_.size();
    }

  private:
    // A picture on its way up: shown once it is whole.
    struct Rising
    {
        PictureDecoder::Picture picture;
        gfx::RisingTexture texture;
    };
    // Where the texture of a picture goes, and its size with it (null where
    // nobody asks for that).
    struct Place
    {
        std::uint32_t *texture = nullptr;
        int *width = nullptr;
        int *height = nullptr;
    };

    void release(std::uint32_t *texture);
    void drop_full(Title &title);
    void ask_icons();
    void ask_large(const Wishes &wishes);
    void ask_disc(std::string_view file);
    void ask_machine(std::string_view name);
    void upload(const Wishes &wishes);
    int take(PictureDecoder::Picture &picture, const Wishes &wishes);
    int show_icon(const PictureDecoder::Picture &picture);
    Place place_of(const PictureDecoder::Picture &picture, const Wishes &wishes);
    void send_rising(const Wishes &wishes);
    void show(Rising &one, const Wishes &wishes);
    // Lets go of those on their way up that `gone` says so of.
    template <class Gone> void drop_rising(const Gone &gone);
    void forget(const std::string &key);
    std::size_t waiting() const;
    std::string wide_file(const std::string &id) const;
    void trim_covers();

    Library &library_;
    gfx::Textures &textures_;
    Options options_;
    PictureDecoder decoder_;
    // Icons wanted and not asked of the decoder yet, the newest one first.
    std::vector<std::string> icon_queue_;
    std::deque<Rising> rising_;
    // Textures let go since the last update, and before it: the second are
    // freed by the next.
    std::vector<std::uint32_t> let_go_;
    std::vector<std::uint32_t> doomed_;
    std::uint64_t frame_ = 0; // updates so far: Title::cover_seen counts in them
    bool cover_made_ = false; // a game's cover was made in this update
};

} // namespace hui::library
