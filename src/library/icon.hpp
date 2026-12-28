// ORION Media Center - Title icons: PNG files turned into textures for the covers.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "library/library.hpp"

#include <cstddef>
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

// The largest picture file that is read: a photograph, a 4K PNG. What the
// player may choose is what the covers' readers take, or a choice would be
// kept and never shown.
constexpr std::size_t kPictureFile = 32u << 20;

// What decoding a picture holds at its peak, in bytes, by its header: 5.5 to
// 13 for each pixel of a JPEG, up to 16 for a PNG's (hui_image_cost). 0 for
// a file whose header cannot be read.
long long decode_cost(std::string_view bytes);
// A header may claim any size, and the decoders allocate for the claim
// before they read a pixel: a 29-byte GIF "of" 12000 x 12000 took 1.2 GB, a
// 37-byte JPEG 0.76 GB. A picture that would cost more than this is refused
// unread. 7680 x 4320 fits in the formats people have it in (265 MB for a
// PNG with alpha), and so does a photograph of 50 megapixels (275 MB).
constexpr long long kDecodeBytes = 288'000'000;
// Pictures that cost more than this are decoded one at a time, whichever
// threads ask: a wallpaper, a home-screen picture and a scanned cover at
// once would take the memory of all three.
constexpr long long kLargePicture = 32'000'000;

// Decodes a PNG (any bit depth or colour type), a JPEG, a TGA or a GIF's
// first frame to RGBA8 and box-filters it down by a whole factor until
// neither side exceeds max_size. False, with *out emptied, for anything that
// is not a readable picture, and for one that costs more than kDecodeBytes.
bool decode_png(std::string_view bytes, int max_size, Image *out);
// The colour a picture has along its left edge, 0xRRGGBB: the mean of its
// leftmost twelfth, transparent pixels left out. 0 for an empty picture.
// A sleeve nobody scanned prints its spine in it, so the spine belongs to
// the cover without a slice of the picture pulled across it.
std::uint32_t edge_colour(const Image &image);
// Whether a cover has a strip of one colour down its left, a seventh of its
// width: the booklets of America's PS1 games do (black, the machine's name on
// it; a cheap reissue's is green). Where the art beside it is as dark as the
// strip nothing says where that ends, so a cover that is black all down its
// left counts as one with a strip too.
bool side_strip(const Image &image);
// Whether a picture was cut out round, as one of a disc is: clear in all four
// corners, further in than the round shoulders of any cartridge.
bool round_cut(const Image &image);
// The shape of the screen, its width over its height.
constexpr float kScreenShape = 16.0f / 9.0f;
// The tones of a picture that fills a place of this shape, cropped in the
// middle: the mean colours of its darkest sixteenth and of its lightest, by
// patches about as large as a word on it. A star or a lamp hides none.
PictureTones picture_tones(const Image &image, float shape);
// Of two pictures that are seen by turns: the darker one's dark, the lighter
// one's light.
PictureTones widest(PictureTones a, PictureTones b);
// What a title keeps of its icon once that is decoded: its size, its tones, and
// what a case takes from its left edge.
void describe_icon(const Image &image, Title *title);
// Cuts off the rows and columns at a picture's edges with nothing in them:
// the clear margin a disc or a cartridge was cut out with. A picture that is
// clear all over stays as it is.
void trim_clear(Image *image);
// Takes a picture whose lower half says how solid its upper half is, light
// for solid, and leaves the upper half with that as its alpha: a photograph
// with soft edges in a JPEG, a sixth of what a PNG of it takes. One of an odd
// height is no such picture and is emptied.
void join_cover(Image *image);
// Box-filters RGBA8 pixels down by a whole factor (1: a plain copy) into *out.
void shrink_rgba(const std::uint8_t *pixels, int width, int height, int factor, Image *out);
// The most memory the pictures being decoded have held at once, in bytes,
// since this was last asked.
std::size_t decode_peak();
// Why this thread's last decode_png failed, as stb_image says it ("outofmem",
// ...), or "needs too much memory".
const char *png_failure();

// The pictures below are kept while the app runs by library::Pictures
// (library/pictures.hpp), each at most this many pixels on a side. A big
// cover (Cases view) is drawn from a sharp copy of the picture, kept only for
// the few titles on screen; a tab of wide covers from the wide copy made for
// it (orion/wide_copies.hpp); a 3D case from its whole sleeve
// (Title::full_cover), whose front is under half of it; and the launch scene
// shows the game's disc or cartridge, or what is printed on its disc, up to
// 700 virtual pixels wide.
constexpr int kSharpSize = 1024;
constexpr int kWideSize = 1024;
constexpr int kFullSize = 1600;
constexpr int kDiscSize = 1024;
// A machine's picture (Pictures::Options::machines) is ORION's own and never
// made smaller: its parts are found by their pixels.
constexpr int kMachineSize = 8192;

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
// Uploads at most budget icons and lets them go, then cases' pictures, each
// for a dozen icons; returns how many are left. library.titles must be as it
// was for decode_pictures.
std::size_t upload_decoded(Library &library, DecodedPictures *decoded, gfx::Textures &textures,
                           int budget);

} // namespace hui::library
