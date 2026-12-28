// ORION Media Center - Tests: which hosts may be asked over plain http.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/local_host.hpp"

#include <gtest/gtest.h>

namespace hui
{
namespace
{

TEST(LocalHost, AllowsOnlyTheLocalNetwork)
{
    for (const char *host :
         {"192.168.1.20", "10.0.0.5", "172.16.0.1", "172.31.255.255", "127.0.0.1", "169.254.10.1",
          "nas", "localhost", "romm.local", "Server.LAN", "box.home", "romm.internal"})
        EXPECT_TRUE(net::is_local_host(host)) << host;
    for (const char *host :
         {"", "8.8.8.8", "172.32.0.1", "172.15.0.1", "192.169.0.1", "romm.example.com",
          "github.com", "192.168.1", "192.168.1.256", "10.0.0.1.evil.com", "notlocal.com"})
        EXPECT_FALSE(net::is_local_host(host)) << host;
}

// A run of digits no number holds (the phone page takes any text for an
// address) is simply not an address: the count must not run over.
TEST(LocalHost, TakesAnEndlessNumberForNoAddress)
{
    EXPECT_FALSE(net::is_local_host("99999999999999999999.1.1.1"));
    EXPECT_FALSE(net::is_local_host("192.168.1.11111111111111111111"));
    EXPECT_FALSE(net::is_local_host("10.4294967306.0.1"));
    EXPECT_FALSE(net::is_local_host("192.168.11111111111111111111111111111111111111111.1"));
}

// An address may be written as one number, and it is any address then, not a
// name of the home network's: plain http, with a key in it, is not for it.
TEST(LocalHost, TakesABareNumberForNoName)
{
    for (const char *host : {"134744072", "3232235777", "0", "0x8080808", "0X08080808", "0x"})
        EXPECT_FALSE(net::is_local_host(host)) << host;
    for (const char *host : {"nas2", "2nas", "0xnas", "192-168-1-20"})
        EXPECT_TRUE(net::is_local_host(host)) << host;
}

// Where a server sends a question on to. XboxUnity's covers were lost to an
// address with one slash too few, and to plain http, which ORION asks of
// nobody on the internet though the same server answers over https.
TEST(LocalHost, FollowsARedirectOverHttps)
{
    using net::redirect_target;
    EXPECT_EQ(redirect_target("http:/assets.example/web/Covers/7.jpg"),
              "https://assets.example/web/Covers/7.jpg");
    EXPECT_EQ(redirect_target("http://assets.example/7.jpg"), "https://assets.example/7.jpg");
    EXPECT_EQ(redirect_target("http://assets.example:80?cid=7"), "https://assets.example?cid=7");
    EXPECT_EQ(redirect_target("http://assets.example"), "https://assets.example");
    EXPECT_EQ(redirect_target("https:/assets.example/7.jpg"), "https://assets.example/7.jpg");
    EXPECT_EQ(redirect_target("https:///assets.example/7.jpg"), "https://assets.example/7.jpg");
    // At home plain http is what there is; another port speaks its own way.
    for (const char *stays :
         {"https://assets.example/a?to=http://b.example/", "http://192.168.1.20/7.jpg",
          "http://192.168.1.20:80/7.jpg", "http://localhost:3000/", "http://assets.example:8080/7",
          "ftp://assets.example/7.jpg", "https:", "http://", "/web/7.jpg", ""})
        EXPECT_EQ(redirect_target(stays), stays);
}

TEST(LocalHost, ReadsAUrlsHost)
{
    EXPECT_EQ(net::url_host("http://192.168.1.20:8080/api/roms"), "192.168.1.20");
    EXPECT_EQ(net::url_host("https://RomM.Local/"), "romm.local");
    EXPECT_EQ(net::url_host("http://nas?x=1"), "nas");
    EXPECT_EQ(net::url_host("ftp://192.168.1.20"), "");
    EXPECT_EQ(net::url_host("192.168.1.20"), "");
}

} // namespace
} // namespace hui
