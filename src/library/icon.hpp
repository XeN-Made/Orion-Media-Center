// ORION Media Center - Title icons: PNG files turned into textures for the covers.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "library/library.hpp"

#include <cstdint>
#include <string_view>
#include <vector>

namespace hui::gfx
{
class GlBatch;
}

namespace hui::library
{

// Icons are kept at most this many pixels on a side: a cover is about 220
// virtual pixels wide, and a library of a hundred 512 x 512 icons would hold
// a hundred megabytes of textures.
constexpr int kIconSize = 256;

struct Image
{
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> rgba; // width * height * 4, top row first
};

// A picture's header may claim any size, and the decoders allocate for the
// claim before they read a pixel: a 29-byte GIF "of" 12000 x 12000 took
// 1.2 GB, a 37-byte JPEG 0.76 GB. A picture that claims more than this is
// refused unread. 8K is 33 million pixels and a 50-megapixel photograph
// fits; a GIF costs about twice a JPEG per pixel, and none is past 4K.
constexpr long long kMaxPixels = 64'000'000;
constexpr long long kMaxGifPixels = 16'000'000;

// Decodes a PNG (any bit depth or colour type) to RGBA8 and box-filters it
// down by a whole factor until neither side exceeds max_size. False, with
// *out emptied, for anything that is not a readable PNG, and for a picture
// that claims more than kMaxPixels.
bool decode_png(std::string_view bytes, int max_size, Image *out);
// The colour a picture has along its left edge, 0xRRGGBB: the mean of its
// leftmost twelfth, transparent pixels left out. 0 for an empty picture.
// A sleeve nobody scanned prints its spine in it, so the spine belongs to
// the cover without a slice of the picture pulled across it.
std::uint32_t edge_colour(const Image &image);
// Box-filters RGBA8 pixels down by a whole factor (1: a plain copy) into *out.
void shrink_rgba(const std::uint8_t *pixels, int width, int height, int factor, Image *out);
// Why the last decode_png failed, as stb_image says it ("outofmem", ...), or
// "claims too many pixels".
const char *png_failure();

// Reads, decodes and uploads every title's icon (needs a GL context); titles
// whose icon is missing or broken keep texture 0. Returns the count uploaded.
// Games for an emulator are left out: there can be thousands, so their box
// art is uploaded only once a design wants it on screen (load_wanted_icons).
int load_icons(Library &library, gfx::GlBatch &batch);
// The icons of these titles (by id), when they have none uploaded yet, at
// most budget of them: each is read and decoded on the frame that draws, so
// a tab full of box art loads over a few frames instead of stalling one.
// What was loaded (or turned out to need nothing) leaves *ids; the rest wait
// for the next call.
int load_wanted_icons(Library &library, std::vector<std::string> *ids, gfx::GlBatch &batch,
                      int budget);

// Big covers (Cases view) are drawn from a sharp copy of the picture, up to
// this many pixels on a side, kept only for the few titles on screen.
constexpr int kSharpSize = 1024;
// Makes the sharp copies match `ids`: releases those of titles not in it and
// uploads at most `budget` new ones (a decode is a few milliseconds; spread
// over frames, scrolling stays smooth). Returns how many it uploaded.
int load_sharp_icons(Library &library, const std::vector<std::string> &ids, gfx::GlBatch &batch,
                     int budget);
// The case pictures in each folder, in order (<key>.png, .jpg, .jpeg or
// .webp, a clear or flat window where the cover goes;
// library/case_templates.hpp), uploaded into library.cases; a later folder's
// picture replaces an earlier one of the same name (the player's ORION's own).
// The ones
// there before are released. Returns how many were taken.
int load_case_templates(Library &library, const std::vector<std::string> &folders,
                        gfx::GlBatch &batch);
// The start-up pictures read and decoded, with no OpenGL: what a worker
// thread can do of load_icons and load_case_templates while the start screen
// moves. upload_decoded then makes the textures, a few per frame.
struct DecodedPictures
{
    struct Icon
    {
        std::size_t title = 0; // its place in library.titles
        Image picture;
    };
    struct Case
    {
        CaseTemplate shell; // all but its texture
        Image picture;
    };
    std::vector<Icon> icons;
    std::vector<Case> cases;
};
// What load_icons would load, and load_case_templates from these folders.
void decode_pictures(const Library &library, const std::vector<std::string> &case_folders,
                     DecodedPictures *out);
// Uploads at most budget of them and lets them go; returns how many are
// left. library.titles must be as it was for decode_pictures.
std::size_t upload_decoded(Library &library, DecodedPictures *decoded, gfx::GlBatch &batch,
                           int budget);
// The same for the wide copies in <folder>/<ID>.tga, for wide covers.
int load_wide_icons(Library &library, const std::vector<std::string> &ids,
                    const std::string &folder, gfx::GlBatch &batch, int budget);
// The same for full covers (Title::full_cover), up to kFullSize pixels wide:
// a case's front is under half of one.
constexpr int kFullSize = 1600;
int load_full_covers(Library &library, const std::vector<std::string> &ids, gfx::GlBatch &batch,
                     int budget);
// The one disc picture a design wants now (a file; empty for none) as
// Library::disc_texture: read once per file, and let go when another or
// none is wanted. A file that is not there or not a picture leaves it 0.
constexpr int kDiscSize = 512;
void load_disc(Library &library, const std::string &file, gfx::GlBatch &batch);

// The same three with the reading and decoding on a PictureDecoder's thread
// (library/picture_decoder.hpp), so that no frame waits for a drive or a
// decode: these ask for what is missing (and release what is no longer
// wanted), upload_pictures makes textures of what has been decoded since,
// at most budget a frame. An icon still being decoded stays in *ids.
class PictureDecoder;
void ask_wanted_icons(Library &library, std::vector<std::string> *ids, PictureDecoder &decoder);
void ask_sharp_icons(Library &library, const std::vector<std::string> &ids, gfx::GlBatch &batch,
                     PictureDecoder &decoder);
void ask_full_covers(Library &library, const std::vector<std::string> &ids, gfx::GlBatch &batch,
                     PictureDecoder &decoder);
int upload_pictures(Library &library, PictureDecoder &decoder, gfx::GlBatch &batch, int budget);

} // namespace hui::library
