// ORION Media Center - Which files the launch helper may change.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The helper runs outside any sandbox and could write anywhere. What it is to
// do comes from a file, so it changes only what ORION asks for: the files
// RetroArch and three others read as they start, ORION's own on an update, and
// the few it leaves for ORION in ORION's folder. A title's folder is wherever
// ORION finds titles, on the console or on a drive: /data/homebrew, the
// homebrew folder of a USB drive or the M.2, or one the player added.

#pragma once

#ifdef __cplusplus
extern "C"
{
#endif

    // Whether a path is on the console or on a drive, without a way back up.
    int place_is_in_reach(const char *path);

    // A file a title reads as it starts: args.txt, test-run.txt,
    // orion-continue.cfg (RetroArch's settings for a Continue) and
    // config/frontend.cfg (which earlier builds changed) in a title's
    // folder, and an emulator's note.
    int place_is_start_file(const char *path);

    // The note of the game to start, in the data folder of an emulator that
    // takes no command line: PS5SX2's and PS5SX3's logs/disc-launch.txt (the
    // latter's may be on a drive), and Mariachii's. They are read after a
    // jailbreak that can take ten seconds, or once all the games are listed, so
    // a note is put back only when the title closes.
    int place_is_note(const char *path);

    // What ORION staged for the helper, in its data folder.
    int place_is_staged(const char *path);

    // A file of that name in a folder within reach: "play-log.txt" and
    // "remove-result.txt", which the helper leaves in ORION's.
    int place_is_file(const char *path, const char *name);

#ifdef __cplusplus
}
#endif
