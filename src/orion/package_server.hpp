// ORION Media Center - Serves one package to the console's installer, streamed from its drive.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <list>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace hui::orion
{

inline constexpr int kPackagePort = 9063;

// A file read at any place: a package on a network drive (sys::SmbFile).
class PackageSource
{
  public:
    virtual ~PackageSource() = default;
    // Up to `count` bytes from `offset`; how many were read, or -1.
    virtual long long read(std::uint64_t offset, void *buffer, std::size_t count) = 0;
    // Why the last read that failed did.
    virtual std::string said() const
    {
        return {};
    }
};
// Opens the file again: each connection reads through its own.
using PackageOpener = std::function<std::unique_ptr<PackageSource>(std::string *error)>;

// The console's installer reads a package from a URL, in ranges, on more
// than one connection at once. This answers GET and HEAD for one file at
// http://127.0.0.1:<port>/<token>/package.pkg, with Range, on 127.0.0.1
// only, streaming from the source as it is asked: nothing is copied first.
//
//   PackageServer server;
//   server.start("t1", size, opener);
//   ... server.url(), server.sent(), server.quiet_seconds()
//   server.close();
//   ... server.closed(): the next one can start
class PackageServer
{
  public:
    PackageServer() = default;
    ~PackageServer();
    PackageServer(const PackageServer &) = delete;
    PackageServer &operator=(const PackageServer &) = delete;

    // A download that is paused keeps its connection and reads nothing: a
    // send gives up after this long, looks whether the server is to stop, and
    // goes on. Set before start(); a test makes it short.
    int send_wait_ms = 500;

    // Waits for the last one where that is not closed() yet.
    bool start(std::string token, std::uint64_t size, PackageOpener open, int port = kPackagePort);
    // Serves no longer, from now on, and waits for nothing: a connection may
    // be asking the network drive, and a PC that is off keeps a console
    // waiting for more than a minute. Its port is free once it is closed().
    void close();
    bool closed() const
    {
        return threads_.load() == 0;
    }
    // close(), and the wait for it.
    void stop();
    bool running() const
    {
        return running_.load();
    }
    std::string url() const;
    // Bytes sent so far, all connections together (a range read twice
    // counts twice).
    std::uint64_t sent() const
    {
        return sent_.load();
    }
    std::uint64_t size() const
    {
        return size_;
    }
    // Seconds since the last byte went out (or since it started).
    int quiet_seconds() const;
    // What keeps the file from being read, as its drive says it, and for how
    // long: empty while it is read. The installer only sees its connection
    // end; it asks again, so a drive that comes back goes on by itself.
    struct Trouble
    {
        std::string what;
        int seconds = 0;
    };
    Trouble trouble() const;
    int connections() const
    {
        return connections_.load();
    }
    // The connections it holds a thread for: those open, and any that ended
    // since the last one came.
    int held() const
    {
        return held_.load();
    }
    // The first requests and what each was answered ("GET /t1/package.pkg
    // HTTP/1.1 -> 206 0-65535"), for the install log: when the installer
    // refuses an address, they say what it asked for.
    std::vector<std::string> requests() const;

  private:
    struct Client
    {
        std::thread thread;
        std::atomic<bool> done{false};
    };
    void note_request(const std::string &line, const std::string &answer);
    void note_trouble(std::string what); // empty: it was read
    void listen_loop(int listener);
    void serve(int client);

    std::string token_;
    std::uint64_t size_ = 0;
    int port_ = kPackagePort;
    PackageOpener open_;
    std::atomic<bool> running_{false};
    std::atomic<bool> stopping_{false};
    std::atomic<std::uint64_t> sent_{0};
    std::atomic<long long> last_ms_{0};
    std::atomic<int> connections_{0};
    std::atomic<int> threads_{0}; // that have not ended: the listener's and the clients'
    std::atomic<int> held_{0};
    std::thread listener_;
    std::list<Client> clients_; // the listener's own, for as long as that runs
    mutable std::mutex requests_mutex_;
    std::vector<std::string> requests_;
    mutable std::mutex trouble_mutex_;
    std::string trouble_;
    long long trouble_ms_ = 0; // when it began
};

// The path a request line asks for: "/t1/package.pkg" from "GET
// /t1/package.pkg?x=1 HTTP/1.1" or from "GET http://127.0.0.1:9063/t1/package.pkg
// HTTP/1.1" (an absolute address, which HTTP/1.1 servers must take).
std::string request_path(const std::string &line);

// The parts of a Range header: "bytes=100-199" (both), "bytes=100-"
// (from), "bytes=-100" (the last 100). False when there is none to
// honour; *first and *last are inclusive and within `size`.
bool parse_range(const std::string &header, std::uint64_t size, std::uint64_t *first,
                 std::uint64_t *last);

} // namespace hui::orion
