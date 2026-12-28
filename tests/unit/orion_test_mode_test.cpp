// ORION Media Center - Tests: what a program that tests ORION may ask of it, and at what address.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/test_mode.hpp"

#include "core/own_address.hpp"
#include "core/save_file.hpp"
#include "fake_ftp.hpp"
#include "free_port.hpp"
#include "orion/key_page.hpp"
#include "orion/local_ftp.hpp"
#include "orion/package_server.hpp"
#include "orion/shadowmount_api.hpp"

#include <gtest/gtest.h>

#include <arpa/inet.h>
#include <filesystem>
#include <memory>
#include <netinet/in.h>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

namespace
{

using hui::orion::DevRequest;
using hui::orion::TestMode;
namespace net = hui::net;

// No player has the file; it alone is the switch, and its lines say the rest.
TEST(OrionTestMode, IsOffWithoutItsFile)
{
    const std::string dir = ::testing::TempDir() + "orion-test-mode";
    std::filesystem::remove_all(dir);
    ASSERT_TRUE(hui::save::ensure_directory(dir));
    EXPECT_FALSE(hui::orion::load_test_mode(dir).on);
    EXPECT_FALSE(hui::orion::load_test_mode(dir).quick);
    ASSERT_TRUE(hui::save::write_atomic(dir + "/test-mode.txt", "").empty());
    TestMode mode = hui::orion::load_test_mode(dir);
    EXPECT_TRUE(mode.on);
    EXPECT_FALSE(mode.quick);
    EXPECT_EQ(mode.address, "");
    ASSERT_TRUE(
        hui::save::write_atomic(dir + "/test-mode.txt", "quick\r\naddress 127.0.0.2\r\n").empty());
    mode = hui::orion::load_test_mode(dir);
    EXPECT_TRUE(mode.on);
    EXPECT_TRUE(mode.quick);
    EXPECT_EQ(mode.address, "127.0.0.2");
    std::filesystem::remove_all(dir);
}

TEST(OrionTestMode, ItsLinesComeInAnyOrderAndOthersMeanNothing)
{
    const TestMode mode =
        hui::orion::read_test_mode("  address   127.0.0.9 \n\nslowly\nquickly\n quick ");
    EXPECT_TRUE(mode.quick);
    EXPECT_EQ(mode.address, "127.0.0.9");
    EXPECT_FALSE(hui::orion::read_test_mode("quickly\nnot quick\n").quick);
    EXPECT_EQ(hui::orion::read_test_mode("address\naddressed 127.0.0.9\n").address, "");
}

// What is asked for may be of several words: it is all that stands between
// the first and the last.
TEST(OrionTestMode, ARequestIsItsVerbWhatItAsksAndItsToken)
{
    const auto parts = [](std::string_view text)
    {
        const std::optional<DevRequest> request = hui::orion::read_dev_request(text);
        return request ? request->verb + "|" + request->what + "|" + request->token +
                             (request->ended ? "|" : "...")
                       : std::string("none");
    };
    EXPECT_EQ(parts("go title/Tidal Echo 17\n"), "go|title/Tidal Echo|17|");
    EXPECT_EQ(parts("check library 20260101-101010"), "check|library|20260101-101010...");
    EXPECT_EQ(parts("quit - t1\r\n"), "quit|-|t1|");
    EXPECT_EQ(parts("  go   delete \t 5  \nand more\n"), "go|delete|5|");
    for (const char *no : {"", "\n", "go", "go 5", "go   5\n", "   ", "\ngo delete 5\n"})
        EXPECT_EQ(parts(no), "none") << no;
    // As much of a token as is remembered: a longer one would be new for ever.
    const std::string longest(63, 't');
    EXPECT_EQ(parts("quit - " + longest + "tt\n"), "quit|-|" + longest + "|");
}

// Each request is honoured once, however often ORION starts: also while one
// is left in each of the two files. They were remembered in one place, where
// the one took the other's: both came again, without end.
TEST(OrionTestMode, ARequestLeftInPlaceIsHonouredOnce)
{
    const std::string dir = ::testing::TempDir() + "orion-dev-requests";
    std::filesystem::remove_all(dir);
    ASSERT_TRUE(hui::save::ensure_directory(dir));
    const auto write = [&](const char *name, const std::string &text)
    { ASSERT_TRUE(hui::save::write_atomic(dir + "/" + name, text).empty()); };
    // The tokens of what is honoured from here on, one file's after the other's.
    const auto honoured = [](hui::orion::DevRequests &requests)
    {
        std::string all;
        for (int i = 0; i < 10; ++i)
        {
            if (const std::optional<DevRequest> request = requests.take())
                all += request->verb + request->token + " ";
        }
        return all;
    };
    const auto started = [&]()
    {
        return hui::orion::DevRequests({{dir + "/app.txt", dir + "/handled.txt"},
                                        {dir + "/state.txt", dir + "/handled-state.txt"}});
    };
    hui::orion::DevRequests first = started();
    EXPECT_EQ(honoured(first), "");
    write("app.txt", "tour library 1\n");
    write("state.txt", "check library 2\n");
    EXPECT_EQ(honoured(first), "tour1 check2 ");
    write("state.txt", "go title/Tidal Ec"); // still being written
    EXPECT_EQ(honoured(first), "");
    write("state.txt", "go title/Tidal Echo 3\n");
    EXPECT_EQ(honoured(first), "go3 ");
    hui::orion::DevRequests next = started();
    EXPECT_EQ(honoured(next), "");
    write("state.txt", "quit - 4"); // no name in it: whole without its line break
    EXPECT_EQ(honoured(next), "quit4 ");

    // One the ORION before honoured, which kept them all in the first place.
    ASSERT_TRUE(std::filesystem::remove(dir + "/handled-state.txt"));
    write("handled.txt", "5");
    write("state.txt", "check library 5\n");
    hui::orion::DevRequests updated = started();
    EXPECT_EQ(honoured(updated), "tour1 ");
    // Where nothing can be kept, it is once for as long as ORION is open.
    write("state.txt", "quit - 6\n");
    hui::orion::DevRequests lost({{dir + "/state.txt", dir + "/gone/handled.txt"}});
    EXPECT_EQ(honoured(lost), "quit6 ");
    std::filesystem::remove_all(dir);
}

// Without the switch the line does nothing, and with it only a whole one.
TEST(OrionTestMode, OnlyTheSwitchMakesAShortcutOfARequest)
{
    const auto wanted = [](bool on, std::string_view text)
    {
        TestMode mode;
        mode.on = on;
        const std::optional<DevRequest> request = hui::orion::read_dev_request(text);
        return request ? hui::orion::wanted_place(mode, *request) : std::string("no request");
    };
    EXPECT_EQ(wanted(true, "go settings/Box art 3\n"), "settings/Box art");
    EXPECT_EQ(wanted(false, "go settings/Box art 3\n"), "");
    EXPECT_EQ(wanted(true, "go title/Tidal Ec"), ""); // still being written
    EXPECT_EQ(wanted(true, "tour library 3\n"), "");
}

TEST(OrionTestMode, APlaceIsItsKindAndWhichOne)
{
    const auto parts = [](std::string_view text)
    {
        const hui::orion::TestPlace place = hui::orion::read_test_place(text);
        return place.kind + "|" + place.name;
    };
    EXPECT_EQ(parts("delete"), "delete|");
    EXPECT_EQ(parts("settings/Box art"), "settings|Box art");
    EXPECT_EQ(parts("title/Cats/Dogs"), "title|Cats/Dogs");
    EXPECT_EQ(parts(""), "|");
    EXPECT_TRUE(hui::orion::same_name("ROMM", "RomM"));
    EXPECT_TRUE(hui::orion::same_name("", ""));
    EXPECT_FALSE(hui::orion::same_name("Rom", "RomM"));
    EXPECT_FALSE(hui::orion::same_name("Tabs", "Taps"));
}

// The console's address is the process's: each test leaves the usual one.
class OwnAddress : public ::testing::Test
{
  protected:
    void TearDown() override
    {
        net::set_own_address("127.0.0.1");
    }
    static bool answers(const char *address, int port)
    {
        const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in to = {};
        to.sin_family = AF_INET;
        to.sin_port = htons(static_cast<std::uint16_t>(port));
        ::inet_pton(AF_INET, address, &to.sin_addr);
        const bool open = ::connect(fd, reinterpret_cast<const sockaddr *>(&to), sizeof(to)) == 0;
        ::close(fd);
        return open;
    }
};

// What ORION sends there are programs: never to another machine, whatever a
// file says.
TEST_F(OwnAddress, IsThisMachinesAlone)
{
    EXPECT_EQ(net::own_address_text(), "127.0.0.1");
    EXPECT_EQ(net::own_address(), htonl(INADDR_LOOPBACK));
    EXPECT_EQ(net::open_address(), htonl(INADDR_ANY));
    for (const char *other : {"", "192.0.2.20", "0.0.0.0", "128.0.0.1", "127.0.0", "localhost",
                              "127.0.0.2 ", "127.0.0.256", "::1"})
    {
        EXPECT_FALSE(net::set_own_address(other)) << other;
        EXPECT_EQ(net::own_address_text(), "127.0.0.1") << other;
    }
    ASSERT_TRUE(net::set_own_address("127.10.20.30"));
    EXPECT_EQ(net::own_address_text(), "127.10.20.30");
    EXPECT_EQ(net::own_address(), ::inet_addr("127.10.20.30"));
    EXPECT_EQ(net::open_address(), net::own_address());
}

// Two consoles on one PC: a server of the one is not found at the other's.
TEST_F(OwnAddress, IsWhereOrionsServersAnswer)
{
    ASSERT_TRUE(net::set_own_address("127.0.0.2"));
    hui::orion::PackageServer packages;
    const int port = hui::testing::free_port();
    ASSERT_GT(port, 0);
    ASSERT_TRUE(packages.start(
        "t1", 4, [](std::string *) { return std::unique_ptr<hui::orion::PackageSource>(); }, port));
    EXPECT_EQ(packages.url(), "http://127.0.0.2:" + std::to_string(port) + "/t1/package.pkg");
    EXPECT_TRUE(answers("127.0.0.2", port));
    EXPECT_FALSE(answers("127.0.0.1", port));
    packages.stop();

    hui::orion::KeyPage page;
    const int page_port = hui::testing::free_port();
    ASSERT_GT(page_port, 0);
    ASSERT_TRUE(page.start(::testing::TempDir(), page_port));
    EXPECT_TRUE(answers("127.0.0.2", page_port));
    EXPECT_FALSE(answers("127.0.0.1", page_port));
    page.stop();
    // The usual one answers the whole network, and so on each address.
    ASSERT_TRUE(net::set_own_address("127.0.0.1"));
    ASSERT_TRUE(page.start(::testing::TempDir(), page_port));
    EXPECT_TRUE(answers("127.0.0.2", page_port));
    EXPECT_TRUE(answers("127.0.0.1", page_port));
    page.stop();
}

TEST_F(OwnAddress, IsWhereTheConsolesServicesAreAsked)
{
    hui::testing::FakeFtp server; // on 127.0.0.1
    server.files["/user/app/readme.txt"] = "what is installed";
    server.start();
    ASSERT_GT(server.port(), 0);
    {
        hui::orion::LocalFtp ftp;
        EXPECT_TRUE(ftp.open(server.port()));
    }
    ASSERT_TRUE(net::set_own_address("127.0.0.2"));
    {
        hui::orion::LocalFtp ftp;
        EXPECT_FALSE(ftp.open(server.port()));
    }
    server.stop();

    // ShadowMountPlus, at the other address: it is asked there, by it.
    const int listener = ::socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in at = {};
    at.sin_family = AF_INET;
    ::inet_pton(AF_INET, "127.0.0.2", &at.sin_addr);
    socklen_t size = sizeof(at);
    ASSERT_EQ(::bind(listener, reinterpret_cast<const sockaddr *>(&at), sizeof(at)), 0);
    ASSERT_EQ(::listen(listener, 1), 0);
    ASSERT_EQ(::getsockname(listener, reinterpret_cast<sockaddr *>(&at), &size), 0);
    std::string asked;
    std::thread answering(
        [&]()
        {
            const int fd = ::accept(listener, nullptr, nullptr);
            char chunk[4096];
            while (asked.find("\r\n\r\n") == std::string::npos)
            {
                const ssize_t got = ::recv(fd, chunk, sizeof(chunk), 0);
                if (got <= 0)
                    break;
                asked.append(chunk, static_cast<std::size_t>(got));
            }
            const std::string answer = "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nup";
            ::send(fd, answer.data(), answer.size(), MSG_NOSIGNAL);
            ::close(fd);
        });
    std::string body;
    std::string error;
    EXPECT_TRUE(
        hui::orion::shadowmount_request(ntohs(at.sin_port), "/api/v1/games", "", &body, &error))
        << error;
    ::shutdown(listener, SHUT_RDWR); // had it not been asked, the thread would wait on
    answering.join();
    ::close(listener);
    EXPECT_EQ(body, "up");
    EXPECT_NE(asked.find("\r\nHost: 127.0.0.2\r\n"), std::string::npos) << asked;
}

} // namespace
