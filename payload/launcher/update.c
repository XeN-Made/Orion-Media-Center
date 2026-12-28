// ORION Media Center - ORION's own files, replaced by the launch helper while it is closed.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "update.h"

#include "files.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define MAX_LIST (256 * 1024) // files.txt
#define MAX_FILES 4096
#define PLACE 1024

// What an update does to one file.
enum
{
    LEFT = 0, // the same in both versions
    CHANGED,
    ADDED
};

// Where one file of the update is, is to go, and waits.
typedef struct paths
{
    char staged[PLACE];
    char now[PLACE];
    char kept[PLACE];
    char next[PLACE]; // the new one, whole, beside its place
} paths_t;

static int join(char *out, const char *folder, const char *name, const char *end)
{
    if (snprintf(out, PLACE, "%s/%s%s", folder, name, end) < PLACE)
        return 1;
    errno = ENAMETOOLONG;
    return 0;
}

static int find_paths(paths_t *file, const char *stage, const char *target, const char *previous,
                      const char *line)
{
    return join(file->staged, stage, line, "") && join(file->now, target, line, "") &&
           join(file->kept, previous, line, "") && join(file->next, target, line, ".orion-next");
}

// Makes the folders a file goes into.
static int make_folders(const char *file)
{
    char path[PLACE];
    for (const char *slash = strchr(file + 1, '/'); slash != NULL; slash = strchr(slash + 1, '/'))
    {
        snprintf(path, sizeof(path), "%.*s", (int)(slash - file), file);
        if (mkdir(path, 0777) == 0 || errno == EEXIST)
            continue;
        const int why = errno;
        if (access(path, F_OK) != 0)
        {
            errno = why;
            return 0;
        }
    }
    return 1;
}

// Readies one file; nothing ORION uses has changed yet.
static int prepare(const paths_t *file, char *what)
{
    const int is_there = access(file->now, F_OK) == 0;
    // Most files are the same from one version to the next.
    if (is_there && file_same(file->staged, file->now))
        *what = LEFT;
    else
        *what = is_there ? CHANGED : ADDED;
    // A copy an earlier update kept under this name is not this version's.
    if (*what != CHANGED)
        remove(file->kept);
    else if (!make_folders(file->kept) || !file_copy(file->now, file->kept))
        return 0;
    return *what == LEFT || (make_folders(file->now) && file_copy(file->staged, file->next));
}

int update_keep_in(const char *stage, const char *target, char *previous, size_t size)
{
    const char *end = strrchr(stage, '/');
    if (end == NULL)
    {
        errno = EINVAL;
        return 0;
    }
    snprintf(previous, size, "%.*s/previous", (int)(end - stage), stage);
    if (mkdir(previous, 0777) == 0 || errno == EEXIST)
        return 1;
    snprintf(previous, size, "%s/.orion-previous", target);
    return mkdir(previous, 0777) == 0 || errno == EEXIST;
}

int update_files(const char *stage, const char *target, const char *previous, char *error,
                 size_t error_size)
{
    static char list[MAX_LIST + 1];
    static const char *lines[MAX_FILES];
    static char what[MAX_FILES];
    static paths_t file;
    long size = -1;
    if (join(file.staged, stage, "files.txt", ""))
        size = file_read(file.staged, list, sizeof(list));
    if (size <= 0)
    {
        snprintf(error, error_size, "the update has no file list");
        return -1;
    }
    int count = 0;
    int fits = size <= MAX_LIST;
    list[fits ? size : MAX_LIST] = '\0';
    for (char *line = strtok(list, "\n"); fits && line != NULL; line = strtok(NULL, "\n"))
    {
        // Only a path that stays inside the folder.
        if (line[0] == '/' || strstr(line, "..") != NULL)
            continue;
        fits = count < MAX_FILES;
        if (fits)
            lines[count++] = line;
    }
    if (!fits || count == 0)
    {
        snprintf(error, error_size, fits ? "the update has no file list" : "too many files");
        return -1;
    }

    int ready = 0; // how many are prepared, and how many of those in place
    int done = 0;
    int ok = 1;
    for (; ok && ready < count; ready += ok)
        ok = find_paths(&file, stage, target, previous, lines[ready]) &&
             prepare(&file, &what[ready]);
    int fresh = 0;
    for (; ok && done < count; done += ok)
    {
        if (what[done] == LEFT)
            continue;
        ++fresh;
        ok = find_paths(&file, stage, target, previous, lines[done]) &&
             rename(file.next, file.now) == 0;
    }
    if (ok)
        return fresh;

    // Back to how it was: the ones in place already, then the ones waiting.
    const int why = errno;
    const char *failed = lines[ready < count ? ready : done];
    for (int i = 0; i < ready; ++i)
    {
        if (what[i] == LEFT || !find_paths(&file, stage, target, previous, lines[i]))
            continue;
        if (i >= done)
            remove(file.next);
        else if (what[i] == ADDED)
            remove(file.now);
        else
            file_copy(file.kept, file.now);
    }
    snprintf(error, error_size, "could not replace %s (errno %d)", failed, why);
    return -1;
}
