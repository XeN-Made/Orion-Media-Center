// ORION Media Center - What the launch helper says, in the language ORION is in.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The helper speaks through the system's notifications, while ORION is
// closed. Its sentences are in English in main.c. ORION has the languages: it
// sends what each sentence reads as in its own along with the request, a line
// each (src/orion/helper_words.cpp):
//   @say <English>\t<in ORION's language>
// A sentence no line came for is said in English, as text without a
// translation is in ORION. {0} and {1} stand for what a sentence is built
// around: a name, a percentage, a reason.

#pragma once

#include <stddef.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define WORDS_MAX 32 // sentences one request can bring

    typedef struct words
    {
        const char *english[WORDS_MAX];
        const char *said[WORDS_MAX];
        int count;
    } words_t;

    // Takes "<English>\t<translated>", what follows "@say " on its line. The
    // line is kept where it is and its tab becomes an end. One without a
    // translation is left out, and so is one past the last place.
    void words_take(words_t *words, char *line);

    // The sentence in ORION's language, or as it is when no line came for it.
    const char *words_say(const words_t *words, const char *english);

    // The sentence with {0} and {1} filled in, in out: cut where out is full,
    // never inside a character.
    void words_fill(char *out, size_t size, const char *sentence, const char *first,
                    const char *second);

#ifdef __cplusplus
}
#endif
