// ORION Media Center - Emulated systems: the emulators' games as library entries.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "library/game_names.hpp"
#include "library/game_set.hpp"
#include "library/library.hpp"

#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace hui::library
{

class SwappedDrives; // library/drive_games.hpp

// The RetroArch port keeps cores in <root>/cores (with their .info files)
// and content in <root>/content/<database name>/. It takes a game the way
// its own ES-DE starts one: `-L /app0/cores/<core> /app0/content/<system>/<file>`,
// /app0 being its folder as it sees it. A title is taken for RetroArch when
// its name says so and its folder has cores.
bool is_retroarch(const Title &title);

// Reads the cores and the content of a RetroArch folder. ROMs become Titles
// (system, rom and launcher set; see Title), sorted by name within each
// system, and are appended to *roms. Folders that hold no file a core takes
// are left out of the systems.
Emulator scan_retroarch(const Title &retroarch, std::vector<Title> *roms);

// The emulators ORION knows. Each is found by its title's name, by a file or a
// folder only it has, or by the title ID of its releases where the name speaks
// of an emulator too (a game may have the same ID). It brings its own folders,
// which are looked in when they exist:
//
//   retroarch  RetroArch: <root>/content/<system>/, any system a core plays.
//              Starts a game through args.txt and test-run.txt (below).
//   porpoise   Porpoise (DolphinPS5): GameCube and Wii discs in
//              <root>/porpoise/games (/app0/porpoise/games to it),
//              /data/porpoise/games, /data/games, /data/roms, /data/iso.
//              Starts a game from its command line, as its own home-screen
//              tiles do: <title id> --rom <disc> [--exit-after-game].
//   ps5sx2     PS5SX2: PS2 discs in /data/PCSX2/games, /data/PCSX2 and a
//              drive's PS2/, PCSX2/games/ or PS5SX2/games/. Starts a game through the
//              note its disc helper leaves it (start_note, below).
//   psswanstation  PSwanStation: PS1 discs in <root>/games (and the folders in
//              it) and, with its "USB drives" setting on, a psx, ps1 or
//              playstation folder at the top of a drive. Covers from its
//              covers/ (in its folder or kSwanData) by the game's file name.
//   eden       ProsperoEden: Switch games in the folder its settings name
//              (kEdenData/config/prosperoeden.json, "game_files") and its
//              roms/. Covers from its covers/, matched by title.
//              Both start a game as Porpoise does: --rom, --exit-after-game.
//   mariachii  Mariachii: Switch 2 games in kMariachiiData/roms and a drive's
//              mariachii/roms/: a .nup or .nro, or an unpacked game's folder
//              (exefs/main in it); a folder in one of those is one game.
//              Covers: cover.* or icon.* in a game's folder, or its covers/ by
//              the game's title ID or name. Starts a game through a note
//              (start_note, below).
//   eglantine  EglantinePS5: Switch 2 and Switch games, in kEglantineData/roms
//              and the roms folder of the one its settings name. It is made
//              from ProsperoEden: the same settings, covers and command line.
//   ecam       PS5-ECAM: Wii U (Cemu), 3DS (Azahar), DS (melonDS) and Switch
//              (Eden) games: the list it keeps (read_ecam_library), then its
//              sides' folders (ps5cemu.json). Starts a game from its command
//              line as Porpoise does (porpoise_arguments): its own tiles'.
//   ps5x360    PS5X360: Xbox 360 games in <root>/assets/roms, /data/xbox360
//              and a drive's xbox360/: .iso discs, and folders holding an
//              extracted game's default.xex. Covers: cover.png or .jpg in a
//              game's folder, or a picture named as the disc beside it.
//              Starts the game given on its command line (game_arguments).
//   ps5sx3     PS5SX3 (RPCS3): PS3 games, each a disc's folder (PS3_GAME in
//              it, named by its PARAM.SFO) or an .iso: the list it keeps
//              (<data>/config/games.yml), <data>/games and iso, the PS3ISO,
//              GAMES and PS3 folders of /data and of each drive, and those its
//              settings name (config/disc-game-folders.txt). <data> is
//              EmulatorApp::data. Told from the other RPCS3 port of the same
//              title ID by its name or its PS5SX3Helper.elf. Starts a game
//              that is in one of those folders through the note its disc
//              helper leaves it (start_note, below); with any other it opens
//              on its shelf, where the game is chosen.
struct KnownEmulator
{
    const char *key;   // what the prefs name it by
    const char *name;  // as Settings shows it
    const char *plays; // "GameCube, Wii"
};
std::span<const KnownEmulator> known_emulators();
// Which of them an installed title is ("porpoise"), or empty.
std::string emulator_key(const Title &title);

// A folder of games the player added for one emulator: a system's folder or
// a folder of them, the system given or worked out (see scan_rom_folder).
struct GameFolder
{
    std::string path;
    std::string system;   // empty: worked out
    std::string emulator; // a key above; empty is RetroArch
};

// Everything at once: finds the emulators among titles, reads their own
// folders and the player's, and appends their games to *roms. What
// start-up and Settings' Scan for emulators both run. drives: where the
// console mounts its drives (library/drive_games.hpp). A folder of the
// player's that is not where it was added is looked for at the other slots;
// its games are listed as from the slot it was added at, which is what they
// are known by, and follow_drives has them start from where they are.
Emulator scan_emulators(const std::vector<Title> &titles, const std::vector<GameFolder> &folders,
                        std::vector<Title> *roms, const std::string &drives = "/mnt");
// The covers the emulators downloaded themselves, in high quality, for games
// without a picture yet (so ORION need not download one): PS5SX2's
// <pcsx2_dir>/covers/<serial>.jpg (or .png), the serial from its own cache
// of the games it has seen (<pcsx2_dir>/chd-serials.txt: path, size, time,
// serial), and Porpoise's <porpoise_dir>/covers/<disc ID>.png for GameCube
// and Wii discs, the ID from the disc itself. Returns how many games got one.
// cache_file (empty: none) keeps each GameCube and Wii disc's ID by its
// path, so that a start reads a disc's header once, not every time: on a
// USB drive each read is tens of milliseconds, seconds for a shelf of them.
int attach_emulator_covers(std::vector<Title> &roms, const std::string &pcsx2_dir,
                           const std::string &porpoise_dir, const std::string &cache_file = "");

// A game kept on a server (orion/romm.hpp), listed with the others before
// it is on the console: its system's folder name on the server ("gba"),
// where its file goes once downloaded, and where it comes from.
struct RemoteGame
{
    std::string system_folder;
    std::string name;
    std::string path;   // the file on the console, there or not yet
    std::string remote; // its address on the server
    std::string icon;   // a cover already here, used when no emulator has art; or empty
    std::string cover;  // its cover on the server, or empty
    // Any file in a system's folder (a network drive's): listed only when a
    // core of its system takes it, as a local folder's are. A server's own
    // list (RomM) names only games.
    bool filtered = false;
};

// What a search for the emulators and their games found, not yet part of a
// library: find_emulator_games makes it, take_emulator_games puts it in.
struct EmulatorGames
{
    Emulator emulator;
    std::vector<Title> roms;
    // The other titles of files that are listed twice, by the ID of the one in
    // roms (take_doubles, library/drive_games.hpp), and those that a disc's
    // tracks were, by the ID of its sheet's (take_tracks).
    std::unordered_map<std::string, std::vector<Title>> doubles{};
    // Whether every version of a game is a title of its own.
    bool every_version = false;
    // What else the games are known as: such an ID, and the game's own. Whoever
    // knows what the player has of the games has it filled in (keep_titles,
    // library/drive_games.hpp).
    std::unordered_map<std::string, std::string> known_as{};
};
// How many games each tab and each emulator has, from the roms. A system with
// none has no tab.
void count_games(EmulatorGames *games);

// A disc kept as a sheet and its tracks is listed as its sheet alone
// (library/game_files.hpp). A folder of RetroArch's and a network drive have
// each of the files as a game: thirty tiles for a disc of thirty tracks, and
// of an image and its sheet the image was the one shown and started, a disc
// without its music. An image stays one where something that starts it takes
// no such sheet. The titles that go are the sheet's doubles from then on.
// Returns how many went.
int take_tracks(EmulatorGames *games);

// The search, which is everything slow: scan_emulators runs over titles
// (games an earlier search found among them are passed over), and box art
// is attached (attach_rom_art, art_dir). A disc's tracks are no games of
// their own (take_tracks). Unless every_version, a game RetroArch plays shows
// once (keep_best_versions). A game on a drive that was
// moved to another slot starts from there (follow_drives), and a file on a
// drive is one game (take_doubles). step, when given,
// hears each stage as it begins (the start-up's breadcrumbs). It reads the
// drives and changes nothing but what it returns: a thread of its own may run
// it over a copy of a library's titles while the library is in use
// (library/rescan.hpp).
EmulatorGames find_emulator_games(const std::vector<Title> &titles,
                                  const std::vector<GameFolder> &folders,
                                  const std::string &art_dir, bool every_version = false,
                                  const std::function<void(const char *)> &step = {},
                                  const std::vector<RemoteGame> &remote = {},
                                  bool remote_missing_only = true,
                                  const std::string &drives = "/mnt");
// What was found into a library, which is quick: the games an earlier search
// found leave library.titles, these join, and the emulators become these.
// Returns how many games there are.
int take_emulator_games(Library &library, EmulatorGames found);
// The two in a row, for a library nothing else uses meanwhile (start-up, the
// PC preview): the library's emulators and their games, (re)made.
int add_emulator_games(Library &library, const std::vector<GameFolder> &folders,
                       const std::string &art_dir, bool every_version = false,
                       const std::function<void(const char *)> &step = {},
                       const std::vector<RemoteGame> &remote = {}, bool remote_missing_only = true);
// Server games onto the systems their folders name (a system ORION does not
// know, or a game already listed from the same file, is left out). With
// missing_only, so is one the console has already: a file of the same name,
// or a game of the same name, on the same system. Of a disc in several files
// its sheet and the image of that name join, for take_tracks, and no other
// track. They play in RetroArch. Returns how many joined.
int add_remote_games(Emulator &emulator, const std::vector<RemoteGame> &games,
                     std::vector<Title> *roms, bool missing_only = true);
// Of the files on a server or a network drive, the sheet that each track of a
// disc goes with: its place among them, or -1. By their names alone: a sheet
// there has not been read.
std::vector<int> sheets_among(const Emulator &emulator, const std::vector<RemoteGame> &games);
// Games just downloaded (their files here now) into a library already
// scanned, without scanning it again: each one it does not list yet joins
// its system as the console's own, with the art found for it. Returns how
// many joined.
int add_downloaded_games(Library &library, const std::vector<RemoteGame> &games,
                         const std::string &art_dir);

// The games on the console, for telling whether a server's game is one of
// them: the same file name, or the same name, on the same system. A game that
// is a folder on the server is <name>.m3u here (or <name>.zip, from an older
// ORION); the console may have the folder.
// deleted: the IDs of games that are listed until the next scan and are gone.
class OwnedGames
{
  public:
    explicit OwnedGames(const std::vector<Title> &roms,
                        const std::unordered_set<std::string> &deleted = {});
    bool has(const std::string &system, const std::string &path, const std::string &name) const;

  private:
    std::unordered_set<std::string> keys_;
};
// RetroArch's playlists and PS5-ECAM's list keep the path a game had when it
// was listed, and a drive may be at another slot by now. Each game whose
// folder is not there is looked for at the other slots; one that is found
// starts from there and is the same title as before. When that file is listed
// from there too (a scan of its folder found it), the game was listed twice:
// the title from the old slot leaves. A game at no slot stays: its drive may
// be plugged in later. Returns how many left. doubles: titles that are listed
// besides (EmulatorGames::doubles).
int follow_drives(std::vector<Title> &roms, const std::string &drives = "/mnt",
                  const std::unordered_map<std::string, std::vector<Title>> &doubles = {});
// RetroArch's path to a game inside an archive is the archive's, a '#' and the
// file in it: "Set.zip#Moss.gba". Returns the place of that '#', npos for the
// path of a plain file. As in RetroArch, only a '#' right after an archive's
// extension is one: a file or a folder may have others in its name ("Paper
// Kite #2.gba").
std::size_t archive_end(std::string_view path);
// The end of such a path from that '#' on ("#Moss.gba"): which of the
// archive's games it is. Empty for a plain file and for an archive as a whole.
std::string_view archive_member(std::string_view path);
// Whether title is another game in the archive game is in. An archive is one
// file: deleting a game in it deletes the others. The archive as a whole (a
// folder's scan lists it beside its games) is no game in it, nor is the same
// game listed twice.
bool is_archive_mate(const Title &title, const Title &game);
// One of RetroArch's playlists (<root>/playlists/<name>, JSON): every game it
// has scanned, wherever the files are (/mnt/usb0/roms/snes), so ORION lists
// what RetroArch lists without being told the folder. The system comes from
// the playlist's name (snes.lpl, or the database's "Nintendo - Super Nintendo
// Entertainment System.lpl"), else the entry's database or core, else the
// playlist's default core. Paths are as RetroArch sees them (/app0 is its
// folder); the folder it scanned joins its app's folders. Returns how many
// games were added (ones already listed are not). drives: where the console
// mounts its drives (library/drive_games.hpp). swapped, when given, is told
// where the playlist's games are, and has those that are not in their folder
// but at another slot: they are not added here.
int read_retroarch_playlist(Emulator &emulator, std::string_view text, const std::string &name,
                            std::vector<Title> *roms, const std::string &drives = "/mnt",
                            SwappedDrives *swapped = nullptr);
// PS5-ECAM's data folder: its library.json, settings and covers.
inline constexpr const char *kEcamData = "/data/ps5cemu";
// The data folders of others, beside their install folders.
inline constexpr const char *kSwanData = "/data/psswanstation";
inline constexpr const char *kSwanPs5Data = "/data/SwanStationPS5";
inline constexpr const char *kEdenData = "/data/prosperoeden";
inline constexpr const char *kEglantineData = "/data/eglantineps5";
inline constexpr const char *kMariachiiData = "/data/mariachii";
// ProsperoEden keeps a game's cover as <data>/covers/<hash>.tga beside a
// .name file holding its title: the covers by their titles, folded (art_key).
std::unordered_map<std::string, std::string> eden_covers(const std::string &data);

// The folders of a list that exist, each real folder once: an exFAT drive
// ignores case, so /mnt/usb0/ps1 and /mnt/usb0/PS1 are one folder there. They
// are told apart by the file system's own identity (device and inode), so on a
// drive that keeps case both stay. It saves looking through a folder twice and
// no more: should a drive number the two names apart, take_doubles
// (library/drive_games.hpp) still has each game once.
std::vector<std::string> distinct_folders(const std::vector<std::string> &folders);

// The games PS5-ECAM has listed itself (<data_dir>/library.json: a list per
// side, "wiiu", "3ds", "ds", "switch", of each game's name, file, title ID
// and GameTDB ID), with the covers it downloaded (<data_dir>/covers: the box
// at boxart/<side>/<game ID>.tga, else the game's icon). A game another
// emulator listed first gets the cover when it has none. Returns how many
// games were added. drives and swapped are as for a playlist.
int read_ecam_library(Emulator &emulator, std::string_view text, const std::string &data_dir,
                      std::vector<Title> *roms, const std::string &drives = "/mnt",
                      SwappedDrives *swapped = nullptr);
// A way to play a game here: an installed emulator (and for RetroArch, one
// of its cores) and the game's file as that emulator sees it.
struct Player
{
    std::string key;   // "retroarch:snes9x_libretro.so", "porpoise", "ps5sx2"
    std::string label; // "RetroArch · Snes9x"
    const EmulatorApp *app = nullptr;
    std::string core; // RetroArch's core file; empty for the others
    std::string rom;  // the file, as app sees it
};
// Every way this game can be played: each RetroArch core for its system,
// Porpoise for a GameCube or Wii disc, PS5SX2 for a PS2 disc. In that order.
// Of a game that is a folder on its server (Title::set) each is given the file
// it takes.
std::vector<Player> players_for(const Emulator &emulator, const Title &game);
// The app a game starts in when the player chose none: the one that found it.
// What comes from a server or a network drive is RetroArch's, whatever its
// system: where RetroArch is not there, or has no core for that system, it is
// the first of the emulators that play it. Null where there is none.
const EmulatorApp *usual_app(const Emulator &emulator, const Title &game);
// How it starts there, core being the one RetroArch plays its system with.
Player usual_player(const Emulator &emulator, const Title &game, const std::string &core);
// One of the player's folders, for its emulator when that one is installed.
// Returns how many games were added.
int scan_game_folder(Emulator &emulator, const GameFolder &folder, std::vector<Title> *roms);

// A GameCube or Wii disc's header: plain (.iso, .gcm), inside a WIA or RVZ
// file, or the kind a GCZ or WBFS file says. head is the file's first
// kilobyte. Empty id and title when the format keeps them elsewhere.
struct Disc
{
    std::string id;     // "GATP51"
    std::string title;  // "ATV: Quad Power Racing 2"
    std::string system; // "Nintendo - GameCube" or "Nintendo - Wii"
};
bool read_nintendo_disc(std::string_view head, Disc *disc);

// A PlayStation disc's serial ("SCUS-94163"), read from the disc image: its
// SYSTEM.CNF names the game's program by it. Takes a raw image (.bin, .img,
// .iso, with 2048 or 2352 bytes a sector), a .cue (its first FILE) and a
// .pbp (the serial is in its header). Empty for anything else (a .chd is
// compressed) and for a disc that says none.
std::string read_ps1_serial(const std::string &file);
// The serial in a line of SYSTEM.CNF ("BOOT = cdrom:\\SCUS_941.63;1"), or
// in a .pbp's header ("SCUS94163"): four letters, five digits, as
// "SCUS-94163". Empty when the text has none.
std::string ps1_serial_in(std::string_view text);
// A PS3 game's serial ("BLUS30001"), read from its disc image: the PARAM.SFO
// in the image's PS3_GAME folder. Empty for anything but an .iso, and for one
// of another console. (A disc's folder has the file itself: read_param_sfo.)
std::string read_ps3_serial(const std::string &file);
// A DS or 3DS game's four-character code ("AQBE"), read from its file: a
// .nds keeps it in its header, and so does one in a .zip (its first file);
// a 3DS card image (.3ds, .cci) or program (.cxi) in its product code
// ("CTR-P-AQBE"). Empty for anything else (a .cia, a .7z) and for a file
// that says none.
std::string read_handheld_code(const std::string &file);
// A Wii U game's ID ("AQBE01": its code and its publisher's), read from the
// meta/meta.xml beside the code folder its .rpx is in. Empty for anything
// else: an installed title (title.tmd) and a .wua, .wud or .wux keep it
// encrypted or packed.
std::string read_wiiu_id(const std::string &file);

// The command line Porpoise starts a disc with (one argument a line, the
// launch helper's request format after the title ID). PS5-ECAM takes the
// same.
std::string porpoise_arguments(const std::string &title_id, const std::string &disc,
                               bool exit_after_game);
// PS5X360's: the game is its first argument, with no title ID before it as
// Porpoise's has (PS5X360 takes its first argument for the game and opens its
// list when that is no file).
std::string game_arguments(const std::string &game);
// An Xbox 360 game's title ID ("454107D9", what XboxUnity knows its covers
// by), from its default.xex: the file itself, or the one on a disc image
// (read through the disc's file system). Empty when it cannot be read.
std::string xbox360_title_id(const std::string &path);
// The title ID in the start of an Xbox 360 executable (its XEX2 header's
// execution info), or empty.
std::string xex_title_id(std::string_view head);
// A digital Xbox 360 game: a Games on Demand or Arcade package (STFS,
// "LIVE", "PIRS" or "CON "), kept as <title ID>/00007000/<file> or
// <title ID>/000D0000/<file>. From its first kStfsHead bytes: its title ID
// and its name. False for anything else.
constexpr std::size_t kStfsHead = 0x1711;
bool stfs_package(std::string_view head, std::string *title_id, std::string *name);
// What a game's cover is looked up by: its serial (GameTDB's ID), or for an
// Xbox 360 game its title ID, read from the game only now (a disc read is
// left out of every scan: only games without a cover need it).
std::string cover_id(const Title &game);
// The name a game's box art is kept by: its file's name without the
// extension, or, for a file many games are called (a Wii U game's title.tmd,
// an extracted Xbox 360 game's default.xex, a disc called game.iso or
// disc.gdi, a PSP game's EBOOT.PBP), its folder's name.
std::string art_stem(std::string_view rom);
// The file name a game's box art is looked for by: its own, or, where that
// is one many games share, one made of the game's name.
std::string art_file_name(const Title &game);

// Some take no command line, but look for a note as they start, naming the
// game to start (and the first two take it away once read):
//   ps5sx2     as its disc helper leaves it: the game's file. A note older
//              than ten minutes is ignored.
//   ps5sx3     as its disc helper leaves it, too: four lines, the name of the
//              disc's folder or image, its serial, its title and the folder it
//              is in, which must be one PS5SX3 looks in.
//   mariachii  for launchers like ORION: the game's file or folder.
// Where that note is (empty for an emulator that looks for none):
std::string note_file(const EmulatorApp &app);
// What it says for this game to start. rom: the game's file as the emulator sees
// it (Player::rom); mounts: where the console has its drives. Empty when the
// emulator cannot be told so: it opens, and the game is chosen there.
std::string start_note(const EmulatorApp &app, const Title &game, const std::string &rom,
                       const std::string &mounts = "/mnt");

// The player's own ROM folders (as ORION and RetroArch both see them, under
// /data or /mnt): a folder of one system, the system given or worked out from
// its name ("gba", "GBA" or "Nintendo - Game Boy Advance"), or a folder of
// such folders (ES-DE's layout: roms/gba, roms/nds). Their games join the
// systems' tabs; a system RetroArch has no content for gets one. Returns how
// many games were added.
int scan_rom_folder(Emulator &emulator, const std::string &path, const std::string &system,
                    std::vector<Title> *roms);
// The system a folder's name stands for, or empty.
std::string system_of_folder(std::string_view name, const Emulator &emulator);
// Every system a core of RetroArch's plays, by short name.
std::vector<std::string> known_systems(const Emulator &emulator);
// What one emulator plays: RetroArch's cores, the others' own systems.
std::vector<std::string> known_systems(const Emulator &emulator, std::string_view key);

// Parts of the scan, exposed for tests.
bool read_core_info(std::string_view text, const std::string &file, Core *core);
// "Nintendo - Game Boy Advance" -> "GBA"; unknown systems keep what follows
// the maker ("Sega - Saturn" -> "Saturn").
std::string short_system_name(std::string_view database);
// The system whose tab a game is on, which is its own but for Game Boy
// games: they share the Game Boy Color's (the same cores play both, and sets
// keep them in one folder). The game keeps its own system for its box art.
std::string shelf_system(std::string_view system);
// The same without a copy, for a check made for every game on every tab.
const std::string &shelf_of(const std::string &system);
// "nds" for "Nintendo - Nintendo DS": ES-DE's name for a system; empty when
// unknown.
std::string esde_system_name(std::string_view database);
// RetroArch's thumbnail file names: &*/:`<>?\|" in a game's name become _.
std::string thumbnail_name(std::string_view stem);

// Box art for games for an emulator: sets the icon of each ROM in roms that
// has a picture, from the first of these that exists (stem: the ROM's file
// name without its extension):
//   <art_dir>/<system>/<stem>.png                 ORION's own (it downloads there)
//   <root>/thumbnails/<system>/Named_Boxarts/<thumbnail_name(stem)>.png
//                                                 RetroArch's thumbnails
//   <root>/es-de/ES-DE/downloaded_media/<ES-DE's folder>/covers/<stem>.png, .jpg
//                                                 what ES-DE's scraper saved
// root is RetroArch's folder. Returns how many ROMs got one.
int attach_rom_art(std::vector<Title> &roms, const std::string &root, const std::string &art_dir);
// Where ES-DE keeps a game's picture of a kind ("covers", "physicalmedia"),
// most likely first; whether there is one is the caller's to see. Empty for a
// system it has no folder for.
std::vector<std::string> esde_media(const std::string &root, const Title &rom,
                                    std::string_view kind);

// How the RetroArch port's launcher can be made to start a game. It picks a
// mode (picker, RetroArch, ES-DE, game) from its own command line, which a
// launch from outside cannot set: the system hands the title no arguments.
// So ORION uses the launcher's own test run, two files in its folder:
//   <root>/test-run.txt   any content: this start is a test run, which goes
//                         straight to RetroArch (no picker, whatever
//                         frontend.cfg remembers); the launcher deletes it
//   <root>/args.txt       one argument per line (up to 255 bytes, '#'
//                         comments, "--ps5-" lines are the launcher's), added
//                         to RetroArch's own: -L <core> <game>
// Without test-run.txt the launcher deletes args.txt, with its other test
// files, before reading it. RetroArch then starts the game as its own command
// line asks. args.txt may be the player's too: ORION keeps what it replaced
// and the launch helper puts it back once RetroArch is up (payload/launcher).
//
// The args.txt for a game: "-L", the core in /app0/cores, the game. The
// token (unique to the start) sits in a comment, so the launch helper can tell
// this start's file from a later one's.
std::string retroarch_args(const std::string &core_file, const std::string &rom,
                           const std::string &token, const std::string &append_config = {});
// Lines RetroArch's launcher reads no longer than this.
constexpr std::size_t kRetroArchArgMax = 255;

// "rom-" and twelve hex digits from the ROM's path: stable across scans.
std::string rom_id(std::string_view path);

} // namespace hui::library
