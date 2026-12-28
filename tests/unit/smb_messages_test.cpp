// ORION Media Center - SMB share tests, message by message: what File Explorer asks of a share.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "smb_client.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <thread>
#include <unistd.h>
#include <utility>
#include <vector>

namespace
{

namespace fs = std::filesystem;
using namespace hui::testing::smb;

// What a QUERY_INFO is about.
constexpr std::uint8_t kOfAFile = 1;
constexpr std::uint8_t kOfTheDrive = 2;
constexpr std::uint8_t kOfTheOwner = 3;

// The kinds of fact a file has ([MS-FSCC] 2.4), those the tests name.
constexpr std::uint8_t kBasic = 4;
constexpr std::uint8_t kStandard = 5;
constexpr std::uint8_t kName = 9;
constexpr std::uint8_t kRename = 10;
constexpr std::uint8_t kDisposition = 13;
constexpr std::uint8_t kEndOfFileInfo = 20;

// MAXIMUM_ALLOWED: "open it for all that I may do with it".
constexpr std::uint32_t kAllItMay = 0x02000000u;

// The pipe's one control: send a request, have the answer back at once.
constexpr std::uint32_t kTransceive = 0x0011c017u;

// A moment as Windows counts it: in tenths of a microsecond since 1601.
std::uint64_t filetime(std::int64_t unix_seconds)
{
    return (static_cast<std::uint64_t>(unix_seconds) + 11644473600ull) * 10000000ull;
}

Bytes number(std::uint64_t value, std::size_t size)
{
    Bytes bytes(size, 0);
    put(bytes, 0, value, size);
    return bytes;
}

bool contains(const Bytes &bytes, const Bytes &part)
{
    return std::search(bytes.begin(), bytes.end(), part.begin(), part.end()) != bytes.end();
}

// A share with a few things in it, inside a folder of the test's own: what
// leaves the share would land there, and nowhere else.
class SmbMessages : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        base_ = ::testing::TempDir() + "hui-smb-messages-" + std::to_string(::getpid());
        share_ = base_ + "/share";
        fs::remove_all(base_);
        fs::create_directories(share_ + "/Games");
        fs::create_directories(share_ + "/Empty");
        for (int line = 0; line < 12; ++line)
            notes_ += "The moon garden opens at dusk, gate " + std::to_string(line) + ".\n";
        write_file("/notes.txt", notes_);
        write_file("/.hidden", "kept out of sight");
        write_file("/Games/alpha.txt", "alpha");
        write_file("/Games/beta.bin", std::string(5000, 'b'));
    }
    void TearDown() override
    {
        fs::remove_all(base_);
    }

    void write_file(const std::string &name, const std::string &data) const
    {
        std::ofstream(share_ + name, std::ios::binary) << data;
    }

    // A file's bytes as they are on the disk: what a client did, seen from
    // the other side.
    std::string on_disk(const std::string &name) const
    {
        std::ifstream file(share_ + name, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    }

    bool there(const std::string &name) const
    {
        return fs::exists(share_ + name);
    }

    // Signed in, with the share open.
    static bool ready(Client &client)
    {
        return client.sign_in("orion", kPassword) && client.open_share("usb0");
    }

    std::string base_;
    std::string share_;
    std::string notes_;
};

// Windows signs in with NTLM inside SPNEGO, names Kerberos before it and
// picks the session's key itself. The server must then sign with that key,
// and show it has it by signing the list of mechanisms it was offered:
// without either, Windows 11 gives the connection up.
TEST_F(SmbMessages, SignsInTheWayWindowsDoes)
{
    Server server(share_);
    SignIn windows;
    windows.wrapped = true;
    windows.other_first = true;
    windows.key_exchange = true;
    Client client(server.port());
    ASSERT_TRUE(client.sign_in("orion", kPassword, windows));
    EXPECT_TRUE(client.signed_right(client.welcome()));
    ASSERT_EQ(client.mic().size(), 16u);
    EXPECT_EQ(client.mic(), client.expected_mic());
    // What follows is signed with the same key.
    const Reply echo = client.simple(kEcho);
    EXPECT_EQ(echo.status, kOk);
    EXPECT_TRUE(client.signed_right(echo));
    ASSERT_TRUE(client.open_share("usb0"));
    EXPECT_EQ(client.open("notes.txt", false).size(), 16u);

    // The same list, vouched for under the key the password alone gives.
    SignIn kerberos_first;
    kerberos_first.wrapped = true;
    kerberos_first.other_first = true;
    Client second(server.port());
    ASSERT_TRUE(second.sign_in("orion", kPassword, kerberos_first));
    EXPECT_EQ(second.mic(), second.expected_mic());
    EXPECT_NE(second.mic(), client.mic());
    EXPECT_TRUE(second.signed_right(second.simple(kEcho)));

    // NTLM named first: there is nothing to vouch for.
    SignIn ntlm_first;
    ntlm_first.wrapped = true;
    Client third(server.port());
    ASSERT_TRUE(third.sign_in("orion", kPassword, ntlm_first));
    EXPECT_TRUE(third.mic().empty());
    EXPECT_TRUE(third.signed_right(third.welcome()));
    // Unless the client vouches for its list all the same: then the server
    // does too.
    ntlm_first.sends_mic = true;
    Client courteous(server.port());
    ASSERT_TRUE(courteous.sign_in("orion", kPassword, ntlm_first));
    ASSERT_EQ(courteous.mic().size(), 16u);
    EXPECT_EQ(courteous.mic(), courteous.expected_mic());

    // And NTLM with nothing around it, as other clients send it.
    Client fourth(server.port());
    ASSERT_TRUE(fourth.sign_in("orion", kPassword));
    EXPECT_TRUE(fourth.signed_right(fourth.welcome()));
    EXPECT_TRUE(fourth.signed_right(fourth.simple(kEcho)));
    // A key that is not the session's signs nothing right.
    EXPECT_FALSE(client.signed_right(fourth.welcome()));
}

// One user, one password. A guest, another name with the right password
// and a token that is no sign-in at all are refused alike. (The first two
// cost a second each, which is what slows a guess: they run side by side.)
TEST_F(SmbMessages, RefusesWhoIsNotItsUser)
{
    Server server(share_);
    bool guest = true;
    bool visitor = true;
    std::thread first(
        [&]
        {
            Client client(server.port());
            guest = client.sign_in("", kPassword) || client.open_share("usb0");
        });
    std::thread second(
        [&]
        {
            SignIn windows;
            windows.wrapped = true;
            windows.key_exchange = true;
            Client client(server.port());
            visitor = client.sign_in("visitor", kPassword, windows) || client.open_share("usb0");
        });
    first.join();
    second.join();
    EXPECT_FALSE(guest);
    EXPECT_FALSE(visitor);

    Client client(server.port());
    EXPECT_EQ(client.session_setup_with({'h', 'e', 'l', 'l', 'o'}).status, kLogonFailure);
    // NTLM's third message, when no first one asked for a challenge.
    Bytes answer(64, 0);
    std::memcpy(answer.data(), "NTLMSSP", 7);
    answer[8] = 3;
    EXPECT_EQ(client.session_setup_with(answer).status, kLogonFailure);
    // A token inside SPNEGO that is not NTLM's.
    EXPECT_EQ(
        client.session_setup_with(der(0xa1, der(0x30, der(0xa2, der(0x04, {1, 2, 3}))))).status,
        kLogonFailure);
    EXPECT_FALSE(client.open_share("usb0"));
    // The same connection may still sign in properly.
    EXPECT_TRUE(ready(client));
}

