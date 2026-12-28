// ORION Media Center - Which files the launch helper may change.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "places.h"

#include <stddef.h>
#include <string.h>

#define MAX_PLACE 400 // what a backup's name is added to

static int starts_with(const char *text, const char *start)
{
    return strncmp(text, start, strlen(start)) == 0;
}

int place_is_in_reach(const char *path)
{
    if (strlen(path) > MAX_PLACE || (!starts_with(path, "/data/") && !starts_with(path, "/mnt/")))
        return 0;
    // Dots in a name are a name's ("Apps..."); ".." alone goes back up.
    for (const char *at = strstr(path, "/.."); at != NULL; at = strstr(at + 1, "/.."))
    {
        if (at[3] == '/' || at[3] == '\0')
            return 0;
    }
    return 1;
}

int place_is_file(const char *path, const char *name)
{
    const size_t length = strlen(path);
    const size_t tail = strlen(name);
    return length > tail && strcmp(path + length - tail, name) == 0 &&
           path[length - tail - 1] == '/' && place_is_in_reach(path);
}

int place_is_note(const char *path)
{
    return strcmp(path, "/data/mariachii/launch.txt") == 0 ||
           place_is_file(path, "logs/disc-launch.txt");
}

int place_is_start_file(const char *path)
{
    return place_is_note(path) || place_is_file(path, "args.txt") ||
           place_is_file(path, "test-run.txt") || place_is_file(path, "orion-continue.cfg") ||
           place_is_file(path, "config/frontend.cfg");
}

int place_is_staged(const char *path)
{
    return starts_with(path, "/data/orion/") && place_is_in_reach(path);
}
