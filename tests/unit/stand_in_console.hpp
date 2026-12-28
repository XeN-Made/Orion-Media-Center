// ORION Media Center - Test helper: a console that stands in for the one the tests have not got.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "platform/ps5/game_copy.hpp"
#include "platform/ps5/smb.hpp"
#include "platform/ps5/system.hpp"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace hui::testing
{

// The tests are built with stand_in_console.cpp as their system services
// (hui::sys), in place of the PC preview's (host/platform_host.cpp). With no
// console standing in it answers as that one does: not a console, nothing
// to launch, no network. While a StandInConsole lives, sys::on_console() is
// true and what ORION asks of a console is answered from what the test put
// in this one:
//
//   StandInConsole console;
//   console.set_loader([dir](const std::string &program, int) { ...; return 0; });
//   console.set_web([](const StandInConsole::Request &asked) { ... });
//   console.add_drive("nas", "games", folder);
//   ... the design runs ...
//   EXPECT_EQ(console.sent("orion-launcher"), 1);
//
// ORION asks from threads of its own. An answer a test gives (a loader, a
// web, a copier) runs on the thread that asked, with others at the same
// time when ORION asks twice at once: it touches nothing a test reads
// without a lock of its own (files are fine). What was asked is read back
// through the console, which keeps it under its lock. One console at a
// time; it ends only when no answer is still being given. A thread ORION
// let go of that outlives its console (a helper sent again after a wait)
// finds none in the next test's: it is not that test's to answer or count.
class StandInConsole
{
  public:
    StandInConsole();
    ~StandInConsole();
    StandInConsole(const StandInConsole &) = delete;
    StandInConsole &operator=(const StandInConsole &) = delete;

    // ---- the ELF loader (sys::send_payload) ----
    // The port a console's ELF loader listens on. A program sent to any
    // other meets nobody: the connection is refused, the program is not
    // among those sent, and a test's loader is not asked.
    static constexpr int kLoaderPort = 9021;
    // What the loader does with a program: 0 when it took it, else the
    // errno ORION is told. With none set, it takes everything.
    using Loader = std::function<int(const std::string &program, int port)>;
    void set_loader(Loader loader);
    // Where a launch helper that was taken writes its log: ORION closes for one
    // only once it has shown itself. None: it is taken and never runs.
    void set_helper_log(std::string path);
    // Every program sent so far, oldest first, and how many of them hold
    // this text (a helper is known by a name written in it).
    std::vector<std::string> programs() const;
    int sent(std::string_view text) const;

    // ---- the network (sys::http_get, http_post, http_download) ----
    struct Request
    {
        std::string method; // "GET" or "POST"
        std::string url;
        std::vector<std::string> headers;
        std::string body; // a POST's
    };
    struct Answer
    {
        bool ok = false;
        std::string body;  // the page, when ok
        std::string error; // why not, when not
    };
    // The whole network: every request is answered by this. With none set,
    // every address says it has no such page ("HTTP 404", as the console
    // words it): a network with nothing of ORION's on it.
    using Web = std::function<Answer(const Request &asked)>;
    void set_web(Web web);
    std::vector<Request> requests() const;
    // How many requests so far went to an address holding this text.
    int asked(std::string_view text) const;

    // ---- network drives (sys::smb_*, sys::SmbFile, sys::copy_game) ----
    // \\server\share is this folder of the PC. With a user, only that user
    // and password open it; without, anyone does.
    void add_drive(std::string server, std::string share, std::string folder, std::string user = {},
                   std::string password = {});
    // That PC goes off the network, with files of it open or not: whatever it
    // is asked from here on gets no answer. add_drive() brings it back.
    void remove_drive(const std::string &server, const std::string &share);
    // Asked before a file comes off a drive (sys::smb_download), on the
    // copy's own thread: a test keeps it there to see ORION in the middle.
    using Pace = std::function<void(const std::string &path)>;
    void set_drive_pace(Pace pace);
    // Asked before the network says which machines are on it ("machines"),
    // which folders one of them shares (its address), what is in one of
    // those (\\\\server\\share) or opens a file of it to read
    // (\\\\server\\share\\file), on the thread that waits for the answer: a
    // test keeps a question open there, and the player goes on.
    void set_network_pace(Pace pace);
    // The machines a search of the network finds. One of them with no
    // drive added answers, and shares no folders.
    void set_servers(std::vector<sys::SmbServer> servers);
    // sys::copy_game, in place of the plain copy this console makes (a
    // folder's contents, a file by its name; it unpacks no archives).
    using Copier = std::function<bool(const sys::GameSource &source, const std::string &into,
                                      sys::CopyProgress *progress, std::string *error)>;
    void set_copier(Copier copier);

    // ---- what the console was told ----
    std::vector<std::string> notifications() const; // sys::notify
    std::vector<std::string> trace() const;         // sys::art_trace
    std::vector<std::string> launched() const;      // sys::launch_app: the title IDs

    // The console's language (sys::system_language); "en" until set.
    void set_language(std::string code);

    // The time of day by its settings (sys::local_clock); none until set, as
    // of a console that does not say.
    void set_clock(std::optional<DayClock> clock);

    // Time passes on the console's clock (sys::monotonic_us) without the
    // test waiting for it: what ORION times by that clock (how long a
    // package was left alone) moves on.
    void pass(double seconds);
};

} // namespace hui::testing
