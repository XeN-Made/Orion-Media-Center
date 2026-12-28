// ORION Media Center - Tests: a file a network drive refuses, told from a drive that is gone.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/smb_errors.hpp"

#include <gtest/gtest.h>

namespace
{

using hui::smb_broke_off;
using hui::smb_no_such_file;
using hui::smb_not_reached;
using hui::smb_server_gone;

// What libsmb2 says of a connection that broke, in sentences of its own.
constexpr const char *kBroken[] = {
    "smb2_service failed with : Read from socket failed, errno:54. Closing socket.",
    "smb2_service: POLLHUP, socket error.",
    "Read from socket failed, errno:54. Closing socket.",
    "Error when writing to socket :32 Broken pipe",
    "Poll failed",
};

TEST(SmbErrors, ABrokenConnectionIsTheServerGone)
{
    for (const char *error : kBroken)
    {
        EXPECT_TRUE(smb_broke_off(error)) << error;
        EXPECT_TRUE(smb_server_gone(error)) << error;
    }
}

// An answer that never came, or that says the PC was started again meanwhile.
// Nothing said at all is no answer either.
TEST(SmbErrors, NoAnswerIsTheServerGone)
{
    for (const char *error :
         {"", "no answer", "Timeout expired and no connection exists\n",
          "Read/Write failed with (0xc00000b5) SMB2_STATUS_IO_TIMEOUT",
          "Open failed with (0xc000000c) STATUS_CONNECTION_DISCONNECTED",
          "Open failed with (0xc000020d) STATUS_CONNECTION_RESET",
          "Close failed with (0xc0000241) STATUS_CONNECTION_ABORTED",
          "Query directory failed with (0xc00000c9) STATUS_NETWORK_NAME_DELETED",
          "Session setup failed with (0xc0000203) STATUS_USER_SESSION_DELETED"})
    {
        EXPECT_TRUE(smb_server_gone(error)) << error;
        EXPECT_FALSE(smb_broke_off(error)) << error;
    }
}

// It is on and nothing listens there, or there is no way to it.
TEST(SmbErrors, AConnectionThatNeverCameAboutIsNotReached)
{
    for (const char *error :
         {"Socket connect failed with 61", "Connect failed with errno : No route to host(65)"})
    {
        EXPECT_TRUE(smb_not_reached(error)) << error;
        EXPECT_FALSE(smb_broke_off(error)) << error;
    }
    EXPECT_FALSE(smb_not_reached("Timeout expired and no connection exists"));
    EXPECT_FALSE(smb_not_reached("Tree Connect failed with (0xc00000cc) STATUS_BAD_NETWORK_NAME"));
}

// A file it does not hand over is an answer: the next one may be read.
TEST(SmbErrors, ARefusalIsAnAnswer)
{
    for (const char *error :
         {"Open failed with (0xc0000022) STATUS_ACCESS_DENIED.",
          "Open failed with (0xc0000043) STATUS_SHARING_VIOLATION",
          "Open failed with (0xc0000034) STATUS_OBJECT_NAME_NOT_FOUND",
          "Session setup failed with (0xc000006d) STATUS_LOGON_FAILURE", "ends early",
          "could not write /data/homebrew (disk full?)", "stopped"})
    {
        EXPECT_FALSE(smb_server_gone(error)) << error;
        EXPECT_FALSE(smb_broke_off(error)) << error;
    }
}

TEST(SmbErrors, AFileThatIsNotThereIsToldFromTheRest)
{
    for (const char *error :
         {"roms/Fen 2.bin: Open failed with (0xc0000034) STATUS_OBJECT_NAME_NOT_FOUND.",
          "roms/cd/Fen.bin: Open failed with (0xc000003a) STATUS_OBJECT_PATH_NOT_FOUND.",
          "roms/Fen: 2.bin: Open failed with (0xc0000033) STATUS_OBJECT_NAME_INVALID.",
          "Open failed with (0xc000000f) STATUS_NO_SUCH_FILE."})
    {
        EXPECT_TRUE(smb_no_such_file(error)) << error;
        EXPECT_FALSE(smb_server_gone(error)) << error;
    }
    for (const char *error :
         {"", "Open failed with (0xc0000022) STATUS_ACCESS_DENIED.",
          "Timeout expired and no connection exists", "could not write the file (disk full?)"})
        EXPECT_FALSE(smb_no_such_file(error)) << error;
}

} // namespace
