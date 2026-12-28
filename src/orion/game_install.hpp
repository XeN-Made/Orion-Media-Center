// ORION Media Center - PS5 games installed off a network drive: what, where to, and the job.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/stack_thread.hpp"
#include "orion/package_server.hpp"
#include "orion/drives.hpp"
#include "orion/last_question.hpp"
#include "orion/packages.hpp"
#include "orion/shares.hpp"
#include "platform/ps5/game_copy.hpp"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace hui::orion
{

// What a file on a share is to the installer, by its name: an image
// ShadowMountPlus mounts (.ffpkg, .ffpfs, .exfat), an archive (.zip, .7z,
// .rar), or nothing. A later volume of an archive (x.part2.rar, x.r00,
// x.7z.002) is nothing: the first one stands for them all.
sys::GameSourceKind install_kind(std::string_view name);

// The volumes of the archive whose first one is `first`, among the names in
// its folder, in the order they are read: x.part1.rar, x.part2.rar...;
// x.rar, x.r00, x.r01...; x.7z.001, x.7z.002... One volume alone is itself.
std::vector<std::string> archive_volumes(const std::vector<std::string> &names,
                                         const std::string &first);

// The shallowest folder ("" for the top) that holds sce_sys/param.json,
// among files given as paths under one folder ("Game/sce_sys/param.json").
bool game_root(const std::vector<std::string> &files, std::string *root);

// A folder name from what the game came as: its archive's name without the
// volume and archive endings ("Moon Garden.part1.rar": "Moon Garden"),
// without characters a drive refuses.
std::string install_name(std::string_view source);

// Where a game can go: a folder ShadowMountPlus looks in, on the console and on
// each drive, those there now, with the space free on each.
struct InstallPlace
{
    std::string path;       // "/mnt/usb0/homebrew"
    std::string drive;      // "/mnt/usb0", or "/data" for the console's own
    std::uint64_t free = 0; // bytes
};
// The drives a game can go to, with what is free on each, as space_of
// says (space_from_report on a console: inside ORION's sandbox the system
// refuses statfs, and asking it there ended ORION). A drive slot with less
// than a gigabyte is an empty one. On each the game goes into the first folder
// of `looked_in` (library::Library::roots; empty: the usual ones, homebrew on
// each drive): ShadowMountPlus can be told to look elsewhere, and a game in a
// folder it does not look in is on no home screen. The drives are looked for
// under `root` (nothing on a console), which a place's path then starts with.
std::vector<InstallPlace> install_places(const SpaceOf &space_of, const std::string &root = {},
                                         const std::vector<std::string> &looked_in = {});

// Up to `most` bytes of a file on a share from `offset` (a package's head).
using ShareHeadReader =
    std::function<bool(const sys::SmbLogin &login, const std::string &path, std::uint64_t offset,
                       std::size_t most, std::string *bytes)>;
bool read_share_head(const sys::SmbLogin &login, const std::string &path, std::uint64_t offset,
                     std::size_t most, std::string *bytes);
// A package on a share, read where the installer asks (sys::SmbFile).
std::unique_ptr<PackageSource> open_share_package(const sys::SmbLogin &login,
                                                  const std::string &path, std::string *error);

// One folder of a share listed on a thread of its own (SMB waits on the
// network), for the install browser: its folders first, then its files.
// Another folder asked for before the first is listed takes its place.
class ShareListing
{
  public:
    // With `heads`, each .pkg in the folder (60 at most) is read for what it is.
    explicit ShareListing(SmbLister list, ShareHeadReader heads = {});

    void start(sys::SmbLogin login, std::string folder);
    // True once after a listing ended; *error is empty when it worked.
    bool take_finished(std::vector<sys::SmbEntry> *entries, std::string *error);
    // The packages of the last listing taken, by their path in the folder.
    const std::map<std::string, PackageId> &packages() const
    {
        return taken_packages_;
    }
    void wait();

  private:
    struct Listed
    {
        std::vector<sys::SmbEntry> entries;
        std::string error;
        std::map<std::string, PackageId> packages;
    };
    Listed list(const sys::SmbLogin &login, const std::string &folder) const;

    SmbLister list_;
    ShareHeadReader heads_;
    std::map<std::string, PackageId> taken_packages_;
    LastQuestion<Listed> question_; // last: it ends before what it asks with
};

// Copies (or unpacks) a game into a hidden folder beside its place, then
// moves the game's folder, or its images, out of it into the place: a game
// that stops half way leaves nothing behind. Only one that ORION's own end
// cut short does, that folder: gigabytes on no tab, cleared at the next start.
//
//   GameInstall install(sys::copy_game);
//   install.clear_leftovers(places); // once, as ORION starts
//   install.start(source, "Moon Garden", "/data/homebrew");
//   ...every frame: install.done(), install.total();
//   if (install.take_finished(&result)) ...
class GameInstall
{
  public:
    using Copier = std::function<bool(const sys::GameSource &source, const std::string &into,
                                      sys::CopyProgress *progress, std::string *error)>;
    // Why a game did not go in, for the screen to say in its words.
    enum class Problem : std::uint8_t
    {
        none,
        copy,          // the share or the archive: detail says what it said
        stopped,       // cancel()
        no_game,       // nothing with sce_sys/param.json in it, and no image
        already_there, // detail: the folder or image in the way
        cannot_write,  // detail: where
    };
    struct Result
    {
        bool ok = false;
        Problem problem = Problem::none;
        std::string detail;
        // Where the game is now; an archive may hold several images, each a
        // game of its own.
        std::vector<std::string> installed;
    };

    explicit GameInstall(Copier copy);
    ~GameInstall();
    GameInstall(const GameInstall &) = delete;
    GameInstall &operator=(const GameInstall &) = delete;

    // What installations cut short left at these places (library roots) is
    // removed, on a thread of its own: a game half copied has thousands of
    // files. Before the first start(), and once; an installation started
    // meanwhile waits for it.
    void clear_leftovers(std::vector<std::string> places);
    // True once, when that is through and removed something: its room is free
    // again.
    bool take_cleared()
    {
        return cleared_.exchange(false);
    }

    // False while one is going.
    bool start(sys::GameSource source, std::string name, std::string place);
    // Each step goes to log (on the worker thread): what it did last, if
    // the app ends while it works.
    void set_log(std::function<void(const std::string &line)> log)
    {
        log_ = std::move(log);
    }
    bool running() const
    {
        return running_.load();
    }
    void cancel()
    {
        progress_.cancel = true;
    }
    std::uint64_t done() const
    {
        return progress_.done.load();
    }
    std::uint64_t total() const
    {
        return progress_.total.load();
    }
    // Seconds since it started: with done(), its average speed.
    double seconds() const
    {
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - started_).count();
    }
    // The name of the game going (or gone) in: main thread only.
    const std::string &name() const
    {
        return name_;
    }
    // True once after it ended.
    bool take_finished(Result *result);
    void wait();

  private:
    Result run(const sys::GameSource &source, const std::string &place, const std::string &name);

    Copier copy_;
    std::string name_;
    std::chrono::steady_clock::time_point started_ = std::chrono::steady_clock::now();
    sys::CopyProgress progress_;
    std::function<void(const std::string &line)> log_;
    StackThread worker_; // unpacking runs deep: a stack of its own size
    std::thread sweeper_;
    std::atomic<bool> cleared_{false};
    std::atomic<bool> running_{false};
    std::mutex mutex_;
    bool finished_ = false;
    Result result_;
};

// How an installation ended, in the language in use, for its note and for
// Activity: "Installed Moon Garden", or what went wrong.
std::string install_end_text(const std::string &name, const GameInstall::Result &done);

} // namespace hui::orion