// A client names the dialects it speaks and the server picks its best of
// them. Older clients open in SMB1 and name SMB2 among theirs: they are
// answered in SMB2, and start over there.
TEST_F(SmbMessages, AgreesOnADialect)
{
    Server server(share_);
    const auto offer = [](Client &client, const std::vector<std::uint16_t> &dialects)
    {
        Bytes negotiate(36, 0);
        put(negotiate, 0, 36, 2);
        put(negotiate, 2, dialects.size(), 2);
        put(negotiate, 4, 1, 2); // signing enabled
        for (const std::uint16_t dialect : dialects)
            negotiate = join(std::move(negotiate), number(dialect, 2));
        return client.ask(kNegotiate, negotiate);
    };
    Client modern(server.port());
    Reply reply = offer(modern, {0x0202, 0x0210, 0x0300, 0x0311});
    ASSERT_EQ(reply.status, kOk);
    EXPECT_EQ(reply.at(4, 2), 0x0210u);
    EXPECT_EQ(reply.at(2, 2), 3u);        // signing: enabled, and required
    EXPECT_EQ(reply.at(28, 4), 1u << 20); // a megabyte a read
    Client plain(server.port());
    reply = offer(plain, {0x0202});
    ASSERT_EQ(reply.status, kOk);
    EXPECT_EQ(reply.at(4, 2), 0x0202u);
    EXPECT_EQ(reply.at(28, 4), 65536u);
    Client newer(server.port());
    EXPECT_EQ(offer(newer, {0x0300, 0x0311}).status, kNotSupported);

    const auto old_hello = [](const std::vector<std::string> &dialects)
    {
        Bytes message = {0xff, 'S', 'M', 'B', 0x72};
        message.resize(35, 0); // the rest of SMB1's header, and its counts
        for (const std::string &dialect : dialects)
        {
            message.push_back(2);
            message.insert(message.end(), dialect.begin(), dialect.end());
            message.push_back(0);
        }
        return message;
    };
    Client any(server.port());
    Bytes answer = any.raw(old_hello({"NT LM 0.12", "SMB 2.002", "SMB 2.???"}));
    ASSERT_GE(answer.size(), 64u + 64u);
    EXPECT_EQ(std::string(answer.begin(), answer.begin() + 4), "\xfeSMB");
    EXPECT_EQ(get(answer, 12, 2), kNegotiate);
    EXPECT_EQ(get(answer, 64 + 4, 2), 0x02ffu); // "one of SMB2's: ask again"
    // Which the client does, on the same connection.
    EXPECT_TRUE(ready(any));

    Client old(server.port());
    answer = old.raw(old_hello({"NT LM 0.12", "SMB 2.002"}));
    ASSERT_GE(answer.size(), 64u + 64u);
    EXPECT_EQ(get(answer, 64 + 4, 2), 0x0202u);

    // To SMB1 alone there is nothing to say: the server hangs up.
    Client older(server.port());
    EXPECT_TRUE(older.raw(old_hello({"NT LM 0.12"})).empty());
}

// \\PS5 in File Explorer shows the shares. Windows asks for them over a pipe
// in a share of its own, IPC$, speaking DCE/RPC.
TEST_F(SmbMessages, ListsItsSharesThroughThePipe)
{
    Server server(share_);
    Client client(server.port());
    ASSERT_TRUE(client.sign_in("orion", kPassword));
    ASSERT_TRUE(client.open_share("IPC$"));
    EXPECT_EQ(client.create("lsarpc", kOpenExisting, 0).status, kNameNotFound);
    const Bytes pipe = handle_of(client.create("srvsvc", kOpenExisting, 0));
    ASSERT_EQ(pipe.size(), 16u);
    EXPECT_EQ(handle_of(client.create("\\PIPE\\SRVSVC", kOpenExisting, 0)).size(), 16u);

    // An RPC message: version 5, its kind, "first and last piece", numbers
    // low byte first, its length and the call's number; then its body.
    const auto rpc = [](std::uint8_t kind, std::uint32_t call, const Bytes &body)
    {
        Bytes message(16, 0);
        message[0] = 5;
        message[2] = kind;
        message[3] = 3;
        message[4] = 0x10;
        put(message, 8, 16 + body.size(), 2);
        put(message, 12, call, 4);
        return join(std::move(message), body);
    };
    // NDR, the one way of writing values the server takes.
    const Bytes ndr = {0x04, 0x5d, 0x88, 0x8a, 0xeb, 0x1c, 0xc9, 0x11, 0x9f, 0xe8,
                       0x08, 0x00, 0x2b, 0x10, 0x48, 0x60, 0x02, 0x00, 0x00, 0x00};
    // A BIND: the sizes of pieces, then the interfaces asked for, each with
    // the ways of writing the client offers for it.
    const auto bind = [&ndr](bool in_ndr)
    {
        Bytes body(12, 0);
        put(body, 0, 4280, 2);
        put(body, 2, 4280, 2);
        body[8] = 1; // one interface
        Bytes context(4, 0);
        context[2] = 1;                          // one way of writing it
        context.insert(context.end(), 20, 0x75); // the interface: the pipe has one
        return join(join(std::move(body), context), in_ndr ? ndr : Bytes(20, 0x11));
    };

    // Written to the pipe, the answer waits to be read.
    EXPECT_EQ(client.write(pipe, std::string(1, 'x'), 0).status, kOk); // not RPC: no answer
    EXPECT_EQ(client.send(client.read_request(pipe, 1024, 0)).status, kEndOfFile);
    const Bytes hello = rpc(11, 7, bind(true));
    EXPECT_EQ(client.write(pipe, std::string(hello.begin(), hello.end()), 0).status, kOk);
    const Bytes accepted = client.read(pipe, 1024, 0);
    ASSERT_GE(accepted.size(), 68u);
    EXPECT_EQ(accepted[2], 12); // a BIND_ACK
    EXPECT_EQ(get(accepted, 8, 2), accepted.size());
    EXPECT_EQ(get(accepted, 12, 4), 7u);                                 // to the same call
    EXPECT_EQ(get(accepted, 44, 2), 0u);                                 // the interface: taken
    EXPECT_EQ(Bytes(accepted.begin() + 48, accepted.begin() + 68), ndr); // in NDR
    EXPECT_EQ(client.send(client.read_request(pipe, 1024, 0)).status, kEndOfFile); // read once
    // Or sent and answered in one go, which is what Windows does.
    const Bytes refused = ioctl_data(client.ioctl(pipe, kTransceive, rpc(11, 8, bind(false))));
    ASSERT_GE(refused.size(), 68u);
    EXPECT_EQ(get(refused, 44, 2), 2u); // no way of writing they both know

    // NetShareEnumAll (operation 15): the shares, and the pipe's own.
    Bytes ask_shares(8, 0);
    put(ask_shares, 6, 15, 2);
    ask_shares.resize(48, 0);
    const Bytes shares = ioctl_data(client.ioctl(pipe, kTransceive, rpc(0, 9, ask_shares)));
    ASSERT_GE(shares.size(), 64u);
    EXPECT_EQ(shares[2], 2); // a response
    EXPECT_EQ(get(shares, 8, 2), shares.size());
    EXPECT_EQ(get(shares, 12, 4), 9u);
    EXPECT_EQ(get(shares, 36, 4), 2u); // two of them
    EXPECT_TRUE(contains(shares, utf16("usb0")));
    EXPECT_TRUE(contains(shares, utf16("IPC$")));
    EXPECT_EQ(get(shares, shares.size() - 16, 4), 2u); // two in all
    EXPECT_EQ(get(shares, shares.size() - 4, 4), 0u);  // and it went well
    // An answer longer than the room the request gives is cut to it.
    EXPECT_EQ(ioctl_data(client.ioctl(pipe, kTransceive, rpc(0, 10, ask_shares), 32)).size(), 32u);
    // Any other operation is one the pipe does not have.
    put(ask_shares, 6, 16, 2);
    const Bytes fault = ioctl_data(client.ioctl(pipe, kTransceive, rpc(0, 11, ask_shares)));
    ASSERT_GE(fault.size(), 28u);
    EXPECT_EQ(fault[2], 3);
    EXPECT_EQ(get(fault, 24, 4), 0x1c010002u);

    // Other controls: where the share really is (it is here), anything else,
    // and the pipe's on what is no pipe.
    EXPECT_EQ(client.ioctl(pipe, 0x00060194u, {}).status, kFsDriverRequired);
    EXPECT_EQ(client.ioctl(pipe, 0x00090028u, {}).status, kNotSupported);
    EXPECT_EQ(client.ioctl(Bytes(16, 0), kTransceive, rpc(0, 12, ask_shares)).status,
              kInvalidHandle);

    // A pipe has facts too, and takes being told others.
    const Bytes facts = info_of(client.query(pipe, kOfAFile, kBasic));
    ASSERT_EQ(facts.size(), 40u);
    EXPECT_EQ(get(facts, 32, 4), 0x80u); // a normal file, to Windows
    EXPECT_EQ(client.set(pipe, kBasic, Bytes(40, 0)).status, kOk);
    EXPECT_EQ(client.close(pipe).status, kOk);
    EXPECT_EQ(client.close(pipe).status, kInvalidHandle);
    EXPECT_EQ(client.simple(kTreeDisconnect).status, kOk);
}

