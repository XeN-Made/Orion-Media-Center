// ORION Media Center - Tests: the package server, as the console's installer would ask it.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/package_server.hpp"

#include "free_port.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <arpa/inet.h>
#include <atomic>
#include <chrono>
#include <memory>
#include <netinet/in.h>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

namespace
{

using hui::orion::PackageServer;
using hui::orion::PackageSource;

// Byte i of the file is i % 251: any slice can be checked.
class Pattern : public PackageSource
{
  public:
    explicit Pattern(std::uint64_t size) : size_(size)
    {
    }
    long long read(std::uint64_t offset, void *buffer, std::size_t count) override
    {
        if (offset >= size_)
            return 0;
        const std::size_t n =
            static_cast<std::size_t>(std::min<std::uint64_t>(count, size_ - offset));
        auto *bytes = static_cast<unsigned char *>(buffer);
        for (std::size_t i = 0; i < n; ++i)
            bytes[i] = static_cast<unsigned char>((offset + i) % 251);
        return static_cast<long long>(n);
    }

  private:
    std::uint64_t size_;
};

// A file on a network drive that gives its first bytes and then goes away.
class GoesAway : public PackageSource
{
  public:
    explicit GoesAway(const std::atomic<bool> &away) : away_(away)
    {
    }
    long long read(std::uint64_t offset, void *buffer, std::size_t count) override
    {
        return away_ ? -1 : whole_.read(offset, buffer, count);
    }
    std::string said() const override
    {
        return "the PC is asleep";
    }

