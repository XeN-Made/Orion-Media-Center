// ORION Media Center - What a program that tests ORION may ask of it.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace hui::orion
{

// A program that tests ORION with a controller's buttons spends most of its
// time on the way to what it tests: the same menus before every test, and the
// waits after a start. The file /data/orion/test-mode.txt, there before ORION
// starts, takes that away. No player has it, and without it ORION does none
// of this. It holds nothing, or a line each of:
//
//   quick               what ORION does by itself after its start (the play
//                       time, the shared drives, RomM, the network drives, the
//                       look for updates, What's new) comes in a tenth of the
//                       time, and the start screen stands still
//   address 127.0.0.2   where ORION looks for the console's own services and
//                       offers its own, in place of 127.0.0.1
//                       (core/own_address.hpp): several consoles on one PC
//
// While it is there, /data/orion/dev-request.txt is read ten times a second,
// and takes one line more, ended by a line break:
//
//   go <place> <token>
//
// ORION is then where the buttons would have led, by the same functions: the
// focus is put on each entry on the way and Cross pressed on it. What is open
// is left first, as with Circle. A question is only opened: a shortcut answers
// none, and does nothing over one, over the keyboard or while a title starts.
// The log says "[HUI] go <place>", or "[HUI] go <place>: could not, <why>".
// The places (names in any case, tabs and entries by their English names):
//
//   library             the library itself, with nothing open over it
//   tab/<name>          a tab by its name or its key ("tab/Emulators")
//   system/<name>       a system's games ("system/SNES", or its libretro name)
//   view/<name>         the tab's view: default, grid, cases or list
//   full-screen/<on>    the full screen view: on or off
//   title/<name>        the focus on a title of the tab that shows
//   delete              Options, Remove..., Delete... of the title in focus
//   remove              Options, Remove..., Remove from home screen...
//   delete-ticked       Options, Delete... of the ticked titles
//   continue            Options, Continue from the last save state
//   settings/<name>     a page of Settings, on its first row ("settings/RomM")
//   scan                Settings, Emulators, Scan for emulators
//   romm-games          Settings, RomM, Browse RomM games
struct TestMode
{
    bool on = false; // the file is there
    bool quick = false;
    std::string address; // empty: the usual one
};

TestMode read_test_mode(std::string_view text);
// <state_dir>/test-mode.txt; off without it.
TestMode load_test_mode(const std::string &state_dir);

// One request of a PC: "<verb> <what> <token>" on a file's first line. What is
// asked for may be of several words (a title's name).
struct DevRequest
{
    std::string verb;
    std::string what;
    std::string token;
    bool ended = false; // its line break is there: nothing of it is still being written
};
std::optional<DevRequest> read_dev_request(std::string_view text);

// The requests in the files a PC can write, each honoured once, by its token.
// A file's last one is remembered in a file of ORION's own: left in place, it
// is not honoured again at every start. Each file has its own memory, or two
// left in place would make each other new again, for ever.
class DevRequests
{
  public:
    struct Source
    {
        std::string file;
        std::string handled; // where the token of its last one is kept
    };
    explicit DevRequests(std::vector<Source> sources);

    // One that is new; none once each has been taken.
    std::optional<DevRequest> take();

  private:
    std::vector<Source> sources_;
    std::vector<std::string> tokens_; // the last one honoured, of each
};

// Where a request sends ORION: nowhere, unless it is a whole line of "go" and
// the switch is on.
std::string wanted_place(const TestMode &mode, const DevRequest &request);

// "tab/Emulators": the kind of place, and which one; "delete": the kind alone.
struct TestPlace
{
    std::string kind;
    std::string name;
};
TestPlace read_test_place(std::string_view text);

// The same name, whatever the case of its letters.
bool same_name(std::string_view a, std::string_view b);

} // namespace hui::orion
