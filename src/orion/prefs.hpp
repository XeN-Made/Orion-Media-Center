// ORION Media Center - ORION's library preferences: custom tabs, placements, the last tab.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/i18n.hpp"

#include "library/emulators.hpp"
#include "library/title_notes.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace hui::orion
{

// The tab of the titles the player hid.
inline constexpr const char *kHiddenTabKey = "hidden";

// The orders a tab can be in: the keys library.json keeps, and their names.
// "tag" groups them under labels (Games of every system, Homebrew, Media);
// "played" and "most_played" follow ORION's play records (orion/playtime.hpp);
// "largest" and "smallest" the sizes the system keeps (orion/sizes.hpp);
// "custom" the player's own order of the tab (LibraryPrefs::title_orders).
inline constexpr int kSortCount = 10;
inline constexpr const char *kSortKeys[kSortCount] = {
    "name",   "name_reversed", "recent",  "platform", "tag",
    "played", "most_played",   "largest", "smallest", "custom"};
inline constexpr const char *kSortNames[kSortCount] = {
    i18n::marked("Name A–Z"),    i18n::marked("Name Z–A"),      i18n::marked("Recently added"),
    i18n::marked("Platform"),    i18n::marked("Tag"),           i18n::marked("Recently played"),
    i18n::marked("Most played"), i18n::marked("Largest first"), i18n::marked("Smallest first"),
    i18n::marked("Custom order")};

// The weather that can fall over the player's own background picture: the
// keys library.json keeps, and their names.
inline constexpr int kPictureEffectCount = 4;
inline constexpr const char *kPictureEffects[kPictureEffectCount] = {"none", "snow", "rain",
                                                                     "fireflies"};
inline constexpr const char *kPictureEffectNames[kPictureEffectCount] = {
    i18n::marked("None"), i18n::marked("Snow"), i18n::marked("Rain"), i18n::marked("Fireflies")};

// The place of a kPictureEffects key; 0 (none) for one not there.
inline int picture_effect_index(std::string_view key)
{
    for (int i = 0; i < kPictureEffectCount; ++i)
        if (key == kPictureEffects[i])
            return i;
    return 0;
}

// A shelf the player made. The id is stable across renames; the name is shown.
struct CustomTab
{
    std::string id;
    std::string name;
};

// A folder of games the player added for one emulator: under /data or /mnt.
// An empty system means "worked out from the folder's name", an empty
// emulator RetroArch (library/emulators.hpp, GameFolder).
struct RomFolder
{
    std::string path;
    std::string system;
    std::string emulator; // "porpoise", "ps5sx2"; empty: RetroArch
};

// What the player chose for one emulated system. Systems not listed are on,
// with the first core that plays them.
struct SystemPref
{
    std::string system;  // "Nintendo - Game Boy Advance"
    bool enabled = true; // its tab shows, its games are listed
    std::string core;    // "mgba_libretro.so"; empty: the first that plays it
};

// The shape of the covers on a tab. Automatic follows the pictures: square
// for console icons, the box's own shape for box art.
enum class CoverShape : std::uint8_t
{
    automatic,
    square,
    portrait,  // 5:7, a PS2 or DVD case
    landscape, // 7:5, a GBA or SNES box
};
const char *cover_shape_key(CoverShape shape); // "auto", "square", ...
CoverShape cover_shape_of(std::string_view key);

// What one tab does differently from the rest. Tabs not listed wear the
// main look, follow the Library's sort, fit their covers to the pictures and
// show.
struct TabPrefs
{
    std::string tab;   // a tab key: "games", "sys:Nintendo - Game Boy Advance", "tab:t1"
    std::string theme; // a theme file's id; empty: the main look
    CoverShape cover = CoverShape::automatic;
    std::string sort; // a sort key; empty: the Library's
    std::string view; // a view key; empty: the Library's
    bool hidden = false;
    std::string name; // the player's name for a built-in tab; empty: its own
    // The label its titles wear when not given one of their own (a label id,
    // ORION's or the player's); empty: each wears ORION's for it.
    std::string label;
    // The tab it sits inside (a tab key): off the tab bar, in that tab's row
    // of sub-tabs. Empty: on the bar.
    std::string parent;
};

// How a tab shows its titles: covers in a grid, big cases three to a screen
// with their system's band across the top, or a list of rows.
inline constexpr int kViewCount = 3;
inline constexpr const char *kViewKeys[kViewCount] = {"grid", "cases", "list"};
inline constexpr const char *kViewNames[kViewCount] = {i18n::marked("Grid"), i18n::marked("Cases"),
                                                       i18n::marked("List")};

// What the full screen view has under its tabs: the tab's own view with nothing
// round it, or one row of its titles and the one in focus large, as on the
// console's home screen. Automatic is the row for an emulator's games, which
// are many, and the tab's own view for every other tab.
inline constexpr int kFullLayoutCount = 3;
inline constexpr const char *kFullLayoutKeys[kFullLayoutCount] = {"auto", "view", "row"};
inline constexpr const char *kFullLayoutNames[kFullLayoutCount] = {
    i18n::marked("Automatic"), i18n::marked("The tab's view"), i18n::marked("One row of games")};

// A label: the banner on a cover and the header of a drawn case. A built-in
// one is ORION's for a kind of title ("ps5", "ps4", "homebrew", "media", or a
// system's short name in lower case, "gba"), and the player may change its
// text and colours; one of the player's own ("l1", custom) is worn in place
// of the built-in one by the titles given it.
inline constexpr std::uint32_t kOwnColour = 0xffffffffu; // the built-in label's colour
inline constexpr std::size_t kMaxLabelText = 24;         // bytes
struct Label
{
    std::string id;
    std::string text;                // empty: the built-in label's own
    std::uint32_t fill = kOwnColour; // 0xRRGGBB, or kOwnColour
    std::uint32_t ink = kOwnColour;
    bool custom = false;
};

// A tab a title shows on besides its own.
struct Placement
{
    std::string title; // "PPSA01234"
    std::string tab;   // a CustomTab id
};
// The built-in shelves a title can be moved to, as it can to a tab:
// "games", "homebrew", "media".
bool is_shelf_key(const std::string &key);

// The longest name a title can be given, in bytes.
inline constexpr std::size_t kMaxTitleName = 64;

// Everything the Library remembers between launches, kept in
// <state_dir>/library.json:
//
//   {
//     "last_tab": "tab:t1",
//     "sort": "recent",
//     "view": "grid",
//     "full_screen": false,
//     "full_screen_layout": "auto",
//     "case_pictures": true,
//     "cases_3d": true,
//     "case_backs": true,
//     "launch_animation": true,
//     "square_covers": false,
//     "reopen_last_tab": true,
//     "group_systems": true,
//     "continue_row": true,
//     "ask_player": true,
//     "setup_done": true,
//     "autostart": false,
//     "reopen_after_rest": false,
//     "title_music": true,
//     "every_version": false,
//     "language": "es",
//     "moved_leave_shelf": true,
//     "auto_art": true,
//     "return_on_close": true,
//     "game_backgrounds": true,
//     "blurred_covers": false,
//     "background_strength": 1.0,
//     "rom_folders": [{"path": "/mnt/usb0/roms", "system": "", "emulator": ""}],
//     "art_dir": "/mnt/usb0/ORION/art",
//     "art_from": "",
//     "tabs": [{"id": "t1", "name": "RPGs"}],
//     "placements": {"PPSA01234": "t1"},
//     "copies": [{"title": "PPSA01234", "tab": "t2"}],
//     "hidden_titles": ["CUSA00001", "rom-0123456789ab"],
//     "game_players": {"rom-0123456789ab": "retroarch:snes9x_libretro.so"},
//     "title_names": {"CUSA00001": "My name for it"},
//     "title_systems": {"PPSA01234": "Nintendo - Nintendo 64"},
//     "labels": [{"id": "gba", "text": "", "fill": "#ff7aa8", "ink": "", "custom": false},
//                {"id": "l1", "text": "CO-OP", "fill": "#3fe0c5", "ink": "#08101c",
//                 "custom": true}],
//     "title_labels": {"CUSA00001": "l1"},
//     "systems": {"Nintendo - Game Boy Advance": {"enabled": true, "core": "mgba_libretro.so"}},
//     "tab_settings": {"sys:Nintendo - Sony - PlayStation 2": {"theme": "sunset-nebula",
//                      "cover": "portrait", "sort": "recent", "view": "cases",
//                      "hidden": false, "label": "l1"}}
//   }
//
// (Files from before tab_settings kept themes alone in "tab_themes", which is
// still read.) Unknown keys are ignored, so the file can be edited by hand.
struct LibraryPrefs
{
    std::vector<CustomTab> tabs;
    // Where each moved title is: a CustomTab id, or a built-in shelf's key.
    library::TitleNotes placements;
    // The player's other tabs a title shows on as well: the same title, the
    // same files, on more than one tab. Its placement stays its own.
    std::vector<Placement> copies;
    // The tab bar in the player's order, by key ("games", "tab:t1"...);
    // empty: ORION's own order.
    std::vector<std::string> tab_order;
    std::vector<SystemPref> systems;
    std::vector<RomFolder> rom_folders;
    std::vector<TabPrefs> tab_prefs;
    // "all", "games", "homebrew", "media", "favourites" or "tab:<id>".
    std::string last_tab = "all";
    std::string sort = "name"; // "name", "name_reversed", "recent", "platform"
    std::string view = "grid"; // a kViewKeys entry
    // The library without its heading, its pickers and its row of buttons: the
    // tabs, and the titles (orion/full_screen.hpp).
    bool full_screen = false;
    std::string full_screen_layout = "auto"; // a kFullLayoutKeys entry
    // Cases view puts covers in the pictures of real cases (ORION's and the
    // player's, /data/orion/cases); off draws ORION's own plain case for all.
    bool case_pictures = true;
    // Cases view draws each case as a box with depth, turned toward the
    // shelf's middle; off, flat.
    bool cases_3d = true;
    // 3D cases get their real back and spine from the internet, where a
    // source keeps one; off, every case has the back ORION lays out.
    bool case_backs = true;
    // Starting a game opens its case and loads its disc or cartridge
    // (orion/launch_scene.hpp); off, ORION closes for the game at once.
    bool launch_animation = true;
    // SteamGridDB's square covers instead of its portrait ones, for players
    // whose tabs show square icons.
    bool square_covers = false;
    bool reopen_last_tab = true;
    // The emulated systems share one Emulators tab, a row of their own under it.
    bool group_systems = true;
    // A row of what was played last over the All tab's covers.
    bool continue_row = true;
    // A game more than one emulator plays asks which, the first time it starts.
    bool ask_player = true;
    // The first-run setup was finished (or skipped): it does not show again.
    bool setup_done = false;
    // The autostart payload opens ORION after the jailbreak; off writes
    // <state_dir>/autostart-off, which the payload honours. Off until the
    // player turns it on: opening by itself is a choice, not a default.
    bool autostart = false;
    // ORION opens when the console wakes from rest mode on the home screen
    // (payload/resume). On writes <state_dir>/reopen-after-rest, which the
    // watcher looks for; off by default, like autostart.
    bool reopen_after_rest = false;
    // The Hidden tab is off the tab bar until the player shows it (Settings,
    // Tabs, its page): a hidden title is meant to be out of the way. Kept
    // apart from tab_prefs, where an entry at its defaults is not saved.
    bool hidden_tab_shown = false;
    // A focused title plays its own music (the home screen's snd0.at9, or the
    // player's from <state_dir>/hover-music) over the playlist.
    bool title_music = true;
    // Every file of a game RetroArch plays has a cover (bad dumps, hacks,
    // other regions); off, only the best of them (library::keep_best_versions).
    bool every_version = false;
    // Which of RomM's games the library lists (orion/romm.hpp): "missing",
    // the ones not on the console already, or "off". (Every one, a second copy
    // of each game the console has, is for the RomM Games screen: listed in
    // the library, a large catalogue ran ORION out of memory.)
    std::string romm_show = "missing";
    // The language ORION is shown in: a code ("es", "pt-BR"), or empty for
    // the console's own (orion/languages.hpp).
    std::string language;
    // The version whose What's new was shown (orion/whats_new.hpp): it shows
    // once after each update.
    std::string whats_new_seen;
    // A title moved to a custom tab leaves its Games / Homebrew / Media
    // shelf; it always stays in All.
    bool moved_leave_shelf = true;
    // New games for an emulator get box art from the internet on start.
    bool auto_art = true;
    // A game started from ORION brings ORION back when it closes.
    bool return_on_close = true;
    // Ask GitHub for a newer ORION each time it opens (orion/updates.hpp).
    bool check_updates = true;
    // A newer ORION found is downloaded and made ready by itself; ORION
    // still asks before it installs it.
    bool auto_update = true;
    // The focused game's home-screen picture behind the library; for games
    // with none, their cover blurred (blurred_covers). Strength 0.2 to 1:
    // below 1 the sky and its clouds show through.
    bool game_backgrounds = true;
    bool blurred_covers = false;
    float background_strength = 1.0f;
    // Weather over the player's own background picture: a kPictureEffects key.
    std::string picture_effect = "none";
    // From December 1 to January 6 (orion/start_screen.hpp): snow over the
    // sky and the wreath on the start screen.
    bool christmas = true;
    // Where box art is looked for first and downloaded to; empty: ORION's
    // own <state_dir>/art. Always a folder under /data or /mnt.
    std::string art_dir;
    // While the pictures of the folder before that one are still on their way
    // there (orion/art_move.hpp): that folder, as art_dir names it. It is the
    // one in use until then. In the file only while it is set.
    std::optional<std::string> art_from;

    const CustomTab *tab(const std::string &id) const;
    // Adds a folder of games for an emulator (empty: RetroArch). False when
    // that emulator has it already.
    bool add_rom_folder(const std::string &path, const std::string &emulator);
    // The tab a title was moved to, or nullptr.
    const CustomTab *placement(const std::string &title) const;
    // Moves a title to a tab (from any other); an unknown tab id is refused.
    bool place(const std::string &title, const std::string &tab_id);
    void unplace(const std::string &title);
    // Many at once, as the ticked titles go: one pass over the list, not one
    // for each of them. How many were moved.
    int place_all(const std::vector<std::string> &titles, const std::string &tab_id);
    void unplace_all(const std::vector<std::string> &titles);
    // A title also shown on one of the player's tabs (issue #24). False for
    // an unknown tab, the one it was moved to, or a tab it is shown on already.
    bool copy_to(const std::string &title, const std::string &tab_id);
    int copy_all_to(const std::vector<std::string> &titles, const std::string &tab_id);
    void uncopy(const std::string &title, const std::string &tab_id);
    bool copied_to(const std::string &title, const std::string &tab_id) const;
    // Adds a tab with a fresh id and returns it. Names are trimmed and kept
    // to 24 bytes; an empty name becomes "New tab".
    const CustomTab &add_tab(const std::string &name);
    bool rename_tab(const std::string &id, const std::string &name);
    // Removes a tab and every placement in it; the titles go back to their shelves.
    bool remove_tab(const std::string &id);
    // Swaps a tab with its neighbour (-1 left, 1 right). False at an end.
    bool move_tab(const std::string &id, int direction);
    // The tabs in the player's order: those tab_order names first, as it
    // has them; any other keeps its place after the tab before it in
    // `tabs`, the order ORION builds them in.
    std::vector<std::string> ordered_tabs(const std::vector<std::string> &tabs) const;
    // Moves any tab, a built-in one too, one place along `tabs` as
    // ordered_tabs shows them (-1 left, 1 right), past the next tab that is
    // not hidden and sits in the same tab (or on the bar, for a tab on the
    // bar), and keeps the order. False when no such tab is that way, or for
    // a tab not there.
    bool move_tab_key(const std::string &key, int direction, const std::vector<std::string> &tabs);
    // The built-in shelf a title was moved to ("games", "homebrew",
    // "media"), or empty. place() takes a shelf's key as well as a tab id.
    std::string placed_shelf(const std::string &title) const;

    bool system_enabled(const std::string &system) const;
    // The chosen core's file, or empty for "the first that plays it".
    std::string system_core(const std::string &system) const;
    void set_system_enabled(const std::string &system, bool enabled);
    void set_system_core(const std::string &system, const std::string &core);

    // The theme a tab wears, or empty for the main look.
    std::string tab_theme(const std::string &tab) const;
    // Empty theme: the tab goes back to the main look.
    void set_tab_theme(const std::string &tab, const std::string &theme);
    CoverShape tab_cover(const std::string &tab) const;
    void set_tab_cover(const std::string &tab, CoverShape cover);
    // The tab's own sort key, or empty for the Library's.
    std::string tab_sort(const std::string &tab) const;
    void set_tab_sort(const std::string &tab, const std::string &sort);
    // The tab's own view key, or empty for the Library's.
    // The full screen view has this tab's titles in one row, not in its view.
    bool full_screen_row(const std::string &tab) const;
    std::string tab_view(const std::string &tab) const;
    void set_tab_view(const std::string &tab, const std::string &view);
    // Any tab hides, All too (the tab bar keeps All when every tab is
    // hidden); a system's tab hides by switching the system off.
    // Whether a tab is off the tab bar; the Hidden tab (kHiddenTabKey) is
    // until hidden_tab_shown.
    bool tab_hidden(const std::string &tab) const;
    void set_tab_hidden(const std::string &tab, bool hidden);
    // The player's name for a built-in tab (a shelf, Emulators, a system),
    // or empty for its own. The player's own tabs keep theirs in CustomTab.
    std::string tab_name(const std::string &tab) const;
    // Empty gives the tab its own name back. One line, up to kMaxTitleName.
    void set_tab_name(const std::string &tab, const std::string &name);
    // The label a tab's titles wear by default, or empty for ORION's.
    std::string tab_label(const std::string &tab) const;
    // A label id (valid_label_id); anything else, empty included, clears it.
    void set_tab_label(const std::string &tab, const std::string &label);
    // The tab a tab sits inside, or empty.
    std::string tab_parent(const std::string &tab) const;
    // One level only: a tab with tabs inside it goes inside no other, and
    // none goes inside a tab that is inside another, itself, All, Emulators
    // (its row is the systems') or Hidden. False when refused; empty takes
    // it back to the bar.
    bool set_tab_parent(const std::string &tab, const std::string &parent);
    // Whether a tab can hold others (can_be_parent) or sit inside one.
    static bool can_hold_tabs(const std::string &tab);

    // Titles (and games for an emulator) the player hid: they leave every
    // tab but Hidden. By item id (library::is_item_id).
    library::TitleSet hidden_titles;
    // How the player chose to play a game for an emulator (library::Player
    // key), by its id; games not listed play as found.
    library::TitleNotes game_players;
    std::string game_player(const std::string &id) const;
    // An empty key goes back to the default.
    void set_game_player(const std::string &id, const std::string &key);
    bool title_hidden(const std::string &id) const;
    // False for an id that is not an item id, or when too many are hidden.
    bool set_title_hidden(const std::string &id, bool hidden);
    // Many at once; how many are now as asked.
    int hide_titles(const std::vector<std::string> &ids, bool hidden);
    // The player's own names for titles, by item id (Options, Rename).
    library::TitleNotes title_names;
    std::string title_name(const std::string &id) const;
    // An empty name gives the title its own back.
    void set_title_name(const std::string &id, const std::string &name);

    // The console a PS5 title was made for, by item id: a system of
    // library::game_machines. Anything else, empty included, clears it.
    library::TitleNotes title_systems;
    void set_title_system(const std::string &id, const std::string &system);

    // The player's labels and their changes to the built-in ones; a
    // built-in one left as ORION made it is not kept.
    std::vector<Label> labels;
    // The label of their own each title wears, by item id.
    library::TitleNotes title_labels;
    const Label *label(const std::string &id) const;
    // Keeps a built-in label's changes (dropped when it is back to its own)
    // or a label of the player's (its text cleaned, never empty).
    void set_label(const Label &label);
    // A label of the player's with a fresh id, in the given colours. Names
    // are trimmed to kMaxLabelText; an empty one becomes "New label".
    const Label &add_label(const std::string &text, std::uint32_t fill, std::uint32_t ink);
    // A label of the player's, and every title wearing it, goes.
    bool remove_label(const std::string &id);
    // The label a title was given (one of the player's or ORION's for
    // another kind: a homebrew app can wear GAME), or empty for its own.
    std::string title_label(const std::string &id) const;
    // An empty or invalid label id gives the title its built-in one back.
    void set_title_label(const std::string &id, const std::string &label_id);
    // The same for many at once.
    void label_all(const std::vector<std::string> &titles, const std::string &label_id);

    // The player's own order of a tab's titles (Move within this tab), by
    // tab key: item ids, first to last. The "custom" sort follows it; titles
    // not in it come after, by name.
    std::vector<std::pair<std::string, std::vector<std::string>>> title_orders;
    const std::vector<std::string> *title_order(const std::string &tab) const;
    // Ids that are not item ids are left out; an empty list forgets the order.
    void set_title_order(const std::string &tab, std::vector<std::string> ids);
    // One of the player's labels, or what an id of ORION's looks like:
    // lower-case letters and digits, at most 24 ("ps5", "homebrew", "gba").
    bool valid_label_id(const std::string &id) const;
};

// A folder box art may live in: absolute, under /data/ or /mnt/, no "..",
// no control characters, at most 160 bytes. drives_root: what comes before
// those two (library::Library::drives_root), nothing on a console.
bool valid_art_dir(std::string_view path, std::string_view drives_root = {});
// The places box art can live, as Settings and the setup offer them: ORION's
// folder (art_dir empty), a USB drive, the extended storage.
constexpr int kArtPlaceCount = 3;
constexpr const char *kArtPlaceNames[] = {i18n::marked("ORION's folder"), i18n::marked("USB drive"),
                                          i18n::marked("Extended storage")};
// The art_dir that means one of them.
std::string art_place_dir(int place, const std::string &drives_root = {});
// Which of them art_dir is, or kArtPlaceCount for a folder of the player's.
int art_place(const std::string &art_dir, const std::string &drives_root = {});
// Which of its two folders box art is in: art_from while that one is there, else
// art_dir.
const std::string &art_dir_in_use(const LibraryPrefs &prefs, const std::string &state_dir,
                                  const std::string &drives_root = {});
// The folder an art_dir means, <state_dir>/art when it is empty. A drive may be
// at another slot than the one in its folder's path, and the folder is where its
// drive is now (library::drive_folder): every cover in it was missing, and asked
// of the internet again for a slot with no drive at it. The setting stays as it
// is. It asks the drives, so it is not for every game or every frame.
std::string art_dir_folder(const std::string &art_dir, const std::string &state_dir,
                           const std::string &drives_root = {});
// The one the player chose for box art.
std::string chosen_art_folder(const LibraryPrefs &prefs, const std::string &state_dir,
                              const std::string &drives_root = {});
// The one box art is in (art_dir_in_use).
std::string art_folder(const LibraryPrefs &prefs, const std::string &state_dir,
                       const std::string &drives_root = {});
// The player's game folders as the emulator scan takes them.
std::vector<library::GameFolder> game_folders(const LibraryPrefs &prefs);

// drives_root: for the folders in it (valid_art_dir).
LibraryPrefs load_prefs(const std::string &state_dir, const std::string &drives_root = {});
// The most of library.json that is read: a few hundred thousand moved games.
inline constexpr std::size_t kMaxPrefsFile = 8u << 20;
// Atomic; false when state_dir is empty or unwritable, or when they are more
// than would be read again (the file stays as it was).
bool save_prefs(const std::string &state_dir, const LibraryPrefs &prefs);
// What library.json says of them.
std::string prefs_text(const LibraryPrefs &prefs);
// The files the player's choices are in that are there and cannot be read (a
// slip in one edited by hand). ORION is about to start without them and to
// write them anew: each is kept beside itself first, as <name>.unread (one
// that cannot even be opened moves there). Their names: "library.json".
std::vector<std::string> keep_unread(const std::string &state_dir);

} // namespace hui::orion
