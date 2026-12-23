// ORION Media Center - Test helper: the SMB share on a thread, and a client that speaks to it.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "../../payload/smbshare/smb_crypto.h"
#include "../../payload/smbshare/smb_server.h"
#include "free_port.hpp"

#include <algorithm>
#include <arpa/inet.h>
#include <atomic>
#include <cctype>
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

// The server runs for real, on the loopback, and the client speaks to it as
// Windows would: what the tests see is what a PC sees.
//
//   smb::Server server(folder);            // shares it as "usb0", to read only
//   smb::Client client(server.port());
//   client.sign_in("orion", smb::kPassword);
//   client.open_share("usb0");
//   const smb::Bytes notes = client.open("notes.txt", false);
namespace hui::testing::smb
{

using Bytes = std::vector<std::uint8_t>;

// Statuses, as the server answers them ([MS-ERREF] 2.3).
inline constexpr std::uint32_t kOk = 0;
inline constexpr std::uint32_t kBufferOverflow = 0x80000005u;
inline constexpr std::uint32_t kNoMoreFiles = 0x80000006u;
inline constexpr std::uint32_t kInvalidInfoClass = 0xC0000003u;
inline constexpr std::uint32_t kInfoLengthMismatch = 0xC0000004u;
inline constexpr std::uint32_t kInvalidHandle = 0xC0000008u;
inline constexpr std::uint32_t kInvalidParameter = 0xC000000Du;
inline constexpr std::uint32_t kNoSuchFile = 0xC000000Fu;
inline constexpr std::uint32_t kInvalidDeviceRequest = 0xC0000010u;
inline constexpr std::uint32_t kEndOfFile = 0xC0000011u;
inline constexpr std::uint32_t kMoreProcessing = 0xC0000016u;
inline constexpr std::uint32_t kAccessDenied = 0xC0000022u;
inline constexpr std::uint32_t kBufferTooSmall = 0xC0000023u;
inline constexpr std::uint32_t kNameInvalid = 0xC0000033u;
inline constexpr std::uint32_t kNameNotFound = 0xC0000034u;
inline constexpr std::uint32_t kNameCollision = 0xC0000035u;
inline constexpr std::uint32_t kPathNotFound = 0xC000003Au;
inline constexpr std::uint32_t kLogonFailure = 0xC000006Du;
inline constexpr std::uint32_t kInsufficientResources = 0xC000009Au;
inline constexpr std::uint32_t kFileIsADirectory = 0xC00000BAu;
inline constexpr std::uint32_t kNotSupported = 0xC00000BBu;
inline constexpr std::uint32_t kNetworkNameDeleted = 0xC00000C9u;
inline constexpr std::uint32_t kBadNetworkName = 0xC00000CCu;
inline constexpr std::uint32_t kDirectoryNotEmpty = 0xC0000101u;
inline constexpr std::uint32_t kNotADirectory = 0xC0000103u;
inline constexpr std::uint32_t kFsDriverRequired = 0xC000019Cu;
inline constexpr std::uint32_t kSessionDeleted = 0xC0000203u;

// SMB2's commands, by number.
inline constexpr std::uint16_t kNegotiate = 0;
inline constexpr std::uint16_t kSessionSetup = 1;
inline constexpr std::uint16_t kLogoff = 2;
inline constexpr std::uint16_t kTreeConnect = 3;
inline constexpr std::uint16_t kTreeDisconnect = 4;
inline constexpr std::uint16_t kCreate = 5;
inline constexpr std::uint16_t kClose = 6;
inline constexpr std::uint16_t kFlush = 7;
inline constexpr std::uint16_t kRead = 8;
inline constexpr std::uint16_t kWrite = 9;
inline constexpr std::uint16_t kLock = 10;
inline constexpr std::uint16_t kIoctl = 11;
inline constexpr std::uint16_t kCancel = 12;
inline constexpr std::uint16_t kEcho = 13;
inline constexpr std::uint16_t kQueryDirectory = 14;
inline constexpr std::uint16_t kChangeNotify = 15;
inline constexpr std::uint16_t kQueryInfo = 16;
inline constexpr std::uint16_t kSetInfo = 17;

// CREATE: what to do when the name is there or is not...
inline constexpr std::uint32_t kReplace = 0; // SUPERSEDE
inline constexpr std::uint32_t kOpenExisting = 1;
inline constexpr std::uint32_t kCreateNew = 2;
inline constexpr std::uint32_t kOpenOrCreate = 3;
inline constexpr std::uint32_t kOverwrite = 4;
inline constexpr std::uint32_t kOverwriteOrCreate = 5;
// ...what it must be, and what becomes of it...
inline constexpr std::uint32_t kAFolder = 0x1;
inline constexpr std::uint32_t kAFile = 0x40;
inline constexpr std::uint32_t kDeleteOnClose = 0x1000;
// ...and what the client means to do with it.
inline constexpr std::uint32_t kToRead = 0x00120089u;
inline constexpr std::uint32_t kToWrite = 0x0012019fu;
inline constexpr std::uint32_t kToDelete = 0x00010080u;

// What a CREATE says it did.
inline constexpr std::uint32_t kReplaced = 0;
inline constexpr std::uint32_t kOpened = 1;
inline constexpr std::uint32_t kCreated = 2;
inline constexpr std::uint32_t kOverwritten = 3;

// A file's attributes.
inline constexpr std::uint32_t kReadOnly = 0x1;
inline constexpr std::uint32_t kHidden = 0x2;
inline constexpr std::uint32_t kDirectory = 0x10;
inline constexpr std::uint32_t kArchive = 0x20;

inline const char *const kPassword = "moon garden";

// "The file the request before this one opened", in a chain.
inline const Bytes kTheOneBefore = Bytes(16, 0xff);

// Numbers as SMB writes them: the low byte first.
inline void put(Bytes &bytes, std::size_t at, std::uint64_t value, std::size_t size)
{
    for (std::size_t i = 0; i < size; ++i)
        bytes[at + i] = static_cast<std::uint8_t>(value >> (8 * i));
}

// What is not there reads as zero: a short answer fails a test, it does not
// take it down.
inline std::uint64_t get(const Bytes &bytes, std::size_t at, std::size_t size)
{
    std::uint64_t value = 0;
    for (std::size_t i = 0; i < size && at + i < bytes.size(); ++i)
        value |= static_cast<std::uint64_t>(bytes[at + i]) << (8 * i);
    return value;
}

inline Bytes utf16(const std::string &text)
{
    Bytes out;
    for (const char c : text)
    {
        out.push_back(static_cast<std::uint8_t>(c));
        out.push_back(0);
    }
    return out;
}

// Text of any script, as a test writes it.
inline Bytes utf16(const std::u16string &text)
{
    Bytes out;
    for (const char16_t c : text)
    {
        out.push_back(static_cast<std::uint8_t>(c & 0xff));
        out.push_back(static_cast<std::uint8_t>(c >> 8));
    }
    return out;
}

// The other way, for the names the server sends (ASCII ones).
inline std::string from_utf16(const Bytes &bytes, std::size_t at, std::size_t size)
{
    std::string text;
    for (std::size_t i = 0; i + 1 < size && at + i < bytes.size(); i += 2)
        text.push_back(static_cast<char>(bytes[at + i]));
    return text;
}

inline Bytes join(Bytes first, const Bytes &second)
{
    first.insert(first.end(), second.begin(), second.end());
    return first;
}

// One element of ASN.1 as SPNEGO writes it: a tag, the length, the content.
inline Bytes der(std::uint8_t tag, const Bytes &content)
{
    Bytes out = {tag};
    const std::size_t size = content.size();
    if (size < 0x80)
        out.push_back(static_cast<std::uint8_t>(size));
    else if (size < 0x100)
    {
        out.push_back(0x81);
        out.push_back(static_cast<std::uint8_t>(size));
    }
    else
    {
        out.push_back(0x82);
        out.push_back(static_cast<std::uint8_t>(size >> 8));
        out.push_back(static_cast<std::uint8_t>(size));
    }
    return join(std::move(out), content);
}

inline int connect_to(int port)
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
inline int connect_soon(int port)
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

// The server on a thread, sharing one folder as "usb0" (to read only, unless
// told otherwise), for as long as the object lives. Declare it before its
// clients: it ends them.
class Server
{
  public:
    explicit Server(const std::string &folder, int sign_in_ms = 0, bool writable = false)
    {
        std::memset(&config_, 0, sizeof(config_));
        config_.port = free_port();
        std::snprintf(config_.computer, sizeof(config_.computer), "PS5");
        smb_set_password(&config_, "orion", kPassword);
        smb_add_share(&config_, "usb0", folder.c_str());
        config_.read_only = writable ? 0 : 1;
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

    // A number in its body.
    std::uint64_t at(std::size_t offset, std::size_t size) const
    {
        return get(bytes, 64 + offset, size);
    }
};

// What a READ answered: the bytes it carries.
inline Bytes read_data(const Reply &reply)
{
    const std::size_t length = get(reply.bytes, 64 + 4, 4);
    if (reply.status != kOk || reply.bytes.size() < 80 + length)
        return {};
    return Bytes(reply.bytes.begin() + 80, reply.bytes.begin() + 80 + static_cast<long>(length));
}

// What a CREATE answered: the handle of what it opened (16 bytes), or nothing.
inline Bytes handle_of(const Reply &reply)
{
    if (reply.status != kOk || reply.bytes.size() < 64 + 80)
        return {};
    return Bytes(reply.bytes.begin() + 64 + 64, reply.bytes.begin() + 64 + 80);
}

// What a QUERY_INFO answered: the facts asked for, whole or cut to the room
// the request gave.
inline Bytes info_of(const Reply &reply)
{
    const std::size_t length = get(reply.bytes, 64 + 4, 4);
    if ((reply.status != kOk && reply.status != kBufferOverflow) ||
        reply.bytes.size() < 72 + length)
        return {};
    return Bytes(reply.bytes.begin() + 72, reply.bytes.begin() + 72 + static_cast<long>(length));
}

// What an IOCTL answered: the bytes that came back.
inline Bytes ioctl_data(const Reply &reply)
{
    const std::size_t length = get(reply.bytes, 64 + 36, 4);
    if (reply.status != kOk || reply.bytes.size() < 112 + length)
        return {};
    return Bytes(reply.bytes.begin() + 112, reply.bytes.begin() + 112 + static_cast<long>(length));
}

// One name of a folder's listing, with what the listing says of it.
struct Entry
{
    std::string name;
    std::uint64_t size = 0;
    std::uint32_t attributes = 0;
};

// The entries a QUERY_DIRECTORY answered, for the kind of listing asked for
// ([MS-FSCC] 2.4: each kind puts the name after a head of its own length).
inline std::vector<Entry> entries_of(const Reply &reply, std::uint8_t info_class)
{
    std::vector<Entry> entries;
    if (reply.status != kOk)
        return entries;
    std::size_t head = 80;
    switch (info_class)
    {
    case 1:
        head = 64;
        break;
    case 2:
        head = 68;
        break;
    case 3:
        head = 94;
        break;
    case 12:
        head = 12;
        break;
    case 37:
        head = 104;
        break;
    default:
        break;
    }
    const std::size_t end = 72 + get(reply.bytes, 64 + 4, 4);
    std::size_t at = 72;
    while (at + head <= end && end <= reply.bytes.size())
    {
        Entry entry;
        const std::size_t size = get(reply.bytes, at + (info_class == 12 ? 8 : 60), 4);
        entry.name = from_utf16(reply.bytes, at + head, std::min(size, end - at - head));
        if (info_class != 12)
        {
            entry.size = get(reply.bytes, at + 40, 8);
            entry.attributes = static_cast<std::uint32_t>(get(reply.bytes, at + 56, 4));
        }
        entries.push_back(entry);
        const std::size_t next = get(reply.bytes, at, 4);
        if (next == 0)
            break;
        at += next;
    }
    return entries;
}

// What a rename is told ([MS-FSCC] 2.4.37, as SMB2 sends it): the new name,
// and whether it may take the place of one that is there.
inline Bytes rename_to(const std::string &name, bool replace)
{
    const Bytes wide = utf16(name);
    Bytes info(20, 0);
    info[0] = replace ? 1 : 0;
    put(info, 16, wide.size(), 4);
    return join(std::move(info), wide);
}

// How a client signs in. Windows does all three: inside SPNEGO, with
// Kerberos named before NTLM, and with a session key of its own choosing.
struct SignIn
{
    bool wrapped = false;      // NTLM inside SPNEGO
    bool other_first = false;  // wrapped, and NTLM is not the first mechanism offered
    bool key_exchange = false; // the client picks the key and sends it under the password's
    bool sends_mic = false;    // wrapped, and its last token vouches for the list it offered
};

// As much of a client as the tests need: it signs in the way Windows does
// (NTLMv2), and does what File Explorer does with a share. It signs nothing
// itself, which the server lets pass; it checks what the server signs.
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

