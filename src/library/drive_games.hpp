// ORION Media Center - Games on drives: one entry for a game, at the slot its drive is at.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "library/library.hpp"

#include <cstddef>
#include <functional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace hui::library
{

struct EmulatorGames; // library/emulators.hpp

// The same drive is mounted at another slot (/mnt/usb0, /mnt/usb1, /mnt/ext0)
// from one start to the next, and a playlist made at each lists its games
// once per slot. These are the games listed from drives so far, each known by
// its path without the slot and, inside an archive, by the file in it.
//
//   for (const std::size_t place : drives.of_file(game))
//       ... // move_to_slot, when game's file is there and that one's is not
//   if (!drives.lists(game, alone))
//       drives.add(game, place); // a new one, which the caller keeps at place
class DriveGames
{
  public:
    // root: where the console mounts its drives. A test has a folder of its own.
    explicit DriveGames(std::string root = "/mnt");
    // One that is not on a drive is left out: it is where it is.
    void add(const Title &game, std::size_t place);
    // Whether a game is listed already. One playlist may list an archive whole
    // and another the game in it: that is one game, unless there are more in
    // the archive. alone: the playlist this game is from names no other of its
    // archive's games.
    bool lists(const Title &game, bool alone) const;
    // The places of all that is listed of a game's file: every game of an
    // archive, and the archive as a whole.
    std::vector<std::size_t> of_file(const Title &game) const;

  private:
    std::string root_;
    std::unordered_set<std::string> games_; // by path and file in the archive
    std::unordered_map<std::string, std::vector<std::size_t>> files_; // by path
};

// The path a file or a folder on a drive has at each of the console's other
// slots: where to look for it when its drive is not at this one. None for one
// that is not on a drive.
std::vector<std::string> at_other_slots(const std::string &path, const std::string &root = "/mnt");

// A game whose drive is at another slot now, where its file has this path, or
// one that starts from another file of its folder (image_beside). It stays the
// game of the archive that it was.
void move_to_slot(Title *game, const std::string &path);

// Whether a folder is there. The console keeps an empty folder for a slot that
// no drive is at: a slot's own folder is there once something is in it.
bool folder_is_there(const std::string &path, const std::string &root = "/mnt");

// Where to look for the games of a folder the player added: in it, while it is
// there. Otherwise its drive may be at any other slot, so in the folder of that
// path at each slot that has one, but for those the player added too (others):
// they are looked through for themselves. The folder itself when no slot has it.
std::vector<std::string> folder_places(const std::string &folder,
                                       const std::vector<std::string> &others,
                                       const std::string &root = "/mnt");

// Where a folder is that a drive of one kind holds: "/mnt/usb0/ORION/art" is on
// the USB drive, whichever port that is in, and not on the extended storage. At
// its own slot, else at the first other one of the kind that has the folder.
// While none has it, where to make it: on the drive at its own slot, else on the
// first of the kind. has_drive: whether a drive is at a slot that is empty,
// which cannot be told from in here (asked only while no slot has the folder).
// The folder itself while no such drive is there, and when it is on none.
std::string drive_folder(const std::string &folder,
                         const std::function<bool(const std::string &)> &has_drive,
                         const std::string &root = "/mnt");

// What tells a file or a folder from any other: its path, on a drive in small
// letters. A drive's file system ignores capitals: what is in PSX/ there is
// found in psx/ too.
std::string path_key(const std::string &path, const std::string &root = "/mnt");

// RetroArch's list names a drive's folder as the drive does (PSX), and an
// emulator that looks for its games by itself names it as it asked for it
// (psx): each game in it was listed twice. The first title of a file stays in
// games->roms and the others go to games->doubles. Returns how many did.
int take_doubles(EmulatorGames *games, const std::string &root = "/mnt");

// The games an emulator's list names at a slot, in a folder that is there, and
// that are not in it but at another slot. Two things look like that. Another
// drive may be at the slot than when they were listed: they are on their own,
// and start from where that is. Or they were deleted, and the drive at the other
// slot is a copy of this one: a backup must not bring them back. It is a copy
// when it has as many of the games that are still at the slot as of these. One
// that was listed at no slot (a folder of its emulator's) was deleted.
//
//   swapped.there(path);                  // a game that is where its list says
//   swapped.elsewhere(path, game, alone); // one listed at path, found elsewhere
//   ... = swapped.take(has);              // once every list was read
class SwappedDrives
{
  public:
    struct Game
    {
        Title title;       // its file where it is now, its ID from where it was listed
        bool alone = true; // as for DriveGames::lists
    };
    explicit SwappedDrives(std::string root = "/mnt");
    void there(const std::string &path);
    void elsewhere(const std::string &path, Title title, bool alone);
    // Those that are on a drive of their own, in the order they came. has:
    // whether a file is there, which is asked only when a game is elsewhere.
    std::vector<Game> take(const std::function<bool(const std::string &)> &has);

  private:
    struct Listed
    {
        std::string slot; // where the list has it
        std::string now;  // where it is
        Game game;
    };
    std::string root_;
    std::unordered_map<std::string, std::vector<std::string>> there_; // by slot, less the slot
    std::unordered_set<std::string> ids_; // of the games elsewhere: two lists may name one
    std::vector<Listed> elsewhere_;
};

// What the player has of games, by ID (orion/title_records.hpp reads it).
struct TitleRecords
{
    std::unordered_set<std::string> kept;   // theirs: a star, a name, a tab, a picture
    std::unordered_set<std::string> hidden; // of those, the ones on the Hidden tab
    std::unordered_set<std::string> played; // in the play records
};

// A game's ID is made from the path it is listed by, and a folder an emulator
// looks through by itself is listed from the slot its drive is at. So at
// another port its games were other titles, with no star, no name and on no
// tab of the player's. A game they have nothing of by its own ID is the title
// it was at another slot, when they have something of that one. Not when a
// listed game is that title already: two drives may hold the same folders.
//
// The other titles of its file (games->doubles) are the game as well: it has
// what the player has of them. But they may have hidden one of the two, being
// there twice, and the one they see is the one that stays, as it is. So are
// those that a disc's tracks had (take_tracks), but for the file: that is the
// sheet's.
//
// games->known_as is then what else each game is known as.
void keep_titles(EmulatorGames *games, const TitleRecords &records,
                 const std::string &root = "/mnt");

} // namespace hui::library
