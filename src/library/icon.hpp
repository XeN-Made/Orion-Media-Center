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
class Textures;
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

// The pictures below are kept while the app runs by library::Pictures
// (library/pictures.hpp), each at most this many pixels on a side. A big
// cover (Cases view) is drawn from a sharp copy of the picture, kept only for
// the few titles on screen; a tab of wide covers from the wide copy made for
// it (orion/wide_copies.hpp); a 3D case from its whole sleeve
// (Title::full_cover), whose front is under half of it; and the launch scene
// shows the game's disc.
constexpr int kSharpSize = 1024;
constexpr int kWideSize = 1024;
constexpr int kFullSize = 1600;
constexpr int kDiscSize = 512;

// What a start loads, before anything moves. Reads, decodes and uploads
// every title's icon, each inside the call; titles whose icon is missing or
// broken keep texture 0. Returns the count uploaded. Games for an emulator
// are left out: there can be thousands, so their box art is uploaded only
// once a design wants it on screen (library::Pictures).
int load_icons(Library &library, gfx::Textures &textures);
// The case pictures in each folder, in order (<key>.png, .jpg, .jpeg or
// .webp, a clear or flat window where the cover goes;
// library/case_templates.hpp), uploaded into library.cases; a later folder's
// picture replaces an earlier one of the same name (the player's, ORION's own). The
// ones there before are released. Returns how many were taken.
int load_case_templates(Library &library, const std::vector<std::string> &folders,
                        gfx::Textures &textures);
// The start-up pictures read and decoded, with no texture made: what a worker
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
std::size_t upload_decoded(Library &library, DecodedPictures *decoded, gfx::Textures &textures,
                           int budget);

} // namespace hui::library
