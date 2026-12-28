// ORION Media Center - ORION's own files, replaced by the launch helper while it is closed.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// An update waits in a staging folder, and files.txt there lists it, a
// relative path a line (orion/updates.hpp). All that needs room or can fail
// comes first: the files that change are kept aside, and the new ones are
// written whole beside their places. Only then do they take those places, a
// rename each. So an update that finds the disk full, or a console that loses
// its power while it copies, leaves ORION as it was.
//
//   char previous[512];
//   if (update_keep_in(stage, target, previous, sizeof(previous)))
//       files = update_files(stage, target, previous, error, sizeof(error));

#pragma once

#include <stddef.h>

#ifdef __cplusplus
extern "C"
{
#endif

    // Makes the folder for the files an update replaces: "previous" beside
    // the stage or, where the helper may not make folders (ORION's data
    // folder), a hidden one in ORION's own. 0 when neither can be made, and
    // errno says why.
    int update_keep_in(const char *stage, const char *target, char *previous, size_t size);

    // Puts the staged files in the place of target's, and the old ones that
    // differ in previous: copied back over target, they are the version
    // before. How many files are new, or -1 with why in error, and target as
    // it was.
    int update_files(const char *stage, const char *target, const char *previous, char *error,
                     size_t error_size);

#ifdef __cplusplus
}
#endif
