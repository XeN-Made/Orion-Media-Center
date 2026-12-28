// ORION Media Center - A file a title reads as it starts, changed for one start.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "start_file.h"

#include "files.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

typedef struct beside
{
    char backup[512]; // the original
    char absent[512]; // or the word that there was none
} beside_t;

static beside_t names_beside(const char *path)
{
    beside_t names;
    snprintf(names.backup, sizeof(names.backup), "%s.orion-backup", path);
    snprintf(names.absent, sizeof(names.absent), "%s.orion-absent", path);
    return names;
}

// What was there before is there again: the original, or nothing.
static void restore(const char *path, const beside_t *names, start_file_say_t say)
{
    if (access(names->backup, F_OK) == 0)
        say(rename(names->backup, path) == 0 ? "restored %s" : "could not restore %s", path);
    else if (access(names->absent, F_OK) == 0)
    {
        remove(path);
        remove(names->absent);
        say("removed %s (there was none before)", path);
    }
}

int start_file_put(start_file_t *file, int folders, start_file_say_t say)
{
    file->size = file_read(file->staged, file->bytes, sizeof(file->bytes));
    if (file->size < 0 || file->size == START_FILE_MAX)
    {
        say(file->size < 0 ? "cannot read %s" : "%s is too long", file->staged);
        return 0;
    }
    if (folders && !file_make_folders(file->path))
    {
        say("could not make the folder of %s (errno %d)", file->path, errno);
        return 0;
    }
    const beside_t names = names_beside(file->path);
    if (access(names.backup, F_OK) != 0 && access(names.absent, F_OK) != 0)
    {
        if (access(file->path, F_OK) == 0)
        {
            if (rename(file->path, names.backup) != 0)
            {
                say("could not keep %s aside (errno %d)", file->path, errno);
                return 0;
            }
        }
        else if (!file_write(names.absent, "", 0))
        {
            say("could not mark %s as new (errno %d)", file->path, errno);
            return 0;
        }
    }
    if (!file_write(file->path, file->bytes, (size_t)file->size))
    {
        // A drive that is full has taken a part of it, or none: that is not
        // to stay in the original's place, where nobody would know it for
        // ORION's any more.
        say("could not write %s (errno %d)", file->path, errno);
        restore(file->path, &names, say);
        return 0;
    }
    file->done = 1;
    say("installed %s (%ld bytes)", file->path, file->size);
    return 1;
}

void start_file_back(start_file_t *file, start_file_say_t say)
{
    if (!file->done)
        return;
    file->done = 0;
    char now[START_FILE_MAX];
    const long size = file_read(file->path, now, sizeof(now));
    if (size >= 0 && (size != file->size || memcmp(now, file->bytes, (size_t)size) != 0))
    {
        say("%s belongs to a later start now; leaving it", file->path);
        return;
    }
    const beside_t names = names_beside(file->path);
    restore(file->path, &names, say);
}

void start_file_left(start_file_t *file, start_file_say_t say)
{
    file->size = file_read(file->staged, file->bytes, sizeof(file->bytes));
    file->done = 1;
    say("%s was left from a start that was cut short", file->path);
    start_file_back(file, say);
}