// Explorer's Properties, its columns and the free space in its status bar
// all come from questions about a file, a folder and the drive.
TEST_F(SmbMessages, TellsAboutAFileAFolderAndTheDrive)
{
    Server server(share_);
    Client client(server.port());
    ASSERT_TRUE(ready(client));
    const Bytes notes = client.open("notes.txt", false);
    const Bytes games = client.open("Games", true);
    const Bytes alpha = client.open("games\\ALPHA.TXT", false); // Windows' way with case
    ASSERT_EQ(notes.size(), 16u);
    ASSERT_EQ(games.size(), 16u);
    ASSERT_EQ(alpha.size(), 16u);
    struct stat real
    {
    };
    ASSERT_EQ(::stat((share_ + "/notes.txt").c_str(), &real), 0);

    // Standard: the room it takes, its length, its links, pending deletion,
    // folder or not.
    Bytes info = info_of(client.query(notes, kOfAFile, kStandard));
    ASSERT_EQ(info.size(), 24u);
    EXPECT_EQ(get(info, 0, 8), 4096u);
    EXPECT_EQ(get(info, 8, 8), notes_.size());
    EXPECT_EQ(get(info, 16, 4), 1u);
    EXPECT_EQ(info[20], 0);
    EXPECT_EQ(info[21], 0);
    info = info_of(client.query(games, kOfAFile, kStandard));
    ASSERT_EQ(info.size(), 24u);
    EXPECT_EQ(get(info, 8, 8), 0u);
    EXPECT_EQ(info[21], 1);

    // Basic: its times and attributes. On a share that only reads, every
    // file says it cannot be written.
    info = info_of(client.query(notes, kOfAFile, kBasic));
    ASSERT_EQ(info.size(), 40u);
    EXPECT_EQ(get(info, 16, 8), filetime(real.st_mtime));
    EXPECT_EQ(get(info, 32, 4), kArchive | kReadOnly);
    info = info_of(client.query(games, kOfAFile, kBasic));
    ASSERT_EQ(info.size(), 40u);
    EXPECT_EQ(get(info, 32, 4), kDirectory | kReadOnly);

    // NetworkOpen: both at once, as a copy asks.
    info = info_of(client.query(notes, kOfAFile, 34));
    ASSERT_EQ(info.size(), 56u);
    EXPECT_EQ(get(info, 16, 8), filetime(real.st_mtime));
    EXPECT_EQ(get(info, 40, 8), notes_.size());
    EXPECT_EQ(get(info, 48, 4), kArchive | kReadOnly);

    // Its name, under the share and as the drive spells it.
    info = info_of(client.query(alpha, kOfAFile, kName));
    ASSERT_EQ(info.size(), 4u + 32u);
    EXPECT_EQ(get(info, 0, 4), 32u);
    EXPECT_EQ(from_utf16(info, 4, 32), "\\Games\\alpha.txt");
    EXPECT_EQ(info_of(client.query(alpha, kOfAFile, 48)), info); // "normalized": the same

    // All: those together, and what it may be used for.
    info = info_of(client.query(notes, kOfAFile, 18));
    ASSERT_EQ(info.size(), 100u + 20u);
    EXPECT_EQ(get(info, 16, 8), filetime(real.st_mtime));
    EXPECT_EQ(get(info, 32, 4), kArchive | kReadOnly);
    EXPECT_EQ(get(info, 48, 8), notes_.size());
    EXPECT_EQ(get(info, 64, 8), real.st_ino);
    EXPECT_EQ(get(info, 76, 4), 0x001200a9u); // to read
    EXPECT_EQ(from_utf16(info, 100, get(info, 96, 4)), "\\notes.txt");

    // Its one stream of data; a folder has none.
    info = info_of(client.query(notes, kOfAFile, 22));
    ASSERT_EQ(info.size(), 24u + 14u);
    EXPECT_EQ(get(info, 8, 8), notes_.size());
    EXPECT_EQ(from_utf16(info, 24, get(info, 4, 4)), "::$DATA");
    const Reply none = client.query(games, kOfAFile, 22);
    EXPECT_EQ(none.status, kOk);
    EXPECT_TRUE(info_of(none).empty());

    // The smaller facts: each of the length Windows expects of it.
    info = info_of(client.query(notes, kOfAFile, 6));
    ASSERT_EQ(info.size(), 8u);
    EXPECT_EQ(get(info, 0, 8), real.st_ino);
    info = info_of(client.query(notes, kOfAFile, 8));
    ASSERT_EQ(info.size(), 4u);
    EXPECT_EQ(get(info, 0, 4), 0x001200a9u);
    info = info_of(client.query(notes, kOfAFile, 28));
    ASSERT_EQ(info.size(), 16u);
    EXPECT_EQ(get(info, 0, 8), notes_.size());
    info = info_of(client.query(notes, kOfAFile, 59));
    ASSERT_EQ(info.size(), 24u);
    EXPECT_EQ(get(info, 8, 8), real.st_ino);
    const std::pair<int, std::size_t> lengths[] = {{7, 4}, {14, 8}, {16, 4}, {17, 4}, {35, 8}};
    for (const auto &[kind, length] : lengths)
    {
        EXPECT_EQ(info_of(client.query(notes, kOfAFile, static_cast<std::uint8_t>(kind))).size(),
                  length)
            << "fact " << kind;
    }

    // What cannot be answered: a fact there is not, an answer that does not
    // fit (a name is cut to the room, anything else refused), a handle that
    // is none, a kind of question there is not.
    EXPECT_EQ(client.query(notes, kOfAFile, 99).status, kInvalidInfoClass);
    EXPECT_EQ(client.query(notes, kOfAFile, kStandard, 8).status, kInfoLengthMismatch);
    const Reply cut = client.query(alpha, kOfAFile, kName, 12);
    EXPECT_EQ(cut.status, kBufferOverflow);
    EXPECT_EQ(info_of(cut).size(), 12u);
    EXPECT_EQ(client.query(Bytes(16, 0), kOfAFile, kStandard).status, kInvalidHandle);
    EXPECT_EQ(client.query(notes, 4, 0).status, kNotSupported);

    // The drive: its label (the share's name), its size and what is free in
    // units of 4096 bytes, that it is a disk, and the file system it claims.
    info = info_of(client.query(notes, kOfTheDrive, 1));
    ASSERT_EQ(info.size(), 18u + 8u);
    EXPECT_EQ(get(info, 8, 4), 0x50533500u);
    EXPECT_EQ(from_utf16(info, 18, get(info, 12, 4)), "usb0");
    struct statvfs drive
    {
    };
    ASSERT_EQ(::statvfs(share_.c_str(), &drive), 0);
    const std::uint64_t units = static_cast<std::uint64_t>(drive.f_blocks) * drive.f_frsize / 4096u;
    info = info_of(client.query(notes, kOfTheDrive, 3));
    ASSERT_EQ(info.size(), 24u);
    EXPECT_EQ(get(info, 0, 8), units);
    EXPECT_LE(get(info, 8, 8), units);
    EXPECT_EQ(get(info, 16, 4) * get(info, 20, 4), 4096u);
    info = info_of(client.query(notes, kOfTheDrive, 7));
    ASSERT_EQ(info.size(), 32u);
    EXPECT_EQ(get(info, 0, 8), units);
    EXPECT_EQ(get(info, 24, 4) * get(info, 28, 4), 4096u);
    info = info_of(client.query(notes, kOfTheDrive, 4));
    ASSERT_EQ(info.size(), 8u);
    EXPECT_EQ(get(info, 0, 4), 7u); // a disk
    info = info_of(client.query(notes, kOfTheDrive, 5));
    ASSERT_EQ(info.size(), 12u + 8u);
    EXPECT_EQ(get(info, 0, 4), 0x6u); // names keep their case, and are Unicode
    EXPECT_EQ(get(info, 4, 4), 255u);
    EXPECT_EQ(from_utf16(info, 12, get(info, 8, 4)), "NTFS");
    info = info_of(client.query(notes, kOfTheDrive, 11));
    ASSERT_EQ(info.size(), 28u);
    EXPECT_EQ(get(info, 0, 4), 512u);
    EXPECT_EQ(client.query(notes, kOfTheDrive, 2).status, kInvalidInfoClass);
    EXPECT_EQ(client.query(notes, kOfTheDrive, 1, 20).status, kBufferOverflow);

    // Who may do what: everyone, everything. Asked with too little room,
    // the server says how much it takes.
    info = info_of(client.query(notes, kOfTheOwner, 0));
    ASSERT_EQ(info.size(), 72u);
    EXPECT_EQ(info[0], 1);
    EXPECT_EQ(get(info, 2, 2), 0x8004u);
    const Reply small = client.query(notes, kOfTheOwner, 0, 10);
    EXPECT_EQ(small.status, kBufferTooSmall);
    EXPECT_EQ(small.at(8, 4), 72u);

    // Closing can tell the file's last facts.
    const Reply closed = client.close(notes, true);
    EXPECT_EQ(closed.status, kOk);
    EXPECT_EQ(closed.at(2, 2), 1u);
    EXPECT_EQ(closed.at(48, 8), notes_.size());
    EXPECT_EQ(closed.at(56, 4), kArchive | kReadOnly);
    EXPECT_EQ(client.close(games).at(48, 8), 0u); // not asked: not told
}

