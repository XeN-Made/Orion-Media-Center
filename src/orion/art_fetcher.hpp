// ORION Media Center - ORION's box art downloader: covers, whole sleeves, discs and cartridges.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "library/icon.hpp"
#include "orion/art_sources.hpp"

#include <atomic>
#include <cstddef>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace hui::orion
{

// One game that has no picture yet.
struct ArtJob
{
    std::string id;       // the Title's id ("rom-...")
    std::string system;   // "Nintendo - Nintendo DS": the thumbnail set's folder
    std::string rom_file; // "3055 - Chrono Trigger (U)(XenoPhobia).nds"
    std::string target;   // where the PNG goes: <state>/art/<system>/<rom stem>.png
    std::string name;     // as the library shows it: what a Switch game is matched by, and
                          // any game its file's name does not find
    std::string serial;   // GameTDB's ID, where the emulator knows it ("ALZE01")
    // Asked before the other sources (with these headers): a RomM game's
    // own cover on its server. Empty for none.
    std::string first_url;
    std::vector<std::string> first_headers;
    // Where its case's full cover goes (back, spine and front: GameTDB's, or
    // XboxUnity's whole sleeve), when one is wanted; empty for none. With
    // full_only it has its box art already: only the full cover is asked.
    std::string full_target;
    bool full_only = false;
    // The box art it has (a file), for a source that keeps a back and a
    // spine apart from the front: the full cover is put together with it.
    std::string front_file;
    // Where the picture of its disc or cartridge goes (for the opened case),
    // when one is wanted; empty for none. With full_only and no full_target,
    // only that is asked.
    std::string medium_target;
    // A console title of the PS5's own, not a game for an emulator: system
    // is "ps4" or "ps5", it has no file, and only the art server knows it.
    bool console = false;
};

// The art server ORION asks for the case backs no free source has (PSP,
// PS4 and PS5 games; tools/art-server): the address in
// <state_dir>/art-server.txt when there is one (a server of the player's
// own, or one being tried), else the one built in. Empty for none: nothing
// is asked. "https://art.example.org", no slash at its end.
std::string art_server_address(const std::string &state_dir);

enum class ArtKind : std::uint8_t
{
    front,  // box art (ArtJob::target)
    full,   // a case's full cover (ArtJob::full_target)
    medium, // a disc or cartridge (ArtJob::medium_target)
};

struct ArtFound
{
    std::string id;
    std::string path;
    ArtKind kind = ArtKind::front;
};

// Downloads box art on a thread of its own, so the library keeps moving while
// it works. A game is asked of one place after another until one has it: the
// server it came from (RomM), XboxUnity and GameTDB by its ID, libretro's
// thumbnails by its file name (one list a system, library/art_match.hpp; from
// its server, or from the repositories that is filled from), the art server,
// and SteamGridDB with the player's key. Pictures are written where
// library::attach_rom_art looks first, so the next start finds them without
// the network.
//
//   ArtFetcher art(http_get);
//   art.start(jobs, "/data/orion/art.txt");
//   ...every frame:
//   for (const ArtFound &found : art.take_found()) show(found.id, found.path);
//   if (art.take_finished()) report(art.progress());
class ArtFetcher
{
  public:
    static constexpr const char *kBase = "https://thumbnails.libretro.com";

    struct Progress
    {
        int total = 0;     // games box art is asked for
        int jobs = 0;      // every game the run looks at: those, and the ones
                           // asked only a full cover or a disc's picture
        int done = 0;      // of jobs: looked for, found or not
        int found = 0;     // downloaded
        int missing = 0;   // no place has one, or none just now
        int failed = 0;    // some place could not say, or the console said no
        int full = 0;      // full covers downloaded (not counted in found)
        bool over = false; // a picture could not be kept, and no other would
                           // be: the run ended there
        std::string error; // the first failure, for the report
    };

    explicit ArtFetcher(HttpGet get);
    ~ArtFetcher();
    ArtFetcher(const ArtFetcher &) = delete;
    ArtFetcher &operator=(const ArtFetcher &) = delete;

    // SteamGridDB, asked for a game no other source has a picture for; an
    // empty key leaves it out. Takes effect at the next start.
    // square asks for its square covers instead of the portrait ones.
    void set_grid_source(std::string key, HttpGetWith get, bool square = false)
    {
        grid_key_ = std::move(key);
        grid_get_ = std::move(get);
        grid_square_ = square;
    }
    // The art server (art_server_address); empty leaves it out. Takes
    // effect at the next start.
    void set_art_server(std::string address)
    {
        art_server_ = std::move(address);
    }
    // The folder the pictures go into, made with the first of them. Missing
    // later in a run, its drive was pulled out: nothing is made in the empty
    // slot. Takes effect at the next start.
    void set_folder(std::string folder)
    {
        folder_ = std::move(folder);
    }
    // False while a run is going (the jobs are not taken). log_path, when
    // not empty, gets a line per game.
    bool start(std::vector<ArtJob> jobs, std::string log_path);
    bool running() const
    {
        return running_.load();
    }
    Progress progress() const;
    // The run's games not looked for yet, as the library names them: the
    // first is the one being looked for now. At most `most` of them.
    std::vector<std::string> waiting(std::size_t most) const;
    // Pictures written since the last call.
    std::vector<ArtFound> take_found();
    // True once after a run ended.
    bool take_finished();
    // The ids no place has a picture for (missing, not failed): not worth
    // asking again on every start (orion/tried_list.hpp).
    std::vector<std::string> take_missing();
    // The same for full covers.
    std::vector<std::string> take_missing_full();
    // The same for the pictures of discs and cartridges.
    std::vector<std::string> take_missing_medium();
    // Stops after the request in flight; waits for the thread.
    void cancel();
    // Stops after the request in flight, without waiting (a RomM game
    // downloading comes first: the screen must not stall for it).
    void stop()
    {
        cancel_ = true;
    }
    // Waits for the run to end (tests).
    void wait();

  private:
    class Run; // what the thread does, and knows while it does it
    void run(std::vector<ArtJob> jobs, std::string log_path);

    HttpGet get_;
    std::string folder_;
    std::string art_server_;
    std::string grid_key_; // SteamGridDB: the player's key, and how to ask it
    HttpGetWith grid_get_;
    bool grid_square_ = false;
    std::thread worker_;
    std::atomic<bool> running_{false};
    std::atomic<bool> cancel_{false};
    mutable std::mutex mutex_;
    Progress progress_;
    std::vector<std::string> names_; // the run's games, in its order
    std::vector<ArtFound> found_;
    std::vector<std::string> missing_;
    std::vector<std::string> missing_full_;
    std::vector<std::string> missing_medium_;
    bool finished_ = false;
};

// Of XboxUnity's covers for a title (CoverInfo.php's JSON), the one to use:
// an official one first, then the best rated. Empty when there is none.
std::string pick_xboxunity_cover(std::string_view json);
// The front of a case's sleeve (XboxUnity's are back, spine and front side
// by side): its right part, as wide as a case is for its height. A picture
// that is not wider than tall is the front already.
bool front_of_sleeve(const library::Image &sleeve, library::Image *front);

// Creates a folder and its parents; true when it exists afterwards.
bool make_directories(const std::string &path);

} // namespace hui::orion
