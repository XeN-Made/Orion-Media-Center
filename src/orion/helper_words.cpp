// ORION Media Center - What the launch helper says, handed to it in the language in use.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/helper_words.hpp"

#include "core/i18n.hpp"
#include "orion/removal.hpp"

namespace hui::orion
{
namespace
{

using i18n::marked;

// The helper's sentences, letter for letter as payload/launcher/main.c has
// them: it finds what one reads as by its English.
constexpr const char *kSentences[] = {
    marked("The system did not start {0} ({1})"),
    marked("ORION could not start that game"),
    marked("Deleting {0}… ORION opens again when it is done"),
    marked("Deleting {0}: {1}%"),
    marked("Deleted {0}"),
    marked("{0} left the home screen"),
    marked("Could not remove {0}: {1}"),
    // Why it could not, where the helper says it itself.
    marked("ShadowMountPlus did not answer (is it running?)"),
    marked("ShadowMountPlus said no"),
    marked("the delete did not finish"),
    marked("the delete is taking too long; ShadowMountPlus is still on it"),
    marked("ORION is updated; it opens again now"),
    marked("ORION could not be updated"),
};

} // namespace

std::string helper_words()
{
    std::string lines;
    for (const char *english : kSentences)
    {
        const std::string said = one_line(i18n::tr(english));
        if (said != english)
            lines += "@say " + std::string(english) + "\t" + said + "\n";
    }
    return lines;
}

} // namespace hui::orion
