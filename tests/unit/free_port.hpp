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

// A port kept for a server that starts later: one the code under test
// starts by itself, at a moment of its own. free_port() names a port that
// was free a moment ago, and until the server binds it the system may give
// it to any socket that asks for "a port": a test's FTP server opening a
// data connection did, once in a thousand runs, and the server under test
// could not start. This one stays bound, without listening, while the
// object lives: the system gives it to nobody, a connection to it is
// refused, and a server that sets SO_REUSEADDR before it binds (ORION's
// do) still takes it and listens. That is how Linux reads SO_REUSEADDR;
// elsewhere the port is let go at once, as free_port() lets it go.
//
//   hui::testing::HeldPort port;
//   ASSERT_GT(port.port(), 0);
//   library_.key_page_port = port.port(); // the design starts its page later
class HeldPort
{
  public:
    HeldPort()
    {
#ifdef __linux__
        fd_ = ::socket(AF_INET, SOCK_STREAM, 0);
        if (fd_ < 0)
            return;
        const int on = 1;
        ::setsockopt(fd_, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        socklen_t size = sizeof(address);
        if (::bind(fd_, reinterpret_cast<const sockaddr *>(&address), sizeof(address)) == 0 &&
            ::getsockname(fd_, reinterpret_cast<sockaddr *>(&address), &size) == 0)
            port_ = ntohs(address.sin_port);
#else
        port_ = free_port();
#endif
    }
    ~HeldPort()
    {
        if (fd_ >= 0)
            ::close(fd_);
    }
    HeldPort(const HeldPort &) = delete;
    HeldPort &operator=(const HeldPort &) = delete;

    // 0 when there is none.
    int port() const
    {
        return port_;
    }

  private:
    int fd_ = -1;
    int port_ = 0;
};

} // namespace hui::testing
