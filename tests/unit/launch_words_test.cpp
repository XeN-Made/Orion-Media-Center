// ORION Media Center - Tests: what the launch helper says, in the language ORION is in.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../payload/launcher/words.h"

#include "core/i18n.hpp"
#include "core/save_file.hpp"
#include "orion/helper_words.hpp"
#include "orion/languages.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace
{

using hui::orion::helper_words;

// The helper's part in it: the lines of a request, taken as main.c takes them.
class Helper
{
  public:
    explicit Helper(std::string lines) : request_(std::move(lines))
    {
        for (char *line = request_.data(); *line != '\0';)
        {
            char *end = std::strchr(line, '\n');
            if (end != nullptr)
                *end = '\0';
            if (std::strncmp(line, "@say ", 5) == 0)
                words_take(&words_, line + 5);
            if (end == nullptr)
                break;
            line = end + 1;
        }
    }
    Helper(const Helper &) = delete;
    Helper &operator=(const Helper &) = delete;

    std::string say(const char *english) const
    {
        return words_say(&words_, english);
    }
    std::string say(const char *english, const char *first, const char *second) const
    {
        return fill(words_say(&words_, english), first, second, 1024);
    }
    static std::string fill(const char *sentence, const char *first, const char *second,
                            std::size_t size)
    {
        std::vector<char> text(size, 'x');
        words_fill(text.data(), text.size(), sentence, first, second);
        return text.data();
    }
    int count() const
    {
        return words_.count;
    }

  private:
    std::string request_;
    words_t words_ = {};
};

class LaunchWords : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        languages_.load(HUI_SOURCE_DIR "/assets/lang", "");
        ASSERT_TRUE(
            hui::save::read_file(HUI_SOURCE_DIR "/payload/launcher/main.c", &source_, 1u << 20));
    }
    void TearDown() override
    {
        hui::i18n::use(nullptr);
    }

    // What main.c tells the player: the text of each of its tell("...").
    std::vector<std::string> sentences() const
    {
        const std::string call = "tell(\"";
        std::vector<std::string> found;
        for (std::size_t at = source_.find(call); at != std::string::npos;
             at = source_.find(call, at + 1))
        {
            const std::size_t first = at + call.size();
            found.push_back(source_.substr(first, source_.find('"', first) - first));
        }
        return found;
    }

    hui::orion::LanguageLibrary languages_;
    std::string source_;
};

TEST_F(LaunchWords, ASentenceIsSaidAsItsLineHasIt)
{
    const Helper helper("PPSA90108\n/a/game.iso\n@say Deleted {0}\t{0} ist weg\n"
                        "@say Deleting {0}: {1}%\t{1} % von {0}");
    EXPECT_EQ(helper.count(), 2);
    EXPECT_EQ(helper.say("Deleted {0}", "Amber Vault", ""), "Amber Vault ist weg");
    EXPECT_EQ(helper.say("Deleting {0}: {1}%", "Amber Vault", "30"), "30 % von Amber Vault");
    // No line came for it: in English.
    EXPECT_EQ(helper.say("{0} left the home screen", "Amber Vault", ""),
              "Amber Vault left the home screen");
}

// A line without a translation, or with none after its tab, leaves the
// English; the ones past the last place are not kept, and nothing is written
// past it.
TEST_F(LaunchWords, ALineThatSaysNothingLeavesTheEnglish)
{
    const Helper helper("@say Deleted {0}\n@say ORION could not be updated\t\n@say \n@say \t\n");
    EXPECT_EQ(helper.count(), 0);
    EXPECT_EQ(helper.say("Deleted {0}"), "Deleted {0}");
    EXPECT_EQ(helper.say("ORION could not be updated"), "ORION could not be updated");

    std::string many;
    for (int i = 0; i < WORDS_MAX + 5; ++i)
        many += "@say " + std::to_string(i) + "\tn" + std::to_string(i) + "\n";
    const Helper full(many);
    EXPECT_EQ(full.count(), WORDS_MAX);
    EXPECT_EQ(full.say("0"), "n0");
    EXPECT_EQ(full.say(std::to_string(WORDS_MAX - 1).c_str()), "n" + std::to_string(WORDS_MAX - 1));
    EXPECT_EQ(full.say(std::to_string(WORDS_MAX).c_str()), std::to_string(WORDS_MAX));
}

