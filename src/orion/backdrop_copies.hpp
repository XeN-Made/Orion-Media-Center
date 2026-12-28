// ORION Media Center - Copies of the system's home-screen pictures, fetched through local FTP.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <atomic>
#include <ctime>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace hui::orion
{

// For titles that ship no picture of their own (disc images, mostly), the
// console's copy in /user/appmeta/<ID>/pic0.png (or pic1.png), fetched from
// the FTP server on the loopback (orion/local_ftp.hpp) on a thread of its own
// and kept as <folder>/<ID>.png. A title the system has none for gets an
// empty <ID>.none, so it is not asked about again for a while (still_none).
// Only the server's own "no such file" is written down so: without an FTP
// server, and for every title a server that went away or was busy gave no
// answer about, nothing is written and the next start tries again.
//
// Most consoles run no FTP server. ORION's payload (payload/playtime) copies
// some of the same files with none; a run told where they are takes them for
// the titles the server has given it nothing for.
//
//   BackdropCopies copies;
//   copies.start({"PPSA08560", "PPSA17905"}, "/data/orion/backdrops", 2121);
class BackdropCopies
{
  public:
    struct Result
    {
        int copied = 0;
        int helped = 0;                      // of those, the ones ORION's payload had a copy of
        std::vector<std::string> copied_ids; // the titles those were for
        int none = 0;
        int unanswered = 0; // titles nothing is known about: asked again next time
        // Copies made before that were compared with the system's picture:
        // by one SIZE question, and by a listing of the title's folder.
        int sized = 0;
        int listed = 0;
        bool server = false; // an FTP server answered
        bool finished = false;
    };

    BackdropCopies() = default;
    ~BackdropCopies();
    BackdropCopies(const BackdropCopies &) = delete;
    BackdropCopies &operator=(const BackdropCopies &) = delete;

    // False while a run is going. pictures: the files of /user/appmeta/<ID>
    // to try, in order ("/icon0.png" for the sharper icons, "/snd0.at9" for
    // a title's music), kept as <ID><extension>. anew: the player asked
    // for these, so a copy made before is fetched again whatever its size;
    // it stays as it is until another arrives. Otherwise the titles with no
    // copy yet are fetched first, and the copies made before are gone over
    // after them: fetched again where the system's picture is another size.
    // helper: where ORION's payload keeps its copies of the same files, as
    // <helper>/<ID>/icon0.png; empty when it copies none of them there.
    bool start(std::vector<std::string> ids, std::string folder, int port,
               std::vector<std::string> pictures = {"/pic0.png", "/pic1.png"},
               std::string extension = ".png", bool anew = false, std::string helper = "");
    bool running() const
    {
        return running_.load();
    }
    Result result() const;
    // Waits for the run (tests).
    void wait();

  private:
    void run(std::vector<std::string> ids, std::string folder, int port,
             std::vector<std::string> pictures, std::string extension, bool anew,
             std::string helper);

    std::thread worker_;
    std::atomic<bool> running_{false};
    mutable std::mutex mutex_;
    Result result_;
};

// "The system has none" is not for ever: a game just installed gets its
// pictures a while later (a console showed two games marked so, their
// pic0.png there the next day). An answer this old is asked again.
inline constexpr std::time_t kNoneFor = 12 * 60 * 60;
// Whether <file> (a title's <ID>.none) says "none" still: there, and written
// less than kNoneFor before `now`. One that is older is removed, and so is
// one dated further than that ahead: written while the console's clock was
// wrong, it would hold for as long as the clock was off.
bool still_none(const std::string &file, std::time_t now = std::time(nullptr));

} // namespace hui::orion