// A folder is listed in the form the client asks for, and in as many
// answers as the room it gives makes necessary.
TEST_F(SmbMessages, ListsInEveryFormAndInPages)
{
    Server server(share_);
    Client client(server.port());
    ASSERT_TRUE(ready(client));
    const Bytes root = client.open("", true);
    ASSERT_EQ(root.size(), 16u);
    const std::vector<std::string> all = {".", "..", ".hidden", "Empty", "Games", "notes.txt"};
    for (const int number_of_form : {1, 2, 3, 37, 38})
    {
        const auto form = static_cast<std::uint8_t>(number_of_form);
        const std::vector<Entry> entries =
            entries_of(client.query_directory(root, "*", form), form);
        ASSERT_EQ(entries.size(), all.size()) << "form " << number_of_form;
        for (std::size_t i = 0; i < all.size(); ++i)
            EXPECT_EQ(entries[i].name, all[i]) << "form " << number_of_form;
        EXPECT_EQ(entries[0].attributes, kDirectory | kReadOnly);
        // A name that starts with a dot is hidden, as it is on the console.
        EXPECT_EQ(entries[2].attributes, kArchive | kReadOnly | kHidden);
        EXPECT_EQ(entries[4].attributes, kDirectory | kReadOnly);
        EXPECT_EQ(entries[4].size, 0u);
        EXPECT_EQ(entries[5].attributes, kArchive | kReadOnly);
        EXPECT_EQ(entries[5].size, notes_.size());
    }

    // One name an answer, until there are no more.
    std::vector<std::string> paged;
    Reply page = client.query_directory(root, "*", 12, 1 | 2);
    while (page.status == kOk && paged.size() < 20)
    {
        const std::vector<Entry> one = entries_of(page, 12);
        ASSERT_EQ(one.size(), 1u);
        paged.push_back(one[0].name);
        page = client.query_directory(root, "*", 12, 2);
    }
    EXPECT_EQ(page.status, kNoMoreFiles);
    EXPECT_EQ(paged, all);

    // As many as fit the room: here one, and the next answer goes on from
    // it. Room for none at all is said to be too small.
    std::vector<Entry> some = entries_of(client.query_directory(root, "*", 37, 1, 110), 37);
    ASSERT_EQ(some.size(), 1u);
    EXPECT_EQ(some[0].name, ".");
    some = entries_of(client.query_directory(root, "*", 37, 0, 110), 37);
    ASSERT_EQ(some.size(), 1u);
    EXPECT_EQ(some[0].name, "..");
    EXPECT_EQ(client.query_directory(root, "*", 37, 1, 50).status, kBufferTooSmall);

    // What is no listing: a form there is not, a file, a handle that is none.
    EXPECT_EQ(client.query_directory(root, "*", 99).status, kInvalidInfoClass);
    const Bytes notes = client.open("notes.txt", false);
    EXPECT_EQ(client.query_directory(notes, "*").status, kInvalidParameter);
    EXPECT_EQ(client.query_directory(Bytes(16, 0), "*").status, kInvalidHandle);
    // A folder cannot be read or written as a file is.
    EXPECT_EQ(client.send(client.read_request(root, 16, 0)).status, kInvalidDeviceRequest);
}

// Names go over the wire in UTF-16 and are kept in UTF-8: whatever the
// script, both ways.
TEST_F(SmbMessages, SpeaksNamesInAnyScript)
{
    // "Cafe" with its accent, a last-quarter moon, a crescent moon from beyond the basic
    // plane (two UTF-16 units, four bytes of UTF-8).
    const std::u16string wide = u"Caf\u00e9 \u263e \U0001F319.txt";
    const std::string narrow = "Caf\xc3\xa9 \xe2\x98\xbe \xf0\x9f\x8c\x99.txt";
    write_file("/" + narrow, "tea");
    Server server(share_, 0, true);
    Client client(server.port());
    ASSERT_TRUE(ready(client));
    const Bytes root = client.open("", true);
    const Reply listing = client.query_directory(root, "Caf*");
    ASSERT_EQ(listing.status, kOk);
    const std::size_t length = get(listing.bytes, 72 + 8, 4);
    ASSERT_LE(84 + length, listing.bytes.size());
    EXPECT_EQ(
        Bytes(listing.bytes.begin() + 84, listing.bytes.begin() + 84 + static_cast<long>(length)),
        utf16(wide));
    const Bytes file = handle_of(client.create(utf16(wide), kOpenExisting, kAFile));
    ASSERT_EQ(file.size(), 16u);
    const Bytes tea = client.read(file, 16, 0);
    EXPECT_EQ(std::string(tea.begin(), tea.end()), "tea");
    // And a file made by such a name is there under it.
    const std::u16string made = u"\u6708\u306e\u5ead.sav"; // "moon garden", in Japanese
    ASSERT_EQ(client.create(utf16(made), kCreateNew, kAFile, kToWrite).status, kOk);
    EXPECT_TRUE(there("/\xe6\x9c\x88\xe3\x81\xae\xe5\xba\xad.sav"));
    // A name longer than any path the server keeps is no file's.
    EXPECT_EQ(client.create(std::string(1100, 'a'), kOpenExisting, kAFile).status, kNameInvalid);
}

