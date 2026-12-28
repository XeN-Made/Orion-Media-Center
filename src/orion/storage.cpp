// ORION Media Center - ORION's folders: counting and copying what they hold.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/storage.hpp"

#include "core/save_file.hpp"
#include "library/icon.hpp"
#include "orion/art_fetcher.hpp"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <thread>
#include <unordered_set>
#include <utility>
#include <vector>

#include <sys/stat.h>

namespace hui::orion
{

namespace
{

constexpr int kDepth = 4; // folders below the one given

bool ends_with(std::string_view text, std::string_view end)
{
    return text.size() >= end.size() &&
           text.compare(text.size() - end.size(), end.size(), end) == 0;
}

std::string with_errno(const std::string &what, int error)
{
    return what + " (errno " + std::to_string(error) + ")";
}

// A copy as it goes. What works on it says whether it can go on.
struct Copying
{
    std::string to; // no part of what is copied, where it is inside of that
    const std::atomic<bool> *stop = nullptr;
    std::atomic<int> *seen = nullptr;
    bool made = false;   // to is there
    bool answers = true; // the last file asked for could be read
    TreeCopy result;

    bool stopped() const
    {
        return stop != nullptr && stop->load();
    }
    // Waits a moment; false when it is told to stop meanwhile.
    bool rests() const
    {
        for (int i = 0; i < 100 && !stopped(); ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        return !stopped();
    }
    bool ends(std::string why)
    {
        result.whole = false;
        result.error = std::move(why);
        return false;
    }
    bool leaves(std::string why)
    {
        if (result.left++ == 0)
            result.error = std::move(why);
        return true;
    }
};

// Makes the folder a file goes into. The one at the top is made once and no
// more: missing later, its drive was pulled out, and one made in the empty slot
// would take all that is left.
bool make_level(const std::string &folder, Copying *copying)
{
    if (!copying->made && !make_directories(copying->to))
        return copying->ends(with_errno("could not make " + copying->to, errno));
    copying->made = true;
    for (std::size_t end = copying->to.size(); end < folder.size();)
    {
        end = std::min(folder.find('/', end + 1), folder.size());
        const std::string part = folder.substr(0, end);
        if (!save::make_directory(part))
            return copying->ends(with_errno("could not make " + part, errno));
    }
    return true;
}

// Reads a file, once more a moment later when it cannot be read: a drive that
// was pulled out still lists what it held for a moment, and is gone by then.
// Not for each of many that follow one another. errno says why it could not.
bool read_source(const std::string &source, std::string *bytes, Copying *copying)
{
    while (!save::read_file(source, bytes, library::kPictureFile))
    {
        const int error = errno;
        if (!std::exchange(copying->answers, false) || !copying->rests())
        {
            errno = error;
            return false;
        }
    }
    copying->answers = true;
    return true;
}

// made: the folder it goes into is there.
bool copy_file(const std::string &from, const std::string &folder, const std::string &name,
               bool *made, Copying *copying)
{
    const std::string source = from + "/" + name;
    const std::string target = folder + "/" + name;
    struct stat info = {};
    // On a drive that takes capitals for small letters it is there under a
    // name the listing spells another way.
    if (::stat(target.c_str(), &info) == 0 ||
        (::stat(source.c_str(), &info) == 0 &&
         info.st_size > static_cast<off_t>(library::kPictureFile)))
        return true;
    std::string bytes;
    if (!read_source(source, &bytes, copying))
    {
        const int error = errno;
        if (copying->stopped())
            return copying->ends("stopped");
        // This one alone, or all that is left: its drive is gone.
        save::ListingStats listing;
        save::list_directory(from, &listing);
        for (const int gone : {listing.open_error, listing.read_error})
        {
            if (gone != 0)
                return copying->ends(with_errno("cannot read " + from, gone));
        }
        if (error == ENXIO || error == ENODEV)
            return copying->ends(with_errno("cannot read " + source, error));
        return copying->leaves(with_errno("cannot read " + source, error));
    }
    if (!*made && !make_level(folder, copying))
        return false;
    *made = true;
    // Under a name any drive takes, till it is whole.
    const std::string coming = folder + "/.coming";
    if (std::string error = save::write_atomic(coming, bytes); !error.empty())
    {
        // "write: No space left on device": the player is told the last of it.
        const std::size_t colon = error.find(": ");
        return copying->ends(colon == std::string::npos ? error : error.substr(colon + 2));
    }
    if (::rename(coming.c_str(), target.c_str()) != 0)
    {
        const int error = errno;
        std::remove(coming.c_str());
        // A game on the console's own drive may be named "Who is it?", and
        // its picture after it.
        const bool name_refused = error == EINVAL || error == EILSEQ || error == ENAMETOOLONG;
        return copying->leaves(name_refused ? "the drive does not take every file name"
                                            : save::error_text(error));
    }
    ++copying->result.copied;
    return true;
}

bool copy_level(const std::string &from, const std::string &to, int depth, Copying *copying)
{
    save::ListingStats listing;
    const std::vector<save::DirectoryEntry> entries = save::list_directory(from, &listing);
    for (const int error : {listing.open_error, listing.read_error})
    {
        if (error != 0) // else a drive unplugged half way would look copied
            return copying->ends(with_errno("cannot read " + from, error));
    }
    std::unordered_set<std::string> there;
    for (save::DirectoryEntry &entry : save::list_directory(to))
        there.insert(std::move(entry.name));
    bool made = false;
    for (const save::DirectoryEntry &entry : entries)
    {
        if (copying->stopped())
            return copying->ends("stopped");
        if (entry.name.empty() || entry.name.front() == '.')
            continue;
        const std::string source = from + "/" + entry.name;
        if (entry.directory)
        {
            if (depth > 0 && source != copying->to &&
                !copy_level(source, to + "/" + entry.name, depth - 1, copying))
                return false;
            continue;
        }
        if (there.count(entry.name) == 0 && !copy_file(from, to, entry.name, &made, copying))
            return false;
        if (copying->seen != nullptr)
            ++*copying->seen;
    }
    return true;
}

int count_level(const std::string &folder, std::string_view suffix, int depth)
{
    int count = 0;
    for (const save::DirectoryEntry &entry : save::list_directory(folder))
    {
        if (entry.name.empty() || entry.name.front() == '.')
            continue;
        if (entry.directory)
            count += depth > 0 ? count_level(folder + "/" + entry.name, suffix, depth - 1) : 0;
        else if (suffix.empty() || ends_with(entry.name, suffix))
            ++count;
    }
    return count;
}

} // namespace

TreeCopy copy_tree(const std::string &from, const std::string &to, const std::atomic<bool> *stop,
                   std::atomic<int> *seen)
{
    Copying copying;
    copying.to = to;
    copying.stop = stop;
    copying.seen = seen;
    struct stat info = {};
    copying.made = ::stat(to.c_str(), &info) == 0;
    if (!from.empty() && !to.empty() && from != to)
        copy_level(from, to, kDepth, &copying);
    return std::move(copying.result);
}

int count_files(const std::string &folder, std::string_view suffix)
{
    return count_level(folder, suffix, kDepth);
}

int remove_files(const std::string &folder, std::string_view suffix)
{
    int removed = 0;
    for (const save::DirectoryEntry &entry : save::list_directory(folder))
    {
        if (!entry.directory && ends_with(entry.name, suffix) &&
            std::remove((folder + "/" + entry.name).c_str()) == 0)
            ++removed;
    }
    return removed;
}

} // namespace hui::orion
