// ORION Media Center - Fuzz programs: a folder of their own for those that write files.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdlib>
#include <string>
#include <unistd.h>

namespace hui::fuzz
{

// tools/fuzz.sh makes a folder in memory for the run and names it in
// ORION_FUZZ_DIR (a program writes the same few files millions of times);
// started by hand, a program falls back on /tmp. The process id keeps two
// programs, or two runs, out of each other's files.
inline std::string scratch_folder(const char *name)
{
    const char *base = std::getenv("ORION_FUZZ_DIR");
    return std::string(base != nullptr && *base != 0 ? base : "/tmp") + "/" + name + "-" +
           std::to_string(::getpid());
}

} // namespace hui::fuzz