// What Explorer does to a share it may write: new files and folders, saving
// over, renaming, deleting.
TEST_F(SmbMessages, WritesRenamesAndDeletes)
{
    Server server(share_, 0, true);
    Client client(server.port());
    ASSERT_TRUE(ready(client));

    // A new file: made, written in two pieces, read back, there on the disk.
    const Reply made = client.create("Games\\save.dat", kCreateNew, kAFile, kToWrite);
    ASSERT_EQ(made.status, kOk);
    EXPECT_EQ(made.at(4, 4), kCreated);
    EXPECT_EQ(made.at(56, 4), kArchive); // and not read-only here
    const Bytes save = handle_of(made);
    EXPECT_EQ(client.create("Games\\save.dat", kCreateNew, kAFile, kToWrite).status,
              kNameCollision);
    EXPECT_EQ(client.write(save, "moon ", 0).status, kOk);
    const Reply wrote = client.write(save, "garden", 5);
    EXPECT_EQ(wrote.status, kOk);
    EXPECT_EQ(wrote.at(4, 4), 6u); // the bytes it took
    const Bytes back = client.read(save, 64, 0);
    EXPECT_EQ(std::string(back.begin(), back.end()), "moon garden");
    EXPECT_EQ(on_disk("/Games/save.dat"), "moon garden");
    EXPECT_EQ(client.send(client.read_request(save, 16, 100)).status, kEndOfFile);
    EXPECT_EQ(get(info_of(client.query(save, kOfAFile, 8)), 0, 4), 0x001f01ffu); // all may be done

    // Its length set, and its time: a copy keeps the original's.
    EXPECT_EQ(client.set(save, kEndOfFileInfo, number(4, 8)).status, kOk);
    EXPECT_EQ(on_disk("/Games/save.dat"), "moon");
    EXPECT_EQ(client.set(save, 19, number(1 << 20, 8)).status,
              kOk); // room asked for: nothing to do
    EXPECT_EQ(on_disk("/Games/save.dat"), "moon");
    Bytes times(40, 0);
    put(times, 16, filetime(1700000000), 8);
    EXPECT_EQ(client.set(save, kBasic, times).status, kOk);
    struct stat on_disk_now
    {
    };
    ASSERT_EQ(::stat((share_ + "/Games/save.dat").c_str(), &on_disk_now), 0);
    EXPECT_EQ(on_disk_now.st_mtime, 1700000000);
    EXPECT_EQ(client.set(save, kBasic, Bytes(40, 0)).status, kOk); // no time given: none changed
    ASSERT_EQ(::stat((share_ + "/Games/save.dat").c_str(), &on_disk_now), 0);
    EXPECT_EQ(on_disk_now.st_mtime, 1700000000);
    // Its owner cannot be changed, and Windows is not told no.
    EXPECT_EQ(client.set(save, 0, Bytes(20, 0), kOfTheOwner).status, kOk);
    EXPECT_EQ(client.set(save, 99, Bytes(8, 0)).status, kInvalidInfoClass);

    // Renamed: within the share, onto another name only when told it may,
    // and never out of the share.
    EXPECT_EQ(client.set(save, kRename, rename_to("Games\\moon.dat", false)).status, kOk);
    EXPECT_FALSE(there("/Games/save.dat"));
    EXPECT_EQ(on_disk("/Games/moon.dat"), "moon");
    EXPECT_EQ(client.set(save, kRename, rename_to("Games\\alpha.txt", false)).status,
              kNameCollision);
    EXPECT_EQ(on_disk("/Games/alpha.txt"), "alpha");
    EXPECT_EQ(client.set(save, kRename, rename_to("..\\up.dat", true)).status, kNameInvalid);
    EXPECT_EQ(client.set(save, kRename, rename_to("Games\\..\\..\\up.dat", true)).status,
              kNameInvalid);
    EXPECT_FALSE(fs::exists(base_ + "/up.dat"));
    EXPECT_EQ(client.set(save, kRename, Bytes(8, 0)).status, kInvalidParameter);
    EXPECT_EQ(client.set(save, kRename, rename_to("Nowhere\\moon.dat", false)).status,
              kNameNotFound);
    EXPECT_EQ(client.set(save, kRename, rename_to("notes.txt\\moon.dat", false)).status,
              kPathNotFound);
    EXPECT_EQ(client.set(save, kRename, rename_to("Empty", true)).status, kFileIsADirectory);
    EXPECT_TRUE(fs::is_directory(share_ + "/Empty"));
    EXPECT_EQ(client.set(save, kRename, rename_to("Games\\alpha.txt", true)).status, kOk);
    EXPECT_FALSE(there("/Games/moon.dat"));
    EXPECT_EQ(on_disk("/Games/alpha.txt"), "moon");
    // Its name says where it is now.
    Bytes info = info_of(client.query(save, kOfAFile, kName));
    EXPECT_EQ(from_utf16(info, 4, get(info, 0, 4)), "\\Games\\alpha.txt");

    // Deleted: marked, which shows; unmarked; marked the newer way; gone
    // when it is closed, and its handle with it.
    EXPECT_EQ(client.set(save, kDisposition, {1}).status, kOk);
    info = info_of(client.query(save, kOfAFile, kStandard));
    ASSERT_EQ(info.size(), 24u);
    EXPECT_EQ(info[20], 1);
    EXPECT_EQ(client.set(save, kDisposition, {0}).status, kOk);
    EXPECT_EQ(info_of(client.query(save, kOfAFile, kStandard))[20], 0);
    EXPECT_EQ(client.set(save, 64, number(1, 4)).status, kOk);
    EXPECT_TRUE(there("/Games/alpha.txt"));
    EXPECT_EQ(client.close(save).status, kOk);
    EXPECT_FALSE(there("/Games/alpha.txt"));
    EXPECT_EQ(client.close(save).status, kInvalidHandle);
    EXPECT_EQ(client.write(save, "late", 0).status, kInvalidHandle);

    // Folders: made, not deleted while something is in them, deleted empty.
    const Reply folder = client.create("Saves", kCreateNew, kAFolder, kToWrite);
    ASSERT_EQ(folder.status, kOk);
    EXPECT_EQ(folder.at(4, 4), kCreated);
    EXPECT_EQ(folder.at(56, 4), kDirectory);
    EXPECT_TRUE(fs::is_directory(share_ + "/Saves"));
    const Bytes saves = handle_of(folder);
    const Bytes one = handle_of(client.create("Saves\\one.sav", kCreateNew, kAFile, kToWrite));
    ASSERT_EQ(one.size(), 16u);
    EXPECT_EQ(client.close(one).status, kOk);
    EXPECT_EQ(client.set(saves, kDisposition, {1}).status, kDirectoryNotEmpty);
    EXPECT_EQ(client.create("Saves", kOpenExisting, kAFolder | kDeleteOnClose, kToDelete).status,
              kDirectoryNotEmpty);
    // A folder has no length to set, and is not written to.
    EXPECT_EQ(client.set(saves, kEndOfFileInfo, number(0, 8)).status, kInvalidParameter);
    EXPECT_EQ(client.write(saves, "x", 0).status, kInvalidDeviceRequest);
    // The file in it opened "to delete when closed", which is how Explorer
    // deletes; then the folder.
    const Bytes doomed = handle_of(
        client.create("Saves\\one.sav", kOpenExisting, kAFile | kDeleteOnClose, kToDelete));
    ASSERT_EQ(doomed.size(), 16u);
    EXPECT_TRUE(there("/Saves/one.sav"));
    EXPECT_EQ(client.close(doomed).status, kOk);
    EXPECT_FALSE(there("/Saves/one.sav"));
    EXPECT_EQ(client.set(saves, kDisposition, {1}).status, kOk);
    EXPECT_EQ(client.close(saves).status, kOk);
    EXPECT_FALSE(there("/Saves"));
}

// To Windows capitals do not tell names apart; on the console's own storage
// they do. A rename finds its folder however that was typed, and what has the
// new name already in other capitals is in its way.
TEST_F(SmbMessages, RenamesWhateverTheCapitals)
{
    Server server(share_, 0, true);
    Client client(server.port());
    ASSERT_TRUE(ready(client));
    const Bytes file = handle_of(client.create("GAMES\\BETA.bin", kOpenExisting, kAFile, kToWrite));
    ASSERT_EQ(file.size(), 16u);
    EXPECT_EQ(client.set(file, kRename, rename_to("GAMES\\Gamma.bin", false)).status, kOk);
    EXPECT_FALSE(there("/Games/beta.bin"));
    EXPECT_TRUE(there("/Games/Gamma.bin"));
    // Nothing but its own capitals.
    EXPECT_EQ(client.set(file, kRename, rename_to("games\\GAMMA.bin", false)).status, kOk);
    EXPECT_FALSE(there("/Games/Gamma.bin"));
    EXPECT_TRUE(there("/Games/GAMMA.bin"));
    EXPECT_EQ(client.set(file, kRename, rename_to("Games\\ALPHA.TXT", false)).status,
              kNameCollision);
    EXPECT_EQ(on_disk("/Games/alpha.txt"), "alpha");
    // Taking its place leaves one file, under the name that was asked for.
    EXPECT_EQ(client.set(file, kRename, rename_to("Games\\ALPHA.TXT", true)).status, kOk);
    EXPECT_FALSE(there("/Games/alpha.txt"));
    EXPECT_FALSE(there("/Games/GAMMA.bin"));
    EXPECT_EQ(on_disk("/Games/ALPHA.TXT"), std::string(5000, 'b'));
    const Bytes info = info_of(client.query(file, kOfAFile, kName));
    EXPECT_EQ(from_utf16(info, 4, get(info, 0, 4)), "\\Games\\ALPHA.TXT");
}

