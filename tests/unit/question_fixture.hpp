// ORION Media Center - Test fixture: what ORION's dialog shows of a question, theme by theme.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "component_fixture.hpp"
#include "core/i18n.hpp"
#include "orion/languages.hpp"
#include "orion/removal.hpp"
#include "ui/components/dialog.hpp"
#include "ui/components/overlay.hpp"
#include "ui/theme.hpp"
#include "ui/widgets.hpp"

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

#ifndef HUI_SOURCE_DIR
#define HUI_SOURCE_DIR "."
#endif

namespace hui::testing
{

// A question as the player reads it: its body as ui::Dialog breaks it into
// lines, in a theme's faces, and the labels its answers are drawn with. The
// design leaves the dialog's width, padding and text size as they come and
// dresses it with orion::style_questions.
class QuestionShown : public ComponentFixture
{
  protected:
    ~QuestionShown() override
    {
        i18n::use(nullptr);
    }

    // The lines, a space between them: the text as it is read.
    std::string shown(const ui::DialogContent &ask, const ui::Theme &theme)
    {
        ui::DialogStyle knobs;
        orion::style_questions(&knobs);
        const ui::Painter paint(list_, fonts_, theme, 0);
        std::string text;
        for (const std::string &line :
             ui::wrap_body(paint, ask.body, knobs.body_size, knobs.width - 2.0f * knobs.padding,
                           knobs.body_lines))
            text += (text.empty() ? "" : " ") + line;
        return text;
    }

    // The question itself, the title over that text: its lines as the dialog
    // draws them, before its answers.
    std::vector<std::string> title_shown(ui::DialogContent ask, const ui::Theme &theme)
    {
        ask.body.clear();
        ask.buttons = {{"OK"}};
        ui::Dialog dialog;
        orion::style_questions(&dialog.style);
        dialog.style.theme = theme;
        ui::Canvas target = canvas();
        dialog.draw(target); // closed: it has seen the fonts, as it has in ORION
        dialog.open(std::move(ask), feedback_);
        list_.keep_text(true);
        list_.clear();
        dialog.draw(target);
        std::vector<std::string> lines = list_.kept_text();
        while (!lines.empty() && plain(lines.back()) != "ok")
            lines.pop_back();
        if (!lines.empty())
            lines.pop_back();
        return lines;
    }
    // A name longer than the dialog has room for, a file's with its region,
    // its languages and its disc, is what gives way in the title: the words
    // before it and after it are all there, and so are its beginning and the
    // last of its brackets.
    void expect_title_whole(const ui::DialogContent &ask, const std::string &name,
                            const ui::Theme &theme, const std::string &where)
    {
        const std::size_t at = ask.title.find(name);
        ASSERT_NE(at, std::string::npos) << where << ": " << ask.title;
        const std::string before = plain(letters(ask.title.substr(0, at)));
        const std::string after = plain(letters(ask.title.substr(at + name.size())));
        const std::vector<std::string> lines = title_shown(ask, theme);
        EXPECT_LE(lines.size(), 3u) << where;
        std::string read;
        for (const std::string &line : lines)
            read += (read.empty() ? "" : " ") + line;
        const std::string drawn = plain(letters(read));
        EXPECT_TRUE(drawn.starts_with(before + plain(letters(name.substr(0, 12)))))
            << where << ": " << read;
        const std::string last = plain(letters(name.substr(name.find_last_of("(["))));
        EXPECT_TRUE(drawn.ends_with(last + after)) << where << ": " << read;
        EXPECT_NE(drawn.find("..."), std::string::npos) << where << ": " << read;
    }

    // English, then every language ORION ships.
    std::vector<const i18n::Language *> every_language()
    {
        languages_.load(std::string(HUI_SOURCE_DIR) + "/assets/lang", "");
        EXPECT_TRUE(languages_.problems().empty());
        std::vector<const i18n::Language *> all = {nullptr};
        for (const char *code : {"de", "es", "hu", "pt-BR", "sv"})
        {
            all.push_back(languages_.pick(code, ""));
            EXPECT_NE(all.back(), nullptr) << code;
        }
        return all;
    }

    static std::string on_one_line(std::string text)
    {
        std::replace(text.begin(), text.end(), '\n', ' ');
        return text;
    }
    // What is read, whatever the lines it is broken into.
    static std::string letters(std::string text)
    {
        std::erase_if(text, [](char c) { return c == ' ' || c == '\n'; });
        return text;
    }

    // This text was drawn (list_.keep_text), and nothing drawn ends in the
    // dots of a cut. A theme may set its labels in capitals: letter for
    // letter, whatever their case.
    bool drew(const std::string &label) const
    {
        bool found = false;
        for (const std::string &text : list_.kept_text())
        {
            if (text.size() >= 3 && text.compare(text.size() - 3, 3, "...") == 0)
                return false;
            found = found || plain(text) == plain(label);
        }
        return found;
    }

    // Letter for letter, whatever their case.
    static std::string plain(const std::string &text)
    {
        std::string letters;
        for (const char c : text)
        {
            if (static_cast<unsigned char>(c) < 0x80)
                letters += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        return letters;
    }

    orion::LanguageLibrary languages_;
};

} // namespace hui::testing
