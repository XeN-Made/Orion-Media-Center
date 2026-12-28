// ORION Media Center - The files of one game fetched together: in place only once all are here.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/set_copy.hpp"

#include "core/save_file.hpp"
#include "library/file_names.hpp"
#include "library/game_files.hpp"
#include "orion/art_fetcher.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <string_view>
#include <utility>

#include <sys/stat.h>

namespace hui::orion
{

namespace
{

// A list names sheets, and those their tracks.
constexpr int kDeepest = 1;
// A disc has 99 tracks at most, and no game as many discs. A list of more is
// one of games ("All of PS1.m3u"), which would bring a whole drive along.
constexpr std::size_t kMostNamed = 99;

// Whole: one on its way is called <file>.part.
bool is_here(const std::string &path)
{
    struct stat info = {};
    return ::stat(path.c_str(), &info) == 0 && S_ISREG(info.st_mode);
}

} // namespace

ComingFiles::~ComingFiles()
{
    keep(0);
}

bool ComingFiles::make_folder(const std::string &file, std::string *error)
{
    const std::string folder(library::folder_of(file));
    if (!folder.empty() && make_directories(folder.substr(0, folder.size() - 1)))
        return true;
    *error = "cannot make the folder for " + file;
    return false;
}

void ComingFiles::drop_folder(const std::string &file) const
{
    library::remove_empty_folders(file, folder_);
}

void ComingFiles::add(const std::string &file)
{
    files_.push_back(file);
}

void ComingFiles::add_start(const std::string &file)
{
    files_.insert(files_.begin(), file);
}

bool ComingFiles::has(const std::string &file) const
{
    return std::find(files_.begin(), files_.end(), file) != files_.end();
}

void ComingFiles::keep(std::size_t count)
{
    for (; files_.size() > count; files_.pop_back())
    {
        std::remove((files_.back() + ".part").c_str());
        drop_folder(files_.back());
    }
}

bool ComingFiles::put_in_place(std::string *error)
{
    // Backwards: a sheet came before its tracks.
    for (std::size_t left = files_.size(); left > 0; --left)
    {
        const std::string &file = files_[left - 1];
        if (std::rename((file + ".part").c_str(), file.c_str()) == 0)
            continue;
        *error = "cannot rename the download (errno " + std::to_string(errno) + ")";
        // None of them was here before.
        for (std::size_t placed = left; placed < files_.size(); ++placed)
            std::remove(files_[placed].c_str());
        return false;
    }
    files_.clear();
    return true;
}

SetCopy::SetCopy(Fetch fetch, CameAlong *along) : fetch_(std::move(fetch)), along_(along)
{
}

SetCopy::Place SetCopy::Place::beside(const std::string &name) const
{
    return {std::string(library::folder_of(remote)) + name,
            std::string(library::folder_of(local)) + name};
}

bool SetCopy::run(const std::string &remote, const std::string &path, std::string *error)
{
    const Place game = {remote, path};
    files_.set_folder(std::string(library::folder_of(path)));
    return fetch(game, nullptr, error) == Came::here &&
           bring_named(game, kDeepest, error) == Came::here && files_.put_in_place(error);
}

SetCopy::Came SetCopy::fetch(const Place &file, std::atomic<std::uint64_t> *bytes,
                             std::string *error)
{
    if (!ComingFiles::make_folder(file.local, error))
        return Came::failed;
    const Came came = fetch_(file.remote, file.local + ".part", bytes, error);
    if (came == Came::here)
        files_.add(file.local);
    else // a folder that a sheet names, and nothing in it
        files_.drop_folder(file.local);
    return came;
}

// A file that a sheet or a list names, with what it names itself.
SetCopy::Came SetCopy::bring(const Place &file, int deeper, std::string *error)
{
    const std::size_t before = files_.count();
    if (!is_here(file.local) && !files_.has(file.local))
    {
        std::string why;
        const Came came = fetch(file, &along_->running, &why);
        along_->whole += along_->running.exchange(0);
        if (came == Came::failed)
            *error = why;
        if (came != Came::here)
            return came;
    }
    if (deeper == 0 || !library::in_several_files(file.local))
        return Came::here;
    std::string why;
    const Came named = bring_named(file, deeper - 1, &why);
    if (named == Came::failed)
        *error = why;
    // A disc of a list whose tracks are nowhere is no disc, nor is what else
    // there is of it. The list's others are the game all the same.
    if (named == Came::missing)
        files_.keep(before);
    return named;
}

SetCopy::Came SetCopy::bring_named(const Place &sheet, int deeper, std::string *error)
{
    std::string text;
    save::read_file(is_here(sheet.local) ? sheet.local : sheet.local + ".part", &text,
                    library::kSheetLimit);
    const std::string name(library::file_of(sheet.local));
    const std::vector<library::NamedFile> files = library::files_named(name, text);
    if (files.size() > kMostNamed)
    {
        *error = "too many files";
        return Came::failed;
    }
    bool any = false;
    std::vector<std::string> missing;
    for (const library::NamedFile &named : files)
    {
        const Came one = library::stays_below(named.name)
                             ? bring(sheet.beside(named.name), deeper, error)
                             : Came::missing;
        if (one == Came::failed)
            return one;
        if (named.needed && one == Came::here)
            any = true;
        else if (named.needed)
            missing.push_back(named.name);
    }
    // An image that was given another name, its sheet still naming the old
    // one: the game starts from the image (library::image_beside).
    if ((files.empty() || !missing.empty()) && library::extension_of(name) == "cue")
    {
        for (const char *ending : {".bin", ".img", ".iso"})
        {
            const std::string image = std::string(library::stem_of(name)) + ending;
            const Came one = bring(sheet.beside(image), 0, error);
            if (one == Came::failed)
                return one;
            if (one == Came::missing)
                continue;
            any = true;
            break;
        }
    }
    if (!any)
    {
        *error = (missing.empty() ? name : missing.front()) + ": No such file or directory";
        return Came::missing;
    }
    missing_.insert(missing_.end(), missing.begin(), missing.end());
    return Came::here;
}

} // namespace hui::orion