// CREATE says what to do when the name is there and when it is not, and
// what it must be: each combination has its answer.
TEST_F(SmbMessages, OpensOnlyWhatFitsTheRequest)
{
    Server server(share_, 0, true);
    Client client(server.port());
    ASSERT_TRUE(ready(client));
    EXPECT_EQ(client.create("notes.txt", kOpenExisting, kAFolder).status, kNotADirectory);
    EXPECT_EQ(client.create("Games", kOpenExisting, kAFile).status, kFileIsADirectory);
    EXPECT_EQ(client.create("nothing.txt", kOpenExisting, kAFile).status, kNameNotFound);
    EXPECT_EQ(client.create("Nowhere\\nothing.txt", kOpenExisting, kAFile).status, kPathNotFound);
    EXPECT_EQ(client.create("notes.txt\\inside.txt", kOpenExisting, kAFile).status, kPathNotFound);
    EXPECT_EQ(client.create("nothing.txt", kOverwrite, kAFile, kToWrite).status, kNameNotFound);
    EXPECT_EQ(client.create("notes.txt", 9, kAFile).status, kInvalidParameter);
    // A stream of a file, a way out of the share: no such names.
    EXPECT_EQ(client.create("notes.txt:hidden", kOpenExisting, kAFile).status, kNameInvalid);
    EXPECT_EQ(client.create("..\\outside.txt", kCreateNew, kAFile, kToWrite).status, kNameInvalid);
    EXPECT_EQ(client.create("Games\\..\\..\\outside.txt", kOpenOrCreate, kAFile, kToWrite).status,
              kNameInvalid);
    EXPECT_FALSE(fs::exists(base_ + "/outside.txt"));

    // Open or make: made the first time, opened the second.
    Reply reply = client.create("Games\\new.txt", kOpenOrCreate, kAFile, kToWrite);
    ASSERT_EQ(reply.status, kOk);
    EXPECT_EQ(reply.at(4, 4), kCreated);
    EXPECT_EQ(client.write(handle_of(reply), "first", 0).status, kOk);
    reply = client.create("Games\\new.txt", kOpenOrCreate, kAFile, kToWrite);
    ASSERT_EQ(reply.status, kOk);
    EXPECT_EQ(reply.at(4, 4), kOpened);
    EXPECT_EQ(reply.at(48, 8), 5u); // its length, as it is
    EXPECT_EQ(on_disk("/Games/new.txt"), "first");
    // Save over: emptied, whichever of the three ways it is asked.
    reply = client.create("Games\\new.txt", kOverwriteOrCreate, kAFile, kToWrite);
    ASSERT_EQ(reply.status, kOk);
    EXPECT_EQ(reply.at(4, 4), kOverwritten);
    EXPECT_EQ(on_disk("/Games/new.txt"), "");
    EXPECT_EQ(client.write(handle_of(reply), "second", 0).status, kOk);
    reply = client.create("Games\\new.txt", kOverwrite, kAFile, kToWrite);
    ASSERT_EQ(reply.status, kOk);
    EXPECT_EQ(reply.at(4, 4), kOverwritten);
    EXPECT_EQ(on_disk("/Games/new.txt"), "");
    EXPECT_EQ(client.write(handle_of(reply), "third", 0).status, kOk);
    reply = client.create("Games\\new.txt", kReplace, kAFile, kToWrite);
    ASSERT_EQ(reply.status, kOk);
    EXPECT_EQ(reply.at(4, 4), kReplaced);
    EXPECT_EQ(on_disk("/Games/new.txt"), "");
    reply = client.create("Games\\other.txt", kReplace, kAFile, kToWrite);
    ASSERT_EQ(reply.status, kOk);
    EXPECT_EQ(reply.at(4, 4), kCreated);
    reply = client.create("Games\\third.txt", kOverwriteOrCreate, kAFile, kToWrite);
    ASSERT_EQ(reply.status, kOk);
    EXPECT_EQ(reply.at(4, 4), kCreated);

    // Windows does not tell upper case from lower, the console's drives do:
    // a name is found whatever its case, and a new file goes into the folder
    // that is there, not into a second one spelled differently.
    const Bytes notes = client.open("NOTES.TXT", false);
    ASSERT_EQ(notes.size(), 16u);
    const Bytes text = client.read(notes, 4096, 0);
    EXPECT_EQ(std::string(text.begin(), text.end()), notes_);
    ASSERT_EQ(client.create("games\\Loud.TXT", kCreateNew, kAFile, kToWrite).status, kOk);
    EXPECT_TRUE(there("/Games/Loud.TXT"));
    EXPECT_FALSE(there("/games"));
    // "All that I may" (MAXIMUM_ALLOWED) is, on a share that may be written,
    // to write.
    const Bytes all = handle_of(client.create("Games\\new.txt", kOpenExisting, kAFile, kAllItMay));
    ASSERT_EQ(all.size(), 16u);
    EXPECT_EQ(client.write(all, "all", 0).status, kOk);
    EXPECT_EQ(on_disk("/Games/new.txt"), "all");
    // A name longer than the drive takes is no name.
    EXPECT_EQ(client.create(std::string(300, 'n'), kCreateNew, kAFile, kToWrite).status,
              kNameInvalid);
}

// A share that may be written still has handles that may not: those opened
// to read. Writing through one is refused as that, not as a fault of the
// drive (which Windows shows as "an unexpected network error").
TEST_F(SmbMessages, AHandleOpenedToReadDoesNotWrite)
{
    Server server(share_, 0, true);
    Client client(server.port());
    ASSERT_TRUE(ready(client));
    const Bytes notes = client.open("notes.txt", false);
    ASSERT_EQ(notes.size(), 16u);
    EXPECT_EQ(client.write(notes, "x", 0).status, kAccessDenied);
    EXPECT_EQ(client.set(notes, kEndOfFileInfo, number(0, 8)).status, kAccessDenied);
    EXPECT_EQ(on_disk("/notes.txt"), notes_);
    // Another handle to the same file, opened to write, does.
    const Bytes writer = handle_of(client.create("notes.txt", kOpenExisting, kAFile, kToWrite));
    ASSERT_EQ(writer.size(), 16u);
    EXPECT_EQ(client.write(writer, "They", 0).status, kOk);
    EXPECT_EQ(on_disk("/notes.txt").substr(0, 8), "Theymoon");
    EXPECT_EQ(client.write(notes, "x", 0).status, kAccessDenied);
}

// The share may write and the drive may still say no: the client is told
// which no it was. (Root is told no by nothing, so as root there is nothing
// to see.)
TEST_F(SmbMessages, PassesOnWhatTheDriveRefuses)
{
    if (::geteuid() == 0)
        GTEST_SKIP() << "root may write anywhere";
    fs::permissions(share_ + "/notes.txt", fs::perms::owner_read);
    fs::permissions(share_ + "/Empty", fs::perms::owner_read | fs::perms::owner_exec);
    Server server(share_, 0, true);
    Client client(server.port());
    ASSERT_TRUE(ready(client));
    // Explorer asks for more than it needs, often: a file that may only be
    // read is opened all the same, to read.
    const Bytes notes = handle_of(client.create("notes.txt", kOpenExisting, kAFile, kToWrite));
    ASSERT_EQ(notes.size(), 16u);
    const Bytes text = client.read(notes, 4096, 0);
    EXPECT_EQ(std::string(text.begin(), text.end()), notes_);
    EXPECT_EQ(client.write(notes, "x", 0).status, kAccessDenied);
    EXPECT_EQ(client.set(notes, kEndOfFileInfo, number(0, 8)).status, kAccessDenied);
    // Saving over it would empty it first: refused.
    EXPECT_EQ(client.create("notes.txt", kOverwrite, kAFile, kToWrite).status, kAccessDenied);
    EXPECT_EQ(on_disk("/notes.txt"), notes_);
    // A folder that takes nothing new.
    EXPECT_EQ(client.create("Empty\\new.txt", kCreateNew, kAFile, kToWrite).status, kAccessDenied);
    EXPECT_EQ(client.create("Empty\\Saves", kCreateNew, kAFolder, kToWrite).status, kAccessDenied);
    EXPECT_TRUE(fs::is_empty(share_ + "/Empty"));
    fs::permissions(share_ + "/Empty", fs::perms::owner_all);
}

// With every request a client asks for credits: how many requests it may
// have under way. It is never left with none, which would silence it, nor
// given more than 512.
TEST_F(SmbMessages, GrantsCreditsWithinItsLimits)
{
    Server server(share_);
    Client client(server.port());
    ASSERT_TRUE(ready(client));
    Bytes nothing(4, 0);
    put(nothing, 0, 4, 2);
    const auto granted = [&](std::uint16_t cost, std::uint16_t asked)
    {
        Bytes echo = client.request(kEcho, nothing);
        put(echo, 6, cost, 2);
        put(echo, 14, asked, 2);
        const Reply reply = client.send(std::move(echo));
        EXPECT_EQ(reply.status, kOk);
        return get(reply.bytes, 14, 2);
    };
    EXPECT_EQ(granted(1, 32), 32u);
    EXPECT_EQ(granted(1, 0), 1u); // what the request cost, at least
    EXPECT_EQ(granted(0, 0), 1u);
    EXPECT_EQ(granted(4, 2), 4u);
    EXPECT_EQ(granted(1, 60000), 512u);
}

// Between a folder being read and a name being told, its file may go; and a
// link may lead nowhere. Neither is listed, and neither ends the listing
// with an error.
TEST_F(SmbMessages, LeavesOutWhatIsNoLongerThere)
{
    fs::create_symlink("nowhere", share_ + "/Games/broken.txt");
    write_file("/Games/gone.txt", "soon");
    Server server(share_);
    Client client(server.port());
    ASSERT_TRUE(ready(client));
    const Bytes games = client.open("Games", true);
    ASSERT_EQ(games.size(), 16u);
    std::vector<std::string> names;
    Reply page = client.query_directory(games, "*", 37, 1 | 2);
    while (page.status == kOk && names.size() < 20)
    {
        const std::vector<Entry> one = entries_of(page, 37);
        ASSERT_EQ(one.size(), 1u);
        names.push_back(one[0].name);
        if (one[0].name == "alpha.txt")
            fs::remove(share_ + "/Games/gone.txt");
        page = client.query_directory(games, "*", 37, 2);
    }
    EXPECT_EQ(page.status, kNoMoreFiles);
    EXPECT_EQ(names, (std::vector<std::string>{".", "..", "alpha.txt", "beta.bin"}));
    // Asked for by name, what is not there is no such file.
    EXPECT_EQ(client.query_directory(games, "broken.txt").status, kNoSuchFile);
    EXPECT_EQ(client.create("Games\\broken.txt", kOpenExisting, kAFile).status, kNameNotFound);
}

