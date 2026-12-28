// ORION Media Center - A small FTP client for the console's own FTP server.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/local_ftp.hpp"

#include "core/own_address.hpp"

#include <arpa/inet.h>
#include <cctype>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include <vector>

namespace hui::orion
{

namespace
{

constexpr int kTimeoutSeconds = 5;

int connect_loopback(int port)
{
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0)
        return -1;
    timeval timeout = {};
    timeout.tv_sec = kTimeoutSeconds;
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    ::setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_port = htons(static_cast<std::uint16_t>(port));
    address.sin_addr.s_addr = net::own_address();
    if (::connect(fd, reinterpret_cast<const sockaddr *>(&address), sizeof(address)) != 0)
    {
        ::close(fd);
        return -1;
    }
    return fd;
}

bool send_all(int fd, std::string_view text)
{
    while (!text.empty())
    {
        const ssize_t sent = ::send(fd, text.data(), text.size(), MSG_NOSIGNAL);
        if (sent < 0 && errno == EINTR)
            continue;
        if (sent <= 0)
            return false;
        text.remove_prefix(static_cast<std::size_t>(sent));
    }
    return true;
}

} // namespace

int reply_code(std::string_view text, std::size_t *end)
{
    std::size_t start = 0;
    while (start < text.size())
    {
        const std::size_t line_end = text.find('\n', start);
        if (line_end == std::string_view::npos)
            return 0;
        const std::string_view line = text.substr(start, line_end - start);
        start = line_end + 1;
        // The last line of a reply: three digits and a space.
        if (line.size() >= 4 && std::isdigit(static_cast<unsigned char>(line[0])) != 0 &&
            std::isdigit(static_cast<unsigned char>(line[1])) != 0 &&
            std::isdigit(static_cast<unsigned char>(line[2])) != 0 && line[3] == ' ')
        {
            *end = start;
            return (line[0] - '0') * 100 + (line[1] - '0') * 10 + (line[2] - '0');
        }
    }
    return 0;
}

int passive_port(std::string_view reply)
{
    if (reply.rfind("227", 0) != 0)
        return 0;
    const std::size_t open = reply.find('(');
    const std::size_t close = reply.find(')', open);
    if (open == std::string_view::npos || close == std::string_view::npos)
        return 0;
    int numbers[6] = {};
    int count = 0;
    std::size_t at = open + 1;
    while (count < 6 && at < close)
    {
        int value = 0;
        bool digits = false;
        while (at < close && std::isdigit(static_cast<unsigned char>(reply[at])) != 0)
        {
            value = value * 10 + (reply[at] - '0');
            digits = true;
            ++at;
        }
        if (!digits || value > 255)
            return 0;
        numbers[count++] = value;
        if (at < close && reply[at] == ',')
            ++at;
    }
    return count == 6 ? numbers[4] * 256 + numbers[5] : 0;
}

bool reply_size(std::string_view reply, std::uint64_t *bytes)
{
    // The reply's last line carries it.
    while (!reply.empty() && (reply.back() == '\n' || reply.back() == '\r' || reply.back() == ' '))
        reply.remove_suffix(1);
    if (const std::size_t line = reply.rfind('\n'); line != std::string_view::npos)
        reply.remove_prefix(line + 1);
    if (reply.rfind("213 ", 0) != 0)
        return false;
    reply.remove_prefix(4);
    // Nineteen digits are below 2^64: more is no size.
    if (reply.size() > 19)
        return false;
    std::uint64_t value = 0;
    for (const char c : reply)
    {
        if (c < '0' || c > '9')
            return false;
        value = value * 10 + static_cast<std::uint64_t>(c - '0');
    }
    *bytes = value;
    return true;
}

LocalFtp::~LocalFtp()
{
    close();
}

int LocalFtp::reply()
{
    char buffer[1024];
    for (;;)
    {
        std::size_t end = 0;
        const int code = reply_code(pending_, &end);
        if (code != 0)
        {
            reply_ = pending_.substr(0, end);
            pending_.erase(0, end);
            return code;
        }
        const ssize_t got = ::recv(control_, buffer, sizeof(buffer), 0);
        if (got < 0 && errno == EINTR)
            continue;
        if (got <= 0 || pending_.size() > 64 * 1024)
        {
            // The server went away, took too long, or sends a reply that
            // never ends. One arriving now would be read as the answer to
            // the next question, so the connection ends here.
            drop();
            return 0;
        }
        pending_.append(buffer, static_cast<std::size_t>(got));
    }
}

bool LocalFtp::command(const std::string &line, int expect_class)
{
    if (control_ < 0)
        return false;
    if (!send_all(control_, line + "\r\n"))
    {
        drop();
        return false;
    }
    return reply() / 100 == expect_class;
}

bool LocalFtp::open(int port)
{
    close();
    control_ = connect_loopback(port);
    if (control_ < 0 || reply() / 100 != 2)
    {
        close();
        return false;
    }
    if (!send_all(control_, "USER anonymous\r\n"))
    {
        close();
        return false;
    }
    int code = reply();
    if (code / 100 == 3)
    {
        if (!send_all(control_, "PASS orion@\r\n"))
        {
            close();
            return false;
        }
        code = reply();
    }
    if (code / 100 != 2 || !command("TYPE I", 2))
    {
        close();
        return false;
    }
    return true;
}

