// ORION Media Center - SMB share tests over a real connection: sign-in, reading, listing, limits.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/save_file.hpp"
#include "smb_client.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <utility>
#include <vector>

namespace
{

using namespace hui::testing::smb;

// A folder to share: some notes, a large file, and games to list.
class SmbServe : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        folder_ = ::testing::TempDir() + "hui-smb-serve-" + std::to_string(::getpid());
        ASSERT_TRUE(hui::save::ensure_directory(folder_));
        ASSERT_TRUE(hui::save::ensure_directory(folder_ + "/Games"));
        for (int line = 0; line < 12; ++line)
            notes_ += "The moon garden opens at dusk, gate " + std::to_string(line) + ".\n";
        large_.resize(2u << 20);
        for (std::size_t i = 0; i < large_.size(); ++i)
            large_[i] = static_cast<char>('a' + i % 23);
        files_ = {"/notes.txt",      "/large.bin",       "/Games/alpha.txt",
                  "/Games/beta.bin", "/Games/Gamma.TXT", "/Games/" + long_name_};
        for (const std::string &file : files_)
        {
            const std::string &data = file == "/notes.txt"   ? notes_
                                      : file == "/large.bin" ? large_
                                                             : file;
            ASSERT_EQ(hui::save::write_atomic(folder_ + file, data), "");
        }
    }
    void TearDown() override
    {
        for (const std::string &file : files_)
            std::remove((folder_ + file).c_str());
        ::rmdir((folder_ + "/Games").c_str());
        ::rmdir(folder_.c_str());
    }

    std::string folder_;
    std::string notes_;
    std::string large_;
    const std::string long_name_ = std::string(60, 'a') + ".sav";
    std::vector<std::string> files_;
};

TEST_F(SmbServe, SignsInAndReadsAFile)
{
    Server server(folder_);
    Client client(server.port());
    ASSERT_TRUE(client.connected());
    ASSERT_TRUE(client.sign_in("Orion", kPassword)); // the name in any case
    ASSERT_TRUE(client.open_share("usb0"));
    EXPECT_FALSE(client.open_share("usb9"));
    ASSERT_TRUE(client.open_share("usb0"));
    const Bytes notes = client.open("notes.txt", false);
    ASSERT_EQ(notes.size(), 16u);
    const Bytes all = client.read(notes, 4096, 0);
    EXPECT_EQ(std::string(all.begin(), all.end()), notes_);
    const Bytes part = client.read(notes, 20, 50);
    EXPECT_EQ(std::string(part.begin(), part.end()), notes_.substr(50, 20));
    EXPECT_TRUE(client.open("nothing.txt", false).empty());
    EXPECT_TRUE(client.open("..\\..\\etc\\hosts", false).empty());

    // Nothing is open to who has not signed in, or has with another password
    // (which costs a second: that is what slows a guess).
    Client stranger(server.port());
    EXPECT_FALSE(stranger.open_share("usb0"));
    Client guesser(server.port());
    EXPECT_FALSE(guesser.sign_in("orion", "sun garden"));
    EXPECT_FALSE(guesser.open_share("usb0"));
}

TEST_F(SmbServe, ListsAFolderByPattern)
{
    Server server(folder_);
    Client client(server.port());
    ASSERT_TRUE(client.sign_in("orion", kPassword));
    ASSERT_TRUE(client.open_share("usb0"));
    const Bytes games = client.open("Games", true);
    ASSERT_EQ(games.size(), 16u);
    std::uint32_t status = 0;
    EXPECT_EQ(
        client.list(games, "*", &status),
        (std::vector<std::string>{".", "..", long_name_, "alpha.txt", "beta.bin", "Gamma.TXT"}));
    EXPECT_EQ(client.list(games, "*.txt", &status),
              (std::vector<std::string>{"alpha.txt", "Gamma.TXT"}));
    EXPECT_EQ(client.list(games, "BETA.BIN", &status), (std::vector<std::string>{"beta.bin"}));
    EXPECT_EQ(client.list(games, "?????.???", &status),
              (std::vector<std::string>{"alpha.txt", "Gamma.TXT"}));
    EXPECT_TRUE(client.list(games, "*.pkg", &status).empty());
    EXPECT_EQ(status, kNoSuchFile);
    // A pattern made to be slow is answered like any other.
    std::string stars;
    for (int i = 0; i < 40; ++i)
        stars += "*a";
    EXPECT_TRUE(client.list(games, stars + "*b", &status).empty());
    EXPECT_EQ(status, kNoSuchFile);
    EXPECT_EQ(client.list(games, stars + "*.sav", &status), (std::vector<std::string>{long_name_}));
}

// One message may chain many requests. Twenty reads of a megabyte each are
// more than the length before a message can say (three bytes of it): the
// server answers those that fit and refuses the rest, where it once sent a
// length that was not the message's.
TEST_F(SmbServe, AnswersNoMoreThanOneMessageHolds)
{
    Server server(folder_);
    Client client(server.port());
    ASSERT_TRUE(client.sign_in("orion", kPassword));
    ASSERT_TRUE(client.open_share("usb0"));
    const Bytes large = client.open("large.bin", false);
    ASSERT_EQ(large.size(), 16u);
    std::vector<Bytes> reads;
    for (int i = 0; i < 20; ++i)
        reads.push_back(client.read_request(large, 1u << 20, 0));
    const std::vector<Reply> replies = client.exchange(std::move(reads));
    ASSERT_EQ(replies.size(), 20u);
    int whole = 0;
    int refused = 0;
    for (const Reply &reply : replies)
    {
        const Bytes data = read_data(reply);
        if (reply.status == kInsufficientResources)
            ++refused;
        else if (data.size() == (1u << 20) && std::equal(data.begin(), data.end(), large_.begin()))
            ++whole;
    }
    EXPECT_GT(whole, 0);
    EXPECT_GT(refused, 0);
    EXPECT_EQ(whole + refused, 20);
    // And the connection is as good as before.
    EXPECT_TRUE(client.echo());
    const Bytes tail = client.read(large, 64, (2u << 20) - 64);
    EXPECT_EQ(std::string(tail.begin(), tail.end()), large_.substr(large_.size() - 64));
}

// There are sixteen places. A connection that has not signed in within the
// time given loses its: by saying something now and then it once kept it
// for ever, the patience being for each read.
TEST_F(SmbServe, AConnectionThatDoesNotSignInLosesItsPlace)
{
    Server server(folder_, 500);
    Client member(server.port());
    ASSERT_TRUE(member.sign_in("orion", kPassword));

    const int idler = connect_soon(server.port());
    ASSERT_GE(idler, 0);
    const auto start = std::chrono::steady_clock::now();
    const auto waited = [start]
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::steady_clock::now() - start)
            .count();
    };
    const std::uint8_t keep_alive[4] = {0x85, 0, 0, 0};
    bool dropped = false;
    while (!dropped && waited() < 5000)
    {
        (void)::send(idler, keep_alive, sizeof(keep_alive), MSG_NOSIGNAL);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        std::uint8_t byte = 0;
        const ssize_t got = ::recv(idler, &byte, 1, MSG_DONTWAIT);
        dropped = got == 0 || (got < 0 && errno != EAGAIN && errno != EWOULDBLOCK);
    }
    const long long took = waited();
    ::close(idler);
    EXPECT_TRUE(dropped);
    EXPECT_GE(took, 300); // not at once
    EXPECT_LT(took, 3000);
    // Signed in, a connection stays for as long as it likes.
    EXPECT_TRUE(member.echo());
}

} // namespace
