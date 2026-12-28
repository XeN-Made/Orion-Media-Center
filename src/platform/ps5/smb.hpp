// ORION Media Center - SMB shares: listing and copying files off a Windows share or a NAS.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace hui::sys
{

// Who ORION is to a share. An empty user signs in as a guest.
struct SmbLogin
{
    std::string server; // "192.168.1.20" or "nas"
    std::string share;  // "games"
    std::string user;
    std::string password;
    std::string domain; // usually empty (a workgroup)
};

struct SmbEntry
{
    std::string path; // from the folder listed, "/" between folders: "gba/Moon Garden.gba"
    bool directory = false;
    std::uint64_t size = 0;
};

// What is in a folder of the share ("" its top, "roms/gba" deeper), and in
// its folders down to `depth` more levels (0: the folder alone). At most
// `most` entries; hidden names (".x") are left out, and so is what the
// computer keeps for itself (save::is_computers_own). A server that goes away
// half way is an error, and no shorter list. Blocking: call it from a worker
// thread. On a PC it always says there is no network.
bool smb_list(const SmbLogin &login, const std::string &folder, int depth, std::size_t most,
              std::vector<SmbEntry> *entries, std::string *error);

// A file of the share copied to `local` (through <local>.part, renamed when
// whole); *done counts the bytes so far, and *cancel set stops it. Blocking.
bool smb_download(const SmbLogin &login, const std::string &path, const std::string &local,
                  std::atomic<std::uint64_t> *done, const std::atomic<bool> *cancel,
                  std::string *error);

// One file of a share open for reading at any place, through a connection
// of its own: what the package server streams from. Not shared between
// threads.
class SmbFile
{
  public:
    SmbFile();
    ~SmbFile();
    SmbFile(const SmbFile &) = delete;
    SmbFile &operator=(const SmbFile &) = delete;

    bool open(const SmbLogin &login, const std::string &path, std::string *error);
    std::uint64_t size() const
    {
        return size_;
    }
    // Up to `count` bytes from `offset`; how many were read, or -1.
    long long read(std::uint64_t offset, void *buffer, std::size_t count);
    // Why the last read that failed did.
    std::string said() const;
    void close();

  private:
    struct Open;
    Open *open_ = nullptr;
    std::uint64_t size_ = 0;
};

// A machine answering SMB on the local network.
struct SmbServer
{
    std::string address; // "192.168.1.20"
    std::string name;    // its Windows (NetBIOS) name, when it says: "MEDIA-PC"
};

// The machines on the console's local network (`own` is the console's
// address, "192.168.1.30") that answer a NetBIOS query for the workgroup,
// with their names. About two seconds. *trace says what was found. Blocking.
// On a PC: none.
// `step`, when given, hears each step as it starts.
std::vector<SmbServer> smb_find_servers(const std::string &own, std::string *trace,
                                        const std::function<void(const std::string &)> &step = {});

// The folders a server shares with this user (login.share is not used):
// disk shares only, not the hidden ones ending in "$". Blocking.
bool smb_shares(const SmbLogin &login, std::vector<std::string> *shares, std::string *error);

} // namespace hui::sys
