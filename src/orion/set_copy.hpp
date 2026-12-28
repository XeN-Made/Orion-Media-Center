// ORION Media Center - The files of one game fetched together: in place only once all are here.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "orion/file_download.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace hui::orion
{

// The files of a game on their way in. Each is <file>.part until the last of
// them is here, and the one the game starts from is given its name after all
// the others: a copy that is cut short leaves nothing that looks like a game.
//
//   ComingFiles coming(folder_of(game));
//   if (!coming.make_folder(file, &error)) return false;
//   if (!fetch(file + ".part")) return false;
//   coming.add(file);
//   ...
//   return coming.put_in_place(&error);
class ComingFiles
{
  public:
    // The folder that stays, with its slash: those made below it go again
    // when nothing comes into them.
    explicit ComingFiles(std::string folder = {}) : folder_(std::move(folder))
    {
    }
    // What was not put in place goes.
    ~ComingFiles();
    ComingFiles(const ComingFiles &) = delete;
    ComingFiles &operator=(const ComingFiles &) = delete;
    void set_folder(std::string folder)
    {
        folder_ = std::move(folder);
    }

    // The folder a file goes to. False with *error set where it cannot be made.
    static bool make_folder(const std::string &file, std::string *error);
    // The file did not come: a folder made for it alone goes.
    void drop_folder(const std::string &file) const;
    // <file>.part is here, whole.
    void add(const std::string &file);
    // The same of the file the game starts from, where that one comes last.
    void add_start(const std::string &file);
    bool has(const std::string &file) const;
    std::size_t count() const
    {
        return files_.size();
    }
    // What came after the first `count` of them goes again.
    void keep(std::size_t count);
    // Gives every file its name. False with *error set where one could not
    // have it: none of them is here then.
    bool put_in_place(std::string *error);

  private:
    std::string folder_;
    std::vector<std::string> files_; // the one the game starts from in front
};

// A sheet or a list of discs, fetched with all that it names, from wherever
// games are kept: a network drive (share_copy.hpp), a RomM server
// (romm_copy.hpp). The files go into the folder of the first one, or into
// those below it that a name says.
class SetCopy
{
  public:
    enum class Came : std::uint8_t
    {
        here,
        missing, // it is not there
        failed,  // *error says why: nothing more is asked
    };
    // Fetches `remote`, a file as the sheet names it from its own place on, to
    // `path`. *bytes, where given, counts what has come of it.
    using Fetch = std::function<Came(const std::string &remote, const std::string &path,
                                     std::atomic<std::uint64_t> *bytes, std::string *error)>;

    SetCopy(Fetch fetch, CameAlong *along);

    // Fetches `remote` to `path`, and what it names. Blocking.
    bool run(const std::string &remote, const std::string &path, std::string *error);
    // What was needed and is not there, though the rest is.
    const std::vector<std::string> &missing() const
    {
        return missing_;
    }

  private:
    // A file, there and here.
    struct Place
    {
        std::string remote;
        std::string local;

        Place beside(const std::string &name) const;
    };
    Came fetch(const Place &file, std::atomic<std::uint64_t> *bytes, std::string *error);
    Came bring(const Place &file, int deeper, std::string *error);
    Came bring_named(const Place &sheet, int deeper, std::string *error);

    Fetch fetch_;
    CameAlong *along_;
    ComingFiles files_;
    std::vector<std::string> missing_;
};

} // namespace hui::orion
