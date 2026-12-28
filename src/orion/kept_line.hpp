// ORION Media Center - A line that stays on screen: said again when the language changes.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Most of what ORION says is put into words as it is drawn, so it is in the
// language chosen then. A line that stays until there is something newer to
// say (what the last look for box art found, what ended while ORION ran) was
// put into words once: chosen another language, the player still read it in
// the one before. So such a line is kept with the way it is said.
//
//   orion::KeptLine found;
//   found.say([games]() { return i18n::plural(games, "{0} game", "{0} games"); });
//   ...drawn: found.text()
//   ...another language is in use: found.say_again();
//
// What the words are made of is taken by value: they are asked for again long
// after the call that told them has returned.
#pragma once

#include <functional>
#include <string>
#include <utility>

namespace hui::orion
{

class KeptLine
{
  public:
    using Words = std::function<std::string()>;

    KeptLine() = default;
    explicit KeptLine(Words words)
    {
        say(std::move(words));
    }

    void say(Words words)
    {
        words_ = std::move(words);
        say_again();
    }
    // In the language in use now.
    void say_again()
    {
        text_ = words_ ? words_() : std::string();
    }
    // Empty until something was said.
    const std::string &text() const
    {
        return text_;
    }

  private:
    Words words_;
    std::string text_;
};

} // namespace hui::orion
