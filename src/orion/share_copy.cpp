// ORION Media Center - A game copied off a network drive, with all the files it is kept as.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/share_copy.hpp"

#include "core/save_file.hpp"
#include "core/smb_errors.hpp"
#include "library/game_files.hpp"
#include "orion/romm.hpp"
#include "orion/set_copy.hpp"
#include "platform/ps5/smb.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>

#include <sys/stat.h>

namespace hui::orion
{

namespace
{

std::string copies_folder(const std::string &state_dir)
{
    return state_dir + "/shares/";
}

} // namespace

bool download_share_file(const std::string &state_dir, const std::string &url,
                         const std::string &path, CameAlong *along, std::string *error)
{
    if (url.rfind(kShareScheme, 0) != 0)
    {
        *error = "not a network drive's file";
        return false;
    }
    const std::string rest = url.substr(kShareScheme.size());
    const std::size_t slash = rest.find('/');
    const std::string id = rest.substr(0, slash);
    const std::vector<Share> shares = load_shares(state_dir);
    const auto share =
        std::find_if(shares.begin(), shares.end(), [&](const Share &s) { return s.id == id; });
    if (slash == std::string::npos || share == shares.end())
    {
        *error = "that network drive is no longer set up";
        return false;
    }
    if (!ComingFiles::make_folder(path, error))
        return false;
    const std::string remote = rest.substr(slash + 1);
    const sys::SmbLogin login = share_login(*share, state_dir);
    if (!library::in_several_files(path))
        return sys::smb_download(login, remote, path, nullptr, nullptr, error);
    SetCopy copy(
        [&login](const std::string &from, const std::string &to, std::atomic<std::uint64_t> *bytes,
                 std::string *why)
        {
            if (sys::smb_download(login, from, to, bytes, nullptr, why))
                return SetCopy::Came::here;
            return smb_no_such_file(*why) ? SetCopy::Came::missing : SetCopy::Came::failed;
        },
        along);
    if (!copy.run(remote, path, error))
        return false;
    for (const std::string &name : copy.missing())
        log_share(state_dir, "copied " + remote + ", but the drive has no " + name);
    return true;
}

bool is_share_copy(const std::string &state_dir, const std::string &file)
{
    return !state_dir.empty() && file.rfind(copies_folder(state_dir), 0) == 0;
}

int remove_lone_sheets(const std::string &state_dir, const std::vector<Share> &shares, bool romm)
{
    std::vector<std::string> tops; // each with a folder a system
    for (const Share &share : shares)
        tops.push_back(copies_folder(state_dir) + share.id);
    if (romm)
        tops.push_back(romm_folder(state_dir) + "/games");
    int removed = 0;
    for (const std::string &top : tops)
    {
        for (const save::DirectoryEntry &system : save::list_directory(top))
        {
            if (!system.directory)
                continue;
            const std::string folder = top + "/" + system.name + "/";
            const std::vector<save::DirectoryEntry> files = save::list_directory(folder);
            // The discs of a list before the list.
            for (const bool lists : {false, true})
            {
                for (const save::DirectoryEntry &entry : files)
                {
                    const std::string path = folder + entry.name;
                    struct stat info = {};
                    if (entry.directory || !library::in_several_files(entry.name) ||
                        library::is_sheet(entry.name) == lists ||
                        ::stat(path.c_str(), &info) != 0 ||
                        library::game_bytes(path) > static_cast<std::uint64_t>(info.st_size))
                        continue;
                    removed += std::remove(path.c_str()) == 0 ? 1 : 0;
                }
            }
        }
    }
    return removed;
}

} // namespace hui::orion
