// ORION Media Center - ORION's folders: counting and copying what they hold.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <atomic>
#include <string>
#include <string_view>

namespace hui::orion
{

// How the copy of a folder went.
struct TreeCopy
{
    bool whole = true; // false: it was stopped, or could not go on
    int copied = 0;
    int left = 0;      // files that stay behind: they cannot be read, or their
                       // names are none the other drive takes
    std::string error; // why it could not go on, else why the first stays
                       // behind (orion::reason)
};

// Copies the files under from into to, folders and all, making what is
// missing. A file already there is kept, and one is there only once it is
// whole. Larger ones than ORION reads (library::kPictureFile) are passed over.
// It ends early when *stop is set, and as soon as the drive it copies to takes
// nothing more or either of the two is pulled out. *seen counts the files it is
// through with, as count_files counts them.
TreeCopy copy_tree(const std::string &from, const std::string &to,
                   const std::atomic<bool> *stop = nullptr, std::atomic<int> *seen = nullptr);

// How many files a folder holds, in it and below; with a suffix, only those
// whose names end in it (".png").
int count_files(const std::string &folder, std::string_view suffix = "");

// Removes the files in a folder (not below it) whose names end in suffix.
// Returns how many went.
int remove_files(const std::string &folder, std::string_view suffix);

} // namespace hui::orion