// The console's own drives are shared to read only unless the player says
// otherwise: nothing a client sends may then change a byte.
TEST_F(SmbMessages, AReadOnlyShareRefusesEveryChange)
{
    Server server(share_);
    Client client(server.port());
    ASSERT_TRUE(ready(client));
    EXPECT_EQ(client.create("new.txt", kCreateNew, kAFile, kToWrite).status, kAccessDenied);
    EXPECT_EQ(client.create("new.txt", kOpenOrCreate, kAFile).status, kAccessDenied);
    EXPECT_EQ(client.create("Made", kCreateNew, kAFolder).status, kAccessDenied);
    EXPECT_EQ(client.create("notes.txt", kOverwriteOrCreate, kAFile).status, kAccessDenied);
    EXPECT_EQ(client.create("notes.txt", kOverwrite, kAFile).status, kAccessDenied);
    EXPECT_EQ(client.create("notes.txt", kReplace, kAFile).status, kAccessDenied);
    EXPECT_EQ(client.create("notes.txt", kOpenExisting, kAFile, kToWrite).status, kAccessDenied);
    EXPECT_EQ(client.create("notes.txt", kOpenExisting, kAFile, kToDelete).status, kAccessDenied);
    EXPECT_EQ(client.create("notes.txt", kOpenExisting, kAFile | kDeleteOnClose).status,
              kAccessDenied);
    // "All that I may" is, here, to read.
    EXPECT_EQ(handle_of(client.create("notes.txt", kOpenExisting, kAFile, kAllItMay)).size(), 16u);
    // "Open or make" what is there makes nothing, and is let through: to
    // read, which is all the handle then does.
    const Bytes notes = handle_of(client.create("notes.txt", kOpenOrCreate, kAFile));
    ASSERT_EQ(notes.size(), 16u);
    EXPECT_EQ(client.write(notes, "x", 0).status, kAccessDenied);
    EXPECT_EQ(client.set(notes, kEndOfFileInfo, number(0, 8)).status, kAccessDenied);
    EXPECT_EQ(client.set(notes, kDisposition, {1}).status, kAccessDenied);
    EXPECT_EQ(client.set(notes, kRename, rename_to("renamed.txt", true)).status, kAccessDenied);
    Bytes times(40, 0);
    put(times, 16, filetime(1700000000), 8);
    EXPECT_EQ(client.set(notes, kBasic, times).status, kAccessDenied);
    EXPECT_EQ(client.close(notes).status, kOk);

    EXPECT_EQ(on_disk("/notes.txt"), notes_);
    EXPECT_FALSE(there("/new.txt"));
    EXPECT_FALSE(there("/Made"));
    EXPECT_FALSE(there("/renamed.txt"));
    struct stat on_disk_now
    {
    };
    ASSERT_EQ(::stat((share_ + "/notes.txt").c_str(), &on_disk_now), 0);
    EXPECT_NE(on_disk_now.st_mtime, 1700000000);
}

// A request is answered for the session it names, the share it names and
// the file it names, when each is there; and says which is not.
TEST_F(SmbMessages, KeepsSessionsSharesAndHandlesApart)
{
    Server server(share_);
    // Before signing in, a hello, a sign-in and an echo are all there is.
    Client stranger(server.port());
    EXPECT_EQ(stranger.simple(kEcho).status, kOk);
    EXPECT_EQ(stranger.create("notes.txt", kOpenExisting, kAFile).status, kSessionDeleted);
    EXPECT_EQ(stranger.simple(kTreeDisconnect).status, kSessionDeleted);
    EXPECT_EQ(stranger.simple(kLogoff).status, kSessionDeleted);

    Client client(server.port());
    ASSERT_TRUE(client.sign_in("orion", kPassword));
    // A share that was not opened, and one there is not.
    EXPECT_EQ(client.create("notes.txt", kOpenExisting, kAFile).status, kNetworkNameDeleted);
    EXPECT_FALSE(client.open_share("usb9"));
    ASSERT_TRUE(client.open_share("USB0")); // its name in any case
    const std::uint32_t share = client.tree();
    const Bytes notes = client.open("notes.txt", false);
    ASSERT_EQ(notes.size(), 16u);
    client.use_tree(share + 5);
    EXPECT_EQ(client.send(client.read_request(notes, 16, 0)).status, kNetworkNameDeleted);
    client.use_tree(share);
    EXPECT_EQ(client.read(notes, 16, 0).size(), 16u);

    // What needs nothing done is taken; what the server does not do is said.
    EXPECT_EQ(client.simple(kFlush).status, kOk);
    EXPECT_EQ(client.simple(kLock).status, kOk);
    EXPECT_EQ(client.simple(kChangeNotify).status, kNotSupported);
    EXPECT_EQ(client.simple(18).status, kNotSupported);
    // A cancel is not answered; what is chained after it is.
    Bytes nothing(4, 0);
    put(nothing, 0, 4, 2);
    std::vector<Bytes> chain;
    chain.push_back(client.request(kCancel, nothing));
    chain.push_back(client.request(kEcho, nothing));
    const std::vector<Reply> replies = client.exchange(std::move(chain));
    ASSERT_EQ(replies.size(), 1u);
    EXPECT_EQ(get(replies[0].bytes, 12, 2), kEcho);
    EXPECT_EQ(replies[0].status, kOk);

    // Leaving a share closes what was open on it.
    EXPECT_EQ(client.simple(kTreeDisconnect).status, kOk);
    EXPECT_EQ(client.send(client.read_request(notes, 16, 0)).status, kNetworkNameDeleted);
    ASSERT_TRUE(client.open_share("usb0"));
    EXPECT_EQ(client.send(client.read_request(notes, 16, 0)).status, kInvalidHandle);

    // Signing off ends it all, and the goodbye is signed like the rest.
    const Bytes again = client.open("notes.txt", false);
    ASSERT_EQ(again.size(), 16u);
    const Reply bye = client.simple(kLogoff);
    EXPECT_EQ(bye.status, kOk);
    EXPECT_TRUE(client.signed_right(bye));
    EXPECT_EQ(client.send(client.read_request(again, 16, 0)).status, kSessionDeleted);
    // Signed in once more, nothing of before is open.
    ASSERT_TRUE(client.sign_in("orion", kPassword));
    EXPECT_EQ(client.send(client.read_request(again, 16, 0)).status, kNetworkNameDeleted);
    ASSERT_TRUE(client.open_share("usb0"));
    EXPECT_EQ(client.send(client.read_request(again, 16, 0)).status, kInvalidHandle);
    EXPECT_EQ(client.open("notes.txt", false).size(), 16u);
}

// Explorer sends what belongs together as one message: open a folder, list
// it, close it, each request about "the file of the one before".
TEST_F(SmbMessages, ChainsRequestsAboutTheSameFile)
{
    Server server(share_);
    Client client(server.port());
    ASSERT_TRUE(ready(client));
    std::vector<Bytes> chain;
    chain.push_back(client.create_request("Games", kOpenExisting, kAFolder));
    chain.push_back(Client::related(client.query_directory_request(kTheOneBefore, "*")));
    chain.push_back(Client::related(client.close_request(kTheOneBefore)));
    std::vector<Reply> replies = client.exchange(std::move(chain));
    ASSERT_EQ(replies.size(), 3u);
    for (const Reply &reply : replies)
    {
        EXPECT_EQ(reply.status, kOk);
        EXPECT_TRUE(client.signed_right(reply)); // each on its own
    }
    std::vector<std::string> names;
    for (const Entry &entry : entries_of(replies[1], 12))
        names.push_back(entry.name);
    EXPECT_EQ(names, (std::vector<std::string>{".", "..", "alpha.txt", "beta.bin"}));
    // It was closed: the handle the first answer gave is no longer one.
    EXPECT_EQ(client.close(handle_of(replies[0])).status, kInvalidHandle);

    // When the first fails, those about its file fail the same way and do
    // nothing...
    chain.clear();
    chain.push_back(client.create_request("nothing.txt", kOpenExisting, kAFile));
    chain.push_back(Client::related(client.read_request(kTheOneBefore, 16, 0)));
    chain.push_back(Client::related(client.close_request(kTheOneBefore)));
    replies = client.exchange(std::move(chain));
    ASSERT_EQ(replies.size(), 3u);
    for (const Reply &reply : replies)
        EXPECT_EQ(reply.status, kNameNotFound);
    // ...while a request of its own in the same message is answered for
    // itself.
    Bytes nothing(4, 0);
    put(nothing, 0, 4, 2);
    chain.clear();
    chain.push_back(client.create_request("nothing.txt", kOpenExisting, kAFile));
    chain.push_back(client.request(kEcho, nothing));
    replies = client.exchange(std::move(chain));
    ASSERT_EQ(replies.size(), 2u);
    EXPECT_EQ(replies[0].status, kNameNotFound);
    EXPECT_EQ(replies[1].status, kOk);
    // And so is a chain that starts after the one that failed.
    chain.clear();
    chain.push_back(client.create_request("nothing.txt", kOpenExisting, kAFile));
    chain.push_back(client.create_request("notes.txt", kOpenExisting, kAFile));
    chain.push_back(Client::related(client.read_request(kTheOneBefore, 16, 0)));
    chain.push_back(Client::related(client.close_request(kTheOneBefore)));
    replies = client.exchange(std::move(chain));
    ASSERT_EQ(replies.size(), 4u);
    EXPECT_EQ(replies[0].status, kNameNotFound);
    EXPECT_EQ(replies[1].status, kOk);
    EXPECT_EQ(read_data(replies[2]).size(), 16u);
    EXPECT_EQ(replies[3].status, kOk);
    EXPECT_EQ(client.close(handle_of(replies[1])).status, kInvalidHandle);
}