// {0} and {1} wherever the language has them, as often as it has them; what
// a name holds is a name, whatever it looks like.
TEST_F(LaunchWords, NamesAndNumbersGoWhereTheSentenceHasThem)
{
    const auto fill = [](const char *sentence, const char *first, const char *second)
    { return Helper::fill(sentence, first, second, 256); };
    EXPECT_EQ(fill("{1}: {0}, {0}", "a", "b"), "b: a, a");
    EXPECT_EQ(fill("{0}{1}", "{1}", "{0}"), "{1}{0}");
    EXPECT_EQ(fill("{2} {} { 100% {0", "a", "b"), "{2} {} { 100% {0");
    EXPECT_EQ(fill("", "a", "b"), "");
    EXPECT_EQ(fill("{0}", "", ""), "");
}

// The notification takes only so much: what does not fit is left off at the
// end, and never half a character of it.
TEST_F(LaunchWords, ALongSentenceEndsWithAWholeCharacter)
{
    const std::string name = "Ő…😀é";
    const std::string whole = "Törölve…😀: " + name + "!";
    for (std::size_t size = 1; size < whole.size() + 8; ++size)
    {
        const std::string said = Helper::fill("Törölve…😀: {0}!", name.c_str(), "", size);
        ASSERT_LT(said.size(), size);
        ASSERT_EQ(whole.compare(0, said.size(), said), 0) << size;
        if (size > whole.size())
        {
            EXPECT_EQ(said, whole);
            continue;
        }
        EXPECT_LT(size - 1 - said.size(), 4u) << size; // only the character that did not fit
        EXPECT_NE(static_cast<unsigned char>(whole[said.size()]) & 0xC0, 0x80) << size;
    }
    words_fill(nullptr, 0, "nowhere to write", "", "");
}

// In English the helper has all its words: a request is what it always was.
TEST_F(LaunchWords, NothingIsSentAlongInEnglish)
{
    EXPECT_EQ(helper_words(), "");
    const hui::i18n::Language *german = languages_.pick("de", "");
    ASSERT_NE(german, nullptr);
    hui::i18n::use(german);
    EXPECT_NE(helper_words(), "");
}

// Every sentence of the helper's is known here and has words in every
// language ORION ships; none is sent that the helper no longer says, and all
// of them fit into what it reads.
TEST_F(LaunchWords, EverySentenceIsSaidInEveryLanguage)
{
    const std::vector<std::string> sentences = this->sentences();
    ASSERT_GE(sentences.size(), 9u);
    // Each tell() but its definition is one of them.
    std::size_t calls = 0;
    for (std::size_t at = source_.find(" tell("); at != std::string::npos;
         at = source_.find(" tell(", at + 1))
        ++calls;
    EXPECT_EQ(calls, sentences.size() + 1);

    for (const char *code : {"de", "es", "hu", "pt-BR", "sv", "ja", "zh-Hans"})
    {
        const hui::i18n::Language *language = languages_.pick(code, "");
        ASSERT_NE(language, nullptr) << code;
        hui::i18n::use(language);
        const std::string lines = helper_words();
        const Helper helper(lines);
        for (const std::string &english : sentences)
        {
            EXPECT_NE(helper.say(english.c_str()), english) << code;
            EXPECT_EQ(helper.say(english.c_str()), hui::i18n::tr(english)) << code;
        }
        // Why a removal failed, said after "Could not remove ...".
        EXPECT_EQ(helper.say("ShadowMountPlus said no"), hui::i18n::tr("ShadowMountPlus said no"));
        EXPECT_EQ(helper.count(), std::count(lines.begin(), lines.end(), '\n')) << code;
        EXPECT_LT(helper.count(), WORDS_MAX);
        EXPECT_LT(lines.size(), 8u << 10) << code; // main.c: MAX_REQUEST, with room for a start
        for (std::size_t at = lines.find("@say "); at != std::string::npos;
             at = lines.find("\n@say ", at))
        {
            at += lines[at] == '\n' ? 6 : 5;
            const std::string english = lines.substr(at, lines.find('\t', at) - at);
            EXPECT_NE(source_.find('"' + english + '"'), std::string::npos)
                << "the helper does not say: " << english;
        }
    }
}

// A language of the player's own may have anything in it: a line stays one.
TEST_F(LaunchWords, ATranslationStaysOnItsLine)
{
    hui::i18n::Language own;
    own.code = "xx";
    own.strings["Deleted {0}"] = "{0}\nis\tgone\r";
    hui::i18n::use(&own);
    EXPECT_EQ(helper_words(), "@say Deleted {0}\t{0} is gone \n");
    hui::i18n::use(nullptr);
}

} // namespace
