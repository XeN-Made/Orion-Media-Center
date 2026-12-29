// ORION Media Center - Baked font loading and layout tests.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/save_file.hpp"
#include "font_loader.hpp"
#include "gfx/font.hpp"
#include "ui/fonts.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstring>
#include <initializer_list>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#ifndef HUI_SOURCE_DIR
#define HUI_SOURCE_DIR "."
#endif

namespace
{

using hui::gfx::Align;
using hui::gfx::Font;
using hui::gfx::GlyphQuad;

// A face of its own for what the baked ones cannot show: one square glyph per
// code point (given in rising order), each `advance` wide at `pixel_size`.
std::string small_face(std::initializer_list<std::uint32_t> codepoints, float pixel_size,
                       float advance)
{
    namespace ff = hui::gfx::font_format;
    ff::Header header{};
    header.magic = ff::kMagic;
    header.version = ff::kVersion;
    header.atlas_width = 8;
    header.atlas_height = 8;
    header.pixel_size = pixel_size;
    header.sdf_range = 2.0f;
    header.ascent = pixel_size * 0.8f;
    header.descent = -pixel_size * 0.2f;
    header.glyph_count = static_cast<std::uint32_t>(codepoints.size());
    std::string data(reinterpret_cast<const char *>(&header), sizeof(header));
    for (const std::uint32_t codepoint : codepoints)
    {
        const ff::Glyph glyph{codepoint, 0, 0, 4, 4, 0.0f, -4.0f, advance};
        data.append(reinterpret_cast<const char *>(&glyph), sizeof(glyph));
    }
    data.append(64, '\x80');
    return data;
}

std::string utf8(std::uint32_t codepoint)
{
    const auto byte = [](std::uint32_t value) { return static_cast<char>(value); };
    if (codepoint < 0x80)
        return {byte(codepoint)};
    if (codepoint < 0x800)
        return {byte(0xc0u | (codepoint >> 6)), byte(0x80u | (codepoint & 0x3fu))};
    if (codepoint < 0x10000)
        return {byte(0xe0u | (codepoint >> 12)), byte(0x80u | ((codepoint >> 6) & 0x3fu)),
                byte(0x80u | (codepoint & 0x3fu))};
    return {byte(0xf0u | (codepoint >> 18)), byte(0x80u | ((codepoint >> 12) & 0x3fu)),
            byte(0x80u | ((codepoint >> 6) & 0x3fu)), byte(0x80u | (codepoint & 0x3fu))};
}

const Font &inter()
{
    static Font font = hui::testing::load_font("inter-semibold");
    return font;
}

TEST(Font, LoadsAsciiAndSymbols)
{
    const Font &font = inter();
    for (char c = ' '; c < 127; ++c)
        EXPECT_TRUE(font.has_glyph(static_cast<std::uint32_t>(c))) << c;
    EXPECT_TRUE(font.has_glyph(0x2022));
    EXPECT_GT(font.ascent(40), 30.0f);
    EXPECT_GT(font.descent(40), 5.0f);
    EXPECT_GT(font.line_height(40), font.ascent(40));
}

TEST(Font, RejectsCorruptData)
{
    Font font;
    EXPECT_FALSE(font.load("short"));
    std::string data;
    ASSERT_TRUE(hui::save::read_file(HUI_SOURCE_DIR "/assets/fonts/inter-regular.huifont", &data));
    EXPECT_FALSE(font.load(data.substr(0, data.size() - 1)));
    data[0] = 'X';
    EXPECT_FALSE(font.load(data));
}

TEST(Font, RejectsLettersOutOfOrder)
{
    Font font;
    EXPECT_TRUE(font.load(small_face({'a', 'b', 'c'}, 10.0f, 6.0f)));
    EXPECT_FALSE(font.load(small_face({'a', 'c', 'b'}, 10.0f, 6.0f)));
    EXPECT_EQ(font.error(), "glyphs out of order");
}

// Every face against its own file: each letter's width, each pair's kerning,
// and none for a pair the file does not have.
TEST(Font, HasTheWidthsAndPairsOfItsFile)
{
    namespace ff = hui::gfx::font_format;
    for (const char *name : {"inter-regular", "inter-semibold", "montserrat-medium",
                             "dejavu-sans-mono", "patrick-hand", "press-start-2p"})
    {
        SCOPED_TRACE(name);
        std::string data;
        ASSERT_TRUE(hui::save::read_file(
            std::string(HUI_SOURCE_DIR) + "/assets/fonts/" + name + ".huifont", &data));
        ff::Header header;
        std::memcpy(&header, data.data(), sizeof(header));
        std::vector<ff::Glyph> glyphs(header.glyph_count);
        std::memcpy(glyphs.data(), data.data() + sizeof(header), glyphs.size() * sizeof(ff::Glyph));
        std::vector<ff::Kern> kerns(header.kern_count);
        if (!kerns.empty())
            std::memcpy(kerns.data(),
                        data.data() + sizeof(header) + glyphs.size() * sizeof(ff::Glyph),
                        kerns.size() * sizeof(ff::Kern));
        const Font font = hui::testing::load_font(name);
        std::map<std::uint32_t, float> advances;
        int wrong = 0;
        for (const ff::Glyph &glyph : glyphs)
        {
            advances[glyph.codepoint] = glyph.advance;
            const float width = font.measure(utf8(glyph.codepoint), header.pixel_size);
            wrong += std::fabs(width - glyph.advance) > 0.01f ? 1 : 0;
        }
        EXPECT_EQ(wrong, 0) << "letters";
        std::set<std::pair<std::uint32_t, std::uint32_t>> paired;
        for (const ff::Kern &kern : kerns)
        {
            paired.insert({kern.first, kern.second});
            if (advances.count(kern.first) == 0 || advances.count(kern.second) == 0)
                continue;
            const float width =
                font.measure(utf8(kern.first) + utf8(kern.second), header.pixel_size);
            const float expected = advances[kern.first] + kern.amount + advances[kern.second];
            wrong += std::fabs(width - expected) > 0.01f ? 1 : 0;
        }
        EXPECT_EQ(wrong, 0) << "pairs";
        for (std::size_t i = 0; i < glyphs.size(); i += 3)
        {
            for (std::size_t j = 0; j < glyphs.size(); j += 7)
            {
                const std::uint32_t a = glyphs[i].codepoint, b = glyphs[j].codepoint;
                if (paired.count({a, b}) != 0)
                    continue;
                const float width = font.measure(utf8(a) + utf8(b), header.pixel_size);
                wrong += std::fabs(width - advances[a] - advances[b]) > 0.01f ? 1 : 0;
            }
        }
        EXPECT_EQ(wrong, 0) << "pairs it does not have";
    }
}

TEST(Font, MeasureScalesLinearlyAndKerns)
{
    const Font &font = inter();
    const float at20 = font.measure("Light Up", 20);
    const float at40 = font.measure("Light Up", 40);
    EXPECT_GT(at20, 0.0f);
    EXPECT_NEAR(at40, at20 * 2.0f, 0.01f);
    // stb_truetype only reads legacy/simple kerning; pairs never widen text.
    EXPECT_LE(font.measure("AV", 40), font.measure("A", 40) + font.measure("V", 40));
    EXPECT_FLOAT_EQ(font.measure("", 40), 0.0f);
}

TEST(Font, LayoutAlignsAndSkipsSpaces)
{
    const Font &font = inter();
    std::vector<GlyphQuad> quads;
    const float width = font.layout("A B", 100.0f, 50.0f, 32.0f, Align::left, quads);
    ASSERT_EQ(quads.size(), 2u);
    // Quads include the distance-field margin around each glyph.
    EXPECT_GE(quads[0].x0, 100.0f - font.sdf_range(32.0f) - 1.0f);
    EXPECT_LT(quads[0].x0, 100.0f);
    EXPECT_LT(quads[0].y0, 50.0f); // glyphs rise above the baseline
    EXPECT_GT(quads[1].x0, quads[0].x1 - 20.0f);
    for (const GlyphQuad &q : quads)
    {
        EXPECT_GE(q.u0, 0.0f);
        EXPECT_LE(q.u1, 1.0f);
        EXPECT_LT(q.u0, q.u1);
        EXPECT_LT(q.v0, q.v1);
    }
    std::vector<GlyphQuad> centred;
    font.layout("A B", 100.0f, 50.0f, 32.0f, Align::center, centred);
    EXPECT_NEAR(centred[0].x0, quads[0].x0 - width * 0.5f, 0.01f);
    std::vector<GlyphQuad> right;
    font.layout("A B", 100.0f, 50.0f, 32.0f, Align::right, right);
    EXPECT_NEAR(right[0].x0, quads[0].x0 - width, 0.01f);
}

TEST(Font, UnknownCharactersFallBackToQuestionMark)
{
    const Font &font = inter();
    EXPECT_FLOAT_EQ(font.measure("\xE2\x98\x83", 30), font.measure("?", 30)); // U+2603 snowman
    EXPECT_FLOAT_EQ(font.measure("\xFF", 30), font.measure("?", 30));         // invalid byte
}

// What a text looks like: where each glyph stands and which it is.
std::vector<std::array<float, 4>> drawn(const Font &font, const std::string &text,
                                        Align align = Align::left)
{
    std::vector<GlyphQuad> quads;
    font.layout(text, 0.0f, 0.0f, 30.0f, align, quads);
    std::vector<std::array<float, 4>> all;
    for (const GlyphQuad &quad : quads)
        all.push_back({quad.x0, quad.u0, quad.v0, static_cast<float>(quad.texture)});
    return all;
}

// A blank or a hyphen that keeps two words together, "Ⅱ" in one character,
// signs as wide as a Kanji: names have them, no face does, and each was a
// question mark.
TEST(Font, DrawsWhatReadsTheSameForWhatItLacks)
{
    struct Case
    {
        const char *text;
        const char *as;
    };
    static constexpr Case kCases[] = {
        {"Dusk\u00A0Harbour", "Dusk Harbour"},
        {"Co\u2011op \u2010 Low\u2012Tide", "Co-op - Low-Tide"},
        {"Tide Ⅱ, tide ⅳ", "Tide II, tide iv"},
        {"Ember：Ｒｕｎ！", "Ember:Run!"},
        {"Ember꞉ Run ∕ Walk", "Ember: Run / Walk"},
        {"Kiln\u200B Row\uFEFF\u2060", "Kiln Row"},
        {"Șoim Țară și țară", "Şoim Ţară şi ţară"},
        {"Ơ ơ Ư ư Ế ế Ỹ", "O o U u E e Y"},
        {"Іва їде", "Iва ïде"},
        {"Kiln™\uFE0F", "Kiln™"},
        {"Low★Tide", "Low*Tide"},
        {"Harbour\nRow\tBay", "Harbour Row Bay"},
    };
    const Font &font = inter();
    for (const Case &one : kCases)
    {
        for (const Align align : {Align::left, Align::center, Align::right})
            EXPECT_EQ(drawn(font, one.text, align), drawn(font, one.as, align)) << one.text;
        EXPECT_FLOAT_EQ(font.measure(one.text, 30, 2), font.measure(one.as, 30, 2)) << one.text;
    }
    // The pixel face has no T with a cedilla either.
    const Font pixel = hui::testing::load_font("press-start-2p");
    EXPECT_EQ(drawn(pixel, "Țară ț"), drawn(pixel, "Tară t"));
}

// A Mac writes the accents of a file's name as characters of their own. They
// were question marks behind their letters: "Cafe?".
TEST(Font, DrawsAnAccentOnTheLetterBeforeIt)
{
    struct Case
    {
        const char *text;
        const char *as;
    };
    static constexpr Case kCases[] = {
        {"Cafe\u0301 E\u0301lan", "Café Élan"},
        {"O\u030Bsze\u030A", "Ősze"}, // no "e" with a ring
        {"A\u030Angstro\u0308m, Dvor\u030Ca\u0301k", "Ångström, Dvořák"},
        {"и\u0306 Е\u0308", "й Ё"},
        {"e\u0302\u0301", "ê"}, // the second has no place on it
        {"S\u0326", "Ş"},
        {"\u0301Row", "Row"},
    };
    const Font &font = inter();
    for (const Case &one : kCases)
        EXPECT_EQ(drawn(font, one.text), drawn(font, one.as)) << one.text;
    // A face that has the letter, but not with its accent, draws the letter.
    Font plain;
    ASSERT_TRUE(plain.load(small_face({0x3A9}, 10.0f, 6.0f))) << plain.error();
    EXPECT_EQ(drawn(plain, "Ω\u0301").size(), 1u);
    // The Greek letters of the next few code points are none of them, and a
    // text may end in the middle of one.
    EXPECT_EQ(drawn(font, "a\u0377"), drawn(font, "a?"));
    EXPECT_EQ(drawn(font, "a\xCC"), drawn(font, "a?"));
    EXPECT_EQ(drawn(font, "a\xCCz"), drawn(font, "a?z"));
}

// Every look draws the letters that can_be_read (core/letters.hpp) says can be
// read, and no other: what a game is called is decided by that.
TEST(Font, EveryFaceDrawsWhatCanBeRead)
{
    std::map<std::string, Font> faces;
    for (const char *name : {"inter-regular", "inter-semibold", "montserrat-medium",
                             "dejavu-sans-mono", "patrick-hand", "press-start-2p"})
        faces[name] = hui::testing::load_font(name);
    hui::ui::Fonts fonts;
    fonts.regular = {&faces["inter-regular"], 1};
    fonts.semibold = {&faces["inter-semibold"], 2};
    EXPECT_FALSE(faces["montserrat-medium"].draws(0x3B4)) << "a Greek letter";
    EXPECT_FALSE(faces["patrick-hand"].draws(0x416)) << "a Russian one";
    hui::ui::lend_letters(fonts, &faces["montserrat-medium"], &faces["patrick-hand"]);
    for (const auto &[name, face] : faces)
    {
        std::string wrong;
        for (std::uint32_t c = 0x20; c < 0x10000; ++c)
        {
            // Not letters: a Greek dot, and three places that are free.
            const bool none = c == 0x387 || c == 0x38B || c == 0x38D || c == 0x3A2;
            if (none || (c >= 0xD800 && c < 0xE000) || !hui::is_letter(c) ||
                face.draws(c) == hui::can_be_read(utf8(c)))
                continue;
            wrong += utf8(c) + " ";
        }
        EXPECT_EQ(wrong, "") << name;
    }
    // From the face it was lent by, that of the same weight.
    std::vector<GlyphQuad> quads;
    faces["patrick-hand"].layout("aЖ", 0.0f, 0.0f, 30.0f, Align::left, quads);
    faces["montserrat-medium"].layout("aΔ", 0.0f, 0.0f, 30.0f, Align::left, quads);
    ASSERT_EQ(quads.size(), 4u);
    EXPECT_EQ(quads[0].texture, 0u);
    EXPECT_EQ(quads[1].texture, 1u);
    EXPECT_EQ(quads[2].texture, 0u);
    EXPECT_EQ(quads[3].texture, 0u) << "a delta it has, as a sign of its own";
}

TEST(Font, AsksItsFallbacksForWhatItLacks)
{
    Font font = inter(); // a copy: fallbacks belong to one font
    Font other;
    ASSERT_TRUE(other.load(small_face({0x4e16, 0x754c}, 16.0f, 16.0f))) << other.error();
    const std::string mixed = "A\xE4\xB8\x96"; // "A" and U+4E16
    EXPECT_FALSE(font.has_glyph(0x4e16));
    const float before = font.measure(mixed, 32);
    EXPECT_FLOAT_EQ(before, font.measure("A?", 32));

    font.add_fallback(&other, 7);
    EXPECT_TRUE(font.has_glyph(0x4e16));
    // The glyph keeps its own face's metrics: 16 wide at 16, so 32 at 32.
    EXPECT_NEAR(font.measure(mixed, 32), font.measure("A", 32) + 32.0f, 0.01f);
    std::vector<GlyphQuad> quads;
    font.layout(mixed, 0.0f, 0.0f, 32.0f, Align::left, quads);
    ASSERT_EQ(quads.size(), 2u);
    EXPECT_EQ(quads[0].texture, 0u);
    EXPECT_FLOAT_EQ(quads[0].range, font.sdf_range(32.0f));
    EXPECT_EQ(quads[1].texture, 7u);
    EXPECT_FLOAT_EQ(quads[1].range, other.sdf_range(32.0f));
    EXPECT_NEAR(quads[1].x1 - quads[1].x0, 8.0f, 0.01f); // 4 atlas pixels at twice the size
    // What no face has is still the font's own question mark.
    EXPECT_FLOAT_EQ(font.measure("\xE2\x98\x83", 30), inter().measure("?", 30));
    // A fallback is never asked for what the font has itself.
    EXPECT_FLOAT_EQ(font.measure("Light Up", 40), inter().measure("Light Up", 40));

    font.clear_fallbacks();
    EXPECT_FALSE(font.has_glyph(0x4e16));
    EXPECT_FLOAT_EQ(font.measure(mixed, 32), before);
}

TEST(Font, DecodesUtf8)
{
    std::size_t index = 0;
    const std::string text = "a\xC3\x97\xE2\x80\xA2";
    EXPECT_EQ(hui::gfx::next_codepoint(text, &index), 'a');
    EXPECT_EQ(hui::gfx::next_codepoint(text, &index), 0xD7u);
    EXPECT_EQ(hui::gfx::next_codepoint(text, &index), 0x2022u);
    EXPECT_EQ(index, text.size());
}

TEST(Font, WrapsAtWordsAndNewlines)
{
    const Font &font = inter();
    const auto lines =
        font.wrap("Connect all the islands with a network of bridges.\nNext", 30, 300);
    ASSERT_GE(lines.size(), 3u);
    for (const std::string &line : lines)
        EXPECT_LE(font.measure(line, 30), 300.0f + 1e-3f) << line;
    EXPECT_EQ(lines.back(), "Next");
}

// Japanese and Chinese write no spaces: a line ends between characters, but
// for those that may not begin or end one.
TEST(Font, WrapsJapaneseAndChineseBetweenCharacters)
{
    hui::ui::Faces faces;
    faces.regular = inter();
    faces.semibold = hui::testing::load_font("inter-semibold");
    faces.japanese = hui::testing::load_font("noto-sans-jp");
    faces.chinese = hui::testing::load_font("noto-sans-sc");
    hui::ui::Fonts fonts;
    fonts.regular = {&faces.regular, 1};
    fonts.semibold = {&faces.semibold, 2};
    hui::ui::lend_letters(fonts, &faces, {&faces.japanese, 7}, {&faces.chinese, 8}, "ja");
    const Font &font = faces.regular;
    using Lines = std::vector<std::string>;
    const float five = font.measure("星の庭の夜", 30) + 1.0f;
    EXPECT_EQ(font.wrap("星の庭の夜星の庭", 30, five), (Lines{"星の庭の夜", "星の庭"}));
    // No full stop, small Kana or long vowel begins a line, no bracket ends one.
    EXPECT_EQ(font.wrap("星の庭の夜。星の庭", 30, five), (Lines{"星の庭の", "夜。星の庭"}));
    EXPECT_EQ(font.wrap("星の庭「夜」", 30, font.measure("星の庭「", 30) + 1.0f),
              (Lines{"星の庭", "「夜」"}));
    EXPECT_EQ(font.wrap("これはカバー", 30, five), (Lines{"これはカ", "バー"}));
    EXPECT_EQ(font.wrap("ゲームへ×ボタン", 30, font.measure("ゲームへ×", 30) + 1.0f),
              (Lines{"ゲームへ", "×ボタン"}));
    // A Latin word among them stays whole, and its spaces are where they were.
    EXPECT_EQ(font.wrap("星のSteamGridDB", 30, font.measure("SteamGridDB", 30) + 1.0f),
              (Lines{"星の", "SteamGridDB"}));
    EXPECT_EQ(font.wrap("星 の庭", 30, 1000.0f), (Lines{"星 の庭"}));
    const std::string text = "在 ORION 中启动游戏：请先添加 SteamGridDB 密钥。设置 > 封面图";
    std::string all;
    for (const std::string &line : font.wrap(text, 30, 200.0f))
    {
        EXPECT_LE(font.measure(line, 30), 200.0f + 1e-2f) << line;
        all += line;
    }
    std::erase(all, ' ');
    std::string plain = text;
    std::erase(plain, ' ');
    EXPECT_EQ(all, plain) << "nothing is lost";
}

// They are baked from outlines of another kind than the other faces', which a
// baker that does not know them turns into shreds: a stroke is ink all along,
// and between two there is none.
TEST(Font, TheBakedChineseCharactersAreWhole)
{
    for (const char *name : {"noto-sans-jp", "noto-sans-sc"})
    {
        const Font font = hui::testing::load_font(name);
        // How far inside the ink a place of the character's box is, 0 to 255.
        const auto ink = [&font](const char *character, float x, float y)
        {
            std::vector<GlyphQuad> quads;
            font.layout(character, 0.0f, 0.0f, 32.0f, Align::left, quads);
            const GlyphQuad &q = quads.at(0);
            const float u = (q.u0 + (q.u1 - q.u0) * x) * static_cast<float>(font.atlas_width());
            const float v = (q.v0 + (q.v1 - q.v0) * y) * static_cast<float>(font.atlas_height());
            return static_cast<int>(font.atlas()[static_cast<std::size_t>(v) * font.atlas_width() +
                                                 static_cast<std::size_t>(u)]);
        };
        for (const float x : {0.2f, 0.35f, 0.5f, 0.65f, 0.8f})
        {
            EXPECT_GT(ink("一", x, 0.5f), 128) << name << " " << x;
            EXPECT_LT(ink("二", x, 0.5f), 128) << name << " " << x;
        }
        EXPECT_LT(ink("口", 0.5f, 0.5f), 128) << name;
        EXPECT_LT(ink("の", 0.02f, 0.02f), 128) << name;
        EXPECT_GT(ink("●", 0.5f, 0.5f), 128) << name;
    }
}

// Many characters are in both faces: the language says whose are drawn.
TEST(Font, ChineseCharactersAreThoseOfTheLanguage)
{
    hui::ui::Faces faces;
    faces.regular = inter();
    faces.semibold = hui::testing::load_font("inter-semibold");
    faces.japanese = hui::testing::load_font("noto-sans-jp");
    faces.chinese = hui::testing::load_font("noto-sans-sc");
    hui::ui::Fonts fonts;
    fonts.regular = {&faces.regular, 1};
    fonts.semibold = {&faces.semibold, 2};
    for (const auto &[code, first] : {std::pair{"ja", 7u}, {"en", 7u}, {"zh-Hans", 8u}, {"ja", 7u}})
    {
        hui::ui::lend_letters(fonts, &faces, {&faces.japanese, 7}, {&faces.chinese, 8}, code);
        std::vector<GlyphQuad> quads;
        // One of both, one of simplified Chinese alone, one of Japanese alone.
        faces.regular.layout("直戏ぉ", 0.0f, 0.0f, 30.0f, Align::left, quads);
        ASSERT_EQ(quads.size(), 3u);
        EXPECT_EQ(quads[0].texture, first) << code;
        EXPECT_EQ(quads[1].texture, 8u) << code;
    }
    // Beside the bitmap face, which is set small, they are larger.
    EXPECT_FLOAT_EQ(faces.pixel.measure("星の庭", 20), faces.regular.measure("星の庭", 28));
    std::vector<GlyphQuad> beside;
    std::vector<GlyphQuad> body;
    faces.pixel.layout("庭", 0.0f, 0.0f, 20.0f, Align::left, beside);
    faces.regular.layout("庭", 0.0f, 0.0f, 28.0f, Align::left, body);
    ASSERT_EQ(beside.size(), 1u);
    ASSERT_EQ(body.size(), 1u);
    EXPECT_FLOAT_EQ(beside[0].x1, body[0].x1);
    EXPECT_FLOAT_EQ(beside[0].range, body[0].range);
    // Names of games in traditional Chinese are drawn as well.
    EXPECT_TRUE(faces.regular.draws(U'戲'));
    EXPECT_TRUE(faces.regular.draws(U'龍'));
    // With the atlas given back to the system, all of it is as it was.
    const float before = faces.regular.measure("星の庭", 30);
    faces.japanese.drop_atlas();
    EXPECT_FLOAT_EQ(faces.regular.measure("星の庭", 30), before);
}

TEST(Font, KeepsAShortGroupInBracketsOnOneLine)
{
    const Font &font = inter();
    using Lines = std::vector<std::string>;
    const float wide = font.measure("Quiet Bay (Disc", 30) + 1.0f;
    EXPECT_EQ(font.wrap("Quiet Bay (Disc 2)", 30, wide), (Lines{"Quiet Bay", "(Disc 2)"}));
    EXPECT_EQ(font.wrap("Quiet Bay (Disc\n2)", 30, wide), (Lines{"Quiet Bay (Disc", "2)"}));
    // Where no line has room for it, it breaks at its space.
    const float narrow = font.measure("(Disc", 30) + 1.0f;
    EXPECT_EQ(font.wrap("Bay (Disc 2)", 30, narrow), (Lines{"Bay", "(Disc", "2)"}));

    // Where such a group ends: with what stands right behind it, and only if
    // it is a short one that begins there.
    using hui::gfx::group_end;
    const std::string_view text = "a (Disc 2)? (Disc 1 of 12) (as in the first one) (b";
    EXPECT_EQ(group_end(text, 0), 0u);
    EXPECT_EQ(group_end(text, 2), 11u);
    EXPECT_EQ(group_end(text, 12), 26u);
    EXPECT_EQ(group_end(text, 27), 27u);
    EXPECT_EQ(group_end(text, 49), 49u);
    EXPECT_EQ(group_end(text, text.size()), text.size());
    EXPECT_EQ(group_end("[!]", 0), 3u);
    EXPECT_EQ(group_end("(a\nb)", 0), 0u);
}

TEST(Font, BreaksAWordWiderThanTheLine)
{
    const Font &font = inter();
    const std::string address = "https://example.org/a/very/long/address/without/any/space";
    const auto lines = font.wrap("See " + address + " now", 30, 300);
    ASSERT_GE(lines.size(), 3u);
    EXPECT_EQ(lines.front(), "See");
    std::string joined;
    for (const std::string &line : lines)
    {
        EXPECT_LE(font.measure(line, 30), 300.0f + 1e-3f) << line;
        for (const char c : line)
        {
            if (c != ' ')
                joined += c;
        }
    }
    // Nothing is lost or repeated where the word was cut.
    EXPECT_EQ(joined, "See" + address + "now");
    // A code point wider than the line still gets a line: the text is never dropped.
    const auto narrow = font.wrap("Wide", 30, 1.0f);
    ASSERT_EQ(narrow.size(), 4u);
    EXPECT_EQ(narrow.front(), "W");
    EXPECT_EQ(narrow.back(), "e");
}

} // namespace
