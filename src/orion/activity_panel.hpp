// ORION Media Center - Activity: every install and download running, with its progress.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "orion/fetch_text.hpp"
#include "ui/components/sheet.hpp"

#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace hui::orion
{

enum class ActivityState : unsigned char
{
    running, // a bar, and the detail under it
    waiting, // queued behind the running one
    done,
    failed,
};

// One thing ORION is doing in the background: a game unpacking, a package
// going to the installer, box art, an update; or one waiting its turn, or
// one that ended this session.
struct ActivityJob
{
    std::string text;       // "Installing Moon Garden  ·  1.2 GB of 31.8 GB"
    std::string name;       // of it, what gives way where it is too long: "Moon Garden"
    float progress = -1.0f; // 0..1, or below 0 when the end is not known
    std::string detail;     // under the bar: its speed and time left, or empty
    std::string names;      // of that, what gives way: the games that come next
    ActivityState state = ActivityState::running;
    bool fetch = false; // from a server: the library counts its bytes on a card
};

// "24.3 MB/s  ·  about 26 min left": the average speed since a transfer
// started and the time that leaves at it (no estimate without a total).
// Empty in its first seconds, before there is a speed to tell.
std::string transfer_speed(std::uint64_t done, std::uint64_t total, double seconds);

// A size as people read it: "850 MB", "12.4 GB"; and to the nearest megabyte
// whatever its size: "12 MB". In powers of 1000, as the space on a drive is
// (format_bytes) and as the console counts: a game and the room there is for
// it were told by two measures.
std::string size_text(std::uint64_t bytes);
std::string megabytes(std::uint64_t bytes);

// What ORION is doing in the background, as the screen reads it off its
// services each frame: names and numbers only, so what Activity says of them
// is decided in one place (activity_jobs) and tested with no service running.
struct ActivityNow
{
    // A PS5 game going in from a network drive.
    bool installing = false;
    std::string install_name;
    std::uint64_t install_done = 0;
    std::uint64_t install_total = 0; // 0: not known yet
    double install_seconds = 0.0;    // since it started
    // A package going to the console's installer.
    bool sending = false;
    std::string package_name;
    std::uint64_t package_sent = 0;
    std::uint64_t package_size = 0;
    bool package_read = false;   // whole: the rest is the console's
    std::string package_trouble; // why its drive does not give more of it
    // An installed app the system is asked to take away.
    bool uninstalling = false;
    std::string uninstall_name;
    // Games that are folders, being deleted: their names, in turn.
    std::vector<std::string> deleting;
    // A game coming from RomM or from a network drive, or a save of one.
    bool fetching = false;
    Fetch fetch = Fetch::romm_game;
    std::string fetch_name; // the game's
    std::uint64_t fetched = 0;
    // An ORION update: its ZIP comes, then it is checked and unpacked.
    bool updating = false;
    bool unpacking = false;
    std::string update_version;
    std::uint64_t update_done = 0;
    std::uint64_t update_size = 0; // 0: GitHub did not say
    // Box art: the games done of those the run looks at, and the names of
    // the next few (the first is the one looked for now).
    bool art = false;
    int art_done = 0;
    int art_jobs = 0;
    std::vector<std::string> art_waiting;
    // Box art comes along to another folder (orion/art_move.hpp).
    bool moving_art = false;
    int art_moved = 0;
    int art_to_move = 0; // 0: being counted
    // RomM's games being listed.
    bool romm_listing = false;
    int romm_games = 0;
    int romm_total = 0;                        // 0: RomM has not said yet
    bool scanning = false;                     // emulators and their games are looked for
    bool backgrounds = false;                  // game backgrounds are copied
    bool pictures = false;                     // HD pictures are copied
    std::vector<std::string> apps_waiting;     // to be uninstalled: their names, in turn
    std::vector<std::string> packages_waiting; // their paths, in turn
    std::vector<std::string> romm_waiting;     // their names, in turn
    // What ended, the latest first: read during the call, not kept.
    std::span<const ActivityJob> finished;
};

// How far box art is on its way to another folder: Settings says it as well.
std::string moving_art_text(int done, int total);

// The jobs Activity lists for it, the most wanted first: what runs, then
// what waits its turn, then what ended. The status line shows the first.
std::vector<ActivityJob> activity_jobs(const ActivityNow &now);

// A sheet in the middle of the screen with every job, a bar under each, the
// way the console's Downloads lists them: the running ones, then the ones
// waiting, then the ones finished, whole: the reason one failed stands at the
// end. Up and down scroll a list longer than the sheet; Square asks for the
// finished ones to be cleared.
// L3 opens it from anywhere in ORION; Circle (or L3 again) closes it. The
// screen hands it the jobs each frame.
//
//   orion::ActivityPanel activity;
//   activity.set_theme(theme, reduced_motion);
//   activity.set_jobs(jobs());          // every frame
//   if (input.is_pressed(Action::l3)) activity.open(feedback);
//   if (activity.handle(input, feedback)) activity.close(feedback);
//   if (activity.take_clear()) finished.clear();
//   activity.update(dt);
//   activity.draw(canvas);              // over everything but dialogs
class ActivityPanel
{
  public:
    ActivityPanel();
    void set_theme(const ui::Theme &theme, bool reduced_motion);
    void set_jobs(std::vector<ActivityJob> jobs)
    {
        jobs_ = std::move(jobs);
    }
    void open(ui::Feedback &feedback);
    void close(ui::Feedback &feedback);
    bool is_open() const
    {
        return sheet_.is_open();
    }
    bool visible() const
    {
        return sheet_.visible();
    }
    // True when it asked to close (Circle, or L3 again).
    bool handle(const InputFrame &input, ui::Feedback &feedback);
    // True once after Square asked for the finished jobs to go.
    bool take_clear()
    {
        return std::exchange(clear_asked_, false);
    }
    int first_shown() const
    {
        return first_;
    }
    void update(float dt);
    void draw(ui::Canvas &canvas) const;

  private:
    void draw_content(ui::Canvas &canvas, const gfx::Rect &area) const;
    bool has_finished() const;
    float row_height(std::size_t row) const;
    // The last first row that still fills the sheet: scrolling stops there.
    int last_first() const;

    ui::Sheet sheet_;
    std::vector<ActivityJob> jobs_;
    ui::Pulse pulse_;
    float clock_ = 0.0f;
    // The room for rows, known once the sheet has laid out: kept as it draws.
    mutable float rows_height_ = 600.0f;
    mutable std::vector<int> row_lines_; // how many lines each row's text takes
    int first_ = 0;                      // the row at the top
    bool clear_asked_ = false;
    bool reduced_motion_ = false;
};

} // namespace hui::orion
