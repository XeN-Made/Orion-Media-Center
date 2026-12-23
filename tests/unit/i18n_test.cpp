// ORION Media Center - Tests: translations, and the languages ORION ships.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/i18n.hpp"
#include "core/save_file.hpp"
#include "font_loader.hpp"
#include "orion/languages.hpp"
#include "orion/playtime.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#ifndef HUI_SOURCE_DIR
#define HUI_SOURCE_DIR "."
#endif

namespace hui
{
namespace
{

// Every test leaves the text in English, whatever it switched to.
struct I18n : ::testing::Test
{
    ~I18n() override
    {
        i18n::use(nullptr);
    }
};

TEST_F(I18n, ReadsALanguageFile)
{
    i18n::Language language;
    std::string error;
    ASSERT_TRUE(i18n::parse_language("# a comment\n"
                                     "code = es\n"
                                     "name = Español\n"
                                     "\"Settings\" = \"Ajustes\"\n"
                                     "\"Say \\\"hi\\\"\\nto {0}\" = \"Di \\\"hola\\\"\\na {0}\"\n"
                                     "\"Untranslated\" = \"\"\n",
                                     &language, &error))
        << error;
    EXPECT_EQ(language.code, "es");
    EXPECT_EQ(language.name, "Español");
    EXPECT_EQ(language.strings.at("Settings"), "Ajustes");
    EXPECT_EQ(language.strings.at("Say \"hi\"\nto {0}"), "Di \"hola\"\na {0}");
    EXPECT_EQ(language.strings.count("Untranslated"), 0u); // empty stays English

    EXPECT_FALSE(i18n::parse_language("name = No code\n", &language, &error));
    EXPECT_FALSE(i18n::parse_language("code = es\n\"Open = \"x\"\n", &language, &error));
    EXPECT_NE(error.find("line 2"), std::string::npos) << error;
}

TEST_F(I18n, TranslatesFillsAndCounts)
{
    EXPECT_EQ(i18n::tr("Settings"), "Settings");
    EXPECT_EQ(i18n::trf("Renamed to {0}", {"Zed"}), "Renamed to Zed");
    EXPECT_EQ(i18n::plural(1, "{0} game", "{0} games"), "1 game");
    EXPECT_EQ(i18n::plural(3, "{0} game", "{0} games"), "3 games");

    i18n::Language language;
    language.code = "xx";
    language.strings["Settings"] = "Ajustes";
    language.strings["{0} of {1}"] = "{1}: {0}"; // the order may change
    language.strings["{0} games"] = "{0} juegos";
    i18n::use(&language);
    EXPECT_EQ(i18n::tr("Settings"), "Ajustes");
    EXPECT_EQ(i18n::tr("Not in the file"), "Not in the file");
    EXPECT_EQ(i18n::trf("{0} of {1}", {"3", "9"}), "9: 3");
    EXPECT_EQ(i18n::plural(2, "{0} game", "{0} games"), "2 juegos");
    EXPECT_EQ(i18n::fill("{0} and {2}", {"a"}), "a and {2}");
}

TEST_F(I18n, PicksTheConsolesLanguageOrTheChosenOne)
{
    orion::LanguageLibrary languages;
    languages.load(std::string(HUI_SOURCE_DIR) + "/assets/lang", "");
    EXPECT_TRUE(languages.problems().empty());
    ASSERT_NE(languages.pick("es", ""), nullptr);
    EXPECT_EQ(languages.pick("es", "")->name, "Español");
    ASSERT_NE(languages.pick("", "pt-BR"), nullptr);
    EXPECT_EQ(languages.pick("", "pt")->code, "pt-BR"); // its family
    EXPECT_EQ(languages.pick("", "en-US"), nullptr);
    EXPECT_EQ(languages.pick("en", "es"), nullptr); // English chosen over the console's

    const std::vector<orion::LanguageChoice> choices = languages.choices("es");
    ASSERT_GE(choices.size(), 4u);
    EXPECT_EQ(choices[0].code, "");
    EXPECT_EQ(choices[1].name, "English");
}

TEST_F(I18n, TheBuiltInLanguagesCoverTheTemplate)
{
    // docs/lang/template.lang lists every text (tools/gen-lang.py --check
    // keeps it current); each shipped language translates all of it.
    std::string text;
    ASSERT_TRUE(
        save::read_file(std::string(HUI_SOURCE_DIR) + "/docs/lang/template.lang", &text, 1u << 20));
    i18n::Language keys;
    std::string error;
    // The template's translations are empty, so read its keys line by line.
    std::vector<std::string> english;
    std::size_t start = 0;
    while (start < text.size())
    {
        std::size_t end = text.find('\n', start);
        end = end == std::string::npos ? text.size() : end;
        std::string line = text.substr(start, end - start);
        start = end + 1;
        if (line.empty() || line[0] != '"')
            continue;
        const std::size_t equals = line.rfind(" = \"\"");
        ASSERT_NE(equals, std::string::npos) << line;
        line.replace(equals, std::string::npos, " = \"x\"");
        ASSERT_TRUE(i18n::parse_language("code = t\n" + line + "\n", &keys, &error)) << error;
        english.push_back(keys.strings.begin()->first);
    }
    ASSERT_GT(english.size(), 400u);

    orion::LanguageLibrary languages;
    languages.load(std::string(HUI_SOURCE_DIR) + "/assets/lang", "");
    for (const char *code : {"es", "pt-BR"})
    {
        const i18n::Language *language = languages.pick(code, "");
        ASSERT_NE(language, nullptr) << code;
        for (const std::string &key : english)
            EXPECT_EQ(language->strings.count(key), 1u) << code << ": " << key;
    }
}

// Every letter of every language ORION ships is in every face a theme can set
// it in. The Pixel, Sketch and mono faces were once baked with ASCII alone,
// and German in the Pixel theme read "L?schen".
TEST_F(I18n, EveryFaceHasTheLettersOfEveryLanguage)
{
    orion::LanguageLibrary languages;
    languages.load(std::string(HUI_SOURCE_DIR) + "/assets/lang", "");
    ASSERT_TRUE(languages.problems().empty());
    // The code points of a text: the files are checked UTF-8 when they are
    // read, so the lead byte says how many follow.
    std::set<std::uint32_t> letters;
    const auto collect = [&letters](const std::string &text)
    {
        for (std::size_t i = 0; i < text.size();)
        {
            const auto lead = static_cast<unsigned char>(text[i]);
            const int more = lead >= 0xf0 ? 3 : lead >= 0xe0 ? 2 : lead >= 0xc0 ? 1 : 0;
            std::uint32_t letter = more == 3   ? lead & 0x07u
                                   : more == 2 ? lead & 0x0fu
                                   : more == 1 ? lead & 0x1fu
                                               : lead;
            for (int k = 1; k <= more && i + static_cast<std::size_t>(k) < text.size(); ++k)
                letter = (letter << 6) | (static_cast<unsigned char>(text[i + k]) & 0x3fu);
            if (letter >= 0x20)
                letters.insert(letter);
            i += static_cast<std::size_t>(more) + 1;
        }
    };
    int spoken = 0;
    for (const orion::LanguageChoice &choice : languages.choices(""))
    {
        collect(choice.name);
        const i18n::Language *language = languages.pick(choice.code, "");
        if (language == nullptr)
            continue; // the console's own, and English
        ++spoken;
        // The English is a text too: it is what an untranslated line shows.
        for (const auto &[english, translated] : language->strings)
        {
            collect(english);
            collect(translated);
        }
    }
    ASSERT_GE(spoken, 5);
    ASSERT_GT(letters.size(), 100u);
    ASSERT_EQ(letters.count(0x00f6), 1u); // the "ö" of "Löschen"
    ASSERT_EQ(letters.count(0x0151), 1u); // the Hungarian "ő"

    for (const char *face : {"inter-regular", "inter-semibold", "montserrat-medium",
                             "dejavu-sans-mono", "press-start-2p", "patrick-hand"})
    {
        const gfx::Font font = testing::load_font(face);
        std::string missing;
        for (const std::uint32_t letter : letters)
        {
            if (font.has_glyph(letter))
                continue;
            char code[16];
            std::snprintf(code, sizeof code, "U+%04X ", static_cast<unsigned>(letter));
            missing += code;
        }
        EXPECT_EQ(missing, "") << face << " draws these as \"?\"";
    }
}

TEST_F(I18n, PlayTimesReadInTheLanguage)
{
    orion::LanguageLibrary languages;
    languages.load(std::string(HUI_SOURCE_DIR) + "/assets/lang", "");
    i18n::use(languages.pick("es", ""));
    EXPECT_EQ(orion::play_time_text(2 * 3600 + 5 * 60), "2 h 5 min");
    EXPECT_EQ(orion::ago_text(0, 3 * 86400), "hace 3 días");
    i18n::use(nullptr);
    EXPECT_EQ(orion::ago_text(0, 86400), "yesterday");
}

} // namespace
} // namespace hui
