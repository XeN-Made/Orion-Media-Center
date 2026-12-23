// ORION Media Center - Whether each of many files is there, reading each folder once.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/files_here.hpp"

#include "core/save_file.hpp"

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <string_view>
#include <sys/stat.h>
#include <utility>

namespace hui::orion
{

namespace
{

bool there(const std::string &path)
{
    struct stat info = {};
    return ::stat(path.c_str(), &info) == 0;
}

// A to Z in lower case and every other byte as it is: two names a drive may
// take for one file fold to the same.
void fold(std::string_view name, std::string *folded)
{
    folded->assign(name);
    for (char &letter : *folded)
    {
        if (letter >= 'A' && letter <= 'Z')
            letter = static_cast<char>(letter - 'A' + 'a');
    }
}

// No letter beyond ASCII: the only names whose case every drive folds the
// same way as fold() does.
bool plain(std::string_view name)
{
    return std::all_of(name.begin(), name.end(),
                       [](char letter) { return static_cast<unsigned char>(letter) < 0x80; });
}

} // namespace

void FilesHere::read(const std::string &directory, Folder *folder)
{
    folder->read = true;
    save::ListingStats stats;
    for (save::DirectoryEntry &entry : save::list_directory(directory, &stats))
    {
        fold(entry.name, &folded_);
        folder->names[folded_].push_back(std::move(entry.name));
    }
    // No such folder holds nothing, and that is known. A folder that could
    // not be opened or read to its end, or has an entry the file system
    // would not answer for, is not: stat() says of each of its files.
    const bool missing = stats.open_error == ENOENT || stats.open_error == ENOTDIR;
    folder->known =
        missing || (stats.open_error == 0 && stats.read_error == 0 && stats.stat_failures == 0);
}

bool FilesHere::has(const std::string &path)
{
    const std::size_t slash = path.rfind('/');
    const std::string_view name =
        slash == std::string::npos ? std::string_view() : std::string_view(path).substr(slash + 1);
    // No folder to read the names of, or no name in one.
    if (name.empty() || name == "." || name == "..")
        return there(path);
    // "/name" is in the folder "/".
    const std::string_view directory =
        std::string_view(path).substr(0, std::max<std::size_t>(slash, 1));
    if (last_ == nullptr || last_directory_ != directory)
    {
        last_directory_.assign(directory);
        last_ = &folders_[last_directory_];
    }
    Folder &folder = *last_;
    if (!folder.read)
    {
        if (folder.asked++ < kAskedFirst)
            return there(path);
        read(last_directory_, &folder);
    }
    if (!folder.known)
        return there(path);
    // Most often no game of a system was fetched yet: a folder that holds
    // nothing has no file of any name.
    if (folder.names.empty())
        return false;
    fold(name, &folded_);
    const auto found = folder.names.find(folded_);
    if (found == folder.names.end())
        return plain(name) ? false : there(path);
    if (std::find(found->second.begin(), found->second.end(), name) != found->second.end())
        return true;
    return there(path);
}

} // namespace hui::orion
