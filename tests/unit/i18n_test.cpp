// ORION Media Center - Tests: translations, and the languages ORION ships.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/i18n.hpp"
#include "core/letters.hpp"
#include "core/save_file.hpp"
#include "font_loader.hpp"
#include "orion/languages.hpp"
#include "orion/playtime.hpp"
#include "orion/romm.hpp"

#include <gtest/gtest.h>

#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <set>
#include <string>
#include <utility>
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

    // In a language of the caller's own, whichever is in use.
    i18n::Language other;
    other.code = "yy";
    other.strings["Settings"] = "Indstillinger";
    EXPECT_EQ(i18n::tr_in(&other, "Settings"), "Indstillinger");
    EXPECT_EQ(i18n::tr_in(&other, "Not in the file"), "Not in the file");
    EXPECT_EQ(i18n::tr_in(nullptr, "Settings"), "Settings");
    EXPECT_EQ(i18n::tr("Settings"), "Ajustes");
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

    // The others by their names, a player's own among them.
    const std::string own = ::testing::TempDir() + "orion-own-languages";
    ASSERT_TRUE(save::ensure_directory(own));
    ASSERT_TRUE(save::write_atomic(own + "/cs.lang", "code = cs\nname = Čeština\n"
                                                     "\"Settings\" = \"Nastavení\"\n")
                    .empty());
    languages.load(std::string(HUI_SOURCE_DIR) + "/assets/lang", own);
    EXPECT_TRUE(languages.problems().empty());
    std::vector<std::string> names;
    for (const orion::LanguageChoice &choice : languages.choices("es"))
        names.push_back(choice.name);
    ASSERT_GE(names.size(), 3u);
    EXPECT_EQ(std::vector<std::string>(names.begin() + 2, names.end()),
              (std::vector<std::string>{"Čeština", "Deutsch", "Español", "Magyar",
                                        "Português (Brasil)", "Svenska", "日本語", "简体中文"}));
    std::filesystem::remove_all(own);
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
    for (const char *code : {"es", "pt-BR", "ja", "zh-Hans"})
    {
        const i18n::Language *language = languages.pick(code, "");
        ASSERT_NE(language, nullptr) << code;
        for (const std::string &key : english)
            EXPECT_EQ(language->strings.count(key), 1u) << code << ": " << key;
    }
}

// Without the face that draws all of its characters, a menu in Japanese or
// Chinese would be half question marks: it is neither spoken nor offered then.
TEST_F(I18n, ALanguageWithoutItsCharactersIsNotSpoken)
{
    orion::LanguageLibrary languages;
    languages.load(std::string(HUI_SOURCE_DIR) + "/assets/lang", "");
    const std::size_t offered = languages.choices("ja").size();
    for (const bool japanese : {false, true})
    {
        for (const bool chinese : {false, true})
        {
            draw_east_asian(japanese, chinese);
            for (const char *code : {"ja", "ja-JP", "zh-Hans", "zh-Hant"})
            {
                const bool there = code[0] == 'j' ? japanese : chinese;
                EXPECT_EQ(languages.pick(code, "") != nullptr, there) << code;
                EXPECT_EQ(languages.pick("", code) != nullptr, there) << code;
            }
            EXPECT_EQ(languages.pick("de", "ja")->code, "de");
            EXPECT_EQ(languages.choices("ja").size(),
                      offered - (japanese ? 0u : 1u) - (chinese ? 0u : 1u));
        }
    }
    EXPECT_NE(languages.pick("ja", ""), nullptr); // both are there again
}

