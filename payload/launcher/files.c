// ORION Media Center - Files as the launch helper reads, writes and copies them.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

// POSIX calls (fchmod, fsync) under a strict C standard on glibc; the
// console's C library shows them anyway.
#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE
#endif

#include "files.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define CHUNK (256 * 1024)

// All of the bytes. A disk that fills up takes some of them without a word
// and says why (errno) only when it is given the rest.
static int write_all(int fd, const char *bytes, size_t size)
{
    while (size > 0)
    {
        const ssize_t wrote = write(fd, bytes, size);
        if (wrote < 0 && errno == EINTR)
            continue;
        if (wrote <= 0)
            return 0;
        bytes += wrote;
        size -= (size_t)wrote;
    }
    return 1;
}

int file_write(const char *path, const char *bytes, size_t size)
{
    const int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0)
        return 0;
    int why = write_all(fd, bytes, size) ? 0 : errno;
    fchmod(fd, 0666);
    if (close(fd) != 0 && why == 0)
        why = errno;
    errno = why;
    return why == 0;
}

long file_read(const char *path, char *bytes, size_t size)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL)
        return -1;
    const size_t got = fread(bytes, 1, size, file);
    fclose(file);
    return (long)got;
}

int file_copy(const char *from, const char *to)
{
    static char chunk[CHUNK];
    char beside[1200];
    if (snprintf(beside, sizeof(beside), "%s.orion-new", to) >= (int)sizeof(beside))
    {
        errno = ENAMETOOLONG;
        return 0;
    }
    const int in = open(from, O_RDONLY);
    if (in < 0)
        return 0;
    const int out = open(beside, O_WRONLY | O_CREAT | O_TRUNC, 0777);
    if (out < 0)
    {
        const int why = errno;
        close(in);
        errno = why;
        return 0;
    }
    int why = 0;
    for (;;)
    {
        const ssize_t got = read(in, chunk, sizeof(chunk));
        if (got == 0)
            break;
        if (got < 0 || !write_all(out, chunk, (size_t)got))
        {
            why = errno;
            break;
        }
    }
    close(in);
    fchmod(out, 0777);
    // On the disk before it takes the other's place. A drive that cannot be
    // told so is no reason to fail.
    if (why == 0 && fsync(out) != 0 && errno != EINVAL && errno != ENOTSUP)
        why = errno;
    if (close(out) != 0 && why == 0)
        why = errno;
    if (why == 0 && rename(beside, to) != 0)
        why = errno;
    if (why != 0)
        remove(beside);
    errno = why;
    return why == 0;
}

int file_make_folders(const char *path)
{
    char folder[512];
    const size_t length = strlen(path);
    if (length >= sizeof(folder))
    {
        errno = ENAMETOOLONG;
        return 0;
    }
    for (size_t at = 1; at < length; ++at)
    {
        if (path[at] != '/')
            continue;
        memcpy(folder, path, at);
        folder[at] = '\0';
        if (access(folder, F_OK) == 0)
            continue;
        if (mkdir(folder, 0777) != 0)
            return 0;
        chmod(folder, 0777); // whatever the umask
    }
    return 1;
}

int file_same(const char *a, const char *b)
{
    static char left[CHUNK];
    static char right[CHUNK];
    struct stat sa;
    struct stat sb;
    if (stat(a, &sa) != 0 || stat(b, &sb) != 0 || sa.st_size != sb.st_size)
        return 0;
    const int fa = open(a, O_RDONLY);
    const int fb = open(b, O_RDONLY);
    int same = fa >= 0 && fb >= 0;
    for (off_t seen = 0; same && seen < sa.st_size;)
    {
        // A read that fails, or ends before the size says, proves nothing.
        const ssize_t got = read(fa, left, sizeof(left));
        same =
            got > 0 && read(fb, right, (size_t)got) == got && memcmp(left, right, (size_t)got) == 0;
        seen += got;
    }
    if (fa >= 0)
        close(fa);
    if (fb >= 0)
        close(fb);
    return same;
}