  private:
    const std::atomic<bool> &away_;
    Pattern whole_{100};
};

// A connection to it, as the installer opens one.
int connected(int port)
{
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in to = {};
    to.sin_family = AF_INET;
    to.sin_port = htons(static_cast<std::uint16_t>(port));
    to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    EXPECT_EQ(::connect(fd, reinterpret_cast<const sockaddr *>(&to), sizeof(to)), 0);
    return fd;
}

// One request on a fresh connection; the whole answer back.
std::string ask(int port, const std::string &request)
{
    const int fd = connected(port);
    const std::string sent = request + "Connection: close\r\n\r\n";
    ::send(fd, sent.data(), sent.size(), 0);
    ::shutdown(fd, SHUT_WR);
    std::string answer;
    char chunk[65536];
    for (;;)
    {
        const ssize_t got = ::recv(fd, chunk, sizeof(chunk), 0);
        if (got <= 0)
            break;
        answer.append(chunk, static_cast<std::size_t>(got));
    }
    ::close(fd);
    return answer;
}

std::string body_of(const std::string &answer)
{
    const std::size_t end = answer.find("\r\n\r\n");
    return end == std::string::npos ? std::string() : answer.substr(end + 4);
}

TEST(PackageServer, ReadsRangesAsTheyAreWritten)
{
    std::uint64_t first = 0;
    std::uint64_t last = 0;
    EXPECT_TRUE(hui::orion::parse_range("bytes=100-199", 1000, &first, &last));
    EXPECT_EQ(first, 100u);
    EXPECT_EQ(last, 199u);
    EXPECT_TRUE(hui::orion::parse_range("bytes=900-", 1000, &first, &last));
    EXPECT_EQ(last, 999u);
    EXPECT_TRUE(hui::orion::parse_range("bytes=-100", 1000, &first, &last));
    EXPECT_EQ(first, 900u);
    EXPECT_TRUE(hui::orion::parse_range("bytes=990-5000", 1000, &first, &last));
    EXPECT_EQ(last, 999u); // cut at the end
    EXPECT_FALSE(hui::orion::parse_range("bytes=1000-", 1000, &first, &last));
    EXPECT_FALSE(hui::orion::parse_range("bytes=0-1,5-6", 1000, &first, &last));
    EXPECT_FALSE(hui::orion::parse_range("items=0-1", 1000, &first, &last));
}

// HEAD for the size, ranges as the installer asks them, the whole file,
// and nothing but the one path.
TEST(PackageServer, ServesTheOnePackageInRanges)
{
    constexpr std::uint64_t kSize = 3u * 1024u * 1024u + 17u;
    PackageServer server;
    int opened = 0;
    const int port = hui::testing::free_port();
    ASSERT_GT(port, 0);
    ASSERT_TRUE(server.start(
        "t42", kSize,
        [&](std::string *)
        {
            ++opened;
            return std::make_unique<Pattern>(kSize);
        },
        port));
    EXPECT_EQ(server.url(), "http://127.0.0.1:" + std::to_string(port) + "/t42/package.pkg");

    const std::string head = ask(port, "HEAD /t42/package.pkg HTTP/1.1\r\n");
    EXPECT_EQ(head.rfind("HTTP/1.1 200 OK", 0), 0u);
    EXPECT_NE(head.find("Content-Length: " + std::to_string(kSize)), std::string::npos);
    EXPECT_NE(head.find("Accept-Ranges: bytes"), std::string::npos);
    EXPECT_TRUE(body_of(head).empty());

    const std::string part =
        ask(port, "GET /t42/package.pkg HTTP/1.1\r\nRange: bytes=1048570-1048585\r\n");
    EXPECT_EQ(part.rfind("HTTP/1.1 206 Partial Content", 0), 0u);
    EXPECT_NE(part.find("Content-Range: bytes 1048570-1048585/" + std::to_string(kSize)),
              std::string::npos);
    const std::string bytes = body_of(part);
    ASSERT_EQ(bytes.size(), 16u);
    for (std::size_t i = 0; i < bytes.size(); ++i)
        EXPECT_EQ(static_cast<unsigned char>(bytes[i]), (1048570u + i) % 251u);

    const std::string whole = body_of(ask(port, "GET /t42/package.pkg HTTP/1.1\r\n"));
    ASSERT_EQ(whole.size(), kSize);
    EXPECT_EQ(static_cast<unsigned char>(whole[kSize - 1]), (kSize - 1) % 251u);
    EXPECT_EQ(server.sent(), kSize + 16u);
    EXPECT_GE(opened, 2);

    EXPECT_EQ(ask(port, "GET /other/package.pkg HTTP/1.1\r\n").rfind("HTTP/1.1 404", 0), 0u);
    EXPECT_EQ(ask(port, "GET /t42/package.pkg HTTP/1.1\r\nRange: bytes=99999999-\r\n")
                  .rfind("HTTP/1.1 416", 0),
              0u);
    server.stop();
    EXPECT_FALSE(server.running());
}

TEST(PackageServer, TakesAnAbsoluteAddressAndSaysWhatItWasAsked)
{
    using hui::orion::request_path;
    EXPECT_EQ(request_path("GET /t1/package.pkg HTTP/1.1"), "/t1/package.pkg");
    EXPECT_EQ(request_path("GET /t1/package.pkg?x=1 HTTP/1.1"), "/t1/package.pkg");
    EXPECT_EQ(request_path("GET http://127.0.0.1:9063/t1/package.pkg HTTP/1.1"), "/t1/package.pkg");
    EXPECT_EQ(request_path("GET http://127.0.0.1:9063 HTTP/1.1"), "/");
    EXPECT_EQ(request_path("nonsense"), "");

    PackageServer server;
    const int port = hui::testing::free_port();
    ASSERT_GT(port, 0);
    ASSERT_TRUE(server.start(
        "t7", 100, [](std::string *) { return std::make_unique<Pattern>(100); }, port));
    // The installer asks by the whole address it was given.
    const std::string address = "http://127.0.0.1:" + std::to_string(port) + "/t7/package.pkg";
    const std::string head = ask(port, "HEAD " + address + " HTTP/1.1\r\n");
    EXPECT_EQ(head.rfind("HTTP/1.1 200 OK", 0), 0u);
    EXPECT_NE(head.find("Last-Modified: Wed, 01 Jan 2025 00:00:00 GMT"), std::string::npos);
    EXPECT_NE(head.find("Date: "), std::string::npos);
    ask(port, "GET /t7/package.pkg.crc HTTP/1.1\r\n");
    ask(port, "GET /t7/package.pkg HTTP/1.1\r\nRange: bytes=10-19\r\n");
    const std::vector<std::string> requests = server.requests();
    ASSERT_EQ(requests.size(), 3u);
    EXPECT_EQ(requests[0], "HEAD " + address + " HTTP/1.1 -> 200");
    EXPECT_EQ(requests[1], "GET /t7/package.pkg.crc HTTP/1.1 -> 404");
    EXPECT_EQ(requests[2], "GET /t7/package.pkg HTTP/1.1 -> 206 10-19");
    server.stop();
}

// The installer sees a connection end and no more, whatever the network drive
// is about: the server keeps what its file said, until it is read again. A
// file that cannot be opened, one that stops, one that is shorter than it was.
TEST(PackageServer, KnowsWhatKeepsItsFileFromBeingRead)
{
    PackageServer server;
    std::atomic<bool> there{false};
    std::atomic<bool> away{false};
    std::atomic<bool> silent{false};
    std::atomic<std::uint64_t> size{100};
    const auto open = [&](std::string *error) -> std::unique_ptr<PackageSource>
    {
        if (!there)
        {
            *error = silent ? "" : "no such share";
            return nullptr;
        }
        if (size < 100)
            return std::make_unique<Pattern>(size);
        return std::make_unique<GoesAway>(away);
    };
    const int port = hui::testing::free_port();
    ASSERT_GT(port, 0);
    ASSERT_TRUE(server.start("t11", 100, open, port));
    const std::string request = "GET /t11/package.pkg HTTP/1.1\r\n";
    EXPECT_EQ(server.trouble().what, "");
    EXPECT_EQ(server.trouble().seconds, 0);
    EXPECT_EQ(body_of(ask(port, request)), "");
    EXPECT_EQ(server.trouble().what, "no such share");
    silent = true; // nothing said at all is no answer
    ask(port, request);
    EXPECT_EQ(server.trouble().what, "no answer");
    there = true;
    EXPECT_EQ(body_of(ask(port, request)).size(), 100u);
    EXPECT_EQ(server.trouble().what, "") << "it was read";
    away = true;
    EXPECT_EQ(body_of(ask(port, request)), "");
    EXPECT_EQ(server.trouble().what, "the PC is asleep");
    away = false;
    size = 60;
    EXPECT_EQ(body_of(ask(port, request)).size(), 60u);
    EXPECT_EQ(server.trouble().what, "ends early");
    // How long it has lasted counts from the first of them.
    std::this_thread::sleep_for(std::chrono::milliseconds(1100));
    there = false;
    ask(port, request);
    EXPECT_EQ(server.trouble().what, "no answer");
    EXPECT_GE(server.trouble().seconds, 1);
    // The next package starts with none.
    server.stop();
    ASSERT_TRUE(server.start("t12", 100, open, port));
    EXPECT_EQ(server.trouble().what, "");
    server.stop();
}

// The installer may open a connection for every piece of a package, which
// is thousands for a game: the threads of those that are over are let go of
// as the next one comes, not kept until it is whole.
TEST(PackageServer, LetsGoOfConnectionsThatAreOver)
{
    PackageServer server;
    const int port = hui::testing::free_port();
    ASSERT_GT(port, 0);
    ASSERT_TRUE(server.start(
        "t9", 100, [](std::string *) { return std::make_unique<Pattern>(100); }, port));
    EXPECT_FALSE(server.closed());
    int most = 0;
    for (int i = 0; i < 60; ++i)
    {
        EXPECT_EQ(body_of(ask(port, "GET /t9/package.pkg HTTP/1.1\r\n")).size(), 100u);
        most = std::max(most, server.held());
    }
    EXPECT_LT(most, 20);
    server.close();
    EXPECT_FALSE(server.running());
    server.stop();
    EXPECT_TRUE(server.closed());
}

// One that is paused goes on where it was, however long nothing could be sent.
TEST(PackageServer, APausedDownloadGoesOn)
{
    constexpr std::uint64_t kSize = 16u << 20; // more than a connection holds
    PackageServer server;
    server.send_wait_ms = 20; // it gives up often in the time below
    const int port = hui::testing::free_port();
    ASSERT_GT(port, 0);
    ASSERT_TRUE(server.start(
        "t10", kSize, [&](std::string *) { return std::make_unique<Pattern>(kSize); }, port));
    const int installer = connected(port);
    const std::string request = "GET /t10/package.pkg HTTP/1.1\r\n\r\n";
    EXPECT_EQ(::send(installer, request.data(), request.size(), 0),
              static_cast<ssize_t>(request.size()));
    ::shutdown(installer, SHUT_WR);
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    EXPECT_LT(server.sent(), kSize);
    std::string answer;
    std::vector<char> chunk(1u << 18);
    for (;;)
    {
        const ssize_t got = ::recv(installer, chunk.data(), chunk.size(), 0);
        if (got <= 0)
            break;
        answer.append(chunk.data(), static_cast<std::size_t>(got));
    }
    ::close(installer);
    const std::string body = body_of(answer);
    ASSERT_EQ(body.size(), kSize);
    EXPECT_EQ(static_cast<unsigned char>(body.back()), (kSize - 1) % 251);
    EXPECT_EQ(server.sent(), kSize);
    server.stop();
}

// A download the player has paused keeps its connection and reads nothing.
// ORION gives up on it after ten minutes: the server ends then, and does not
// wait for an installer that may read on some other day.
TEST(PackageServer, StopsWhileNobodyReads)
{
    constexpr std::uint64_t kSize = 64u << 20; // far more than a connection holds
    PackageServer server;
    std::atomic<bool> opened{false};
    const int port = hui::testing::free_port();
    ASSERT_GT(port, 0);
    ASSERT_TRUE(server.start(
        "t8", kSize,
        [&](std::string *)
        {
            opened = true;
            return std::make_unique<Pattern>(kSize);
        },
        port));
    const int installer = connected(port);
    const std::string request = "GET /t8/package.pkg HTTP/1.1\r\n\r\n";
    EXPECT_EQ(::send(installer, request.data(), request.size(), 0),
              static_cast<ssize_t>(request.size()));
    for (int tries = 0; tries < 500 && !opened; ++tries)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    // Until no more of it fits into the connection.
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    EXPECT_LT(server.sent(), kSize);
    std::atomic<bool> stopped{false};
    std::thread stopping(
        [&]()
        {
            server.stop();
            stopped = true;
        });
    for (int tries = 0; tries < 500 && !stopped; ++tries)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    EXPECT_TRUE(stopped) << "it waits for the installer to read";
    ::close(installer); // which lets go of a server that does wait
    stopping.join();
}

} // namespace