    // A request about what the one before it in the same message opened:
    // give it kTheOneBefore for its handle, and send the two with exchange().
    static Bytes related(Bytes message)
    {
        put(message, 16, get(message, 16, 4) | 0x4u, 4);
        return message;
    }

    // Sends bytes as one message and reads the answer's: none when the
    // server hung up instead.
    Bytes raw(const Bytes &payload)
    {
        Bytes message(4, 0);
        message.insert(message.end(), payload.begin(), payload.end());
        const std::size_t length = payload.size();
        message[1] = static_cast<std::uint8_t>(length >> 16);
        message[2] = static_cast<std::uint8_t>(length >> 8);
        message[3] = static_cast<std::uint8_t>(length);
        Bytes head(4, 0);
        if (!send_all(message) || !receive(head.data(), head.size()))
            return {};
        Bytes answer(static_cast<std::size_t>(head[1]) << 16 |
                     static_cast<std::size_t>(head[2]) << 8 | head[3]);
        if (!receive(answer.data(), answer.size()))
            return {};
        return answer;
    }

    // Sends the requests as one message, chained when there are several,
    // and reads the answer: a reply for each, or fewer when it went wrong.
    std::vector<Reply> exchange(std::vector<Bytes> requests)
    {
        Bytes message;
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
        std::vector<Reply> replies;
        const Bytes answer = raw(message);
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

    // One request that is already whole, and its reply.
    Reply send(Bytes message)
    {
        std::vector<Bytes> one;
        one.push_back(std::move(message));
        std::vector<Reply> replies = exchange(std::move(one));
        return replies.size() == 1 ? std::move(replies[0]) : Reply{};
    }

    Reply ask(std::uint16_t command, const Bytes &body)
    {
        return send(request(command, body));
    }

    // A command with nothing to say: ECHO, LOGOFF, TREE_DISCONNECT, FLUSH...
    Reply simple(std::uint16_t command)
    {
        Bytes body(4, 0);
        put(body, 0, 4, 2);
        return ask(command, body);
    }

    // NEGOTIATE, then NTLMv2: bare, or the ways Windows does it.
    bool sign_in(const std::string &user, const std::string &password, const SignIn &how = {})
    {
        static const Bytes kSpnego = {0x2b, 0x06, 0x01, 0x05, 0x05, 0x02};
        static const Bytes kKerberos = {0x2a, 0x86, 0x48, 0x86, 0xf7, 0x12, 0x01, 0x02, 0x02};
        static const Bytes kNtlm = {0x2b, 0x06, 0x01, 0x04, 0x01, 0x82, 0x37, 0x02, 0x02, 0x0a};
        key_.clear();
        mic_.clear();
        mechanisms_.clear();
        key_exchange_ = how.key_exchange;

        Bytes negotiate(36 + 4, 0);
        put(negotiate, 0, 36, 2);
        put(negotiate, 2, 2, 2); // two dialects, after the fixed part
        put(negotiate, 4, 1, 2); // signing enabled
        put(negotiate, 36, 0x0202, 2);
        put(negotiate, 38, 0x0210, 2);
        if (ask(kNegotiate, negotiate).status != kOk)
            return false;

        // NTLM's first message: its name, type 1, the flags.
        const std::uint32_t flags = 0xa0088205u | (how.key_exchange ? 0x40000000u : 0u);
        Bytes hello = {'N', 'T', 'L', 'M', 'S', 'S', 'P', 0, 1, 0, 0, 0, 0, 0, 0, 0};
        put(hello, 12, flags, 4);
        Bytes first = hello;
        if (how.wrapped)
        {
            // SPNEGO's first token: the mechanisms offered, and the token of
            // the one the client hopes for (NTLM's here, also when Kerberos
            // is named before it).
            Bytes list;
            if (how.other_first)
                list = der(0x06, kKerberos);
            mechanisms_ = der(0x30, join(std::move(list), der(0x06, kNtlm)));
            const Bytes fields = join(der(0xa0, mechanisms_), der(0xa2, der(0x04, hello)));
            first = der(0x60, join(der(0x06, kSpnego), der(0xa0, der(0x30, fields))));
        }
        const Reply challenge = ask(kSessionSetup, session_setup(first));
        if (challenge.status != kMoreProcessing)
            return false;
        session_ = get(challenge.bytes, 40, 8);
        // The server's NTLM message: its whole token, or inside SPNEGO's.
        static const std::uint8_t kName[8] = {'N', 'T', 'L', 'M', 'S', 'S', 'P', 0};
        const std::size_t token = find(challenge.bytes, kName, sizeof(kName));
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
        std::uint8_t owf[16];
        smb_hmac_md5(hash, 16, identity.data(), identity.size(), owf);
        Bytes added = {1, 1, 0, 0, 0, 0, 0, 0};
        added.insert(added.end(), 8, 0);    // the time
        added.insert(added.end(), 8, 0x5a); // the client's own challenge
        added.insert(added.end(), 12, 0);   // no names
        Bytes proved(challenge.bytes.begin() + static_cast<long>(token) + 24,
                     challenge.bytes.begin() + static_cast<long>(token) + 32);
        proved.insert(proved.end(), added.begin(), added.end());
        std::uint8_t proof[16];
        smb_hmac_md5(owf, 16, proved.data(), proved.size(), proof);
        Bytes response(proof, proof + 16);
        response.insert(response.end(), added.begin(), added.end());

        // The key both sides now have, which the server signs with: made
        // from the proof, unless the client sends one of its own under it.
        std::uint8_t base[16];
        smb_hmac_md5(owf, 16, proof, 16, base);
        key_.assign(base, base + 16);
        Bytes sent_key;
        if (how.key_exchange)
        {
            for (std::size_t i = 0; i < key_.size(); ++i)
                key_[i] = static_cast<std::uint8_t>(0x30 + 7 * i);
            sent_key = key_;
            smb_rc4(base, 16, sent_key.data(), sent_key.size());
        }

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
        field(44, {});       // no workstation
        field(52, sent_key); // the session key, when the client chose it
        put(answer, 60, flags, 4);
        Bytes last = answer;
        if (how.wrapped)
        {
            Bytes fields = der(0xa2, der(0x04, answer));
            // The server does not check the client's (nothing it serves
            // depends on it): any sixteen bytes stand for one.
            if (how.sends_mic)
                fields = join(std::move(fields), der(0xa3, der(0x04, Bytes(16, 0x4d))));
            last = der(0xa1, der(0x30, fields));
        }
        welcome_ = ask(kSessionSetup, session_setup(last));
        if (welcome_.status != kOk)
            return false;
        // The mechListMIC, when the server sent one: an octet string of
        // sixteen bytes in SPNEGO's field 3.
        static const std::uint8_t kMic[4] = {0xa3, 0x12, 0x04, 0x10};
        const std::size_t mic = find(welcome_.bytes, kMic, sizeof(kMic));
        if (mic + 20 <= welcome_.bytes.size())
            mic_.assign(welcome_.bytes.begin() + static_cast<long>(mic) + 4,
                        welcome_.bytes.begin() + static_cast<long>(mic) + 20);
        return true;
    }

    // A SESSION_SETUP with a token as it is given: for what is not a
    // sign-in at all.
    Reply session_setup_with(const Bytes &token)
    {
        return ask(kSessionSetup, session_setup(token));
    }

    // The server's answer to a sign-in that went through.
    const Reply &welcome() const
    {
        return welcome_;
    }

    // The mechListMIC that came with it: empty when the server sent none.
    const Bytes &mic() const
    {
        return mic_;
    }

    // The mechListMIC the server owes when NTLM was not the first mechanism
    // named ([MS-NLMP] 3.4.4.2): NTLM's signature of the list the client
    // sent, as the first message from server to client, under keys made from
    // the session's.
    Bytes expected_mic() const
    {
        static const char kSign[] = "session key to server-to-client signing key magic constant";
        static const char kSeal[] = "session key to server-to-client sealing key magic constant";
        Bytes material = key_;
        material.insert(material.end(), kSign, kSign + sizeof(kSign)); // its final zero too
        std::uint8_t sign_key[16];
        smb_md5(material.data(), material.size(), sign_key);
        Bytes message(4, 0); // the message's number: the first
        message.insert(message.end(), mechanisms_.begin(), mechanisms_.end());
        std::uint8_t mac[16];
        smb_hmac_md5(sign_key, 16, message.data(), message.size(), mac);
        if (key_exchange_)
        {
            material = key_;
            material.insert(material.end(), kSeal, kSeal + sizeof(kSeal));
            std::uint8_t seal_key[16];
            smb_md5(material.data(), material.size(), seal_key);
            smb_rc4(seal_key, 16, mac, 8);
        }
        Bytes expected = {1, 0, 0, 0}; // the signature's version
        expected.insert(expected.end(), mac, mac + 8);
        expected.insert(expected.end(), 4, 0); // and the message's number again
        return expected;
    }

    // Whether a reply carries the signature the session's key gives it:
    // Windows 11 takes nothing from a server that does not sign.
    bool signed_right(const Reply &reply) const
    {
        if (key_.size() != 16 || reply.bytes.size() < 64 || (get(reply.bytes, 16, 4) & 0x8u) == 0)
            return false;
        Bytes unsigned_copy = reply.bytes;
        std::fill(unsigned_copy.begin() + 48, unsigned_copy.begin() + 64, 0);
        smb_hmac_sha256_t mac;
        smb_hmac_sha256_init(&mac, key_.data(), key_.size());
        smb_hmac_sha256_update(&mac, unsigned_copy.data(), unsigned_copy.size());
        std::uint8_t digest[32];
        smb_hmac_sha256_final(&mac, digest);
        return std::equal(digest, digest + 16, reply.bytes.begin() + 48);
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

    // The share the next requests are about, by the number the server gave it.
    std::uint32_t tree() const
    {
        return tree_;
    }
    void use_tree(std::uint32_t tree)
    {
        tree_ = tree;
    }

    // CREATE: opens or makes a file or a folder, by its name in UTF-16 or
    // (below) in ASCII.
    Bytes create_request(const Bytes &wide, std::uint32_t disposition, std::uint32_t options,
                         std::uint32_t access = kToRead)
    {
        Bytes body(56, 0);
        put(body, 0, 57, 2);
        put(body, 4, 2, 4); // impersonation
        put(body, 24, access, 4);
        put(body, 32, 7, 4); // shared with any other use
        put(body, 36, disposition, 4);
        put(body, 40, options, 4);
        put(body, 44, 64 + 56, 2);
        put(body, 46, wide.size(), 2);
        body.insert(body.end(), wide.begin(), wide.end());
        body.push_back(0); // the buffer is never empty
        return request(kCreate, body);
    }

    Bytes create_request(const std::string &name, std::uint32_t disposition, std::uint32_t options,
                         std::uint32_t access = kToRead)
    {
        return create_request(utf16(name), disposition, options, access);
    }

    Reply create(const Bytes &wide, std::uint32_t disposition, std::uint32_t options,
                 std::uint32_t access = kToRead)
    {
        return send(create_request(wide, disposition, options, access));
    }

    Reply create(const std::string &name, std::uint32_t disposition, std::uint32_t options,
                 std::uint32_t access = kToRead)
    {
        return create(utf16(name), disposition, options, access);
    }

    // Opens what is there, to read: its handle (16 bytes), or nothing.
    Bytes open(const std::string &name, bool folder)
    {
        return handle_of(create(name, kOpenExisting, folder ? kAFolder : kAFile));
    }

    // CLOSE, asking for the file's last facts or not.
    Bytes close_request(const Bytes &handle, bool facts = false)
    {
        Bytes body(24, 0);
        put(body, 0, 24, 2);
        put(body, 2, facts ? 1 : 0, 2);
        put_handle(body, 8, handle);
        return request(kClose, body);
    }

    Reply close(const Bytes &handle, bool facts = false)
    {
        return send(close_request(handle, facts));
    }

    Bytes read_request(const Bytes &handle, std::uint32_t length, std::uint64_t offset)
    {
        Bytes body(49, 0);
        put(body, 0, 49, 2);
        put(body, 4, length, 4);
        put(body, 8, offset, 8);
        put_handle(body, 16, handle);
        return request(kRead, body);
    }

    Bytes read(const Bytes &handle, std::uint32_t length, std::uint64_t offset)
    {
        return read_data(send(read_request(handle, length, offset)));
    }

    Reply write(const Bytes &handle, const std::string &data, std::uint64_t offset)
    {
        Bytes body(48, 0);
        put(body, 0, 49, 2);
        put(body, 2, 64 + 48, 2);
        put(body, 4, data.size(), 4);
        put(body, 8, offset, 8);
        put_handle(body, 16, handle);
        body.insert(body.end(), data.begin(), data.end());
        if (data.empty())
            body.push_back(0);
        return ask(kWrite, body);
    }

    // QUERY_DIRECTORY: a folder's names for a pattern, in one of the forms
    // a listing takes (12: the names only). Flags: 1 starts over, 2 gives
    // one name at a time.
    Bytes query_directory_request(const Bytes &folder, const std::string &pattern,
                                  std::uint8_t info_class = 12, std::uint8_t flags = 1,
                                  std::uint32_t room = 65536)
    {
        const Bytes wide = utf16(pattern);
        Bytes body(32, 0);
        put(body, 0, 33, 2);
        body[2] = info_class;
        body[3] = flags;
        put_handle(body, 8, folder);
        put(body, 24, 64 + 32, 2);
        put(body, 26, wide.size(), 2);
        put(body, 28, room, 4);
        body.insert(body.end(), wide.begin(), wide.end());
        if (wide.empty())
            body.push_back(0);
        return request(kQueryDirectory, body);
    }

    Reply query_directory(const Bytes &folder, const std::string &pattern,
                          std::uint8_t info_class = 12, std::uint8_t flags = 1,
                          std::uint32_t room = 65536)
    {
        return send(query_directory_request(folder, pattern, info_class, flags, room));
    }

    // The names a folder's listing gives for a pattern, in the server's
    // order, and the status it came with.
    std::vector<std::string> list(const Bytes &folder, const std::string &pattern,
                                  std::uint32_t *status)
    {
        const Reply reply = query_directory(folder, pattern);
        *status = reply.status;
        std::vector<std::string> names;
        for (const Entry &entry : entries_of(reply, 12))
            names.push_back(entry.name);
        return names;
    }

    // QUERY_INFO: about a file (kind 1), the drive it is on (2) or who may
    // do what with it (3).
    Reply query(const Bytes &handle, std::uint8_t kind, std::uint8_t info_class,
                std::uint32_t room = 4096)
    {
        Bytes body(41, 0);
        put(body, 0, 41, 2);
        body[2] = kind;
        body[3] = info_class;
        put(body, 4, room, 4);
        put_handle(body, 24, handle);
        return ask(kQueryInfo, body);
    }

    // SET_INFO: changes a fact about a file (kind 1): its length, its
    // times, its name, whether it goes when it is closed.
    Reply set(const Bytes &handle, std::uint8_t info_class, const Bytes &data,
              std::uint8_t kind = 1)
    {
        Bytes body(32, 0);
        put(body, 0, 33, 2);
        body[2] = kind;
        body[3] = info_class;
        put(body, 4, data.size(), 4);
        put(body, 8, 64 + 32, 2);
        put_handle(body, 16, handle);
        body.insert(body.end(), data.begin(), data.end());
        if (data.empty())
            body.push_back(0);
        return ask(kSetInfo, body);
    }

    // IOCTL: a control code, what goes with it, and the most to send back.
    Reply ioctl(const Bytes &handle, std::uint32_t code, const Bytes &data,
                std::uint32_t most = 4096)
    {
        Bytes body(56, 0);
        put(body, 0, 57, 2);
        put(body, 4, code, 4);
        put_handle(body, 8, handle);
        put(body, 24, 64 + 56, 4);
        put(body, 28, data.size(), 4);
        put(body, 44, most, 4);
        put(body, 48, 1, 4); // a file-system control
        body.insert(body.end(), data.begin(), data.end());
        if (data.empty())
            body.push_back(0);
        return ask(kIoctl, body);
    }

    bool echo()
    {
        return simple(kEcho).status == kOk;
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

    // Where some bytes are in what a reply carries after its header and the
    // start of its body (72 bytes: where a sign-in's token begins), or the
    // reply's size when they are not there.
    static std::size_t find(const Bytes &bytes, const std::uint8_t *what, std::size_t size)
    {
        if (bytes.size() < 72)
            return bytes.size();
        return static_cast<std::size_t>(
            std::search(bytes.begin() + 72, bytes.end(), what, what + size) - bytes.begin());
    }

    // A handle into a body: one that is not a handle leaves zeros, which
    // the server knows no file by.
    static void put_handle(Bytes &body, std::size_t at, const Bytes &handle)
    {
        if (handle.size() == 16)
            std::copy(handle.begin(), handle.end(), body.begin() + static_cast<long>(at));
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
    Bytes key_;        // the session's, once signed in
    Bytes mechanisms_; // the list a wrapped sign-in offered, as it was sent
    Bytes mic_;
    bool key_exchange_ = false;
    Reply welcome_;
};

} // namespace hui::testing::smb