bool LocalFtp::get(const std::string &path, std::size_t limit, std::string *bytes)
{
    return transfer("RETR " + path, limit, bytes);
}

bool LocalFtp::list(const std::string &folder, std::vector<FtpEntry> *entries)
{
    entries->clear();
    none_ = false;
    if (control_ < 0)
        return false;
    if (!send_all(control_, "CWD " + folder + "\r\n"))
    {
        drop();
        return false;
    }
    if (const int code = reply(); code / 100 != 2)
    {
        none_ = code / 100 == 5; // 550: no such folder
        return false;
    }
    std::string text;
    if (!transfer("MLSD", 4u << 20, &text))
        return false;
    *entries = parse_mlsd(text);
    return true;
}

LocalFtp::Sized LocalFtp::size(const std::string &path, std::uint64_t *bytes)
{
    *bytes = 0;
    if (control_ < 0)
        return Sized::unknown;
    if (!send_all(control_, "SIZE " + path + "\r\n"))
    {
        drop();
        return Sized::unknown;
    }
    const int code = reply();
    if (code == 213)
        return reply_size(reply_, bytes) ? Sized::yes : Sized::unknown;
    // 550: no such file. Anything else says nothing about the file: the 500
    // or 502 of a server that has no SIZE, the 4xx of a busy one, silence.
    return code == 550 ? Sized::none : Sized::unknown;
}

std::vector<FtpEntry> parse_mlsd(std::string_view text)
{
    std::vector<FtpEntry> entries;
    std::size_t start = 0;
    while (start < text.size())
    {
        std::size_t end = text.find('\n', start);
        if (end == std::string_view::npos)
            end = text.size();
        std::string_view line = text.substr(start, end - start);
        start = end + 1;
        if (!line.empty() && line.back() == '\r')
            line.remove_suffix(1);
        // The facts end at the first space; the name is everything after it.
        const std::size_t space = line.find(' ');
        if (space == std::string_view::npos || space == 0 || line[space - 1] != ';')
            continue;
        const std::string_view facts = line.substr(0, space);
        FtpEntry entry;
        entry.name = std::string(line.substr(space + 1));
        if (entry.name.empty() || entry.name == "." || entry.name == "..")
            continue;
        std::string lowered(facts);
        for (char &c : lowered)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        entry.folder = lowered.find("type=dir;") != std::string::npos;
        if (const std::size_t at = lowered.find("size=");
            at != std::string::npos && (at == 0 || lowered[at - 1] == ';'))
            entry.size = std::strtoull(lowered.c_str() + at + 5, nullptr, 10);
        if (lowered.find("type=cdir;") != std::string::npos ||
            lowered.find("type=pdir;") != std::string::npos)
            continue;
        entries.push_back(std::move(entry));
    }
    return entries;
}

bool LocalFtp::transfer(const std::string &line, std::size_t limit, std::string *bytes)
{
    bytes->clear();
    none_ = false;
    if (control_ < 0)
        return false;
    if (!send_all(control_, "PASV\r\n"))
    {
        drop();
        return false;
    }
    const int code = reply();
    const int port = code == 227 ? passive_port(reply_) : 0;
    if (port == 0)
        return false;
    const int data = connect_loopback(port);
    if (data < 0)
        return false;
    if (!send_all(control_, line + "\r\n"))
    {
        ::close(data);
        drop();
        return false;
    }
    if (const int started = reply(); started / 100 != 1)
    {
        ::close(data);
        // 550: no such file. A 4xx (busy, try later) is no answer, and
        // neither is silence.
        none_ = started / 100 == 5;
        return false;
    }
    // On the heap: this runs on a worker thread, and a console thread's
    // stack is far smaller than a PC's (64 KB here overflowed it).
    std::vector<char> buffer(64 * 1024);
    bool whole = true;
    bool over = false;
    for (;;)
    {
        const ssize_t got = ::recv(data, buffer.data(), buffer.size(), 0);
        if (got == 0)
            break;
        if (got < 0 && errno == EINTR)
            continue;
        over = got > 0 && bytes->size() + static_cast<std::size_t>(got) > limit;
        if (got < 0 || over)
        {
            whole = false;
            break;
        }
        bytes->append(buffer.data(), static_cast<std::size_t>(got));
    }
    ::close(data);
    const bool done = reply() / 100 == 2; // 226: transfer complete
    if (!whole || !done)
        bytes->clear();
    // An empty folder lists nothing and is still a listing.
    if (whole && done && (!bytes->empty() || line == "MLSD"))
        return true;
    // An empty file and one past the limit are answers: asked again, the
    // server sends the same. A transfer it broke off is not.
    none_ = control_ >= 0 && (over || (whole && done));
    return false;
}

void LocalFtp::drop()
{
    if (control_ >= 0)
        ::close(control_);
    control_ = -1;
    pending_.clear();
}

void LocalFtp::close()
{
    if (control_ >= 0)
        send_all(control_, "QUIT\r\n");
    drop();
}

} // namespace hui::orion
