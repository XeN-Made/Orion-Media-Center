// ORION Media Center - What the launch helper says, in the language ORION is in.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "words.h"

#include <string.h>

void words_take(words_t *words, char *line)
{
    char *tab = strchr(line, '\t');
    if (tab == NULL || tab[1] == '\0' || words->count >= WORDS_MAX)
        return;
    *tab = '\0';
    words->english[words->count] = line;
    words->said[words->count] = tab + 1;
    ++words->count;
}

const char *words_say(const words_t *words, const char *english)
{
    for (int i = 0; i < words->count; ++i)
    {
        if (strcmp(words->english[i], english) == 0)
            return words->said[i];
    }
    return english;
}

// Adds what fits of a text's first length bytes; 0 when some were left out.
static int put(char *out, size_t size, size_t *used, const char *text, size_t length)
{
    const size_t room = size - 1 - *used;
    const size_t taken = length < room ? length : room;
    memcpy(out + *used, text, taken);
    *used += taken;
    return taken == length;
}

// How much of a text cut at used bytes to keep: all of it, or up to the
// character the cut went through (UTF-8: its first byte says how many it has).
static size_t whole_characters(const char *text, size_t used)
{
    size_t first = used;
    while (first > 0 && ((unsigned char)text[first - 1] & 0xC0) == 0x80)
        --first;
    if (first == 0)
        return used;
    const unsigned char lead = (unsigned char)text[first - 1];
    const size_t bytes = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 1;
    return used - (first - 1) < bytes ? first - 1 : used;
}

void words_fill(char *out, size_t size, const char *sentence, const char *first, const char *second)
{
    if (size == 0)
        return;
    size_t used = 0;
    int fits = 1;
    while (fits && *sentence != '\0')
    {
        const char *place = sentence;
        while (*place != '\0' && strncmp(place, "{0}", 3) != 0 && strncmp(place, "{1}", 3) != 0)
            ++place;
        fits = put(out, size, &used, sentence, (size_t)(place - sentence));
        if (*place == '\0')
            break;
        const char *with = place[1] == '0' ? first : second;
        fits = fits && put(out, size, &used, with, strlen(with));
        sentence = place + 3;
    }
    out[fits ? used : whole_characters(out, used)] = '\0';
}
