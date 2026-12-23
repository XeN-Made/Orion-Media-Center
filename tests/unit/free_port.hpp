// ORION Media Center - Test helper: a port for a test's own server.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

namespace hui::testing
{

// A port nothing listened on a moment ago, for a server that binds its own.
// Never a number written down in a test: two runs of the suite at once (the
// tests and the race check, two checkouts) would then fight over it, and the
// one that lost failed for no fault of the code. 0 when there is none.
//
//   const int port = hui::testing::free_port();
//   ASSERT_GT(port, 0);
//   ASSERT_TRUE(server.start(..., port));
inline int free_port()
{
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0)
        return 0;
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t size = sizeof(address);
    int port = 0;
    if (::bind(fd, reinterpret_cast<const sockaddr *>(&address), sizeof(address)) == 0 &&
        ::getsockname(fd, reinterpret_cast<sockaddr *>(&address), &size) == 0)
        port = ntohs(address.sin_port);
    ::close(fd);
    return port;
}

} // namespace hui::testing
