// ORION Media Center - Baked SDF font: loading, measuring and glyph layout.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gfx/font.hpp"

#include <algorithm>
#include <cstring>
#include <optional>

namespace hui::gfx
{

namespace ff = font_format;

namespace
{

bool pair_before(const ff::Kern &a, const ff::Kern &b)
{
    return a.first != b.first ? a.first < b.first : a.second < b.second;
}

} // namespace

bool Font::load(std::string_view data)
{
    error_.clear();
    if (data.size() < sizeof(ff::Header))
    {
        error_ = "font too small";
        return false;
    }
    std::memcpy(&header_, data.data(), sizeof(header_));
    if (header_.magic != ff::kMagic || header_.version != ff::kVersion ||
        header_.pixel_size <= 0.0f)
    {
        error_ = "not a huifont v1";
        return false;
    }
    const std::size_t glyph_bytes =
        static_cast<std::size_t>(header_.glyph_count) * sizeof(ff::Glyph);
    const std::size_t kern_bytes = static_cast<std::size_t>(header_.kern_count) * sizeof(ff::Kern);
    const std::size_t atlas_bytes = static_cast<std::size_t>(header_.atlas_width) *
                                    static_cast<std::size_t>(header_.atlas_height);
    if (data.size() != sizeof(ff::Header) + glyph_bytes + kern_bytes + atlas_bytes)
    {
        error_ = "font size mismatch";
        return false;
    }
    const char *cursor = data.data() + sizeof(ff::Header);
    // A font may have no glyphs or (monospaced faces) no kerning pairs.
    glyphs_.resize(header_.glyph_count);
    if (glyph_bytes != 0)
        std::memcpy(glyphs_.data(), cursor, glyph_bytes);
    cursor += glyph_bytes;
    kerns_.resize(header_.kern_count);
    if (kern_bytes != 0)
        std::memcpy(kerns_.data(), cursor, kern_bytes);
    cursor += kern_bytes;
    atlas_.assign(reinterpret_cast<const std::uint8_t *>(cursor),
                  reinterpret_cast<const std::uint8_t *>(cursor) + atlas_bytes);
    for (const ff::Glyph &glyph : glyphs_)
    {
        if (glyph.x + glyph.w > header_.atlas_width || glyph.y + glyph.h > header_.atlas_height)
        {
            error_ = "glyph outside atlas";
            return false;
        }
    }
    // They are looked up by halving, which needs them in order.
    if (!std::is_sorted(glyphs_.begin(), glyphs_.end(), [](const ff::Glyph &a, const ff::Glyph &b)
                        { return a.codepoint < b.codepoint; }) ||
        !std::is_sorted(kerns_.begin(), kerns_.end(), pair_before))
    {
        error_ = "glyphs out of order";
        return false;
    }
    index_glyphs();
    return true;
}

void Font::index_glyphs()
{
    direct_.fill(0);
    pairs_from_.clear();
    pairs_from_.reserve(glyphs_.size() + 1);
    for (std::size_t i = 0; i < glyphs_.size(); ++i)
    {
        const std::uint32_t codepoint = glyphs_[i].codepoint;
        if (codepoint < direct_.size() && direct_[codepoint] == 0)
            direct_[codepoint] = static_cast<std::uint32_t>(i) + 1;
        const auto first = std::lower_bound(kerns_.begin(), kerns_.end(),
                                            ff::Kern{codepoint, 0, 0.0f}, pair_before);
        pairs_from_.push_back(static_cast<std::uint32_t>(first - kerns_.begin()));
    }
    pairs_from_.push_back(static_cast<std::uint32_t>(kerns_.size()));
}

const ff::Glyph *Font::find(std::uint32_t codepoint) const
{
    if (codepoint < direct_.size())
    {
        const std::uint32_t place = direct_[codepoint];
        return place != 0 ? &glyphs_[place - 1] : nullptr;
    }
    const auto it =
        std::lower_bound(glyphs_.begin(), glyphs_.end(), codepoint,
                         [](const ff::Glyph &g, std::uint32_t c) { return g.codepoint < c; });
    return it != glyphs_.end() && it->codepoint == codepoint ? &*it : nullptr;
}

float Font::kern(const ff::Glyph &first, std::uint32_t second) const
{
    const auto place = static_cast<std::size_t>(&first - glyphs_.data());
    const auto begin = kerns_.begin() + pairs_from_[place];
    const auto end = kerns_.begin() + pairs_from_[place + 1];
    const auto it =
        std::lower_bound(begin, end, ff::Kern{first.codepoint, second, 0.0f}, pair_before);
    return it != end && it->first == first.codepoint && it->second == second ? it->amount : 0.0f;
}

std::string Font::fit(std::string_view text, float size, float max_width, float tracking) const
{
    if (measure(text, size, tracking) <= max_width)
        return std::string(text);
    constexpr std::string_view kEllipsis = "\xE2\x80\xA6";
    const std::string_view mark = has_glyph(0x2026) ? kEllipsis : std::string_view("...");
    std::string best;
    for (std::size_t index = 0; index < text.size();)
    {
        const std::size_t start = index;
        next_codepoint(text, &index);
        std::string candidate(text.substr(0, start));
        while (!candidate.empty() && candidate.back() == ' ')
            candidate.pop_back();
        candidate.append(mark);
        if (measure(candidate, size, tracking) > max_width)
            break;
        best = std::move(candidate);
    }
    return best;
}

bool Font::has_glyph(std::uint32_t codepoint) const
{
    if (find(codepoint) != nullptr)
        return true;
    for (const Fallback &fallback : fallbacks_)
    {
        if (fallback.face->find(codepoint) != nullptr)
            return true;
    }
    return false;
}

bool Font::draws(std::uint32_t codepoint) const
{
    return has_glyph(codepoint) || look_alike(codepoint).has_value();
}

Font::Resolved Font::resolve(std::uint32_t codepoint) const
{
    if (const ff::Glyph *glyph = find(codepoint))
        return {this, glyph, 0, 1.0f};
    for (const Fallback &fallback : fallbacks_)
    {
        if (const ff::Glyph *glyph = fallback.face->find(codepoint))
            return {fallback.face, glyph, fallback.texture, fallback.enlarge};
    }
    return {};
}

std::string Font::stand_in(std::uint32_t codepoint) const
{
    const std::optional<std::string> look = look_alike(codepoint);
    if (!look)
        return has_glyph('?') ? "?" : "";
    // It may be a letter that this face has not either (ţ for ț in the
    // Pixel theme's), which has a plainer look of its own.
    std::string drawn;
    for (std::size_t index = 0; index < look->size();)
    {
        const std::uint32_t next = next_codepoint(*look, &index);
        if (has_glyph(next))
            append_codepoint(&drawn, next);
        else
            drawn += stand_in(next);
    }
    return drawn;
}

std::string Font::drawable(std::string_view text) const
{
    std::string drawn;
    for (std::size_t index = 0; index < text.size();)
    {
        std::uint32_t codepoint = next_codepoint(text, &index);
        // One that does not go with the letter is left out: that reads better
        // than a question mark behind it.
        for (std::size_t after = index; after < text.size(); index = after)
        {
            const std::uint32_t accent = next_codepoint(text, &after);
            if (accent < 0x300 || accent > 0x36F)
                break;
            if (const std::uint32_t whole = with_accent(codepoint, accent);
                whole != 0 && draws(whole))
                codepoint = whole;
        }
        if (has_glyph(codepoint))
            append_codepoint(&drawn, codepoint);
        else
            drawn += stand_in(codepoint);
    }
    return drawn;
}

float Font::measure(std::string_view text, float size, float tracking) const
{
    float width = 0.0f;
    const ff::Glyph *previous = nullptr;
    const Font *previous_face = nullptr;
    int glyphs = 0;
    for (std::size_t index = 0; index < text.size();)
    {
        const std::uint32_t codepoint = next_codepoint(text, &index);
        const Resolved resolved = resolve(codepoint);
        if (resolved.glyph == nullptr)
            return measure(drawable(text), size, tracking);
        // Each face has metrics of its own; pairs are kerned within one face.
        const float scale = size * resolved.enlarge / resolved.face->header_.pixel_size;
        if (previous != nullptr && previous_face == resolved.face)
            width += resolved.face->kern(*previous, codepoint) * scale;
        width += resolved.glyph->advance * scale;
        previous = resolved.glyph;
        previous_face = resolved.face;
        ++glyphs;
    }
    return glyphs > 1 ? width + tracking * static_cast<float>(glyphs - 1) : width;
}

float Font::layout(std::string_view text, float x, float y, float size, Align align,
                   std::vector<GlyphQuad> &quads, float tracking) const
{
    const float width = measure(text, size, tracking);
    float pen = x;
    if (align == Align::center)
        pen -= width * 0.5f;
    else if (align == Align::right)
        pen -= width;
    const std::size_t first = quads.size();
    const ff::Glyph *previous = nullptr;
    const Font *previous_face = nullptr;
    for (std::size_t index = 0; index < text.size();)
    {
        const std::uint32_t codepoint = next_codepoint(text, &index);
        const Resolved resolved = resolve(codepoint);
        const ff::Glyph *glyph = resolved.glyph;
        if (glyph == nullptr)
        {
            quads.resize(first);
            return layout(drawable(text), x, y, size, align, quads, tracking);
        }
        const ff::Header &face = resolved.face->header_;
        const float scale = size * resolved.enlarge / face.pixel_size;
        if (previous != nullptr && previous_face == resolved.face)
            pen += resolved.face->kern(*previous, codepoint) * scale;
        if (glyph->w > 0 && glyph->h > 0)
        {
            const float inverse_w = 1.0f / static_cast<float>(face.atlas_width);
            const float inverse_h = 1.0f / static_cast<float>(face.atlas_height);
            GlyphQuad quad;
            quad.x0 = pen + glyph->offset_x * scale;
            quad.y0 = y + glyph->offset_y * scale;
            quad.x1 = quad.x0 + static_cast<float>(glyph->w) * scale;
            quad.y1 = quad.y0 + static_cast<float>(glyph->h) * scale;
            quad.u0 = static_cast<float>(glyph->x) * inverse_w;
            quad.v0 = static_cast<float>(glyph->y) * inverse_h;
            quad.u1 = static_cast<float>(glyph->x + glyph->w) * inverse_w;
            quad.v1 = static_cast<float>(glyph->y + glyph->h) * inverse_h;
            quad.texture = resolved.texture;
            quad.range = resolved.face->sdf_range(size * resolved.enlarge);
            quads.push_back(quad);
        }
        pen += glyph->advance * scale + tracking;
        previous = glyph;
        previous_face = resolved.face;
    }
    return width;
}

std::size_t group_end(std::string_view text, std::size_t at)
{
    // As long as "(Disc 1 of 12)": a longer one is part of a sentence, and
    // breaks like the rest of it.
    constexpr std::size_t kLongest = 14;
    if (at >= text.size() || (text[at] != '(' && text[at] != '['))
        return at;
    const std::string_view group = text.substr(at, kLongest);
    const std::size_t last = group.find(text[at] == '(' ? ')' : ']');
    if (last == std::string_view::npos ||
        group.substr(0, last).find('\n') != std::string_view::npos)
        return at;
    const std::size_t end = text.find_first_of(" \n", at + last);
    return end == std::string_view::npos ? text.size() : end;
}

bool may_break(std::uint32_t before, std::uint32_t after)
{
    const auto east_asian = [](std::uint32_t c)
    {
        return (c >= 0x2E80 && c <= 0x9FFF) || (c >= 0xF900 && c <= 0xFAFF) ||
               (c >= 0xFF01 && c <= 0xFF9F) || (c >= 0x20000 && c <= 0x3FFFF);
    };
    if (!east_asian(before) && !east_asian(after))
        return false;
    constexpr std::u32string_view kNeverFirst =
        U"、。，．・：；？！”’）〕］｝〉》」』】·…‥—゛゜ヽヾゝゞ々ー～〜％"
        U"ぁぃぅぇぉっゃゅょゎゕゖァィゥェォッャュョヮヵヶ"
        U"｡｣､･ｧｨｩｪｫｬｭｮｯｰﾞﾟ!%),.:;?]}°";
    constexpr std::u32string_view kNeverLast = U"“‘（〔［｛〈《「『【｢([{×○□△";
    return kNeverFirst.find(after) == std::u32string_view::npos &&
           kNeverLast.find(before) == std::u32string_view::npos;
}

namespace
{

// Where the part of a word ends that begins at `at` and may not be broken.
std::size_t unbroken_end(std::string_view word, std::size_t at)
{
    if (at >= word.size())
        return word.size();
    std::uint32_t before = next_codepoint(word, &at);
    while (at < word.size())
    {
        std::size_t next = at;
        const std::uint32_t after = next_codepoint(word, &next);
        if (may_break(before, after))
            return at;
        before = after;
        at = next;
    }
    return at;
}

} // namespace

std::vector<std::string> Font::wrap(std::string_view text, float size, float max_width) const
{
    std::vector<std::string> lines;
    std::string line;
    std::size_t index = 0;
    while (index <= text.size())
    {
        const std::size_t newline = text.find('\n', index);
        const std::string_view paragraph = text.substr(
            index, newline == std::string_view::npos ? std::string_view::npos : newline - index);
        std::size_t word_start = 0;
        line.clear();
        float line_width = 0.0f;
        while (word_start <= paragraph.size())
        {
            std::size_t word_end = paragraph.find(' ', word_start);
            if (word_end == std::string_view::npos)
                word_end = paragraph.size();
            if (const std::size_t group = group_end(paragraph, word_start);
                group > word_end &&
                measure(paragraph.substr(word_start, group - word_start), size) <= max_width)
                word_end = group;
            const std::string_view word = paragraph.substr(word_start, word_end - word_start);
            // Japanese and Chinese words stand together with no space: each
            // part of this one that may not be broken goes on in turn.
            std::size_t part_start = 0;
            do
            {
                const std::size_t part_end = unbroken_end(word, part_start);
                const std::string_view part = word.substr(part_start, part_end - part_start);
                // Parts of one word are of faces without pairs, or of two
                // faces: their widths add up, and the line is measured once.
                const bool joined = part_start > 0;
                std::string candidate = joined || line.empty() ? line + std::string(part)
                                                               : line + " " + std::string(part);
                const float wide =
                    joined ? line_width + measure(part, size) : measure(candidate, size);
                part_start = part_end;
                if (wide <= max_width)
                {
                    line = std::move(candidate);
                    line_width = wide;
                    continue;
                }
                if (!line.empty())
                    lines.push_back(line);
                // It starts a line of its own. One wider than the line gives
                // up as many code points as fit, line after line.
                std::size_t start = 0;
                while (measure(part.substr(start), size) > max_width)
                {
                    std::size_t end = start;
                    next_codepoint(part, &end);
                    for (std::size_t next = end; next < part.size(); end = next)
                    {
                        next_codepoint(part, &next);
                        if (measure(part.substr(start, next - start), size) > max_width)
                            break;
                    }
                    if (end >= part.size())
                        break;
                    lines.emplace_back(part.substr(start, end - start));
                    start = end;
                }
                line.assign(part.substr(start));
                line_width = measure(line, size);
            } while (part_start < word.size());
            word_start = word_end + 1;
        }
        lines.push_back(line);
        if (newline == std::string_view::npos)
            break;
        index = newline + 1;
    }
    return lines;
}

} // namespace hui::gfx
