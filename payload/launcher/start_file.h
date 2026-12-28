// ORION Media Center - A file a title reads as it starts, changed for one start.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// ORION writes what the title is to read (the staged copy); this puts it where
// the title looks and keeps what was there aside: as <file>.orion-backup, or,
// where there was none, <file>.orion-absent says so. Those two are also what is
// left when a start is cut short (the console went off): they tell ORION, the
// next time it opens, that the file is not as it was.

#pragma once

#include <stddef.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define START_FILE_MAX 4096 // bytes of a staged copy, one less than this at most

    typedef struct start_file
    {
        const char *staged; // what ORION wrote for this start
        const char *path;   // the file the title reads
        char bytes[START_FILE_MAX];
        long size;
        int done;
    } start_file_t;

    // Where a line about it goes: the helper's log.
    typedef void (*start_file_say_t)(const char *format, ...);

    // Keeps the original aside and writes the staged copy in its place, with
    // the folders to it where they are asked for. An original that is aside
    // already, from an earlier start, stays the original. 0 when it could not:
    // the title has its own file then, as before.
    int start_file_put(start_file_t *file, int folders, start_file_say_t say);

    // Puts the original back, unless a later start has written its own there
    // since (ORION's copies carry a token of their start), which that one puts
    // back itself. Nothing for a file that was not put, or is back already.
    void start_file_back(start_file_t *file, start_file_say_t say);

    // The same for a file of a start that was cut short: put back where it is
    // still as ORION staged it, or gone.
    void start_file_left(start_file_t *file, start_file_say_t say);

#ifdef __cplusplus
}
#endif
