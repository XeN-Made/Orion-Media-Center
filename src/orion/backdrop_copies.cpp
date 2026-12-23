// ORION Media Center - Copies of the system's home-screen pictures, fetched through local FTP.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/backdrop_copies.hpp"

#include "core/save_file.hpp"
#include "orion/art_fetcher.hpp"
#include "orion/local_ftp.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <utility>

#include <sys/stat.h>

namespace hui::orion
{

namespace
{

constexpr std::size_t kMaxPicture = 24u << 20; // bytes of one 4K home-screen picture

// How far a server's answers to SIZE are believed (BackdropCopies::run).
enum class SizeTrust
{
    untried, // asked along with a listing until the two name the same size
    agreed,  // they did: asked alone from here on
    refused, // no answer, or another than the listing's: not asked again
};

bool exists(const std::string &file)
{
    struct stat info = {};
    return ::stat(file.c_str(), &info) == 0;
}

} // namespace

BackdropCopies::~BackdropCopies()
{
    wait();
}

bool still_none(const std::string &file, std::time_t now)
{
    struct stat info = {};
    if (::stat(file.c_str(), &info) != 0)
        return false;
    const std::time_t age = now - info.st_mtime;
    if (age > -kNoneFor && age < kNoneFor)
        return true;
    std::remove(file.c_str());
    return false;
}

bool BackdropCopies::start(std::vector<std::string> ids, std::string folder, int port,
                           std::vector<std::string> pictures, std::string extension, bool anew)
{
    if (running_.load())
        return false;
    wait();
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        result_ = Result();
    }
    running_ = true;
    worker_ = std::thread(
        [this, ids = std::move(ids), folder = std::move(folder), port,
         pictures = std::move(pictures), extension = std::move(extension), anew]() mutable {
            run(std::move(ids), std::move(folder), port, std::move(pictures), std::move(extension),
                anew);
        });
    return true;
}

BackdropCopies::Result BackdropCopies::result() const
{
    const std::lock_guard<std::mutex> lock(mutex_);
    return result_;
}

void BackdropCopies::wait()
{
    if (worker_.joinable())
        worker_.join();
}

void BackdropCopies::run(std::vector<std::string> ids, std::string folder, int port,
                         std::vector<std::string> pictures, std::string extension, bool anew)
{
    Result result;
    LocalFtp ftp;
    result.server = ftp.open(port) && make_directories(folder);
    // The pictures the player is waiting for come before the copies made
    // earlier are gone over: at a start those are nearly all of them.
    if (!anew)
        std::stable_partition(ids.begin(), ids.end(), [&](const std::string &id)
                              { return !exists(folder + "/" + id + extension); });
    // The size of the system's picture of a title: of the first of
    // `pictures` it has, 0 when it has none of them or the server tells no
    // sizes. False when nothing is known.
    //
    // A listing is four questions and a data connection; SIZE is one
    // question, and a library of games mounted from images goes over
    // hundreds of copies at every start. But not every FTP payload answers
    // SIZE, and one that answered it wrongly would hide a picture that
    // changed, or have every picture fetched again at every start. So it is
    // believed once it named the size a listing names, asked along with the
    // listings until then, and never again after it gave no answer.
    SizeTrust trust = SizeTrust::untried;
    const auto system_size = [&](const std::string &id, std::uint64_t *now)
    {
        const std::string base = "/user/appmeta/" + id;
        *now = 0;
        bool sized = false;
        if (trust != SizeTrust::refused)
        {
            for (const std::string &name : pictures)
            {
                const LocalFtp::Sized answer = ftp.size(base + name, now);
                // An empty file is no picture: a fetch passes it over too.
                if (answer == LocalFtp::Sized::none ||
                    (answer == LocalFtp::Sized::yes && *now == 0))
                    continue;
                sized = answer == LocalFtp::Sized::yes;
                if (!sized)
                {
                    trust = SizeTrust::refused;
                    // Silence ended the connection (a late reply would be
                    // read as the answer to another question): the listings
                    // go on over a new one.
                    if (!ftp.connected())
                        ftp.open(port);
                }
                break;
            }
            if (trust == SizeTrust::agreed)
            {
                ++result.sized;
                return true;
            }
        }
        std::vector<FtpEntry> entries;
        if (!ftp.list(base, &entries))
            return false;
        std::uint64_t listed = 0;
        for (const std::string &name : pictures)
        {
            for (const FtpEntry &entry : entries)
            {
                if (listed == 0 && "/" + entry.name == name)
                    listed = entry.size;
            }
        }
        // "None" from both proves nothing: a server may say so of every file.
        if (trust == SizeTrust::untried && (sized || listed != 0))
            trust = sized && listed != 0 && *now == listed ? SizeTrust::agreed : SizeTrust::refused;
        *now = listed;
        ++result.listed;
        return true;
    };
    std::size_t asked = 0;
    // Until the server goes away: of the titles after that nothing is known,
    // and nothing is written about them.
    for (; asked < ids.size() && result.server && ftp.connected(); ++asked)
    {
        const std::string &id = ids[asked];
        std::string bytes;
        bool got = false;
        // A copy made before is fetched again only when the system's picture
        // is another size now: a tool like Art Swap replaced it.
        const std::string copy = folder + "/" + id + extension;
        struct stat info = {};
        if (!anew && ::stat(copy.c_str(), &info) == 0)
        {
            std::uint64_t now = 0;
            if (!system_size(id, &now) || now == 0 ||
                now == static_cast<std::uint64_t>(info.st_size))
                continue;
        }
        // "None" is what the server says of every picture asked for. One it
        // gave no answer about, or one ORION could not keep, may be there
        // the next time.
        bool none = true;
        for (const std::string &name : pictures)
        {
            if (got)
                break;
            if (ftp.get("/user/appmeta/" + id + name, kMaxPicture, &bytes))
                none = got = save::write_atomic(copy, bytes).empty();
            else
                none = none && ftp.answered_none();
        }
        if (got)
        {
            ++result.copied;
            result.copied_ids.push_back(id);
            // An older "the system has none" holds no longer.
            std::remove((folder + "/" + id + ".none").c_str());
        }
        else if (!none)
            ++result.unanswered;
        else if (save::write_atomic(folder + "/" + id + ".none", "").empty())
            ++result.none;
    }
    result.unanswered += static_cast<int>(ids.size() - asked);
    ftp.close();
    // The run ended: the next start may fetch again (see request_backdrops).
    std::remove((folder + "/.fetching").c_str());
    result.finished = true;
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        result_ = result;
    }
    running_ = false;
}

} // namespace hui::orion
