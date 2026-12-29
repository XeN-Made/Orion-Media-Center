// ORION Media Center - Offline SDF font atlas baker (host tool).
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// usage: bake_font <font.ttf> <out.huifont> [pixel_size=56] [sdf_range=8] [atlas=1024]
//                  [glyphs=basic|european|a file of code points]
// Bakes printable ASCII plus a few UI symbols into a single-channel signed
// distance field atlas with metrics and kerning (see src/gfx/font_format.hpp). A file
// names one code point a line, in hexadecimal (tools/font-baker/east_asian.py):
// those are baked and no others, and without kerning, as every Chinese
// character is as wide as the next. The atlas is as wide as asked, and as
// high as it has to be, up to the 16,384 a texture may have.

#define STB_TRUETYPE_IMPLEMENTATION
#include "../../third_party/stb/stb_truetype.h"

#include "../../src/gfx/font_format.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace
{

namespace ff = hui::gfx::font_format;

struct Baked
{
    int codepoint = 0;
    int w = 0;
    int h = 0;
    int xoff = 0;
    int yoff = 0;
    float advance = 0.0f;
    unsigned char *bitmap = nullptr;
    int x = 0;
    int y = 0;
};

// european adds the letters of western and central European languages,
// modern Greek and basic Cyrillic (Latin-1 Supplement, Latin Extended-A,
// U+0386 to U+03CE, U+0410 to U+044F, Io), curly quotation marks, the euro
// and the trade mark sign: about 450 more glyphs, which need a 2048 atlas at
// 56 pixels. A face without Greek (Montserrat) simply skips those letters.
std::vector<int> codepoints(bool european)
{
    std::vector<int> result;
    for (int c = 32; c < 127; ++c)
        result.push_back(c);
    if (european)
    {
        for (int c = 0x00A1; c <= 0x017F; ++c)
            result.push_back(c);
        // Greek with its tonos accents and dialytika; three code points in
        // the range are not assigned.
        for (int c = 0x0386; c <= 0x03CE; ++c)
        {
            if (c != 0x0387 && c != 0x038B && c != 0x038D && c != 0x03A2)
                result.push_back(c);
        }
        for (int c = 0x0410; c <= 0x044F; ++c)
            result.push_back(c);
        const int more[] = {0x0401, 0x0451, 0x2018, 0x2019, 0x201C, 0x201D, 0x201E, 0x20AC, 0x2122};
        result.insert(result.end(), std::begin(more), std::end(more));
    }
    // Middle dot, multiplication sign, copyright, degree, en/em dash, bullet,
    // ellipsis, arrows, check mark, and (in fonts that have them) a full
    // block, a black circle and four pointing triangles. Glyphs a font lacks
    // are skipped; test with Font::has_glyph before relying on one.
    const int extra[] = {0x00B7, 0x00D7, 0x00A9, 0x00B0, 0x2013, 0x2014, 0x2022, 0x2026,
                         0x2190, 0x2191, 0x2192, 0x2193, 0x2713, 0x2588, 0x25CF, 0x25B2,
                         0x25B6, 0x25BC, 0x25C0};
    for (const int c : extra)
    {
        // The european set already has the Latin-1 ones.
        if (std::find(result.begin(), result.end(), c) == result.end())
            result.push_back(c);
    }
    return result;
}

std::vector<int> listed(const char *path)
{
    std::vector<int> result;
    std::ifstream input(path);
    for (std::string line; std::getline(input, line);)
        result.push_back(static_cast<int>(std::strtol(line.c_str(), nullptr, 16)));
    return result;
}

// stbtt_GetCodepointSDF knows lines and the curves of TrueType, and passes
// over those of an OpenType face with cubic outlines (.otf), which leaves its
// letters in shreds. This is the same field, value for value, from an outline
// laid out in short lines first.
struct Segment
{
    float ax, ay, bx, by;
};

bool has_cubics(const stbtt_vertex *outline, int count)
{
    return std::any_of(outline, outline + count,
                       [](const stbtt_vertex &v) { return v.type == STBTT_vcubic; });
}

std::vector<Segment> in_lines(const stbtt_vertex *outline, int count, float scale)
{
    constexpr int kSteps = 8;
    std::vector<Segment> lines;
    float x = 0.0f;
    float y = 0.0f;
    const auto to = [&](float next_x, float next_y)
    {
        lines.push_back({x, y, next_x, next_y});
        x = next_x;
        y = next_y;
    };
    for (int i = 0; i < count; ++i)
    {
        const stbtt_vertex &v = outline[i];
        const float ex = static_cast<float>(v.x) * scale;
        const float ey = static_cast<float>(v.y) * -scale;
        if (v.type == STBTT_vmove)
        {
            x = ex;
            y = ey;
            continue;
        }
        if (v.type == STBTT_vline)
        {
            to(ex, ey);
            continue;
        }
        const float sx = x;
        const float sy = y;
        const float cx = static_cast<float>(v.cx) * scale;
        const float cy = static_cast<float>(v.cy) * -scale;
        const float dx = static_cast<float>(v.cx1) * scale;
        const float dy = static_cast<float>(v.cy1) * -scale;
        for (int step = 1; step <= kSteps; ++step)
        {
            const float t = static_cast<float>(step) / kSteps;
            const float u = 1.0f - t;
            if (v.type == STBTT_vcubic)
                to(u * u * u * sx + 3 * u * u * t * cx + 3 * u * t * t * dx + t * t * t * ex,
                   u * u * u * sy + 3 * u * u * t * cy + 3 * u * t * t * dy + t * t * t * ey);
            else
                to(u * u * sx + 2 * u * t * cx + t * t * ex,
                   u * u * sy + 2 * u * t * cy + t * t * ey);
        }
    }
    return lines;
}

// Freed with stbtt_FreeSDF, as stb_truetype's own.
unsigned char *cubic_sdf(const stbtt_fontinfo &font, int codepoint, float scale, int range,
                         Baked *glyph)
{
    stbtt_vertex *outline = nullptr;
    const int count = stbtt_GetCodepointShape(&font, codepoint, &outline);
    const std::vector<Segment> lines = in_lines(outline, count, scale);
    stbtt_FreeShape(&font, outline);
    int x0 = 0;
    int y0 = 0;
    int x1 = 0;
    int y1 = 0;
    stbtt_GetCodepointBitmapBox(&font, codepoint, scale, scale, &x0, &y0, &x1, &y1);
    if (lines.empty() || x0 == x1 || y0 == y1)
        return nullptr;
    glyph->xoff = x0 - range;
    glyph->yoff = y0 - range;
    glyph->w = x1 - x0 + 2 * range;
    glyph->h = y1 - y0 + 2 * range;
    auto *field = static_cast<unsigned char *>(
        std::malloc(static_cast<std::size_t>(glyph->w) * static_cast<std::size_t>(glyph->h)));
    for (int row = 0; row < glyph->h; ++row)
    {
        for (int column = 0; column < glyph->w; ++column)
        {
            const float px = static_cast<float>(glyph->xoff + column) + 0.5f;
            const float py = static_cast<float>(glyph->yoff + row) + 0.5f;
            float nearest = 1e12f;
            int winding = 0;
            for (const Segment &s : lines)
            {
                const float dx = s.bx - s.ax;
                const float dy = s.by - s.ay;
                const float length = dx * dx + dy * dy;
                const float t =
                    length > 0.0f
                        ? std::clamp(((px - s.ax) * dx + (py - s.ay) * dy) / length, 0.0f, 1.0f)
                        : 0.0f;
                const float ox = s.ax + t * dx - px;
                const float oy = s.ay + t * dy - py;
                nearest = std::min(nearest, ox * ox + oy * oy);
                // Which lines pass to the right of the place, and which way.
                if ((s.ay <= py) != (s.by <= py) && s.ax + (py - s.ay) / dy * dx > px)
                    winding += dy > 0.0f ? 1 : -1;
            }
            const float distance = winding != 0 ? std::sqrt(nearest) : -std::sqrt(nearest);
            const float value = 128.0f + distance * 128.0f / static_cast<float>(range);
            field[row * glyph->w + column] =
                static_cast<unsigned char>(std::clamp(value, 0.0f, 255.0f));
        }
    }
    return field;
}

template <typename T> void put(std::vector<unsigned char> &out, const T &value)
{
    const auto *bytes = reinterpret_cast<const unsigned char *>(&value);
    out.insert(out.end(), bytes, bytes + sizeof(T));
}

} // namespace

