// ORION Media Center - Tests: names as they are looked for, and the order they are listed in.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/letters.hpp"

#include "core/save_file.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace
{

using hui::can_be_read;
using hui::is_letter;
using hui::look_alike;
using hui::name_to_show;
using hui::next_codepoint;
using hui::plain_name;
using hui::with_accent;

// A player can search for any of these on the on-screen keyboard, which has
// the letters and signs of ASCII and no other.
TEST(Letters, ANameIsPlainAsTheKeyboardTypesIt)
{
    struct Case
    {
        const char *name;
        const char *typed;
    };
    static constexpr Case kCases[] = {
        {"Moon Garden 2: The Bloom!", "moon garden 2: the bloom!"},
        {"Élan Café", "elan cafe"},
        {"E\u0301lan Cafe\u0301", "elan cafe"}, // the accents on their own, as a Mac writes them
        {"Ægir & Þóra: Ødeland", "aegir & thora: odeland"},
        {"STRASSE, Straße", "strasse, strasse"},
        {"Œuvre Ĳsselmeer Łódź Žižkov Őrség Ţară Țară", "oeuvre ijsselmeer lodz zizkov orseg "
                                                        "tara tara"},
        {"İstanbul ışık", "istanbul isik"},
        {"Phở Sài Gòn Đường", "pho sai gon duong"},
        {"Lantern™ Row® ©", "lantern row "},
        {"Ember’s “Run” – Part…", "ember's \"run\" - part..."},
        {"Dusk\u00A0Harbour\u200B", "dusk harbour"},
        {"Tide³ × Tide", "tide3 x tide"},
        {"Ember꞉ ‹Run› ∕ Walk™\uFE0F", "ember: 'run' / walk"},
        {"ＴＩＤＥ　９（ＨＤ）", "tide 9(hd)"},
        {"潮 Ⅶ ⅻ", "潮 vii xii"},
        {"ВОДА Ёж вода", "вода ёж вода"},
        // Those of Russian with an accent are letters of their own, and the
        // same however they are written.
        {"Снежныи\u0306 Е\u0308ж", "снежный ёж"},
        {"ΘΑ\u0301ΛΑΣΣΑ", "θΆλασσα"},
        {"ΘΆΛΑΣΣΑ", "θΆλασσα"}, // its accented capitals stay: no keyboard here types Greek
        {"星の庭 ★", "星の庭 ★"},
        {"", ""},
    };
    for (const Case &one : kCases)
        EXPECT_EQ(plain_name(one.name), one.typed) << one.name;
    // Bytes that are no UTF-8 are left, and nothing is read past the end.
    EXPECT_EQ(plain_name("Caf\xe9 X"), "caf\xe9 x");
    EXPECT_EQ(plain_name("Caf\xc3"), "caf\xc3");
    EXPECT_EQ(plain_name("Caf\xe2\x84"), "caf\xe2\x84");
}

// A character of one byte, of two, three and four, there and back.
TEST(Letters, ACharacterIsWrittenAsItIsRead)
{
    std::string text;
    const std::vector<std::uint32_t> characters = {'A',    0x7F,   0x80,    0xE9,    0x7FF,   0x800,
                                                   0x2161, 0xFFFD, 0x10000, 0x1F600, 0x10FFFF};
    for (const std::uint32_t c : characters)
        hui::append_codepoint(&text, c);
    EXPECT_EQ(text.size(), 2u + 3 * 2 + 3 * 3 + 3 * 4);
    std::size_t at = 0;
    for (const std::uint32_t c : characters)
        EXPECT_EQ(next_codepoint(text, &at), c);
    EXPECT_EQ(at, text.size());
}

TEST(Letters, AnAccentGoesOnItsLetter)
{
    EXPECT_EQ(with_accent('e', 0x301), 0xE9u);
    EXPECT_EQ(with_accent('E', 0x301), 0xC9u);
    EXPECT_EQ(with_accent('o', 0x30B), 0x151u);
    EXPECT_EQ(with_accent('S', 0x326), 0x218u);
    EXPECT_EQ(with_accent('S', 0x327), 0x15Eu);
    EXPECT_EQ(with_accent(0x415, 0x308), 0x401u); // a Russian capital
    EXPECT_EQ(with_accent(0x3B1, 0x301), 0x3ACu); // a Greek letter
    EXPECT_EQ(with_accent('q', 0x301), 0u);
    EXPECT_EQ(with_accent('e', 0x310), 0u); // an accent no European letter has
    EXPECT_EQ(with_accent('e', 'e'), 0u);
    EXPECT_EQ(with_accent(0, 0x301), 0u);
}

// What a face without a character draws for it.
TEST(Letters, ACharacterHasAPlainerLook)
{
    struct Case
    {
        std::uint32_t character;
        const char *drawn;
    };
    static constexpr Case kCases[] = {
        {0xA0, " "},    {0x2011, "-"},   {0x2003, " "}, {0x3000, " "}, {0x2032, "'"},
        {0x2215, "/"},  {0xA789, ":"},   {0x301C, "~"}, {0x2605, "*"}, {0x2161, "II"},
        {0x2173, "iv"}, {0x216B, "XII"}, {0xFF1A, ":"}, {0xFF21, "A"}, {0xFF42, "b"},
        {0x218, "Ş"},   {0x219, "ş"},    {0x162, "T"},  {0x163, "t"},  {0x149, "n"},
        {0x1A0, "O"},   {0x1A1, "o"},    {0x1AF, "U"},  {0x1B0, "u"},  {0x1EBE, "E"},
        {0x1EBF, "e"},  {0x1EF8, "Y"},   {0x1EF9, "y"}, {0x139, "L"},  {0x13A, "l"},
        {0x178, "Y"},   {0xFF, "y"},     {0x17D, "Z"},  {0x17E, "z"},  {0x130, "I"},
        {0x131, "i"},   {0x406, "I"},    {0x457, "ï"},  {0x404, "Е"},  {0x491, "г"},
        {'\n', " "},    {'\t', " "},     {0x01, ""},    {0x7F, ""},    {0x85, ""},
        {0x200B, ""},   {0x301, ""},     {0xFE0F, ""},  {0xFEFF, ""},
    };
    for (const Case &one : kCases)
        EXPECT_EQ(look_alike(one.character), one.drawn) << std::hex << one.character;
    // Letters that nothing at hand looks like, pictures, and what needs none.
    for (const std::uint32_t c : {0x661Fu, 0x306Eu, 0xBCC4u, 0x5D0u, 0x402u, 0x2603u, 0x1F600u,
                                  0xFFFDu, 0x216Cu, 0x217Cu, 0u + 'a', 0u + '?'})
        EXPECT_EQ(look_alike(c), std::nullopt) << std::hex << c;
}

TEST(Letters, ANameCanBeReadWhereTheFacesHaveItsLetters)
{
    for (const char *name :
         {"Moon Garden 2", "Őrség", "Маяк и ёлка", "Φάρος", "Іва їде", "Phở Sài Gòn", "Cafe\u0301",
          "Ｔｉｄｅ Ⅱ", "Low ★ Tide ♥", "Kiln™", "", "..."})
        EXPECT_TRUE(can_be_read(name)) << name;
    // The last is no UTF-8: its letter with an accent is a byte of its own.
    for (const char *name :
         {"星の庭", "Star 庭", "별의 정원", "כוכב", "نجمة", "ดาว", "Caf\xE9 Row"})
        EXPECT_FALSE(can_be_read(name)) << name;
}

// On a console that speaks Japanese or Chinese such names are read, and a
// game's own comes before its English one.
TEST(Letters, AConsoleInJapaneseOrChineseReadsThoseNames)
{
    hui::read_east_asian(true);
    for (const char *name :
         {"星の庭", "Star 庭", "佐々木のカフェ", "ﾓﾁ", "星之花园", "Moon Garden"})
        EXPECT_TRUE(can_be_read(name)) << name;
    EXPECT_FALSE(can_be_read("별의 정원"));
    EXPECT_FALSE(can_be_read("Caf\xE9 Row"));
    EXPECT_EQ(name_to_show({"星の庭", "Star Garden"}), "星の庭");
    hui::read_east_asian(false);
    EXPECT_EQ(name_to_show({"星の庭", "Star Garden"}), "Star Garden");
}

TEST(Letters, TheFirstNameThatCanBeReadIsShown)
{
    EXPECT_EQ(name_to_show({"星の庭", "", "Star Garden", "Sterngarten"}), "Star Garden");
    EXPECT_EQ(name_to_show({"Sterngarten", "Star Garden"}), "Sterngarten");
    EXPECT_EQ(name_to_show({"Caf\xE9 Row", "Cafe Row"}), "Cafe Row");
    EXPECT_EQ(name_to_show({"", "星の庭", "별의 정원"}), "星の庭") << "none can";
    EXPECT_EQ(name_to_show({"", ""}), "");
}

// Every letter of the languages ORION comes in can be searched for, but for
// Japanese and Chinese: its keyboard has none of theirs.
TEST(Letters, EveryLetterOfOrionsLanguagesIsTyped)
{
    std::size_t seen = 0;
    for (const char *code : {"de", "es", "hu", "pt-BR", "sv"})
    {
        std::string text;
        ASSERT_TRUE(hui::save::read_file(
            std::string(HUI_SOURCE_DIR) + "/assets/lang/" + code + ".lang", &text));
        for (std::size_t at = 0; at < text.size();)
        {
            const std::size_t start = at;
            const std::uint32_t c = next_codepoint(text, &at);
            if (c < 0x80 || !is_letter(c))
                continue;
            ++seen;
            const std::string letter = text.substr(start, at - start);
            const std::string typed = plain_name(letter);
            EXPECT_TRUE(!typed.empty() && std::all_of(typed.begin(), typed.end(), [](char sign)
                                                      { return sign >= 'a' && sign <= 'z'; }))
                << code << ": " << letter;
        }
    }
    EXPECT_GT(seen, 5000u);
}

// Capitals, accents and the marks of a trade change nothing about where a
// name stands, and two names that are typed alike have one order too.
TEST(Letters, NamesHaveOneOrder)
{
    std::vector<std::string> names = {"Zephyr", "élan",  "fable", "Émile",  "Fable",
                                      "ember",  "Elan™", "Ödön",  "Orrery", "zenith"};
    const std::vector<std::string> ordered = {"Elan™", "élan", "ember",  "Émile",  "Fable",
                                              "fable", "Ödön", "Orrery", "zenith", "Zephyr"};
    hui::sort_names(&names);
    EXPECT_EQ(names, ordered);
    for (std::size_t i = 0; i < ordered.size(); ++i)
    {
        for (std::size_t j = 0; j < ordered.size(); ++j)
            EXPECT_EQ(hui::name_before(ordered[i], ordered[j]), i < j)
                << ordered[i] << ", " << ordered[j];
    }
}

} // namespace
