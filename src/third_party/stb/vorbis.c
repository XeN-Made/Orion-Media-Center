// ORION Media Center - The single compilation unit for the vendored stb_vorbis.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Music is read into memory and decoded from there, so stdio is left out.

#define STB_VORBIS_NO_STDIO 1
#define STB_VORBIS_NO_PUSHDATA_API 1
#ifndef alloca
#define alloca __builtin_alloca
#endif

// A song says how long its texts are (who encoded it, its comments) and how
// large its tables, and the decoder makes room before it reads: for whatever
// the file states, up to 2 GB a text, each byte of it then filled in one at a
// time whether the file has that many or not. A file made for it, or damaged
// just so, held the thread that draws for seconds and took what memory there
// was. So a song is opened with an end to what the decoder may be given for
// it, all its blocks added up (hui_vorbis_open): past that the decoder is
// told there is no memory, and reports the song as it would one too large.
//
// The headers the decoder includes come first, so that the name is swapped
// in its code alone and not in theirs.
#include <assert.h>
#include <limits.h>
#include <math.h>
#include <stdatomic.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

// Songs being opened now, and what they may still be given. One count for
// all of them: songs are opened one at a time, and two opened at once would
// share what the later one set. A song that plays asks for nothing (the
// decoder's working memory is on the stack), and nothing is counted then.
static atomic_int hui_vorbis_opening;
static atomic_size_t hui_vorbis_left;

static void *hui_vorbis_malloc(size_t size)
{
    if (atomic_load(&hui_vorbis_opening) > 0)
    {
        size_t left = atomic_load(&hui_vorbis_left);
        do
        {
            if (size > left)
                return NULL;
        } while (!atomic_compare_exchange_weak(&hui_vorbis_left, &left, left - size));
    }
    return malloc(size);
}

#define malloc(size) hui_vorbis_malloc(size)
#include "stb_vorbis.inc"

stb_vorbis *hui_vorbis_open(const unsigned char *data, int length, size_t most, int *error)
{
    atomic_store(&hui_vorbis_left, most);
    atomic_fetch_add(&hui_vorbis_opening, 1);
    stb_vorbis *song = stb_vorbis_open_memory(data, length, error, NULL);
    atomic_fetch_sub(&hui_vorbis_opening, 1);
    return song;
}
