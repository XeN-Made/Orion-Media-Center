// ORION Media Center - Tests: the small FTP client, with a fake server.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/local_ftp.hpp"

#include "fake_ftp.hpp"

#include <gtest/gtest.h>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

namespace hui
{
namespace
{

TEST(LocalFtp, ReadsReplies)
{
    std::size_t end = 0;
    EXPECT_EQ(orion::reply_code("220 ready\r\n", &end), 220);
    EXPECT_EQ(end, 11u);
    EXPECT_EQ(orion::reply_code("230-welcome\r\nmore\r\n", &end), 0); // not finished yet
    EXPECT_EQ(orion::reply_code("230-welcome\r\nmore\r\n230 in\r\n", &end), 230);
    EXPECT_EQ(orion::reply_code("150 sending", &end), 0); // no line end yet
    EXPECT_EQ(orion::passive_port("227 Entering Passive Mode (127,0,0,1,4,1)"), 1025);
    EXPECT_EQ(orion::passive_port("227 Passive (192,168,4,41,200,13)."), 200 * 256 + 13);
    EXPECT_EQ(orion::passive_port("500 no"), 0);
    EXPECT_EQ(orion::passive_port("227 (1,2,3)"), 0);
}

TEST(LocalFtp, ReadsTheSizeAReplyNames)
{
    std::uint64_t size = 7;
    EXPECT_TRUE(orion::reply_size("213 1048576\r\n", &size));
    EXPECT_EQ(size, 1048576u);
    EXPECT_TRUE(orion::reply_size("213 0\r\n", &size));
    EXPECT_EQ(size, 0u);
    EXPECT_TRUE(orion::reply_size("213-status\r\n213 12 \r\n", &size)); // the last line's
    EXPECT_EQ(size, 12u);
    EXPECT_TRUE(orion::reply_size("213 9999999999999999999", &size)); // nineteen digits
    EXPECT_EQ(size, 9999999999999999999u);
    // What names none leaves the number alone.
    size = 7;
    for (const char *reply : {"", "213", "213 ", "213 \r\n", "213 12a\r\n", "213 -5\r\n",
                              "213 1 2\r\n", "550 no such file\r\n", "550 12\r\n", "212 7\r\n",
                              "2130 5\r\n", "213 10000000000000000000\r\n", "12\r\n"})
    {
        EXPECT_FALSE(orion::reply_size(reply, &size)) << reply;
        EXPECT_EQ(size, 7u) << reply;
    }
}

// A folder listing, as the console's server sends it: folders told from
// files, names with spaces whole, the folder itself and its parent left out.
TEST(LocalFtp, ReadsAFolderListing)
{
    const std::vector<orion::FtpEntry> entries =
        orion::parse_mlsd("type=cdir;modify=20261022; .\r\n"
                          "type=pdir;modify=20261022; ..\r\n"
                          "type=dir;size=65536;modify=20261022; PPSA90150\r\n"
                          "type=file;size=12;modify=20261022; Quiet Bay (USA).iso\r\n"
                          "Type=Dir;Size=0; CUSA90151\n"
                          "no facts here\r\n");
    ASSERT_EQ(entries.size(), 3u); // the line without facts is no entry
    EXPECT_EQ(entries[0].name, "PPSA90150");
    EXPECT_TRUE(entries[0].folder);
    EXPECT_EQ(entries[1].name, "Quiet Bay (USA).iso");
    EXPECT_FALSE(entries[1].folder);
    EXPECT_EQ(entries[1].size, 12u); // how a replaced picture is noticed
    EXPECT_EQ(entries[2].name, "CUSA90151");
    EXPECT_TRUE(entries[2].folder);
}

// A listening socket on the loopback, and its port.
int listen_on(int *port)
{
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    ::bind(fd, reinterpret_cast<sockaddr *>(&address), sizeof(address));
    ::listen(fd, 1);
    socklen_t length = sizeof(address);
    ::getsockname(fd, reinterpret_cast<sockaddr *>(&address), &length);
    *port = ntohs(address.sin_port);
    return fd;
}

std::string read_line(int fd)
{
    std::string line;
    char c = 0;
    while (::recv(fd, &c, 1, 0) == 1 && c != '\n')
        line += c;
    return line;
}

void say(int fd, const std::string &text)
{
    ::send(fd, text.data(), text.size(), 0);
}

TEST(LocalFtp, FetchesAFileAndHearsAMissingOne)
{
    int port = 0;
    const int server = listen_on(&port);
    std::thread fake(
        [server]
        {
            const int control = ::accept(server, nullptr, nullptr);
            say(control, "220 ftpsrv\r\n");
            read_line(control); // USER
            say(control, "331 password\r\n");
            read_line(control); // PASS
            say(control, "230-welcome\r\n230 in\r\n");
            read_line(control); // TYPE I
            say(control, "200 binary\r\n");
            for (int file = 0; file < 2; ++file)
            {
                read_line(control); // PASV
                int data_port = 0;
                const int data_server = listen_on(&data_port);
                say(control, "227 Entering Passive Mode (127,0,0,1," +
                                 std::to_string(data_port / 256) + "," +
                                 std::to_string(data_port % 256) + ")\r\n");
                const int data = ::accept(data_server, nullptr, nullptr);
                const std::string retr = read_line(control);
                if (retr.find("pic0.png") != std::string::npos)
                {
                    say(control, "150 sending\r\n");
                    say(data, "PNGDATA");
                    ::close(data);
                    say(control, "226 done\r\n");
                }
                else
                {
                    ::close(data);
                    say(control, "550 no such file\r\n");
                }
                ::close(data_server);
            }
            read_line(control); // QUIT
            ::close(control);
        });

    orion::LocalFtp ftp;
    ASSERT_TRUE(ftp.open(port));
    std::string bytes;
    EXPECT_TRUE(ftp.get("/user/appmeta/PPSA08560/pic0.png", 1024, &bytes));
    EXPECT_EQ(bytes, "PNGDATA");
    EXPECT_FALSE(ftp.get("/user/appmeta/PPSA08560/pic1.png", 1024, &bytes));
    EXPECT_TRUE(bytes.empty());
    ftp.close();
    fake.join();
    ::close(server);
}

// "The server has none" and "no answer" are different things, and only the
// first may be written down (orion/backdrop_copies.hpp).
TEST(LocalFtp, TellsNoSuchFileFromNoAnswer)
{
    const auto icon = [](const char *id)
    { return "/user/appmeta/" + std::string(id) + "/icon0.png"; };
    testing::FakeFtp server;
    server.files[icon("PPSA90001")] = "PNG";
    server.files[icon("PPSA90002")] = ""; // empty: of no use
    server.files[icon("PPSA90003")] = "PNG";
    server.busy.insert(icon("PPSA90003"));
    server.files[icon("PPSA90004")] = std::string(64, 'x'); // past the limit asked with
    server.hang_up_at = icon("PPSA90005");
    server.start();

    orion::LocalFtp ftp;
    ASSERT_TRUE(ftp.open(server.port()));
    std::string bytes;
    EXPECT_TRUE(ftp.get(icon("PPSA90001"), 32, &bytes));
    EXPECT_EQ(bytes, "PNG");
    EXPECT_FALSE(ftp.answered_none());
    // No such file, an empty one, one too large: answers.
    EXPECT_FALSE(ftp.get("/user/appmeta/PPSA90001/pic0.png", 32, &bytes));
    EXPECT_TRUE(ftp.answered_none());
    EXPECT_FALSE(ftp.get(icon("PPSA90002"), 32, &bytes));
    EXPECT_TRUE(ftp.answered_none());
    EXPECT_FALSE(ftp.get(icon("PPSA90004"), 32, &bytes));
    EXPECT_TRUE(ftp.answered_none());
    EXPECT_TRUE(bytes.empty());
    // Busy: no answer, and the connection stands.
    EXPECT_FALSE(ftp.get(icon("PPSA90003"), 32, &bytes));
    EXPECT_FALSE(ftp.answered_none());
    EXPECT_TRUE(ftp.connected());
    // Folders: listed, and "no such folder" is an answer too.
    std::vector<orion::FtpEntry> entries;
    ASSERT_TRUE(ftp.list("/user/appmeta/PPSA90001", &entries));
    ASSERT_EQ(entries.size(), 1u);
    EXPECT_EQ(entries[0].name, "icon0.png");
    EXPECT_EQ(entries[0].size, 3u);
    EXPECT_FALSE(ftp.list("/user/appmeta/PPSA90009", &entries));
    EXPECT_TRUE(ftp.answered_none());
    // The server goes away mid-question: no answer, and no connection.
    EXPECT_FALSE(ftp.get(icon("PPSA90005"), 32, &bytes));
    EXPECT_FALSE(ftp.answered_none());
    EXPECT_FALSE(ftp.connected());
    // Nothing more is asked, and nothing more is known.
    EXPECT_FALSE(ftp.get(icon("PPSA90001"), 32, &bytes));
    EXPECT_FALSE(ftp.answered_none());
    EXPECT_FALSE(ftp.list("/user/appmeta/PPSA90001", &entries));
    EXPECT_FALSE(ftp.answered_none());
    ftp.close();
    server.stop();
    ASSERT_FALSE(server.asked.empty());
    EXPECT_EQ(server.asked.back(), icon("PPSA90005"));
}

// One question, one answer, and "there is no such file" told from "I do not
// answer that".
TEST(LocalFtp, AsksAFilesSize)
{
    const std::string icon = "/user/appmeta/PPSA90001/icon0.png";
    {
        testing::FakeFtp server;
        server.files[icon] = "PNG-1";
        server.start();
        orion::LocalFtp ftp;
        ASSERT_TRUE(ftp.open(server.port()));
        std::uint64_t size = 0;
        EXPECT_EQ(ftp.size(icon, &size), orion::LocalFtp::Sized::yes);
        EXPECT_EQ(size, 5u);
        EXPECT_EQ(ftp.size("/user/appmeta/PPSA90001/pic0.png", &size),
                  orion::LocalFtp::Sized::none);
        EXPECT_EQ(size, 0u);
        EXPECT_TRUE(ftp.connected());
        ftp.close();
        server.stop();
        // Asked on the control connection alone.
        for (const std::string &command : server.commands)
            EXPECT_NE(command, "PASV");
    }
    {
        // A server that has no SIZE: nothing is known, and it still listens.
        testing::FakeFtp server;
        server.files[icon] = "PNG-1";
        server.sizes = testing::FakeFtp::Sizes::unknown;
        server.start();
        orion::LocalFtp ftp;
        ASSERT_TRUE(ftp.open(server.port()));
        std::uint64_t size = 9;
        EXPECT_EQ(ftp.size(icon, &size), orion::LocalFtp::Sized::unknown);
        EXPECT_EQ(size, 0u);
        EXPECT_TRUE(ftp.connected());
        std::string bytes;
        EXPECT_TRUE(ftp.get(icon, 32, &bytes));
        EXPECT_EQ(bytes, "PNG-1");
        ftp.close();
        server.stop();
    }
    {
        // One that goes silent: nothing is known, and the connection is over.
        testing::FakeFtp server;
        server.files[icon] = "PNG-1";
        server.sizes = testing::FakeFtp::Sizes::hangs_up;
        server.start();
        orion::LocalFtp ftp;
        ASSERT_TRUE(ftp.open(server.port()));
        std::uint64_t size = 9;
        EXPECT_EQ(ftp.size(icon, &size), orion::LocalFtp::Sized::unknown);
        EXPECT_FALSE(ftp.connected());
        EXPECT_EQ(ftp.size(icon, &size), orion::LocalFtp::Sized::unknown);
        ftp.close();
        server.stop();
    }
}

TEST(LocalFtp, SaysSoWhenNothingListens)
{
    int port = 0;
    ::close(listen_on(&port)); // a port nobody listens on any more
    orion::LocalFtp ftp;
    EXPECT_FALSE(ftp.open(port));
}

} // namespace
} // namespace hui
