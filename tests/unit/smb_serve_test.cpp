// ORION Media Center - SMB share tests over a real connection: sign-in, reading, listing, limits.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../payload/smbshare/smb_crypto.h"
#include "../../payload/smbshare/smb_server.h"
#include "core/save_file.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <arpa/inet.h>
#include <atomic>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <netinet/in.h>
#include <string>
#include <sys/socket.h>
#include <sys/time.h>
#include <thread>
#include <unistd.h>
#include <utility>
#include <vector>

namespace
{

using Bytes = std::vector<std::uint8_t>;

constexpr std::uint32_t kOk = 0;
constexpr std::uint32_t kNoSuchFile = 0xC000000Fu;
constexpr std::uint32_t kMoreProcessing = 0xC0000016u;
constexpr std::uint32_t kInsufficientResources = 0xC000009Au;

// SMB2's commands, by number.
constexpr std::uint16_t kNegotiate = 0;
constexpr std::uint16_t kSessionSetup = 1;
constexpr std::uint16_t kTreeConnect = 3;
constexpr std::uint16_t kCreate = 5;
constexpr std::uint16_t kRead = 8;
constexpr std::uint16_t kEcho = 13;
constexpr std::uint16_t kQueryDirectory = 14;

const char *const kPassword = "moon garden";

// Numbers as SMB writes them: the low byte first.
void put(Bytes &bytes, std::size_t at, std::uint64_t value, std::size_t size)
{
    for (std::size_t i = 0; i < size; ++i)
        bytes[at + i] = static_cast<std::uint8_t>(value >> (8 * i));
}

// What is not there reads as zero: a short answer fails a test, it does not
// take it down.
std::uint64_t get(const Bytes &bytes, std::size_t at, std::size_t size)
{
    std::uint64_t value = 0;
    for (std::size_t i = 0; i < size && at + i < bytes.size(); ++i)
        value |= static_cast<std::uint64_t>(bytes[at + i]) << (8 * i);
    return value;
}

Bytes utf16(const std::string &text)
{
    Bytes out;
    for (const char c : text)
    {
        out.push_back(static_cast<std::uint8_t>(c));
        out.push_back(0);
    }
    return out;
}

int connect_to(int port)
{
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0)
        return -1;
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(static_cast<std::uint16_t>(port));
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::connect(fd, reinterpret_cast<const sockaddr *>(&address), sizeof(address)) != 0)
    {
        ::close(fd);
        return -1;
    }
    // A server gone quiet fails a test; it does not hang it.
    timeval patience{10, 0};
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &patience, sizeof(patience));
    return fd;
}

