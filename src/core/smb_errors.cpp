// ORION Media Center - What the SMB library's errors mean: a file refused, or the server gone.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/smb_errors.hpp"

#include <algorithm>
#include <cstddef>
#include <iterator>

namespace hui
{
namespace
{

// How libsmb2 begins what it says of a PC that went to sleep or off the network.
constexpr std::string_view kBroken[] = {
    "smb2_service",
    "Read from socket failed",
    "Error when writing to socket",
    "Poll failed",
};

// And of one that it cannot connect to.
constexpr std::string_view kNotReached[] = {
    "Socket connect failed",
    "Connect failed with errno",
};

// No answer in time, as libsmb2 has it, and the names SMB has for a broken
// connection in answers the server still gave.
constexpr std::string_view kGone[] = {
    "Timeout expired",
    "STATUS_IO_TIMEOUT",
    "STATUS_CONNECTION_RESET",
    "STATUS_CONNECTION_DISCONNECTED",
    "STATUS_CONNECTION_ABORTED",
    "STATUS_NETWORK_NAME_DELETED",
    "STATUS_USER_SESSION_DELETED",
};

// A folder of the path may be missing too, and Windows calls a name that no
// file can have ("Night: Drive.bin") invalid.
constexpr std::string_view kNoSuchFile[] = {
    "STATUS_OBJECT_NAME_NOT_FOUND",
    "STATUS_OBJECT_PATH_NOT_FOUND",
    "STATUS_OBJECT_NAME_INVALID",
    "STATUS_NO_SUCH_FILE",
};

template <std::size_t kCount>
bool begins_as_one_of(std::string_view error, const std::string_view (&starts)[kCount])
{
    return std::any_of(std::begin(starts), std::end(starts),
                       [error](std::string_view start) { return error.starts_with(start); });
}

template <std::size_t kCount>
bool names_one_of(std::string_view error, const std::string_view (&names)[kCount])
{
    return std::any_of(std::begin(names), std::end(names), [error](std::string_view name)
                       { return error.find(name) != std::string_view::npos; });
}

} // namespace

bool smb_broke_off(std::string_view error)
{
    return begins_as_one_of(error, kBroken);
}

bool smb_not_reached(std::string_view error)
{
    return begins_as_one_of(error, kNotReached);
}

bool smb_server_gone(std::string_view error)
{
    return error.empty() || error == "no answer" || smb_broke_off(error) ||
           names_one_of(error, kGone);
}

bool smb_no_such_file(std::string_view error)
{
    return names_one_of(error, kNoSuchFile);
}

} // namespace hui