int main(int argc, char **argv)
{
    if (argc < 3)
    {
        std::fprintf(stderr, "usage: %s font.ttf out.huifont [pixel_size] [sdf_range] [atlas] [basic|european|file]\n", argv[0]);
        return 2;
    }
    const float pixel_size = argc > 3 ? std::strtof(argv[3], nullptr) : 56.0f;
    const int range = argc > 4 ? std::atoi(argv[4]) : 8;
    const int atlas_size = argc > 5 ? std::atoi(argv[5]) : 1024;
    const char *set = argc > 6 ? argv[6] : "basic";
    const bool european = std::strcmp(set, "european") == 0;
    const bool from_file = !european && std::strcmp(set, "basic") != 0;
    const std::vector<int> wanted = from_file ? listed(set) : codepoints(european);
    const int most_height = from_file ? 16384 : atlas_size;
    if (wanted.empty())
    {
        std::fprintf(stderr, "no code points in %s\n", set);
        return 1;
    }

    std::ifstream input(argv[1], std::ios::binary);
    std::vector<unsigned char> ttf((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    stbtt_fontinfo font;
    if (ttf.empty() || !stbtt_InitFont(&font, ttf.data(), stbtt_GetFontOffsetForIndex(ttf.data(), 0)))
    {
        std::fprintf(stderr, "cannot read font %s\n", argv[1]);
        return 1;
    }
    const float scale = stbtt_ScaleForMappingEmToPixels(&font, pixel_size);

    std::vector<Baked> glyphs;
    for (int codepoint : wanted)
    {
        if (codepoint != ' ' && stbtt_FindGlyphIndex(&font, codepoint) == 0)
        {
            std::fprintf(stderr, "skipping U+%04X (not in font)\n", codepoint);
            continue;
        }
        Baked glyph;
        glyph.codepoint = codepoint;
        int advance = 0;
        int bearing = 0;
        stbtt_GetCodepointHMetrics(&font, codepoint, &advance, &bearing);
        glyph.advance = static_cast<float>(advance) * scale;
        stbtt_vertex *outline = nullptr;
        const int corners = stbtt_GetCodepointShape(&font, codepoint, &outline);
        const bool cubic = has_cubics(outline, corners);
        stbtt_FreeShape(&font, outline);
        glyph.bitmap = cubic ? cubic_sdf(font, codepoint, scale, range, &glyph)
                             : stbtt_GetCodepointSDF(&font, scale, codepoint, range, 128,
                                                     128.0f / static_cast<float>(range), &glyph.w,
                                                     &glyph.h, &glyph.xoff, &glyph.yoff);
        glyphs.push_back(glyph);
    }

    // Shelf packing, tallest first, one pixel of spacing.
    std::vector<Baked *> order;
    for (Baked &glyph : glyphs)
        order.push_back(&glyph);
    std::sort(order.begin(), order.end(), [](const Baked *a, const Baked *b) { return a->h > b->h; });
    int pen_x = 1;
    int pen_y = 1;
    int shelf = 0;
    for (Baked *glyph : order)
    {
        if (glyph->bitmap == nullptr)
            continue;
        if (pen_x + glyph->w + 1 > atlas_size)
        {
            pen_x = 1;
            pen_y += shelf + 1;
            shelf = 0;
        }
        if (pen_y + glyph->h + 1 > most_height)
        {
            std::fprintf(stderr, "atlas %d is too small\n", atlas_size);
            return 1;
        }
        glyph->x = pen_x;
        glyph->y = pen_y;
        pen_x += glyph->w + 1;
        shelf = std::max(shelf, glyph->h);
    }
    const int atlas_height = std::min(most_height, pen_y + shelf + 1);
    std::vector<unsigned char> atlas(static_cast<std::size_t>(atlas_size) * static_cast<std::size_t>(atlas_height), 0);
    for (const Baked &glyph : glyphs)
    {
        for (int row = 0; glyph.bitmap != nullptr && row < glyph.h; ++row)
            std::memcpy(&atlas[static_cast<std::size_t>((glyph.y + row) * atlas_size + glyph.x)],
                        glyph.bitmap + row * glyph.w, static_cast<std::size_t>(glyph.w));
    }

    std::vector<ff::Kern> kerns;
    for (const Baked &a : glyphs)
    {
        if (from_file)
            break;
        for (const Baked &b : glyphs)
        {
            const int kern = stbtt_GetCodepointKernAdvance(&font, a.codepoint, b.codepoint);
            if (kern != 0)
                kerns.push_back(ff::Kern{static_cast<std::uint32_t>(a.codepoint),
                                         static_cast<std::uint32_t>(b.codepoint),
                                         static_cast<float>(kern) * scale});
        }
    }

    int ascent = 0;
    int descent = 0;
    int line_gap = 0;
    stbtt_GetFontVMetrics(&font, &ascent, &descent, &line_gap);
    ff::Header header{};
    header.magic = ff::kMagic;
    header.version = ff::kVersion;
    header.atlas_width = static_cast<std::uint16_t>(atlas_size);
    header.atlas_height = static_cast<std::uint16_t>(atlas_height);
    header.pixel_size = pixel_size;
    header.sdf_range = static_cast<float>(range);
    header.ascent = static_cast<float>(ascent) * scale;
    header.descent = static_cast<float>(descent) * scale;
    header.line_gap = static_cast<float>(line_gap) * scale;
    header.glyph_count = static_cast<std::uint32_t>(glyphs.size());
    header.kern_count = static_cast<std::uint32_t>(kerns.size());

    std::vector<unsigned char> out;
    put(out, header);
    std::sort(glyphs.begin(), glyphs.end(), [](const Baked &a, const Baked &b) { return a.codepoint < b.codepoint; });
    for (const Baked &glyph : glyphs)
    {
        ff::Glyph record{};
        record.codepoint = static_cast<std::uint32_t>(glyph.codepoint);
        record.x = static_cast<std::uint16_t>(glyph.x);
        record.y = static_cast<std::uint16_t>(glyph.y);
        record.w = static_cast<std::uint16_t>(glyph.w);
        record.h = static_cast<std::uint16_t>(glyph.h);
        record.offset_x = static_cast<float>(glyph.xoff);
        record.offset_y = static_cast<float>(glyph.yoff);
        record.advance = glyph.advance;
        put(out, record);
    }
    std::sort(kerns.begin(), kerns.end(), [](const ff::Kern &a, const ff::Kern &b) {
        return a.first != b.first ? a.first < b.first : a.second < b.second;
    });
    for (const ff::Kern &kern : kerns)
        put(out, kern);
    out.insert(out.end(), atlas.begin(), atlas.end());

    std::FILE *file = std::fopen(argv[2], "wb");
    if (file == nullptr || std::fwrite(out.data(), 1, out.size(), file) != out.size())
    {
        std::fprintf(stderr, "cannot write %s\n", argv[2]);
        return 1;
    }
    std::fclose(file);
    for (Baked &glyph : glyphs)
        stbtt_FreeSDF(glyph.bitmap, nullptr);
    std::printf("%s: %zu glyphs, %zu kerning pairs, atlas %dx%d, %zu bytes\n", argv[2], glyphs.size(),
                kerns.size(), atlas_size, atlas_height, out.size());
    return 0;
}
