// ORION Media Center - Files as the launch helper reads, writes and copies them.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// What it writes can be read by every app, whatever the umask: ORION and the
// titles it starts are other users than the helper. A call that fails answers
// 0 and leaves the reason in errno, for the message that names it.

#pragma once

#include <stddef.h>

#ifdef __cplusplus
extern "C"
{
#endif

    // Writes bytes as the whole of a file.
    int file_write(const char *path, const char *bytes, size_t size);

    // Up to size bytes of a file; -1 when it cannot be read.
    long file_read(const char *path, char *bytes, size_t size);

    // Copies a file: written beside its place first, onto the disk, then
    // renamed into it. A reader never sees half of one, and a console that
    // loses its power has the old file or the new one.
    int file_copy(const char *from, const char *to);

    // The folders a file is to go into, those that are not there yet: every
    // app may write in them, as in one that the title made itself.
    int file_make_folders(const char *path);

    // Whether two files hold the same bytes; one that cannot be read does not.
    int file_same(const char *a, const char *b);

#ifdef __cplusplus
}
#endif