// A request in the middle of a chain may fail: a read past the end, a
// listing with no more names. That failure is the request's own. Every
// failure was once passed on to the rest of the chain, the close with it:
// the file stayed open, and a client that took the chain for done ran the
// connection out of handles.
TEST_F(SmbMessages, ClosesAChainsFileAfterARequestInItFailed)
{
    Server server(share_);
    Client client(server.port());
    ASSERT_TRUE(ready(client));
    std::vector<Bytes> chain;
    chain.push_back(client.create_request("Games\\alpha.txt", kOpenExisting, kAFile));
    chain.push_back(Client::related(client.read_request(kTheOneBefore, 16, 4096)));
    chain.push_back(Client::related(client.read_request(kTheOneBefore, 16, 0)));
    chain.push_back(Client::related(client.close_request(kTheOneBefore)));
    std::vector<Reply> replies = client.exchange(std::move(chain));
    ASSERT_EQ(replies.size(), 4u);
    ASSERT_EQ(replies[0].status, kOk);
    EXPECT_EQ(replies[1].status, kEndOfFile);
    // The one after it is answered for itself, about the same file.
    EXPECT_EQ(replies[2].status, kOk);
    const Bytes alpha = read_data(replies[2]);
    EXPECT_EQ(std::string(alpha.begin(), alpha.end()), "alpha");
    EXPECT_EQ(replies[3].status, kOk);
    for (const Reply &reply : replies)
        EXPECT_TRUE(client.signed_right(reply));
    // Closed: the handle the first answer gave is no longer one.
    EXPECT_EQ(client.close(handle_of(replies[0])).status, kInvalidHandle);

    // What Explorer's listing of a small folder comes to: all the names in
    // the first answer, none left for the second.
    chain.clear();
    chain.push_back(client.create_request("Games", kOpenExisting, kAFolder));
    chain.push_back(Client::related(client.query_directory_request(kTheOneBefore, "*")));
    chain.push_back(Client::related(client.query_directory_request(kTheOneBefore, "*", 12, 0)));
    chain.push_back(Client::related(client.close_request(kTheOneBefore)));
    replies = client.exchange(std::move(chain));
    ASSERT_EQ(replies.size(), 4u);
    ASSERT_EQ(replies[0].status, kOk);
    EXPECT_EQ(entries_of(replies[1], 12).size(), 4u);
    EXPECT_EQ(replies[2].status, kNoMoreFiles);
    EXPECT_EQ(replies[3].status, kOk);
    EXPECT_EQ(client.close(handle_of(replies[0])).status, kInvalidHandle);

    // A connection has room for 512 open files: as many chains and more
    // leave it all of them.
    for (int round = 0; round < 520; ++round)
    {
        chain.clear();
        chain.push_back(client.create_request("notes.txt", kOpenExisting, kAFile));
        chain.push_back(Client::related(client.read_request(kTheOneBefore, 16, 1 << 20)));
        chain.push_back(Client::related(client.close_request(kTheOneBefore)));
        replies = client.exchange(std::move(chain));
        ASSERT_EQ(replies.size(), 3u) << round;
        ASSERT_EQ(replies[0].status, kOk) << round;
        ASSERT_EQ(replies[1].status, kEndOfFile) << round;
        ASSERT_EQ(replies[2].status, kOk) << round;
    }
}

// "The file of the one before" is what the request before worked on, whether
// a create in the chain made it or the request named it; a chain that names
// none has none. It was once the last file any create on the connection had
// made: a chain about a file it named worked on another, and a close with no
// file of its chain's closed one from a chain long done.
TEST_F(SmbMessages, AChainsFileIsItsOwn)
{
    Server server(share_);
    Client client(server.port());
    ASSERT_TRUE(ready(client));
    const Bytes notes = client.open("notes.txt", false);
    const Bytes alpha = client.open("Games\\alpha.txt", false); // the last one made
    ASSERT_EQ(notes.size(), 16u);
    ASSERT_EQ(alpha.size(), 16u);
    const auto text = [](const Reply &reply)
    {
        const Bytes data = read_data(reply);
        return std::string(data.begin(), data.end());
    };

    // Named by the first, meant by the second.
    std::vector<Bytes> chain;
    chain.push_back(client.read_request(notes, 8, 0));
    chain.push_back(Client::related(client.read_request(kTheOneBefore, 8, 8)));
    std::vector<Reply> replies = client.exchange(std::move(chain));
    ASSERT_EQ(replies.size(), 2u);
    EXPECT_EQ(text(replies[0]), notes_.substr(0, 8));
    EXPECT_EQ(text(replies[1]), notes_.substr(8, 8));
    // A chain does not reach from one message into the next: a request that
    // says it follows one, with none before it, has no file.
    EXPECT_EQ(client.send(Client::related(client.close_request(kTheOneBefore))).status,
              kInvalidHandle);
    EXPECT_EQ(client.read(notes, 16, 0).size(), 16u);

    // Nor from one chain into the next in the same message. The second here
    // has no file: none to close, and none is closed.
    Bytes nothing(4, 0);
    put(nothing, 0, 4, 2);
    chain.clear();
    chain.push_back(client.read_request(alpha, 5, 0));
    chain.push_back(client.request(kEcho, nothing));
    chain.push_back(Client::related(client.close_request(kTheOneBefore)));
    replies = client.exchange(std::move(chain));
    ASSERT_EQ(replies.size(), 3u);
    EXPECT_EQ(text(replies[0]), "alpha");
    EXPECT_EQ(replies[1].status, kOk);
    EXPECT_EQ(replies[2].status, kInvalidHandle);
    EXPECT_EQ(client.read(alpha, 16, 0).size(), 5u);
    EXPECT_EQ(client.read(notes, 16, 0).size(), 16u);

    // A handle that is none gives the chain no file either.
    Bytes stale = alpha;
    put(stale, 8, 400, 8);
    chain.clear();
    chain.push_back(client.read_request(stale, 8, 0));
    chain.push_back(Client::related(client.close_request(kTheOneBefore)));
    replies = client.exchange(std::move(chain));
    ASSERT_EQ(replies.size(), 2u);
    EXPECT_EQ(replies[0].status, kInvalidHandle);
    EXPECT_EQ(replies[1].status, kInvalidHandle);
    EXPECT_EQ(client.read(alpha, 16, 0).size(), 5u);

    // A file that was closed is no longer the chain's, and a failed request
    // about a file leaves it the chain's: the close after it closes it.
    chain.clear();
    chain.push_back(client.close_request(alpha));
    chain.push_back(Client::related(client.read_request(kTheOneBefore, 8, 0)));
    chain.push_back(client.read_request(notes, 8, 1 << 20));
    chain.push_back(Client::related(client.close_request(kTheOneBefore)));
    replies = client.exchange(std::move(chain));
    ASSERT_EQ(replies.size(), 4u);
    EXPECT_EQ(replies[0].status, kOk);
    EXPECT_EQ(replies[1].status, kInvalidHandle);
    EXPECT_EQ(replies[2].status, kEndOfFile);
    EXPECT_EQ(replies[3].status, kOk);
    EXPECT_EQ(client.close(notes).status, kInvalidHandle);
}

} // namespace
