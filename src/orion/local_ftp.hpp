// ORION Media Center - A small FTP client for the console's own FTP server.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include <string_view>

namespace hui::orion
{

// The system keeps every title's home-screen pictures in /user/appmeta,
// which ORION's sandbox cannot read. An FTP server payload, if the player
// runs one (ftpsrv on 2121 is common), can: ORION asks it for them over the
// loopback, logged in anonymously, in binary and passive mode.
//
//   LocalFtp ftp;
//   if (ftp.open(2121))
//       ftp.get("/user/appmeta/PPSA08560/pic0.png", 24 << 20, &bytes);
struct FtpEntry
{
    std::string name;
    bool folder = false;
    std::uint64_t size = 0; // its size= fact; 0 when the server gives none
};

class LocalFtp
{
  public:
    LocalFtp() = default;
    ~LocalFtp();
    LocalFtp(const LocalFtp &) = delete;
    LocalFtp &operator=(const LocalFtp &) = delete;

    // Connects to 127.0.0.1:port and logs in. False when nothing answers.
    bool open(int port);
    // One file, up to limit bytes. False when the server has none, and when
    // it gave no answer (answered_none tells which).
    bool get(const std::string &path, std::size_t limit, std::string *bytes);
    // A folder's entries (parse_mlsd). Console FTP servers list only the
    // current folder, so this changes into it first. False when it cannot.
    bool list(const std::string &folder, std::vector<FtpEntry> *entries);
    // A file's size as the server tells it (SIZE): one question and one
    // answer, where a listing takes four and a data connection.
    //   yes      *bytes holds it
    //   none     the server says there is no such file
    //   unknown  nothing to go by: a server that has no SIZE, a busy one, a
    //            reply that is no number, or no reply (see connected())
    enum class Sized : std::uint8_t
    {
        yes,
        none,
        unknown,
    };
    Sized size(const std::string &path, std::uint64_t *bytes);
    // After get() or list() said false: whether that was the server's answer
    // (no such file or folder, or a file of no use: empty, or past the
    // limit). Otherwise nothing is known: the server was busy, or the
    // connection failed. Only an answer is worth remembering; "the system
    // has no picture of this game", written down after a connection that
    // dropped, kept games without their pictures.
    bool answered_none() const
    {
        return none_;
    }
    // Whether the connection stands. A reply that does not come ends it:
    // arriving later, it would be read as the answer to another question.
    bool connected() const
    {
        return control_ >= 0;
    }
    void close();
    // The last reply, for logs.
    const std::string &last_reply() const
    {
        return reply_;
    }

  private:
    // Opens a passive data connection, sends line and reads all it sends.
    bool transfer(const std::string &line, std::size_t limit, std::string *bytes);
    int reply();
    bool command(const std::string &line, int expect_class);
    void drop(); // ends the connection with no goodbye: nobody is listening

    int control_ = -1;
    std::string pending_; // bytes read past the last reply
    std::string reply_;
    bool none_ = false; // the last get() or list() was answered "none"
};

// Parts, exposed for tests.
// An MLSD listing ("type=dir;size=0; name\r\n" lines), without . and ..
std::vector<FtpEntry> parse_mlsd(std::string_view text);
// The port of a "227 Entering Passive Mode (h1,h2,h3,h4,p1,p2)" reply; 0 when it is not one.
int passive_port(std::string_view reply);
// The code a complete reply ends with ("230 ..."), or 0 while it is incomplete
// (a multi-line reply runs "230-..." until "230 ...").
int reply_code(std::string_view text, std::size_t *end);
// The size a "213 12345" reply to SIZE names; false when it names none.
bool reply_size(std::string_view reply, std::uint64_t *bytes);

} // namespace hui::orion
