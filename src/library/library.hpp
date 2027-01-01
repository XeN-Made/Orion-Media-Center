// ORION Media Center - The console's own library: what ShadowMountPlus can mount.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "library/title_notes.hpp"

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace hui::library
{

struct GameSet; // library/game_set.hpp

// How dark a picture gets where it is darkest, and how light where it is
// lightest, 0xRRGGBB (picture_tones, library/icon.hpp): words that can be read
// on both can be read all over it. Nothing has neither, which white at its
// darkest and black at its lightest say.
struct PictureTones
{
    std::uint32_t dark = 0xffffff;
    std::uint32_t light = 0x000000;
    bool operator==(const PictureTones &) const = default;
};

// Which home-screen area the title declares (param.json applicationCategoryType,
// or the PS4 param.sfo CATEGORY).
enum class Category : std::uint8_t
{
    game,
    media,
    app, // anything else a title may declare
};

enum class Platform : std::uint8_t
{
    ps5,     // PPSA..., and anything with a param.json
    ps4,     // CUSA... with a param.sfo
    unknown, // an image whose ID prefix says nothing
};

// How the title reaches the console: an unpacked folder or a disk image that
// ShadowMountPlus mounts on demand.
enum class Source : std::uint8_t
{
    folder,
    image,
    installed, // registered with the system, nowhere ORION looks (see merge_registered)
    payload,   // an ELF for the console's ELF loader, from a payloads folder (scan_payloads)
};

struct Title
{
    std::string id;       // "PPSA01234"
    std::string name;     // as the home screen shows it, or as the player renamed it
    std::string own_name; // the name it came with, once renamed (apply_names); else empty
    // What it was before a built-in label made it another kind (apply_kinds).
    bool kind_set = false;
    bool own_homebrew = false;
    Category own_category = Category::game;
    std::string version; // "01.000.010"; empty when unknown
    Category category = Category::game;
    Platform platform = Platform::unknown;
    Source source = Source::folder;
    // Homebrew is what declares no DRM ("applicationDrmType": "free");
    // retail titles say "standard" or "upgradable", and images are dumps.
    bool homebrew = false;
    std::string path; // the folder or image file it was found at
    std::string icon; // a PNG to show for it; empty when there is none
    // The picture it came with while one of the player's shows instead
    // (apply_custom_art); else empty.
    std::string own_icon;
    // When the folder or image last changed (seconds since 1970): the best
    // "recently added" the file system offers. 0 when unknown.
    std::int64_t added = 0;
    // The icon's texture, once something has uploaded it (0 until then), and
    // its size: box art is seldom square.
    std::uint32_t texture = 0;
    int icon_width = 0;
    int icon_height = 0;
    // The update of library::Pictures in which its cover was last in view or
    // near it (0: never): of the games' covers, the ones longest out of view
    // are let go when there are too many.
    std::uint64_t cover_seen = 0;
    // The colour along the icon's left edge (edge_colour, 0xRRGGBB), known
    // once the icon was decoded: what a case's spine is printed in. And
    // whether a strip runs down that edge (side_strip).
    std::uint32_t edge_colour = 0;
    bool edge_known = false;
    bool side_strip = false;
    // And how dark and how light it is, for what is written over it where it
    // fills the screen behind the library.
    PictureTones tones;
    // The same picture kept sharp (up to kSharpSize) while a design shows it
    // large, then released (library::Pictures). sharp_width < 0: it could not
    // be read; not tried again.
    std::uint32_t sharp_texture = 0;
    // A wide copy of its home-screen picture (orion/wide_copies.hpp), for
    // tabs with wide covers, kept only while such a tab shows it
    // (library::Pictures). wide_width < 0: its texture could not be made.
    std::uint32_t wide_texture = 0;
    int wide_width = 0;
    int wide_height = 0;
    int sharp_width = 0;
    int sharp_height = 0;
    // Its case's whole sleeve, laid flat: back, spine and front side by side
    // (library/case_shapes.hpp, sleeve_parts), for Cases view's 3D cases: the
    // player's scan, or one downloaded (attach_full_covers). Empty for none.
    std::string full_cover;
    // Its texture while a case on screen shows it (library::Pictures), and
    // its size; full_width < 0: it could not be read, not tried again.
    std::uint32_t full_texture = 0;
    int full_width = 0;
    int full_height = 0;
    // A game for an emulator (library/emulators.hpp): the system it is for
    // ("Nintendo - Game Boy Advance"), the file as the emulator sees it, and
    // the app that plays it. Empty for the console's own titles.
    std::string system;
    std::string rom;
    std::string launcher;
    // GameTDB's ID for it, where its emulator keeps one ("ALZE01"): its box
    // art is fetched by it (orion/art_fetcher.hpp).
    std::string serial;
    // A game kept on a server (RomM): where its file comes from, downloaded
    // to `path` the first time it is played. Empty for a file on the console.
    std::string remote;
    // Its cover on the server, for the box art downloader to try first when
    // no emulator has art for it. Empty for a file on the console.
    std::string remote_cover;
    // The files of a game that is a folder on its server, once they are here:
    // `path` is the list ORION keeps of them. Null for every other game.
    std::shared_ptr<const GameSet> set;
    // The console one of the PS5's own titles was made for before it was
    // rebuilt (library/game_machines.hpp), as its player says: it has the
    // case, disc or cartridge and machine of that one. Nothing else goes by
    // it; it starts as the title it is. Empty for none, and for a game for
    // an emulator, whose system says so.
    std::string made_for;
    bool is_rom() const
    {
        return !system.empty();
    }
};

// One libretro core, from its .info file.
struct Core
{
    std::string file;                    // "mgba_libretro.so"
    std::string name;                    // "mGBA"
    std::vector<std::string> databases;  // "Nintendo - Game Boy Advance", ...
    std::vector<std::string> extensions; // "gba", "gb", ... (lowercase)
};

// One system RetroArch keeps content for: a folder under content/ named as
// the libretro databases name it.
struct System
{
    std::string name;               // "Nintendo - Game Boy Advance"
    std::string short_name;         // "GBA": the tab and the banner
    std::vector<std::string> cores; // core files that play it, as RetroArch lists them
    int games = 0;
};

// One emulator app found on this console (library/emulators.hpp knows which).
struct EmulatorApp
{
    std::string key;      // "retroarch", "porpoise", "ps5sx2": what the prefs name it by
    std::string name;     // "RetroArch"
    std::string title_id; // the app to start ("PPSA99169")
    std::string root;     // its folder as ORION sees it
    // Where it keeps its games, settings and logs, for the one that may have
    // been given another place for them (PS5SX3); empty for the others.
    std::string data;
    std::vector<std::string> systems; // what it plays ("Nintendo - GameCube")
    // The folders it looks in by itself that exist here, as ORION sees them.
    std::vector<std::string> folders;
    int games = 0;
    // ORION can start a chosen game in it; otherwise it only opens the app.
    bool starts_games = false;
};

// Every emulator found, and the systems they have games for.
struct Emulator
{
    std::vector<EmulatorApp> apps; // in the order emulators.hpp knows them
    std::vector<Core> cores;       // RetroArch's
    std::vector<System> systems;   // with games, sorted by name
    // Every folder games were looked for in: the emulators' own and the
    // player's, each where it is now.
    std::vector<std::string> places;
    const EmulatorApp *app(std::string_view key) const
    {
        for (const EmulatorApp &app : apps)
        {
            if (app.key == key)
                return &app;
        }
        return nullptr;
    }
    // The app a game for an emulator starts in (Title::launcher).
    const EmulatorApp *app_of(const Title &title) const
    {
        for (const EmulatorApp &app : apps)
        {
            if (app.title_id == title.launcher)
                return &app;
        }
        return nullptr;
    }
};

// A picture of a case from <state_dir>/cases/<key>.png (library/case_templates.hpp),
// uploaded: Cases view draws a cover in its window, then the picture over it.
struct CaseTemplate
{
    std::string key; // "ps5", "ps4", "ps2", "homebrew", ...
    std::uint32_t texture = 0;
    int width = 0;
    int height = 0;
    float window_x = 0.0f; // the cover's window, as fractions of the picture
    float window_y = 0.0f;
    float window_w = 0.0f;
    float window_h = 0.0f;
    float window_rise = 0.0f;  // how much higher it begins beside its middle
    bool window_solid = false; // a flat colour, not clear: the cover goes over it
    // Only the printed sleeve, no plastic round it (ORION's own pictures): a
    // 3D case sets it inside its moulding's rims. A player's picture may be
    // of the whole case, and covers the front.
    bool sleeve = false;
};

// A picture for a title's tile that turned up while ORION runs. One that a
// download brought is the title's own from now on: under a picture of the
// player's it waits (Title::own_icon). One it only wears for a while, a cover
// tried on or what it showed before that, goes over whatever is there.
struct NewIcon
{
    std::string id;
    std::string path;
    bool worn = false;
};

// What the designs receive: the titles found at start-up.
struct Library
{
    std::vector<Title> titles;
    // The player's case pictures, uploaded at start (load_case_templates).
    std::vector<CaseTemplate> cases;
    // True once a scan ran (an empty list then means "nothing installed").
    bool scanned = false;
    // Where ORION keeps what the player chooses (favourites, ...); empty
    // keeps nothing. /data/orion on the console, so it survives a reinstall.
    std::string state_dir;
    // ORION's own folder as the launch helper sees it ("/data/homebrew/PPSA99062"):
    // where its play log and backdrops go. ORION is not in titles itself.
    std::string self_path;
    // ORION's own title ID: never listed (merge_registered skips it).
    std::string self_id;
    // The folders the titles were looked for in (ScanOptions::roots), which
    // are those ShadowMountPlus looks in: a game ORION installs goes into one
    // of them (orion::install_places). Empty: its usual ones.
    std::vector<std::string> roots;
    // ORION's own folder as ORION sees it ("/app0" in a title's sandbox): its
    // helper programs (assets/payloads), its notes and its param.json are
    // read from it. A test names a folder of its own.
    std::string app_dir = "/app0";
    // The ports ORION serves on and asks at, 0 for each one's usual: its
    // page for a phone or a PC (orion/key_page.hpp), a package for the
    // console's installer (orion/package_server.hpp), ShadowMountPlus's list
    // of titles (orion/shadowmount_api.hpp). A test takes free ones.
    int key_page_port = 0;
    int package_port = 0;
    int shadowmount_port = 0;
    // Seconds before the console's ELF loader is tried again, when it did
    // not answer as ORION started. A test does not wait.
    int loader_wait = 10;
    // What ORION does by itself after its start waits its turn, seconds
    // apart (the play time, the shared drives, RomM, the network drives, the
    // look for updates, What's new). A part of each wait: a program that
    // tests ORION has it wait a tenth (orion/test_mode.hpp).
    float start_pace = 1.0f;
    // What comes before the names of the console's drives ("/data",
    // "/mnt/usb0") where a game is installed: nothing on a console. A test
    // has them under a folder of its own.
    std::string drives_root;
    // The console's address on its network, where a test names one: asked
    // of the system when empty (orion::local_address).
    std::string network_address;
    // The app's own theme files (orion/theme_file.hpp); the player's are in
    // <state_dir>/themes. Empty: the kit's themes, built in.
    std::string themes_dir;
    // The emulators installed and the systems they have games for. Their
    // games are in `titles` too, marked by Title::system.
    Emulator emulator;
    // Other IDs than the one they have here that games are known by (they were
    // played while their drive was at another port, or their file is listed
    // twice): that ID, and the game's. keep_titles (library/drive_games.hpp)
    // finds them.
    std::unordered_map<std::string, std::string> known_as;
    // ORION shows its first-run setup until it is finished (orion/setup_panel.hpp).
    // The app sets this; tests and the PC tour leave it off unless asked.
    bool offer_setup = false;
    // Grows each time the library is scanned again while ORION runs: a design
    // that keeps indices into titles rebuilds when it changes.
    int generation = 0;
    // Grows each time games' covers were let go to make room for others
    // (library::Pictures): a design that asks for a cover once asks again for
    // the ones in view that have none.
    int covers_let_go = 0;
    // The picture of the disc or cartridge of the game whose case is open,
    // or the picture printed on its disc (app::Context's disc_wanted), for
    // the launch scene: its file, its texture, 0 while there is none, and
    // its size. The app loads it (library::Pictures).
    std::string disc_file;
    std::uint32_t disc_texture = 0;
    int disc_width = 0;
    int disc_height = 0;
    std::uint32_t disc_edge = 0; // the colour along its left, 0xRRGGBB
    bool disc_round = false;     // cut out round (round_cut)
    // The picture of the machine that game goes into (app::Context's
    // machine_wanted, orion/machine_pictures.hpp) and the one of its lid on
    // the way: 0 while they are not there, or there is none.
    std::string machine;
    std::uint32_t machine_texture = 0;
    std::uint32_t machine_lid_texture = 0;
};

// The three shelves the Library groups titles on.
enum class Shelf : std::uint8_t
{
    games,    // retail titles in the Games area
    homebrew, // DRM-free apps in the Games area, and titles with no retail ID
    media,    // anything in the Media area
};
Shelf shelf_of(const Title &title);

struct ScanOptions
{
    // Folders whose children are titles, in priority order: the first copy of
    // a title ID wins, and a folder always wins over an image of the same ID.
    std::vector<std::string> roots;
    // How deep under a root titles are looked for: 1, its children; 2, their
    // children too (ShadowMountPlus's scan depth).
    int depth = 1;
    // Single titles, each a folder or an image wherever it is
    // (ShadowMountPlus's manual.lst).
    std::vector<std::string> titles;
    // ShadowMountPlus's icon cache: "<ID>-<size>-<stamp>-<n>.png" files, the
    // only artwork an image title has until it is mounted.
    std::string icon_cache;
    // Titles to leave out (ORION itself, for one).
    std::vector<std::string> exclude;
    // When set, receives one line per root that could be listed:
    // "<root>: <entries> entries, <titles> titles".
    std::vector<std::string> *report = nullptr;
};

// The places ShadowMountPlus scans by default on a console, and its cache:
// the homebrew and etaHEN/games folders of the console's storage, of every
// USB drive and of the extended storage, and those drives' own roots.
ScanOptions console_defaults();
// Looks where the player told ShadowMountPlus to look: the scan paths of its
// config.ini (which replace the built-in roots, as they do for it; "[scan]
// path = ..." or the older "scanpath=..."), its scan depth, and the games
// listed one per line in manual.lst. Either text may be empty.
void follow_shadowmount(ScanOptions *options, std::string_view config, std::string_view manual);

// Reads every root. Unreadable roots, folders without metadata and unknown
// files are skipped silently; the result is sorted by name.
std::vector<Title> scan(const ScanOptions &options);
// Titles that came while ORION runs, each at its path: the folder or the image
// of a game just installed. They are read as scan reads them, so that nothing
// else has to be looked through again, and listed. A title that is listed
// already is left alone while its own folder or image is there; one the system
// had from elsewhere, or whose files are gone, is the one at the path from now
// on, still called and labelled what the player chose. icon_cache is
// ScanOptions::icon_cache. Returns the IDs of those that joined or moved: a
// path that holds no title gives none, nor does an image whose name has no ID
// (merge_registered lists that one, once the system has it).
std::vector<std::string> add_titles(Library &library, const std::vector<std::string> &paths,
                                    const std::string &icon_cache);
// The ID of the title at a path, its folder or its image, as a scan would list
// it; empty where it would list none.
std::string title_id_at(const std::string &path);
// The console's titles whose sharper picture ORION saved (<folder>/<ID>.png,
// the home screen's 512-pixel icon0.png; ShadowMountPlus caches 128 pixels)
// show that instead. Returns how many.
int prefer_saved_icons(Library &library, const std::string &folder);
// Of the titles a copying run into <folder> went over (ids), those whose
// cover must be loaded again: the ones it copied anew (copied), and the ones
// with a copy that show something else. A title shown from an unchanged copy
// keeps its texture. Under a picture of the player's, the one the title came
// with counts (own_icon).
std::vector<std::string> icons_to_reload(const Library &library,
                                         const std::vector<std::string> &ids,
                                         const std::vector<std::string> &copied,
                                         const std::string &folder);
// A scan for emulators drops every game and lists them afresh
// (add_emulator_games), and a title's textures are only numbers in its
// record: dropped with the record, they stay in graphics memory with nothing
// left to free them by. So they are taken before the scan and given back
// after it:
//
//   std::vector<Title> held = library::take_rom_pictures(titles);
//   ... the scan, the player's names and pictures ...
//   pictures.let_go(library::return_rom_pictures(titles, held));
//
// take: a copy of every game that holds a texture. return: a game still
// there with the picture it had takes its cover back, with its size and
// edge colour, the sharp copy of it, its wide copy, and its full cover with
// the file it came from (attach_full_covers then keeps it, or says it
// changed); the textures nobody took back are returned, to be freed. A picture
// is the one it had in another box art folder too, where the player keeps them
// now.
std::vector<Title> take_rom_pictures(const Library &library);
std::vector<std::uint32_t> return_rom_pictures(Library &library, std::vector<Title> &held);
// Covers that downloads brought while a search for the games ran: it may have
// gone over their folder before. A game it found no picture for gets its own.
void add_icons(Library &library, const std::vector<NewIcon> &icons);
// The player's names for titles (id, name); an empty name gives a title the
// name it came with back. Returns how many titles changed.
int apply_names(Library &library, const std::vector<std::pair<std::string, std::string>> &names);
// The kinds the player's built-in labels give titles (their label ids): "ps5"
// and "ps4" (GAME, PS4) make a game of it, "homebrew" homebrew, "media"
// media. A title no longer labelled so is its own kind again. Returns how
// many titles changed.
int apply_kinds(Library &library, const TitleNotes &labels);
// The player's own pictures, in <folder> (/data/orion/custom-art): a PNG or
// JPEG named after a title's ID, its name, or a game's file shows instead of
// the title's picture; names match as box art does (art_key), so case and
// punctuation do not matter. A title whose file is gone gets its own picture
// back. Returns the IDs whose picture changed (their textures are stale).
std::vector<std::string> apply_custom_art(Library &library, const std::string &folder);
// Each title's full cover (Title::full_cover): the player's scan in
// <scans> (/data/orion/case-scans; named as custom art is, a picture wider
// than tall with back, spine and front), else, for a game, the one
// downloaded for it to <art_dir>/full/<system>/<art_stem>.png. Returns the
// IDs whose full cover changed (their full textures are stale); the one it had
// is no other for being in another box art folder now.
// The folder, under <art>/full, of the full covers downloaded for the
// console's own titles: "<title ID>.png" each.
inline constexpr const char *kConsoleFullCovers = "Console";
std::vector<std::string> attach_full_covers(Library &library, const std::string &scans,
                                            const std::string &art_dir);
// The titles the system has registered that ORION's own scan does not find:
// installed packages, and images ShadowMountPlus mounted from wherever it
// found them. orion/registered_titles.hpp keeps them in a cache, one line a
// title: "ID\tplatform\tcategory\thomebrew\tname".
std::string registered_line(const Title &title);
// Adds the cache's titles that are not listed yet (nor skip_id, ORION's own),
// as Source::installed, with <icons>/<ID>.png as their picture when there is
// one. An image, listed by what its file name says, takes the name the system
// has for it. Returns how many were added or are called something else now.
int merge_registered(Library &library, std::string_view cache, const std::string &icons,
                     const std::string &skip_id);

// "PPSA01234" style: four capital letters and five digits.
bool is_title_id(std::string_view text);
// A title ID, an emulated game's ID ("rom-" and twelve hex digits) or an
// ELF program's ("elf-" and twelve): what favourites and placements may name.
bool is_item_id(std::string_view text);

// The ELF programs in these folders (file managers, uploaders...: payloads
// the ELF loader runs, nothing installed), as Homebrew titles. Each is named
// for its file; a PNG or JPEG of the same name beside it is its picture.
std::vector<Title> scan_payloads(const std::vector<std::string> &folders);

// The parts of a title that come from its metadata file. Exposed for tests.
bool read_param_json(std::string_view text, Title *title);
bool read_param_sfo(std::string_view bytes, Title *title);
// The ID and display name an image's file name carries:
// "PPSA01234 - Some Title.ffpfsc" -> PPSA01234, "Some Title".
bool parse_image_name(std::string_view file_name, Title *title);

const char *category_name(Category category);
const char *platform_name(Platform platform);

} // namespace hui::library
