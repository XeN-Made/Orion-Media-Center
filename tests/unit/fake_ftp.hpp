// ORION Media Center - Test helper: an FTP server on the loopback, answered from a table.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <arpa/inet.h>
#include <atomic>
#include <chrono>
#include <map>
#include <memory>
#include <netinet/in.h>
#include <set>
#include <string>
#include <sys/socket.h>
#include <sys/time.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace hui::testing
{

// As much of an FTP server as orion::LocalFtp speaks to: anonymous, passive,
// one connection at a time. Its files are a table; what is not in it is
// answered "550". Fill the table before start(), read `asked` after stop().
//
//   FakeFtp server;
//   server.files["/user/appmeta/PPSA90001/icon0.png"] = "PNG";
//   server.start();
//   ftp.open(server.port());
class FakeFtp
{
  public:
    // How SIZE is answered.
    enum class Sizes
    {
        right,    // "213 <bytes>", and "550" for a file that is not there
        unknown,  // "502": a server that has no SIZE
        hangs_up, // the connection ends; the next one is served again
        wrong,    // a byte more than the file has
        all_none, // "550" for every file
        all_zero, // "213 0" for every file
    };
    std::map<std::string, std::string> files; // path, bytes
    std::set<std::string> busy;               // files answered "450": try later
    std::set<std::string> size_busy;          // files SIZE answers "450" for
    std::string hang_up_at;                   // asked for this file, the server goes away
    // Asked for one of these the connection ends, as after a reply that never
    // comes, once for each time it is in here; the next one is served again.
    std::multiset<std::string> drops;
    // Asked for this file it stands still for as long as `held` says so,
    // using nothing of its table: a test changes that meanwhile. (Both are
    // set before start(); `standing` tells that it does.)
    std::string stands_at;
    std::shared_ptr<std::atomic<bool>> held;
    std::atomic<bool> standing = false;
    Sizes sizes = Sizes::right;
    bool list_sizes = true;            // listings carry size= facts
    std::vector<std::string> asked;    // the files asked for, in order
    std::vector<std::string> commands; // every line received, in order

    FakeFtp() = default;
    FakeFtp(const FakeFtp &) = delete;
    FakeFtp &operator=(const FakeFtp &) = delete;
    ~FakeFtp()
    {
        stop();
    }

    void start()
    {
        listener_ = listen_on(&port_);
        worker_ = std::thread([this] { serve(); });
    }
    int port() const
    {
        return port_;
    }
    // Once its client has said goodbye (or was never there).
    void stop()
    {
        if (listener_ < 0)
            return;
        ::shutdown(listener_, SHUT_RDWR); // a server waiting for a client gives up
        if (worker_.joinable())
            worker_.join();
        ::close(listener_);
        listener_ = -1;
    }

  private:
    static int listen_on(int *port)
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
    static bool read_line(int fd, std::string *line)
    {
        line->clear();
        char c = 0;
        while (::recv(fd, &c, 1, 0) == 1)
        {
            if (c == '\n')
                return true;
            if (c != '\r')
                *line += c;
        }
        return false;
    }
    static void say(int fd, const std::string &text)
    {
        std::size_t sent = 0;
        while (sent < text.size())
        {
            const ssize_t now = ::send(fd, text.data() + sent, text.size() - sent, MSG_NOSIGNAL);
            if (now <= 0)
                return;
            sent += static_cast<std::size_t>(now);
        }
    }
    // The files and folders right in a folder, as MLSD lists them.
    std::string listing(const std::string &folder) const
    {
        std::string text;
        std::string last; // the folder listed last: its files are in a row
        for (const auto &[path, bytes] : files)
        {
            if (path.rfind(folder + "/", 0) != 0)
                continue;
            const std::string name = path.substr(folder.size() + 1);
            const std::size_t slash = name.find('/');
            if (slash == std::string::npos)
                text +=
                    "type=file;" +
                    (list_sizes ? "size=" + std::to_string(bytes.size()) + ";" : std::string()) +
                    " " + name + "\r\n";
            else if (name.substr(0, slash) != last)
            {
                last = name.substr(0, slash);
                text += "type=dir; " + last + "\r\n";
            }
        }
        return text;
    }
    void serve()
    {
        for (;;)
        {
            const int control = ::accept(listener_, nullptr, nullptr);
            if (control < 0)
                return;
            const bool stay = talk(control);
            ::close(control);
            if (!stay)
                return;
        }
    }
    // One client, until it leaves. False once the server "went away".
    bool talk(int control)
    {
        timeval patience = {};
        patience.tv_sec = 10; // a test gone wrong must not hang the suite
        ::setsockopt(control, SOL_SOCKET, SO_RCVTIMEO, &patience, sizeof(patience));
        say(control, "220 fake\r\n");
        std::string folder = "/";
        int passive = -1;
        bool stay = true;
        std::string line;
        while (stay && read_line(control, &line))
        {
            const std::size_t space = line.find(' ');
            const std::string verb = line.substr(0, space);
            const std::string rest = space == std::string::npos ? "" : line.substr(space + 1);
            commands.push_back(line);
            if (verb == "SIZE")
            {
                const auto file = files.find(rest);
                if (sizes == Sizes::hangs_up)
                    break; // this connection ends; the server stays
                if (size_busy.count(rest) != 0)
                    say(control, "450 busy\r\n");
                else if (sizes == Sizes::unknown)
                    say(control, "502 not here\r\n");
                else if (sizes == Sizes::all_zero)
                    say(control, "213 0\r\n");
                else if (sizes == Sizes::all_none || file == files.end())
                    say(control, "550 no such file\r\n");
                else
                    say(control,
                        "213 " +
                            std::to_string(file->second.size() + (sizes == Sizes::wrong ? 1 : 0)) +
                            "\r\n");
            }
            else if (verb == "USER")
                say(control, "331 password\r\n");
            else if (verb == "PASS")
                say(control, "230-welcome\r\n230 in\r\n");
            else if (verb == "TYPE")
                say(control, "200 binary\r\n");
            else if (verb == "QUIT")
            {
                say(control, "221 bye\r\n");
                break;
            }
            else if (verb == "CWD")
            {
                const bool there = !listing(rest).empty();
                if (there)
                    folder = rest;
                say(control, there ? "250 here\r\n" : "550 no such folder\r\n");
            }
            else if (verb == "PASV")
            {
                if (passive >= 0)
                    ::close(passive);
                int data_port = 0;
                passive = listen_on(&data_port);
                say(control, "227 Entering Passive Mode (127,0,0,1," +
                                 std::to_string(data_port / 256) + "," +
                                 std::to_string(data_port % 256) + ")\r\n");
            }
            else if ((verb == "RETR" || verb == "MLSD") && passive >= 0)
            {
                const int data = ::accept(passive, nullptr, nullptr);
                const bool list = verb == "MLSD";
                if (!list)
                    asked.push_back(rest);
                while (!list && rest == stands_at && held != nullptr && held->load())
                {
                    standing.store(true);
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
                standing.store(false);
                if (const auto drop = drops.find(rest); !list && drop != drops.end())
                {
                    drops.erase(drop);
                    if (data >= 0)
                        ::close(data);
                    break; // this connection ends; the server stays
                }
                const auto file = files.find(rest);
                if (!list && rest == hang_up_at)
                    stay = false; // gone, mid-question
                else if (!list && busy.count(rest) != 0)
                    say(control, "450 busy\r\n");
                else if (!list && file == files.end())
                    say(control, "550 no such file\r\n");
                else
                {
                    say(control, "150 sending\r\n");
                    if (data >= 0)
                        say(data, list ? listing(folder) : file->second);
                    if (data >= 0)
                        ::shutdown(data, SHUT_WR);
                    say(control, "226 done\r\n");
                }
                if (data >= 0)
                    ::close(data);
                ::close(passive);
                passive = -1;
            }
            else
                say(control, "502 not here\r\n");
        }
        if (passive >= 0)
            ::close(passive);
        return stay;
    }

    int listener_ = -1;
    int port_ = 0;
    std::thread worker_;
};

} // namespace hui::testing