// The server's thread may not be listening yet.
int connect_soon(int port)
{
    for (int attempt = 0; attempt < 300; ++attempt)
    {
        const int fd = connect_to(port);
        if (fd >= 0)
            return fd;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return -1;
}

// A port nothing listened on a moment ago (the server binds its own).
int free_port()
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

// The server on a thread, sharing one folder (to read only) as "usb0", for
// as long as the object lives. Declare it before its clients: it ends them.
class Server
{
  public:
    explicit Server(const std::string &folder, int sign_in_ms = 0)
    {
        std::memset(&config_, 0, sizeof(config_));
        config_.port = free_port();
        std::snprintf(config_.computer, sizeof(config_.computer), "PS5");
        smb_set_password(&config_, "orion", kPassword);
        smb_add_share(&config_, "usb0", folder.c_str());
        config_.read_only = 1;
        config_.sign_in_ms = sign_in_ms;
        config_.context = this;
        config_.keep_going = [](void *context) -> int
        { return static_cast<Server *>(context)->on_.load() ? 1 : 0; };
        thread_ = std::thread([this] { smb_serve(&config_); });
    }
    Server(const Server &) = delete;
    Server &operator=(const Server &) = delete;
    ~Server()
    {
        on_ = false;
        // It asks whether to go on once a second, or when someone knocks.
        const int knock = connect_to(config_.port);
        if (knock >= 0)
            ::close(knock);
        thread_.join();
    }
    int port() const
    {
        return config_.port;
    }

  private:
    smb_config_t config_;
    std::atomic<bool> on_{true};
    std::thread thread_;
};

struct Reply
{
    std::uint32_t status = 0xffffffffu; // none came
    Bytes bytes;                        // its header (64 bytes) and its body
};

// What a READ answered: the bytes it carries.
Bytes read_data(const Reply &reply)
{
    const std::size_t length = get(reply.bytes, 64 + 4, 4);
    if (reply.status != kOk || reply.bytes.size() < 80 + length)
        return {};
    return Bytes(reply.bytes.begin() + 80, reply.bytes.begin() + 80 + static_cast<long>(length));
}

// As much of a client as the tests need: it signs in the way Windows does
// (NTLMv2), opens what is there, reads and lists. It signs nothing, which
// the server lets pass.
class Client
{
  public:
    explicit Client(int port) : fd_(connect_soon(port))
    {
    }
    Client(const Client &) = delete;
    Client &operator=(const Client &) = delete;
    ~Client()
    {
        if (fd_ >= 0)
            ::close(fd_);
    }
    bool connected() const
    {
        return fd_ >= 0;
    }

    // One request: its header, then its body.
    Bytes request(std::uint16_t command, const Bytes &body)
    {
        Bytes message(64, 0);
        std::memcpy(message.data(), "\xfeSMB", 4);
        put(message, 4, 64, 2);
        put(message, 6, 1, 2); // the credits it costs
        put(message, 12, command, 2);
        put(message, 14, 32, 2); // and those it asks for
        put(message, 24, next_id_++, 8);
        put(message, 36, tree_, 4);
        put(message, 40, session_, 8);
        message.insert(message.end(), body.begin(), body.end());
        return message;
    }

    // Sends the requests as one message, chained when there are several,
    // and reads the answer: a reply for each, or fewer when it went wrong.
    std::vector<Reply> exchange(std::vector<Bytes> requests)
    {
        Bytes message(4, 0);
        for (std::size_t i = 0; i < requests.size(); ++i)
        {
            Bytes &one = requests[i];
            if (i + 1 < requests.size())
            {
                while (one.size() % 8 != 0)
                    one.push_back(0);
                put(one, 20, one.size(), 4); // where the next one starts
            }
            message.insert(message.end(), one.begin(), one.end());
        }
        const std::size_t length = message.size() - 4;
        message[1] = static_cast<std::uint8_t>(length >> 16);
        message[2] = static_cast<std::uint8_t>(length >> 8);
        message[3] = static_cast<std::uint8_t>(length);
        std::vector<Reply> replies;
        Bytes head(4, 0);
        if (!send_all(message) || !receive(head.data(), head.size()))
            return replies;
        Bytes answer(static_cast<std::size_t>(head[1]) << 16 |
                     static_cast<std::size_t>(head[2]) << 8 | head[3]);
        if (!receive(answer.data(), answer.size()))
            return replies;
        std::size_t at = 0;
        while (at + 64 <= answer.size() && std::memcmp(answer.data() + at, "\xfeSMB", 4) == 0)
        {
            const std::size_t next = get(answer, at + 20, 4);
            const std::size_t end = next != 0 ? at + next : answer.size();
            if (end > answer.size() || end < at + 64)
                break;
            Reply reply;
            reply.bytes.assign(answer.begin() + static_cast<long>(at),
                               answer.begin() + static_cast<long>(end));
            reply.status = static_cast<std::uint32_t>(get(reply.bytes, 8, 4));
            replies.push_back(std::move(reply));
            if (next == 0)
                break;
            at = end;
        }
        return replies;
    }

    Reply ask(std::uint16_t command, const Bytes &body)
    {
        std::vector<Reply> replies = exchange({request(command, body)});
        return replies.size() == 1 ? std::move(replies[0]) : Reply{};
    }

    // NEGOTIATE, then NTLMv2 with no SPNEGO around it.
    bool sign_in(const std::string &user, const std::string &password)
    {
        Bytes negotiate(36 + 4, 0);
        put(negotiate, 0, 36, 2);
        put(negotiate, 2, 2, 2); // two dialects, after the fixed part
        put(negotiate, 4, 1, 2); // signing enabled
        put(negotiate, 36, 0x0202, 2);
        put(negotiate, 38, 0x0210, 2);
        if (ask(kNegotiate, negotiate).status != kOk)
            return false;

        // NTLM's first message: its name, type 1, the flags.
        const Bytes hello = {'N', 'T', 'L', 'M', 'S',  'S',  'P',  0,
                             1,   0,   0,   0,   0x05, 0x82, 0x08, 0xa0};
        const Reply challenge = ask(kSessionSetup, session_setup(hello));
        if (challenge.status != kMoreProcessing)
            return false;
        session_ = get(challenge.bytes, 40, 8);
        const std::size_t token = get(challenge.bytes, 64 + 4, 2);
        if (token + 32 > challenge.bytes.size())
            return false;

        // The proof ([MS-NLMP] 3.3.2): an HMAC keyed by the password's hash
        // and the user's name, over the server's challenge and what the
        // client adds to it.
        std::uint8_t hash[16];
        smb_nt_hash(password.c_str(), hash);
        std::string upper = user;
        for (char &c : upper)
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        const Bytes identity = utf16(upper); // and no domain
        std::uint8_t key[16];
        smb_hmac_md5(hash, 16, identity.data(), identity.size(), key);
        Bytes added = {1, 1, 0, 0, 0, 0, 0, 0};
        added.insert(added.end(), 8, 0);    // the time
        added.insert(added.end(), 8, 0x5a); // the client's own challenge
        added.insert(added.end(), 12, 0);   // no names
        Bytes proved(challenge.bytes.begin() + static_cast<long>(token) + 24,
                     challenge.bytes.begin() + static_cast<long>(token) + 32);
        proved.insert(proved.end(), added.begin(), added.end());
        std::uint8_t proof[16];
        smb_hmac_md5(key, 16, proved.data(), proved.size(), proof);
        Bytes response(proof, proof + 16);
        response.insert(response.end(), added.begin(), added.end());

        // NTLM's third message: where each field is, then the fields.
        Bytes answer(64, 0);
        std::memcpy(answer.data(), "NTLMSSP", 7);
        put(answer, 8, 3, 4);
        const auto field = [&answer](std::size_t at, const Bytes &value)
        {
            put(answer, at, value.size(), 2);
            put(answer, at + 2, value.size(), 2);
            put(answer, at + 4, answer.size(), 4);
            answer.insert(answer.end(), value.begin(), value.end());
        };
        field(12, {}); // no LM response
        field(20, response);
        field(28, {}); // no domain
        field(36, utf16(user));
        field(44, {}); // no workstation
        field(52, {}); // no session key of its own
        put(answer, 60, 0xa0088205u, 4);
        return ask(kSessionSetup, session_setup(answer)).status == kOk;
    }

    bool open_share(const std::string &name)
    {
        const Bytes path = utf16("\\\\PS5\\" + name);
        Bytes body(8, 0);
        put(body, 0, 9, 2);
        put(body, 4, 64 + 8, 2);
        put(body, 6, path.size(), 2);
        body.insert(body.end(), path.begin(), path.end());
        const Reply reply = ask(kTreeConnect, body);
        if (reply.status != kOk)
            return false;
        tree_ = static_cast<std::uint32_t>(get(reply.bytes, 36, 4));
        return true;
    }

    // Opens what is there, to read: its handle (16 bytes), or nothing.
    Bytes open(const std::string &name, bool folder)
    {
        const Bytes wide = utf16(name);
        Bytes body(56, 0);
        put(body, 0, 57, 2);
        put(body, 4, 2, 4);            // impersonation
        put(body, 24, 0x00120089u, 4); // to read
        put(body, 32, 7, 4);           // shared with any other use
        put(body, 36, 1, 4);           // only if it is there
        put(body, 40, folder ? 0x1u : 0x40u, 4);
        put(body, 44, 64 + 56, 2);
        put(body, 46, wide.size(), 2);
        body.insert(body.end(), wide.begin(), wide.end());
        body.push_back(0); // the buffer is never empty
        const Reply reply = ask(kCreate, body);
        if (reply.status != kOk || reply.bytes.size() < 64 + 80)
            return {};
        return Bytes(reply.bytes.begin() + 64 + 64, reply.bytes.begin() + 64 + 80);
    }

    Bytes read_request(const Bytes &handle, std::uint32_t length, std::uint64_t offset)
    {
        Bytes body(49, 0);
        put(body, 0, 49, 2);
        put(body, 4, length, 4);
        put(body, 8, offset, 8);
        if (handle.size() == 16)
            std::copy(handle.begin(), handle.end(), body.begin() + 16);
        return request(kRead, body);
    }

    Bytes read(const Bytes &handle, std::uint32_t length, std::uint64_t offset)
    {
        const std::vector<Reply> replies = exchange({read_request(handle, length, offset)});
        return replies.size() == 1 ? read_data(replies[0]) : Bytes{};
    }

    // The names a folder's listing gives for a pattern, in the server's
    // order, and the status it came with.
    std::vector<std::string> list(const Bytes &folder, const std::string &pattern,
                                  std::uint32_t *status)
    {
        const Bytes wide = utf16(pattern);
        Bytes body(32, 0);
        put(body, 0, 33, 2);
        body[2] = 12; // the names only
        body[3] = 1;  // from the start
        if (folder.size() == 16)
            std::copy(folder.begin(), folder.end(), body.begin() + 8);
        put(body, 24, 64 + 32, 2);
        put(body, 26, wide.size(), 2);
        put(body, 28, 65536, 4);
        body.insert(body.end(), wide.begin(), wide.end());
        const Reply reply = ask(kQueryDirectory, body);
        *status = reply.status;
        std::vector<std::string> names;
        if (reply.status != kOk)
            return names;
        const std::size_t end = 72 + get(reply.bytes, 64 + 4, 4);
        std::size_t at = 72;
        while (at + 12 <= end && end <= reply.bytes.size())
        {
            const std::size_t size = get(reply.bytes, at + 8, 4);
            std::string name;
            for (std::size_t i = 0; i + 1 < size && at + 12 + i < end; i += 2)
                name.push_back(static_cast<char>(reply.bytes[at + 12 + i]));
            names.push_back(name);
            const std::size_t next = get(reply.bytes, at, 4);
            if (next == 0)
                break;
            at += next;
        }
        return names;
    }

    bool echo()
    {
        Bytes body(4, 0);
        put(body, 0, 4, 2);
        return ask(kEcho, body).status == kOk;
    }

  private:
    // A SESSION_SETUP's body around one of NTLM's messages.
    static Bytes session_setup(const Bytes &token)
    {
        Bytes body(24, 0);
        put(body, 0, 25, 2);
        body[3] = 1; // signing enabled
        put(body, 12, 64 + 24, 2);
        put(body, 14, token.size(), 2);
        body.insert(body.end(), token.begin(), token.end());
        return body;
    }

    bool send_all(const Bytes &bytes)
    {
        std::size_t sent = 0;
        while (sent < bytes.size())
        {
            const ssize_t n = ::send(fd_, bytes.data() + sent, bytes.size() - sent, MSG_NOSIGNAL);
            if (n <= 0)
                return false;
            sent += static_cast<std::size_t>(n);
        }
        return true;
    }

    bool receive(std::uint8_t *data, std::size_t size)
    {
        std::size_t got = 0;
        while (got < size)
        {
            const ssize_t n = ::recv(fd_, data + got, size - got, 0);
            if (n <= 0)
                return false;
            got += static_cast<std::size_t>(n);
        }
        return true;
    }

    int fd_;
    std::uint64_t next_id_ = 0;
    std::uint64_t session_ = 0;
    std::uint32_t tree_ = 0;
};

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
