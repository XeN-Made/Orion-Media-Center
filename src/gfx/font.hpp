// ORION Media Center - Baked SDF font: loading, measuring and glyph layout.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/letters.hpp"
#include "gfx/font_format.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace hui::gfx
{

// One positioned glyph quad in output pixels, with its atlas UV rectangle.
struct GlyphQuad
{
    float x0, y0, x1, y1;
    float u0, v0, u1, v1;
    std::uint32_t texture = 0; // the fallback face's atlas; 0: the font's own
    float range = 0.0f;        // distance-field spread of the face it came from
};

enum class Align : std::uint8_t
{
    left,
    center,
    right,
};

class Font
{
  public:
    // Parses a .huifont blob; returns false (and keeps an error) if invalid.
    bool load(std::string_view data);
    const std::string &error() const
    {
        return error_;
    }

    // Width in pixels of one line of UTF-8 text at the given pixel size.
    // tracking is extra space between glyphs, in pixels.
    float measure(std::string_view text, float size, float tracking = 0.0f) const;
    // text, or its longest prefix plus an ellipsis that fits max_width.
    std::string fit(std::string_view text, float size, float max_width,
                    float tracking = 0.0f) const;
    float ascent(float size) const
    {
        return header_.ascent * size / header_.pixel_size;
    }
    float descent(float size) const
    {
        return -header_.descent * size / header_.pixel_size;
    }
    float line_height(float size) const
    {
        return (header_.ascent - header_.descent + header_.line_gap) * size / header_.pixel_size;
    }
    // Distance-field spread in output pixels at a size (for shader anti-aliasing).
    float sdf_range(float size) const
    {
        return header_.sdf_range * size / header_.pixel_size;
    }

    // Lays out one line with its baseline at y. x is the left edge, centre or
    // right edge depending on align. Appends to quads; returns the advance.
    float layout(std::string_view text, float x, float y, float size, Align align,
                 std::vector<GlyphQuad> &quads, float tracking = 0.0f) const;

    // Breaks text into lines no wider than max_width, at word boundaries, and
    // in Japanese and Chinese, which write no spaces, between any two
    // characters that may be parted (may_break()); a word wider than a line (a
    // long address) breaks between code points. A short group in brackets is
    // not broken where a line has room for it (group_end()).
    std::vector<std::string> wrap(std::string_view text, float size, float max_width) const;

    // Another face for the code points this one lacks: a font for other
    // scripts shared by every weight. Faces are asked in the order they were
    // added; `texture` is what create_font_texture returned for that face.
    // The caller keeps the face alive for as long as this font draws. `enlarge`
    // is how much larger than this font its characters are set.
    void add_fallback(const Font *face, std::uint32_t texture, float enlarge = 1.0f)
    {
        if (face != nullptr && face != this)
            fallbacks_.push_back({face, texture, enlarge});
    }
    void clear_fallbacks()
    {
        fallbacks_.clear();
    }

    std::uint16_t atlas_width() const
    {
        return header_.atlas_width;
    }
    std::uint16_t atlas_height() const
    {
        return header_.atlas_height;
    }
    const std::vector<std::uint8_t> &atlas() const
    {
        return atlas_;
    }
    // The texture has it now: gives its memory back (the Chinese face's is
    // 14 MB). Measuring and layout do not need it.
    void drop_atlas()
    {
        atlas_ = {};
    }
    // True when this face or one of its fallbacks has the code point.
    bool has_glyph(std::uint32_t codepoint) const;
    // True when it is drawn as what it is or as what reads the same
    // (look_alike in core/letters.hpp), and not as a question mark.
    bool draws(std::uint32_t codepoint) const;

  private:
    struct Fallback
    {
        const Font *face;
        std::uint32_t texture;
        float enlarge;
    };
    // A glyph and the face it is in.
    struct Resolved
    {
        const Font *face = nullptr;
        const font_format::Glyph *glyph = nullptr;
        std::uint32_t texture = 0;
        float enlarge = 1.0f;
    };

    const font_format::Glyph *find(std::uint32_t codepoint) const;
    // How much nearer second stands to first, a glyph of this face.
    float kern(const font_format::Glyph &first, std::uint32_t second) const;
    void index_glyphs();
    // The glyph for a code point here or in a fallback; null in neither.
    Resolved resolve(std::uint32_t codepoint) const;
    // A text with a character that none of them has, made of those they have:
    // what reads the same, or a question mark; and accents that are written
    // after their letter on it. Few texts need it, so measure() and layout()
    // begin with the text itself and turn to this at such a character.
    std::string drawable(std::string_view text) const;
    std::string stand_in(std::uint32_t codepoint) const;

    font_format::Header header_{};
    std::vector<font_format::Glyph> glyphs_;
    std::vector<font_format::Kern> kerns_;
    // A frame looks up thousands of letters, and a face has up to 36,000
    // pairs: searching all of them for each letter was half of the time a
    // screen of text took. The letters of the Latin languages have their
    // place in a table (one more than the glyph's; 0: not in this face), and
    // a pair is looked for among those of its first letter alone.
    std::array<std::uint32_t, 0x250> direct_{};
    std::vector<std::uint32_t> pairs_from_; // each glyph's first pair, and the end
    std::vector<std::uint8_t> atlas_;
    std::vector<Fallback> fallbacks_;
    std::string error_;
};

// The next character of a UTF-8 text (core/letters.hpp).
using hui::next_codepoint;

// Where lines are broken, a short group in brackets is one word, with its
// spaces: a name's "(Disc 2)" over two lines reads as neither. This is where
// such a group ends that begins at `at`, with what stands right behind it
// ("(Disc 2)?"); `at` itself where none begins there.
std::size_t group_end(std::string_view text, std::size_t at);

// Whether a line may end between two characters that stand together with no
// space: where one of them is Japanese or Chinese, but no line begins with a
// full stop, a closing bracket or a small Kana, nor ends with an opening
// bracket or the sign of a button that is named behind it.
bool may_break(std::uint32_t before, std::uint32_t after);

} // namespace hui::gfx
