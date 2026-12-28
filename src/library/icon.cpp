// ORION Media Center - Title icons: decoding (no OpenGL here; see icon_upload.cpp).
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/icon.hpp"

#include "third_party/stb/image.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <mutex>

// WebP is decoded by libwebp where the build has it (the PS5's, from
// PacBrew); elsewhere a WebP file is refused like any unreadable picture.
#if defined(__PROSPERO__)
#include <webp/decode.h>
#define HUI_WEBP 1
#endif

namespace hui::library
{

namespace
{

// The last decode's own refusal, which stb_image knows nothing of. Pictures
// are decoded on more than one thread: like stb_image's reason, each thread
// has its own.
thread_local const char *refusal = nullptr;

bool is_webp(std::string_view bytes)
{
    return bytes.size() > 12 && bytes.compare(0, 4, "RIFF") == 0 &&
           bytes.compare(8, 4, "WEBP") == 0;
}

// Held while a large picture is decoded (kLargePicture).
std::mutex large_one;

// The decoded pixels (RGBA8), freed the way their decoder wants.
struct Pixels
{
    std::uint8_t *data = nullptr;
    bool webp = false;
    Pixels() = default;
    Pixels(const Pixels &) = delete;
    Pixels &operator=(const Pixels &) = delete;
    ~Pixels()
    {
        if (data == nullptr)
            return;
#if defined(HUI_WEBP)
        if (webp)
        {
            WebPFree(data);
            return;
        }
#endif
        stbi_image_free(data);
    }
};

} // namespace

long long decode_cost(std::string_view bytes)
{
    if (bytes.empty() || bytes.size() > static_cast<std::size_t>(INT32_MAX))
        return 0;
    if (is_webp(bytes))
    {
#if defined(HUI_WEBP)
        // The picture, and for a lossless one as much again inside libwebp.
        int width = 0;
        int height = 0;
        if (WebPGetInfo(reinterpret_cast<const std::uint8_t *>(bytes.data()), bytes.size(), &width,
                        &height) != 0)
            return static_cast<long long>(width) * height * 8;
#endif
        return 0;
    }
    return hui_image_cost(reinterpret_cast<const stbi_uc *>(bytes.data()),
                          static_cast<int>(bytes.size()));
}

std::size_t decode_peak()
{
    return hui_image_peak();
}

const char *png_failure()
{
    if (refusal != nullptr)
        return refusal;
    const char *reason = stbi_failure_reason();
    return reason != nullptr ? reason : "unknown";
}

bool decode_png(std::string_view bytes, int max_size, Image *out)
{
    *out = Image();
    refusal = nullptr;
    if (bytes.empty() || bytes.size() > static_cast<std::size_t>(INT32_MAX) || max_size < 1)
        return false;
    const long long cost = decode_cost(bytes);
    if (cost > kDecodeBytes)
    {
        refusal = "needs too much memory";
        return false;
    }
    std::unique_lock<std::mutex> turn(large_one, std::defer_lock);
    if (cost > kLargePicture)
        turn.lock();
    int width = 0;
    int height = 0;
    int channels = 0;
    Pixels decoded;
    if (is_webp(bytes))
    {
#if defined(HUI_WEBP)
        decoded.webp = true;
        decoded.data = WebPDecodeRGBA(reinterpret_cast<const std::uint8_t *>(bytes.data()),
                                      bytes.size(), &width, &height);
#endif
    }
    else
        decoded.data =
            stbi_load_from_memory(reinterpret_cast<const stbi_uc *>(bytes.data()),
                                  static_cast<int>(bytes.size()), &width, &height, &channels, 4);
    const std::uint8_t *pixels = decoded.data;
    if (pixels == nullptr)
        return false;

    // The smallest whole factor that brings both sides within max_size.
    int factor = 1;
    while (width / factor > max_size || height / factor > max_size)
        ++factor;
    shrink_rgba(pixels, width, height, factor, out);
    return !out->rgba.empty();
}

std::uint32_t edge_colour(const Image &image)
{
    if (image.width <= 0 || image.height <= 0 ||
        image.rgba.size() < static_cast<std::size_t>(image.width) * image.height * 4)
        return 0;
    const int columns = std::max(image.width / 12, 1);
    std::uint64_t sum[3] = {0, 0, 0};
    std::uint64_t weight = 0;
    for (int y = 0; y < image.height; ++y)
    {
        const std::uint8_t *row = image.rgba.data() + static_cast<std::size_t>(y) * image.width * 4;
        for (int x = 0; x < columns; ++x)
        {
            const std::uint8_t *pixel = row + x * 4;
            for (int c = 0; c < 3; ++c)
                sum[c] += static_cast<std::uint64_t>(pixel[c]) * pixel[3];
            weight += pixel[3];
        }
    }
    if (weight == 0)
        return 0;
    return static_cast<std::uint32_t>(((sum[0] / weight) << 16) | ((sum[1] / weight) << 8) |
                                      (sum[2] / weight));
}

bool side_strip(const Image &image)
{
    // By shares of the width: America's strips end between 0.137 and 0.156 of
    // it. The first pixels are left out, a scan's edge often being pale; the
    // machine's name keeps to the strip's middle.
    struct Columns
    {
        float from;
        float to;
    };
    constexpr Columns kOuter{0.004f, 0.02f};
    constexpr Columns kInner{0.12f, 0.136f};
    constexpr Columns kBeside{0.156f, 0.172f};
    constexpr int kSmallest = 64;
    if (image.width < kSmallest || image.height < kSmallest ||
        image.rgba.size() < static_cast<std::size_t>(image.width) * image.height * 4)
        return false;
    // Calls look(pixel) for every pixel in those columns; returns how many.
    const auto each = [&image](const Columns &columns, const auto &look)
    {
        const auto wide = static_cast<float>(image.width);
        const int first = static_cast<int>(std::ceil(columns.from * wide));
        const int last = std::max(first, static_cast<int>(columns.to * wide));
        for (int y = 0; y < image.height; ++y)
        {
            const std::uint8_t *row =
                image.rgba.data() + static_cast<std::size_t>(y) * image.width * 4;
            for (int x = first; x <= last; ++x)
                look(row + x * 4);
        }
        return image.height * (last - first + 1);
    };
    // The strip's colour: the middle one of its outer columns.
    std::array<std::array<int, 256>, 3> seen{};
    const int outer = each(kOuter,
                           [&seen](const std::uint8_t *pixel)
                           {
                               for (std::size_t c = 0; c < 3; ++c)
                                   ++seen[c][pixel[c]];
                           });
    std::array<int, 3> colour{};
    for (std::size_t c = 0; c < 3; ++c)
    {
        for (int below = seen[c][0]; below * 2 < outer;)
            below += seen[c][static_cast<std::size_t>(++colour[c])];
    }
    const auto share = [&](const Columns &columns)
    {
        int like = 0;
        const int all = each(columns,
                             [&](const std::uint8_t *pixel)
                             {
                                 int off = 0;
                                 for (std::size_t c = 0; c < 3; ++c)
                                     off = std::max(off, std::abs(pixel[c] - colour[c]));
                                 like += off < 40 ? 1 : 0;
                             });
        return static_cast<float>(like) / static_cast<float>(all);
    };
    const float edge = share(kOuter);
    const float inner = share(kInner);
    if (edge > 0.75f && inner > 0.75f && share(kBeside) < 0.65f)
        return true;
    const bool black = colour[0] * 77 + colour[1] * 150 + colour[2] * 29 < 40 * 256;
    return black && edge > 0.88f && inner > 0.85f;
}

namespace
{

// How light a colour looks, 0 to 65280: green gives off the most of it.
int lightness(std::uint32_t colour)
{
    const auto part = [colour](int shift) { return static_cast<int>(colour >> shift & 0xffu); };
    return part(16) * 77 + part(8) * 150 + part(0) * 29;
}

} // namespace

PictureTones picture_tones(const Image &image, float shape)
{
    constexpr int kAcross = 16;
    constexpr int kDown = 9;
    constexpr int kPoints = 8; // looked at along each side of a patch
    constexpr std::size_t kPatches = static_cast<std::size_t>(kAcross) * kDown;
    if (image.width <= 0 || image.height <= 0 || shape <= 0.0f ||
        image.rgba.size() < static_cast<std::size_t>(image.width) * image.height * 4)
        return {};
    // The part of it that is seen.
    const auto wide = static_cast<float>(image.width);
    const auto tall = static_cast<float>(image.height);
    const float across = std::min(wide, tall * shape);
    const float down = std::min(tall, wide / shape);
    const auto place = [](int patch, int point, int patches, float from, float all, int last)
    {
        const float at = static_cast<float>(patch * kPoints + point) + 0.5f;
        const float in = at / static_cast<float>(patches * kPoints);
        return static_cast<std::size_t>(std::min(static_cast<int>(from + in * all), last));
    };
    std::array<std::uint32_t, kPatches> patches{};
    std::size_t count = 0;
    for (int patch = 0; patch < kAcross * kDown; ++patch)
    {
        std::uint32_t sum[3] = {0, 0, 0};
        std::uint32_t weight = 0;
        for (int point = 0; point < kPoints * kPoints; ++point)
        {
            const std::size_t x = place(patch % kAcross, point % kPoints, kAcross,
                                        (wide - across) * 0.5f, across, image.width - 1);
            const std::size_t y = place(patch / kAcross, point / kPoints, kDown,
                                        (tall - down) * 0.5f, down, image.height - 1);
            const std::uint8_t *pixel =
                image.rgba.data() + (y * static_cast<std::size_t>(image.width) + x) * 4;
            for (int c = 0; c < 3; ++c)
                sum[c] += static_cast<std::uint32_t>(pixel[c]) * pixel[3];
            weight += pixel[3];
        }
        if (weight != 0) // else it is clear, and what is behind it is seen
            patches[count++] = (sum[0] / weight) << 16 | (sum[1] / weight) << 8 | (sum[2] / weight);
    }
    if (count == 0)
        return {};
    std::sort(patches.begin(), patches.begin() + static_cast<std::ptrdiff_t>(count),
              [](std::uint32_t a, std::uint32_t b) { return lightness(a) < lightness(b); });
    const std::size_t some = std::min(count, kPatches / 16);
    const auto mean = [&](std::size_t from)
    {
        std::uint32_t colour = 0;
        for (const int shift : {16, 8, 0})
        {
            std::size_t sum = 0;
            for (std::size_t i = from; i < from + some; ++i)
                sum += patches[i] >> shift & 0xffu;
            colour |= static_cast<std::uint32_t>(sum / some) << shift;
        }
        return colour;
    };
    return {mean(0), mean(count - some)};
}

PictureTones widest(PictureTones a, PictureTones b)
{
    return {lightness(a.dark) <= lightness(b.dark) ? a.dark : b.dark,
            lightness(a.light) >= lightness(b.light) ? a.light : b.light};
}

void describe_icon(const Image &image, Title *title)
{
    title->tones = picture_tones(image, kScreenShape);
    title->icon_width = image.width;
    title->icon_height = image.height;
    title->edge_colour = edge_colour(image);
    title->edge_known = true;
    title->side_strip = side_strip(image);
}

bool round_cut(const Image &image)
{
    if (image.width <= 0 || image.height <= 0 ||
        image.rgba.size() < static_cast<std::size_t>(image.width) * image.height * 4)
        return false;
    // Along its square's diagonal a circle begins 0.146 of its width in from
    // each corner: this is half way there.
    constexpr float kIn = 0.07f;
    constexpr std::uint8_t kSolid = 64; // a soft shadow round a disc is fainter
    const auto clear = [&image](float across, float down)
    {
        const int x = static_cast<int>(across * static_cast<float>(image.width));
        const int y = static_cast<int>(down * static_cast<float>(image.height));
        return image.rgba[(static_cast<std::size_t>(y) * image.width + x) * 4 + 3] < kSolid;
    };
    return clear(kIn, kIn) && clear(1.0f - kIn, kIn) && clear(kIn, 1.0f - kIn) &&
           clear(1.0f - kIn, 1.0f - kIn);
}

void trim_clear(Image *image)
{
    const int w = image->width;
    const int h = image->height;
    if (w <= 0 || h <= 0 || image->rgba.size() < static_cast<std::size_t>(w) * h * 4)
        return;
    // Fainter than this is the soft edge of a cut, or dust beside it.
    constexpr std::uint8_t kSeen = 16;
    const auto seen = [image, w](int x, int y)
    { return image->rgba[(static_cast<std::size_t>(y) * w + x) * 4 + 3] >= kSeen; };
    const auto row = [&seen, w](int y)
    {
        for (int x = 0; x < w; ++x)
        {
            if (seen(x, y))
                return true;
        }
        return false;
    };
    const auto column = [&seen, h](int x)
    {
        for (int y = 0; y < h; ++y)
        {
            if (seen(x, y))
                return true;
        }
        return false;
    };
    int top = 0;
    while (top < h && !row(top))
        ++top;
    if (top == h)
        return;
    int bottom = h - 1;
    while (!row(bottom))
        --bottom;
    int left = 0;
    while (!column(left))
        ++left;
    int right = w - 1;
    while (!column(right))
        --right;
    const int width = right - left + 1;
    const int height = bottom - top + 1;
    if (width == w && height == h)
        return;
    // Within the same memory, from the top: no row lands on one still to come.
    const std::size_t line = static_cast<std::size_t>(width) * 4;
    for (int y = 0; y < height; ++y)
        std::memmove(image->rgba.data() + static_cast<std::size_t>(y) * line,
                     image->rgba.data() + (static_cast<std::size_t>(top + y) * w + left) * 4, line);
    image->rgba.resize(static_cast<std::size_t>(height) * line);
    image->width = width;
    image->height = height;
}

void join_cover(Image *image)
{
    const int w = image->width;
    const int h = image->height / 2;
    if (w <= 0 || h <= 0 || image->height % 2 != 0 ||
        image->rgba.size() < static_cast<std::size_t>(w) * image->height * 4)
    {
        *image = Image();
        return;
    }
    // A JPEG is a little off its values: what is all but clear is clear, and
    // what is all but solid is solid.
    constexpr int kClear = 6;
    constexpr int kSolid = 249;
    std::array<std::uint8_t, 256> cover{};
    for (int i = 0; i < 256; ++i)
        cover[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(
            (std::clamp(i, kClear, kSolid) - kClear) * 255 / (kSolid - kClear));
    const std::size_t count = static_cast<std::size_t>(w) * h;
    std::uint8_t *colours = image->rgba.data();
    const std::uint8_t *solid = colours + count * 4;
    for (std::size_t i = 0; i < count; ++i)
        colours[i * 4 + 3] = cover[solid[i * 4]];
    image->rgba.resize(count * 4);
    image->height = h;
}

void shrink_rgba(const std::uint8_t *pixels, int width, int height, int factor, Image *out)
{
    factor = std::max(factor, 1);
    out->width = width / factor;
    out->height = height / factor;
    if (out->width < 1 || out->height < 1)
    {
        *out = Image();
        return;
    }
    out->rgba.resize(static_cast<std::size_t>(out->width) * out->height * 4);
    if (factor == 1)
    {
        std::memcpy(out->rgba.data(), pixels, out->rgba.size());
    }
    else
    {
        const int area = factor * factor;
        for (int y = 0; y < out->height; ++y)
        {
            for (int x = 0; x < out->width; ++x)
            {
                int sum[4] = {0, 0, 0, 0};
                for (int dy = 0; dy < factor; ++dy)
                {
                    const std::uint8_t *row =
                        pixels +
                        (static_cast<std::size_t>(y * factor + dy) * width + x * factor) * 4;
                    for (int dx = 0; dx < factor * 4; ++dx)
                        sum[dx % 4] += row[dx];
                }
                std::uint8_t *to =
                    out->rgba.data() + (static_cast<std::size_t>(y) * out->width + x) * 4;
                for (int c = 0; c < 4; ++c)
                    to[c] = static_cast<std::uint8_t>((sum[c] + area / 2) / area);
            }
        }
    }
}

} // namespace hui::library