// A note that sends the player to Activity calls it what the page is called:
// three Hungarian ones had another word for it.
TEST_F(I18n, ANoteNamesActivityAsThePageDoes)
{
    orion::LanguageLibrary languages;
    languages.load(std::string(HUI_SOURCE_DIR) + "/assets/lang", "");
    for (const char *code : {"de", "es", "hu", "pt-BR", "sv", "ja", "zh-Hans"})
    {
        const i18n::Language *language = languages.pick(code, "");
        ASSERT_NE(language, nullptr) << code;
        const bool east_asian = std::string_view(i18n::full_stop_in(language)) != ".";
        const std::string page =
            language->strings.at("Activity") + (east_asian ? "（L3）" : " (L3)");
        int notes = 0;
        for (const auto &[english, text] : language->strings)
        {
            if (english.find("Activity (L3)") == std::string::npos)
                continue;
            ++notes;
            EXPECT_NE(text.find(page), std::string::npos) << code << ": " << text;
        }
        EXPECT_GE(notes, 4) << code;
    }
}

// A button has one name in a language. Cross was "Cruz" and "Equis" in the
// Spanish texts and "X", "Xis" and "Cruz" in the Portuguese ones: a player who
// knows the one looks for the other.
TEST_F(I18n, AButtonHasOneNameInEachLanguage)
{
    using Names = std::vector<std::pair<std::string, std::string>>;
    const std::vector<std::pair<std::string, Names>> spoken = {
        {"de",
         {{"Cross", "Kreuz"},
          {"Circle", "Kreis"},
          {"Square", "Quadrat"},
          {"Triangle", "Dreieck"},
          {"Options", "Optionen"}}},
        {"es",
         {{"Cross", "Cruz"},
          {"Circle", "Círculo"},
          {"Square", "Cuadrado"},
          {"Triangle", "Triángulo"},
          {"Options", "Options"}}},
        {"hu",
         {{"Cross", "Kereszt"},
          {"Circle", "Kör"},
          {"Square", "Négyzet"},
          {"Triangle", "Háromszög"},
          {"Options", "Options"}}},
        {"pt-BR",
         {{"Cross", "X"},
          {"Circle", "Círculo"},
          {"Square", "Quadrado"},
          {"Triangle", "Triângulo"},
          {"Options", "Options"}}},
        {"sv",
         {{"Cross", "Kryss"},
          {"Circle", "Cirkel"},
          {"Square", "Fyrkant"},
          {"Triangle", "Triangel"},
          {"Options", "Alternativ"}}},
    };
    // A word of the text begins with the name, however it goes on ("Keresztet");
    // one of a single letter is all of its word. Small letters are as good.
    const auto has = [](std::string text, std::string name)
    {
        const auto letter = [](char c)
        { return std::isalnum(static_cast<unsigned char>(c)) != 0 || (c & 0x80) != 0; };
        for (std::string *one : {&text, &name})
        {
            for (char &c : *one)
                c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
        }
        for (std::size_t at = text.find(name); at != std::string::npos;
             at = text.find(name, at + 1))
        {
            const std::size_t end = at + name.size();
            if ((at == 0 || !letter(text[at - 1])) &&
                (name.size() > 1 || end == text.size() || !letter(text[end])))
                return true;
        }
        return false;
    };
    orion::LanguageLibrary languages;
    languages.load(std::string(HUI_SOURCE_DIR) + "/assets/lang", "");
    for (const auto &[code, names] : spoken)
    {
        const i18n::Language *language = languages.pick(code, "");
        ASSERT_NE(language, nullptr) << code;
        int texts = 0;
        for (const auto &[english, text] : language->strings)
        {
            // The shape of a cover, not the button.
            if (english.starts_with("Square for ") || english.starts_with("Square suits "))
                continue;
            for (const auto &[button, name] : names)
            {
                if (!has(english, button))
                    continue;
                ++texts;
                EXPECT_TRUE(has(text, name)) << code << ", " << button << ": " << text;
            }
        }
        EXPECT_GE(texts, 30) << code;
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

    const gfx::Font japanese = testing::load_font("noto-sans-jp");
    const gfx::Font chinese = testing::load_font("noto-sans-sc");
    for (const char *face : {"inter-regular", "inter-semibold", "montserrat-medium",
                             "dejavu-sans-mono", "press-start-2p", "patrick-hand"})
    {
        gfx::Font font = testing::load_font(face);
        // Every face borrows those of Japanese and Chinese (ui::lend_letters).
        font.add_fallback(&japanese, 7);
        font.add_fallback(&chinese, 8);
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

// A sentence around two counts takes each in its own number, in the
// language too: the nouns are translated with their counts, not in the
// sentence, where "on 1 systems" could not be put right.
TEST_F(I18n, ASyncsLineReadsInEachLanguage)
{
    orion::LanguageLibrary languages;
    languages.load(std::string(HUI_SOURCE_DIR) + "/assets/lang", "");
    orion::RommSync::Progress one;
    one.listed = true;
    one.games = 1;
    one.platforms = 1;
    one.saves = 1;
    orion::RommSync::Progress many = one;
    many.games = 120;
    many.platforms = 3;
    many.saves = 4;
    const auto reads = [&](const char *code, const char *single, const char *several)
    {
        i18n::use(languages.pick(code, ""));
        EXPECT_EQ(orion::romm_result_text(one), single) << code;
        EXPECT_EQ(orion::romm_result_text(many), several) << code;
    };
    reads("de", "Letzter Abgleich: 1 Spiel auf 1 System, 1 Spielstand",
          "Letzter Abgleich: 120 Spiele auf 3 Systemen, 4 Spielstände");
    reads("es", "Última sincronización: 1 juego en 1 sistema, 1 partida",
          "Última sincronización: 120 juegos en 3 sistemas, 4 partidas");
    reads("hu", "Utolsó szinkronizálás: 1 játék 1 rendszeren, 1 mentés",
          "Utolsó szinkronizálás: 120 játék 3 rendszeren, 4 mentés");
    reads("pt-BR", "Última sincronização: 1 jogo em 1 sistema, 1 save",
          "Última sincronização: 120 jogos em 3 sistemas, 4 saves");
    reads("sv", "Senaste synkronisering: 1 spel på 1 system, 1 sparning",
          "Senaste synkronisering: 120 spel på 3 system, 4 sparningar");
    many.resumed = 2;
    i18n::use(languages.pick("de", ""));
    EXPECT_EQ(orion::romm_progress_text(one), "Bisher 1 Spiel auf 1 System…");
    EXPECT_EQ(orion::romm_progress_text(many),
              "Bisher 120 Spiele auf 3 Systemen, weiter ab den 2 bereits gelesenen…");
    i18n::use(nullptr);
    EXPECT_EQ(orion::romm_progress_text(one), "1 game on 1 system so far…");
}

// A language goes with the library it was loaded by, and text with it back
// to English; another library's goes on being used.
TEST_F(I18n, ALanguageThatIsGoneIsNotUsed)
{
    orion::LanguageLibrary stays;
    stays.load(std::string(HUI_SOURCE_DIR) + "/assets/lang", "");
    {
        orion::LanguageLibrary goes;
        goes.load(std::string(HUI_SOURCE_DIR) + "/assets/lang", "");
        i18n::use(goes.pick("de", ""));
        EXPECT_EQ(i18n::tr("Settings"), "Einstellungen");
    }
    EXPECT_EQ(i18n::current(), nullptr);
    EXPECT_EQ(i18n::tr("Settings"), "Settings");
    i18n::use(stays.pick("de", ""));
    {
        orion::LanguageLibrary goes;
        goes.load(std::string(HUI_SOURCE_DIR) + "/assets/lang", "");
    }
    EXPECT_EQ(i18n::tr("Settings"), "Einstellungen");
}

TEST_F(I18n, PlayTimesReadInTheLanguage)
{
    orion::LanguageLibrary languages;
    languages.load(std::string(HUI_SOURCE_DIR) + "/assets/lang", "");
    i18n::use(languages.pick("es", ""));
    EXPECT_EQ(orion::play_time_text(2 * 3600 + 5 * 60), "2 h 5 min");
    EXPECT_EQ(orion::ago_text(0, 3 * 86400), "hace 3 días");
    EXPECT_EQ(orion::ago_text(0, 5 * 3600), "hace 5 horas");
    i18n::use(nullptr);
    EXPECT_EQ(orion::ago_text(0, 86400), "a day ago");
}

} // namespace
} // namespace hui
