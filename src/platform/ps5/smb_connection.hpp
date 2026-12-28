// ORION Media Center - One signed-in SMB connection: the share listing's and the game copier's.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "platform/ps5/smb.hpp"

#include <cstddef>
#include <string>
#include <vector>

struct smb2_context;
struct smb2fh;

namespace hui::sys
{

// Console only (libsmb2). Closed when it goes.
class SmbConnection
{
  public:
    SmbConnection() = default;
    SmbConnection(const SmbConnection &) = delete;
    SmbConnection &operator=(const SmbConnection &) = delete;
    ~SmbConnection();

    bool open(const SmbLogin &login, std::string *error);
    smb2_context *get() const
    {
        return smb2_;
    }
    // Why the call before it failed: libsmb2's last error, or "no answer".
    // Asked after every call that failed: it is what gone() goes by.
    std::string said();
    // The PC or the NAS has gone (core/smb_errors.hpp). Each call more would
    // wait 20 s for it as well, and the end of a copy off a PC that was
    // switched off took a minute: closing the file and the goodbye are left
    // out then, and the context lets go of everything by itself.
    bool gone() const
    {
        return gone_;
    }
    // A file opened through get(), or none.
    void close(smb2fh *file);
    // As smb_list, through this connection. `whole` is for a copy, which must
    // leave nothing out without a word: hidden files are listed too, and a
    // folder that cannot be read, or more than `most`, is an error. A server
    // that goes away half way is one for either.
    bool list(const std::string &folder, const std::string &prefix, int depth, std::size_t most,
              std::vector<SmbEntry> *entries, std::string *error, bool whole = false);

  private:
    // What a link leads to: a folder or a file, and its size. False when it
    // leads nowhere.
    bool follow(const std::string &path, SmbEntry *entry, std::string *error);

    smb2_context *smb2_ = nullptr;
    bool connected_ = false;
    bool gone_ = false;
};

} // namespace hui::sys
