// ORION Media Center - Serves one package to the console's installer, streamed from its drive.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/package_server.hpp"

#include "core/own_address.hpp"
#include "platform/ps5/system.hpp"

#include <algorithm>
#include <arpa/inet.h>
#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

namespace hui::orion
{

namespace
{

// The console's clock (the one a test can move on): how long nothing was
// read decides when a package went whole.
long long now_ms()
{
    return sys::monotonic_us() / 1000;
}

// A send gives up now and then (send_wait_ms), to look whether the server is
// to stop.
bool send_all(int fd, const char *data, std::size_t size, const std::atomic<bool> &stopping)
{
    while (size > 0)
    {
        if (stopping.load())
            return false;
        const ssize_t put = ::send(fd, data, size, MSG_NOSIGNAL);
        if (put < 0 && (errno == EINTR || errno == EAGAIN))
            continue;
        if (put <= 0)
            return false;
        data += put;
        size -= static_cast<std::size_t>(put);
    }
    return true;
}

// One request's head, or empty when the connection ends or stays quiet.
std::string read_head(int fd, std::string *buffer, const std::atomic<bool> &stopping)
{
    for (;;)
    {
        const std::size_t end = buffer->find("\r\n\r\n");
        if (end != std::string::npos)
        {
            std::string head = buffer->substr(0, end);
            buffer->erase(0, end + 4);
            return head;
        }
        if (buffer->size() > 16 * 1024 || stopping.load())
            return {};
        // The installer keeps a connection open between ranges a while; it
        // is looked at twice a second, so stopping never waits on it.
        int quiet = 0;
        pollfd wait = {fd, POLLIN, 0};
        while (::poll(&wait, 1, 500) == 0)
        {
            if (stopping.load() || ++quiet > 120)
                return {};
        }
        if ((wait.revents & POLLIN) == 0)
            return {};
        char chunk[4096];
        const ssize_t got = ::recv(fd, chunk, sizeof(chunk), 0);
        if (got <= 0)
            return {};
        buffer->append(chunk, static_cast<std::size_t>(got));
    }
}

std::string header_value(const std::string &head, const char *name)
{
    std::string lower = head;
    for (char &c : lower)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    const std::string key = std::string("\r\n") + name + ":";
    const std::size_t at = lower.find(key);
    if (at == std::string::npos)
        return {};
    std::size_t start = at + key.size();
    while (start < head.size() && head[start] == ' ')
        ++start;
    const std::size_t end = head.find("\r\n", start);
    return head.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

// A date as HTTP writes it: "Wed, 01 Jan 2025 00:00:00 GMT".
std::string http_date(std::time_t when)
{
    std::tm parts = {};
    gmtime_r(&when, &parts);
    char text[64];
    const std::size_t size = std::strftime(text, sizeof(text), "%a, %d %b %Y %H:%M:%S GMT", &parts);
    return std::string(text, size);
}

// Sony's installer is answered as ps5upload's server answers it: a Date, and a
// Last-Modified that never changes (a package that seems to change between
// ranges is read again from the start).
constexpr std::time_t kFixedModified = 1735689600; // 2025-01-01

} // namespace

std::string request_path(const std::string &line)
{
    const std::size_t space = line.find(' ');
    if (space == std::string::npos)
        return {};
    const std::size_t end = line.find(' ', space + 1);
    std::string target =
        line.substr(space + 1, end == std::string::npos ? std::string::npos : end - space - 1);
    const std::size_t scheme = target.find("://");
    if (scheme != std::string::npos)
    {
        const std::size_t path = target.find('/', scheme + 3);
        target = path == std::string::npos ? std::string("/") : target.substr(path);
    }
    const std::size_t query = target.find_first_of("?#");
    if (query != std::string::npos)
        target.erase(query);
    return target;
}

std::vector<std::string> PackageServer::requests() const
{
    const std::lock_guard<std::mutex> lock(requests_mutex_);
    return requests_;
}

void PackageServer::note_request(const std::string &line, const std::string &answer)
{
    const std::lock_guard<std::mutex> lock(requests_mutex_);
    if (requests_.size() < 24)
        requests_.push_back(line.substr(0, 200) + " -> " + answer);
}

void PackageServer::note_trouble(std::string what)
{
    const std::lock_guard<std::mutex> lock(trouble_mutex_);
    if (trouble_.empty())
        trouble_ms_ = now_ms();
    trouble_ = std::move(what);
}

PackageServer::Trouble PackageServer::trouble() const
{
    const std::lock_guard<std::mutex> lock(trouble_mutex_);
    if (trouble_.empty())
        return {};
    return {trouble_, static_cast<int>((now_ms() - trouble_ms_) / 1000)};
}

bool parse_range(const std::string &header, std::uint64_t size, std::uint64_t *first,
                 std::uint64_t *last)
{
    if (size == 0 || header.rfind("bytes=", 0) != 0 || header.find(',') != std::string::npos)
        return false;
    const std::string spec = header.substr(6);
    const std::size_t dash = spec.find('-');
    if (dash == std::string::npos)
        return false;
    const std::string from = spec.substr(0, dash);
    const std::string to = spec.substr(dash + 1);
    const auto number = [](const std::string &text, std::uint64_t *value)
    {
        if (text.empty() || text.size() > 19)
            return false;
        std::uint64_t n = 0;
        for (const char c : text)
        {
            if (c < '0' || c > '9')
                return false;
            n = n * 10 + static_cast<std::uint64_t>(c - '0');
        }
        *value = n;
        return true;
    };
    std::uint64_t a = 0;
    std::uint64_t b = 0;
    if (from.empty())
    {
        // The last bytes.
        if (!number(to, &b) || b == 0)
            return false;
        *first = b >= size ? 0 : size - b;
        *last = size - 1;
        return true;
    }
    if (!number(from, &a) || a >= size)
        return false;
    *first = a;
    *last = to.empty() || !number(to, &b) || b >= size ? size - 1 : b;
    return *last >= *first;
}

PackageServer::~PackageServer()
{
    stop();
}

bool PackageServer::start(std::string token, std::uint64_t size, PackageOpener open, int port)
{
    stop();
    const int listener = ::socket(AF_INET, SOCK_STREAM, 0);
    if (listener < 0)
        return false;
    int on = 1;
    ::setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_port = htons(static_cast<std::uint16_t>(port));
    address.sin_addr.s_addr = net::own_address();
    if (::bind(listener, reinterpret_cast<const sockaddr *>(&address), sizeof(address)) != 0 ||
        ::listen(listener, 8) != 0)
    {
        ::close(listener);
        return false;
    }
    token_ = std::move(token);
    {
        const std::lock_guard<std::mutex> lock(requests_mutex_);
        requests_.clear();
    }
    note_trouble({});
    size_ = size;
    port_ = port;
    open_ = std::move(open);
    sent_ = 0;
    last_ms_ = now_ms();
    stopping_ = false;
    running_ = true;
    threads_ = 1;
    listener_ = std::thread(
        [this, listener]()
        {
            listen_loop(listener);
            ::close(listener);
            --threads_;
        });
    return true;
}

void PackageServer::close()
{
    running_ = false;
    stopping_ = true;
}

void PackageServer::stop()
{
    close();
    if (listener_.joinable())
        listener_.join();
    for (Client &client : clients_)
        client.thread.join();
    clients_.clear();
    held_ = 0;
}

std::string PackageServer::url() const
{
    return "http://" + net::own_address_text() + ":" + std::to_string(port_) + "/" + token_ +
           "/package.pkg";
}

int PackageServer::quiet_seconds() const
{
    return static_cast<int>((now_ms() - last_ms_.load()) / 1000);
}

void PackageServer::listen_loop(int listener)
{
    while (!stopping_.load())
    {
        pollfd wait = {listener, POLLIN, 0};
        if (::poll(&wait, 1, 250) <= 0)
            continue;
        const int fd = ::accept(listener, nullptr, nullptr);
        if (fd < 0)
            continue;
        // The threads of connections that are over: an installer that opens
        // one for every piece of a package would leave thousands.
        clients_.remove_if(
            [](Client &client)
            {
                if (!client.done.load())
                    return false;
                client.thread.join();
                return true;
            });
        Client &client = clients_.emplace_back();
        held_ = static_cast<int>(clients_.size());
        ++threads_;
        client.thread = std::thread(
            [this, fd, &client]()
            {
                serve(fd);
                client.done = true;
                --threads_;
            });
    }
}

void PackageServer::serve(int client)
{
    ++connections_;
    timeval wait = {};
    wait.tv_sec = send_wait_ms / 1000;
    wait.tv_usec = (send_wait_ms % 1000) * 1000;
    ::setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, &wait, sizeof(wait));
    std::string error;
    std::unique_ptr<PackageSource> source;
    std::string buffer;
    std::vector<char> chunk(1u << 20);
    for (;;)
    {
        const std::string head = read_head(client, &buffer, stopping_);
        if (head.empty())
            break;
        const std::size_t line_end = head.find("\r\n");
        const std::string line = head.substr(0, line_end);
        const bool get = line.rfind("GET ", 0) == 0;
        const bool only_head = line.rfind("HEAD ", 0) == 0;
        std::string closing = header_value(head, "connection");
        for (char &c : closing)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        const bool keep = closing.find("close") == std::string::npos;
        if ((!get && !only_head) || request_path(line) != "/" + token_ + "/package.pkg")
        {
            note_request(line, "404");
            const std::string answer = std::string("HTTP/1.1 404 Not Found\r\nContent-Length: "
                                                   "0\r\nConnection: ") +
                                       (keep ? "keep-alive" : "close") + "\r\n\r\n";
            if (!send_all(client, answer.data(), answer.size(), stopping_) || !keep)
                break;
            continue;
        }
        std::uint64_t first = 0;
        std::uint64_t last = size_ == 0 ? 0 : size_ - 1;
        const std::string range = header_value(head, "range");
        const bool ranged = !range.empty() && parse_range(range, size_, &first, &last);
        if (!range.empty() && !ranged)
        {
            note_request(line, "416 (" + range + ")");
            const std::string answer =
                "HTTP/1.1 416 Range Not Satisfiable\r\nContent-Range: bytes */" +
                std::to_string(size_) + "\r\nAccept-Ranges: bytes\r\nContent-Length: 0\r\n\r\n";
            if (!send_all(client, answer.data(), answer.size(), stopping_))
                break;
            continue;
        }
        note_request(line, ranged ? "206 " + std::to_string(first) + "-" + std::to_string(last)
                                  : std::string("200"));
        const std::uint64_t length = size_ == 0 ? 0 : last - first + 1;
        std::string answer =
            std::string(ranged ? "HTTP/1.1 206 Partial Content\r\n" : "HTTP/1.1 200 OK\r\n") +
            "Date: " + http_date(std::time(nullptr)) +
            "\r\nLast-Modified: " + http_date(kFixedModified) +
            "\r\nContent-Type: application/octet-stream\r\nAccept-Ranges: bytes\r\n"
            "Content-Length: " +
            std::to_string(length) + "\r\n";
        if (ranged)
            answer += "Content-Range: bytes " + std::to_string(first) + "-" + std::to_string(last) +
                      "/" + std::to_string(size_) + "\r\n";
        answer += std::string("Connection: ") + (keep ? "keep-alive" : "close") + "\r\n\r\n";
        if (!send_all(client, answer.data(), answer.size(), stopping_))
            break;
        if (only_head || length == 0)
        {
            if (!keep)
                break;
            continue;
        }
        if (!source)
        {
            error.clear();
            source = open_(&error);
            if (!source)
            {
                // The length is promised: all that can be done is to close.
                note_trouble(error.empty() ? "no answer" : error);
                break;
            }
        }
        std::uint64_t at = first;
        bool ok = true;
        while (at <= last && !stopping_.load())
        {
            const std::size_t want =
                static_cast<std::size_t>(std::min<std::uint64_t>(chunk.size(), last - at + 1));
            const long long got = source->read(at, chunk.data(), want);
            if (got <= 0)
            {
                error = got < 0 ? source->said() : "ends early";
                note_trouble(error.empty() ? "no answer" : error);
                ok = false;
                break;
            }
            note_trouble({});
            if (!send_all(client, chunk.data(), static_cast<std::size_t>(got), stopping_))
            {
                ok = false;
                break;
            }
            at += static_cast<std::uint64_t>(got);
            sent_ += static_cast<std::uint64_t>(got);
            last_ms_ = now_ms();
        }
        if (!ok || stopping_.load() || !keep)
            break;
    }
    ::close(client);
    --connections_;
}

} // namespace hui::orion
