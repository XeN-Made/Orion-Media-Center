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

// What the server says of a title.
enum class Says
{
    nothing, // there is no server, it went away, or it was busy
    none,    // the system has no such file of it
    same,    // the copy made before stays: the system's is as large, or gone
    gave,    // it was copied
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
                           std::vector<std::string> pictures, std::string extension, bool anew,
                           std::string helper)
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
         pictures = std::move(pictures), extension = std::move(extension), anew,
         helper = std::move(helper)]() mutable
        {
            run(std::move(ids), std::move(folder), port, std::move(pictures), std::move(extension),
                anew, std::move(helper));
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
                         std::vector<std::string> pictures, std::string extension, bool anew,
                         std::string helper)
{
    Result result;
    LocalFtp ftp;
    result.server = make_directories(folder) && ftp.open(port);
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
    // The server, about one title. made: the copy made of it before, to be
    // fetched again only when the system's is another size now (a tool like
    // Art Swap replaced it); null when it is fetched whatever there is.
    const auto ask_server =
        [&](const std::string &id, const std::string &copy, const struct stat *made)
    {
        if (!result.server || !ftp.connected())
            return Says::nothing;
        if (made != nullptr)
        {
            std::uint64_t now = 0;
            if (!system_size(id, &now))
                return Says::nothing;
            if (now == 0 || now == static_cast<std::uint64_t>(made->st_size))
                return Says::same;
        }
        // "None" is what the server says of every picture asked for. One it
        // gave no answer about, or one ORION could not keep, may be there
        // the next time.
        bool none = true;
        std::string bytes;
        for (const std::string &name : pictures)
        {
            if (ftp.get("/user/appmeta/" + id + name, kMaxPicture, &bytes))
                return save::write_atomic(copy, bytes).empty() ? Says::gave : Says::nothing;
            none = none && ftp.answered_none();
        }
        return none ? Says::none : Says::nothing;
    };
    // The payload's copy of the same file. False when it has none either.
    const auto ask_helper =
        [&](const std::string &id, const std::string &copy, const struct stat *made)
    {
        if (helper.empty())
            return false;
        for (const std::string &name : pictures)
        {
            const std::string kept = helper + "/" + id + name;
            struct stat info = {};
            if (::stat(kept.c_str(), &info) != 0 || info.st_size <= 0)
                continue;
            if (made != nullptr && made->st_size == info.st_size)
                return true;
            std::string bytes;
            if (!save::read_file(kept, &bytes, kMaxPicture) ||
                !save::write_atomic(copy, bytes).empty())
                return false;
            ++result.helped;
            ++result.copied;
            result.copied_ids.push_back(id);
            return true;
        }
        return false;
    };
    for (const std::string &id : ids)
    {
        const std::string copy = folder + "/" + id + extension;
        const std::string none = folder + "/" + id + ".none";
        struct stat info = {};
        const struct stat *made = !anew && ::stat(copy.c_str(), &info) == 0 ? &info : nullptr;
        const Says says = ask_server(id, copy, made);
        if (says == Says::gave)
        {
            ++result.copied;
            result.copied_ids.push_back(id);
        }
        if (says == Says::gave || (says != Says::same && ask_helper(id, copy, made)))
            std::remove(none.c_str()); // an older "the system has none" holds no longer
        else if (says == Says::none && save::write_atomic(none, "").empty())
            ++result.none;
        else if (says != Says::same)
            ++result.unanswered; // asked again the next time
    }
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
