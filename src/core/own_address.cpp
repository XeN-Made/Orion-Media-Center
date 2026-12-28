// ORION Media Center - The address the console knows itself by.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/own_address.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>

#include <atomic>
#include <string>

namespace hui::net
{

namespace
{

// Set by the program's own thread and read by those that connect.
std::atomic<std::uint32_t> &chosen()
{
    static std::atomic<std::uint32_t> address{INADDR_LOOPBACK};
    return address;
}

} // namespace

std::uint32_t own_address()
{
    return htonl(chosen().load());
}

std::string own_address_text()
{
    const std::uint32_t address = chosen().load();
    std::string text;
    for (int shift = 24; shift >= 0; shift -= 8)
        text += std::to_string((address >> shift) & 0xffu) + (shift > 0 ? "." : "");
    return text;
}

bool set_own_address(std::string_view text)
{
    in_addr address = {};
    if (::inet_pton(AF_INET, std::string(text).c_str(), &address) != 1 ||
        ntohl(address.s_addr) >> 24 != 127)
        return false;
    chosen().store(ntohl(address.s_addr));
    return true;
}

std::uint32_t open_address()
{
    return chosen().load() == INADDR_LOOPBACK ? htonl(INADDR_ANY) : own_address();
}

} // namespace hui::net
