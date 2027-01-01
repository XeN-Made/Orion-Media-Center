// ORION Media Center - Design "Library": the titles installed on this console.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// ORION's home: every title ShadowMountPlus can mount (library/library.hpp),
// as a grid of covers on shelves: All, Games, Homebrew, Media, Favourites,
// then the player's own tabs. Cross launches a title; Options opens its menu
// (star it, move it to a tab, Settings); R3 opens Settings directly (orion/settings_panel.hpp),
// where the look and the library's behaviour are edited live. Everything the player chooses is
// written to <state_dir> the moment it changes: favourites.json, library.json (tabs, placements,
// last tab, sort) and theme.json (the look). Titles without artwork get a monogram on a colour
// derived from their ID, so the same title always looks the same.

#include "concepts/concepts.hpp"

#include "audio/title_music.hpp"
#include "core/letters.hpp"
#include "core/own_address.hpp"
#include "core/save_file.hpp"
#include "core/saver.hpp"
#include "core/tween.hpp"
#include "library/game_machines.hpp"
#include "library/animation.hpp"
#include "library/art_match.hpp"
#include "library/case_shapes.hpp"
#include "library/case_templates.hpp"
#include "library/drive_games.hpp"
#include "library/emulators.hpp"
#include "library/favourites.hpp"
#include "library/game_files.hpp"
#include "library/json.hpp"
#include "orion/arrivals.hpp"
#include "orion/art_fetcher.hpp"
#include "orion/art_move.hpp"
#include "orion/fetch_text.hpp"
#include "orion/file_download.hpp"
#include "orion/files_here.hpp"
#include "orion/folder_delete.hpp"
#include "orion/full_screen.hpp"
#include "orion/game_sizes.hpp"
#include "orion/hand_over.hpp"
#include "orion/helper_watch.hpp"
#include "orion/helper_words.hpp"
#include "orion/kept_line.hpp"
#include "core/i18n.hpp"
#include "orion/backdrop_copies.hpp"
#include "orion/case_box.hpp"
#include "orion/languages.hpp"
#include "orion/launch_request.hpp"
#include "orion/launch_scene.hpp"
#include "orion/list_focus.hpp"
#include "orion/medium_art.hpp"
#include "orion/registered_titles.hpp"
#include "orion/removal.hpp"
#include "orion/key_page.hpp"
#include "orion/romm.hpp"
#include "orion/romm_browser.hpp"
#include "orion/romm_copy.hpp"
#include "orion/romm_saves.hpp"
#include "orion/share_copy.hpp"
#include "orion/shares.hpp"
#include "platform/ps5/game_copy.hpp"
#include "platform/ps5/smb.hpp"
#include "orion/steamgriddb.hpp"
#include "orion/wide_copies.hpp"
#include "orion/game_install.hpp"
#include "orion/look.hpp"
#include "orion/monogram.hpp"
#include "orion/missing_file.hpp"
#include "orion/page_ink.hpp"
#include "orion/picture_wishes.hpp"
#include "orion/playtime.hpp"
#include "orion/prefs.hpp"
#include "orion/settings_panel.hpp"
#include "orion/sizes.hpp"
#include "orion/reasons.hpp"
#include "orion/setup_panel.hpp"
#include "orion/storage.hpp"
#include "orion/tab_titles.hpp"
#include "orion/test_mode.hpp"
#include "orion/text_entry.hpp"
#include "orion/theme_browser.hpp"
#include "orion/theme_file.hpp"
#include "orion/title_menu.hpp"
#include "orion/tried_list.hpp"
#include "orion/console_share.hpp"
#include "orion/drives.hpp"
#include "orion/title_details.hpp"
#include "orion/unfinished.hpp"
#include "orion/updates.hpp"
#include "orion/weather.hpp"
#include "orion/activity_panel.hpp"
#include "orion/whats_new.hpp"
#include "platform/ps5/system.hpp"
#include "ui/components/carousel.hpp"
#include "ui/components/grid.hpp"
#include "ui/components/keyboard.hpp"
#include "ui/components/dialog.hpp"
#include "ui/components/menu.hpp"
#include "ui/components/progress.hpp"
#include "ui/components/select.hpp"
#include "ui/components/tabs.hpp"
#include "ui/glyphs.hpp"
#include "ui/motion.hpp"
#include "ui/widgets.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <atomic>
#include <chrono>
#include <deque>
#include <memory>
#include <optional>
#include <mutex>
#include <span>
#include <string>
#include <thread>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <sys/stat.h>

namespace hui::concepts
{

using i18n::tr;
using i18n::trf;

namespace
{

using gfx::Color;
using gfx::Rect;
using library::Title;

constexpr float kMargin = 96.0f;
constexpr float kTabsTop = 204.0f;
constexpr float kTabEdge = 76.0f;     // room for L1 (and R1 after the tabs)
constexpr float kTabsWidth = 1180.0f; // the tab bar between them
// ORION's title ID since 01.103.000. Another app had PPSA99061 in a catalog
// first, so ORION moved: an ORION still on PPSA99061 installs a release built
// as PPSA99062 beside itself, the player deletes the old tile and opens the
// new one (everything else lives in /data/orion and comes along).
constexpr const char *kNextTitleId = "PPSA99062";
constexpr float kSortWidth = 330.0f; // the sort picker in the header
constexpr float kViewWidth = 250.0f; // the view picker, left of it
constexpr float kGridTop = 280.0f;
constexpr float kSubTop = 262.0f; // the systems' row under the Emulators tab
constexpr float kSubRoom = 56.0f; // how far the covers move down for it
constexpr const char *kEmulatorsTab = orion::kEmulatorsTabKey; // its key
constexpr const char *kHiddenTab = orion::kHiddenTabKey;       // the titles the player hid, last
constexpr float kContinueRoom = 196.0f;    // the Continue playing row over the All tab's covers
constexpr std::size_t kContinueCount = 10; // titles in it
constexpr float kGridBottom = 972.0f;
constexpr float kFullBottom = 1044.0f; // and in the full screen view, which has no buttons there
// A case's place in it, and the room between two: the case in focus, the one
// either side whole and the next cut by the edge of the screen. Wide boxes,
// which reach out of their places, have smaller ones further apart.
constexpr float kFullCase = 490.0f;
constexpr float kFullGap = 26.0f;
constexpr float kFullWideCase = 446.0f;
constexpr float kFullWideGap = 78.0f;
constexpr float kWidestCase = 1.25f; // of its place's width, on the shelf of 3D cases
// Seven columns keep two whole rows in view: going down a row moves the focus
// first and the page after it. So do eight of tall cases and five of wide
// boxes, but for tall ones under a second row of tabs: there the next row of
// covers looks in at the bottom.
constexpr int kColumns = 7;
constexpr float kGap = 28.0f; // between them
// ORION's helper programs, in its own folder (Library::own_file): the launch
// helper, and the console's ELF loader they are sent to.
constexpr const char *kLauncherPath = "assets/payloads/orion-launcher.elf";
constexpr int kLoaderPort = orion::kLoaderPort;
// The rest-mode watcher, which ORION sends itself (payload/resume).
constexpr const char *kResumePath = "assets/payloads/orion-resume.elf";
// The reader of the system's play time, sent once as ORION starts (payload/playtime).
constexpr const char *kPlaytimePath = "assets/payloads/orion-playtime.elf";
// The go-between that hands a package to the console's installer (payload/pkginstall).
constexpr const char *kPkgInstallPath = "assets/payloads/orion-pkginstall.elf";
// The server that shares the console's drives with PCs (payload/smbshare).
constexpr const char *kSmbSharePath = "assets/payloads/orion-smbshare.elf";
// The launch helper reads a request of 4 KiB; a game's path is one line of it.
constexpr std::size_t kMaxRequestPath = 1024;
// The FTP server payload players commonly run (ftpsrv): it can read what
// ORION's sandbox cannot, the system's copies of home-screen pictures.
constexpr int kFtpPort = 2121;
// Continue's config for one start, as RetroArch sees it (its folder is /app0).
constexpr const char *kContinueConfig = "/app0/orion-continue.cfg";
// The band down the left of an older Game Boy Advance box, as a share of its width.
constexpr float kGbaBand = 0.2f;

// How long Circle is held to close ORION.
constexpr float kHoldToExit = 1.2f;
// How long a note stays that says what starts, or why ORION closes.
constexpr float kStartNote = 6.0f;
// Seconds a package's drive has not given any of it: Activity says so, then a
// note does (a line that dropped for a moment is no news).
constexpr int kTroubleShown = 5;
constexpr int kTroubleTold = 20;
// Why a game's save was not brought from RomM (reasons.cpp).
constexpr const char *kOtherDownload = "another game is still downloading";
// The search panel sits under the first row of covers, so the results of
// what is typed stay in view above it.
constexpr Rect kSearchPanel{544.0f, 590.0f, 832.0f, 378.0f};
constexpr Rect kSearchField{560.0f, 606.0f, 800.0f, 56.0f};
constexpr Rect kKeysRect{560.0f, 670.0f, 800.0f, 290.0f};

// The built-in shelves, by the key library.json remembers them with.
struct Shelf
{
    const char *key;
    const char *name;
};
constexpr Shelf kShelves[] = {
    {"all", i18n::marked("All")},
    {"games", i18n::marked("Games")},
    {"homebrew", i18n::marked("Homebrew")},
    {"media", i18n::marked("Media")},
    {"favourites", i18n::marked("Favourites")},
};

// In the order of orion::kSortKeys.
enum class Sort : int
{
    name,
    name_reversed,
    recent,
    platform,
    tag,
    played,
    most_played,
    largest,
    smallest,
    custom,
};

// Sizes as Activity words them (orion/activity_panel.hpp).
using orion::megabytes;
using orion::size_text;

// What the on-screen keyboard is typing into (orion/text_entry.hpp).
using orion::Typing;

// The tags of the menu items (orion/title_menu.hpp).
using namespace orion::menu_tags;

// The picture browser shows this many folders and pictures at a time: a
// folder may hold hundreds, a long way to scroll in a menu.
constexpr int kPickPage = 10;
// The menus of the player's tabs and labels show this many at a time, with
// Back… and More… around them and room left for the menu's other rows
// (issue #33: past the first page, tabs could not be chosen at all).
constexpr int kMenuPage = 8;

// Which paged menu Back… and More… turn the page of.
enum class PagedMenu : std::uint8_t
{
    none,
    move,    // Move to tab…
    copy,    // Also show in…
    label,   // Label…
    machine, // Console…: one maker's
    place,   // where a new tab goes
};
constexpr std::size_t kPickMost = 1500; // entries read from one folder

constexpr const char *kTechniques[] = {
    "Reads the console's library the way ShadowMountPlus does: folders, images, icon cache",
    "Shelves from the metadata itself: DRM-free titles are homebrew, the Media area is media",
    "Custom tabs and placements, the last tab and the sort kept in library.json",
    "A look edited live in Settings and kept in theme.json, over any base theme",
    "Live search from the on-screen keyboard; the grid filters as you type",
    "Launches through a helper payload, since a title cannot start while ORION is in front",
    "Logs every launch step, ORION's and the helper's, to launch.txt",
};

constexpr app::TourStep kTour[] = {
    // The background as it is; with a picture of the player's
    // (HUI_BACKGROUND) and an effect (HUI_PREFS), the weather twice, moving.
    {0.3f, 0, Direction::none, "wallpaper"},
    {0.5f, 0, Direction::none, "wallpaper-later"},
    {0.5f, 0, Direction::right},
    {0.2f, 0, Direction::right},
    {0.2f, 0, Direction::right},
    {0.6f, 0, Direction::none, "backdrop-loading"},
    {1.2f, 0, Direction::none, "backdrop"},
    {0.2f, 0, Direction::right},
    {0.2f, 0, Direction::right},
    {1.6f, 0, Direction::none, "backdrop-icon"},
    {0.2f, 0, Direction::left},
    {0.2f, 0, Direction::left},
    {0.2f, 0, Direction::left},
    {0.2f, 0, Direction::left},
    {0.4f, action_bit(Action::jump_next)},
    {0.6f, action_bit(Action::jump_next), Direction::none, "games"},
    {0.6f, action_bit(Action::west), Direction::none, "homebrew"},
    {0.5f, action_bit(Action::jump_prev)},
    {0.3f, action_bit(Action::jump_prev)},
    // Up from the first row: the sort picker, then its list; Circle closes
    // it and down goes back to the covers.
    {0.3f, 0, Direction::up},
    {0.6f, 0, Direction::none, "sort-focus"},
    {0.3f, action_bit(Action::confirm)},
    {0.7f, 0, Direction::none, "sort-open"},
    {0.3f, action_bit(Action::back)},
    {0.3f, 0, Direction::down},
    {0.6f, action_bit(Action::menu), Direction::none, "favourite"},
    {0.6f, action_bit(Action::back), Direction::none, "title-menu"},
    // Details… opens the title's page; Circle closes it.
    {0.4f, action_bit(Action::menu)},
    {0.3f, 0, Direction::down},
    {0.3f, action_bit(Action::confirm)},
    {0.9f, 0, Direction::none, "details"},
    {0.5f, action_bit(Action::back)},
    // Cross launches: on a PC the card says it needs the console.
    {0.4f, action_bit(Action::confirm)},
    {0.7f, 0, Direction::none, "launch"},
    // The launch scene (shown on a PC too): the game out of its case, then
    // into its machine; then the library again.
    {0.6f, 0, Direction::none, "launch-lifting"},
    {0.55f, 0, Direction::none, "launch-loading"},
    {0.35f, 0, Direction::none, "launch-lit"},
    {1.0f, 0, Direction::none},
    // Settings: the sections, the list of tabs, the last tab's page (the PS2
    // tab with RetroArch installed), then Appearance; Circle twice closes it.
    {0.4f, action_bit(Action::r3)},
    {0.9f, 0, Direction::none, "settings"},
    {0.3f, action_bit(Action::jump_next)},
    {0.2f, 0, Direction::right},
    {0.12f, 0, Direction::down},
    {0.12f, 0, Direction::down},
    {0.12f, 0, Direction::down},
    {0.12f, 0, Direction::down},
    {0.12f, 0, Direction::down},
    {0.12f, 0, Direction::down},
    {0.12f, 0, Direction::down},
    {0.12f, 0, Direction::down},
    {0.12f, 0, Direction::down}, // past Group emulator tabs
    {0.7f, 0, Direction::none, "settings-tabs"},
    {0.3f, action_bit(Action::confirm)},
    {0.8f, 0, Direction::none, "settings-tab-page"},
    {0.2f, action_bit(Action::back)},
    {0.2f, action_bit(Action::back)},
    // Labels: New label, then every label with how it shows; the first
    // one's page.
    {0.3f, action_bit(Action::jump_next)},
    {0.2f, 0, Direction::right},
    {0.7f, 0, Direction::none, "settings-labels"},
    {0.12f, 0, Direction::down},
    {0.3f, action_bit(Action::confirm)},
    {0.8f, 0, Direction::none, "settings-label-page"},
    {0.2f, action_bit(Action::back)},
    {0.2f, action_bit(Action::back)},
    // Emulators: Scan, every emulator found, then the first installed one's
    // page (its game folders; the rows of ones not installed are skipped).
    {0.3f, action_bit(Action::jump_next)},
    {0.2f, 0, Direction::right},
    {0.8f, 0, Direction::none, "settings-emulators"},
    // RomM: its server, pairing and games, and the key page's code.
    {0.2f, action_bit(Action::back)},
    {0.3f, action_bit(Action::jump_next)},
    {0.2f, 0, Direction::right},
    {0.8f, 0, Direction::none, "settings-romm"},
    // Network drives: add one here or from a phone (the key page's code).
    {0.2f, action_bit(Action::back)},
    {0.3f, action_bit(Action::jump_next)},
    {0.2f, 0, Direction::right},
    {0.8f, 0, Direction::none, "settings-network"},
    // Storage, next: the drives first (two invented ones on a PC), then the
    // folders.
    {0.2f, action_bit(Action::back)},
    {0.3f, action_bit(Action::jump_next)},
    {0.2f, 0, Direction::right},
    {0.8f, 0, Direction::none, "settings-storage"},
    {0.2f, action_bit(Action::back)},
    {0.3f, action_bit(Action::jump_next)},
    {0.2f, 0, Direction::right},
    {0.8f, 0, Direction::none, "settings-appearance"},
    // A theme for this tab alone (past ORION, the first), seen at once
    // beside the panel, then back to the theme every tab wears.
    {0.2f, 0, Direction::right},
    {0.2f, 0, Direction::right},
    {0.9f, 0, Direction::none, "settings-appearance-live"},
    {0.2f, 0, Direction::left},
    {0.2f, 0, Direction::left},
    // The themes players shared: two rows down, its page, and back.
    {0.2f, 0, Direction::down},
    {0.2f, 0, Direction::down},
    {0.2f, action_bit(Action::confirm)},
    {0.9f, 0, Direction::none, "settings-themes"},
    {0.2f, action_bit(Action::back)},
    {0.2f, 0, Direction::up},
    {0.2f, 0, Direction::up},
    {0.2f, action_bit(Action::back)},
    {0.3f, action_bit(Action::jump_next)},
    {0.2f, 0, Direction::right},
    {0.8f, 0, Direction::none, "settings-sound"},
    {0.2f, action_bit(Action::back)},
    {0.3f, action_bit(Action::jump_next)},
    {0.2f, 0, Direction::right},
    {0.8f, 0, Direction::none, "settings-system"},
    // About: the version, updates, and the logs to share with their code.
    {0.2f, action_bit(Action::back)},
    {0.3f, action_bit(Action::jump_next)},
    {0.2f, 0, Direction::right},
    {0.8f, 0, Direction::none, "settings-about"},
    // What's new, from About (up from Check now): it closes Settings, and
    // Circle closes it.
    {0.2f, 0, Direction::up},
    {0.2f, 0, Direction::up},
    {0.2f, 0, Direction::up},
    {0.2f, 0, Direction::up},
    {0.2f, action_bit(Action::confirm)},
    {1.2f, 0, Direction::none, "whats-new"},
    {0.5f, action_bit(Action::back)},
    {0.6f, action_bit(Action::north)},
    {0.7f, 0, Direction::none, "search"},
    // Type "re": down to the letters, along to r, then back to e.
    {0.15f, 0, Direction::down},
    {0.15f, 0, Direction::right},
    {0.15f, 0, Direction::right},
    {0.15f, 0, Direction::right},
    {0.2f, action_bit(Action::confirm)},
    {0.15f, 0, Direction::left},
    {0.2f, action_bit(Action::confirm)},
    {0.6f, action_bit(Action::menu), Direction::none, "typed"},
    {0.6f, 0, Direction::none, "filtered"},
    // On to the emulated systems' tabs, past the five shelves.
    {0.2f, action_bit(Action::back)},
    {0.2f, action_bit(Action::jump_next)},
    {0.2f, action_bit(Action::jump_next)},
    {0.2f, action_bit(Action::jump_next)},
    {0.2f, action_bit(Action::jump_next)},
    {0.3f, action_bit(Action::jump_next)},
    {0.7f, 0, Direction::none, "system-tab"},
    {0.2f, action_bit(Action::jump_prev)},
    {0.2f, action_bit(Action::jump_prev)},
    {0.2f, action_bit(Action::jump_prev)},
    {0.2f, action_bit(Action::jump_prev)},
    {0.2f, action_bit(Action::jump_prev)},
    // Circle clears the search; held, it starts closing ORION (not long
    // enough here to finish).
    {0.1f, action_bit(Action::back)},
    {0.8f, 0, Direction::none, "hold-exit", 0.0f, 0.0f, action_bit(Action::back)},
    // Last, as nothing after it may depend on the view: Cases, from the View
    // picker (left of the sort's; Default, Grid, then Cases), a PS4 case
    // focused, then a PS5 one two to the right.
    {0.6f, 0, Direction::up},
    {0.2f, 0, Direction::left},
    {0.3f, action_bit(Action::confirm)},
    {0.2f, 0, Direction::down},
    {0.2f, 0, Direction::down},
    {0.3f, action_bit(Action::confirm)},
    {0.3f, 0, Direction::down},
    {1.0f, 0, Direction::none, "cases"},
    {0.3f, 0, Direction::right},
    {0.3f, 0, Direction::right},
    {1.0f, 0, Direction::none, "cases-ps5"},
    // The right stick turns the case in focus: half way, then all the way
    // (to its back when it has one); let go, it swings back.
    {.wait = 0.6f, .capture = "cases-turning", .stick2_x = 0.5f},
    {.wait = 0.6f, .capture = "cases-turned", .stick2_x = 1.0f},
    {.wait = 0.6f},
    // The full screen view, by its switch in Settings (the touchpad belongs
    // to the shell here): the third row of the first section. The shelf without
    // the bars, and the tabs over it; then its other layout, by the row under
    // the switch: one row of games, with a title's buttons and its menu. Then
    // both as they were.
    {0.3f, action_bit(Action::r3)},
    {0.2f, 0, Direction::right},
    {0.2f, 0, Direction::down},
    {0.2f, 0, Direction::down},
    {0.4f, action_bit(Action::confirm)},
    {0.2f, action_bit(Action::back)},
    {0.2f, action_bit(Action::back)},
    {2.0f, 0, Direction::none, "full-screen"},
    {0.2f, 0, Direction::up},
    {0.8f, 0, Direction::none, "full-screen-tabs"},
    {0.2f, action_bit(Action::back)},
    {0.3f, action_bit(Action::r3)},
    {0.2f, 0, Direction::right},
    {0.2f, 0, Direction::down},
    {0.2f, 0, Direction::down},
    {0.2f, 0, Direction::down},
    {0.2f, 0, Direction::right},
    {0.4f, 0, Direction::right},
    {0.2f, action_bit(Action::back)},
    {0.2f, action_bit(Action::back)},
    {2.0f, 0, Direction::none, "full-screen-row"},
    {0.2f, 0, Direction::right},
    {0.2f, 0, Direction::down},
    {1.6f, 0, Direction::none, "full-screen-play"},
    {0.2f, 0, Direction::right},
    {0.2f, action_bit(Action::confirm)},
    {0.6f, 0, Direction::none, "full-screen-menu"},
    {0.2f, action_bit(Action::back)},
    {0.2f, action_bit(Action::back)},
    {0.3f, action_bit(Action::r3)},
    {0.2f, 0, Direction::right},
    {0.2f, 0, Direction::down},
    {0.2f, 0, Direction::down},
    {0.2f, 0, Direction::down},
    {0.2f, 0, Direction::left},
    {0.4f, 0, Direction::left},
    {0.2f, action_bit(Action::back)},
    {0.2f, action_bit(Action::back)},
    {0.3f, action_bit(Action::r3)},
    {0.2f, 0, Direction::right},
    {0.2f, 0, Direction::down},
    {0.2f, 0, Direction::down},
    {0.4f, action_bit(Action::confirm)},
    {0.2f, action_bit(Action::back)},
    {0.2f, action_bit(Action::back)},
};

// iOS-like clear glass for the search keyboard: keys of frosted white at low
// opacity with white lettering, the focused one lit almost solid white, and
// no tint from the page, so it floats over the sky instead of sitting on it.
// For a glass theme with a dark page (clear_keys); on a light one its white
// is lost, and a theme without glass would show the page through it.
ui::Theme clear_glass(const ui::Theme &base)
{
    ui::Theme t = base;
    t.surface = Color::rgb(0xffffff, 0.1f);
    t.surface_high = Color::rgb(0xffffff, 0.16f);
    t.secondary = Color::rgb(0xffffff, 0.12f);
    t.on_secondary = Color::rgb(0xffffff);
    t.text = Color::rgb(0xffffff);
    t.text_muted = Color::rgb(0xffffff, 0.72f);
    t.primary = Color::rgb(0xffffff, 0.92f);
    t.on_primary = Color::rgb(0x0a0c16);
    t.accent = Color::rgb(0xffffff);
    t.outline = Color::rgb(0xffffff, 0.16f);
    t.focus = Color::rgb(0xffffff);
    t.light = Color::rgb(0xffffff, 0.34f);
    t.shadow = Color::rgb(0x000000, 0.25f);
    return t;
}

// h, s and v in 0..1.
Color hsv(float h, float s, float v)
{
    const float sector = h * 6.0f;
    const float chroma = v * s;
    const float x = chroma * (1.0f - std::fabs(std::fmod(sector, 2.0f) - 1.0f));
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    switch (static_cast<int>(sector) % 6)
    {
    case 0:
        r = chroma, g = x;
        break;
    case 1:
        r = x, g = chroma;
        break;
    case 2:
        g = chroma, b = x;
        break;
    case 3:
        g = x, b = chroma;
        break;
    case 4:
        r = x, b = chroma;
        break;
    default:
        r = chroma, b = x;
        break;
    }
    const float m = v - chroma;
    return Color{r + m, g + m, b + m, 1.0f};
}

// FNV-1a of the ID, then a finaliser: IDs differ only in their last digits,
// and without the mixing neighbouring IDs land on neighbouring hues.
Color hashed_color(const std::string &id, float saturation, float value)
{
    std::uint32_t hash = 2166136261u;
    for (char c : id)
        hash = (hash ^ static_cast<unsigned char>(c)) * 16777619u;
    hash ^= hash >> 16;
    hash *= 0x7feb352du;
    hash ^= hash >> 15;
    hash *= 0x846ca68bu;
    hash ^= hash >> 16;
    const float hue = static_cast<float>(hash % 360u) / 60.0f;
    const float chroma = value * saturation;
    const float x = chroma * (1.0f - std::fabs(std::fmod(hue, 2.0f) - 1.0f));
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    switch (static_cast<int>(hue))
    {
    case 0:
        r = chroma, g = x;
        break;
    case 1:
        r = x, g = chroma;
        break;
    case 2:
        g = chroma, b = x;
        break;
    case 3:
        g = x, b = chroma;
        break;
    case 4:
        r = x, b = chroma;
        break;
    default:
        r = chroma, b = x;
        break;
    }
    const float m = value - chroma;
    return Color{r + m, g + m, b + m, 1.0f};
}

// emulator: the app that plays a game for an emulator ("RetroArch").
// A RomM game's file is on the console once it was played (downloaded).
bool game_file_here(const std::string &path)
{
    struct stat info = {};
    return !path.empty() && ::stat(path.c_str(), &info) == 0;
}

// files: for the covers of a whole tab, which would ask the file system of
// each game in turn (orion/files_here.hpp); nullptr for one title.
std::string describe(const Title &title, const std::string &emulator, orion::FilesHere *files)
{
    if (title.is_rom() && !title.remote.empty() &&
        !(files != nullptr ? files->has(title.path) : game_file_here(title.path)))
        return library::short_system_name(title.system) + "  ·  " +
               (title.remote.rfind(orion::kShareScheme, 0) == 0 ? tr("On a network drive")
                                                                : tr("On RomM"));
    if (title.is_rom())
        return library::short_system_name(title.system) + "  ·  " + emulator;
    std::string text = library::platform_name(title.platform);
    if (!text.empty())
        text += "  ·  ";
    text += title.source == library::Source::image       ? tr("Image")
            : title.source == library::Source::installed ? tr("Installed")
            : title.source == library::Source::payload   ? tr("ELF program")
                                                         : tr("Folder");
    return text;
}

const char *shelf_name(library::Shelf shelf)
{
    switch (shelf)
    {
    case library::Shelf::games:
        return i18n::marked("Game");
    case library::Shelf::homebrew:
        return i18n::marked("Homebrew");
    case library::Shelf::media:
        return i18n::marked("Media");
    }
    return "";
}

// In the order of orion::kViewKeys.
enum class View : int
{
    grid,
    cases,
    list,
};

View view_of(const std::string &key)
{
    for (int i = 0; i < orion::kViewCount; ++i)
    {
        if (key == orion::kViewKeys[i])
            return static_cast<View>(i);
    }
    return View::grid;
}

Sort sort_of(const std::string &key)
{
    for (int i = 0; i < orion::kSortCount; ++i)
    {
        if (key == orion::kSortKeys[i])
            return static_cast<Sort>(i);
    }
    return Sort::name;
}

// A colour brighter by a factor, for clouds drawn from the nebula's colours.
Color lifted(Color colour, float factor)
{
    return Color{std::min(1.0f, colour.r * factor), std::min(1.0f, colour.g * factor),
                 std::min(1.0f, colour.b * factor), 1.0f};
}

// A menu row with just a label (MenuItem holds strings, so it is filled field
// by field rather than brace-initialised in part).
ui::MenuItem menu_item(std::string label)
{
    ui::MenuItem item;
    item.label = std::move(label);
    return item;
}

class Library final : public app::Concept
{
  public:
    explicit Library(app::Context &context)
        : context_(context), own_id_(read_own_title_id(context.library.app_dir)),
          prefs_(orion::load_prefs(context.library.state_dir, context.library.drives_root)),
          favourites_(library::load_favourites(context.library.state_dir)),
          plays_(load_plays(context.library)), sizes_(orion::read_sizes(context.library.state_dir))
    {
        tabs_.style.kind = ui::TabKind::pill;
        tabs_.style.height = 52.0f;
        tabs_.style.text_size = 21.0f;
        tabs_.style.badge_size = 16.0f;
        tabs_.style.padding = 20.0f;
        tabs_.style.give = 9.0f;
        tabs_.style.on_page = true;
        tabs_.style.focus_ring = false;
        // The systems, when they share the Emulators tab: a lighter row.
        subtabs_.style.kind = ui::TabKind::underline;
        subtabs_.style.track = false;
        subtabs_.style.height = 42.0f;
        subtabs_.style.text_size = 19.0f;
        subtabs_.style.badge_size = 14.0f;
        subtabs_.style.padding = 16.0f;
        subtabs_.style.give = 7.0f;
        subtabs_.style.thickness = 3.0f;
        subtabs_.style.on_page = true;
        subtabs_.style.focus_ring = false;
        tabs_look_ = tabs_.style;
        subtabs_look_ = subtabs_.style;

        // The tab's order, at the header's right.
        sort_.style.label = ui::SelectLabel::none;
        sort_.style.field_height = 50.0f;
        sort_.style.value_size = 22.0f;
        sort_.style.padding = 18.0f;
        sort_.style.on_page = true;
        sort_.style.max_rows = 7;
        sort_.style.row_height = 52.0f;
        sort_.style.option_size = 22.0f;
        sort_.set_bounds({gfx::kVirtualWidth - kMargin - kSortWidth, 132.0f, kSortWidth, 50.0f});
        // A list wider than its field grows away from the screen's edge.
        const Rect lists{kMargin, 0.0f, gfx::kVirtualWidth - 2.0f * kMargin,
                         gfx::kVirtualHeight - 60.0f};
        sort_.set_limits(lists);
        view_pick_.style = sort_.style;
        view_pick_.style.max_rows = 4;
        view_pick_.set_bounds({sort_.bounds().x - 16.0f - kViewWidth, 132.0f, kViewWidth, 50.0f});
        view_pick_.set_limits(lists);

        grid_.style.columns = kColumns;
        grid_.style.gap_x = kGap;
        grid_.style.gap_y = 30.0f;
        // Every edge refuses, as the home screen's own grids do, but the top
        // one: up from the first row goes to the sort picker.
        grid_.style.wrap = ui::GridWrap::none;
        grid_.style.exits.up = true;
        grid_.style.card.title_size = 22.0f;
        grid_.style.card.subtitle_size = 17.0f;
        grid_.style.card.badge_corner = ui::CardCorner::top_right;
        grid_.style.card.glow = true;
        grid_.art = [this](ui::Canvas &canvas, const Rect &art, float radius,
                           const ui::CardItem &item, float focus)
        {
            if (view() == View::cases)
                draw_case(canvas, art, item, focus);
            else
                draw_art(canvas, art, radius, item, focus);
        };
        grid_.art_place = [this](const ui::CardItem &item, const Rect &art)
        { return view() == View::cases ? case_place(item, art) : cover_place(item, art); };
        grid_card_ = grid_.style.card;
        cases_.art = grid_.art;
        cases_.art_place = grid_.art_place;
        // No banner on the small covers of the full screen view: what the one
        // in focus is stands under its picture.
        full_.tiles.art = [this](ui::Canvas &canvas, const Rect &art, float radius,
                                 const ui::CardItem &item, float focus)
        { draw_art(canvas, art, radius, item, focus, false); };
        full_.tiles.art_place = grid_.art_place;
        // Continue playing: small covers in a row, the name under each.
        continue_.style.title_size = 20.0f;
        continue_.style.title_gap = 10.0f;
        continue_.style.counter = false;
        continue_.style.item_width = 118.0f;
        continue_.style.gap = 20.0f;
        continue_.style.peek = 0.0f;
        continue_.style.card.art_aspect = 1.0f;
        continue_.style.card.title_size = 16.0f;
        continue_.style.card.subtitle_size = 0.0f;
        continue_.style.card.text_gap = 8.0f;
        continue_.style.card.focus_scale = 1.04f;
        continue_.style.card.glow = true;
        continue_.art = grid_.art;
        continue_.art_place = grid_.art_place;

        keys_.style.bindings = ui::KeyboardBindings::standard();
        keys_.style.bindings.done = Action::menu;
        keys_.set_bounds(kKeysRect);
        keys_.on_text = [this](std::string_view utf8) { type(utf8); };
        keys_.on_backspace = [this] { erase(); };

        menu_.set_bounds({kMargin, 120.0f, gfx::kVirtualWidth - 2.0f * kMargin, 900.0f});
        menu_.style.width = kMenuWidth;
        menu_.style.backing = 0.86f; // readable over bright covers
        menu_.style.scrim = 0.25f;
        // The questions before a removal name what goes, after the warning,
        // and none of the dialog's questions has an answer cut.
        orion::style_questions(&dialog_.style);
        dialog_.measure(context_.fonts); // a question may come before the first frame
        settings_.measure(context_.fonts);

        // Every theme ORION can wear: the app's files, then the player's.
        const std::string &state = context_.library.state_dir;
        themes_.load(context_.library.themes_dir, state.empty() ? "" : state + "/themes");
        report_skipped("themes.txt", themes_.problems());
        look_ = orion::load_look(state, themes_);
        // The languages: ORION's files beside its themes, then the player's.
        {
            std::string builtin = context_.library.themes_dir;
            const std::size_t slash = builtin.rfind('/');
            builtin = slash == std::string::npos ? "lang" : builtin.substr(0, slash) + "/lang";
            languages_.load(builtin, state.empty() ? "" : state + "/lang");
            report_skipped("languages.txt", languages_.problems());
            use_language();
        }
        // A slip in one edited by hand: all that was in it would be gone.
        for (const std::string &name : orion::keep_unread(state))
            show_news(false,
                      trf("ORION could not read {0} and starts without it; it is kept as {1}",
                          {name, name + ".unread"}));
        settings_.set_themes(themes_);
        if (const char *feed = sys::on_console() ? nullptr : std::getenv("HUI_THEME_FEED"))
            catalogue_.set_source(feed);
        settings_.set_state_dir(state, context_.library.drives_root);
        find_art_folder();
        emulator_ = orion::emulator_left(context_.library, removed_ids_);
        settings_.set_emulator(emulator_);
        setup_.set_themes(themes_);
        setup_.set_emulator(emulator_);
        setup_.set_state_dir(state, context_.library.drives_root);
        setup_.set_autostart_payload(autostart_payload());
        setup_.set_background(!background_file().empty());
        // An install that ends the app leaves its last step in shares.txt.
        game_install_.set_log([dir = context_.library.state_dir](const std::string &line)
                              { orion::log_share(dir, line); });
        // Where the folder browser starts; the ones not plugged in are left out.
        set_browse_places();
        settings_.set_app_settings(context_.settings);
        settings_.set_autostart_payload(autostart_payload());
        // A console that has not been set up yet starts on the setup.
        // ORION keeps everything in /data/orion. A title's sandbox has /data
        // only when ShadowMountPlus mounts it there (its sandbox watcher,
        // backport_fakelib); without it nothing can be saved or launched,
        // and the setup would come back on every start. Say so plainly.
        data_missing_ = sys::on_console() && (context_.library.state_dir.empty() ||
                                              !save::ensure_directory(context_.library.state_dir));
        if (data_missing_)
            sys::notify(tr("ORION cannot reach /data: update ShadowMountPlus, keep its "
                           "backport_fakelib on and turn BackPork off"));
        setup_pending_ = context_.library.offer_setup && !prefs_.setup_done && !data_missing_;
        restyle();
        // ORION reopens where it was left, when asked to.
        std::string start = prefs_.reopen_last_tab ? prefs_.last_tab : std::string("all");
        apps_time_ = changed_at(apps_list()); // listed for an earlier ORION: no news
        // A removal the launch helper did while ORION was closed.
        take_remove_result();
        take_update_result();
        take_cut_short();
        tidy_update_folder();
        start_resume_watcher();
        watcher_sent_ = prefs_.reopen_after_rest;
        read_hover_music();
        take_new_title_id();
        if (!own_title_id().empty())
            settings_.set_title_id(own_title_id());
        settings_.set_grid_key(!grid_key().empty());
        show_romm_state();
        // The key page: the SteamGridDB key typed on a phone or PC; a network
        // drive added there is tried first.
        key_page_.set_share_check(sys::smb_list);
        if (sys::on_console() && !data_missing_ && !context_.library.state_dir.empty() &&
            key_page_.start(context_.library.state_dir, key_page_port()))
        {
            const std::string address = own_address();
            if (!address.empty())
                settings_.set_key_page("http://" + address + ":" + std::to_string(key_page_port()));
        }
        else if (!sys::on_console())
            settings_.set_key_page("http://192.168.1.20:" + std::to_string(orion::kKeyPagePort));
        rebuild_tabs(start);
        restyle();
        rebuild();
        panels_follow();
        // RetroArch's own files, if the launch helper could not put them back
        // after a game (library/emulators.hpp): ORION does it now. It asks the
        // helper for the others' (ask_drive_space).
        if (const library::EmulatorApp *retroarch = context_.library.emulator.app("retroarch"))
        {
            put_back(retroarch->root + "/args.txt");
            put_back(retroarch->root + "/test-run.txt");
            put_back(retroarch->root + "/config/frontend.cfg"); // earlier builds
        }
        // New games for an emulator look for their box art in the background.
        if (prefs_.auto_art && sys::on_console())
        {
            sys::art_trace("ORION started; looking for box art", true);
            start_art(false);
        }
        // Requests are read once, by a helper that cannot remove them: any
        // still here are leftovers, never to be taken for new ones.
        if (sys::on_console())
        {
            std::remove((state + "/launch-request.txt").c_str());
            std::remove((state + "/backdrop-request.txt").c_str());
        }
        request_wanted();
        context_.wallpaper_path = background_file();
        if (sys::on_console())
            request_icons();
        // Installed packages and images mounted from elsewhere.
        if (sys::on_console() && !state.empty())
            registered_.start(state, ftp_port(), context_.library.shadowmount_port);
    }

    // ---- sharper pictures for the console's titles ----
    // ShadowMountPlus keeps 128-pixel icons of the games it mounts from
    // images; the home screen has the 512-pixel icon0.png in
    // /user/appmeta/<ID>/. It is copied once, through the console's FTP
    // server, to <state>/icons/<ID>.png (or <ID>.none when there is none),
    // and shown from there (library::prefer_saved_icons). Where no FTP
    // server answers it is ORION's payload's copy that is taken
    // (<state>/system-apps, orion/registered_titles.hpp).
    std::string icon_folder() const
    {
        return context_.library.state_dir + "/icons";
    }

    void request_icons()
    {
        if (context_.library.state_dir.empty())
            return;
        std::vector<std::string> ids = orion::icons_wanted(titles(), icon_folder());
        if (!ids.empty())
            icons_waiting_ = std::move(ids); // after the backgrounds: one FTP run at a time
    }

    // False while a run is going. anew: the player asked for these
    // (Download HD picture), so a copy made before is fetched again.
    bool start_icon_copies(std::vector<std::string> ids, bool anew = false)
    {
        if (icon_copies_.running() || backdrop_copies_.running() ||
            !orion::make_directories(icon_folder()))
            return false;
        icon_ids_ = ids;
        sys::art_trace(("HD picture copies: asking about " + std::to_string(ids.size())).c_str());
        return icon_copies_.start(std::move(ids), icon_folder(), ftp_port(), {"/icon0.png"}, ".png",
                                  anew, context_.library.state_dir + "/" + orion::kSystemApps);
    }

    // Reports what a run copied, so the covers show it at once, then starts
    // the waiting run when the FTP server is free. In that order: the next
    // run takes the place of the last one's result. And only what was
    // copied: every launch goes over the copies made before, and loading
    // them all again took covers away that were already right.
    void poll_icon_copies()
    {
        if (backdrops_traced_ && !backdrop_copies_.running())
        {
            backdrops_traced_ = false;
            trace_copies("background copies", backdrop_copies_.result());
            if (backdrop_copies_.result().copied > 0)
                wide_asked_.clear(); // wide covers are made of them
        }
        if (icon_copies_.running())
            return;
        if (!icon_ids_.empty())
            report_icon_copies();
        if (backdrops_waiting_ && !backdrop_copies_.running())
            request_backdrops();
        if (!icons_waiting_.empty() && start_icon_copies(icons_waiting_))
            icons_waiting_.clear();
    }

    // A run's numbers, in art-trace.txt: what a start spends on the copies
    // made before is read there (one SIZE question each where the FTP server
    // answers it rightly, a listing each where it does not).
    static void trace_copies(const char *what, const orion::BackdropCopies::Result &done)
    {
        const std::string note =
            std::string(what) + ": " + std::to_string(done.copied) + " copied, " +
            std::to_string(done.none) + " none, " + std::to_string(done.unanswered) +
            " unanswered; copies compared by size " + std::to_string(done.sized) + ", by listing " +
            std::to_string(done.listed) + (done.server ? "" : "; no FTP server answered") +
            (done.helped > 0 ? "; " + std::to_string(done.helped) + " were the payload's" : "");
        sys::art_trace(note.c_str());
    }

    void report_icon_copies()
    {
        const orion::BackdropCopies::Result done = icon_copies_.result();
        trace_copies("HD picture copies", done);
        for (const std::string &id :
             library::icons_to_reload(context_.library, icon_ids_, done.copied_ids, icon_folder()))
        {
            new_icon(id, icon_folder() + "/" + id + ".png");
        }
        icon_ids_.clear();
        // A picture the player asked for (Download HD picture): they hear
        // how it went. A run that brought nothing used to end in silence.
        if (icon_manual_.empty())
            return;
        const Title *title = find_title(icon_manual_);
        const std::string name = title != nullptr ? title->name : icon_manual_;
        icon_manual_.clear();
        if (done.copied > 0)
            show_news(true, trf("Copied the home screen's picture of {0}", {name}),
                      audio::Cue::saved);
        else if (!done.server || done.unanswered > 0)
            show_news(false,
                      trf("The FTP server on port {0} did not answer: is one running?",
                          {std::to_string(ftp_port())}),
                      audio::Cue::error);
        else
            show_news(false, trf("The home screen has no picture of {0}", {name}),
                      audio::Cue::error);
    }

    // Where the copies of the system's pictures and songs go: ORION's own
    // folder.
    std::string backdrop_folder() const
    {
        return context_.library.state_dir + "/backdrops";
    }
    std::string song_folder() const
    {
        return context_.library.state_dir + "/sounds";
    }

    // The backgrounds and the games' own songs, which the system keeps: asked
    // for as the library opens, or when a setting that was off wants them.
    void request_wanted()
    {
        if (!sys::on_console())
            return;
        if (prefs_.game_backgrounds && !std::exchange(backdrops_asked_, true))
            request_backdrops();
        if (prefs_.title_music && !std::exchange(songs_asked_, true))
            request_songs();
    }

    // Of these titles, the ones the system has: of one installed a moment ago
    // it would say that it has no picture, which holds for hours.
    std::vector<std::string> registered_ones(std::vector<std::string> ids) const
    {
        std::erase_if(ids, [this](const std::string &id) { return arrivals_.awaited(id); });
        return ids;
    }

    // What ORION's payload is to copy of the system's own files, outside the
    // sandbox and with no FTP server (payload/playtime): "pic0 <ID>" a line.
    // It goes out as ORION opens, and again for what it was not asked before.
    void ask_payload(const std::string &what, const std::vector<std::string> &ids)
    {
        if (context_.library.state_dir.empty())
            return;
        const std::string file = context_.library.state_dir + "/system-want.txt";
        std::string want; // what it has not read yet, of this start's
        if (!payload_asked_.empty())
            save::read_file(file, &want, 1u << 20);
        bool news = false;
        for (const std::string &id : ids)
        {
            const std::string line = what + " " + id;
            if (!payload_asked_.insert(line).second)
                continue;
            want += line + "\n";
            news = true;
        }
        if (news && save::write_soon(file, want).empty())
            playtime_asked_ = -1.0f; // follow_system_play_time sends it
    }

    void request_songs()
    {
        ask_payload("snd0", registered_ones(orion::songs_wanted(titles(), song_folder())));
    }

    // Titles with no home-screen picture in their own folder get the
    // system's, fetched through the console's FTP server (orion/backdrop_copies.hpp).
    // Each title is asked about once (<ID>.png or <ID>.none), and one the
    // system had none for again after a while (orion::still_none).
    void request_backdrops()
    {
        if (context_.library.state_dir.empty())
            return;
        const std::string folder = backdrop_folder();
        std::vector<std::string> ids = registered_ones(orion::backdrops_wanted(titles(), folder));
        // ORION's payload copies them too, with no FTP server.
        ask_payload("pic0", ids);
        // One run at a time: titles that joined during one wait for its end.
        backdrops_waiting_ = backdrop_copies_.running() || icon_copies_.running();
        if (backdrops_waiting_)
            return;
        // A run that never ended (ORION closed, or worse, during it) leaves
        // its marker: then this start does without, so a failing fetch can
        // never keep ORION from opening.
        const std::string marker = folder + "/.fetching";
        struct stat info = {};
        if (::stat(marker.c_str(), &info) == 0)
        {
            std::remove(marker.c_str());
            sys::art_trace("background copies skipped: the last run did not finish");
            return;
        }
        if (!ids.empty() && orion::make_directories(folder) &&
            save::write_atomic(marker, "").empty())
        {
            sys::art_trace(
                ("background copies: asking about " + std::to_string(ids.size())).c_str());
            backdrops_traced_ = backdrop_copies_.start(std::move(ids), folder, ftp_port());
        }
    }

    const app::ConceptInfo &info() const override
    {
        static const app::ConceptInfo kInfo{
            "library",
            "Library",
            "Every title on this console, as ShadowMountPlus sees it",
            "src/concepts/library.cpp",
            audio::SoundSet::glass,
            Color::rgb(0x8fe3ff), // ORION's accent
            kTechniques,
        };
        return kInfo;
    }

    void enter() override
    {
        age_ = 0.0f;
        grid_.enter();
        full_.enter();
    }

    void update(const InputFrame &input, float dt, app::Feedback &feedback) override
    {
        // The library changed: indices into the titles are stale until
        // everything is rebuilt. It is the scan someone asked for once the
        // app has none left to do; a console searches over many frames, and
        // a new generation meanwhile is a title renamed or a game downloaded.
        if (context_.library.generation != generation_)
        {
            forget_returned();
            // A search goes by where the drives are now.
            find_art_folder();
            plays_ = load_plays(context_.library);
            if (scan_asked_ && !context_.rescan_requested && !context_.rescan_running)
            {
                scan_asked_ = false;
                emulators_scanned();
            }
            else
                library_changed();
        }
        // The song playing now, for Settings, Sound.
        if (context_.now_playing != now_playing_)
        {
            now_playing_ = context_.now_playing;
            settings_.set_now_playing(now_playing_);
            if (settings_.is_open() && settings_.section() == orion::SettingsPanel::Section::sound)
                settings_.refresh(look_, prefs_);
        }
        age_ += dt;
        bars_age_ += dt;
        clock_ += dt;
        // The weather falls over the player's own picture, as they chose;
        // over the sky only at Christmas (Settings, Christmas look).
        weather_.set_kind(on_wallpaper() ? static_cast<orion::Weather::Kind>(
                                               orion::picture_effect_index(prefs_.picture_effect))
                          : prefs_.christmas && context_.christmas ? orion::Weather::Kind::snow
                                                                   : orion::Weather::Kind::none);
        weather_.update(dt, context_.settings.reduced_motion || !shown_.motion);
        // A message waiting (the new title ID), once nothing else is up.
        if (!info_title_.empty() && after_start(1.5f) && library_on_top())
        {
            ui::DialogContent content;
            content.icon = ui::StatusKind::info;
            content.title = std::exchange(info_title_, std::string());
            content.body = std::exchange(info_body_, std::string());
            content.buttons = {{tr("OK"), ui::ButtonKind::primary, false}};
            dialog_info_ = true;
            dialog_.open(std::move(content), feedback);
        }
        update_title_music(dt);
        follow_backdrop(dt);
        poll_art();
        follow_art_drive(dt);
        follow_art_move(dt);
        poll_icon_copies();
        follow_install(feedback);
        follow_share_check(feedback);
        follow_finder(feedback);
        follow_package(feedback);
        follow_uninstall(feedback);
        follow_folder_deletes();
        follow_sizes();
        follow_program(feedback);
        follow_registered();
        const bool reduced = context_.settings.reduced_motion;
        if (reduced != reduced_)
        {
            reduced_ = reduced;
            restyle();
        }

        // Circle held on the library closes ORION, from its pickers too. A
        // press that shuts what lies over it, ends a way of its buttons, or goes
        // back to the covers of the full screen view, is spent on that, however
        // long it is held.
        const orion::ActivityNow now = activity_now();
        follow_open_jobs(now);
        activity_.set_jobs(orion::activity_jobs(now));
        const bool on_library =
            library_on_top() && !selecting_ && !arranging_ && (!full() || on_covers());
        if (on_library && input.is_pressed(Action::back))
            hold_armed_ = true;
        if (!on_library || (input.held & action_bit(Action::back)) == 0)
            hold_armed_ = false;
        hold_back_ = hold_armed_ ? hold_back_ + dt : 0.0f;
        if (hold_back_ >= kHoldToExit && !context_.exit_requested)
        {
            const auto close = [this](app::Feedback &heard)
            {
                context_.exit_requested = true;
                heard.play(audio::Cue::back);
            };
            if (!ask_before_closing(tr("Close anyway"), close, feedback))
                close(feedback);
        }

        if (setup_pending_)
        {
            setup_pending_ = false;
            // It shows a new player around. What changed since a version they
            // never had would else come up over the library once it is done.
            count_as_seen(whats_new_notes());
            setup_.open(look_, prefs_, feedback);
        }
        poll_preview(feedback);
        if (!context_.go_to.empty())
            go(std::exchange(context_.go_to, {}), feedback);
        // The library cannot be seen behind the scene of a start: what is pressed
        // meanwhile must not have opened something there, should ORION stay.
        const bool hidden = launch_scene_.running() && launch_pending_ > 0.0f;
        update_on_top(hidden ? InputFrame() : input, dt, feedback);
        // Before the page, which shows every case but the one the scene has.
        launch_scene_.update(dt);
        follow_page_ink();
        update_full_screen(dt);
        tabs_.update(dt);
        subtabs_.update(dt);
        foot_.target = foot_wanted();
        if (!room_.settled() || !foot_.settled())
        {
            const float omega = reduced ? 60.0f : 13.0f;
            room_.update(dt, omega);
            foot_.update(dt, omega);
            place_covers();
        }
        grid_.set_active(on_covers() && !continue_focus_);
        grid_.update(dt);
        continue_.set_active(on_covers() && continue_focus_);
        continue_.update(dt);
        update_cases(dt);
        update_wide();
        sort_.set_active(header_focus_ && !header_on_view_);
        sort_.update(dt);
        view_pick_.set_active(header_focus_ && header_on_view_);
        view_pick_.update(dt);
        header_refusal_.update(dt);
        update_status(dt);
        update_updates();
        update_shared_themes(dt);
        update_installer();
        // An update closes ORION: it waits for what is still on its way.
        if (update_waiting_ && library_on_top() && launch_pending_ <= 0.0f && open_jobs_.empty())
            ask_update(feedback);
        want_icons();
        keys_.update(dt);
        menu_.update(dt);
        dialog_.update(dt);
        settings_.update(dt);
        details_.update(dt);
        whats_new_.update(dt);
        activity_.update(dt);
        romm_browser_.update(dt);
        // After an update, once: what changed (orion/whats_new.hpp).
        if (!whats_new_checked_ && after_start(2.0f) && library_on_top() && info_title_.empty() &&
            launch_pending_ <= 0.0f)
        {
            whats_new_checked_ = true;
            const orion::WhatsNewNotes notes = whats_new_notes();
            if (orion::show_whats_new(notes, context_.version, prefs_.whats_new_seen,
                                      prefs_.setup_done))
                whats_new_.open(notes, feedback);
            // Seen, or nothing to see (a new install): not asked again for it.
            if (count_as_seen(notes))
                save_prefs();
        }
        follow_drive_space();
        // The console's free space for the header: the last answer at once,
        // a fresh one asked for once ORION is up.
        if (!std::exchange(space_asked_, true))
        {
            show_drive_space();
            ask_drive_space();
        }
        follow_focused_size();
        follow_system_play_time();
        follow_console_share();
        follow_romm(feedback);
        follow_shares(feedback);
        // A network drive added on a phone or PC: its games are looked for.
        if (key_page_.take_shares_changed())
        {
            refresh_shares();
            scan_added_share(feedback);
        }
        if (key_page_.take_saved())
        {
            // Either form: the SteamGridDB key, or RomM's address and a code
            // to pair with (exchanged here, where the network calls are).
            const std::string &state = context_.library.state_dir;
            const std::string key = orion::read_service_key(state, orion::kSteamGridDb);
            const std::string code = orion::read_service_key(state, orion::kRommPairCode);
            show_romm_state();
            if (key != grid_key_)
            {
                grid_key_ = key;
                settings_.set_grid_key(!grid_key_.empty());
                if (settings_.is_open())
                    settings_.refresh(look_, prefs_);
                arm_grid();
                show_news(true,
                          grid_key_.empty() ? tr("SteamGridDB key removed")
                                            : tr("SteamGridDB key saved"),
                          audio::Cue::saved);
            }
            else if (!code.empty())
            {
                orion::write_service_key(state, orion::kRommPairCode, "");
                pair_romm(code, feedback);
            }
            else
            {
                show_news(true, trf("RomM server: {0}. Now pair with it", {romm_base()}),
                          audio::Cue::saved);
            }
        }
        last_dt_ = dt;
        follow_preview();
        setup_.update(dt);
        follow_helper(dt, feedback);
        follow_scene();
        follow_medium(dt);
        launch_shown_ = std::max(0.0f, launch_shown_ - dt);
        if (launch_shown_ <= 0.0f)
            launch_news_ = launch_doing_ = false;
        tell_news(feedback);
        launch_pending_ = std::max(0.0f, launch_pending_ - dt);
        place_note(dt, reduced ? 60.0f : 14.0f);
        keyboard_shown_.target = typing_ != Typing::none ? 1.0f : 0.0f;
        keyboard_shown_.update(dt, reduced ? 60.0f : 16.0f);
    }

    void draw(app::Frame &frame) const override
    {
        const bool still = context_.settings.reduced_motion || !shown_.motion;
        const float drift = still ? 0.0f : clock_;
        frame.backdrop = theme_.backdrop;
        frame.backdrop.time = drift;
        if (frame.backdrop.mode == gfx::BackdropMode::stars)
        {
            // The star layers slide at different fractions of the camera: a
            // slow pan is enough to make the sky feel deep.
            frame.backdrop.params[0] = drift * 6.0f;
            frame.backdrop.params[1] = std::sin(drift * 0.05f) * 40.0f;
        }
        const bool own = on_wallpaper();
        if (theme_.style == ui::SurfaceStyle::glass)
        {
            if (!own)
                draw_clouds(frame.scene, drift);
            frame.glass = true;
        }
        if (own)
        {
            draw_wallpaper(frame.scene);
            weather_.draw(frame.scene);
        }
        draw_backdrop(frame.scene);
        if (!own)
            weather_.draw(frame.scene); // Christmas snow over the sky

        gfx::DrawList &list = frame.overlay;
        const std::uint32_t glass = frame.glass ? frame.glass_texture : 0;
        ui::Canvas canvas{list, context_.fonts, glass, clock_};
        ui::Painter paint(list, context_.fonts, theme_, glass);
        ui::Painter on_page(list, context_.fonts, page_theme(), glass);
        const float intro = tween::cubic_out(age_ / 0.35f);
        const float bars = tween::cubic_out(std::min(age_, bars_age_) / 0.35f);
        // The covers go in the scene, under the glass capture: every frosted
        // panel drawn over them (the keyboard, the plates) shows them blurred,
        // which is what makes the glass read as glass.
        ui::Canvas covers{frame.scene, context_.fonts, 0, clock_};
        frame.scene.push_opacity(intro);
        if (one_row())
            draw_full_scene(covers);
        else if (grid_.count() > 0 && view() == View::cases)
            cases_.draw(covers);
        else if (grid_.count() > 0)
            grid_.draw(covers);
        if (continue_shown())
            continue_.draw(covers);
        frame.scene.pop_opacity();
        list.push_opacity(bars);

        if (full())
            draw_full_screen(canvas, on_page);
        else
        {
            draw_header(list, paint);
            sort_.draw(canvas);
            view_pick_.draw(canvas);
            tabs_.draw(canvas);
            draw_tab_edges(list, paint, tabs_, ui::Button::l1, ui::Button::r1, 40.0f, false);
            if (has_subrow())
            {
                subtabs_.draw(canvas);
                draw_tab_edges(list, paint, subtabs_, ui::Button::l2, ui::Button::r2, 34.0f, true);
            }
            draw_tab_sheen(list, paint);
            draw_query(list, paint);
            if (has_title())
                draw_details(list, paint);
        }
        if (grid_.count() == 0)
            draw_empty(list, on_page);
        // A keyboard Settings asked for (a folder to type) goes over it: the
        // sheet covers the whole screen.
        // And over the RomM Games screen (its search).
        const bool over_settings =
            settings_.visible() || romm_browser_.is_open() || setup_.visible();
        // The full screen view names its buttons only while they do something
        // else than they usually do.
        if (keyboard_shown_.value > 0.01f && !over_settings)
            draw_keyboard(canvas, paint);
        else if (keyboard_shown_.value <= 0.01f && (!full() || selecting_ || arranging_))
            draw_hints(list, bare_bars() ? on_page : paint);
        if (launch_progress_)
            draw_launch_card(list, paint);
        draw_hold_to_exit(list, paint);
        sort_.draw_popover(canvas);
        view_pick_.draw_popover(canvas);
        // What lies over the library, the lowest first: update() gives the
        // input to the one on top.
        details_.draw(canvas);
        settings_.draw(canvas);
        whats_new_.draw(canvas);
        romm_browser_.draw(canvas);
        setup_.draw(canvas);
        draw_activity_badge(canvas);
        if (keyboard_shown_.value > 0.01f && over_settings)
            draw_keyboard(canvas, paint);
        activity_.draw(canvas);
        if (!launch_progress_) // a note is read over whatever is open
            draw_launch_card(list, paint);
        menu_.draw(canvas);   // it belongs to whatever it was opened over
        dialog_.draw(canvas); // a question over everything
        if (launch_scene_.running())
        {
            draw_launch_scene(canvas);
            draw_launch_card(list, paint); // again: what is starting, over the scene
            if (launch_scene_.looking())
                draw_look_hint(list, paint);
        }
        list.pop_opacity();
    }

    std::span<const app::TourStep> tour() const override
    {
        return kTour;
    }

  private:
    // ---- styling ----

    // The look's theme on every component; called when Settings changes it.
    void restyle()
    {
        shown_ = shown_look();
        theme_ = orion::themed(shown_, themes_);
        page_ink_.set_look(theme_, behind_the_page());
        // The tabs as the usual view has them; the full screen view, further
        // down, lays them out its own way.
        tabs_.style = tabs_look_;
        subtabs_.style = subtabs_look_;
        tabs_.style.theme = grid_.style.theme = menu_.style.theme = sort_.style.theme = theme_;
        dialog_.style.theme = theme_;
        dialog_.style.reduced_motion = reduced_;
        subtabs_.style.theme = theme_;
        sort_.style.reduced_motion = context_.settings.reduced_motion;
        view_pick_.style.theme = theme_;
        view_pick_.style.reduced_motion = context_.settings.reduced_motion;
        keys_.style.theme = clear_keys() ? clear_glass(theme_) : theme_;
        keys_.style.panel = clear_keys(); // else the keys lie on the field's panel
        grid_.style.card.radius = shown_.corners;
        apply_cover_shape();
        if (!shown_.chrome.cover_rim)
        {
            // The card strokes the theme's border over every picture.
            ui::Theme covers = theme_;
            covers.border = 0.0f;
            grid_.style.theme = covers;
        }
        // Plain tabs are text on the page, the active one lit and underlined,
        // as on the home screen; pills sit on a frosted track.
        const bool plain = shown_.chrome.tabs == orion::TabStyle::plain;
        tabs_.style.kind = plain ? ui::TabKind::underline : ui::TabKind::pill;
        tabs_.style.track = !plain;
        tabs_.style.text_size = plain ? 24.0f : 21.0f;
        tabs_.style.thickness = 3.0f;
        // The aurora ring replaces the theme's ring and glow on covers.
        const bool aurora = shown_.chrome.focus == orion::FocusRing::aurora;
        grid_.style.card.ring = !aurora;
        grid_.style.card.glow = !aurora;
        // The Continue playing row wears the covers' look.
        cases_.style.theme = grid_.style.theme;
        cases_.style.reduced_motion = reduced_;
        continue_.style.theme = grid_.style.theme;
        continue_.style.card.radius = shown_.corners;
        continue_.style.card.ring = !aurora;
        continue_.style.card.glow = !aurora;
        tabs_.style.reduced_motion = grid_.style.reduced_motion = keys_.style.reduced_motion =
            menu_.style.reduced_motion = continue_.style.reduced_motion = reduced_;
        settings_.set_theme(theme_, reduced_);
        setup_.set_theme(theme_, reduced_);
        details_.set_theme(theme_, reduced_);
        whats_new_.set_theme(theme_, reduced_);
        activity_.set_theme(theme_, reduced_);
        romm_browser_.set_theme(theme_, reduced_);
        if (full())
        {
            orion::FullScreen::style_tabs(&tabs_.style, &subtabs_.style);
            full_.set_theme(theme_, grid_.style.theme, grid_.style.card, reduced_);
        }
        else
        {
            // Between L1 and R1, which say there is more to either side.
            tabs_.set_bounds({kMargin + kTabEdge, kTabsTop, kTabsWidth, 56.0f});
            subtabs_.set_bounds({kMargin + kTabEdge, kSubTop, kTabsWidth, 44.0f});
            tabs_.set_focused(false);
            subtabs_.set_focused(false);
        }
        wear_page_ink();
    }

    // What stands on the page goes with the pictures behind it, whatever the
    // look (orion/page_ink.hpp); panels, menus and what lies over the library
    // keep the look's own inks.
    void follow_page_ink()
    {
        std::optional<orion::PagePicture> own;
        if (on_wallpaper())
            own = {context_.wallpaper_tones, 1.0f, orion::kOwnVeil};
        std::optional<orion::PagePicture> title;
        const float solid = prefs_.background_strength;
        if (backdrop_alpha_ > 0.0f && !row_on_picture())
        {
            // The row has veils of its own, whose thinnest place lets a third through.
            if (backdrop_drawn_.starts_with("file:"))
                title = one_row()
                            ? orion::PagePicture{context_.backdrop_tones, solid * 0.33f, {}}
                            : orion::PagePicture{context_.backdrop_tones, solid, orion::kTitleVeil};
            else if (const Title *cover = find_title(backdrop_drawn_.substr(5)); cover != nullptr)
                title = {cover->tones, solid, orion::kCoverVeil};
        }
        if (page_ink_.set_pictures(own, title, tween::smoothstep(backdrop_alpha_)))
            wear_page_ink();
    }
    void wear_page_ink()
    {
        const orion::PageInks &inks = page_ink_.inks();
        theme_.page_text = inks.text;
        theme_.page_text_muted = inks.muted;
        theme_.page_halo = inks.halo;
        theme_.page_halo_large = inks.halo_large;
        for (ui::Theme *theme :
             {&grid_.style.theme, &cases_.style.theme, &continue_.style.theme, &tabs_.style.theme,
              &subtabs_.style.theme, &sort_.style.theme, &view_pick_.style.theme})
        {
            theme->page_text = inks.text;
            theme->page_text_muted = inks.muted;
            theme->page_halo = inks.halo;
            theme->focus = inks.focus;
        }
        // The track of the tabs and the pickers' fields may let the picture
        // through, or the look's backdrop, as the glass of the bars does.
        const Color text = page_ink_.on_panel(theme_.text, theme_.surface_high);
        const Color muted = page_ink_.on_panel(theme_.text_muted, theme_.surface_high);
        const Color field = page_ink_.backed(theme_.surface_high, muted);
        bar_glass_ = page_ink_.backed(theme_.surface, theme_.text_muted);
        for (ui::Theme *theme : {&tabs_.style.theme, &subtabs_.style.theme, &sort_.style.theme,
                                 &view_pick_.style.theme})
        {
            theme->text = text;
            theme->text_muted = muted;
            theme->surface_high = field;
        }
        // The line under the open one, where the tabs are words on the page.
        for (ui::TabBar *row : {&tabs_, &subtabs_})
            row->style.theme.primary = row->style.kind == ui::TabKind::underline
                                           ? page_ink_.mark(theme_.primary)
                                           : theme_.primary;
        if (full())
            full_.set_inks(inks);
    }
    // The player's own picture is behind everything.
    bool on_wallpaper() const
    {
        return context_.wallpaper_texture != 0 && !context_.wallpaper_path.empty();
    }

    // The shape of the active tab's covers: the one chosen in Settings, else
    // the one most of its pictures have (console icons are square; box art
    // is often a tall case or a wide box).
    orion::CoverShape cover_shape() const
    {
        const std::string key = active_key();
        const orion::CoverShape chosen = prefs_.tab_cover(key);
        if (chosen != orion::CoverShape::automatic)
            return chosen;
        int square = 0;
        int portrait = 0;
        int landscape = 0;
        // The tab's titles from one walk: the rule asked of each title reads
        // the settings through every time, and this is asked at every visit
        // to a tab and whenever a picture arrives.
        for (const int index : on_active_tab())
        {
            const Title &title = titles()[static_cast<std::size_t>(index)];
            if (title.icon_width <= 0 || title.icon_height <= 0)
                continue;
            const float aspect =
                static_cast<float>(title.icon_width) / static_cast<float>(title.icon_height);
            (aspect < 0.85f ? portrait : aspect > 1.18f ? landscape : square) += 1;
        }
        if (portrait > square && portrait >= landscape)
            return orion::CoverShape::portrait;
        if (landscape > square && landscape > portrait)
            return orion::CoverShape::landscape;
        return orion::CoverShape::square;
    }

    // Tall cases want narrower columns, wide boxes wider ones, so a row of
    // covers keeps about the same weight whatever their shape.
    void apply_cover_shape()
    {
        if (view() != View::grid)
            return; // apply_view() sizes the other views
        switch (cover_shape())
        {
        case orion::CoverShape::portrait:
            grid_.style.columns = kColumns + 1;
            grid_.style.card.art_aspect = 5.0f / 7.0f;
            // Two rows of them are whole with a little more between them,
            // where the tab's own row is all there is above (kColumns).
            grid_.style.gap_x = has_subrow() || continue_shown() ? kGap : 38.0f;
            break;
        case orion::CoverShape::landscape:
            grid_.style.columns = kColumns - 2;
            grid_.style.card.art_aspect = 7.0f / 5.0f;
            grid_.style.gap_x = 32.0f; // the same
            break;
        default:
            grid_.style.columns = kColumns;
            grid_.style.card.art_aspect = 1.0f;
            grid_.style.gap_x = kGap;
            break;
        }
    }

    // The full screen view: the tabs at the top and nothing else round the
    // titles (orion/full_screen.hpp).
    bool full() const
    {
        return prefs_.full_screen;
    }
    // And in it the tab's titles are laid out as the console's home screen has
    // them, in one row, whatever view the tab has. Else they are in that view.
    bool one_row() const
    {
        return full() && prefs_.full_screen_row(active_key());
    }
    // On that row a title's own picture is the page, made as dark as light inks
    // need it. Not one that the player has faint: the look's page shows through
    // it, and stays what it is.
    bool row_on_picture() const
    {
        return one_row() && backdrop_drawn_.starts_with("file:") &&
               prefs_.background_strength >= 0.5f;
    }
    // The lightest there is behind that row's veils. Through a picture that the
    // player has a little faint shows the page, or their own picture.
    Color lightest_behind_the_row() const
    {
        Color under = theme_.page;
        const Color own = Color::rgb(context_.wallpaper_tones.light);
        const Color black = Color::rgb(0x000000);
        if (on_wallpaper() && ui::contrast_ratio(own, black) > ui::contrast_ratio(under, black))
            under = own;
        return gfx::mix({under.r, under.g, under.b, 1.0f},
                        Color::rgb(context_.backdrop_tones.light), prefs_.background_strength);
    }
    // While one is there, the letters written have the edge that words on the
    // page need: ui::Theme::page_halo, or page_halo_large for a title.
    class OnThePage
    {
      public:
        OnThePage(gfx::DrawList &list, Color halo) : list_(list)
        {
            list_.push_text_halo(halo);
        }
        ~OnThePage()
        {
            list_.pop_text_halo();
        }
        OnThePage(const OnThePage &) = delete;
        OnThePage &operator=(const OnThePage &) = delete;

      private:
        gfx::DrawList &list_;
    };
    // What stands on the page itself is drawn in this theme: the look's, or
    // the full screen view's, whose page a picture may have turned dark.
    const ui::Theme &page_theme() const
    {
        return full() ? full_.style.theme : theme_;
    }
    // Words and marks in the look's accent there, and what they stand on.
    Color page_accent() const
    {
        return full() ? full_.style.theme.accent : page_ink_.inks().accent;
    }
    Color page_ground() const
    {
        return full() ? full_.ground() : page_ink_.inks().ground;
    }
    // The covers, or Continue playing over them, have the focus: not the
    // pickers, nor the tabs, the icons and the buttons the full screen view has
    // round them.
    bool on_covers() const
    {
        return full() ? full_.zone() == orion::FullScreen::Zone::tiles : !header_focus_;
    }

    // The view of the active tab: its own, else the Library's. The full screen
    // view's one row is filled as the grid is.
    View view() const
    {
        if (one_row())
            return View::grid;
        const std::string own = prefs_.tab_view(active_key());
        return view_of(own.empty() ? prefs_.view : own);
    }

    // Whether the covers go down to the foot of the screen: in the full screen
    // view, but while it says there what the buttons do (foot_).
    float foot_wanted() const
    {
        return full() && !selecting_ && !arranging_ ? 1.0f : 0.0f;
    }

    // Where the covers are: under the tabs and the row of those inside one, or
    // under Continue playing on All, and down to the buttons. In the full
    // screen view (room_) the tabs are at the top of the screen and there are
    // no buttons.
    void place_covers()
    {
        const float in = room_.value;
        const bool inner = has_subrow();
        const float usual = kGridTop + (inner ? kSubRoom : 0.0f);
        const float full = orion::FullScreen::under_tabs(inner);
        const float above = continue_shown() ? kContinueRoom : 0.0f;
        const float top = tween::lerp(usual, full, in) + above;
        const float foot = tween::lerp(kGridBottom, kFullBottom, foot_.value);
        const float width = gfx::kVirtualWidth - 2.0f * kMargin;
        grid_.set_bounds({kMargin, top, width, foot - top});
        grid_.style.run_on = (gfx::kVirtualHeight - kFullBottom) * foot_.value;
        continue_.set_bounds({kMargin, top - kContinueRoom - 6.0f, width, kContinueRoom});
        if (view() != View::cases)
            return;
        // The cases are as large as the room allows; in the full screen view
        // not so large that the third one either side is out of it, which goes
        // on past the edge of the screen there.
        const float grow = cases_.style.card.focus_scale;
        const auto sized = [&](float width_of, float words)
        {
            ui::CarouselStyle &shelf = cases_.style;
            shelf.item_width = width_of;
            shelf.card.title_size = grid_.style.card.title_size * words;
            shelf.card.subtitle_size = grid_.style.card.subtitle_size * words;
            return ui::card_height(shelf.card, width_of) * grow;
        };
        constexpr float kAny = 100.0f;
        const float words = sized(kAny, 1.0f) / grow - kAny / cases_.style.card.art_aspect;
        const float tall = (kGridBottom - usual - 48.0f) / grow - words;
        const float place = tween::lerp(kFullCase, kFullWideCase, shelf_wide_);
        const float height =
            sized(tween::lerp(std::min(tall * cases_.style.card.art_aspect, 540.0f), place, in),
                  tween::lerp(1.0f, 1.25f, in));
        cases_.style.gap = tween::lerp(70.0f, tween::lerp(kFullGap, kFullWideGap, shelf_wide_), in);
        const float side = kMargin * (1.0f - in);
        const float middle = (full + kFullBottom - height) * 0.5f;
        cases_.set_bounds({side, tween::lerp(usual, middle, in), gfx::kVirtualWidth - 2.0f * side,
                           tween::lerp(kGridBottom - usual, height, in)});
    }

    // The grid as the view wants it. Cases: one row of three big cases,
    // centred, as tall as the room under the tabs allows, scrolled a row at a
    // time. List: one wide row per title, drawn by draw_row().
    void apply_view()
    {
        grid_.style.card.text = grid_card_.text;
        grid_.style.card.focus_scale = grid_card_.focus_scale;
        grid_.style.card.radius = shown_.corners;
        grid_.style.cell_width = 0.0f;
        grid_.style.cell_height = 0.0f;
        grid_.style.padding = -1.0f;
        grid_.style.gap_x = kGap;
        grid_.style.gap_y = 30.0f;
        grid_.content = nullptr;
        switch (view())
        {
        case View::cases:
        {
            // A shelf, not a grid: the case in focus in the middle, larger,
            // the one before and after either side; left and right turn it.
            // The grid keeps the order and the focus, out of sight.
            cases_.style.mode = ui::CarouselMode::centered;
            cases_.style.card = grid_.style.card;
            cases_.style.card.art_aspect = 0.79f; // a disc case, 135 x 170
            cases_.style.card.focus_scale = 1.1f; // the case in focus
            cases_.style.card.badge_corner = ui::CardCorner::top_right;
            // A case stands in the middle of its place, whatever its width:
            // so does its name.
            cases_.style.card.align = gfx::Align::center;
            cases_.style.counter = false;
            cases_.style.neighbour_fade = 0.0f; // they darken themselves (night_over)
            cases_.style.edge_fade = 0.6f;
            cases_.style.peek = 0.0f;
            break;
        }
        case View::list:
            grid_.style.columns = 1;
            grid_.style.cell_height = 92.0f;
            grid_.style.gap_y = 12.0f;
            grid_.style.card.focus_scale = 1.0f;
            grid_.style.card.radius = std::min(shown_.corners, 18.0f);
            grid_.content = [this](ui::Canvas &canvas, const Rect &cell, const ui::CardItem &item,
                                   int, float focus) { draw_row(canvas, cell, item, focus); };
            break;
        default:
            apply_cover_shape();
            break;
        }
        place_covers();
    }

    // A tab the player gave wide covers (Landscape) in the grid: console
    // titles there show their 16:9 home-screen picture, not the square icon.
    bool wide_tab() const
    {
        return view() == View::grid &&
               prefs_.tab_cover(active_key()) == orion::CoverShape::landscape;
    }

    // Each frame in a wide tab: the covers near the focus want their wide
    // copies (made once, orion/wide_copies.hpp) and wear them once loaded;
    // any other tab lets them go.
    void update_wide()
    {
        std::vector<std::string> wanted;
        std::vector<std::pair<std::string, std::string>> make;
        if (wide_tab() && grid_.count() > 0)
        {
            const std::string folder = context_.library.state_dir + "/wide";
            const orion::Cells near = orion::cells_near(
                grid_.focus(), std::max(1, grid_.style.columns), grid_.count(), 2, 4);
            for (int i = near.first; i < near.last; ++i)
            {
                ui::CardItem &item = grid_.item(i);
                const Title &title = titles()[static_cast<std::size_t>(item.tag)];
                if (title.is_rom())
                    continue;
                wanted.push_back(title.id);
                if (title.wide_texture != 0 && item.texture != title.wide_texture)
                {
                    const orion::TileCrop crop = orion::crop_to_tile(
                        title.wide_width, title.wide_height, grid_.style.card.art_aspect);
                    item.texture = title.wide_texture;
                    item.uv = crop.uv;
                    item.image_aspect = crop.aspect;
                }
            }
            // Every title of the tab gets its copy (from its own folder, else
            // the copy of the system's picture the backgrounds use), so
            // scrolling meets them made; each title is looked at once.
            for (int i = 0; i < grid_.count() && !wide_copies_.running(); ++i)
            {
                const Title &title = titles()[static_cast<std::size_t>(grid_.item(i).tag)];
                if (title.is_rom() || !wide_asked_.insert(title.id).second)
                    continue;
                const std::string from = orion::wide_source(title, folder, backdrop_folder());
                if (!from.empty())
                    make.emplace_back(title.id, from);
            }
            if (!make.empty())
                wide_copies_.start(std::move(make), folder);
        }
        else if (!context_.wide_icons.empty())
        {
            // Back to the square icons.
            for (int i = 0; i < grid_.count(); ++i)
            {
                ui::CardItem &item = grid_.item(i);
                const Title &title = titles()[static_cast<std::size_t>(item.tag)];
                if (title.wide_texture != 0 && item.texture == title.wide_texture)
                {
                    item.texture = title.texture;
                    item.uv = gfx::kFullUv;
                    if (title.icon_width > 0 && title.icon_height > 0)
                        item.image_aspect = static_cast<float>(title.icon_width) /
                                            static_cast<float>(title.icon_height);
                }
            }
        }
        if (wanted != context_.wide_icons)
            context_.wide_icons = std::move(wanted);
    }

    // Cases view each frame: the shelf follows the grid's focus (a jump, a
    // search) and its pictures as they arrive, and the cases near the focus
    // get sharp pictures, as the one in the full screen view does; any other
    // view lets them go.
    void update_cases(float dt)
    {
        std::vector<std::string> sharp;
        if (view() == View::cases && grid_.count() > 0)
        {
            if (static_cast<int>(cases_.items().size()) != grid_.count())
                cases_.set_items(grid_.items());
            if (cases_.focus() != grid_.focus())
                cases_.set_focus(grid_.focus(), false);
            bool covers_came = false;
            for (int i = 0; i < grid_.count(); ++i)
            {
                const ui::CardItem &from = grid_.items()[static_cast<std::size_t>(i)];
                ui::CardItem &to = cases_.item(i);
                // By the picture too: a square one has the shape a card has
                // without one.
                covers_came = covers_came || to.image_aspect != from.image_aspect ||
                              (to.texture == 0 && from.texture != 0);
                to.texture = from.texture;
                to.image_aspect = from.image_aspect;
                // A 3D case is a thing of its own: no flat bed of the theme
                // under it.
                to.bare = prefs_.cases_3d;
                to.light = 1.0f;
                to.away = false;
            }
            // The tallest case of the shelf sets the scale (draw_case_3d):
            // looked for again when the shelf changes, and as its covers
            // come, which say what cases some games are in.
            const std::size_t count = cases_.items().size();
            const int first = cases_.items().front().tag;
            const int last = cases_.items().back().tag;
            const bool other =
                count != shelf_count_ || first != shelf_first_ || last != shelf_last_;
            if (other || covers_came)
                shelf_to_ = shelf_case();
            const float ease =
                other || context_.settings.reduced_motion ? 1.0f : std::min(1.0f, dt * 9.0f);
            shelf_mm_ += (shelf_to_.height - shelf_mm_) * ease;
            const float wide = wider_than_a_place(shelf_to_);
            if (std::fabs(wide - shelf_wide_) > 0.001f)
            {
                shelf_wide_ += (wide - shelf_wide_) * ease;
                place_covers();
            }
            shelf_count_ = count;
            shelf_first_ = first;
            shelf_last_ = last;
            // The three in view and two either side, ready for a turn: the
            // one in front first, then outwards from it.
            constexpr int kReach = 3;
            const auto show = [&](int i)
            {
                if (i < 0 || i >= grid_.count())
                    return;
                const int tag = grid_.items()[static_cast<std::size_t>(i)].tag;
                sharp.push_back(titles()[static_cast<std::size_t>(tag)].id);
            };
            show(grid_.focus());
            for (int away = 1; away <= kReach; ++away)
            {
                show(grid_.focus() + away);
                show(grid_.focus() - away);
            }
        }
        else if (full() && full_case_wanted_)
            sharp.push_back(focused().id); // it stands there in a moment
        // The game whose case is open is looked at close up, whichever view
        // it was opened from.
        if (launch_scene_.running() &&
            std::find(sharp.begin(), sharp.end(), launch_scene_id_) == sharp.end())
            sharp.push_back(launch_scene_id_);
        // The same cases' full covers, for their spines and backs.
        std::vector<std::string> sleeves;
        if (prefs_.cases_3d)
        {
            for (const std::string &id : sharp)
            {
                if (const Title *title = find_title(id);
                    title != nullptr && !title->full_cover.empty())
                    sleeves.push_back(id);
            }
        }
        if (sharp != context_.sharp_icons)
            context_.sharp_icons = std::move(sharp);
        if (sleeves != context_.full_covers)
            context_.full_covers = std::move(sleeves);
        // A case turned round faces front again once the focus leaves it.
        static const std::string kNone;
        const std::string &focused_id = one_row() ? full_.case_id()
                                        : view() == View::cases && grid_.count() > 0
                                            ? grid_focused().id
                                            : kNone;
        if (focused_id != flip_id_)
        {
            flipped_ = false;
            if (std::fabs(flip_) < 0.01f || focused_id.empty())
            {
                flip_ = 0.0f;
                flip_id_ = focused_id;
            }
        }
        // The right stick turns the case in focus on from where Down left
        // it, as far as the stick is pushed: half a turn to its back. Let
        // go, it swings back.
        const float stick = stick_fresh_ && flip_id_ == focused_id ? stick_turn_ : 0.0f;
        stick_fresh_ = false;
        const float reach = prefs_.cases_3d && !focused_id.empty() ? kHalfTurn : 0.0f;
        // Half a turn: about a third of a second, slowing as it ends; after
        // the stick, quicker.
        const float flip_to = (flipped_ ? kHalfTurn : 0.0f) + stick * reach;
        if (context_.settings.reduced_motion)
            flip_ = flip_to;
        else
            flip_ += (flip_to - flip_) * std::min(1.0f, dt * (stick != 0.0f ? 16.0f : 11.0f));
        if (std::fabs(flip_to - flip_) < 0.002f)
            flip_ = flip_to;
        if (view() == View::cases && grid_.count() > 0)
        {
            ui::CardItem &held = cases_.item(cases_.focus());
            held.light = facing_light(turned(focused_id));
            held.away = in_scene(focused_id);
        }
        // It casts its own shadow too: the card's would lie under the whole
        // cell, above a case shorter than it.
        cases_.style.card.shadow = !prefs_.cases_3d && grid_.style.card.shadow;
        cases_.set_active(on_covers());
        cases_.update(dt);
    }

    // The order of the active tab: its own, else the Library's.
    std::string sort_key() const
    {
        const std::string own = prefs_.tab_sort(active_key());
        return own.empty() ? prefs_.sort : own;
    }

    // What the screen wears: the active tab's own theme, else the main look.
    orion::Look shown_look() const
    {
        if (previewing_theme_)
            return preview_look_; // a shared theme being tried on, on every tab
        const std::string id = prefs_.tab_theme(active_key());
        if (const orion::ThemeFile *file = id.empty() ? nullptr : themes_.find(id))
            return orion::look_of(*file);
        return look_;
    }

    void save_prefs() const
    {
        const std::string &state = context_.library.state_dir;
        orion::save_prefs(state, prefs_);
        if (state.empty())
            return;
        // The autostart payload reads no JSON: a file that exists says "off".
        say_by_file(state + "/autostart-off", !prefs_.autostart,
                    "ORION's autostart is off (Settings, System)\n");
        // The rest-mode watcher the same way: the file says "on".
        say_by_file(state + "/reopen-after-rest", prefs_.reopen_after_rest,
                    "ORION opens after rest mode (Settings, System)\n");
    }

    // Written only where it does not say so yet: a tab that is turned saves the
    // rest of the settings, not these.
    static void say_by_file(const std::string &path, bool there, const char *text)
    {
        std::string now;
        if (!there)
            save::remove_soon(path);
        else if (!save::read_file(path, &now, 4096) || now != text)
            save::write_soon(path, text);
    }

    // The rest-mode watcher (payload/resume): sent while the setting is on,
    // as ORION starts and when it is turned on. A second copy ends by itself.
    // It opens the title in title.txt, which follows ORION's own title ID.
    void start_resume_watcher() const
    {
        const std::string &state = context_.library.state_dir;
        const std::string self = own_title_id();
        if (!sys::on_console() || state.empty() || self.empty())
            return;
        save::write_soon(state + "/title.txt", self + "\n");
        if (!prefs_.reopen_after_rest)
            return;
        save_prefs(); // the "on" file, for a watcher that wakes before any change
        std::string elf;
        if (!save::read_file(own_file(kResumePath), &elf, 1u << 20) || elf.empty())
            return;
        // On a thread of its own: a busy loader must not keep the library
        // from opening (it did: the first frame waited on the send).
        std::thread(
            [elf = std::move(elf), log = update_log_path()]()
            {
                save::settle(); // it reads both files
                const int error = sys::send_payload(elf, kLoaderPort);
                orion::update_log(log, error == 0 ? "orion: the rest-mode watcher is sent"
                                                  : "orion: could not send the rest-mode watcher "
                                                    "(errno " +
                                                        std::to_string(error) + ")");
            })
            .detach();
    }

    // ---- input ----

    // What ORION is doing in the background, for the line at the header's
    // top right: it shows while there is something, then fades.
    bool updating() const
    {
        return installer_.state() == orion::UpdateInstaller::State::downloading ||
               installer_.state() == orion::UpdateInstaller::State::unpacking;
    }

    // Everything running in the background, the most wanted first: the
    // status line shows the first, Activity (L3) all of them. The services
    // are read here; what is said of them is orion::activity_jobs', and
    // which of them end with ORION, orion::open_jobs'.
    std::vector<orion::ActivityJob> jobs() const
    {
        return orion::activity_jobs(activity_now());
    }
    orion::ActivityNow activity_now() const
    {
        orion::ActivityNow now;
        now.installing = game_install_.running();
        if (now.installing)
        {
            now.install_name = game_install_.name();
            now.install_done = game_install_.done();
            now.install_total = game_install_.total();
            now.install_seconds = game_install_.seconds();
        }
        now.sending = package_server_.running();
        if (now.sending)
        {
            now.package_name = package_name_;
            now.package_sent = package_server_.sent();
            now.package_size = package_server_.size();
            now.package_read =
                now.package_sent >= now.package_size && package_server_.quiet_seconds() >= 2;
            const orion::PackageServer::Trouble trouble = package_server_.trouble();
            if (trouble.seconds >= kTroubleShown)
                now.package_trouble = orion::reason(trouble.what);
        }
        now.uninstalling = !uninstall_token_.empty();
        if (now.uninstalling)
            now.uninstall_name = uninstall_name_;
        for (const orion::FolderDelete::Game &game : folder_delete_.games())
            now.deleting.push_back(game.name);
        now.fetching = romm_download_.running();
        if (now.fetching)
        {
            now.fetch = romm_fetch_;
            now.fetch_name = romm_downloading_name_;
            now.fetched = romm_download_.written();
        }
        now.updating = updating();
        if (now.updating)
        {
            const orion::Release release = installer_.release();
            now.unpacking = installer_.state() == orion::UpdateInstaller::State::unpacking;
            now.update_version = release.version;
            now.update_size = release.zip_size;
            // The file as it grows.
            struct stat part = {};
            if (!now.unpacking && ::stat(installer_.download_path().c_str(), &part) == 0)
                now.update_done = static_cast<std::uint64_t>(part.st_size);
        }
        now.art = art_.running();
        if (now.art)
        {
            const orion::ArtFetcher::Progress progress = art_.progress();
            now.art_done = progress.done;
            now.art_jobs = progress.jobs;
            now.art_waiting = art_.waiting(4);
        }
        if (const std::optional<orion::ArtMove::Progress> moving = art_move_.progress())
        {
            now.moving_art = true;
            now.art_moved = moving->done;
            now.art_to_move = moving->total;
        }
        now.romm_listing = romm_sync_.running();
        if (now.romm_listing)
        {
            const orion::RommSync::Progress progress = romm_sync_.progress();
            now.romm_games = progress.games;
            now.romm_total = progress.total;
        }
        now.scanning = context_.rescan_requested || context_.rescan_running;
        now.backgrounds = backdrop_copies_.running();
        now.pictures = icon_copies_.running();
        for (const std::string &id : uninstall_queue_)
        {
            if (const Title *title = find_title(id))
                now.apps_waiting.push_back(title->name);
        }
        for (const PackageJob &job : package_queue_)
            now.packages_waiting.push_back(job.entry.path);
        for (const orion::RommEntry &entry : romm_queue_)
            now.romm_waiting.push_back(entry.game.name);
        now.finished = finished_;
        return now;
    }

    // What ends when ORION does is written down for its next start, as it
    // changes: ORION may be closed from outside, or lose its power.
    std::string open_jobs_file() const
    {
        return context_.library.state_dir + "/unfinished.txt";
    }
    void follow_open_jobs(const orion::ActivityNow &now)
    {
        std::vector<orion::OpenJob> open = orion::open_jobs(now);
        if (open == open_jobs_ || !sys::on_console() || data_missing_)
            return;
        open_jobs_ = std::move(open);
        if (open_jobs_.empty())
            save::remove_soon(open_jobs_file());
        else
            save::write_soon(open_jobs_file(), orion::open_jobs_text(open_jobs_));
    }

    // At start: what the last ORION was closed over is told, and what is left
    // of it on the drives goes.
    void take_cut_short()
    {
        const std::string &state = context_.library.state_dir;
        if (!sys::on_console() || state.empty() || data_missing_)
            return;
        std::string text;
        save::read_file(open_jobs_file(), &text, 1u << 20);
        std::remove(open_jobs_file().c_str());
        const std::vector<orion::OpenJob> cut = orion::read_open_jobs(text);
        for (auto job = cut.rbegin(); job != cut.rend(); ++job)
            remember([job = *job]() { return orion::cut_short_text(job); }, false);
        if (!cut.empty())
            show_news(false, orion::cut_short_note(cut));
        orion::remove_cut_off_downloads(state);
        std::vector<std::string> places = library::console_defaults().roots;
        for (const std::string &root : context_.library.roots)
        {
            if (std::find(places.begin(), places.end(), root) == places.end())
                places.push_back(root);
        }
        for (std::string &place : places)
            place.insert(0, context_.library.drives_root);
        game_install_.clear_leftovers(std::move(places));
    }

    // About to close ORION: true when it has not finished something and asks
    // about that first; then what was about to happen does once the player
    // says so.
    bool ask_before_closing(const std::string &anyway, std::function<void(app::Feedback &)> then,
                            app::Feedback &feedback)
    {
        if (closing_agreed_ || !sys::on_console())
            return false;
        const std::vector<orion::OpenJob> open = orion::open_jobs(activity_now());
        if (open.empty())
            return false;
        ask_first(
            orion::closing_question(open, anyway),
            [this, then = std::move(then)](app::Feedback &later)
            {
                closing_agreed_ = true;
                then(later);
                closing_agreed_ = false;
            },
            feedback);
        return true;
    }

    // A question over everything, whose second answer is the yes: what it is
    // about happens once the player agrees.
    void ask_first(ui::DialogContent question, std::function<void(app::Feedback &)> then,
                   app::Feedback &feedback)
    {
        // As the question about a missing file, it takes another's place.
        dialog_update_ = dialog_info_ = dialog_missing_ = false;
        if_agreed_ = std::move(then);
        dialog_.open(std::move(question), feedback);
    }

    // A job that ended, kept for Activity until Square clears it.
    void remember(orion::KeptLine::Words words, bool ok)
    {
        const orion::KeptLine &line =
            *finished_words_.emplace(finished_words_.begin(), std::move(words));
        orion::ActivityJob job;
        job.text = line.text();
        job.state = ok ? orion::ActivityState::done : orion::ActivityState::failed;
        finished_.insert(finished_.begin(), std::move(job));
        if (finished_.size() > 50)
        {
            finished_.pop_back();
            finished_words_.pop_back();
        }
    }

    void update_status(float dt)
    {
        // The status line follows what runs; what waits or ended is Activity's.
        const std::vector<orion::ActivityJob> all = jobs();
        const auto now = std::find_if(all.begin(), all.end(), [](const orion::ActivityJob &job)
                                      { return job.state == orion::ActivityState::running; });
        if (now != all.end())
        {
            status_ = now->text;
            status_name_ = now->name;
            status_progress_ = now->progress;
            status_fetch_ = now->fetch;
        }
        status_shown_.target = now == all.end() ? 0.0f : 1.0f;
        status_shown_.update(dt, context_.settings.reduced_motion ? 60.0f : 6.0f);
    }

    // Over Settings and the setup, which cover the status line: a small
    // card in the top corner with the first job, its bar, and L3 for all.
    void draw_activity_badge(ui::Canvas &canvas) const
    {
        if (status_.empty() || status_shown_.value < 0.01f || activity_.visible() ||
            !(settings_.visible() || setup_.visible()))
            return;
        gfx::DrawList &list = canvas.list;
        const ui::Fonts &fonts = context_.fonts;
        const float glyph = ui::button_width(ui::Button::left_stick, 30.0f);
        const float around = 28.0f + glyph + 16.0f;
        // Measured in the face it is drawn in, whatever the theme's own is.
        const auto measure = [&fonts](std::string_view text)
        { return fonts.regular.measure(text, 18.0f); };
        // As wide as its words, up to where a heading may end, and in steps:
        // it counts, and would tremble with every number.
        constexpr float kStep = 40.0f;
        const float width =
            std::clamp(std::ceil((measure(status_) + around) / kStep) * kStep, 520.0f, 920.0f);
        const Rect card{gfx::kVirtualWidth - 48.0f - width, 40.0f, width, 64.0f};
        // It gives way to a note that reaches so far, for as long as that is
        // up. (How far a download is lies under these screens.)
        const float room = launch_progress_ ? 1.0f : 1.0f - note_over(card.x, card.x + card.w);
        if (room <= 0.01f)
            return;
        list.push_opacity(std::min(status_shown_.value, 1.0f) * room);
        if (built_apart())
        {
            ui::Painter paint(list, fonts, theme_, canvas.glass);
            glass_panel(list, paint, card, 18.0f);
        }
        else
        {
            list.shadow({card.x, card.y + 6.0f, card.w, card.h}, 18.0f, 18.0f,
                        Color::rgb(0x000000, 0.35f));
            list.rounded_rect(card, 18.0f, ui::solid_surface(theme_).with_alpha(0.96f));
        }
        ui::draw_button(list, fonts, glyphs(false), ui::Button::left_stick, card.x + 16.0f,
                        card.y + 32.0f, 30.0f);
        const float text_x = card.x + 28.0f + glyph;
        const std::string text =
            ui::fit_part(status_, status_name_, card.w - around, measure, ui::fit_name);
        ui::text(list, fonts.regular, text.c_str(), text_x, card.y + 33.0f, 18.0f, theme_.text);
        const Rect track{text_x, card.y + 44.0f, card.x + card.w - 16.0f - text_x, 5.0f};
        list.rounded_rect(track, 2.5f, theme_.text.with_alpha(0.15f));
        const float part =
            status_progress_ >= 0.0f ? std::clamp(status_progress_, 0.0f, 1.0f) : 0.25f;
        const float sweep = status_progress_ >= 0.0f || reduced_
                                ? 0.0f
                                : std::fmod(clock_ * 0.45f, 1.0f) * track.w * 0.75f;
        list.rounded_rect({track.x + sweep, track.y, track.w * part, track.h}, 2.5f, theme_.accent);
        list.pop_opacity();
    }

    // A header picker wide enough for its longest choice as the theme letters
    // it (in capitals set wide, in pixels), never narrower than the English
    // layout.
    float picker_width(const std::vector<ui::SelectOption> &options, float least) const
    {
        if (context_.fonts.semibold.font == nullptr)
            return least;
        gfx::DrawList scratch; // a painter only measures here
        const ui::Painter paint(scratch, context_.fonts, theme_);
        float widest = 0.0f;
        for (const ui::SelectOption &option : options)
            widest = std::max(widest, paint.label_width(option.label, sort_.style.value_size));
        const float chrome = 2.0f * sort_.style.padding + 2.0f * sort_.style.chevron_size + 24.0f;
        return std::clamp(widest + chrome, least, least * 1.7f);
    }

    // The sort picker's choices for the active tab: the library's order,
    // then each order of its own.
    void sync_sort()
    {
        std::vector<ui::SelectOption> options;
        options.emplace_back(
            trf("Default ({0})", {tr(orion::kSortNames[static_cast<int>(sort_of(prefs_.sort))])}));
        for (int i = 0; i < orion::kSortCount; ++i)
            options.emplace_back(tr(orion::kSortNames[i]));
        const float sort_width = picker_width(options, kSortWidth);
        if (!sort_.is_open())
            sort_.set_options(std::move(options));
        const std::string own = prefs_.tab_sort(active_key());
        sort_.set_index(own.empty() ? 0 : static_cast<int>(sort_of(own)) + 1);
        // The view picker the same way: the Library's view, then each.
        std::vector<ui::SelectOption> views;
        views.emplace_back(
            trf("Default ({0})", {tr(orion::kViewNames[static_cast<int>(view_of(prefs_.view))])}));
        for (int i = 0; i < orion::kViewCount; ++i)
            views.emplace_back(tr(orion::kViewNames[i]));
        const float view_width = picker_width(views, kViewWidth);
        if (!view_pick_.is_open())
            view_pick_.set_options(std::move(views));
        // Both stay right-aligned; a language with longer words widens them.
        sort_.set_bounds({gfx::kVirtualWidth - kMargin - sort_width, 132.0f, sort_width, 50.0f});
        view_pick_.set_bounds({sort_.bounds().x - 16.0f - view_width, 132.0f, view_width, 50.0f});
        const std::string own_view = prefs_.tab_view(active_key());
        view_pick_.set_index(own_view.empty() ? 0 : static_cast<int>(view_of(own_view)) + 1);
    }

    // The sort picker has the focus: Cross opens it, down (or Circle) goes
    // back to the covers. The shoulder buttons, search and Settings still work.
    void update_header(const InputFrame &input, app::Feedback &feedback)
    {
        ui::Select &picker = header_on_view_ ? view_pick_ : sort_;
        const ui::Event event = picker.handle(input, feedback);
        if (event == ui::Event::changed)
        {
            const int choice = picker.index();
            if (header_on_view_)
                prefs_.set_tab_view(active_key(),
                                    choice <= 0 ? std::string() : orion::kViewKeys[choice - 1]);
            else
                prefs_.set_tab_sort(active_key(),
                                    choice <= 0 ? std::string() : orion::kSortKeys[choice - 1]);
            tabs_changed();
            return;
        }
        if (picker.is_open() || event != ui::Event::none)
            return;
        // Left and right step between the two pickers.
        if ((input.nav == Direction::left && !header_on_view_) ||
            (input.nav == Direction::right && header_on_view_))
        {
            header_on_view_ = !header_on_view_;
            feedback.play(audio::Cue::focus);
        }
        else if (input.nav == Direction::down || input.is_pressed(Action::back))
        {
            header_focus_ = false;
            continue_focus_ = input.nav == Direction::down && continue_shown();
            feedback.play(input.nav == Direction::down ? audio::Cue::focus : audio::Cue::back);
        }
        else if (input.nav != Direction::none)
            ui::refuse(feedback, picker.style, input, header_refusal_, picker.bounds().cx());
    }

    // One layer has the input, the one that lies on top: draw() has them in
    // the same order, from the library up. Activity (L3) opens over any
    // screen, and under what asks for a choice or for a name.
    void update_on_top(const InputFrame &input, float dt, app::Feedback &feedback)
    {
        // A case opened to look into has the input until it is shut.
        if (launch_scene_.looking())
        {
            if (input.is_pressed(Action::back) || input.is_pressed(Action::confirm))
            {
                launch_scene_.come_from(case_on_page(launch_scene_id_));
                launch_scene_.close();
                feedback.play(audio::Cue::back);
            }
        }
        else if (dialog_.is_open())
            update_dialog(input, dt, feedback);
        else if (menu_.is_open())
            update_menu(input, feedback);
        else if (activity_.is_open())
        {
            if (activity_.handle(input, feedback))
                activity_.close(feedback);
            if (activity_.take_clear())
            {
                finished_.clear();
                finished_words_.clear();
            }
        }
        else if (previewing())
            update_preview(input, feedback);
        else if (typing_ != Typing::none)
            update_typing(input, feedback);
        else if (input.is_pressed(Action::l3))
            activity_.open(feedback);
        else if (romm_browser_.is_open())
            update_romm_browser(input, feedback);
        else if (whats_new_.is_open())
        {
            if (whats_new_.handle(input, feedback))
                whats_new_.close(feedback);
        }
        else if (details_.is_open())
            update_details(input, feedback);
        else if (setup_.is_open())
            update_setup(input, feedback);
        else if (settings_.is_open())
            update_settings(input, feedback);
        else
            update_browse(input, feedback);
    }

    // What ORION does by itself after its start waits its turn: whether that
    // has come (library::Library::start_pace).
    bool after_start(float seconds) const
    {
        return clock_ > seconds * context_.library.start_pace;
    }

    // ---- a test program's shortcuts (orion/test_mode.hpp) ----

    // Straight to a place, by what its buttons come to: the focus is put on
    // each entry of the way and the button pressed on it. No question is
    // answered.
    void go(const std::string &asked, app::Feedback &feedback)
    {
        const orion::TestPlace place = orion::read_test_place(asked);
        std::string why = come_back(feedback);
        if (why.empty())
            why = go_to(place.kind, place.name, feedback);
        if (why.empty())
            sys::log("[HUI] go %s", asked.c_str());
        else
            sys::log("[HUI] go %s: could not, %s", asked.c_str(), why.c_str());
    }

    static InputFrame pressed(Action action)
    {
        InputFrame input;
        input.pressed = input.held = action_bit(action);
        return input;
    }

    // Out of what lies over the library, as often as Circle is pressed for
    // it; or why not.
    std::string come_back(app::Feedback &feedback)
    {
        constexpr int kDeep = 24; // folders of a picture browser among them
        for (int i = 0; i < kDeep && !library_on_top(); ++i)
        {
            if (dialog_.is_open())
                return "a question is open";
            if (typing_ != Typing::none)
                return "something is being typed";
            if (setup_.is_open())
                return "the setup is open";
            if (previewing())
                return "a picture is being chosen";
            update_on_top(pressed(Action::back), 0.0f, feedback);
        }
        if (launch_pending_ > 0.0f || launch_scene_.running())
            return "a title is starting";
        if (arranging_)
            return "a title is being moved";
        return library_on_top() ? "" : "something stays open";
    }

    // Cross on this entry of the menu that is open, or out of it again.
    bool press_entry(int tag, app::Feedback &feedback)
    {
        const std::vector<ui::MenuItem> &items = menu_.items();
        const auto at = std::find_if(items.begin(), items.end(), [tag](const ui::MenuItem &item)
                                     { return item.tag == tag && !item.disabled && !item.header; });
        if (!menu_.is_open() || at == items.end())
        {
            if (menu_.is_open())
                update_menu(pressed(Action::back), feedback);
            return false;
        }
        menu_.set_focus(static_cast<int>(at - items.begin()));
        update_menu(pressed(Action::confirm), feedback);
        return true;
    }

    // Cross on the row of Settings that asks for this.
    std::string press_row(orion::SettingsPanel::Section section, orion::SettingsPanel::Change row,
                          app::Feedback &feedback)
    {
        ready_settings();
        if (!settings_.open_at(section, look_, prefs_, feedback, row))
            return "Settings has no such page";
        update_settings(pressed(Action::confirm), feedback);
        return {};
    }

    std::string go_to(const std::string &kind, const std::string &name, app::Feedback &feedback)
    {
        using Section = orion::SettingsPanel::Section;
        using Change = orion::SettingsPanel::Change;
        if (kind == "library")
        {
            header_focus_ = continue_focus_ = false;
            full_.focus(orion::FullScreen::Zone::tiles);
            return {};
        }
        if (kind == "tab" || kind == "system")
            return go_to_tab(kind == "system", name);
        if (kind == "view")
            return go_to_view(name);
        if (kind == "full-screen")
        {
            if (name != "on" && name != "off")
                return "it is on or off";
            if (full() != (name == "on"))
                set_full_screen(!full(), feedback);
            return {};
        }
        if (kind == "title")
            return go_to_title(name);
        if (kind == "delete" || kind == "remove" || kind == "continue")
            return go_to_entry(kind, feedback);
        if (kind == "delete-ticked")
        {
            if (!selecting_ || selected_.empty())
                return "no title is ticked";
            open_selection_menu(feedback);
            return press_entry(kItemSelDelete, feedback) ? "" : "none of them can be deleted";
        }
        if (kind == "scan")
            return press_row(Section::emulators, Change::scan_emulators, feedback);
        if (kind == "romm-games")
            return press_row(Section::romm, Change::romm_browse, feedback);
        if (kind == "settings")
        {
            const std::optional<Section> section = orion::SettingsPanel::section_named(name);
            ready_settings();
            return section && settings_.open_at(*section, look_, prefs_, feedback)
                       ? ""
                       : "Settings has no such page";
        }
        return "no such place";
    }

    // A tab of the bar or inside another, by its key or its name; a system's
    // games by its short name or libretro's.
    std::string go_to_tab(bool system, const std::string &name)
    {
        const auto shown = [&](const std::string &key, const ui::TabItem &tab)
        {
            return orion::same_name(key, system ? "sys:" + name : name) ||
                   orion::same_name(tab.label, name);
        };
        std::string found;
        for (std::size_t i = 0; i < tab_keys_.size() && found.empty(); ++i)
        {
            if (tab_keys_[i].starts_with("sys:") == system &&
                shown(tab_keys_[i], tabs_.tab(static_cast<int>(i))))
                found = tab_keys_[i];
        }
        for (std::size_t i = 0; system && i < system_keys_.size() && found.empty(); ++i)
        {
            if (shown(system_keys_[i], system_tabs_[i]))
                found = system_keys_[i];
        }
        for (const auto &[parent, row] : child_rows_)
        {
            for (const auto &[key, tab] : row)
            {
                if (found.empty() && key.starts_with("sys:") == system && shown(key, tab))
                    found = key;
            }
        }
        if (found.empty())
            return system ? "no such system" : "no such tab";
        header_focus_ = continue_focus_ = false;
        rebuild_tabs(found); // and the row under the bar with it
        tab_turned(true);
        return {};
    }

    std::string go_to_view(const std::string &name)
    {
        const auto *const end = std::end(orion::kViewKeys);
        const bool usual = orion::same_name(name, "default");
        const auto *const key = std::find_if(std::begin(orion::kViewKeys), end, [&](const char *one)
                                             { return orion::same_name(one, name); });
        if (!usual && key == end)
            return "no such view";
        prefs_.set_tab_view(active_key(), usual ? std::string() : *key);
        tabs_changed();
        return {};
    }

    std::string go_to_title(const std::string &name)
    {
        const auto at = std::find_if(view_.begin(), view_.end(),
                                     [&](int index)
                                     {
                                         const Title &title =
                                             titles()[static_cast<std::size_t>(index)];
                                         return orion::same_name(title.name, name);
                                     });
        if (at == view_.end())
            return "no such title on this tab";
        const int index = static_cast<int>(at - view_.begin());
        header_focus_ = continue_focus_ = false;
        full_.focus(orion::FullScreen::Zone::tiles);
        grid_.set_focus(index, false);
        if (view() == View::cases)
            cases_.set_focus(index, false);
        if (one_row())
            full_.tiles.set_focus(index, false);
        return {};
    }

    // The entry of the title's menu for this.
    std::string go_to_entry(const std::string &kind, app::Feedback &feedback)
    {
        if (selecting_)
            return "titles are being ticked";
        if (!has_title())
            return "no title is in focus";
        open_title_menu(feedback);
        if (kind == "continue")
            return press_entry(kItemContinue, feedback) ? "" : "it has nothing to continue";
        if (!press_entry(kItemRemove, feedback))
            return "it has no Remove";
        const std::vector<ui::MenuItem> &ways = menu_.items();
        const bool file = std::any_of(ways.begin(), ways.end(), [](const ui::MenuItem &way)
                                      { return way.tag == kItemRemoveRom; });
        const int way = kind == "remove" ? kItemRemoveHome
                        : file           ? kItemRemoveRom
                                         : kItemRemoveErase;
        if (!press_entry(way, feedback))
            return "it is only ever deleted";
        return dialog_.is_open() ? "" : "ORION refused, and its note says why";
    }

    // The tab on the bar is another one now, or the one inside it is: it is
    // the one ORION opens on next time, in its own look and with its titles.
    void tab_turned(bool inside)
    {
        if (!inside)
            fill_subrow(bar_key());
        prefs_.last_tab = active_key();
        save_prefs();
        restyle();
        rebuild();
    }

    void open_search(app::Feedback &feedback)
    {
        start_typing(Typing::search, query_);
        full_.focus(orion::FullScreen::Zone::tiles); // what it finds is there
        feedback.play(audio::Cue::modal_open);
    }

    // The full screen view and back (the touchpad, and Options in it). It has
    // no row of buttons: how it is left is said as it opens.
    void set_full_screen(bool on, app::Feedback &feedback)
    {
        const bool row = one_row();
        const float room = room_.value;
        const float foot = foot_.value;
        prefs_.full_screen = on;
        save_prefs();
        restyle();
        rebuild();
        bars_age_ = 0.0f;
        full_.focus(orion::FullScreen::Zone::tiles);
        if (row || one_row())
            enter(); // it fades in, its row one cover after the other
        else if (!context_.settings.reduced_motion)
        {
            // The covers stay, and grow into the room the bars leave them.
            room_.value = room;
            foot_.value = foot;
            place_covers();
        }
        const std::string how = tr("Full screen. Press the touchpad to leave");
        if (on)
            show_note(true, how);
        else if (launch_message_ == how)
            launch_shown_ = 0.0f;
        feedback.play(on ? audio::Cue::open : audio::Cue::back);
    }

    // The right stick turns the case in focus, on the shelf of Cases view and
    // where one stands in the full screen view.
    void turn_case(const InputFrame &input, const std::string &id)
    {
        stick_turn_ = input.stick2_x;
        stick_fresh_ = true;
        if (stick_turn_ != 0.0f && flip_id_ != id && std::fabs(flip_) < 0.01f)
            flip_id_ = id;
    }

    // The full screen view: its row, the tabs over it, the icons and the
    // buttons, which ask here for what they do. Under a tab's own view, which
    // is not here, these are all there is.
    void browse_full_screen(const InputFrame &input, app::Feedback &feedback)
    {
        if (one_row())
        {
            if (has_title() && input.is_pressed(Action::west))
            {
                toggle_favourite(focused().id, feedback);
                return;
            }
            if (has_title() && input.is_pressed(Action::menu))
            {
                open_title_menu(feedback);
                return;
            }
            turn_case(input, full_.case_id());
        }
        switch (full_.handle(input, tabs_, has_subrow() ? &subtabs_ : nullptr, feedback))
        {
        case orion::FullScreen::Asked::tab:
            tab_turned(false);
            break;
        case orion::FullScreen::Asked::inner_tab:
            tab_turned(true);
            break;
        case orion::FullScreen::Asked::search:
            open_search(feedback);
            break;
        case orion::FullScreen::Asked::settings:
            open_settings(feedback);
            break;
        case orion::FullScreen::Asked::play:
            launch(focused().id, feedback);
            break;
        case orion::FullScreen::Asked::options:
            open_title_menu(feedback);
            break;
        case orion::FullScreen::Asked::none:
            if (one_row())
                grid_.set_focus(full_.tiles.focus(), false);
            else if (on_covers()) // down from the tabs, to the row that is next
                continue_focus_ = input.nav == Direction::down && continue_shown();
            break;
        }
    }

    void update_browse(const InputFrame &input, app::Feedback &feedback)
    {
        // An open sort or view list takes everything.
        if (sort_.is_open() || view_pick_.is_open())
        {
            update_header(input, feedback);
            return;
        }
        // So does a title being moved: its place is one of this tab's, to be
        // kept or put back here.
        if (arranging_)
        {
            update_arrange(input, feedback);
            return;
        }
        if (input.is_pressed(Action::touch))
        {
            set_full_screen(!full(), feedback);
            return;
        }
        // L1 / R1 change shelf; L2 / R2 do too, which is also what the tour
        // uses, since L1 / R1 belong to the shell wherever it holds several
        // designs (the PC tools).
        const bool next =
            input.is_pressed(Action::page_next) || input.is_pressed(Action::jump_next);
        const bool previous =
            input.is_pressed(Action::page_prev) || input.is_pressed(Action::jump_prev);
        // Under a tab with a row (Emulators' systems, a tab's sub-tabs), L2
        // and R2 move along that row instead.
        const bool sub_next = input.is_pressed(Action::jump_next);
        const bool sub_previous = input.is_pressed(Action::jump_prev);
        if (has_subrow() && (sub_next || sub_previous))
        {
            if (subtabs_.step(sub_next ? 1 : -1, input, feedback) == ui::Event::changed)
                tab_turned(true);
            return;
        }
        if (next || previous)
        {
            if (tabs_.step(next ? 1 : -1, input, feedback) == ui::Event::changed)
                tab_turned(false);
            return;
        }
        if (input.is_pressed(Action::north))
        {
            open_search(feedback);
            return;
        }
        if (input.is_pressed(Action::r3) ||
            (input.is_pressed(Action::menu) && !has_title() && !selecting_))
        {
            open_settings(feedback);
            return;
        }
        if (header_focus_)
        {
            update_header(input, feedback);
            return;
        }
        // While selecting, the same buttons on the covers, on the Continue
        // playing row over them and on a tab with nothing in it.
        if (selecting_)
        {
            if (input.is_pressed(Action::back) && on_covers())
            {
                stop_selecting();
                feedback.play(audio::Cue::back);
                return;
            }
            if (input.is_pressed(Action::confirm) && on_covers() && has_title())
            {
                const std::string id = focused().id;
                if (!selected_.erase(id))
                    selected_.insert(id);
                feedback.play(audio::Cue::toggle);
                rebuild();
                return;
            }
            if (input.is_pressed(Action::west) && has_title())
            {
                tick_all(feedback);
                return;
            }
            if (input.is_pressed(Action::menu))
            {
                open_selection_menu(feedback);
                return;
            }
        }
        if (input.is_pressed(Action::back) && on_covers() && !query_.empty())
        {
            query_.clear();
            feedback.play(audio::Cue::erase);
            rebuild();
            return;
        }
        if (full() && (one_row() || !on_covers()))
        {
            browse_full_screen(input, feedback);
            return;
        }
        // The Continue playing row: left and right in it, down to the covers,
        // up to the sort picker; the buttons act on its title.
        if (continue_focus_ && continue_shown())
        {
            if (input.nav == Direction::down && grid_.count() > 0)
            {
                continue_focus_ = false;
                feedback.play(audio::Cue::focus);
                return;
            }
            if (input.nav == Direction::up)
            {
                continue_focus_ = false;
                focus_header(feedback);
                return;
            }
            if (input.nav == Direction::left || input.nav == Direction::right)
            {
                continue_.handle(input, feedback);
                return;
            }
        }
        // Up from the first row (or from an empty tab) reaches the row above
        // it: Continue playing, else the sort picker, or in full screen the tabs.
        if (grid_.count() == 0 && !continue_focus_)
        {
            if (input.nav == Direction::up)
                focus_above_grid(feedback);
            return;
        }
        if (input.is_pressed(Action::west))
        {
            toggle_favourite(focused().id, feedback);
            return;
        }
        if (input.is_pressed(Action::confirm))
        {
            launch(focused().id, feedback);
            return;
        }
        if (input.is_pressed(Action::menu))
        {
            open_title_menu(feedback);
            return;
        }
        if (continue_focus_)
            return; // the row's other input is above
        if (view() == View::cases)
        {
            // The shelf turns left and right; up leaves it. Down turns a 3D
            // case round to its back (and Back, or down again, turns it to
            // the front); a case with no back to show refuses.
            turn_case(input, grid_focused().id);
            if (flipped_ && input.is_pressed(Action::back))
            {
                flipped_ = false;
                feedback.play(audio::Cue::back);
            }
            else if (input.nav == Direction::up)
                focus_above_grid(feedback);
            else if (input.nav == Direction::down)
            {
                if (input.nav_repeat || !can_flip(focused()))
                    ui::refuse(feedback, cases_.style, input, header_refusal_,
                               cases_.item_rect(cases_.focus()).cx());
                else
                {
                    flipped_ = !flipped_;
                    flip_id_ = grid_focused().id;
                    feedback.play(audio::Cue::toggle);
                }
            }
            else
            {
                cases_.handle(input, feedback);
                grid_.set_focus(cases_.focus(), false);
            }
            return;
        }
        grid_.handle(input, feedback);
        if (grid_.exit() == Direction::up)
            focus_above_grid(feedback);
    }

    // The full screen view each frame: its row is the grid's titles, as
    // rebuild() left them, with their pictures as they arrive, and what it
    // says is about the one in focus. Over a tab's own view it has neither.
    void update_full_screen(float dt)
    {
        full_case_wanted_ = false;
        if (!full() || context_.fonts.semibold.font == nullptr)
            return;
        const bool row = one_row();
        const std::vector<ui::CardItem> &covers = grid_.items();
        for (std::size_t i = 0; row && i < covers.size(); ++i)
        {
            ui::CardItem &tile = full_.tiles.item(static_cast<int>(i));
            tile.texture = covers[i].texture;
            tile.uv = covers[i].uv;
            tile.image_aspect = covers[i].image_aspect;
        }

        orion::FullScreenWords words;
        if (row && has_title())
        {
            const Title &title = focused();
            const ui::CardItem &card = covers[static_cast<std::size_t>(grid_.focus())];
            words.id = title.id;
            words.kind = card.subtitle;
            words.name = title.name;
            words.history = past_of(title, favourite_of(title.id));
            words.app = library::shelf_of(title) != library::Shelf::games;
            // No picture fills the screen for it, or that could not be read:
            // its case stands there instead. A keyboard has its place.
            const bool file = backdrop_candidate_.rfind("file:", 0) == 0;
            const bool unread = file && context_.backdrop_texture == 0 &&
                                context_.backdrop_shown == backdrop_candidate_.substr(5);
            full_case_wanted_ = (!file || unread) && typing_ == Typing::none;
            if (title.id == full_.case_id())
                full_case_ = card;
        }
        full_.set_words(std::move(words));
        full_.set_case(full_case_wanted_);
        full_.set_picture(row_on_picture() ? tween::smoothstep(backdrop_alpha_) : 0.0f,
                          lightest_behind_the_row());
        full_.set_buttons(row && !selecting_ && !arranging_);
        full_.set_query(query_, typing_ != Typing::search);
        full_clock_ -= dt;
        if (full_clock_ <= 0.0f)
        {
            full_clock_ = 1.0f;
            const std::optional<DayClock> now = sys::local_clock();
            full_.set_clock(now ? clock_text(*now) : std::string());
        }
        full_.update(dt, library_on_top(), context_.fonts, &tabs_,
                     has_subrow() ? &subtabs_ : nullptr);
    }

    void focus_above_grid(app::Feedback &feedback)
    {
        if (!continue_shown())
        {
            focus_header(feedback);
            return;
        }
        continue_focus_ = true;
        feedback.play(audio::Cue::focus);
    }

    // The pickers, or the tabs of the full screen view, which has none.
    void focus_header(app::Feedback &feedback)
    {
        if (full())
        {
            full_.rise(has_subrow(), feedback);
            return;
        }
        header_focus_ = true;
        header_on_view_ = false;
        sync_sort();
        feedback.play(audio::Cue::focus);
    }

    // ---- network drives found on the network (orion/shares.hpp) ----

    // What a menu about the title in focus opens at.
    Rect menu_anchor() const
    {
        if (one_row())
            return full_.menu_anchor();
        if (continue_focus_ && continue_shown())
            return continue_.item_rect(continue_.focus());
        if (view() != View::cases || cases_.items().empty())
            return grid_.cell_rect(grid_.focus());
        // Its case, where that comes to rest: in the middle of the shelf. A box
        // that lies on its side, as a SNES game's does, is wider than its place.
        const Rect stands = cases_.focus_rect();
        const Rect place{0.0f, 0.0f, stands.w, stands.w / cases_.style.card.art_aspect};
        const ui::CardItem &item = cases_.items()[static_cast<std::size_t>(cases_.focus())];
        const float wide = std::max(stands.w, case_place(item, place).w);
        return {(gfx::kVirtualWidth - wide) * 0.5f, stands.y, wide, stands.h};
    }
    // The drive menus open over Settings when it is open (they belong to
    // it, and the menu is drawn over it), in the middle; else at the focus.
    Rect drive_menu_anchor() const
    {
        return settings_.is_open() ? Rect{gfx::kVirtualWidth * 0.5f - 300.0f, 300.0f, 600.0f, 60.0f}
                                   : menu_anchor();
    }

    // A menu is as wide as its longest entry: "Continue from the last save
    // state" is longer than the usual width, and more of them are in another
    // language or in a look with a wide face. At least the usual width, or,
    // for a menu Settings open, that of the place it opens over; at most what
    // ORION's own entries need in any of its languages and looks. A name of
    // the player's (a tab, a file) that is longer still is cut there.
    static constexpr float kMenuWidth = 420.0f;
    static constexpr float kWideMenuWidth = 600.0f;
    static constexpr float kWidestMenuWidth = 880.0f;
    void fit_menu(float narrowest)
    {
        menu_.style.width =
            std::clamp(menu_.preferred_width(context_.fonts), narrowest, kWidestMenuWidth);
        // Beside the title it is about: as tall as it is it would lie over that
        // one's cover and name otherwise. (A row of the list has no room there.)
        const bool in_list = view() == View::list && !continue_focus_;
        const bool beside = !in_list && !settings_.is_open();
        menu_.style.side = beside ? ui::MenuSide::right : ui::MenuSide::automatic;
    }
    void open_menu(app::Feedback &feedback)
    {
        fit_menu(kMenuWidth);
        menu_.open(menu_anchor(), feedback);
    }
    void open_wide_menu(app::Feedback &feedback)
    {
        fit_menu(settings_.is_open() ? kWideMenuWidth : kMenuWidth);
        menu_.open(drive_menu_anchor(), feedback);
    }

    // A menu that says what is being waited for.
    void waiting_menu(std::string text, app::Feedback &feedback)
    {
        ui::MenuItem waiting = menu_item(std::move(text));
        waiting.header = true;
        menu_.set_items({waiting});
        open_wide_menu(feedback);
    }

    // The machines found, then the folders one shares, in place of the menu
    // that waits for them: closed, nobody does (update_menu).
    void follow_finder(app::Feedback &feedback)
    {
        orion::DriveFinder::Result found;
        if (!finder_.take_finished(&found))
            return;
        const std::string &state = context_.library.state_dir;
        std::vector<ui::MenuItem> items;
        const auto title = [&](std::string text)
        {
            ui::MenuItem item = menu_item(std::move(text));
            item.header = true;
            items.push_back(item);
        };
        if (found.servers_asked)
        {
            found_servers_ = std::move(found.servers);
            orion::log_share(state, "search " + found.trace);
            std::string names;
            for (const sys::SmbServer &server : found_servers_)
                names += " " + server.address + (server.name.empty() ? "" : "=" + server.name);
            orion::log_share(state, "found " + std::to_string(found_servers_.size()) +
                                        " SMB servers:" + names);
            if (found_servers_.empty())
            {
                if (menu_.is_open())
                    menu_.close(feedback);
                show_note(false, tr("No drive answered on this network. On a Windows PC, set the "
                                    "network to Private and share a folder"));
                feedback.play(audio::Cue::error);
                return;
            }
            title(tr("Drives on your network"));
            for (std::size_t i = 0; i < found_servers_.size(); ++i)
            {
                const sys::SmbServer &server = found_servers_[i];
                ui::MenuItem item = menu_item(server.name.empty() ? server.address : server.name);
                item.shortcut = server.name.empty() ? std::string() : server.address;
                item.tag = kItemFoundServer + static_cast<int>(i);
                items.push_back(item);
            }
        }
        else
        {
            found_shares_ = std::move(found.shares);
            orion::log_share(
                state,
                "shares of " + pending_share_.server + " as " +
                    (pending_share_.user.empty() ? std::string("guest") : pending_share_.user) +
                    ": " +
                    (found.error.empty() ? std::to_string(found_shares_.size()) + " folders"
                                         : found.error));
            if (!found.error.empty() || found_shares_.empty())
            {
                finding_shares_ = false;
                pending_password_.clear();
                if (menu_.is_open())
                    menu_.close(feedback);
                show_note(false,
                          found.error.empty()
                              ? trf("{0} shares no folders with this user", {pending_share_.server})
                              : trf("Could not open {0}: {1}",
                                    {pending_share_.server,
                                     orion::share_reason_in(i18n::current(), found.error)}));
                feedback.play(audio::Cue::error);
                return;
            }
            title(trf("Folders {0} shares", {pending_share_.server}));
            for (std::size_t i = 0; i < found_shares_.size(); ++i)
            {
                ui::MenuItem item = menu_item(found_shares_[i]);
                item.tag = kItemFoundShare + static_cast<int>(i);
                items.push_back(item);
            }
        }
        menu_.set_items(std::move(items));
        open_wide_menu(feedback);
    }

    // A tag of those menus: true when it was one.
    bool found_item(int tag, app::Feedback &feedback)
    {
        if (tag >= kItemFoundServer &&
            tag - kItemFoundServer < static_cast<int>(found_servers_.size()))
        {
            // Its address is kept (a name the console may not find again);
            // then who signs in.
            pending_share_ = orion::Share();
            pending_share_.server =
                found_servers_[static_cast<std::size_t>(tag - kItemFoundServer)].address;
            finding_shares_ = true;
            start_typing(Typing::share_user, "");
            feedback.play(audio::Cue::modal_open);
            return true;
        }
        if (tag >= kItemFoundShare &&
            tag - kItemFoundShare < static_cast<int>(found_shares_.size()))
        {
            finding_shares_ = false;
            pending_share_.share = found_shares_[static_cast<std::size_t>(tag - kItemFoundShare)];
            try_share();
            return true;
        }
        return false;
    }

    // ---- PS5 games installed off a network drive (orion/game_install.hpp) ----

    // Install a PS5 game…: the drive's folders, from the one its games are in.
    void browse_share(const std::string &id, app::Feedback &feedback)
    {
        const std::vector<orion::Share> shares = orion::load_shares(context_.library.state_dir);
        const auto share = std::find_if(shares.begin(), shares.end(),
                                        [&](const orion::Share &s) { return s.id == id; });
        if (share == shares.end())
            return;
        if (game_install_.running())
        {
            show_note(false, trf("Still installing {0}", {game_install_.name()}));
            feedback.play(audio::Cue::error);
            return;
        }
        install_share_ = *share;
        install_dir_ = share->folder;
        list_share_folder(feedback);
    }

    void list_share_folder(app::Feedback &feedback)
    {
        install_browsing_ = true;
        install_page_ = 0;
        install_entries_.clear();
        install_listing_.start(orion::share_login(install_share_, context_.library.state_dir),
                               install_dir_);
        std::vector<ui::MenuItem> items;
        ui::MenuItem looking = menu_item(tr("Looking on the network drive…"));
        looking.header = true;
        items.push_back(looking);
        menu_.set_items(std::move(items));
        open_wide_menu(feedback);
    }

    std::string install_folder_name() const
    {
        const std::string &folder = install_dir_.empty() ? install_share_.share : install_dir_;
        const std::size_t slash = folder.find_last_of('/');
        return slash == std::string::npos ? folder : folder.substr(slash + 1);
    }

    // The folder listed: up, the folder itself when it is a game, then a
    // page of its folders and of what can be installed.
    void open_install_menu(app::Feedback &feedback)
    {
        std::vector<ui::MenuItem> items;
        const auto add = [&](std::string label, int tag, std::string shortcut = {})
        {
            ui::MenuItem item = menu_item(std::move(label));
            item.tag = tag;
            item.header = tag == 0;
            item.shortcut = std::move(shortcut);
            items.push_back(item);
        };
        orion::Share here = install_share_; // whose folder is where it starts
        here.folder = install_dir_;
        add(orion::share_address(here), 0);
        items.back().cut = ui::LabelCut::beginning;
        if (!install_dir_.empty())
            add(tr("Up one folder"), kItemInstallUp);
        std::vector<int> shown;
        bool game = false;
        for (std::size_t i = 0; i < install_entries_.size(); ++i)
        {
            const sys::SmbEntry &entry = install_entries_[i];
            if (entry.directory && entry.path == "sce_sys")
                game = true;
            else if (entry.directory ||
                     orion::install_kind(entry.path) != sys::GameSourceKind::none ||
                     install_listing_.packages().count(entry.path) != 0)
                shown.push_back(static_cast<int>(i));
        }
        if (game)
            add(trf("Install {0}", {install_folder_name()}), kItemInstallHere);
        const int missing = static_cast<int>(missing_packages().size());
        if (missing > 0)
            add(trf("Install all not installed ({0})", {std::to_string(missing)}),
                kItemInstallMissing);
        const int total = static_cast<int>(shown.size());
        install_page_ = std::clamp(install_page_, 0, std::max(0, (total - 1) / kPickPage));
        if (install_page_ > 0)
            add(tr("Back…"), kItemInstallLess);
        for (int i = install_page_ * kPickPage;
             i < std::min(total, (install_page_ + 1) * kPickPage); ++i)
        {
            const int at = shown[static_cast<std::size_t>(i)];
            const sys::SmbEntry &entry = install_entries_[static_cast<std::size_t>(at)];
            if (entry.directory)
                add(entry.path + "/", kItemInstallItem + at);
            else
                add(entry.path, kItemInstallItem + at, item_note(entry));
            // Two updates of a game differ at the end of their names.
            items.back().cut = ui::LabelCut::middle;
        }
        if ((install_page_ + 1) * kPickPage < total)
            add(tr("More…"), kItemInstallMore);
        if (total == 0 && !game)
            add(tr("Nothing to install here"), 0);
        menu_.set_items(std::move(items));
        open_wide_menu(feedback);
    }

    // Where it goes: each drive ORION may install to, with its free space;
    // one with too little for what is copied cannot be chosen.
    void open_place_menu(app::Feedback &feedback)
    {
        std::string report;
        save::read_file(context_.library.state_dir + "/drives-space.txt", &report, 64u << 10);
        install_places_ = orion::install_places(
            sys::on_console() ? orion::space_from_report(report) : orion::SpaceOf(preview_space),
            context_.library.drives_root, context_.library.roots);
        orion::log_share(context_.library.state_dir,
                         "install: " + std::to_string(install_places_.size()) + " place(s)");
        if (install_places_.empty())
        {
            show_note(false, tr("No drive to install to"));
            feedback.play(audio::Cue::error);
            return;
        }
        std::vector<ui::MenuItem> items;
        ui::MenuItem title = menu_item(trf("Install {0} to", {install_name_}));
        title.header = true;
        items.push_back(title);
        for (std::size_t i = 0; i < install_places_.size(); ++i)
        {
            const orion::InstallPlace &place = install_places_[i];
            ui::MenuItem item = menu_item(orion::drive_name(place.drive));
            item.shortcut = trf("{0} free", {orion::format_bytes(place.free)});
            item.tag = kItemInstallPlace + static_cast<int>(i);
            item.disabled = install_size_ > 0 && place.free < install_size_;
            items.push_back(item);
        }
        menu_.set_items(std::move(items));
        open_wide_menu(feedback);
    }

    // A tag of the install menus: true when it was one.
    bool install_item(int tag, app::Feedback &feedback)
    {
        const auto on_share = [&](const std::string &name)
        { return install_dir_.empty() ? name : install_dir_ + "/" + name; };
        if (tag == kItemInstallUp)
        {
            const std::size_t slash = install_dir_.find_last_of('/');
            install_dir_ =
                slash == std::string::npos ? std::string() : install_dir_.substr(0, slash);
            list_share_folder(feedback);
            return true;
        }
        if (tag == kItemInstallMore || tag == kItemInstallLess)
        {
            install_page_ += tag == kItemInstallMore ? 1 : -1;
            open_install_menu(feedback);
            return true;
        }
        if (tag == kItemInstallMissing)
        {
            const std::vector<std::size_t> missing = missing_packages();
            for (const std::size_t at : missing)
            {
                const sys::SmbEntry &entry = install_entries_[at];
                install_package(package_job(entry), feedback, true);
            }
            install_browsing_ = false;
            if (settings_.is_open())
                settings_.close(feedback);
            show_note(true, i18n::plural(static_cast<int>(missing.size()),
                                         "{0} package queued: Activity (L3) shows them",
                                         "{0} packages queued: Activity (L3) shows them"));
            feedback.play(audio::Cue::select);
            return true;
        }
        if (tag == kItemInstallHere)
        {
            install_source_ = sys::GameSource();
            install_source_.kind = sys::GameSourceKind::folder;
            install_source_.paths = {install_dir_};
            install_name_ = install_folder_name();
            install_size_ = 0;
            open_place_menu(feedback);
            return true;
        }
        if (tag >= kItemInstallItem &&
            tag - kItemInstallItem < static_cast<int>(install_entries_.size()))
        {
            const sys::SmbEntry entry =
                install_entries_[static_cast<std::size_t>(tag - kItemInstallItem)];
            if (entry.directory)
            {
                install_dir_ = on_share(entry.path);
                list_share_folder(feedback);
                return true;
            }
            if (install_listing_.packages().count(entry.path) != 0)
            {
                install_package(package_job(entry), feedback);
                return true;
            }
            // Each step to shares.txt: an install that ends ORION says how far it got.
            orion::log_share(context_.library.state_dir, "install: chose " + on_share(entry.path));
            install_source_ = sys::GameSource();
            install_source_.kind = orion::install_kind(entry.path);
            // An archive is named for its game; an image keeps its file's name.
            install_name_ = install_source_.kind == sys::GameSourceKind::archive
                                ? orion::install_name(entry.path)
                                : entry.path;
            install_size_ = 0;
            std::vector<std::string> names;
            for (const sys::SmbEntry &other : install_entries_)
            {
                if (!other.directory)
                    names.push_back(other.path);
            }
            const std::vector<std::string> volumes =
                install_source_.kind == sys::GameSourceKind::archive
                    ? orion::archive_volumes(names, entry.path)
                    : std::vector<std::string>{entry.path};
            for (const std::string &volume : volumes)
            {
                install_source_.paths.push_back(on_share(volume));
                for (const sys::SmbEntry &other : install_entries_)
                    install_size_ += other.path == volume ? other.size : 0;
            }
            orion::log_share(context_.library.state_dir,
                             "install: " + std::to_string(volumes.size()) + " volume(s), " +
                                 std::to_string(install_size_) + " bytes, as " + install_name_);
            open_place_menu(feedback);
            return true;
        }
        if (tag >= kItemInstallPlace &&
            tag - kItemInstallPlace < static_cast<int>(install_places_.size()))
        {
            const orion::InstallPlace &place =
                install_places_[static_cast<std::size_t>(tag - kItemInstallPlace)];
            install_browsing_ = false;
            install_source_.login = orion::share_login(install_share_, context_.library.state_dir);
            orion::log_share(context_.library.state_dir, "install: starting into " + place.path);
            if (!game_install_.start(install_source_, install_name_, place.path))
            {
                show_note(false, trf("Still installing {0}", {game_install_.name()}));
                feedback.play(audio::Cue::error);
                return true;
            }
            if (settings_.is_open())
                settings_.close(feedback); // the status line shows the progress
            show_doing(trf("Installing {0}…", {install_name_}));
            feedback.play(audio::Cue::select);
            return true;
        }
        return false;
    }

    // ---- the console's own drives, shared with PCs (payload/smbshare) ----

    void set_console_share_rows()
    {
        const std::string &state = context_.library.state_dir;
        settings_.set_console_share(orion::read_console_share(state),
                                    orion::console_share_problem(state), own_address());
    }

    void show_console_share()
    {
        set_console_share_rows();
        if (settings_.is_open())
            settings_.refresh(look_, prefs_);
    }

    void send_console_share()
    {
        std::string elf;
        if (!sys::on_console() || !save::read_file(own_file(kSmbSharePath), &elf, 8u << 20) ||
            elf.empty())
            return;
        console_share_sent_ = clock_;
        std::thread([elf = std::move(elf)]() { sys::send_payload(elf, kLoaderPort); }).detach();
    }

    // On asks for a password first when there is none; then the payload's
    // file is written and the payload sent (one running reads the file
    // again by itself, and ends when it says off).
    void console_share_changed(bool on, app::Feedback &feedback)
    {
        orion::ConsoleShare share = orion::read_console_share(context_.library.state_dir);
        if (on && share.password.empty())
        {
            console_share_waiting_ = true;
            start_typing(Typing::console_password, "");
            show_note(true, tr("Choose a password: Windows asks for it, with the user name"));
            feedback.play(audio::Cue::modal_open);
            return;
        }
        share.on = on;
        save_console_share(share, feedback);
    }

    void save_console_share(const orion::ConsoleShare &share, app::Feedback &feedback)
    {
        if (!orion::write_console_share(context_.library.state_dir, share))
        {
            show_note(false, tr("Could not save the sharing settings"));
            feedback.play(audio::Cue::error);
            show_console_share();
            return;
        }
        if (share.on && !share.password.empty())
        {
            send_console_share();
            const std::string address = own_address();
            show_note(true,
                      address.empty()
                          ? tr("Sharing this console's drives")
                          : trf("Sharing this console's drives: on a PC, open \\\\{0}", {address}));
        }
        else if (!share.on)
            show_note(true, tr("This console's drives are no longer shared"));
        feedback.play(audio::Cue::saved);
        show_console_share();
    }

    // Shared at the last start: shared again, a little after the play time
    // reader (the loader takes one at a time); and what the payload says,
    // shown when it says it.
    void follow_console_share()
    {
        if (!sys::on_console() || data_missing_)
            return;
        if (!console_share_checked_ && after_start(8.0f) && launch_pending_ <= 0.0f)
        {
            console_share_checked_ = true;
            if (orion::read_console_share(context_.library.state_dir).on)
                send_console_share();
        }
        if (console_share_sent_ > 0.0f && clock_ - console_share_sent_ > 3.0f)
        {
            console_share_sent_ = 0.0f;
            if (settings_.is_open())
                show_console_share();
        }
    }

    // The network drive typed in or found is tried (follow_share_check keeps
    // it once it opens). One that is off takes long to say so: another added
    // meanwhile waits its turn, and each is kept as itself.
    void try_share()
    {
        show_doing(trf("Checking {0}…", {orion::share_address(pending_share_)}));
        share_trials_.push_back({pending_share_, std::exchange(pending_password_, std::string())});
        if (share_trials_.size() == 1)
            start_trial();
    }
    void start_trial()
    {
        const ShareTrial &trial = share_trials_.front();
        share_check_.start(orion::share_login_with(trial.share, trial.password),
                           trial.share.folder);
    }

    // A network drive tried: kept once it opened, else what went wrong.
    void follow_share_check(app::Feedback &feedback)
    {
        std::vector<sys::SmbEntry> seen;
        std::string trouble;
        if (!share_check_.take_finished(&seen, &trouble))
            return;
        const ShareTrial trial = std::move(share_trials_.front());
        share_trials_.pop_front();
        if (!share_trials_.empty())
            start_trial();
        const std::string address = orion::share_address(trial.share);
        orion::log_share(context_.library.state_dir,
                         "console: " + address + " as " +
                             (trial.share.user.empty() ? std::string("guest") : trial.share.user) +
                             (trouble.empty() ? ": opened" : ": " + trouble));
        if (!trouble.empty())
        {
            show_news(false,
                      trf("Could not open {0}: {1}",
                          {address, orion::share_reason_in(i18n::current(), trouble)}),
                      audio::Cue::error);
            return;
        }
        const std::string &state = context_.library.state_dir;
        std::vector<orion::Share> shares = orion::load_shares(state);
        const std::string id = orion::add_share(shares, trial.share).id;
        if (!orion::save_shares(state, shares))
        {
            show_news(false, tr("Could not save the network drive"), audio::Cue::error);
            return;
        }
        orion::write_service_key(state, orion::share_password_key(id), trial.password);
        refresh_shares();
        scan_added_share(feedback);
    }

    // ---- packages (.pkg) handed to the console's installer ----

    // A package on a network drive to hand to the console's installer.
    struct PackageJob
    {
        orion::Share share;
        std::string path; // on the share
        sys::SmbEntry entry;
        orion::PackageId id;
    };

    PackageJob package_job(const sys::SmbEntry &entry) const
    {
        PackageJob job;
        job.share = install_share_;
        job.path = install_dir_.empty() ? entry.path : install_dir_ + "/" + entry.path;
        job.entry = entry;
        const auto package = install_listing_.packages().find(entry.path);
        if (package != install_listing_.packages().end())
            job.id = package->second;
        return job;
    }

    // Going to the installer now, or waiting its turn.
    bool package_busy(const PackageJob &job) const
    {
        const auto same = [&](const PackageJob &other)
        { return other.share.id == job.share.id && other.path == job.path; };
        return (package_server_.running() && same(package_job_)) ||
               std::any_of(package_queue_.begin(), package_queue_.end(), same);
    }

    // The packages in the folder listed whose game is here and they are not:
    // indexes in install_entries_.
    std::vector<std::size_t> missing_packages() const
    {
        std::vector<std::size_t> out;
        for (std::size_t i = 0; i < install_entries_.size(); ++i)
        {
            const sys::SmbEntry &entry = install_entries_[i];
            const auto package = install_listing_.packages().find(entry.path);
            if (entry.directory || package == install_listing_.packages().end() ||
                orion::package_state(package->second, installed_content_) !=
                    orion::PackageState::not_installed ||
                package_busy(package_job(entry)))
                continue;
            out.push_back(i);
        }
        return out;
    }

    // What the helper listed as ORION started, and the packages the
    // installer took since (the helper lists them at the next start).
    void refresh_installed()
    {
        installed_content_ = orion::read_installed(context_.library.state_dir);
        for (const orion::PackageId &id : packages_taken_)
            orion::mark_installed(id, &installed_content_);
    }

    // A file in the install browser: a package says whether it is in.
    std::string item_note(const sys::SmbEntry &entry) const
    {
        const auto package = install_listing_.packages().find(entry.path);
        if (package == install_listing_.packages().end())
            return size_text(entry.size);
        if (package_busy(package_job(entry)))
            return package_server_.running() && package_job_.entry.path == entry.path
                       ? tr("Installing")
                       : tr("Waiting to install");
        switch (orion::package_state(package->second, installed_content_))
        {
        case orion::PackageState::installed:
            return tr("Installed");
        case orion::PackageState::not_installed:
            return trf("Not installed  ·  {0}", {size_text(entry.size)});
        case orion::PackageState::no_game:
            return trf("Its game is not here  ·  {0}", {size_text(entry.size)});
        case orion::PackageState::unknown:
            break;
        }
        return trf("Not a package ORION can read  ·  {0}", {size_text(entry.size)});
    }

    // A package for the installer: now when nothing else is going to it,
    // else after the ones before it (quietly, when a whole folder is queued).
    void install_package(PackageJob job, app::Feedback &feedback, bool quiet = false)
    {
        const auto refuse = [&](std::string why)
        {
            if (quiet)
                return;
            show_note(false, std::move(why));
            feedback.play(audio::Cue::error);
        };
        const std::string name = job.entry.path;
        if (job.id.kind == orion::PackageKind::none)
            return refuse(trf("{0} is not a PS4 or PS5 package ORION can read", {name}));
        if (orion::package_state(job.id, installed_content_) == orion::PackageState::installed)
            return refuse(trf("{0} is already installed", {name}));
        if (package_busy(job))
            return refuse(trf("{0} is already on its way to the installer", {name}));
        // The go-between does one thing at a time; and the server may still
        // be letting go of the last one.
        if (!package_server_.closed() || !uninstall_token_.empty())
        {
            package_queue_.push_back(std::move(job));
            if (quiet)
                return;
            install_browsing_ = false;
            if (settings_.is_open())
                settings_.close(feedback);
            show_note(true, trf("{0} waits its turn: Activity (L3) shows the queue", {name}));
            feedback.play(audio::Cue::select);
            return;
        }
        if (const orion::KeptLine::Words why = start_package(job, feedback))
            remember(why, false);
    }

    // The package served from the drive, the job written, the go-between
    // sent to the ELF loader; follow_package does the rest. Why it did not
    // start, which it has told; nothing when it did.
    orion::KeptLine::Words start_package(const PackageJob &job, app::Feedback &feedback)
    {
        const auto refuse = [&](orion::KeptLine::Words why)
        {
            show_note(false, why());
            feedback.play(audio::Cue::error);
            return why;
        };
        const sys::SmbEntry &entry = job.entry;
        std::string elf;
        if (!sys::on_console() || !save::read_file(own_file(kPkgInstallPath), &elf, 8u << 20) ||
            elf.empty())
            return refuse([]() { return tr("Packages are installed on the console"); });
        const sys::SmbLogin login = orion::share_login(job.share, context_.library.state_dir);
        const std::string token = "p" + std::to_string(static_cast<long long>(std::time(nullptr)));
        if (!package_server_.start(
                token, entry.size, [login, path = job.path](std::string *error)
                { return orion::open_share_package(login, path, error); }, package_port()))
            return refuse(
                [name = entry.path]()
                {
                    return trf("Could not install {0}: {1}",
                               {name, orion::reason("the package server could not be started")});
                });
        install_browsing_ = false;
        package_job_ = job;
        package_token_ = token;
        package_name_ = entry.path;
        package_asked_ = clock_;
        package_answered_ = package_trouble_told_ = false;
        const std::string &state = context_.library.state_dir;
        std::remove((state + "/pkg-install-result.txt").c_str());
        orion::log_share(state, "package " + entry.path + " (" + job.id.content_id + "): asked");
        send_go_between(std::move(elf),
                        token + "\t" + package_server_.url() + "\t" + entry.path + "\n");
        // The status line under the header shows how far it is: Settings,
        // drawn over it, steps aside.
        if (settings_.is_open())
            settings_.close(feedback);
        show_doing(trf("Asking the console's installer for {0}…", {entry.path}));
        feedback.play(audio::Cue::select);
        return nullptr;
    }

    // The go-between that asks the console's installer, sent once its job is
    // written.
    void send_go_between(std::string elf, const std::string &job) const
    {
        save::write_soon(context_.library.state_dir + "/pkg-install.txt", job);
        std::thread(
            [elf = std::move(elf)]()
            {
                save::settle();
                sys::send_payload(elf, kLoaderPort);
            })
            .detach();
    }

    // An installed app taken away by the system's own uninstall: the
    // package go-between asks for it (payload/pkginstall, "uninstall:"), as
    // ORION's sandbox may not; follow_uninstall reads the answer.
    void start_uninstall(const Title &title, app::Feedback &feedback)
    {
        const auto refuse = [&](std::string why)
        {
            show_note(false, std::move(why));
            feedback.play(audio::Cue::error);
        };
        std::string elf;
        if (!sys::on_console() || !save::read_file(own_file(kPkgInstallPath), &elf, 8u << 20) ||
            elf.empty())
            return refuse(tr("Removing works on the console only"));
        const std::string asking = trf("Asking the console to uninstall {0}…", {title.name});
        // One job file serves both: what is going on goes first.
        if (package_server_.running() || !uninstall_token_.empty())
        {
            queue_uninstall(title.id);
            if (uninstalling(title.id))
                show_doing(asking);
            else
                show_note(true,
                          trf("{0} waits its turn: Activity (L3) shows the queue", {title.name}));
            feedback.play(audio::Cue::select);
            return;
        }
        const std::string &state = context_.library.state_dir;
        uninstall_token_ = "u" + std::to_string(static_cast<long long>(std::time(nullptr)));
        uninstall_id_ = title.id;
        uninstall_name_ = title.name;
        uninstall_asked_ = clock_;
        std::remove((state + "/pkg-install-result.txt").c_str());
        orion::log_share(state, "uninstall " + title.id + " (" + title.name + "): asked");
        send_go_between(std::move(elf), uninstall_token_ + "\tuninstall:" + title.id + "\t" +
                                            orion::one_line(title.name) + "\n");
        show_doing(asking);
        feedback.play(audio::Cue::select);
    }

    void follow_uninstall(app::Feedback &feedback)
    {
        if (uninstall_token_.empty())
            return;
        const std::string &state = context_.library.state_dir;
        std::string text;
        const bool answered = save::read_file(state + "/pkg-install-result.txt", &text, 4096) &&
                              text.rfind(uninstall_token_ + "\t", 0) == 0;
        if (!answered && clock_ - uninstall_asked_ < 30.0f)
            return;
        const std::string code = answered ? text.substr(uninstall_token_.size() + 1, 8) : "";
        save::remove_soon(state + "/pkg-install.txt");
        const bool ok = code == "00000000";
        const auto note = [ok, answered, code, name = uninstall_name_]()
        {
            return ok         ? trf("Deleted {0}", {name})
                   : answered ? trf("The console would not uninstall {0} (error {1})", {name, code})
                              : tr("The installer did not answer: is the ELF loader running?");
        };
        orion::log_share(state, "uninstall " + uninstall_id_ + ": " + (ok ? "done" : note()));
        if (ok)
        {
            console_lost(uninstall_id_);
            tabs_changed();
            ask_drive_space(); // there is more of it now
        }
        remember(note, ok);
        show_news(ok, note(), ok ? audio::Cue::erase : audio::Cue::error);
        uninstall_token_.clear();
        next_uninstall(feedback);
    }

    // An app or a game of the console's own is gone: from the tabs, from what
    // is kept of the system's titles for the next time ORION opens, and from
    // what counts as installed, or its package could not go in again.
    void console_lost(const std::string &id)
    {
        app_gone(id);
        take_apps_list(); // what is written after this is not the helper's
        orion::forget_registered(context_.library.state_dir, id);
        apps_time_ = changed_at(apps_list());
        // A look under way has read it already and writes it down again.
        look_due_ = look_due_ || registered_.running();
        std::erase_if(packages_taken_,
                      [&](const orion::PackageId &taken) { return taken.title_id == id; });
        refresh_installed();
    }

    // An app the console has no longer, however it went, and one it has again:
    // on no tab, and on them. True where that is new. An emulator's games go
    // and come with it: they are looked for again, without it or with it.
    bool app_gone(const std::string &id)
    {
        if (!removed_ids_.insert(id).second)
            return false;
        context_.apps_gone.insert(id);
        look_for_its_games(id);
        return true;
    }
    bool app_back(const std::string &id)
    {
        if (removed_ids_.erase(id) == 0)
            return false;
        context_.apps_gone.erase(id);
        look_for_its_games(id);
        return true;
    }
    void look_for_its_games(const std::string &id)
    {
        const std::vector<library::EmulatorApp> &apps = context_.library.emulator.apps;
        const Title *title = find_title(id);
        if ((title != nullptr && !library::emulator_key(*title).empty()) ||
            std::any_of(apps.begin(), apps.end(),
                        [&](const library::EmulatorApp &app) { return app.title_id == id; }))
            context_.rescan_requested = true;
    }

    // What waits for the go-between goes on once nothing else does: apps to
    // remove first, which take seconds.
    void next_for_installer(app::Feedback &feedback)
    {
        next_uninstall(feedback);
        next_package(feedback);
    }

    // The next package waiting, if one can start.
    void next_package(app::Feedback &feedback)
    {
        while (!package_queue_.empty() && package_server_.closed() && uninstall_token_.empty())
        {
            const PackageJob job = std::move(package_queue_.front());
            package_queue_.pop_front();
            if (orion::package_state(job.id, installed_content_) == orion::PackageState::installed)
                continue;
            if (const orion::KeptLine::Words why = start_package(job, feedback))
                remember(why, false);
        }
    }

    // The installer's answer, then the package read whole (or abandoned).
    void follow_package(app::Feedback &feedback)
    {
        if (!package_server_.running())
        {
            next_for_installer(feedback);
            return;
        }
        const std::string &state = context_.library.state_dir;
        const auto finish = [&](bool ok, const orion::KeptLine::Words &note)
        {
            package_server_.close();
            const std::vector<std::string> requests = package_server_.requests();
            if (requests.empty())
                orion::log_share(state, "  package server: nothing was asked for");
            for (const std::string &request : requests)
                orion::log_share(state, "  package server: " + request);
            save::remove_soon(state + "/pkg-install.txt"); // the go-between ends
            orion::log_share(state, "package " + package_name_ + ": " + note());
            if (ok)
                remember([name = package_name_]() { return trf("Installed {0}", {name}); }, true);
            else
                remember(note, false);
            show_news(ok, note(), ok ? audio::Cue::saved : audio::Cue::error);
        };
        const std::string &name = package_name_;
        // Its drive does not give it (a PC that went to sleep): said once that
        // has gone on for a while. The installer asks again for what it did
        // not get, so one that comes back goes on by itself.
        const orion::PackageServer::Trouble trouble = package_server_.trouble();
        const bool away = !trouble.what.empty();
        const auto drive_away = [name, why = away ? trouble.what
                                                  : std::string("the server did not answer")]() {
            return trf("Could not install {0}: {1}",
                       {name, orion::share_reason_in(i18n::current(), why)});
        };
        if (!away)
            package_trouble_told_ = false;
        else if (trouble.seconds >= kTroubleTold && !std::exchange(package_trouble_told_, true))
        {
            orion::log_share(state, "package " + name + ": " + trouble.what);
            show_news(false, trf("{0} waits for its network drive: {1}",
                                 {name, orion::reason(trouble.what)}));
        }
        if (!package_answered_)
        {
            std::string text;
            if (save::read_file(state + "/pkg-install-result.txt", &text, 4096) &&
                text.rfind(package_token_ + "\t", 0) == 0)
            {
                package_answered_ = true;
                const std::string code = text.substr(package_token_.size() + 1, 8);
                if (code != "00000000" && away)
                    return finish(false, drive_away);
                if (code != "00000000")
                    return finish(false,
                                  [name, code]() {
                                      return trf("The console's installer refused {0} (error {1})",
                                                 {name, code});
                                  });
                show_news(true,
                          trf("The console is installing {0}: it shows in Downloads", {name}));
                return;
            }
            // Half a minute for its answer; longer while it has the server
            // open, for then it runs, and waits for the drive.
            const bool open = package_server_.connections() > 0;
            if (clock_ - package_asked_ <= (open ? 120.0f : 30.0f))
                return;
            if (away || open)
                return finish(false, drive_away);
            finish(false,
                   []() { return tr("The installer did not answer: is the ELF loader running?"); });
            return;
        }
        // Read whole and let go of.
        if (package_server_.sent() >= package_server_.size() &&
            package_server_.connections() == 0 && package_server_.quiet_seconds() >= 20)
        {
            packages_taken_.push_back(package_job_.id);
            refresh_installed();
            arrivals_.await(package_job_.id.title_id, clock_);
            return finish(true,
                          [name]() {
                              return trf(
                                  "{0} went to the console whole: it finishes installing there",
                                  {name});
                          });
        }
        // Given up: its drive did not come back, for ten minutes, or for two
        // where others wait for the installer. Or nothing was asked for ten:
        // one that is paused in the console's Downloads keeps its connection,
        // and may take as long as it likes while nobody waits behind it.
        const bool others = !package_queue_.empty() || !uninstall_queue_.empty();
        if (away)
        {
            if (trouble.seconds >= (others ? 120 : 600))
                finish(false, drive_away);
        }
        else if (package_server_.quiet_seconds() >= 600 &&
                 (others || package_server_.connections() == 0))
            finish(false, [name]() { return trf("The installer stopped reading {0}", {name}); });
    }

    // The folder listed, then the install as it ends.
    void follow_install(app::Feedback &feedback)
    {
        std::vector<sys::SmbEntry> entries;
        std::string error;
        if (install_listing_.take_finished(&entries, &error) && install_browsing_)
        {
            if (!error.empty())
            {
                install_browsing_ = false;
                if (menu_.is_open())
                    menu_.close(feedback);
                show_note(false, trf("Network drive: {0}", {orion::reason(error)}));
                feedback.play(audio::Cue::error);
            }
            else
            {
                install_entries_ = std::move(entries);
                refresh_installed();
                open_install_menu(feedback);
            }
        }
        space_changed_ = game_install_.take_cleared() || space_changed_;
        orion::GameInstall::Result done;
        if (!game_install_.take_finished(&done))
            return;
        const std::string &name = game_install_.name();
        using Problem = orion::GameInstall::Problem;
        std::string into;
        for (const std::string &path : done.installed)
            into += (into.empty() ? "into " : ", ") + path;
        orion::log_share(context_.library.state_dir,
                         "install " + name + ": " +
                             (done.ok
                                  ? into
                                  : "problem " + std::to_string(static_cast<int>(done.problem)) +
                                        " " + done.detail));
        remember([name, done]() { return orion::install_end_text(name, done); }, done.ok);
        const bool wanted = done.ok || done.problem == Problem::stopped;
        std::optional<audio::Cue> cue;
        if (!wanted)
            cue = audio::Cue::error;
        else if (done.ok)
            cue = audio::Cue::saved;
        show_news(wanted, orion::install_end_text(name, done), cue);
        if (done.ok)
            games_installed(done.installed);
        if (settings_.is_open())
        {
            settings_.set_installing("");
            settings_.refresh(look_, prefs_);
        }
    }

    // Games were put where ShadowMountPlus looks. The library lists each from
    // there at once; and the system is asked for its titles until it has them
    // too, with the picture and the name it knows an image by.
    void games_installed(const std::vector<std::string> &paths)
    {
        bool back = false;
        for (const std::string &path : paths)
        {
            const std::string id = library::title_id_at(path);
            arrivals_.await(id, clock_);
            back = app_back(id) || back; // deleted since ORION opened, and here again
            context_.installed_games.push_back(path);
        }
        if (back)
            tabs_changed();
        ask_drive_space(); // there is less of it now
    }

    // ---- the titles the system has (orion/registered_titles.hpp) ----
    // Looked for as ORION opens, once the helper has listed what is installed
    // (ORION may not read that itself), and after something was installed. One
    // look at a time: what is asked for while one runs may have come after it
    // had read, so another follows it.
    void follow_registered()
    {
        const std::string &state = context_.library.state_dir;
        if (!sys::on_console() || state.empty())
            return;
        if (registered_.take_finished())
        {
            if (registered_.result().changed)
                context_.registered_changed = true;
            if (!look_due_ && registered_.result().server)
                take_registered();
        }
        if (arrivals_.look_due(clock_))
        {
            playtime_asked_ = -1.0f; // the helper goes out again
            look_due_ = true;
            ask_drive_space();
        }
        if (look_due_ && !registered_.running())
        {
            look_due_ = false;
            look_sees_all_ = helper_listed_;
            registered_.start(state, ftp_port(), context_.library.shadowmount_port);
        }
    }

    // What is installed, as the helper lists it.
    std::string apps_list() const
    {
        return context_.library.state_dir + "/" + orion::kSystemApps + "/index.txt";
    }

    // The helper has listed them again: they are looked for, and what is new
    // joins the library.
    void take_apps_list()
    {
        const std::int64_t listed = changed_at(apps_list());
        if (listed == apps_time_ || listed == 0)
            return;
        apps_time_ = listed;
        helper_listed_ = true;
        look_due_ = true;
        // It copied their pictures again where the system's had changed: with
        // no FTP server those are the ones to show.
        if (icons_waiting_.empty() && !icon_copies_.running() && !icon_copies_.result().server)
            request_icons();
    }

    // The tabs follow what the system has. An app uninstalled from the home
    // screen was still listed here, as it is in the library until ORION has
    // been opened twice; and one that was installed again was not.
    void take_registered()
    {
        std::string list;
        if (!save::read_file(context_.library.state_dir + "/registered.tsv", &list, 4u << 20))
            return;
        bool changed = false;
        if (look_sees_all_)
        {
            const std::unordered_set<std::string> there = orion::listed_ids(list);
            for (const Title &title : titles())
            {
                if (title.source != library::Source::installed)
                    continue;
                if (there.count(title.id) == 0)
                {
                    if (!app_gone(title.id))
                        continue;
                    unlisted_ids_.insert(title.id);
                    changed = true;
                }
                else if (unlisted_ids_.erase(title.id) > 0)
                    changed = app_back(title.id) || changed;
            }
        }
        const std::vector<std::string> arrived = arrivals_.listed(list);
        for (const std::string &id : arrived)
            changed = app_back(id) || changed;
        if (changed)
            tabs_changed();
        if (!arrived.empty())
            request_for_joined(); // the system has something of them now
    }

    void open_settings(app::Feedback &feedback)
    {
        ready_settings();
        settings_.open(look_, prefs_, feedback);
    }

    // What Settings shows of the library, as it is now.
    void ready_settings()
    {
        settings_.set_installing(game_install_.running() ? game_install_.name() : std::string());
        settings_.set_background(!background_file().empty());
        setup_.set_background(!background_file().empty());
        settings_.set_shares(orion::load_shares(context_.library.state_dir), share_status_.text());
        set_console_share_rows();
        settings_.set_tabs(every_tab());
        settings_.set_labels(every_label());
        settings_.set_version(context_.version);
        settings_.set_storage(context_.library.self_path,
                              orion::count_files(backdrop_folder(), ".png"));
        // How full each drive is: the helper's last answer now, a fresh one
        // asked for (follow_drive_space shows it when it comes).
        show_drive_space();
        ask_drive_space();
        settings_.set_current_tab(active_key());
    }

    // The drives as the launch helper last saw them (drives-space.txt); on a
    // PC, the invented ones.
    void show_drive_space()
    {
        std::string report;
        const std::string file = context_.library.state_dir + "/drives-space.txt";
        bool answer = false;
        if (sys::on_console())
        {
            const std::int64_t written = changed_at(file);
            answer = drive_space_asked_ >= 0.0f && written != drive_space_time_;
            drive_space_time_ = written;
            save::read_file(file, &report, 64u << 10);
        }
        const std::vector<orion::Drive> drives =
            orion::find_drives(titles(), sys::on_console() ? orion::space_from_report(report)
                                                           : orion::SpaceOf(preview_space));
        if (answer)
        {
            // Box art may go to a drive with nothing on it, which only this
            // tells of.
            drive_space_asked_ = -1.0f;
            drives_there_.seen(drives);
            find_art_folder();
            art_move_waits_ = art_move_waits_ &&
                              !drives_there_.has(chosen_art_folder(), context_.library.drives_root);
        }
        home_space_.clear();
        if (!drives.empty() && drives.front().kind == orion::DriveKind::console &&
            drives.front().space.capacity > 0)
            home_space_ =
                orion::drive_name(drives.front().path) + ": " +
                trf("{0} free of {1}", {orion::format_bytes(drives.front().space.free),
                                        orion::format_bytes(drives.front().space.capacity)});
        settings_.set_drives(drives);
    }

    // The helper (payload/launcher, "@space") asks the system, which refuses
    // ORION. What an earlier start left changed is put back on the same way.
    void ask_drive_space()
    {
        const std::string &dir = context_.library.state_dir;
        if (!sys::on_console() || data_missing_ || dir.empty() || launch_pending_ > 0.0f)
            return;
        drive_space_asked_ = clock_;
        drive_space_time_ = changed_at(dir + "/drives-space.txt"); // one from before is none
        orion::HandOver::Load load;
        load.request = "@space\n" + orion::put_back_request(context_.library.emulator.apps, dir);
        hand_over(std::move(load));
    }

    // Files came or went: the drives' space is asked for again once nothing
    // is under way that brings more of them, not after every game of many.
    void ask_changed_space()
    {
        if (!space_changed_ || launch_pending_ > 0.0f || romm_launch_after_ ||
            romm_download_.running() || !romm_queue_.empty())
            return;
        space_changed_ = false;
        ask_drive_space();
    }

    // The helper's answer, once it is written: Storage shows it.
    void follow_drive_space()
    {
        ask_changed_space();
        if (drive_space_asked_ < 0.0f ||
            static_cast<int>(clock_ * 2.0f) == static_cast<int>((clock_ - last_dt_) * 2.0f))
            return;
        if (clock_ - drive_space_asked_ > 15.0f) // nothing on the console runs it
        {
            drive_space_asked_ = -1.0f;
            drives_there_.unanswered();
            find_art_folder();
            return;
        }
        const std::int64_t answered = changed_at(context_.library.state_dir + "/drives-space.txt");
        if (answered == 0 || answered == drive_space_time_)
            return;
        show_drive_space();
        if (settings_.is_open() && settings_.section() == orion::SettingsPanel::Section::storage)
            settings_.refresh(look_, prefs_);
    }

    // The PC preview has no console drives: two invented ones, so its
    // pictures show the Drives rows.
    static bool preview_space(const std::string &path, orion::DriveSpace *space)
    {
        constexpr std::uint64_t kGb = 1000ull * 1000ull * 1000ull;
        if (path == "/data")
            *space = {825 * kGb, 312 * kGb};
        else if (path == "/mnt/usb1")
            *space = {2000 * kGb, 1460 * kGb};
        else
            return false;
        return true;
    }

    // Every tab ORION can show, in tab bar order, hidden ones included.
    std::vector<orion::TabEntry> every_tab() const
    {
        std::vector<orion::TabEntry> tabs;
        for (const Shelf &shelf : kShelves)
            tabs.push_back({shelf.key, tab_label(shelf.key, tr(shelf.name))});
        if (prefs_.group_systems && (!emulator_.systems.empty() || !emulator_.apps.empty()))
            tabs.push_back({kEmulatorsTab, tab_label(kEmulatorsTab, tr("Emulators"))});
        for (const library::System &system : emulator_.systems)
            tabs.push_back(
                {"sys:" + system.name, tab_label("sys:" + system.name, system.short_name)});
        for (const orion::CustomTab &tab : prefs_.tabs)
            tabs.push_back({"tab:" + tab.id, tab.name});
        // Hidden too, while there is something on it: renamed or hidden like
        // the others.
        if (any_hidden())
            tabs.push_back({kHiddenTab, tab_label(kHiddenTab, tr("Hidden"))});
        std::vector<std::string> keys;
        keys.reserve(tabs.size());
        for (const orion::TabEntry &tab : tabs)
            keys.push_back(tab.key);
        std::vector<orion::TabEntry> ordered;
        for (const std::string &key : prefs_.ordered_tabs(keys))
        {
            for (const orion::TabEntry &tab : tabs)
            {
                if (tab.key == key)
                    ordered.push_back(tab);
            }
        }
        return ordered;
    }

    bool any_hidden() const
    {
        return !prefs_.hidden_titles.empty() &&
               std::any_of(titles().begin(), titles().end(),
                           [&](const Title &t) { return prefs_.title_hidden(t.id); });
    }

    // Whether one of these at least can sit on Games, Homebrew or Media: a game
    // for an emulator stays with its system (orion/tab_titles.hpp).
    bool shelves_take(const std::vector<std::string> &ids) const
    {
        return std::any_of(ids.begin(), ids.end(),
                           [&](const std::string &id)
                           {
                               const Title *title = find_title(id);
                               return title != nullptr && !title->is_rom();
                           });
    }

    // What was hidden, and how to see it again: the Hidden tab is off the tab
    // bar until the player shows it.
    std::string hidden_note(const std::string &hidden) const
    {
        return hidden + ". " +
               trf("To bring back: Settings, Tabs, {0}", {tab_label(kHiddenTab, tr("Hidden"))});
    }

    // Hides titles or shows them again, whichever of its IDs the next search
    // knows each by (library::keep_titles): a game that is listed twice came
    // back as the other one. How many there were.
    int set_hidden(const std::vector<std::string> &ids, bool hide)
    {
        const std::unordered_set<std::string> these(ids.begin(), ids.end());
        std::vector<std::string> others;
        for (const auto &[other, game] : context_.library.known_as)
        {
            if (these.count(game) != 0)
                others.push_back(other);
        }
        const int changed = prefs_.hide_titles(ids, hide);
        prefs_.hide_titles(others, hide);
        return changed;
    }

    // A folder of the player's games: listed, and looked through.
    void add_rom_folder(const std::string &path, const std::string &emulator,
                        app::Feedback &feedback)
    {
        const bool added = prefs_.add_rom_folder(path, emulator);
        save_prefs();
        scan_emulators(feedback);
        show_doing(added ? trf("Added {0}: looking for its games", {path})
                         : tr("Looking for emulators and their games…"));
    }

    // Scan for emulators: the app does it (it owns the titles and their
    // pictures), then update() sees a new generation with no scan left.
    void scan_emulators(app::Feedback &feedback)
    {
        context_.rescan_requested = true;
        scan_asked_ = true;
        say_scan([]() { return tr("Looking for emulators and their games…"); });
        if (settings_.is_open())
            settings_.refresh(look_, prefs_);
        if (setup_.is_open())
            setup_.refresh(look_, prefs_);
        feedback.play(audio::Cue::select);
    }

    // What Settings and the setup say under Scan for emulators.
    void say_scan(orion::KeptLine::Words words)
    {
        scan_status_.say(std::move(words));
        settings_.set_scan_status(scan_status_.text());
        setup_.set_scan_status(scan_status_.text());
    }

    void emulators_scanned()
    {
        const library::Emulator &emulator = context_.library.emulator;
        int games = 0;
        for (const library::EmulatorApp &app : emulator.apps)
            games += app.games;
        say_scan(
            [apps = static_cast<long long>(emulator.apps.size()), games]()
            {
                return trf("Found {0}, {1}", {i18n::plural(apps, "{0} emulator", "{0} emulators"),
                                              i18n::plural(games, "{0} game", "{0} games")});
            });
        game_sizes_.forget_all(); // a file may be another by now
        sized_id_.clear();
        rebuild_tabs(active_key());
        restyle();
        rebuild();
        panels_follow();
        show_news(true, scan_status_.text(), audio::Cue::complete);
        // New games look for their box art, as at start-up.
        if (prefs_.auto_art && sys::on_console())
            start_art(false);
    }

    // While Settings previews a tab's page, the library shows that tab (its
    // own theme, view and covers, as they are being chosen), then goes back
    // to the tab it was on. A hidden tab has nothing to show. A sub-tab is
    // found in every tab's row, not only the open one (issue #28).
    void follow_preview()
    {
        const std::string want = settings_.preview_tab();
        bool shown = std::find(tab_keys_.begin(), tab_keys_.end(), want) != tab_keys_.end() ||
                     std::find(sub_keys_.begin(), sub_keys_.end(), want) != sub_keys_.end();
        for (const auto &[parent, row] : child_rows_)
        {
            for (const auto &entry : row)
                shown = shown || entry.first == want;
        }
        if (!want.empty() && shown && want != active_key())
        {
            if (preview_return_.empty())
                preview_return_ = active_key();
            show_tab(want);
        }
        else if (want.empty() && !preview_return_.empty())
        {
            show_tab(preview_return_);
            preview_return_.clear();
        }
    }

    void show_tab(const std::string &key)
    {
        rebuild_tabs(key);
        restyle();
        rebuild();
    }

    // Titles joined while ORION runs (the system's registered ones): every
    // index into them is rebuilt, quietly.
    void library_changed()
    {
        rebuild_tabs(active_key());
        restyle();
        rebuild();
        panels_follow();
        try_on_again();
        request_for_joined();
    }

    // Titles that joined (installed while ORION ran) get their pictures.
    void request_for_joined()
    {
        if (prefs_.game_backgrounds && sys::on_console())
            request_backdrops();
        if (prefs_.title_music && sys::on_console())
            request_songs();
    }

    // After the tabs changed: the tab bar, the covers and Settings follow.
    void tabs_changed()
    {
        save_prefs();
        rebuild_tabs(active_key());
        restyle();
        rebuild();
        panels_follow();
    }

    // Settings and the setup list the tabs, the systems, the labels and the
    // games as they are now, open or not. Their rows go by a place in those
    // lists: one left as it was would be answered as whatever is there now.
    void panels_follow()
    {
        settings_.set_tabs(every_tab());
        settings_.set_labels(every_label());
        settings_.set_version(context_.version);
        if (settings_.is_open())
            settings_.rebuild_nav(look_, prefs_);
        const std::vector<Title> &all = titles();
        setup_.set_titles(
            static_cast<int>(std::count_if(all.begin(), all.end(), [&](const Title &title)
                                           { return !title.is_rom() && !gone(title); })));
        setup_.set_tabs(every_tab());
        setup_.set_games(setup_games());
        if (setup_.is_open())
            setup_.refresh(look_, prefs_);
    }

    // Deleted or uninstalled since the library was read: in titles() until it
    // is read again, and on no list to choose from meanwhile. The tabs leave
    // such titles out themselves (tab_facts).
    bool gone(const Title &title) const
    {
        return removed_ids_.count(title.id) != 0;
    }

    // The console's titles, by name, as the setup's Your games and Labels
    // list them; games for an emulator stay on their system's tab.
    std::vector<orion::SetupPanel::Game> setup_games() const
    {
        std::vector<orion::SetupPanel::Game> games;
        for (const Title &title : titles())
        {
            if (!title.is_rom() && !gone(title))
                games.push_back({title.id, title.name, shelf_key_of(title)});
        }
        std::stable_sort(games.begin(), games.end(),
                         [](const orion::SetupPanel::Game &a, const orion::SetupPanel::Game &b)
                         { return name_before(a.name, b.name); });
        return games;
    }

    // The language the prefs ask for, everywhere: the text built ahead of
    // time (tabs, rows, the keyboard's keys) is built again in it.
    void use_language()
    {
        i18n::use(languages_.pick(prefs_.language, sys::system_language()));
        key_page_.speak(i18n::current());
        const std::vector<orion::LanguageChoice> choices =
            languages_.choices(sys::system_language());
        settings_.set_languages(choices);
        setup_.set_languages(choices);
        keys_.style.space_label = i18n::tr("Space");
        keys_.style.done_label = i18n::tr("Done");
        continue_.title = tr("Continue playing");
        full_.speak();
        // The hint bar holds pointers: its words live in hint_words_.
        hint_words_ = {tr("System"), tr("Shelf"), tr("Launch"),  tr("Favourite"),
                       tr("Search"), tr("More"),  tr("Settings")};
        hints_ = {ui::Hint{ui::Button::l2, hint_words_[0].c_str(), ui::Button::r2},
                  ui::Hint{ui::Button::l1, hint_words_[1].c_str(), ui::Button::r1},
                  ui::Hint{ui::Button::cross, hint_words_[2].c_str()},
                  ui::Hint{ui::Button::square, hint_words_[3].c_str()},
                  ui::Hint{ui::Button::triangle, hint_words_[4].c_str()},
                  ui::Hint{ui::Button::options, hint_words_[5].c_str()},
                  ui::Hint{ui::Button::right_stick, hint_words_[6].c_str()}};
        // Under a tab with tabs inside it, L2 and R2 step through them.
        nested_word_ = tr("Sub-tab");
        nested_hints_ = hints_;
        nested_hints_[0] = ui::Hint{ui::Button::l2, nested_word_.c_str(), ui::Button::r2};
        // A tab with no title on it has none to start, to star or to act on.
        empty_hints_ = {hints_[0], hints_[1], hints_[4], hints_[6]};
        empty_nested_hints_ = empty_hints_;
        empty_nested_hints_[0] = nested_hints_[0];
        // In Cases view the right stick turns the case in focus.
        turn_word_ = tr("Turn");
        const ui::Hint turn{ui::Button::right_stick, turn_word_.c_str()};
        for (std::size_t i = 0, j = 0; i < cases_hints_.size(); ++i)
        {
            const bool here = i == 3;
            cases_hints_[i] = here ? turn : hints_[j];
            cases_nested_hints_[i] = here ? turn : nested_hints_[j];
            if (!here)
                ++j;
        }
        // While selecting, and while arranging a tab: what the buttons do then.
        mode_words_ = {tr("Tick"),      tr("Actions"),  tr("Done"),    tr("Move"),
                       tr("Keep here"), tr("Put back"), tr("Tick all")};
        select_hints_ = {ui::Hint{ui::Button::cross, mode_words_[0].c_str()},
                         ui::Hint{ui::Button::square, mode_words_[6].c_str()},
                         ui::Hint{ui::Button::options, mode_words_[1].c_str()},
                         ui::Hint{ui::Button::circle, mode_words_[2].c_str()}};
        arrange_hints_ = {ui::Hint{ui::Button::dpad, mode_words_[3].c_str()},
                          ui::Hint{ui::Button::cross, mode_words_[4].c_str()},
                          ui::Hint{ui::Button::circle, mode_words_[5].c_str()}};
        close_word_ = tr("Close");
        look_hint_ = ui::Hint{ui::Button::circle, close_word_.c_str()};
    }

    // Where the folder browser starts; the ones not plugged in are left out.
    void set_browse_places()
    {
        std::vector<std::pair<std::string, std::string>> places;
        places.reserve(12);
        for (int i = 0; i < 8; ++i)
            places.emplace_back(trf("USB drive {0}", {std::to_string(i + 1)}),
                                "/mnt/usb" + std::to_string(i));
        places.emplace_back(tr("Extended storage"), "/mnt/ext0");
        places.emplace_back(trf("Extended storage {0}", {"2"}), "/mnt/ext1");
        places.emplace_back(tr("The console's storage"), "/data");
        if (!sys::on_console())
            places.emplace_back(tr("This folder (PC preview)"), ".");
        settings_.set_browse_places(std::move(places));
    }

    // What was put into words in the language before this one, and stays on
    // screen until there is something newer to say: said again.
    void say_again()
    {
        for (orion::KeptLine *line : {&share_status_, &romm_status_, &scan_status_, &art_status_,
                                      &art_move_status_, &update_status_, &shared_status_})
            line->say_again();
        settings_.set_shares(orion::load_shares(context_.library.state_dir), share_status_.text());
        settings_.set_romm(romm_base(), !romm_token().empty(), romm_status_.text());
        settings_.set_scan_status(scan_status_.text());
        setup_.set_scan_status(scan_status_.text());
        settings_.set_art_status(art_status_.text());
        settings_.set_art_move(art_move_status_.text());
        settings_.set_update_status(update_status_.text());
        settings_.set_shared_themes(catalogue_.themes(), shared_status_.text());
        set_console_share_rows(); // with why the drives are not shared
        for (std::size_t i = 0; i < finished_.size(); ++i)
        {
            finished_words_[i].say_again();
            finished_[i].text = finished_words_[i].text();
        }
        // The drives by name: beside ORION's own, in Settings, and where the
        // folder browser starts.
        show_drive_space();
        set_browse_places();
    }

    void language_changed(app::Feedback &feedback)
    {
        save_prefs();
        use_language();
        say_again();
        rebuild_tabs(active_key());
        restyle();
        rebuild();
        panels_follow();
        feedback.play(audio::Cue::select);
    }

    void update_setup(const InputFrame &input, app::Feedback &feedback)
    {
        switch (setup_.handle(input, feedback, &look_, &prefs_))
        {
        case orion::SetupPanel::Change::language:
            language_changed(feedback);
            break;
        case orion::SetupPanel::Change::look:
            restyle();
            orion::save_look(context_.library.state_dir, look_);
            break;
        case orion::SetupPanel::Change::prefs:
            request_wanted();
            tabs_changed();
            break;
        case orion::SetupPanel::Change::art_folder:
            art_folder_changed();
            break;
        case orion::SetupPanel::Change::scan_emulators:
            scan_emulators(feedback);
            break;
        case orion::SetupPanel::Change::finished:
            tabs_changed();
            break;
        case orion::SetupPanel::Change::new_tab:
            new_tab_parent_.clear();
            new_tab_ask_ = false; // the setup's tabs step places tabs itself
            start_typing(Typing::new_tab, "");
            break;
        case orion::SetupPanel::Change::new_label:
            start_typing(Typing::new_label, "");
            break;
        case orion::SetupPanel::Change::choose_background:
            pick_background(feedback);
            break;
        case orion::SetupPanel::Change::clear_background:
            clear_background();
            break;
        case orion::SetupPanel::Change::none:
            break;
        }
    }

    // The autostart payload, where the jailbreak's autoloader finds it.
    std::string autostart_payload() const
    {
        const std::string &self = context_.library.self_path;
        return (self.empty() ? "/data/homebrew/" + own_title_id() : self) +
               "/assets/payloads/orion-autostart.elf";
    }

    void update_settings(const InputFrame &input, app::Feedback &feedback)
    {
        follow_settings(settings_.handle(input, feedback, &look_, &prefs_), feedback);
    }

    // What a row of Settings changed or asked for.
    void follow_settings(orion::SettingsPanel::Change change, app::Feedback &feedback)
    {
        switch (change)
        {
        case orion::SettingsPanel::Change::ask:
            ask_first(
                settings_.question(), [this](app::Feedback &later)
                { follow_settings(settings_.agree(&look_, &prefs_), later); }, feedback);
            break;
        case orion::SettingsPanel::Change::language:
            language_changed(feedback);
            break;
        case orion::SettingsPanel::Change::look:
            restyle();
            orion::save_look(context_.library.state_dir, look_);
            break;
        case orion::SettingsPanel::Change::prefs:
            if (prefs_.reopen_after_rest && !std::exchange(watcher_sent_, true))
                start_resume_watcher();
            watcher_sent_ = prefs_.reopen_after_rest;
            request_wanted();
            tabs_changed();
            break;
        case orion::SettingsPanel::Change::new_tab:
            // Named first, then asked where it goes (ask_tab_place).
            new_tab_parent_.clear();
            new_tab_ask_ = true;
            start_typing(Typing::new_tab, "");
            feedback.play(audio::Cue::modal_open);
            break;
        case orion::SettingsPanel::Change::new_sub_tab:
            new_tab_parent_ = settings_.tab_id();
            new_tab_ask_ = false;
            start_typing(Typing::new_tab, "");
            feedback.play(audio::Cue::modal_open);
            break;
        case orion::SettingsPanel::Change::new_label:
            start_typing(Typing::new_label, "");
            feedback.play(audio::Cue::modal_open);
            break;
        case orion::SettingsPanel::Change::console_share:
            console_share_changed(settings_.console_share().on, feedback);
            break;
        case orion::SettingsPanel::Change::type_console_user:
            start_typing(Typing::console_user,
                         orion::read_console_share(context_.library.state_dir).user);
            feedback.play(audio::Cue::modal_open);
            break;
        case orion::SettingsPanel::Change::type_console_password:
            start_typing(Typing::console_password, "");
            feedback.play(audio::Cue::modal_open);
            break;
        case orion::SettingsPanel::Change::add_share:
            pending_share_ = orion::Share();
            finding_shares_ = false;
            start_typing(Typing::share_address, "");
            feedback.play(audio::Cue::modal_open);
            break;
        case orion::SettingsPanel::Change::find_shares:
        {
            const std::string own = own_address();
            if (own.empty())
            {
                show_note(false, tr("The console is not on a network"));
                feedback.play(audio::Cue::error);
                break;
            }
            finder_.find(own, context_.library.state_dir);
            waiting_menu(tr("Looking for drives on your network…"), feedback);
            break;
        }
        case orion::SettingsPanel::Change::install_game:
            browse_share(settings_.share_id(), feedback);
            break;
        case orion::SettingsPanel::Change::stop_install:
            game_install_.cancel();
            settings_.set_installing("");
            settings_.refresh(look_, prefs_);
            feedback.play(audio::Cue::select);
            break;
        case orion::SettingsPanel::Change::scan_shares:
            scan_shares(feedback, true);
            break;
        case orion::SettingsPanel::Change::remove_share:
        {
            const std::string &state = context_.library.state_dir;
            const std::string id = settings_.share_id();
            std::vector<orion::Share> shares = orion::load_shares(state);
            for (const orion::Share &share : shares)
            {
                if (share.id == id)
                    orion::log_share(state, "removed " + orion::share_address(share) +
                                                " (Settings, Network drives)");
            }
            std::erase_if(shares, [&](const orion::Share &s) { return s.id == id; });
            orion::save_shares(state, shares);
            orion::write_service_key(state, orion::share_password_key(id), "");
            refresh_shares();
            context_.rescan_requested = true; // its games leave the library
            show_note(true, tr("Network drive removed"));
            feedback.play(audio::Cue::saved);
            break;
        }
        case orion::SettingsPanel::Change::rename_label:
        {
            menu_label_ = settings_.label_id();
            const orion::Label *label = prefs_.label(menu_label_);
            start_typing(Typing::rename_label, label != nullptr ? label->text : std::string());
            feedback.play(audio::Cue::modal_open);
            break;
        }
        case orion::SettingsPanel::Change::save_theme:
            start_typing(Typing::theme_name, "");
            feedback.play(audio::Cue::modal_open);
            break;
        case orion::SettingsPanel::Change::browse_themes:
            // The list of an earlier look stays up while GitHub is asked anew.
            catalogue_.list();
            show_shared_themes([]() { return tr("Looking for themes…"); });
            settings_.refresh(look_, prefs_);
            feedback.play(audio::Cue::select);
            break;
        case orion::SettingsPanel::Change::get_theme:
            // Kept at once when its file is here (it was tried on), else
            // when it arrives.
            keep_file_ = settings_.shared_theme();
            if (shared_texts_.count(keep_file_) == 0)
                show_doing(tr("Getting the theme…"));
            feedback.play(audio::Cue::saved);
            break;
        case orion::SettingsPanel::Change::rename_tab:
        {
            menu_tab_ = settings_.tab_id();
            const orion::CustomTab *tab = prefs_.tab(menu_tab_);
            start_typing(Typing::rename_tab,
                         tab != nullptr ? tab->name : prefs_.tab_name(menu_tab_));
            feedback.play(audio::Cue::modal_open);
            break;
        }
        case orion::SettingsPanel::Change::art_folder:
            art_folder_changed();
            break;
        case orion::SettingsPanel::Change::type_romm_url:
            start_typing(Typing::romm_url,
                         orion::read_service_key(context_.library.state_dir, orion::kRommUrl));
            feedback.play(audio::Cue::modal_open);
            break;
        case orion::SettingsPanel::Change::type_romm_code:
            start_typing(Typing::romm_code, "");
            feedback.play(audio::Cue::modal_open);
            break;
        case orion::SettingsPanel::Change::romm_sync:
            sync_romm(feedback, true);
            break;
        case orion::SettingsPanel::Change::romm_browse:
            open_romm_browser(feedback);
            break;
        case orion::SettingsPanel::Change::choose_background:
            settings_.close(feedback);
            pick_background(feedback);
            background_from_settings_ = true;
            break;
        case orion::SettingsPanel::Change::clear_background:
            clear_background();
            feedback.play(audio::Cue::saved);
            break;
        case orion::SettingsPanel::Change::restore_look:
            restyle();
            orion::save_look(context_.library.state_dir, look_);
            save_prefs();
            clear_background();
            feedback.play(audio::Cue::saved);
            break;
        case orion::SettingsPanel::Change::type_grid_key:
            start_typing(Typing::grid_key, grid_key());
            feedback.play(audio::Cue::modal_open);
            break;
        case orion::SettingsPanel::Change::type_art_folder:
            start_typing(Typing::art_folder, !settings_.own_art_folder().empty()
                                                 ? settings_.own_art_folder()
                                                 : chosen_art_folder());
            feedback.play(audio::Cue::modal_open);
            break;
        case orion::SettingsPanel::Change::add_rom_folder:
            folder_emulator_ = settings_.emulator_page();
            start_typing(Typing::rom_folder, folder_emulator_ == "porpoise"    ? "/mnt/usb0/games"
                                             : folder_emulator_ == "ps5sx2"    ? "/mnt/usb0/PS2"
                                             : folder_emulator_ == "ecam"      ? "/mnt/usb0/switch"
                                             : folder_emulator_ == "eden"      ? "/mnt/usb0/switch"
                                             : folder_emulator_ == "eglantine" ? "/mnt/usb0/switch"
                                             : folder_emulator_ == "mariachii" ? "/mnt/usb0/switch2"
                                             : folder_emulator_ == "psswanstation" ? "/mnt/usb0/psx"
                                             : folder_emulator_ == "ps5x360" ? "/mnt/usb0/xbox360"
                                             : folder_emulator_ == "ps5sx3"  ? "/mnt/usb0/PS3"
                                                                             : "/mnt/usb0/roms");
            feedback.play(audio::Cue::modal_open);
            break;
        case orion::SettingsPanel::Change::add_folder:
        {
            const std::string path = settings_.browse_result();
            if (!orion::valid_art_dir(path))
            {
                show_note(false, trf("A game folder goes under /data or /mnt: {0}", {path}));
                feedback.play(audio::Cue::error);
                break;
            }
            add_rom_folder(path, settings_.emulator_page(), feedback);
            break;
        }
        case orion::SettingsPanel::Change::folders:
            save_prefs();
            scan_emulators(feedback);
            break;
        case orion::SettingsPanel::Change::scan_emulators:
            // The scan reads the prefs from disk (Every version of a game).
            save_prefs();
            scan_emulators(feedback);
            break;
        case orion::SettingsPanel::Change::sound:
            // The app applies the volumes and saves them (Context::settings).
            context_.settings_changed = true;
            settings_.refresh(look_, prefs_);
            break;
        case orion::SettingsPanel::Change::skip_song:
            context_.skip_song = true;
            feedback.play(audio::Cue::select);
            break;
        case orion::SettingsPanel::Change::install_update:
            settings_.close(feedback);
            install_update(feedback);
            break;
        case orion::SettingsPanel::Change::whats_new:
        {
            const orion::WhatsNewNotes notes = whats_new_notes();
            if (notes.items.empty())
            {
                show_note(false, tr("This version has no notes"));
                feedback.play(audio::Cue::error);
                break;
            }
            settings_.close(feedback);
            whats_new_.open(notes, feedback);
            break;
        }
        case orion::SettingsPanel::Change::check_updates:
            check_for_updates(true);
            feedback.play(audio::Cue::select);
            break;
        case orion::SettingsPanel::Change::run_setup:
            settings_.close(feedback);
            setup_.open(look_, prefs_, feedback);
            break;
        case orion::SettingsPanel::Change::copy_backdrops:
        {
            // Every copy goes, and every title without a picture is asked about again.
            const int gone = orion::remove_files(backdrop_folder(), ".png") +
                             orion::remove_files(backdrop_folder(), ".none");
            std::erase_if(payload_asked_,
                          [](const std::string &line) { return line.rfind("pic0 ", 0) == 0; });
            request_backdrops();
            settings_.set_storage(context_.library.self_path, 0);
            settings_.refresh(look_, prefs_);
            show_note(true, trf("Copying the game backgrounds again ({0} cleared)",
                                {std::to_string(gone)}));
            feedback.play(audio::Cue::select);
            break;
        }
        case orion::SettingsPanel::Change::fetch_art:
            feedback.play(start_art(true) ? audio::Cue::select : audio::Cue::error);
            break;
        case orion::SettingsPanel::Change::fetch_backs:
            // The games no back was found for are forgotten, then asked anew.
            if (!art_.running())
            {
                std::remove((context_.library.state_dir + "/art/tried-full.txt").c_str());
                full_asked_.clear();
            }
            feedback.play(start_art(true) ? audio::Cue::select : audio::Cue::error);
            break;
        case orion::SettingsPanel::Change::none:
            break;
        }
    }

    // ---- the keyboard ----

    void start_typing(Typing typing, std::string text)
    {
        typing_ = typing;
        if (typing == Typing::search)
            query_ = std::move(text);
        else
            name_ = std::move(text);
        keys_.style.max_length = static_cast<int>(orion::typing_limit(typing));
        keys_.set_length(static_cast<int>(buffer().size()));
    }

    std::string &buffer()
    {
        return typing_ == Typing::search ? query_ : name_;
    }

    void type(std::string_view utf8)
    {
        if (!orion::type_text(&buffer(), utf8, orion::typing_limit(typing_)))
            return;
        if (typing_ == Typing::search)
            rebuild();
    }

    void erase()
    {
        orion::erase_last(&buffer());
        if (typing_ == Typing::search)
            rebuild();
    }

    void update_typing(const InputFrame &input, app::Feedback &feedback)
    {
        keys_.set_length(static_cast<int>(buffer().size()));
        const ui::Event event = keys_.handle(input, feedback);
        if (event != ui::Event::activated && event != ui::Event::cancelled)
            return;
        const Typing typing = typing_;
        typing_ = Typing::none;
        feedback.play(audio::Cue::modal_close);
        // Back keeps a search but abandons a name.
        if (event == ui::Event::cancelled || typing == Typing::search)
        {
            // Switched on, then no password given: the switch goes back off.
            if (std::exchange(console_share_waiting_, false))
                show_console_share();
            // The row said "Your own folder", and none was typed.
            if (typing == Typing::art_folder)
                settings_.refresh(look_, prefs_);
            return;
        }
        name_ = orion::typing_result(typing, name_);

        if (typing == Typing::theme_name)
        {
            save_theme(feedback);
            return;
        }
        if (typing == Typing::rename_title)
        {
            rename_title(feedback);
            return;
        }
        if (typing == Typing::art_name)
        {
            find_other_art(feedback, name_);
            return;
        }
        if (typing == Typing::romm_url)
        {
            set_romm_address(name_, feedback);
            return;
        }
        if (typing == Typing::romm_code)
        {
            pair_romm(name_, feedback);
            return;
        }
        if (typing == Typing::romm_search)
        {
            romm_browser_.set_query(name_);
            return;
        }
        if (typing == Typing::grid_key)
        {
            const std::string failed =
                orion::write_service_key(context_.library.state_dir, orion::kSteamGridDb, name_);
            grid_key_ = orion::read_service_key(context_.library.state_dir, orion::kSteamGridDb);
            const bool given = !grid_key_.empty();
            settings_.set_grid_key(given);
            settings_.refresh(look_, prefs_);
            if (!failed.empty())
                show_note(false, trf("Could not save the key: {0}", {orion::reason(failed)}));
            else
                show_note(true,
                          given ? tr("SteamGridDB key saved") : tr("SteamGridDB key removed"));
            feedback.play(failed.empty() ? audio::Cue::saved : audio::Cue::error);
            return;
        }
        if (typing == Typing::rom_folder)
        {
            struct stat info = {};
            if (!orion::valid_art_dir(name_) || ::stat(name_.c_str(), &info) != 0 ||
                !S_ISDIR(info.st_mode))
            {
                show_note(false, trf("No folder at {0} (it goes under /data or /mnt)", {name_}));
                feedback.play(audio::Cue::error);
                return;
            }
            add_rom_folder(name_, folder_emulator_, feedback);
            return;
        }
        if (typing == Typing::art_folder)
        {
            if (!orion::valid_art_dir(name_))
            {
                show_note(
                    false,
                    tr("A box art folder goes under /data or /mnt, like /mnt/usb0/ORION/art"));
                feedback.play(audio::Cue::error);
                settings_.refresh(look_, prefs_); // the row goes back to where it was
                return;
            }
            prefs_.art_dir = name_;
            art_folder_changed();
            feedback.play(audio::Cue::saved);
            return;
        }
        if (typing == Typing::share_address)
        {
            if (!orion::parse_share_address(name_, &pending_share_))
            {
                show_note(false, tr("That is not a share's address: \\\\server\\share"));
                feedback.play(audio::Cue::error);
                return;
            }
            start_typing(Typing::share_user, "");
            return;
        }
        if (typing == Typing::share_user)
        {
            orion::set_share_user(&pending_share_, name_);
            start_typing(Typing::share_password, "");
            return;
        }
        if (typing == Typing::share_password)
        {
            // Tried first (follow_share_check keeps it once it opens).
            pending_password_ = name_;
            name_.clear();
            // A drive found on the network: its shared folders are asked
            // for, to choose from.
            if (finding_shares_)
            {
                const sys::SmbLogin ask =
                    orion::share_login_with(pending_share_, pending_password_);
                finder_.list(ask);
                waiting_menu(trf("Asking {0} for its shared folders…", {pending_share_.server}),
                             feedback);
                return;
            }
            try_share();
            return;
        }
        if (typing == Typing::console_user || typing == Typing::console_password)
        {
            orion::ConsoleShare share = orion::read_console_share(context_.library.state_dir);
            if (typing == Typing::console_user)
                share.user = name_.empty() ? std::string("ps5") : name_;
            else
                share.password = name_;
            name_.clear();
            // Switched on before there was a password: on now that there is.
            if (typing == Typing::console_password && std::exchange(console_share_waiting_, false))
                share.on = !share.password.empty();
            save_console_share(share, feedback);
            return;
        }
        if (typing == Typing::new_label || typing == Typing::new_label_for_title)
        {
            // A light colour of the palette, a different one each time, with
            // dark text: readable on any cover.
            const std::span<const orion::Swatch> colours = orion::label_colours();
            const std::size_t light = std::min<std::size_t>(10, colours.size());
            const std::string id =
                prefs_.add_label(name_, colours[prefs_.labels.size() % light].first, 0x08101c).id;
            if (typing == Typing::new_label_for_title)
            {
                prefs_.label_all(menu_targets(), id);
                if (selecting_)
                    finish_selection(tr("Label changed"));
            }
            tabs_changed();
            feedback.play(audio::Cue::saved);
            return;
        }
        if (typing == Typing::rename_label)
        {
            orion::Label label;
            if (const orion::Label *own = prefs_.label(menu_label_))
                label = *own;
            else
                label.id = menu_label_;
            label.text = name_; // a built-in label's: empty gives ORION's back
            prefs_.set_label(label);
            tabs_changed();
            feedback.play(audio::Cue::saved);
            return;
        }
        if (typing == Typing::rename_tab)
        {
            if (prefs_.tab(menu_tab_) != nullptr)
                prefs_.rename_tab(menu_tab_, name_);
            else
                prefs_.set_tab_name(menu_tab_, name_); // a built-in tab; empty: its own name
            settings_.set_tabs(every_tab());
            settings_.set_labels(every_label());
        }
        else
        {
            const std::string id = prefs_.add_tab(name_).id;
            if (typing == Typing::new_tab_for_title)
                set_hidden(menu_targets(), false); // it shows on the tab it goes to
            if (typing == Typing::new_tab_for_title && selecting_ && !selected_.empty())
            {
                prefs_.place_all(menu_targets(), id);
                selecting_ = false;
                selected_.clear();
            }
            else if (typing == Typing::new_tab_for_title)
                prefs_.place(menu_title_, id);
            else if (typing == Typing::new_tab && !new_tab_parent_.empty())
                prefs_.set_tab_parent("tab:" + id, std::exchange(new_tab_parent_, {}));
            else if (typing == Typing::new_tab && std::exchange(new_tab_ask_, false))
            {
                tabs_changed();
                ask_tab_place("tab:" + id, feedback);
                return;
            }
        }
        tabs_changed();
        feedback.play(audio::Cue::saved);
    }

    // A new tab, named: on the tab bar (Circle leaves it there), or inside
    // one of the tabs that can hold others.
    void ask_tab_place(const std::string &key, app::Feedback &feedback, bool turning = false)
    {
        if (!turning)
            menu_page_ = 0;
        new_tab_key_ = key;
        place_keys_.clear();
        std::vector<ui::MenuItem> items;
        const orion::CustomTab *tab = prefs_.tab(key.substr(4));
        ui::MenuItem heading =
            menu_item(trf("Where does {0} go?", {tab != nullptr ? tab->name : key}));
        heading.header = true;
        items.push_back(heading);
        ui::MenuItem bar = menu_item(tr("On the tab bar"));
        bar.tag = kItemTabPlace;
        items.push_back(bar);
        std::vector<std::string> names;
        for (std::size_t i = 0; i < tab_keys_.size(); ++i)
        {
            const std::string &place = tab_keys_[i];
            if (place == key || !orion::LibraryPrefs::can_hold_tabs(place) ||
                !prefs_.tab_parent(place).empty())
                continue;
            place_keys_.push_back(place);
            names.push_back(tabs_.tab(static_cast<int>(i)).label);
        }
        const int total = static_cast<int>(place_keys_.size());
        const auto [begin, end] = page_begin(items, PagedMenu::place, total);
        for (int i = begin; i < end; ++i)
        {
            ui::MenuItem item = menu_item(trf("Inside {0}", {names[static_cast<std::size_t>(i)]}));
            item.tag = kItemTabPlace + 1 + i;
            items.push_back(item);
        }
        page_end(items, end, total);
        menu_.set_items(std::move(items));
        open_wide_menu(feedback);
        if (turning)
            menu_.set_focus(page_focus_);
        else
            feedback.play(audio::Cue::saved);
    }

    // The name typed for the title whose menu was open: the player's name for
    // it from now on, or with nothing typed, its own name back. The app
    // renames it (Context::new_names) and the screen rebuilds.
    void rename_title(app::Feedback &feedback)
    {
        const Title *title = find_title(menu_title_);
        if (title == nullptr)
            return;
        std::string name = name_;
        const std::string own = title->own_name.empty() ? title->name : title->own_name;
        if (name == own)
            name.clear();
        const std::string was = prefs_.title_name(title->id); // the player's, if it had one
        prefs_.set_title_name(title->id, name);
        save_prefs();
        context_.new_names.emplace_back(title->id, name);
        show_note(true, name.empty() && !was.empty()
                            ? trf("{0} has its own name again: {1}", {was, own})
                            : trf("Renamed to {0}", {name.empty() ? own : name}));
        feedback.play(audio::Cue::saved);
    }

    // ---- menus ----

    // ---- the player's own picture for a title ----

    // ---- Find other art: SteamGridDB's covers, looked through on the tile ----

    bool previewing() const
    {
        return !preview_id_.empty() && !preview_files_.empty();
    }

    // A download brought a title's picture. The tile that is trying covers on
    // keeps the one the note tells of: this is the one Circle puts back. Under
    // a picture of the player's it waits, and Circle puts that back.
    void new_icon(const std::string &id, const std::string &path)
    {
        const Title *title = find_title(id);
        const bool under = title != nullptr && !title->own_icon.empty();
        if (id == preview_id_ && !under)
        {
            preview_was_ = path;
            if (previewing())
                return;
        }
        context_.new_icons.push_back({id, path});
    }

    // The tile that is trying covers on shows this one now.
    void wear(const std::string &path)
    {
        context_.new_icons.push_back({preview_id_, path, true});
    }

    // The library was read again: that tile has its own picture, which may be
    // another one or in another place by now. After a change of another kind (a
    // game that joined) it has the one being tried on still.
    void try_on_again()
    {
        const Title *title = find_title(preview_id_);
        if (title == nullptr || std::find(preview_files_.begin(), preview_files_.end(),
                                          title->icon) != preview_files_.end())
            return;
        preview_was_ = title->icon;
        if (previewing())
            wear(preview_files_[static_cast<std::size_t>(preview_index_)]);
    }

    // Nothing lies over the library: no screen, list, question or keyboard,
    // and no cover is being tried on. What opens by itself waits for this,
    // so that no press meant for one thing goes to another.
    bool library_on_top() const
    {
        return typing_ == Typing::none && !previewing() && !sort_.is_open() &&
               !view_pick_.is_open() && !menu_.is_open() && !dialog_.is_open() &&
               !activity_.is_open() && !romm_browser_.is_open() && !whats_new_.is_open() &&
               !details_.is_open() && !setup_.is_open() && !settings_.is_open() &&
               !launch_scene_.looking();
    }

    // query: the name to look for; empty, the title's own.
    void find_other_art(app::Feedback &feedback, const std::string &query = {})
    {
        const Title *title = find_title(menu_title_);
        std::string why;
        if (title == nullptr)
            return;
        if (!sys::on_console())
            why = tr("Pictures are downloaded on the console");
        else if (grid_key().empty())
            why = tr("Add your SteamGridDB key first: Settings, Box art");
        else if (!preview_id_.empty())
            why = tr("Still looking: try again in a moment");
        if (!why.empty())
        {
            show_note(false, why);
            feedback.play(audio::Cue::error);
            return;
        }
        preview_id_ = title->id;
        preview_name_ = title->name;
        preview_query_ = !orion::grid_query(query).empty() ? query
                         : title->own_name.empty()         ? title->name
                                                           : title->own_name;
        preview_was_ = title->icon;
        preview_files_.clear();
        preview_index_ = 0;
        // A search put back with Circle may still be ending its download:
        // this one starts as soon as it has (poll_preview).
        preview_asked_ =
            picker_.search(grid_key_, preview_query_, context_.library.state_dir + "/art/picks",
                           title->id, prefs_.square_covers);
        show_note(true, trf("Looking on SteamGridDB for {0}…", {preview_query_}));
        feedback.play(audio::Cue::select);
    }

    // The notes ORION ships for its version (assets/whats-new.txt).
    orion::WhatsNewNotes whats_new_notes() const
    {
        std::string text;
        orion::WhatsNewNotes notes;
        // The PC preview has no /app0: it runs in the repository.
        if (save::read_file(own_file("assets/whats-new.txt"), &text, 256u << 10) ||
            save::read_file("assets/whats-new.txt", &text, 256u << 10))
            orion::parse_whats_new(text, &notes);
        return notes;
    }
    // These notes do not come up by themselves any more; false when they did
    // not before. Only this version's: a test build still numbered as the last
    // release must not mark the next one's notes seen.
    bool count_as_seen(const orion::WhatsNewNotes &notes)
    {
        if (notes.version.empty() || notes.version != context_.version ||
            prefs_.whats_new_seen == notes.version)
            return false;
        prefs_.whats_new_seen = notes.version;
        return true;
    }

    // ---- RomM (orion/romm.hpp) ----

    std::string romm_base() const
    {
        return orion::romm_base(
            orion::read_service_key(context_.library.state_dir, orion::kRommUrl));
    }

    std::string romm_token() const
    {
        return orion::read_service_key(context_.library.state_dir, orion::kRommToken);
    }

    static bool file_exists(const std::string &path)
    {
        struct stat info = {};
        return !path.empty() && ::stat(path.c_str(), &info) == 0 && S_ISREG(info.st_mode);
    }

    // When a file was written, in nanoseconds: a helper's new answer is told
    // from the one before by it. 0: it is not there.
    static std::int64_t changed_at(const std::string &path)
    {
        struct stat info = {};
        if (::stat(path.c_str(), &info) != 0)
            return 0;
        return static_cast<std::int64_t>(info.st_mtim.tv_sec) * 1000000000 +
               static_cast<std::int64_t>(info.st_mtim.tv_nsec);
    }

    void show_romm_state()
    {
        settings_.set_romm(romm_base(), !romm_token().empty(), romm_status_.text());
        if (settings_.is_open())
            settings_.refresh(look_, prefs_);
    }

    void set_romm_address(const std::string &typed, app::Feedback &feedback)
    {
        const std::string base = orion::romm_base(typed);
        if (!typed.empty() && base.empty())
        {
            show_note(false, trf("{0} is not an address RomM can be reached at", {typed}));
            feedback.play(audio::Cue::error);
            return;
        }
        const std::string &state = context_.library.state_dir;
        // Another server: the old one's token means nothing there.
        if (base != romm_base())
            orion::write_service_key(state, orion::kRommToken, "");
        const std::string failed = orion::write_service_key(state, orion::kRommUrl, base);
        show_romm_state();
        show_note(failed.empty(),
                  !failed.empty() ? trf("Could not save it: {0}", {orion::reason(failed)})
                  : base.empty()  ? tr("RomM server removed")
                                  : trf("RomM server: {0}. Now pair with it", {base}));
        feedback.play(failed.empty() ? audio::Cue::saved : audio::Cue::error);
    }

    // The code exchanged for a token beside the screen; follow_romm takes the answer.
    void pair_romm(const std::string &code, app::Feedback &feedback)
    {
        const std::string base = romm_base();
        if (base.empty() || !sys::on_console() || romm_pairing_ != nullptr)
        {
            show_note(false, base.empty()         ? tr("Set the RomM server first")
                             : !sys::on_console() ? tr("Pairing is done on the console")
                                                  : tr("Still pairing: a moment"));
            feedback.play(audio::Cue::error);
            return;
        }
        auto pairing = std::make_shared<RommPairing>();
        romm_pairing_ = pairing;
        std::thread(
            [pairing, base, code]()
            {
                std::string token;
                std::string error = orion::romm_pair(
                    [](const std::string &url, const std::vector<std::string> &headers,
                       const std::string &body, std::size_t limit, std::string *answer,
                       std::string *why)
                    { return sys::http_post(url, headers, body, limit, answer, why); },
                    base, code, &token);
                {
                    std::lock_guard<std::mutex> lock(pairing->mutex);
                    pairing->token = std::move(token);
                    pairing->error = std::move(error);
                }
                pairing->done = true;
            })
            .detach();
        show_doing(tr("Pairing with RomM…"));
        feedback.play(audio::Cue::select);
    }

    void sync_romm(app::Feedback &feedback, bool asked)
    {
        const std::string base = romm_base();
        const std::string token = romm_token();
        if (!sys::on_console() || base.empty() || token.empty() || romm_sync_.running())
        {
            if (asked)
            {
                show_note(false, base.empty()           ? tr("Set the RomM server first")
                                 : token.empty()        ? tr("Pair with RomM first")
                                 : romm_sync_.running() ? tr("Already syncing RomM")
                                                        : tr("RomM is synced on the console"));
                feedback.play(audio::Cue::error);
            }
            return;
        }
        romm_sync_.start(base, token, context_.library.state_dir);
        romm_status_.say([]() { return tr("Asking RomM for its games…"); });
        show_romm_state();
        if (asked)
        {
            show_doing(tr("Syncing RomM games…"));
            feedback.play(audio::Cue::select);
        }
    }

    // romm_download_ has just started for a launch of this game: what comes
    // is said, and the game starts once it is here.
    void fetching_for(const Title &title, orion::Fetch what, app::Feedback &feedback)
    {
        romm_fetch_ = what;
        romm_downloading_id_ = title.id;
        romm_downloading_name_ = title.name;
        romm_launch_after_ = true;
        show_note(true, orion::fetching_text(what, title.name));
        launch_progress_ = true; // the count goes on from here
        feedback.play(audio::Cue::select);
    }

    // Why a download did not even start: the folder of its file.
    static std::string no_folder(const std::string &path)
    {
        return "cannot make the folder for " + path;
    }

    void download_romm_game(const Title &title, app::Feedback &feedback)
    {
        if (romm_download_.running())
        {
            show_note(false, trf("Still downloading {0}", {romm_downloading_name_}));
            feedback.play(audio::Cue::error);
            return;
        }
        pause_art_for_romm();
        const orion::Fetch what = orion::fetch_of(title.remote);
        const bool console = sys::on_console();
        if (!console ||
            !romm_download_.start(title.remote, orion::romm_headers(romm_token()), title.path))
        {
            show_note(false, console ? orion::fetched_text(what, title.name, no_folder(title.path))
                                     : tr("Launching works on the console only"));
            feedback.play(audio::Cue::error);
            return;
        }
        fetching_for(title, what, feedback);
    }

    // The RomM Games screen (orion/romm_browser.hpp), from what the last
    // sync listed and what the console has.
    void open_romm_browser(app::Feedback &feedback)
    {
        const std::string &state = context_.library.state_dir;
        std::string games;
        std::string saves;
        save::read_file(state + "/romm-games.tsv", &games, 32u << 20);
        save::read_file(state + "/romm-saves.tsv", &saves, 8u << 20);
        const library::OwnedGames owned(titles(), removed_ids_);
        settings_.close(feedback);
        romm_browser_.open(orion::romm_entries(orion::read_romm_catalogue(games),
                                               orion::read_romm_saves(saves),
                                               context_.library.emulator, owned, romm_base(),
                                               orion::romm_folder(state) + "/games"),
                           !saves.empty(), feedback);
        show_romm_coming();
    }

    // Which games are on their way, for RomM's screen: the picked ones, and
    // one that comes for a launch.
    void show_romm_coming()
    {
        if (!romm_browser_.is_open())
            return;
        std::unordered_set<std::string> waiting;
        for (const orion::RommEntry &entry : romm_queue_)
            waiting.insert(entry.path);
        romm_browser_.set_coming(romm_download_.path(), waiting);
    }

    void update_romm_browser(const InputFrame &input, app::Feedback &feedback)
    {
        switch (romm_browser_.handle(input, feedback))
        {
        case orion::RommBrowser::Choice::closed:
            romm_browser_.close(feedback);
            break;
        case orion::RommBrowser::Choice::download:
        {
            std::vector<orion::RommEntry> picked = romm_browser_.take_picked();
            show_note(true, i18n::plural(static_cast<long long>(picked.size()),
                                         "Downloading {0} game from RomM",
                                         "Downloading {0} games from RomM"));
            feedback.play(audio::Cue::select);
            for (orion::RommEntry &entry : picked)
            {
                // By its file: its title may have the ID of an earlier path.
                if (std::none_of(titles().begin(), titles().end(), [&entry](const Title &title)
                                 { return title.is_rom() && title.path == entry.path; }))
                    romm_unlisted_.emplace_back(entry.path, entry.game.name);
                romm_queue_.push_back(std::move(entry));
            }
            show_romm_coming();
            break;
        }
        case orion::RommBrowser::Choice::search:
            start_typing(Typing::romm_search, romm_browser_.query());
            feedback.play(audio::Cue::modal_open);
            break;
        case orion::RommBrowser::Choice::none:
            break;
        }
    }

    // A game from RomM comes before box art: a box art run stops for it (a
    // few hundred covers would share the line with it) and starts again when
    // the downloads are done.
    void pause_art_for_romm()
    {
        if (pause_art())
            art_paused_for_romm_ = true;
    }

    // ---- saves between RomM and RetroArch (orion/romm_saves.hpp) ----

    // RetroArch's folder for a core's saves or states ("savefiles/mGBA"), or
    // empty when the core is not known.
    std::string retroarch_folder(const library::Player &player, const char *kind) const
    {
        if (player.app == nullptr)
            return {};
        for (const library::Core &core : context_.library.emulator.cores)
        {
            if (core.file == player.core && !core.name.empty())
                return player.app->root + "/" + kind + "/" + core.name;
        }
        return {};
    }

    orion::SaveCore save_core(const Title &title, const library::Player &player) const
    {
        orion::SaveCore core{player.core, {}, title.system};
        for (const library::Core &one : context_.library.emulator.cores)
        {
            if (one.file == player.core)
                core.name = one.name;
        }
        return core;
    }

    // RomM's id for a game: a RomM game's own, else the one of the same file.
    long long romm_id_of(const Title &title)
    {
        if (const long long id = orion::romm_id_from_url(title.remote); id > 0)
            return id;
        if (romm_ids_.empty())
        {
            std::string text;
            save::read_file(context_.library.state_dir + "/romm-games.tsv", &text, 32u << 20);
            romm_ids_ = orion::romm_ids_by_file(orion::read_romm_catalogue(text));
        }
        std::string file = title.path.substr(title.path.rfind('/') + 1);
        for (char &c : file)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        const auto found = romm_ids_.find(file);
        return found == romm_ids_.end() ? 0 : found->second;
    }

    // The save RomM keeps of a game where that is newer than the console's
    // (another device played on), and the file it is to become here.
    struct NewerSave
    {
        orion::RommSave save;
        std::string target;
    };
    std::optional<NewerSave> newer_romm_save(const Title &title, const library::Player &player)
    {
        const std::string folder = retroarch_folder(player, "savefiles");
        if (!sys::on_console() || romm_base().empty() || romm_token().empty() || folder.empty())
            return std::nullopt;
        const long long id = romm_id_of(title);
        std::string text;
        if (id <= 0 ||
            !save::read_file(context_.library.state_dir + "/romm-saves.tsv", &text, 8u << 20))
            return std::nullopt;
        const std::vector<orion::RommSave> saves = orion::read_romm_saves(text);
        const orion::SaveCore core = save_core(title, player);
        const orion::RommSave *save = orion::latest_romm_save(saves, id, core);
        if (save == nullptr)
            return std::nullopt;
        const std::string target = folder + "/" + orion::retroarch_stem(player.rom) +
                                   std::string(orion::core_save_ending(core));
        // The console's is as new (a minute either way), or was made after this
        // one came: nothing to bring.
        if (const std::int64_t own = orion::own_save_written(target);
            own > 0 && (own + 60 >= orion::parse_date_time(save->updated) ||
                        orion::came_before(context_.library.state_dir, target, *save)))
            return std::nullopt;
        return NewerSave{*save, target};
    }

    // Before RetroArch starts a game: a newer save on RomM is brought first,
    // and the game starts after it. Once per game per run of ORION. True when
    // a download started (the launch comes back when it ends); *no_save is
    // why one that is there cannot be brought.
    bool pull_romm_save(const Title &title, const library::Player &player, app::Feedback &feedback,
                        std::string *no_save)
    {
        if (romm_save_checked_.count(title.id) != 0)
            return false;
        const std::optional<NewerSave> newer = newer_romm_save(title, player);
        if (newer && romm_download_.running())
        {
            *no_save = kOtherDownload;
            return false;
        }
        romm_save_checked_.insert(title.id);
        if (!newer)
            return false;
        pause_art_for_romm();
        // Beside the console's own, which stays until this one is here whole.
        if (!romm_download_.start(orion::romm_save_content_url(romm_base(), newer->save),
                                  orion::romm_headers(romm_token()),
                                  newer->target + orion::kSaveComing))
        {
            *no_save = no_folder(newer->target);
            return false;
        }
        romm_save_coming_ = newer;
        fetching_for(title, orion::Fetch::romm_save, feedback);
        return true;
    }

    // The launch a download was for, a Continue still a Continue. no_save is
    // why the game's save on RomM did not come: it starts with what the
    // console has, and the card of the start says so, with time to read it.
    // (A note of it was replaced by that card in the same frame, and ORION
    // closes with it: nothing told the player.)
    void launch_after_romm(app::Feedback &feedback, std::string no_save = {})
    {
        continue_next_ = std::exchange(romm_continue_after_, false);
        launch(romm_downloading_id_, feedback, std::move(no_save));
        continue_next_ = false;
    }

    // RomM's newest save state of a game made by the core that plays it here
    // (a state of another core does not load), from the last sync's list.
    std::optional<orion::RommSave> romm_state_of(const Title &title, const library::Player &player)
    {
        const long long id = romm_id_of(title);
        std::string text;
        if (id <= 0 ||
            !save::read_file(context_.library.state_dir + "/romm-saves.tsv", &text, 8u << 20))
            return std::nullopt;
        const std::vector<orion::RommSave> saves = orion::read_romm_saves(text);
        const orion::RommSave *state =
            orion::latest_romm_state(saves, id, save_core(title, player));
        return state == nullptr ? std::nullopt : std::optional<orion::RommSave>(*state);
    }

    // Continue, when RomM keeps a newer state than the console's newest (it
    // was played on another device): that state comes in as the one
    // RetroArch loads by itself, then the game starts from it. The one that was
    // there is kept beside it, as a save is: with RetroArch's option to write a
    // state as it closes, it is where the player left off here. True when the
    // start does not go on now: a download started, or no state is here to go
    // on from; *no_save as in pull_romm_save().
    bool pull_romm_state(const std::string &id, app::Feedback &feedback, std::string *no_save)
    {
        const Title *title = find_title(id);
        if (title == nullptr || !title->is_rom() || !sys::on_console())
            return false;
        if (file_of(*title).is == orion::GameFile::Is::missing)
            return false; // launch() asks about that first
        const library::Player player = player_of(*title);
        const std::string base = romm_base();
        const std::string token = romm_token();
        const std::string folder = retroarch_folder(player, "savestates");
        // The folder may not be there yet, nor the one it is in (RetroArch
        // makes them at its first save state): the download makes both.
        if (player.app == nullptr || player.app->key != "retroarch" || base.empty() ||
            token.empty() || folder.empty())
            return false;
        const std::optional<orion::RommSave> state = romm_state_of(*title, player);
        if (!state)
            return false;
        const std::string stem = orion::retroarch_stem(player.rom);
        const std::string automatic = folder + "/" + stem + ".state.auto";
        const std::string newest = orion::newest_state(folder, stem);
        struct stat info = {};
        if (!newest.empty() && ::stat(newest.c_str(), &info) == 0 &&
            (static_cast<std::int64_t>(info.st_mtime) + 60 >=
                 orion::parse_date_time(state->updated) ||
             orion::came_before(context_.library.state_dir, automatic, *state)))
            return false;
        // It cannot be brought. With none of the console's own there is nothing
        // to go on from, and that is why: not that the start went wrong.
        const auto without = [&](const std::string &why)
        {
            if (!newest.empty())
            {
                *no_save = why;
                return false;
            }
            show_note(false, orion::fetched_text(orion::Fetch::romm_state, title->name, why));
            feedback.play(audio::Cue::error);
            return true;
        };
        if (romm_download_.running())
            return without(kOtherDownload);
        pause_art_for_romm();
        if (!romm_download_.start(orion::romm_save_content_url(base, *state),
                                  orion::romm_headers(token), automatic + orion::kSaveComing))
            return without(no_folder(automatic));
        romm_save_coming_ = NewerSave{*state, automatic};
        romm_continue_after_ = true;
        fetching_for(*title, orion::Fetch::romm_state, feedback);
        return true;
    }

    // The game's newest save state, for Continue; empty when it has none.
    std::string continue_state(const Title &title)
    {
        if (!title.is_rom())
            return {};
        const library::Player player = player_of(title);
        if (player.app == nullptr || player.app->key != "retroarch")
            return {};
        const std::string folder = retroarch_folder(player, "savestates");
        return folder.empty() ? std::string()
                              : orion::newest_state(folder, orion::retroarch_stem(player.rom));
    }

    // Continue: the newest state as the one RetroArch loads by itself at the
    // start (<stem>.state.auto, written where it stays), and a config for
    // this start only that turns that loading on (put in place by the helper).
    // False: there is no state.
    bool go_on_from_state(const library::Player &player, orion::HandOver::Load *load) const
    {
        const std::string folder = retroarch_folder(player, "savestates");
        const std::string stem = orion::retroarch_stem(player.rom);
        const std::string newest =
            folder.empty() ? std::string() : orion::newest_state(folder, stem);
        if (newest.empty())
            return false;
        load->state = newest;
        load->state_to = folder + "/" + stem + ".state.auto";
        const std::string staged = orion::staged_retroarch_continue(context_.library.state_dir);
        load->files.push_back({staged, "savestate_auto_load = \"true\"\n"});
        load->request += "@install " + staged + "\t" + player.app->root + "/orion-continue.cfg\n";
        return true;
    }

    // ---- network drives (orion/shares.hpp) ----

    // Looks for the drives' games again; at start, a little after the rest.
    void refresh_shares()
    {
        settings_.set_shares(orion::load_shares(context_.library.state_dir), share_status_.text());
        if (settings_.is_open())
            settings_.refresh(look_, prefs_);
    }

    void scan_shares(app::Feedback &feedback, bool asked)
    {
        const std::vector<orion::Share> shares = orion::load_shares(context_.library.state_dir);
        if (shares.empty() || !sys::on_console() || share_scan_.running())
        {
            if (asked)
            {
                show_note(false, shares.empty() ? tr("No network drive is set up")
                                                : tr("Still looking on the network drives"));
                feedback.play(audio::Cue::error);
            }
            return;
        }
        share_scan_.start(shares, context_.library.state_dir);
        share_status_.say([]() { return tr("Looking for games on the network drives…"); });
        refresh_shares();
        if (asked)
        {
            show_doing(share_status_.text());
            feedback.play(audio::Cue::select);
        }
    }

    // A drive was added: its games are looked for at once, or as soon as the
    // look through the others is done.
    void scan_added_share(app::Feedback &feedback)
    {
        share_scan_again_ = share_scan_.running();
        if (!share_scan_again_)
        {
            scan_shares(feedback, true);
            return;
        }
        show_doing(share_status_.text());
        feedback.play(audio::Cue::select);
    }

    void follow_shares(app::Feedback &feedback)
    {
        if (!shares_scanned_ && after_start(14.0f) && launch_pending_ <= 0.0f)
        {
            shares_scanned_ = true;
            scan_shares(feedback, false);
        }
        orion::ShareScan::Result result;
        if (!share_scan_.take_finished(&result))
            return;
        if (std::exchange(share_scan_again_, false))
        {
            scan_shares(feedback, false);
            return;
        }
        share_status_.say(
            [files = result.files, error = result.error]()
            {
                const std::string found = i18n::plural(files, "{0} file found", "{0} files found");
                return error.empty() ? found : trf("{0} ({1})", {found, orion::reason(error)});
            });
        if (!result.error.empty())
        {
            orion::log_share(context_.library.state_dir, "games scan: " + result.error);
            show_news(false, trf("Network drive: {0}", {orion::reason(result.error)}));
        }
        refresh_shares();
        context_.rescan_requested = true; // the library lists what was found
    }

    // One of the picked games has ended: it is here, or it did not come. The
    // last one tells how many of them are here.
    void picked_ended(bool here, app::Feedback &feedback)
    {
        ++(here ? romm_picked_here_ : romm_picked_missing_);
        if (!romm_queue_.empty())
            return;
        const int came = std::exchange(romm_picked_here_, 0);
        const int missing = std::exchange(romm_picked_missing_, 0);
        std::optional<audio::Cue> cue;
        if (missing == 0)
            cue = audio::Cue::saved;
        else if (here) // the last one that did not come has just been heard
            cue = audio::Cue::error;
        if (const std::string told = orion::picked_text(came, missing); !told.empty())
            show_news(missing == 0, told, cue);
        else if (cue)
            feedback.play(*cue);
        // A game the library lists already plays from where it landed (its
        // file is there now): no rescan, which on a large library was heavy
        // enough to end ORION. One it does not list yet (past its cap) is
        // added to it.
        for (auto &game : std::exchange(romm_unlisted_, {}))
        {
            struct stat info = {};
            if (::stat(game.first.c_str(), &info) == 0)
                context_.downloaded_games.push_back(std::move(game));
        }
        if (came == 0)
            return;
        // One that was deleted since the last scan is back.
        forget_returned();
        rebuild(); // their subtitles: no longer "On RomM"
    }

    // The picked games, one after another (a launch's download first).
    void follow_romm_queue(app::Feedback &feedback)
    {
        if (romm_queue_.empty() || romm_download_.running() || !sys::on_console())
            return;
        const orion::RommEntry entry = romm_queue_.front();
        romm_queue_.pop_front();
        pause_art_for_romm();
        if (!romm_download_.start(entry.url, orion::romm_headers(romm_token()), entry.path))
        {
            // Its folder could not be made: no end will come to tell of it.
            const auto failed = [name = entry.game.name, why = no_folder(entry.path)]()
            { return orion::fetched_text(orion::Fetch::romm_game, name, why); };
            remember(failed, false);
            show_news(false, failed(), audio::Cue::error);
            picked_ended(false, feedback);
            show_romm_coming();
            return;
        }
        romm_fetch_ = orion::Fetch::romm_game;
        romm_downloading_id_.clear();
        romm_downloading_name_ = entry.game.name;
        romm_launch_after_ = false;
        show_romm_coming();
    }

    // Pairing's answer, the sync's progress and a download's end.
    void follow_romm(app::Feedback &feedback)
    {
        // At start, a little after the rest, while paired: a sync left
        // unfinished goes on (orion/romm.hpp keeps its progress), and a list
        // a day old is read again. A large library is not read on every start.
        if (!romm_auto_synced_ && after_start(12.0f) && launch_pending_ <= 0.0f)
        {
            romm_auto_synced_ = true;
            const std::string &state = context_.library.state_dir;
            struct stat info = {};
            const bool unfinished = ::stat((state + "/romm-sync-done.txt").c_str(), &info) == 0;
            const bool stale = !save::is_recent(state + "/romm-games.tsv", 24 * 3600);
            if (unfinished || stale)
                sync_romm(feedback, false);
            // Else the saves alone: a save made on another device shows today.
            else if (!romm_base().empty() && !romm_token().empty() && sys::on_console())
                romm_sync_.start(romm_base(), romm_token(), state, true);
        }
        if (romm_pairing_ != nullptr && romm_pairing_->done.load())
        {
            std::string token;
            std::string error;
            {
                std::lock_guard<std::mutex> lock(romm_pairing_->mutex);
                token = romm_pairing_->token;
                error = romm_pairing_->error;
            }
            romm_pairing_.reset();
            if (error.empty())
                error =
                    orion::write_service_key(context_.library.state_dir, orion::kRommToken, token);
            show_romm_state();
            show_news(error.empty(),
                      error.empty() ? tr("Paired with RomM")
                                    : trf("Could not pair with RomM: {0}", {orion::reason(error)}),
                      error.empty() ? audio::Cue::saved : audio::Cue::error);
            if (error.empty())
                sync_romm(feedback, false);
        }
        if (romm_sync_.running() && !romm_sync_.progress().saves_only)
        {
            romm_status_.say([progress = romm_sync_.progress()]()
                             { return orion::romm_progress_text(progress); });
            if (settings_.is_open() &&
                static_cast<int>(clock_ * 2.0f) != static_cast<int>((clock_ - last_dt_) * 2.0f))
                show_romm_state();
        }
        if (romm_sync_.take_finished())
        {
            const orion::RommSync::Progress done = romm_sync_.progress();
            romm_status_.say([done]() { return orion::romm_result_text(done); });
            show_romm_state();
            // A list that was written is read again whatever else went wrong
            // (the saves, one system of several): its new games are the
            // library's now, not at the next start.
            if (done.listed)
                context_.rescan_requested = true;
            if (const std::string failed = orion::romm_failure_note(done); !failed.empty())
                show_news(false, failed);
        }
        if (romm_download_.running() &&
            static_cast<int>(clock_ * 2.0f) != static_cast<int>((clock_ - last_dt_) * 2.0f))
            show_progress(orion::fetching_text(romm_fetch_, romm_downloading_name_,
                                               orion::format_bytes(romm_download_.written())));
        const std::string landed = romm_download_.path(); // empty once its end is told
        if (romm_download_.take_finished())
        {
            size_changed(landed);
            if (std::shared_ptr<const library::GameSet> set = library::read_set(landed))
                sets_[landed] = std::move(set);
            // A launch's download has the game it is for (fetching_for).
            const bool picked = romm_downloading_id_.empty();
            const std::optional<NewerSave> coming = std::exchange(romm_save_coming_, std::nullopt);
            orion::PlacedSave placed;
            if (coming && romm_download_.error().empty())
                placed = orion::put_save_in_place(context_.library.state_dir, coming->target,
                                                  coming->save);
            const std::string error =
                romm_download_.error().empty() ? placed.error : romm_download_.error();
            space_changed_ = space_changed_ || error.empty();
            const std::string ended =
                orion::fetched_text(romm_fetch_, romm_downloading_name_, error);
            if (!placed.same)
                remember([what = romm_fetch_, name = romm_downloading_name_, error]()
                         { return orion::fetched_text(what, name, error); }, error.empty());
            if (!error.empty())
            {
                if (picked)
                    show_news(false, ended, audio::Cue::error);
                else
                {
                    // The launch it was for waits: said at once.
                    show_note(false, ended);
                    feedback.play(audio::Cue::error);
                }
                // What did not come: the game starts with the console's own,
                // the save or the state to go on from. (With the server off,
                // Continue went nowhere, though the console had states.) With
                // no state here there is nothing to go on from.
                const Title *title = find_title(romm_downloading_id_);
                if (romm_fetch_ == orion::Fetch::romm_save ||
                    (romm_fetch_ == orion::Fetch::romm_state && title != nullptr &&
                     !continue_state(*title).empty()))
                    launch_after_romm(feedback, error);
                else
                    romm_continue_after_ = false;
            }
            else if (romm_launch_after_)
                launch_after_romm(feedback);
            if (picked)
                picked_ended(error.empty(), feedback);
            show_romm_coming();
        }
        follow_romm_queue(feedback);
        if (art_paused_for_romm_ && romm_queue_.empty() && !romm_download_.running() &&
            !art_.running())
        {
            art_paused_for_romm_ = false;
            if (prefs_.auto_art)
                start_art(false);
        }
    }

    struct RommPairing
    {
        std::atomic<bool> done{false};
        std::mutex mutex;
        std::string token;
        std::string error;
    };

    // The console's FTP server: where the last look for installed titles
    // found one (orion/registered_titles.hpp), else the usual 2121.
    int ftp_port() const
    {
        return orion::ftp_port_of(context_.library.state_dir, kFtpPort);
    }

    // The player's SteamGridDB key, as keys.txt last gave it.
    std::string grid_key()
    {
        const std::string read =
            orion::read_service_key(context_.library.state_dir, orion::kSteamGridDb);
        if (!read.empty())
            grid_key_ = read;
        return grid_key_;
    }

    // The covers as they arrive; the first one shows on the tile at once.
    void poll_preview(app::Feedback &feedback)
    {
        if (preview_id_.empty())
            return;
        if (!preview_asked_)
        {
            if (!picker_.busy())
                preview_asked_ = picker_.search(grid_key_, preview_query_,
                                                context_.library.state_dir + "/art/picks",
                                                preview_id_, prefs_.square_covers);
            return;
        }
        const orion::GridPicker::News news = picker_.take();
        for (const auto &[index, path] : news.covers)
        {
            (void)index;
            preview_files_.push_back(path);
            if (preview_files_.size() == 1)
                wear(path);
        }
        if (!news.finished)
        {
            if (previewing())
                keep_preview_note();
            return;
        }
        if (keeping_)
        {
            // A cover kept (or its download failed): the preview ends.
            const std::string kept = picker_.kept();
            wear(preview_was_);
            if (!kept.empty())
            {
                forget_other_kinds(custom_art_folder() + "/" + preview_id_, kind_of_file(kept),
                                   kPictureKinds);
                context_.custom_art_changed = true;
                show_note(true, trf("New picture for {0}", {preview_name_}));
                feedback.play(audio::Cue::saved);
            }
            else
            {
                show_note(false,
                          trf("Could not get box art: {0}", {orion::reason(picker_.error())}));
                feedback.play(audio::Cue::error);
            }
            end_preview();
            return;
        }
        if (preview_files_.empty())
        {
            show_note(false,
                      picker_.error().empty()
                          ? trf("SteamGridDB has no covers for {0}: try Find art by name…",
                                {preview_query_})
                          : trf("Could not get box art: {0}", {orion::reason(picker_.error())}));
            feedback.play(audio::Cue::error);
            end_preview();
        }
    }

    void keep_preview_note()
    {
        show_note(true,
                  keeping_ ? tr("Downloading the cover…")
                           : trf("Cover {0} of {1}  ·  Left and Right to look, Cross keeps "
                                 "it, Circle puts the old one back",
                                 {std::to_string(preview_index_ + 1),
                                  std::to_string(preview_files_.size())}),
                  2.0f);
    }

    void update_preview(const InputFrame &input, app::Feedback &feedback)
    {
        if (keeping_)
            return;
        if (input.nav == Direction::left || input.nav == Direction::right)
        {
            const int step = input.nav == Direction::right ? 1 : -1;
            const int count = static_cast<int>(preview_files_.size());
            const int next = preview_index_ + step;
            if (next < 0 || next >= count)
            {
                if (!input.nav_repeat)
                    feedback.play(audio::Cue::error);
                return;
            }
            preview_index_ = next;
            wear(preview_files_[static_cast<std::size_t>(next)]);
            feedback.play(audio::Cue::focus);
            keep_preview_note();
            return;
        }
        if (input.is_pressed(Action::confirm))
        {
            // The full cover, under the title's ID in the player's pictures.
            const std::string folder = custom_art_folder();
            save::ensure_directory(folder);
            const std::string file = preview_files_[static_cast<std::size_t>(preview_index_)];
            const std::size_t dash = file.rfind('-');
            const std::size_t cover = static_cast<std::size_t>(std::atoi(file.c_str() + dash + 1));
            if (picker_.keep(cover, folder + "/" + preview_id_))
            {
                keeping_ = true;
                keep_preview_note();
                feedback.play(audio::Cue::select);
            }
            return;
        }
        if (input.is_pressed(Action::back))
        {
            wear(preview_was_);
            picker_.cancel();
            end_preview();
            feedback.play(audio::Cue::back);
        }
    }

    void end_preview()
    {
        preview_id_.clear();
        preview_files_.clear();
        preview_asked_ = false;
        keeping_ = false;
        launch_shown_ = std::min(launch_shown_, 4.0f);
    }

    // SteamGridDB for the box art downloader: the player's key, as it is now.
    void arm_grid()
    {
        art_.set_grid_source(grid_key(), grid_http(), prefs_.square_covers);
    }

    static orion::HttpGetWith grid_http()
    {
        return [](const std::string &url, const std::vector<std::string> &headers,
                  std::size_t limit, std::string *body, std::string *error)
        { return sys::http_get(url, headers, limit, body, error); };
    }

    std::string custom_art_folder() const
    {
        return context_.library.state_dir + "/custom-art";
    }

    // Choose picture…: the places, then folders and pictures, a page at a
    // time in the title's menu (pick_dir_ empty: the places).
    void open_picture_menu(app::Feedback &feedback)
    {
        std::vector<ui::MenuItem> items;
        const auto add = [&](std::string label, int tag)
        {
            ui::MenuItem item = menu_item(std::move(label));
            item.tag = tag;
            item.header = tag == 0;
            items.push_back(item);
        };
        pick_dirs_.clear();
        pick_files_.clear();
        if (pick_dir_.empty())
        {
            save::ensure_directory(custom_art_folder());
            pick_places_.clear();
            if (picking_music_)
            {
                save::ensure_directory(hover_music_folder());
                pick_places_.emplace_back(tr("Your music"), hover_music_folder());
                pick_places_.emplace_back(tr("Your songs"), context_.library.state_dir + "/music");
            }
            else
                pick_places_.emplace_back(tr("Your pictures"), custom_art_folder());
            // The console's screenshots: those ORION's helper copied (JPG and
            // PNG ones), and those the Media Gallery copied to a USB drive.
            if (picking_background_)
            {
                pick_places_.emplace_back(tr("Your screenshots"),
                                          context_.library.state_dir + "/screenshots");
                for (int i = 0; i < 8; ++i)
                    pick_places_.emplace_back(
                        trf("Screenshots on USB drive {0}", {std::to_string(i + 1)}),
                        "/mnt/usb" + std::to_string(i) + "/PS5/CREATE/Screenshots");
            }
            for (int i = 0; i < 8; ++i)
                pick_places_.emplace_back(trf("USB drive {0}", {std::to_string(i + 1)}),
                                          "/mnt/usb" + std::to_string(i));
            pick_places_.emplace_back(tr("Extended storage"), "/mnt/ext0");
            pick_places_.emplace_back(tr("The console's storage"), "/data");
            if (!sys::on_console())
                pick_places_.emplace_back(tr("This folder (PC preview)"), ".");
            add(picking_music_ ? tr("Choose music") : tr("Choose a picture"), 0);
            for (std::size_t i = 0; i < pick_places_.size(); ++i)
            {
                struct stat info = {};
                if (::stat(pick_places_[i].second.c_str(), &info) == 0 && S_ISDIR(info.st_mode))
                    add(pick_places_[i].first, kItemPickPlace + static_cast<int>(i));
            }
        }
        else
        {
            for (const save::DirectoryEntry &entry : save::list_directory(pick_dir_))
            {
                if (entry.name.empty() || entry.name.front() == '.' ||
                    pick_dirs_.size() + pick_files_.size() >= kPickMost)
                    continue;
                std::string lower = entry.name;
                for (char &c : lower)
                    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                const auto ends = [&](std::string_view end)
                {
                    return lower.size() > end.size() &&
                           lower.compare(lower.size() - end.size(), end.size(), end) == 0;
                };
                if (entry.directory && save::is_computers_own(entry.name))
                    continue;
                if (entry.directory)
                    pick_dirs_.push_back(entry.name);
                else if (picking_music_
                             ? ends(".ogg") || ends(".at9")
                             : ends(".png") || ends(".jpg") || ends(".jpeg") ||
                                   (picking_background_ && (ends(".webp") || ends(".gif"))))
                    pick_files_.push_back(entry.name);
            }
            sort_names(&pick_dirs_);
            sort_names(&pick_files_);
            add(pick_dir_, 0);
            items.back().cut = ui::LabelCut::beginning;
            add(tr("Up one folder"), kItemPickUp);
            const int total = static_cast<int>(pick_dirs_.size() + pick_files_.size());
            pick_page_ = std::clamp(pick_page_, 0, std::max(0, (total - 1) / kPickPage));
            if (pick_page_ > 0)
                add(tr("Back…"), kItemPickLess);
            for (int i = pick_page_ * kPickPage; i < std::min(total, (pick_page_ + 1) * kPickPage);
                 ++i)
            {
                const std::size_t index = static_cast<std::size_t>(i);
                if (index < pick_dirs_.size())
                    add(pick_dirs_[index] + "/", kItemPickDir + i);
                else
                {
                    const int file = i - static_cast<int>(pick_dirs_.size());
                    add(pick_files_[static_cast<std::size_t>(file)], kItemPickFile + file);
                }
                items.back().cut = ui::LabelCut::middle;
            }
            if ((pick_page_ + 1) * kPickPage < total)
                add(tr("More…"), kItemPickMore);
            if (total == 0)
                add(picking_music_ ? tr("No music or folders here")
                                   : tr("No pictures or folders here"),
                    0);
        }
        menu_.set_items(std::move(items));
        open_menu(feedback);
    }

    // ---- a title's music, as it plays while the title is focused ----

    std::string hover_music_folder() const
    {
        return context_.library.state_dir + "/hover-music";
    }

    // The player's music for a title: <ID>.ogg/.at9 in hover-music, else one
    // named after it (art_key folding, as custom art). Empty when none.
    std::string custom_music(const Title &title) const
    {
        const std::string folder = hover_music_folder();
        for (const char *extension : kSongKinds)
        {
            struct stat info = {};
            const std::string path = folder + "/" + title.id + extension;
            if (::stat(path.c_str(), &info) == 0)
                return path;
        }
        const std::string key = library::art_key(title.name);
        const auto found = hover_names_.find(key);
        return key.empty() || found == hover_names_.end() ? std::string() : found->second;
    }

    // The player's songs by their folded names, read when the folder changes.
    void read_hover_music()
    {
        hover_names_.clear();
        for (const save::DirectoryEntry &entry : save::list_directory(hover_music_folder()))
        {
            const std::size_t dot = entry.name.rfind('.');
            if (entry.directory || dot == std::string::npos)
                continue;
            std::string extension = entry.name.substr(dot);
            for (char &c : extension)
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (extension == ".ogg" || extension == ".at9")
                hover_names_.emplace(library::art_key(entry.name.substr(0, dot)),
                                     hover_music_folder() + "/" + entry.name);
        }
        music_paths_.clear();
        look_for_music_again();
    }

    // There may be music now for a title that has none so far. One that waits
    // for the system's answer, or for the next time to ask, waits no longer.
    void look_for_music_again()
    {
        music_later_.clear();
        music_asking_.clear();
    }

    std::string music_log() const
    {
        return context_.library.state_dir + "/title-music.txt";
    }

    // The system was asked for a title's music. Its answer is on the disk now:
    // the music, or that it has none. No FTP server, and one that was busy, is
    // no answer, and the title is asked about again a minute later. (It was in
    // the next frame, and in every one after that, each time on a thread of its
    // own and with a line in the log.)
    void follow_music_question()
    {
        constexpr float kPause = 60.0f; // seconds
        if (music_asking_.empty() || sound_copies_.running())
            return;
        const orion::BackdropCopies::Result done = sound_copies_.result();
        if (done.copied == 0 && done.none == 0 &&
            music_later_.insert_or_assign(music_asking_, clock_ + kPause).second)
            orion::update_log(music_log(), (done.server ? "the FTP server gave no answer about "
                                                        : "no FTP server answered about ") +
                                               music_asking_ +
                                               "'s music: asked for again once a minute");
        music_asking_.clear();
    }

    // What a title plays when focused: the player's music, else its own
    // (snd0.at9: in its folder, or the system's copy in <state>/sounds, which
    // ORION's payload makes as ORION opens, or else the FTP server gives).
    // Empty when it has none yet.
    std::string title_music_for(const Title &title)
    {
        if (const auto known = music_paths_.find(title.id); known != music_paths_.end())
            return known->second;
        // The answer comes on a later frame, or did not come a moment ago.
        const auto later = music_later_.find(title.id);
        if (title.id == music_asking_ || (later != music_later_.end() && clock_ < later->second))
            return {};
        std::string path = custom_music(title);
        if (path.empty() && !title.is_rom())
        {
            const std::string folder = song_folder();
            struct stat info = {};
            const auto exists = [&](const std::string &file)
            { return ::stat(file.c_str(), &info) == 0; };
            if (exists(folder + "/" + title.id + ".at9"))
                path = folder + "/" + title.id + ".at9";
            else if (exists(title.path + "/sce_sys/snd0.at9"))
                path = title.path + "/sce_sys/snd0.at9";
            else if (arrivals_.awaited(title.id))
                return {}; // the system has nothing of it to give yet
            else if (sys::on_console() && !orion::still_none(folder + "/" + title.id + ".none"))
            {
                if (!sound_copies_.running() &&
                    sound_copies_.start({title.id}, folder, ftp_port(), {"/snd0.at9"}, ".at9"))
                {
                    music_asking_ = title.id;
                    orion::update_log(music_log(),
                                      "asking the system for " + title.id + "'s music");
                }
                return {};
            }
        }
        if (path.empty())
            orion::update_log(music_log(), "no music for " + title.id + " (" + title.path + ")");
        music_paths_[title.id] = path;
        return path;
    }

    // The focused title's music, once the focus has rested on it a moment.
    void update_title_music(float dt)
    {
        follow_music_question();
        // Over Settings (R3 on a title), a menu or the keyboard the song
        // playing goes on: they are about that title. The setup and the
        // cover preview have their own sound.
        if (prefs_.title_music && (settings_.is_open() || menu_.is_open() || dialog_.is_open() ||
                                   details_.is_open() || typing_ != Typing::none))
            return;
        std::string want;
        if (prefs_.title_music && has_title() && !setup_.is_open() && !previewing())
        {
            const Title &title = focused();
            if (title.id != music_focus_)
            {
                music_focus_ = title.id;
                music_dwell_ = 0.0f;
            }
            music_dwell_ += dt;
            if (music_dwell_ > 0.8f)
                want = title_music_for(title);
        }
        else
            music_focus_.clear();
        context_.title_music = want;
    }

    // ---- files the player chooses: a picture, a song, a background ----

    // What each may be. A title (or ORION) has one of them at a time.
    static constexpr const char *kPictureKinds[] = {".png", ".jpg", ".jpeg"};
    static constexpr const char *kSongKinds[] = {".ogg", ".at9"};
    static constexpr const char *kBackgroundKinds[] = {".png", ".jpg", ".jpeg", ".webp", ".gif"};

    // What a note calls it: the player has just seen the folder, and after a
    // long path there was no room left for what is wrong.
    static std::string name_of_file(const std::string &file)
    {
        return file.substr(file.rfind('/') + 1);
    }
    // A chosen file's bytes. False with the note that says why: a file larger
    // than what would load it again is refused here, not kept for nothing.
    static bool read_chosen(const std::string &file, std::string *bytes, std::string *why)
    {
        static_assert(library::kPictureFile == 32u << 20 &&
                      library::kAnimationFile == library::kPictureFile &&
                      audio::kSongFile == library::kPictureFile);
        struct stat info = {};
        if (::stat(file.c_str(), &info) == 0 &&
            static_cast<std::size_t>(info.st_size) > library::kPictureFile)
            *why = trf("{0} is over 32 MB: too large", {name_of_file(file)});
        else if (!save::read_file(file, bytes, library::kPictureFile) || bytes->empty())
            *why = trf("Could not read {0}", {name_of_file(file)});
        return why->empty();
    }
    // Why a still picture cannot be shown; empty when it can.
    static std::string picture_problem(const std::string &file, const std::string &bytes)
    {
        if (library::decode_cost(bytes) > library::kDecodeBytes)
            return trf("{0} is too large: at most 7680 x 4320", {name_of_file(file)});
        library::Image probe;
        return library::decode_png(bytes, 64, &probe)
                   ? std::string()
                   : trf("Could not read {0}", {name_of_file(file)});
    }
    static std::string kind_of_file(const std::string &file)
    {
        std::string extension = file.substr(file.rfind('.'));
        for (char &c : extension)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return extension;
    }
    // The chosen file is <stem><kind> now. Those of the other kinds go only
    // once it is there: a full disk, or a download that failed, left a title
    // with neither the old one nor the new.
    static void forget_other_kinds(const std::string &stem, const std::string &kind,
                                   std::span<const char *const> kinds)
    {
        for (const char *other : kinds)
        {
            if (kind != other)
                std::remove((stem + other).c_str());
        }
    }
    static std::string keep_chosen(const std::string &stem, const std::string &kind,
                                   const std::string &bytes, std::span<const char *const> kinds)
    {
        const std::string failed = save::write_atomic(stem + kind, bytes);
        if (failed.empty())
            forget_other_kinds(stem, kind, kinds);
        return failed;
    }

    void choose_music(const std::string &file, app::Feedback &feedback)
    {
        const Title *title = find_title(menu_title_);
        if (title == nullptr)
            return;
        std::string bytes;
        std::string why;
        if (read_chosen(file, &bytes, &why))
        {
            const audio::SongCheck check = audio::check_song(bytes);
            if (check == audio::SongCheck::rate)
                why = trf("{0} is not 48 kHz, so it cannot play", {name_of_file(file)});
            else if (check == audio::SongCheck::broken)
                why = trf("Could not read {0}", {name_of_file(file)});
        }
        if (!why.empty())
        {
            show_note(false, why);
            feedback.play(audio::Cue::error);
            return;
        }
        const std::string folder = hover_music_folder();
        save::ensure_directory(folder);
        const std::string failed =
            keep_chosen(folder + "/" + title->id, kind_of_file(file), bytes, kSongKinds);
        if (!failed.empty())
        {
            show_note(false, trf("Could not save the music: {0}", {orion::reason(failed)}));
            feedback.play(audio::Cue::error);
            return;
        }
        read_hover_music();
        show_note(true, trf("New music for {0}", {title->name}));
        feedback.play(audio::Cue::saved);
    }

    void use_own_music(app::Feedback &feedback)
    {
        const Title *title = find_title(menu_title_);
        if (title == nullptr)
            return;
        for (const char *old : kSongKinds)
            std::remove((hover_music_folder() + "/" + title->id + old).c_str());
        read_hover_music();
        const std::string left = custom_music(*title);
        if (!left.empty())
        {
            show_note(false, trf("{0} plays {1}: remove that file to hear its own music",
                                 {title->name, left}));
            feedback.play(audio::Cue::error);
            return;
        }
        show_note(true, trf("{0} has its own music again", {title->name}));
        feedback.play(audio::Cue::select);
    }

    // The chosen file becomes the title's picture: copied into the player's
    // pictures as <ID>.<its extension>, which wins over a picture named after
    // the title (library::apply_custom_art).
    // The player's own background: <state>/background.<kind>, put there from
    // Settings or by hand (FTP). The first kind found is the one shown.
    // A GIF (or a WebP) that moves plays over and over (library/animation.hpp).
    std::string background_file() const
    {
        const std::string &state = context_.library.state_dir;
        if (state.empty())
            return "";
        for (const char *kind : kBackgroundKinds)
        {
            const std::string file = state + "/background" + kind;
            struct stat info = {};
            if (::stat(file.c_str(), &info) == 0 && S_ISREG(info.st_mode) && info.st_size > 0)
                return file;
        }
        return "";
    }

    // A copy, so the picture stays when its drive is taken out; it must be
    // a picture ORION can read, or the sky would vanish for nothing.
    // The picture browser, for a background: over Settings' place, or over
    // the setup, which stays open under it.
    void pick_background(app::Feedback &feedback)
    {
        picking_music_ = false;
        picking_background_ = true;
        background_from_settings_ = false;
        pick_dir_.clear();
        pick_page_ = 0;
        open_picture_menu(feedback);
    }

    // The folder above the browser's, or the places when it is one of them.
    std::string parent_pick_dir() const
    {
        const bool place = std::any_of(pick_places_.begin(), pick_places_.end(),
                                       [&](const auto &p) { return p.second == pick_dir_; });
        const std::size_t slash = pick_dir_.rfind('/');
        return place || slash == std::string::npos || slash == 0 ? std::string()
                                                                 : pick_dir_.substr(0, slash);
    }

    // Settings again, on the row the picture browser was opened from.
    void back_to_settings(app::Feedback &feedback)
    {
        if (!std::exchange(background_from_settings_, false))
            return;
        picking_background_ = false;
        settings_.open_at(orion::SettingsPanel::Section::appearance, look_, prefs_, feedback,
                          orion::SettingsPanel::Change::choose_background);
    }

    void clear_background()
    {
        for (const char *kind : kBackgroundKinds)
            std::remove((context_.library.state_dir + "/background" + kind).c_str());
        context_.wallpaper_path.clear();
        settings_.set_background(false);
        setup_.set_background(false);
        settings_.refresh(look_, prefs_);
        if (setup_.is_open())
            setup_.refresh(look_, prefs_);
        show_note(true, tr("The sky is back"));
    }

    void choose_background(const std::string &file, app::Feedback &feedback)
    {
        const auto refuse = [&](const std::string &why)
        {
            show_note(false, why);
            feedback.play(audio::Cue::error);
        };
        std::string bytes;
        std::string why;
        if (!read_chosen(file, &bytes, &why))
        {
            refuse(why);
            return;
        }
        // One that moves must fit the frame caps, and its first frame must
        // decode (a WebP that moves needs the console's libwebp).
        library::AnimationInfo moving;
        library::AnimationPlan plan;
        library::Image probe;
        int delay = 0;
        if (library::probe_animation(bytes, &moving))
        {
            switch (library::plan_animation(moving, &plan))
            {
            case library::AnimationRefusal::canvas:
                refuse(trf("{0} is too large to move: at most 1920 x 1080", {name_of_file(file)}));
                return;
            case library::AnimationRefusal::length:
                refuse(trf("{0} has too many frames to keep: make it shorter or smaller",
                           {name_of_file(file)}));
                return;
            case library::AnimationRefusal::none:
                break;
            }
            library::AnimationDecoder decoder;
            if (!decoder.open(bytes, plan.factor) || !decoder.next(&probe, &delay))
            {
                refuse(trf("Could not read {0}", {name_of_file(file)}));
                return;
            }
        }
        else if (why = picture_problem(file, bytes); !why.empty())
        {
            refuse(why);
            return;
        }
        const std::string failed = keep_chosen(context_.library.state_dir + "/background",
                                               kind_of_file(file), bytes, kBackgroundKinds);
        if (!failed.empty())
        {
            show_note(false, trf("Could not save the picture: {0}", {orion::reason(failed)}));
            feedback.play(audio::Cue::error);
            return;
        }
        context_.wallpaper_path = background_file();
        ++context_.wallpaper_version;
        settings_.set_background(true);
        setup_.set_background(true);
        if (setup_.is_open())
            setup_.refresh(look_, prefs_);
        show_note(true, moving.frames > 0 ? tr("Your moving picture is the background now")
                                          : tr("Your picture is the background now"));
        feedback.play(audio::Cue::saved);
    }

    void choose_picture(const std::string &file, app::Feedback &feedback)
    {
        const Title *title = find_title(menu_title_);
        if (title == nullptr)
            return;
        std::string bytes;
        std::string why;
        if (read_chosen(file, &bytes, &why))
            why = picture_problem(file, bytes);
        if (!why.empty())
        {
            show_note(false, why);
            feedback.play(audio::Cue::error);
            return;
        }
        const std::string folder = custom_art_folder();
        save::ensure_directory(folder);
        const std::string failed =
            keep_chosen(folder + "/" + title->id, kind_of_file(file), bytes, kPictureKinds);
        if (!failed.empty())
        {
            show_note(false, trf("Could not save the picture: {0}", {orion::reason(failed)}));
            feedback.play(audio::Cue::error);
            return;
        }
        context_.custom_art_changed = true;
        show_note(true, trf("New picture for {0}", {title->name}));
        feedback.play(audio::Cue::saved);
    }

    // Use its own picture: the title's file in the player's pictures goes. A
    // picture named after the game (not its ID) is the player's file: said,
    // not deleted.
    void use_own_picture(app::Feedback &feedback)
    {
        const Title *title = find_title(menu_title_);
        if (title == nullptr)
            return;
        const std::string folder = custom_art_folder();
        for (const char *old : kPictureKinds)
            std::remove((folder + "/" + title->id + old).c_str());
        const std::string shown = title->icon;
        context_.custom_art_changed = true;
        if (shown.compare(0, folder.size() + 1, folder + "/") == 0 &&
            shown.compare(folder.size() + 1, title->id.size() + 1, title->id + ".") != 0)
        {
            show_note(false, trf("{0} shows {1}: remove that file to see its own picture",
                                 {title->name, shown}));
            feedback.play(audio::Cue::error);
            return;
        }
        show_note(true, trf("{0} has its own picture again", {title->name}));
        feedback.play(audio::Cue::select);
    }

    void open_title_menu(app::Feedback &feedback)
    {
        const Title &title = focused();
        menu_title_ = title.id;
        orion::TitleMenu facts;
        facts.launching = launch_pending_ > 0.0f;
        facts.can_continue = !continue_state(title).empty() ||
                             (title.is_rom() && romm_state_of(title, player_of(title)).has_value());
        facts.has_case =
            !library::look_system(title).empty() || title.category == library::Category::game;
        facts.favourite = favourite_of(title.id);
        if (players_of(title).size() >= 2)
            facts.play_with = player_label(title);
        if (!title.is_rom() && title.source != library::Source::payload &&
            title.category != library::Category::media)
        {
            const library::GameMachine *machine = library::game_machine(title.made_for);
            facts.made_for = machine != nullptr ? std::string(machine->name) : std::string();
        }
        facts.hidden = prefs_.title_hidden(title.id);
        facts.own_picture = !title.own_icon.empty();
        facts.own_music = !custom_music(title).empty();
        // A sharper picture: the home screen's for a console title shown from
        // ShadowMountPlus's small copy, box art again for a game.
        facts.sharper = title.is_rom() ? orion::TitleMenu::Sharper::box_art
                        : title.icon.find("/icon-cache/") != std::string::npos ||
                                title.icon.find("/icons/") != std::string::npos
                            ? orion::TitleMenu::Sharper::hd
                            : orion::TitleMenu::Sharper::none;
        facts.tabs = !prefs_.tabs.empty();
        facts.shelves = !title.is_rom();
        if (const orion::CustomTab *placed = prefs_.placement(title.id))
            facts.placed = placed->name;
        // A game of the Continue playing row need not be on the tab.
        const std::vector<int> here = on_active_tab();
        facts.arrange = view() != View::cases && query_.empty() &&
                        std::binary_search(here.begin(), here.end(),
                                           static_cast<int>(&title - titles().data()));
        facts.full_screen = full();
        if (const orion::CustomTab *shown = copy_tab_here(title.id))
            facts.copy_here = shown->name;
        facts.removable = removable(title);
        menu_.set_items(orion::title_menu(facts));
        open_menu(feedback);
    }

    // The orders for the active tab: its own choice, or the Library's.
    // ---- removing ----

    // What Remove… is offered for (orion::removable).
    bool removable(const Title &title) const
    {
        return orion::removable(title, context_.library, own_title_id(), game_file_here);
    }

    void open_remove_menu(app::Feedback &feedback)
    {
        const Title *title = find_title(menu_title_);
        if (title == nullptr)
            return;
        menu_.set_items(orion::remove_menu(*title));
        open_menu(feedback);
    }

    // The question before a removal. A delete asks for Cross held down on
    // its button, so a stray press never erases anything.
    void ask_remove(int kind, app::Feedback &feedback)
    {
        const Title *title = find_title(menu_title_);
        if (title == nullptr)
            return;
        if (kind == kItemRemoveRom && !orion::in_own_folder(*title, context_.library))
        {
            show_note(false, trf("Could not delete {0} ({1})",
                                 {title->name, tr("its folder is not this game's alone")}));
            feedback.play(audio::Cue::error);
            return;
        }
        remove_kind_ = kind;
        remove_id_ = title->id;
        remove_hold_.reset();
        // A disc's tracks go with its sheet, and the other games of an
        // archive with one of them: they are named in the question.
        const bool tracks = kind == kItemRemoveRom && title->source != library::Source::payload;
        dialog_.open(
            orion::removal_question(removal_of(kind), *title,
                                    tracks ? goes_with(*title) : std::vector<std::string>(),
                                    orion::archive_mates(titles(), *title)),
            feedback);
    }

    // What a removal asked from the menu does.
    static orion::Removal removal_of(int tag)
    {
        return tag == kItemRemoveHome  ? orion::Removal::home
               : tag == kItemRemoveRom ? orion::Removal::file
                                       : orion::Removal::erase;
    }

    void update_dialog(const InputFrame &input, float dt, app::Feedback &feedback)
    {
        if (if_agreed_)
        {
            const ui::Event event = dialog_.handle(input, feedback);
            if (dialog_.is_open())
                return;
            const auto then = std::exchange(if_agreed_, nullptr);
            if (event == ui::Event::activated && dialog_.choice() == 1)
                then(feedback);
            return;
        }
        if (dialog_update_)
        {
            const ui::Event event = dialog_.handle(input, feedback);
            if (event == ui::Event::activated && dialog_.choice() == 1)
                install_update(feedback);
            if (!dialog_.is_open())
                dialog_update_ = false;
            return;
        }
        if (dialog_info_)
        {
            dialog_.handle(input, feedback);
            if (!dialog_.is_open())
                dialog_info_ = false;
            return;
        }
        if (dialog_missing_)
        {
            const ui::Event event = dialog_.handle(input, feedback);
            if (!dialog_.is_open())
                dialog_missing_ = false;
            if (event == ui::Event::activated && dialog_.choice() == 1)
            {
                start_anyway_ = missing_id_;
                if (missing_continues_)
                    continue_game(missing_id_, feedback);
                else
                    launch(missing_id_, feedback);
            }
            return;
        }
        // A delete asks for Cross held down on its button (orion::DeleteHold).
        const bool down =
            remove_kind_ != kItemRemoveHome && dialog_.focus() == 1 &&
            (input.is_pressed(Action::confirm) || (input.held & action_bit(Action::confirm)) != 0);
        const orion::DeleteHold::Step step = remove_hold_.update(down, dt);
        if (step == orion::DeleteHold::Step::fire)
        {
            dialog_.close(feedback);
            do_remove(feedback);
            return;
        }
        if (step == orion::DeleteHold::Step::label)
        {
            ui::DialogContent content = dialog_.content();
            content.buttons[1].label = orion::delete_label(remove_hold_.held());
            dialog_.set_content(std::move(content));
        }
        if (down)
            return;
        const ui::Event event = dialog_.handle(input, feedback);
        if (event == ui::Event::activated && dialog_.choice() == 1 &&
            remove_kind_ == kItemRemoveHome)
            do_remove(feedback);
    }

    // The files that are deleted with a game's own: a disc's tracks with its
    // sheet, and all of what ORION brought from a network drive or from RomM.
    std::vector<std::string> goes_with(const Title &title) const
    {
        const std::string &state = context_.library.state_dir;
        return orion::is_share_copy(state, title.path) || orion::is_romm_copy(state, title.path)
                   ? library::copied_with(title.path)
                   : library::companion_files(title.path);
    }
    // Erases a title's file. Every title of what goes leaves the library with
    // it: the other games in an archive, and the archive's own entry, the
    // discs of a list. A game the library lists from a server stays, to be
    // fetched again. `files` joins what is gone, for one that goes on erasing.
    library::Erased erase_file(const Title &title, std::unordered_set<std::string> *files = nullptr)
    {
        const std::vector<std::string> others = goes_with(title);
        library::Erased gone = library::erase_game(title.path, others);
        space_changed_ = space_changed_ || gone.files > 0;
        if (gone.failed.empty())
        {
            off_the_tabs(title, others);
            if (files != nullptr)
            {
                files->insert(title.path);
                files->insert(others.begin(), others.end());
            }
        }
        return gone;
    }
    void off_the_tabs(const Title &title, const std::vector<std::string> &others = {})
    {
        size_changed(title.path);
        sets_.erase(title.path);
        if (grid_.count() > 0 && !continue_focus_ && title.id == grid_focused().id)
            returning_ = Returning{library::OwnedGames({title}), title.id};
        std::unordered_set<std::string_view> gone(others.begin(), others.end());
        gone.insert(title.path);
        for (const Title &other : titles())
        {
            if (gone.count(other.path) != 0 && other.remote.empty())
                removed_ids_.insert(other.id);
        }
    }

    // A game that is a folder (library::game_folder) goes with all that is in
    // it: gigabytes in thousands of files, erased beside the screen. It is on
    // no tab from now on, and on them again if that did not work. Only its
    // file was erased: it left the library, and all the rest of it stayed on
    // the drive, where nothing listed it.
    static bool is_folder_game(const Title &title)
    {
        return title.is_rom() && !library::game_folder(title.path).empty();
    }
    void delete_folder(const Title &title)
    {
        off_the_tabs(title);
        folder_delete_.add({title.id, title.name, library::game_folder(title.path), title.path});
    }
    void follow_folder_deletes()
    {
        while (const std::optional<orion::FolderDelete::Done> done = folder_delete_.take())
        {
            const library::Erased &erased = done->erased;
            const bool ok = erased.failed.empty();
            space_changed_ = space_changed_ || erased.files > 0;
            if (ok)
                list_server_copies();
            else
            {
                forget_returned(); // what starts it is there still
                tabs_changed();
            }
            const auto words = [ok, name = done->game.name, erased]()
            {
                return ok ? trf("Deleted {0}", {name})
                          : trf("Could not delete {0} ({1})",
                                {erased.failed, orion::reason(save::error_text(erased.error))});
            };
            remember(words, ok);
            show_news(ok, words(), ok ? audio::Cue::erase : audio::Cue::error);
        }
    }
    // Deleted games that are there again are listed again.
    void forget_returned()
    {
        std::unordered_set<std::string> going;
        for (orion::FolderDelete::Game &game : folder_delete_.games())
            going.insert(std::move(game.file));
        orion::forget_returned(&removed_ids_, titles(), going);
    }

    // The ID at a place of a list of them; none past its ends.
    static std::string id_at(const std::vector<std::string> &ids, int at)
    {
        return at >= 0 && at < static_cast<int>(ids.size()) ? ids[static_cast<std::size_t>(at)]
                                                            : std::string();
    }

    // Games of the console's own were deleted. While the console has a game,
    // a server's copy of it is not listed; now it is, once the library has
    // been read again.
    void list_server_copies()
    {
        const bool romm = prefs_.romm_show != "off" && !romm_base().empty();
        if (romm || !orion::load_shares(context_.library.state_dir).empty())
            context_.rescan_requested = true;
    }

    void do_remove(app::Feedback &feedback)
    {
        if (remove_kind_ == kItemSelDelete)
        {
            remove_selected(feedback);
            return;
        }
        const Title *title = find_title(remove_id_);
        if (title == nullptr)
            return;
        if (remove_kind_ == kItemRemoveRom && is_folder_game(*title))
        {
            show_doing(trf("Deleting {0}…", {title->name}));
            delete_folder(*title);
            tabs_changed();
            feedback.play(audio::Cue::select);
            return;
        }
        if (remove_kind_ == kItemRemoveRom)
        {
            // A game's file, and a disc's tracks with its sheet: ORION
            // erases them itself.
            const library::Erased gone = erase_file(*title);
            if (!gone.failed.empty())
            {
                show_note(false, trf("Could not delete {0} ({1})",
                                     {gone.failed, orion::reason(save::error_text(gone.error))}));
                feedback.play(audio::Cue::error);
                return;
            }
            tabs_changed();
            // A game the library lists from a server stays as it is, to be
            // fetched again; not one that an older ORION kept in another form.
            if (title->is_rom() && (title->remote.empty() || orion::is_older_copy(*title)))
                list_server_copies();
            show_note(true, trf("Deleted {0}", {title->name}));
            feedback.play(audio::Cue::erase);
            return;
        }
        if (title->source == library::Source::installed)
        {
            start_uninstall(*title, feedback);
            return;
        }
        // ShadowMountPlus touches no game while one is open, and ORION is
        // one: the launch helper does it once ORION has closed, then opens
        // ORION again (payload/launcher, "@remove"). How it went comes back
        // in remove-result.txt, read when ORION starts (take_remove_result).
        const std::string self = own_title_id();
        const std::string &self_path = context_.library.self_path;
        std::string why;
        if (!sys::on_console())
            why = tr("not on a console");
        else if (self.empty() || self_path.empty())
            why = tr("ORION does not know its own folder");
        else if (ask_before_closing(
                     tr("Close anyway"), [this](app::Feedback &heard) { do_remove(heard); },
                     feedback))
            return;
        else
        {
            std::remove((self_path + "/remove-result.txt").c_str());
            why = send_helper(
                orion::removal_request(self, self_path, removal_of(remove_kind_), *title));
        }
        if (!why.empty())
        {
            show_note(false, why == tr("not on a console")
                                 ? tr("Removing works on the console only")
                                 : trf("Could not remove {0}: {1}", {title->name, why}));
            feedback.play(audio::Cue::error);
            return;
        }
        show_note(true,
                  remove_kind_ == kItemRemoveHome
                      ? trf("Removing {0}: ORION closes now and opens again when it is done",
                            {title->name})
                      : trf("Deleting {0}: ORION closes now and opens again when it is done",
                            {title->name}),
                  kStartNote);
        close_for_helper(1.6f, // a moment longer: there is more to read
                         [name = title->name](const std::string &reason)
                         { return trf("Could not remove {0}: {1}", {name, reason}); });
        feedback.play(audio::Cue::select);
    }

    // What the launch helper did with a removal while ORION was closed: said
    // once, and the title taken off its tabs (a game left on the home screen
    // with its files waits on Hidden, or ORION would list it again).
    void take_remove_result()
    {
        const std::string &self_path = context_.library.self_path;
        std::string text;
        if (self_path.empty() || !save::read_file(self_path + "/remove-result.txt", &text, 4096) ||
            text.empty())
            return;
        std::remove((self_path + "/remove-result.txt").c_str());
        orion::RemovalResult done;
        if (!orion::read_removal_result(text, &done))
            return;
        const std::string &id = done.id;
        const Title *title = find_title(id);
        const std::string name = title != nullptr ? title->name : id;
        if (!done.ok)
        {
            show_news(false, trf("Could not remove {0}: {1}", {name, orion::reason(done.message)}));
            return;
        }
        if (done.kind == orion::Removal::home)
        {
            prefs_.set_title_hidden(id, true);
            save_prefs();
            show_news(true, prefs_.tab_hidden(kHiddenTab)
                                ? hidden_note(trf("{0} left the home screen", {name}))
                                : trf("{0} left the home screen; it is on the Hidden tab", {name}));
        }
        else
        {
            console_lost(id);
            show_news(true, trf("Deleted {0}", {name}));
        }
    }

    // What a game plays with, short: "Snes9x", "Porpoise".
    std::string player_label(const Title &title) const
    {
        const library::Player player = player_of(title);
        if (player.app == nullptr)
            return "";
        return player.core.empty() ? player.app->name : core_name(player.core);
    }

    // While selecting, Options: where the ticked titles go, or stop.
    void open_selection_menu(app::Feedback &feedback)
    {
        menu_title_ = has_title() ? focused().id : std::string();
        if (selected_.empty())
        {
            show_note(false, tr("Tick titles with Cross first"));
            feedback.play(audio::Cue::error);
            return;
        }
        orion::SelectionMenu facts;
        facts.ticked = static_cast<int>(selected_.size());
        facts.tabs = !prefs_.tabs.empty();
        facts.shelves = shelves_take(menu_targets());
        facts.all_favourites = all_favourites(selected_);
        facts.on_hidden = active_key() == kHiddenTab;
        facts.every_ticked = every_ticked();
        facts.removable = !deleted_together().going.empty();
        menu_.set_items(orion::selection_menu(facts));
        open_menu(feedback);
    }

    // What a menu item acts on: the ticked titles while selecting, else the
    // one whose menu it is.
    std::vector<std::string> menu_targets() const
    {
        if (selecting_ && !selected_.empty())
            return {selected_.begin(), selected_.end()};
        return {menu_title_};
    }

    // Done with the ticked titles: the note says what became of them.
    void finish_selection(const std::string &note)
    {
        show_note(true, note);
        selecting_ = false;
        selected_.clear();
    }

    bool all_favourites(const std::unordered_set<std::string> &ids) const
    {
        return std::all_of(ids.begin(), ids.end(),
                           [&](const std::string &id) { return favourites_.has(id); });
    }

    // Whether every title the tab shows is ticked.
    bool every_ticked() const
    {
        for (const int index : view_)
        {
            if (selected_.count(titles()[static_cast<std::size_t>(index)].id) == 0)
                return false;
        }
        return !view_.empty();
    }

    // Square while selecting: every title in the tab, or none again.
    void tick_all(app::Feedback &feedback)
    {
        if (every_ticked())
            selected_.clear();
        else
        {
            for (const int index : view_)
                selected_.insert(titles()[static_cast<std::size_t>(index)].id);
        }
        feedback.play(audio::Cue::toggle);
        rebuild();
    }

    // The ticked titles Delete… can take: the others stay, and that is said.
    orion::TickedDelete deleted_together() const
    {
        orion::FilesHere files;
        return orion::deleted_together(context_.library, selected_, own_title_id(),
                                       [&files](const std::string &path)
                                       { return files.has(path); });
    }

    void ask_remove_selected(app::Feedback &feedback)
    {
        const orion::TickedDelete ticked = deleted_together();
        if (ticked.going.empty())
            return;
        remove_kind_ = kItemSelDelete;
        remove_id_.clear();
        remove_ids_.clear();
        remove_hold_.reset();
        std::vector<std::string> names;
        for (const Title *title : ticked.going)
        {
            remove_ids_.insert(title->id);
            names.push_back(title->name);
        }
        dialog_.open(orion::removal_question(std::move(names), ticked), feedback);
    }

    void remove_selected(app::Feedback &feedback)
    {
        // The titles the question named and no other: a file that came to the
        // console since (a download, a drive) was not asked about, and one
        // that went is one that could not be deleted.
        const orion::TickedDelete asked =
            orion::deleted_together(context_.library, remove_ids_, own_title_id(),
                                    [](const std::string &) { return true; });
        // An installed app goes to the system's uninstall, one after another;
        // a game's file and an ELF are erased here.
        int erased = 0; // files, a disc's tracks among them
        int folders = 0;
        int failed = 0;
        bool own_games = false; // one of them the console's own, not a server's
        std::vector<std::string> uninstall;
        std::unordered_set<std::string> files_gone;
        for (const Title *title : asked.going)
        {
            if (title->source == library::Source::installed)
            {
                uninstall.push_back(title->id);
                continue;
            }
            if (files_gone.count(title->path) != 0)
                continue; // it went with another: an archive's game, a list's disc
            if (is_folder_game(*title))
            {
                delete_folder(*title);
                files_gone.insert(title->path);
                ++folders;
                continue;
            }
            const library::Erased gone = erase_file(*title, &files_gone);
            erased += gone.files;
            if (!gone.failed.empty())
            {
                ++failed;
                continue;
            }
            own_games = own_games || (title->is_rom() && title->remote.empty());
        }
        selecting_ = false;
        selected_.clear();
        if (erased > 0 || folders > 0)
            tabs_changed();
        if (own_games)
            list_server_copies();
        // The system takes one uninstall at a time: the rest wait their turn
        // (follow_uninstall starts the next).
        for (const std::string &id : uninstall)
            queue_uninstall(id);
        next_uninstall(feedback);
        show_note(failed == 0,
                  orion::removal_note(erased, folders, static_cast<int>(uninstall.size()), failed));
        feedback.play(failed == 0 ? audio::Cue::erase : audio::Cue::error);
    }

    // Whether the system is taking this app away now.
    bool uninstalling(const std::string &id) const
    {
        return !uninstall_token_.empty() && uninstall_id_ == id;
    }
    // Once, however often it is asked for.
    void queue_uninstall(const std::string &id)
    {
        if (!uninstalling(id) && std::find(uninstall_queue_.begin(), uninstall_queue_.end(), id) ==
                                     uninstall_queue_.end())
            uninstall_queue_.push_back(id);
    }

    // The next app waiting to be uninstalled, once nothing else is going on.
    void next_uninstall(app::Feedback &feedback)
    {
        while (!uninstall_queue_.empty() && uninstall_token_.empty() && !package_server_.running())
        {
            const std::string id = std::move(uninstall_queue_.front());
            uninstall_queue_.pop_front();
            if (const Title *title = find_title(id))
            {
                start_uninstall(*title, feedback);
                return;
            }
        }
    }

    void stop_selecting()
    {
        selecting_ = false;
        selected_.clear();
        rebuild();
    }

    // Move within this tab: the tab takes its own order (the one showing
    // now, to begin with), and the direction buttons carry the title
    // through it. Cross keeps it there, Circle puts everything back.
    void start_arranging(app::Feedback &feedback)
    {
        const std::string key = active_key();
        full_.focus(orion::FullScreen::Zone::tiles);
        // Chosen in the Continue playing row it is carried among the covers
        // all the same: the focus goes to it there.
        continue_focus_ = false;
        const auto cover = std::find(grid_ids_.begin(), grid_ids_.end(), menu_title_);
        if (cover != grid_ids_.end())
            grid_.set_focus(static_cast<int>(cover - grid_ids_.begin()), true);
        arrange_sort_was_ = prefs_.tab_sort(key);
        const std::vector<std::string> *order = prefs_.title_order(key);
        arrange_order_was_ = order != nullptr ? *order : std::vector<std::string>();
        // The tab's own alone: past one that is on no tab here (recent_first)
        // a press would move it and nothing would be seen to happen.
        const std::vector<int> here = on_active_tab();
        std::vector<std::string> ids;
        ids.reserve(here.size());
        for (const int index : view_)
        {
            if (std::binary_search(here.begin(), here.end(), index))
                ids.push_back(titles()[static_cast<std::size_t>(index)].id);
        }
        prefs_.set_title_order(key, ids);
        prefs_.set_tab_sort(key, "custom");
        arranged_id_ = menu_title_;
        arranging_ = true;
        sync_sort();
        rebuild();
        show_note(true,
                  tr("The direction buttons move it, Cross keeps it there, Circle puts it back"));
        feedback.play(audio::Cue::select);
    }

    void update_arrange(const InputFrame &input, app::Feedback &feedback)
    {
        const std::string key = active_key();
        if (input.is_pressed(Action::confirm) || input.is_pressed(Action::back))
        {
            const bool keep = input.is_pressed(Action::confirm);
            if (!keep)
            {
                prefs_.set_title_order(key, arrange_order_was_);
                prefs_.set_tab_sort(key, arrange_sort_was_);
            }
            arranging_ = false;
            save_prefs();
            sync_sort();
            rebuild();
            feedback.play(keep ? audio::Cue::place : audio::Cue::back);
            return;
        }
        const std::vector<std::string> *order = prefs_.title_order(key);
        if (order == nullptr || input.nav == Direction::none)
            return;
        std::vector<std::string> ids = *order;
        const auto at = std::find(ids.begin(), ids.end(), arranged_id_);
        if (at == ids.end())
            return;
        const int columns = view() == View::grid && !one_row() ? std::max(1, grid_.columns()) : 1;
        const int step = input.nav == Direction::left    ? -1
                         : input.nav == Direction::right ? 1
                         : input.nav == Direction::up    ? -columns
                                                         : columns;
        const int from = static_cast<int>(at - ids.begin());
        const int to = from + step;
        if (to < 0 || to >= static_cast<int>(ids.size()))
        {
            ui::refuse(feedback, grid_.style, input, arrange_refusal_, 0.0f);
            return;
        }
        std::string carried = std::move(ids[static_cast<std::size_t>(from)]);
        ids.erase(ids.begin() + from);
        ids.insert(ids.begin() + to, std::move(carried));
        prefs_.set_title_order(key, std::move(ids));
        rebuild();
        feedback.play(audio::Cue::focus);
    }

    // ---- menus of tabs and labels, a page at a time ----

    // Back… first when this is not the first page, for the caller's entries
    // from .first to .second; page_end then adds More… when more follow.
    std::pair<int, int> page_begin(std::vector<ui::MenuItem> &items, PagedMenu which, int total)
    {
        paged_ = which;
        menu_page_ = std::clamp(menu_page_, 0, std::max(0, (total - 1) / kMenuPage));
        if (menu_page_ > 0)
        {
            ui::MenuItem less = menu_item(tr("Back…"));
            less.tag = kItemPageLess;
            items.push_back(less);
        }
        page_focus_ = static_cast<int>(items.size());
        const int begin = menu_page_ * kMenuPage;
        return {begin, std::min(total, begin + kMenuPage)};
    }

    static void page_end(std::vector<ui::MenuItem> &items, int end, int total)
    {
        if (end >= total)
            return;
        ui::MenuItem more = menu_item(tr("More…"));
        more.tag = kItemPageMore;
        items.push_back(more);
    }

    // A paged menu opened again on its next or previous page: the focus on
    // its first entry there.
    void show_page(bool turning, app::Feedback &feedback)
    {
        open_menu(feedback);
        if (turning)
            menu_.set_focus(page_focus_);
    }

    void turn_page(int tag, app::Feedback &feedback)
    {
        menu_page_ += tag == kItemPageMore ? 1 : -1;
        switch (paged_)
        {
        case PagedMenu::move:
            open_tab_menu(feedback, true);
            break;
        case PagedMenu::copy:
            open_copy_menu(feedback, true);
            break;
        case PagedMenu::label:
            open_label_menu(feedback, true);
            break;
        case PagedMenu::machine:
            open_machine_menu(menu_maker_, feedback, true);
            break;
        case PagedMenu::place:
            ask_tab_place(new_tab_key_, feedback, true);
            break;
        case PagedMenu::none:
            break;
        }
    }

    // Move to tab…: the player's tabs (the one it is on marked Here), then
    // New tab…, in the place of the title's menu, a page of them at a time.
    void open_tab_menu(app::Feedback &feedback, bool turning = false)
    {
        if (!turning)
            menu_page_ = 0;
        // Ticked titles: a tab one of them is already on is no reason to
        // refuse the others, so none is marked Here.
        const bool several = selecting_ && !selected_.empty();
        // A hidden title is on none of them, wherever it goes back to.
        const bool nowhere = several || prefs_.title_hidden(menu_title_);
        const orion::CustomTab *placed = nowhere ? nullptr : prefs_.placement(menu_title_);
        std::vector<ui::MenuItem> items;
        if (several)
        {
            ui::MenuItem heading =
                menu_item(i18n::plural(static_cast<long long>(selected_.size()),
                                       "Move {0} title to", "Move {0} titles to"));
            heading.header = true;
            items.push_back(heading);
        }
        // The built-in shelves first: a homebrew app can sit with the games.
        const Title *title = find_title(menu_title_);
        std::string shelf_now = nowhere ? std::string() : prefs_.placed_shelf(menu_title_);
        if (!nowhere && shelf_now.empty() && placed == nullptr && title != nullptr)
            shelf_now = shelf_key_of(*title);
        const bool shelves = shelves_take(menu_targets());
        for (std::size_t i = 0; shelves && i < std::size(kShelves); ++i)
        {
            const std::string key = kShelves[i].key;
            if (key != "games" && key != "homebrew" && key != "media")
                continue;
            const bool here = key == shelf_now;
            ui::MenuItem item = menu_item(tab_label(key, tr(kShelves[i].name)));
            item.tag = kItemShelf + static_cast<int>(i);
            item.disabled = here;
            item.shortcut = here ? tr("Here") : "";
            items.push_back(item);
        }
        const int total = static_cast<int>(prefs_.tabs.size());
        const auto [begin, end] = page_begin(items, PagedMenu::move, total);
        for (int i = begin; i < end; ++i)
        {
            const orion::CustomTab &tab = prefs_.tabs[static_cast<std::size_t>(i)];
            const bool here = placed != nullptr && placed->id == tab.id;
            ui::MenuItem item = menu_item(tab.name);
            item.tag = kItemMove + i;
            item.disabled = here;
            item.shortcut = here ? tr("Here") : "";
            items.push_back(item);
        }
        page_end(items, end, total);
        ui::MenuItem line;
        line.separator = true;
        items.push_back(line);
        ui::MenuItem fresh = menu_item(tr("New tab…"));
        fresh.tag = kItemNewTab;
        items.push_back(fresh);
        menu_.set_items(std::move(items));
        show_page(turning, feedback);
    }

    // The tab the library shows where this title is a copy (issue #24), or
    // nullptr: anywhere else, Remove is about where it was moved.
    const orion::CustomTab *copy_tab_here(const std::string &title) const
    {
        const std::string key = active_key();
        if (key.rfind("tab:", 0) != 0 || !prefs_.copied_to(title, key.substr(4)))
            return nullptr;
        return prefs_.tab(key.substr(4));
    }

    // Also show in…: the player's tabs. For one title, the tab it was moved
    // to is Here and the ones it shows on too are marked; choosing one of
    // those takes it off again. Ticked titles are all shown on the tab chosen.
    void open_copy_menu(app::Feedback &feedback, bool turning = false)
    {
        if (!turning)
            menu_page_ = 0;
        const bool several = selecting_ && !selected_.empty();
        const orion::CustomTab *placed = several ? nullptr : prefs_.placement(menu_title_);
        std::vector<ui::MenuItem> items;
        ui::MenuItem heading =
            menu_item(several ? i18n::plural(static_cast<long long>(selected_.size()),
                                             "Show {0} title in", "Show {0} titles in")
                              : tr("Also show in"));
        heading.header = true;
        items.push_back(heading);
        const int total = static_cast<int>(prefs_.tabs.size());
        const auto [begin, end] = page_begin(items, PagedMenu::copy, total);
        for (int i = begin; i < end; ++i)
        {
            const orion::CustomTab &tab = prefs_.tabs[static_cast<std::size_t>(i)];
            const bool here = placed != nullptr && placed->id == tab.id;
            const bool shown = !several && prefs_.copied_to(menu_title_, tab.id);
            ui::MenuItem item = menu_item(tab.name);
            item.tag = kItemCopy + i;
            item.disabled = here;
            item.shortcut = here ? tr("Here") : shown ? tr("Shown") : "";
            items.push_back(item);
        }
        page_end(items, end, total);
        menu_.set_items(std::move(items));
        show_page(turning, feedback);
    }

    void copy_chosen(int index, app::Feedback &feedback)
    {
        if (index < 0 || index >= static_cast<int>(prefs_.tabs.size()))
            return;
        const orion::CustomTab tab = prefs_.tabs[static_cast<std::size_t>(index)];
        const bool several = selecting_ && !selected_.empty();
        if (!several && prefs_.copied_to(menu_title_, tab.id))
        {
            prefs_.uncopy(menu_title_, tab.id);
            show_note(true, trf("Not shown in {0} any more", {tab.name}));
        }
        else
        {
            const int added = prefs_.copy_all_to(menu_targets(), tab.id);
            const std::string note = several ? i18n::plural(added, "{0} title is shown in {1} too",
                                                            "{0} titles are shown in {1} too")
                                             : trf("Shown in {0} too", {tab.name});
            if (several)
                finish_selection(i18n::fill(note, {std::to_string(added), tab.name}));
            else
                show_note(true, note);
        }
        save_prefs();
        tabs_changed();
        feedback.play(audio::Cue::place);
    }

    // Play with…: Default (what it plays with when nothing is chosen), then
    // every emulator and core that can play it.
    // launch_after: the game is starting and has no emulator chosen yet; the
    // list is just the emulators, and the one picked is kept and started.
    void open_player_menu(app::Feedback &feedback, bool launch_after = false)
    {
        const Title *title = find_title(menu_title_);
        if (title == nullptr)
            return;
        launch_after_pick_ = launch_after;
        const std::string chosen = prefs_.game_player(title->id);
        std::vector<ui::MenuItem> items;
        if (launch_after)
        {
            const std::vector<library::Player> players = players_of(*title);
            for (std::size_t i = 0; i < players.size() && i < 60; ++i)
            {
                ui::MenuItem item = menu_item(players[i].label);
                item.tag = kItemPlayer + 1 + static_cast<int>(i);
                items.push_back(item);
            }
            menu_.set_items(std::move(items));
            open_menu(feedback);
            show_note(true,
                      trf("Which emulator for {0}? ORION remembers; Options, Play with… changes it",
                          {title->name}));
            return;
        }
        // The default, as it would be without a choice.
        std::string usual;
        {
            const library::EmulatorApp *app = library::usual_app(context_.library.emulator, *title);
            if (app != nullptr)
                usual = app->key == "retroarch" ? "RetroArch · " + core_name(core_for(*title))
                                                : app->name;
        }
        ui::MenuItem standard = menu_item(trf("Default ({0})", {usual}));
        standard.tag = kItemPlayer;
        standard.shortcut = chosen.empty() ? tr("Now") : "";
        items.push_back(standard);
        ui::MenuItem line;
        line.separator = true;
        items.push_back(line);
        const std::vector<library::Player> players = players_of(*title);
        for (std::size_t i = 0; i < players.size() && i < 60; ++i)
        {
            ui::MenuItem item = menu_item(players[i].label);
            item.tag = kItemPlayer + 1 + static_cast<int>(i);
            item.shortcut = players[i].key == chosen ? tr("Now") : "";
            items.push_back(item);
        }
        menu_.set_items(std::move(items));
        open_menu(feedback);
    }

    void update_menu(const InputFrame &input, app::Feedback &feedback)
    {
        if (menu_.handle(input, feedback) != ui::Event::activated)
        {
            // Backed out of the emulator question: the game does not start.
            // Of a search for network drives: what it finds is not shown.
            if (!menu_.is_open())
            {
                launch_after_pick_ = false;
                install_browsing_ = false;
                finder_.forget();
                // Backing out of a background's folder goes up a folder,
                // and out of the places, back to Settings that opened it.
                if (picking_background_ && background_from_settings_)
                {
                    if (!pick_dir_.empty())
                    {
                        pick_dir_ = parent_pick_dir();
                        pick_page_ = 0;
                        open_picture_menu(feedback);
                    }
                    else
                        back_to_settings(feedback);
                }
            }
            return;
        }
        const int tag = menu_.items()[static_cast<std::size_t>(menu_.focus())].tag;
        if (menu_.is_open())
            menu_.close(feedback);
        if (install_item(tag, feedback) || found_item(tag, feedback))
            return;
        // Before the ranges below, which take any tag past theirs.
        if (tag >= kItemCopy && tag < kItemCopy + static_cast<int>(prefs_.tabs.size()))
        {
            copy_chosen(tag - kItemCopy, feedback);
            return;
        }
        if (tag == kItemPageMore || tag == kItemPageLess)
        {
            turn_page(tag, feedback);
            return;
        }
        if (tag == kItemCopyMenu)
        {
            open_copy_menu(feedback);
            return;
        }
        if (tag == kItemUncopy)
        {
            if (const orion::CustomTab *shown = copy_tab_here(menu_title_))
            {
                const std::string name = shown->name;
                prefs_.uncopy(menu_title_, shown->id);
                save_prefs();
                tabs_changed();
                show_note(true, trf("Not shown in {0} any more", {name}));
                feedback.play(audio::Cue::place);
            }
            return;
        }
        if (tag >= kItemTabPlace && tag <= kItemTabPlace + static_cast<int>(place_keys_.size()))
        {
            const int at = tag - kItemTabPlace;
            if (at > 0)
                prefs_.set_tab_parent(new_tab_key_, place_keys_[static_cast<std::size_t>(at - 1)]);
            tabs_changed();
            feedback.play(audio::Cue::place);
            return;
        }

        if (tag == kItemLaunch)
        {
            launch(menu_title_, feedback);
            return;
        }
        if (tag == kItemDetails)
        {
            open_details(menu_title_, feedback);
            return;
        }
        if (tag == kItemOpenCase)
        {
            open_case(menu_title_, feedback);
            return;
        }
        if (tag == kItemRemove)
        {
            open_remove_menu(feedback);
            return;
        }
        if (tag == kItemRemoveHome || tag == kItemRemoveErase || tag == kItemRemoveRom)
        {
            ask_remove(tag, feedback);
            return;
        }
        if (tag == kItemFavourite)
        {
            toggle_favourite(menu_title_, feedback);
            return;
        }
        if (tag == kItemPlayWith)
        {
            open_player_menu(feedback);
            return;
        }
        if (tag == kItemMoveMenu)
        {
            open_tab_menu(feedback);
            return;
        }
        if (tag == kItemLabelMenu)
        {
            open_label_menu(feedback);
            return;
        }
        if (machine_item(tag, feedback))
            return;
        if (tag == kItemNewLabel)
        {
            start_typing(Typing::new_label_for_title, "");
            feedback.play(audio::Cue::modal_open);
            return;
        }
        if (tag >= kItemLabelBuiltin &&
            tag - kItemLabelBuiltin < static_cast<int>(every_label().size()))
        {
            const std::string id =
                every_label()[static_cast<std::size_t>(tag - kItemLabelBuiltin)].id;
            prefs_.label_all(menu_targets(), id);
            if (selecting_)
                finish_selection(tr("Label changed"));
            save_prefs();
            context_.kinds_changed = true; // GAME makes it a game, HOMEBREW homebrew
            rebuild();
            feedback.play(audio::Cue::place);
            return;
        }
        if (tag == kItemLabelOwn ||
            (tag >= kItemLabel && tag - kItemLabel < static_cast<int>(custom_labels().size())))
        {
            const std::string id =
                tag == kItemLabelOwn
                    ? std::string()
                    : custom_labels()[static_cast<std::size_t>(tag - kItemLabel)]->id;
            prefs_.label_all(menu_targets(), id);
            if (selecting_)
                finish_selection(tr("Label changed"));
            save_prefs();
            context_.kinds_changed = true; // a built-in label's kind goes with it
            rebuild();
            feedback.play(audio::Cue::place);
            return;
        }
        if (tag >= kItemPlayer && tag < kItemPlayer + 100)
        {
            const Title *title = find_title(menu_title_);
            if (title == nullptr)
                return;
            const std::vector<library::Player> players = players_of(*title);
            const int choice = tag - kItemPlayer - 1;
            prefs_.set_game_player(title->id,
                                   choice >= 0 && choice < static_cast<int>(players.size())
                                       ? players[static_cast<std::size_t>(choice)].key
                                       : std::string());
            tabs_changed();
            if (std::exchange(launch_after_pick_, false))
            {
                launch(title->id, feedback);
                return;
            }
            show_note(true, trf("{0} plays with {1}", {title->name, player_label(*title)}));
            feedback.play(audio::Cue::select);
            return;
        }
        if (tag == kItemPicture || tag == kItemMusic)
        {
            picking_music_ = tag == kItemMusic;
            picking_background_ = false;
            pick_dir_.clear();
            pick_page_ = 0;
            open_picture_menu(feedback);
            return;
        }
        if (tag == kItemOwnMusic)
        {
            use_own_music(feedback);
            return;
        }
        if (tag == kItemOwnPicture)
        {
            use_own_picture(feedback);
            return;
        }
        if (tag == kItemFindArt)
        {
            find_other_art(feedback);
            return;
        }
        if (tag == kItemContinue)
        {
            continue_game(menu_title_, feedback);
            return;
        }
        if (tag == kItemFindArtName)
        {
            const Title *title = find_title(menu_title_);
            if (title == nullptr)
                return;
            start_typing(Typing::art_name, title->own_name.empty() ? title->name : title->own_name);
            feedback.play(audio::Cue::modal_open);
            return;
        }
        if (tag == kItemPickUp || tag == kItemPickMore || tag == kItemPickLess ||
            (tag >= kItemPickPlace && tag < kItemPickDir) ||
            (tag >= kItemPickDir && tag < kItemPickFile))
        {
            if (tag == kItemPickMore)
                ++pick_page_;
            else if (tag == kItemPickLess)
                pick_page_ = std::max(0, pick_page_ - 1);
            else
            {
                pick_page_ = 0;
                if (tag == kItemPickUp)
                    pick_dir_ = parent_pick_dir();
                else if (tag < kItemPickDir)
                    pick_dir_ = pick_places_[static_cast<std::size_t>(tag - kItemPickPlace)].second;
                else
                    pick_dir_ += "/" + pick_dirs_[static_cast<std::size_t>(tag - kItemPickDir)];
            }
            open_picture_menu(feedback);
            return;
        }
        if (tag >= kItemPickFile)
        {
            const std::string file =
                pick_dir_ + "/" + pick_files_[static_cast<std::size_t>(tag - kItemPickFile)];
            if (picking_music_)
                choose_music(file, feedback);
            else if (picking_background_)
            {
                // Taken: back where the browser was opened from; refused (the
                // note says why): the same folder, to pick another.
                const int version = context_.wallpaper_version;
                choose_background(file, feedback);
                if (context_.wallpaper_version != version)
                    back_to_settings(feedback);
                else
                    open_picture_menu(feedback);
            }
            else
                choose_picture(file, feedback);
            return;
        }
        if (tag == kItemRename)
        {
            const Title *title = find_title(menu_title_);
            if (title == nullptr)
                return;
            start_typing(Typing::rename_title, title->name);
            feedback.play(audio::Cue::modal_open);
            return;
        }
        if (tag == kItemHdArt)
        {
            const Title *title = find_title(menu_title_);
            if (title == nullptr)
                return;
            if (!sys::on_console())
            {
                show_note(false, tr("Pictures are downloaded on the console"));
                feedback.play(audio::Cue::error);
                return;
            }
            if (title->is_rom())
            {
                // Its case back comes with it, from the art server too.
                try_art_folder_again();
                if (!run_art({art_job(*title, true)}))
                {
                    show_note(false, art_drive_here_
                                         ? tr("Box art is downloading; try again when it is done")
                                         : no_art_drive());
                    feedback.play(audio::Cue::error);
                    return;
                }
                art_manual_ = true;
                art_for_ = title->id;
                show_doing(trf("Looking for box art for {0}…", {title->name}));
            }
            else
            {
                // The copy it shows stays until another arrives: deleted
                // first, a run that brought nothing (no FTP server, a busy
                // one, a run already going) cost the game its HD picture.
                if (!start_icon_copies({title->id}, true))
                {
                    show_note(false, tr("Pictures are being copied; try again in a moment"));
                    feedback.play(audio::Cue::error);
                    return;
                }
                icon_manual_ = title->id; // its run is reported (poll_icon_copies)
                // Its case's back and its disc come from the art server.
                try_art_folder_again();
                orion::ArtJob rest = art_job(*title, true);
                if (!(rest.full_target.empty() && rest.medium_target.empty()))
                    run_art({std::move(rest)});
                show_doing(trf("Copying the home screen's picture of {0}…", {title->name}));
            }
            feedback.play(audio::Cue::select);
            return;
        }
        if (tag == kItemHide)
        {
            const bool hide = !prefs_.title_hidden(menu_title_);
            const Title *title = find_title(menu_title_);
            const std::string name = title != nullptr ? title->name : menu_title_;
            if (set_hidden({menu_title_}, hide) == 0)
            {
                feedback.play(audio::Cue::error);
                return;
            }
            tabs_changed();
            show_note(true,
                      !hide ? trf("{0} is back on its shelves", {name})
                      : prefs_.tab_hidden(kHiddenTab)
                          ? hidden_note(trf("{0} is hidden", {name}))
                          : trf("{0} is hidden: it is on the Hidden tab, at the end", {name}));
            feedback.play(audio::Cue::select);
            return;
        }
        if (tag == kItemSelect)
        {
            selecting_ = true;
            selected_ = {menu_title_};
            rebuild();
            show_note(true, tr("Cross ticks titles, Square ticks them all, Options acts on them, "
                               "Circle is done"));
            feedback.play(audio::Cue::select);
            return;
        }
        if (tag == kItemSelFavourite)
        {
            const bool star = !all_favourites(selected_);
            favourites_.set({selected_.begin(), selected_.end()}, star);
            library::save_favourites(context_.library.state_dir, favourites_.ids());
            const long long count = static_cast<long long>(selected_.size());
            finish_selection(
                star ? i18n::plural(count, "{0} title starred", "{0} titles starred")
                     : i18n::plural(count, "{0} title unstarred", "{0} titles unstarred"));
            rebuild();
            feedback.play(star ? audio::Cue::favorite_on : audio::Cue::favorite_off);
            return;
        }
        if (tag == kItemSelHide)
        {
            // On Hidden they go back where they were; anywhere else, to Hidden.
            const bool hide = active_key() != kHiddenTab;
            const int changed = set_hidden(menu_targets(), hide);
            const std::string note =
                hide ? i18n::plural(changed, "{0} title hidden", "{0} titles hidden")
                     : i18n::plural(changed, "{0} title is back on its shelves",
                                    "{0} titles are back on their shelves");
            finish_selection(hide && prefs_.tab_hidden(kHiddenTab) ? hidden_note(note) : note);
            tabs_changed();
            feedback.play(audio::Cue::select);
            return;
        }
        if (tag == kItemSelAll)
        {
            tick_all(feedback);
            return;
        }
        if (tag == kItemSelDelete)
        {
            ask_remove_selected(feedback);
            return;
        }
        if (tag == kItemSelectDone)
        {
            stop_selecting();
            feedback.play(audio::Cue::back);
            return;
        }
        if (tag == kItemArrange)
        {
            start_arranging(feedback);
            return;
        }
        if (tag == kItemLeaveFullScreen)
        {
            set_full_screen(false, feedback);
            return;
        }
        if (tag == kItemNewTab)
        {
            start_typing(Typing::new_tab_for_title, "");
            feedback.play(audio::Cue::modal_open);
            return;
        }
        // The ticked titles move together; else the one whose menu it is.
        std::vector<std::string> moving = menu_targets();
        const bool several = selecting_ && moving.size() > 1;
        if (tag == kItemUnplace)
            prefs_.unplace_all(moving);
        else if (tag >= kItemMove && tag - kItemMove < static_cast<int>(prefs_.tabs.size()))
            prefs_.place_all(moving, prefs_.tabs[static_cast<std::size_t>(tag - kItemMove)].id);
        else if (tag >= kItemShelf && tag - kItemShelf < static_cast<int>(std::size(kShelves)))
        {
            // Ticked among the others, a game for an emulator stays with its
            // system: the shelves do not take it.
            std::erase_if(moving, [&](const std::string &id) { return !shelves_take({id}); });
            // Its own shelf: back where it belongs, no move kept.
            const std::string key = kShelves[static_cast<std::size_t>(tag - kItemShelf)].key;
            const std::unordered_set<std::string> these(moving.begin(), moving.end());
            std::vector<std::string> home;
            for (const Title &title : titles())
            {
                if (these.count(title.id) != 0 && key == shelf_key_of(title))
                    home.push_back(title.id);
            }
            prefs_.place_all(moving, key);
            prefs_.unplace_all(home);
        }
        // Moved to a tab, a hidden title is on that tab: it stayed hidden, and
        // the move looked as if it had not worked.
        if (tag != kItemUnplace)
            set_hidden(moving, false);
        if (several)
        {
            show_note(true, i18n::plural(static_cast<long long>(moving.size()), "{0} title moved",
                                         "{0} titles moved"));
            selecting_ = false;
            selected_.clear();
        }
        save_prefs();
        rebuild_tabs(active_key());
        rebuild();
        feedback.play(audio::Cue::place);
    }

    // An ELF program goes to the console's ELF loader, as a jailbreak's
    // payloads do; it runs beside ORION, which stays open.
    void send_program(const Title &title, app::Feedback &feedback)
    {
        std::string elf;
        if (!sys::on_console())
        {
            show_note(false, tr("Programs are sent on the console"));
            feedback.play(audio::Cue::error);
            return;
        }
        if (!save::read_file(title.path, &elf, 64u << 20) || elf.size() < 4 ||
            elf.compare(0, 4,
                        "\x7f"
                        "ELF") != 0)
        {
            show_note(false, trf("{0} is not an ELF program ORION can read", {title.name}));
            feedback.play(audio::Cue::error);
            return;
        }
        // Whether the loader took it comes back (follow_program) and goes to
        // the log: a program that never starts is otherwise a mystery (#15).
        auto sent = std::make_shared<std::atomic<int>>(-1);
        program_sent_ = sent;
        program_name_ = title.name;
        program_id_ = title.id;
        log_launch(title, "program " + title.path + " (" + std::to_string(elf.size()) +
                              " bytes): sending it to the ELF loader on " +
                              net::own_address_text() + ":" + std::to_string(kLoaderPort));
        std::thread([elf = std::move(elf), sent]()
                    { sent->store(sys::send_payload(elf, kLoaderPort)); })
            .detach();
        show_note(true, trf("{0} is sent to the ELF loader", {title.name}));
        feedback.play(audio::Cue::select);
    }

    // The loader's answer to a program sent: said only when it refused.
    void follow_program(app::Feedback &feedback)
    {
        if (!program_sent_ || program_sent_->load() < 0)
            return;
        const int error = program_sent_->load();
        program_sent_.reset();
        // In launch.txt, which the logs ZIP on the key page carries.
        if (const Title *title = find_title(program_id_))
            log_launch(*title, error == 0 ? std::string("the ELF loader took it")
                                          : "the ELF loader did not take it: errno " +
                                                std::to_string(error));
        if (error == 0)
            return;
        show_note(false, trf("No ELF loader took {0} (errno {1}): is one running on port 9021?",
                             {program_name_, std::to_string(error)}));
        feedback.play(audio::Cue::error);
    }

    // Where the file of a game is as it is about to start, or the folder or
    // the image of a title of the console's own (orion/missing_file.hpp). A
    // server's game is fetched when it has none, a title installed in the
    // system is the system's, and a player who said to start one all the
    // same is not asked again.
    orion::GameFile file_of(const Title &title) const
    {
        if (!title.remote.empty() || title.source == library::Source::installed ||
            !sys::on_console())
            return {};
        const orion::GameFile file =
            orion::find_game_file(title.path, context_.library.drives_root);
        if (file.is == orion::GameFile::Is::missing && title.id == start_anyway_)
            return {};
        // The console starts its own by their ID, whichever slot they are at.
        const bool by_id = !title.is_rom() && title.source != library::Source::payload;
        return file.is == orion::GameFile::Is::moved && by_id ? orion::GameFile() : file;
    }

    // Continue: the game from its newest save state, RomM's when that one is
    // newer than the console's.
    void continue_game(const std::string &id, app::Feedback &feedback, std::string no_save = {})
    {
        if (pull_romm_state(id, feedback, &no_save))
            return;
        continue_next_ = true;
        launch(id, feedback, std::move(no_save));
        continue_next_ = false;
    }

    // A title cannot start while ORION is in front (the system refuses with
    // 0x8094000f), so the launch is handed over: the title goes into
    // <state_dir>/launch-request.txt, the launch helper (payload/launcher)
    // goes to the console's ELF loader, and ORION closes itself a moment
    // later. The helper waits for that and starts the title. Every step is
    // appended to <state_dir>/launch.txt, by ORION and by the helper.
    // no_save is why a newer save of the game on RomM did not come: it starts
    // with what the console has, and the card of the start says so.
    void launch(const std::string &id, app::Feedback &feedback, std::string no_save = {})
    {
        const Title *title = nullptr;
        for (const Title &t : titles())
        {
            if (t.id == id)
                title = &t;
        }
        if (title == nullptr || launch_pending_ > 0.0f)
            return;
        // A game whose file is gone is asked about before anything is chosen,
        // fetched or written for it, while ORION is still open. One whose
        // drive is at another slot now starts from there.
        const orion::GameFile file = file_of(*title);
        if (file.is == orion::GameFile::Is::missing && title->source == library::Source::payload)
        {
            // ORION reads a program itself: without it there is nothing to send.
            show_note(false, trf("The file of {0} is not there", {title->name}));
            feedback.play(audio::Cue::error);
            return;
        }
        if (file.is == orion::GameFile::Is::missing)
        {
            log_launch(*title, "not started: its file is not there; asking");
            missing_id_ = title->id;
            missing_continues_ = continue_next_;
            dialog_missing_ = true;
            // A start that waited for a save from RomM may come up under
            // another question: this one takes its place, answers and all.
            dialog_update_ = dialog_info_ = false;
            if_agreed_ = nullptr;
            dialog_.open(orion::missing_question(title->name, title->path, file.on_drive),
                         feedback);
            return;
        }
        Title moved;
        if (file.is == orion::GameFile::Is::moved)
        {
            log_launch(*title, "its drive is at another slot: " + file.path);
            moved = *title;
            library::move_to_slot(&moved, file.path);
            title = &moved;
        }
        // A disc's image that was given another name, while its sheet names
        // the old one: no emulator finds it by the sheet.
        if (const std::string image =
                title->is_rom() ? library::image_beside(title->path) : std::string();
            !image.empty())
        {
            log_launch(*title, "its sheet names files that are not there: " + image);
            if (title != &moved)
                moved = *title;
            library::move_to_slot(&moved, image);
            title = &moved;
        }
        // Copied to the console a moment ago: the system refuses what
        // ShadowMountPlus has not registered yet, and ORION would have closed
        // for nothing.
        if (arrivals_.on_its_way(title->id, clock_))
        {
            show_note(false, trf("The console is still adding {0}: try again in a few seconds",
                                 {title->name}));
            feedback.play(audio::Cue::error);
            return;
        }
        // A game several emulators play, started for the first time: ask which.
        if (title->is_rom() && prefs_.ask_player && prefs_.game_player(title->id).empty() &&
            players_of(*title).size() >= 2)
        {
            menu_title_ = title->id;
            open_player_menu(feedback, true);
            return;
        }
        if (title->source == library::Source::payload)
        {
            send_program(*title, feedback);
            return;
        }
        // A RomM game not on the console yet: fetched first, then started.
        if (!title->remote.empty() && !file_exists(title->path))
        {
            download_romm_game(*title, feedback);
            return;
        }
        const std::string &dir = context_.library.state_dir;
        std::string why;
        // A game for an emulator starts in the app that plays it, each the
        // way it takes a game (library/emulators.hpp).
        // The emulator and core the player chose for it (Play with…), or the default.
        const library::Player player = title->is_rom() ? player_of(*title) : library::Player();
        const library::EmulatorApp *app = player.app;
        const bool retroarch = app != nullptr && app->key == "retroarch";
        const bool continuing = retroarch && std::exchange(continue_next_, false);
        // RomM keeps a newer save of it: that one first, then the start (a
        // Continue still continues).
        if (retroarch && pull_romm_save(*title, player, feedback, &no_save))
        {
            romm_continue_after_ = continuing;
            return;
        }
        // RetroArch, as its own ES-DE does: -L <core> <game>.
        const std::string core = retroarch ? player.core : std::string();
        // Its launcher is told through args.txt and test-run.txt. ORION
        // stages them in its own folder; the helper, outside any sandbox,
        // puts them in RetroArch's and the originals back afterwards
        // (payload/launcher). Files ORION writes there itself the launcher
        // cannot read before it decides.
        const std::string staged_args = orion::staged_retroarch_args(dir);
        const std::string staged_test_run = orion::staged_retroarch_test_run(dir);
        // Unique to this start: the helper tells its files from a later start's.
        const std::string token = std::to_string(std::time(nullptr)) + "-" +
                                  std::to_string(sys::monotonic_us() % 1000000);
        // What the helper is asked: the emulator the way it takes a game,
        // coming back, the play time (orion/launch_request.hpp).
        orion::LaunchWish wish;
        wish.title_id = title->id;
        wish.title_name = title->name;
        wish.app = app;
        wish.rom = player.rom;
        if (app != nullptr)
            wish.note = library::start_note(*app, *title, player.rom,
                                            context_.library.drives_root + "/mnt");
        wish.state_dir = dir;
        wish.return_on_close = prefs_.return_on_close;
        wish.self = own_title_id();
        wish.self_path = context_.library.self_path;
        orion::HandOver::Load load;
        load.request = orion::launch_request(wish);
        if (title->is_rom() && app == nullptr)
            why = tr("the emulator for it is not installed (Settings, Emulators: Scan)");
        else if (retroarch && core.empty())
            why = trf("no core plays {0}", {library::short_system_name(title->system)});
        else if (!sys::on_console())
            why = tr("not on a console");
        else if (retroarch && player.rom.size() > library::kRetroArchArgMax)
            why = tr("its path is longer than RetroArch reads");
        else if (title->is_rom() && player.rom.size() > kMaxRequestPath)
            why = tr("its path is too long");
        // Nothing is in its way: ORION is about to close.
        else if (ask_before_closing(
                     tr("Start anyway"),
                     [this, id, no_save, continuing](app::Feedback &heard)
                     {
                         if (continuing)
                             continue_game(id, heard, no_save);
                         else
                             launch(id, heard, no_save);
                     },
                     feedback))
            return;
        else if (continuing && !go_on_from_state(player, &load))
            why = tr("its last save state could not be made ready");
        else
        {
            if (retroarch)
            {
                load.files.push_back(
                    {staged_args, library::retroarch_args(core, player.rom, token,
                                                          continuing ? kContinueConfig : "")});
                load.files.push_back({staged_test_run, "ORION " + token + "\n"});
            }
            if (!wish.note.empty())
                load.files.push_back({orion::staged_note(dir, *app), wish.note});
            why = send_helper(std::move(load));
        }
        const bool starts = why.empty();

        std::string told;
        if (starts)
        {
            // One that is told the game by a note, and could not be told this
            // one: it opens, and the game is chosen there.
            const bool opens =
                app != nullptr && wish.note.empty() && !library::note_file(*app).empty();
            told = opens ? trf("Opening {0}: choose {1} there", {app->name, title->name})
                         : trf("Starting {0}…", {title->name});
            // Long enough to read the card, then ORION gets out of the way.
            close_for_helper(
                0.9f, [name = title->name](const std::string &reason)
                { return trf("Could not start {0}: {1}", {name, reason}); }, line_of(*title));
        }
        else
        {
            log_launch(*title, "not launched: " + why);
            told = why == tr("not on a console")
                       ? tr("Launching works on the console only")
                       : trf("Could not start {0}: {1}", {title->name, why});
        }
        // Not a green dot without its save: there is something to know, though
        // it starts. (A note of its own was replaced by this one in the same
        // frame, and ORION closes with it: nothing told the player.)
        const bool lacks = starts && !no_save.empty();
        if (lacks)
            told = trf("Starting {0} without its save from RomM: {1}",
                       {title->name, orion::reason(no_save)});
        show_note(starts && !lacks, std::move(told), kStartNote);
        feedback.play(starts ? audio::Cue::launch : audio::Cue::error);
        // A game's case opens and its disc or cartridge goes into its
        // machine while the console gets it ready (a PC shows it too, for
        // the pictures; there nothing starts).
        if ((starts || !sys::on_console()) && !context_.settings.reduced_motion &&
            prefs_.launch_animation &&
            (!library::look_system(*title).empty() || title->category == library::Category::game))
        {
            start_launch_scene(*title);
            if (starts)
            {
                launch_exit_ = launch_scene_.length();
                launch_scene_.hold(true);
            }
        }
        if (lacks) // time to read it
            launch_exit_ = std::max(launch_exit_, 2.7f);
    }

    // More, Open case: the launch scene's case opens and stays open, its
    // disc or cartridge in it, until Back; nothing is started.
    void open_case(const std::string &id, app::Feedback &feedback)
    {
        const Title *title = find_title(id);
        if (title == nullptr || launch_scene_.running())
            return;
        start_launch_scene(*title, true);
        feedback.play(audio::Cue::toggle);
    }

    void start_launch_scene(const Title &title, bool look = false)
    {
        launch_scene_id_ = title.id;
        launch_scene_item_ = card_of(title, -1);
        orion::LaunchGame game;
        game.shape = library::case_shape(title);
        game.medium = medium_art_of(title, launch_scene_item_);
        const std::string &system = library::look_system(title);
        const bool ps4 = title.platform == library::Platform::ps4 && system.empty();
        game.machine =
            orion::machine_picture(ps4 ? std::string_view("ps4") : orion::machine_of(system));
        if (look)
            launch_scene_.open(game, context_.settings.reduced_motion);
        else
        {
            launch_scene_.begin(game);
            // Its machine's picture is read only now, and let go after the
            // scene: one takes as much memory as a wallpaper.
            if (game.machine != nullptr)
                context_.machine_wanted = game.machine->key;
        }
        launch_scene_.come_from(case_on_page(title.id));
        // The picture of its own disc or cartridge, where one is here; else,
        // for a console title's disc, the picture the home screen shows
        // behind it, to be printed on it. Never its cover: that is the front
        // of the case it lies in. The app reads the file now, and the scene
        // takes it when it is there (follow_scene). A picture that is not
        // here is asked for (follow_medium).
        context_.disc_wanted = medium_here(title);
        launch_print_ = context_.disc_wanted.empty();
        if (launch_print_)
            context_.disc_wanted = own_picture(title);
        follow_scene();
    }

    // The case a title has on the page now, for the scene to take it from
    // there: the one in focus in Cases view, or beside the full screen view's
    // row.
    std::optional<orion::LaunchScene::Stand> case_on_page(const std::string &id) const
    {
        if (one_row())
            return id == full_.case_id() ? case_in_full() : std::nullopt;
        if (view() != View::cases || grid_.count() == 0 || grid_focused().id != id)
            return std::nullopt;
        const Rect front = cases_.picture_rect();
        return orion::LaunchScene::Stand{front, prefs_.cases_3d ? turn_on_shelf(front, id) : 0.0f};
    }

    std::optional<orion::LaunchScene::Stand> case_in_full() const
    {
        const std::optional<orion::FullScreen::CaseStand> stand = full_.case_stand();
        const auto index = static_cast<std::size_t>(full_case_.tag);
        // Its card outlives the tab it was on, not the list it was made from.
        if (!stand || index >= titles().size() || titles()[index].id != full_.case_id())
            return std::nullopt;
        return orion::LaunchScene::Stand{case_place(full_case_, stand->room, 0.0f),
                                         prefs_.cases_3d ? stand->turn + turned(full_.case_id())
                                                         : 0.0f};
    }

    // Whether the launch scene has this title's case: the page has none then,
    // not even one that was still on its way in.
    bool in_scene(const std::string &id) const
    {
        return launch_scene_.running() && launch_scene_id_ == id;
    }

    // A title's disc or cartridge as it is drawn while there is no picture
    // of it: in the colours of its case, with its name.
    orion::MediumArt medium_art_of(const Title &title, const ui::CardItem &item) const
    {
        orion::MediumArt art;
        const std::string &system = library::look_system(title);
        art.shape = library::medium_shape_of(system);
        const auto [top, bottom] = spine_ink(title, item);
        art.top = top;
        art.bottom = bottom;
        art.name = title.name;
        const CaseBand band = case_band_own(title);
        if (!system.empty())
            art.mark = orion::medium_mark(system);
        else if (band.console) // homebrew was never pressed for one
            art.mark = band.label;
        return art;
    }

    // The open case's pictures as they are loaded now: its cover, sharper
    // once that is decoded, and what is on its disc or cartridge. The title
    // is found by its ID: the library can be read again while a case is
    // open, or the title be gone from it.
    void follow_scene()
    {
        if (!launch_scene_.running())
        {
            context_.disc_wanted.clear();
            context_.machine_wanted.clear();
            return;
        }
        ui::CardItem &item = launch_scene_item_;
        const Title *title = find_title(launch_scene_id_);
        item.texture = title != nullptr ? title->texture : 0u;
        if (title == nullptr)
            launch_scene_.set_cover(0u, gfx::kFullUv, 1.0f);
        else
        {
            if (title->icon_width > 0 && title->icon_height > 0)
                item.image_aspect =
                    static_cast<float>(title->icon_width) / static_cast<float>(title->icon_height);
            const Cover cover = cover_of(item, *title);
            launch_scene_.set_cover(cover.texture, cover.uv, cover.aspect);
        }
        const library::Library &library = context_.library;
        std::uint32_t read =
            !context_.disc_wanted.empty() && library.disc_file == context_.disc_wanted
                ? library.disc_texture
                : 0u;
        const float aspect =
            read != 0 && library.disc_height > 0
                ? static_cast<float>(library.disc_width) / static_cast<float>(library.disc_height)
                : 1.0f;
        // One of something else (a shop's card, a cassette for a disk drive):
        // the disc or the disk is drawn, as it is without a picture.
        if (read != 0 && !launch_print_ && title != nullptr &&
            !launch_scene_.takes(aspect, library.disc_round))
        {
            launch_print_ = true;
            context_.disc_wanted = own_picture(*title);
            read = 0;
        }
        launch_scene_.set_picture(launch_print_ ? 0u : read, aspect, Color::rgb(library.disc_edge));
        launch_scene_.set_print(launch_print_ ? read : 0u, aspect);
        const bool machine = library.machine == context_.machine_wanted;
        launch_scene_.set_machine(machine ? library.machine_texture : 0u,
                                  machine ? library.machine_lid_texture : 0u);
    }

    // Hands a request to the launch helper, and with it what the helper's
    // own sentences read as in the language in use: it goes into
    // <state_dir>/launch-request.txt and the helper to the console's ELF
    // loader. Empty when that is under way (follow_helper sees how it goes),
    // else why it cannot be.
    std::string send_helper(orion::HandOver::Load load)
    {
        if (data_missing_)
            return tr("ORION cannot reach /data (see ShadowMountPlus)");
        if (context_.library.state_dir.empty())
            return tr("could not write the launch request");
        load.request += orion::helper_words();
        hand_over(std::move(load));
        return "";
    }
    std::string send_helper(std::string request)
    {
        orion::HandOver::Load load;
        load.request = std::move(request);
        return send_helper(std::move(load));
    }
    void hand_over(orion::HandOver::Load load)
    {
        load.state_dir = context_.library.state_dir;
        load.app_dir = context_.library.app_dir;
        load.helper = own_file(kLauncherPath);
        helper_.forget();
        hand_over_.begin(std::move(load));
    }

    // Why the helper was not sent; empty where it was.
    std::string why_not_sent(const orion::HandOver::Outcome &done) const
    {
        using Is = orion::HandOver::Is;
        switch (done.is)
        {
        case Is::sent:
            return "";
        case Is::no_state:
            return tr("its last save state could not be made ready");
        case Is::no_file:
            return trf("could not write {0}", {done.file});
        case Is::no_request:
            return tr("could not write the launch request");
        case Is::no_helper:
            return trf("the launch helper is missing ({0})", {own_file(kLauncherPath)});
        case Is::no_loader:
            break;
        }
        if (done.error == sys::kLaunchUnsupported)
            return tr("not on a console");
        return trf("the ELF loader did not answer (errno {0})", {std::to_string(done.error)});
    }

    // The helper is on its way: ORION closes in this many seconds, as soon as
    // that runs. Where it does not, ORION stays, and `failed` makes the note of
    // it from the reason. A start's line in the log tells whose it is.
    void close_for_helper(float seconds, std::function<std::string(const std::string &why)> failed,
                          std::string started = {})
    {
        launch_exit_ = seconds;
        launch_pending_ = kLaunchPending;
        no_helper_ = std::move(failed);
        started_ = std::move(started);
    }

    void follow_helper(float dt, app::Feedback &feedback)
    {
        using State = orion::HelperWatch::State;
        if (std::optional<orion::HandOver::Outcome> done = hand_over_.take())
        {
            const std::string why = why_not_sent(*done);
            if (why.empty())
                helper_.expect(std::move(done->before));
            if (no_helper_ && !started_.empty())
                log_start(started_ + (why.empty()
                                          ? "sent the helper to " + net::own_address_text() + ":" +
                                                std::to_string(kLoaderPort) + "; closing ORION"
                                          : "not launched: " + why));
            if (no_helper_ && !why.empty())
            {
                stay_open(why, feedback);
                return;
            }
        }
        // What it leaves the helper is still being written, or the loader is busy.
        const bool handing = hand_over_.under_way();
        if (handing && no_helper_)
            launch_pending_ = kLaunchPending;
        helper_.update(dt);
        const State state = handing ? State::waiting : helper_.state();
        if (!no_helper_)
        {
            // Nothing waits for this one: it was asked about the drives. What it
            // says of the firmware holds for all that the player will start.
            if (state == State::refused && !std::exchange(firmware_told_, true))
                show_news(false, trf("This version of ORION does not support firmware {0} yet: "
                                     "it cannot start anything. Look for a newer one",
                                     {helper_.firmware()}));
            if (state != State::waiting)
                helper_.forget();
            return;
        }
        launch_exit_ = std::max(0.0f, launch_exit_ - dt);
        if (state == State::refused || state == State::silent)
            never_ran(feedback);
        else if (launch_exit_ > 0.0f)
            return;
        else if (state == State::waiting)
            launch_shown_ = std::max(launch_shown_, 0.5f); // still what ORION is doing
        else
        {
            no_helper_ = nullptr;
            launch_scene_.hold(false);
            context_.exit_requested = true;
        }
    }

    // The helper never ran. The request goes: one that is only late finds nothing
    // to do.
    void never_ran(app::Feedback &feedback)
    {
        const bool refused = helper_.state() == orion::HelperWatch::State::refused;
        const std::string why =
            refused ? trf("this version of ORION does not support firmware {0} yet",
                          {helper_.firmware()})
                    : tr("the launch helper did not run (restart the console and jailbreak it "
                         "again)");
        log_start(refused ? "the helper does not know firmware " + helper_.firmware() +
                                ": ORION stays open"
                          : "no sign of the helper: ORION stays open");
        std::remove((context_.library.state_dir + "/launch-request.txt").c_str());
        firmware_told_ |= refused;
        stay_open(why, feedback);
    }

    // Nothing is started, removed or installed: ORION says why, and the player
    // goes on where they were.
    void stay_open(const std::string &why, app::Feedback &feedback)
    {
        show_note(false, std::exchange(no_helper_, nullptr)(why), kStartNote);
        feedback.play(audio::Cue::error);
        helper_.forget();
        launch_exit_ = launch_pending_ = 0.0f;
        launch_scene_.give_up();
    }

    // What the box art downloader needs for one game: where it goes, and
    // what it is found by (its file, its name, its GameTDB ID). anew: asked
    // for by the player, who gets every picture of it once more, the one of
    // its disc or cartridge too.
    orion::ArtJob art_job(const Title &title, bool anew = false) const
    {
        orion::ArtJob job;
        job.id = title.id;
        job.system = title.system;
        job.rom_file = library::art_file_name(title);
        job.name = title.name;
        job.serial = library::cover_id(title);
        if (wants_full_cover(title, anew))
            job.full_target = full_file(title);
        if (anew && wants_medium(title))
            job.medium_target = medium_file(title);
        // A console title has no file: the art server finds it by its name.
        if (!title.is_rom())
        {
            job.console = true;
            job.system = title.platform == library::Platform::ps4 ? "ps4" : "ps5";
            job.front_file = title.icon;
            job.full_only = true; // its box art is the home screen's
            return job;
        }
        job.target = art_folder_ + "/" + art_name(title);
        job.front_file = title.icon.empty() ? job.target : title.icon;
        if (!title.remote_cover.empty())
        {
            job.first_url = title.remote_cover;
            job.first_headers =
                orion::romm_headers_for(romm_base(), romm_token(), title.remote_cover);
        }
        return job;
    }

    // Where a game's pictures are kept in the box art folder and in its
    // folders of full covers and of discs: <system>/<name>.png, a console
    // title's by its title ID.
    static std::string art_name(const Title &title)
    {
        return title.is_rom() ? title.system + "/" + library::art_stem(title.rom) + ".png"
                              : std::string(library::kConsoleFullCovers) + "/" + title.id + ".png";
    }
    std::string full_file(const Title &title) const
    {
        return art_folder_ + "/full/" + art_name(title);
    }
    std::string medium_file(const Title &title) const
    {
        return art_folder_ + "/disc/" + art_name(title);
    }

    // The picture of its disc or cartridge that is here: ORION's own, else
    // the one ES-DE's scraper saved. Empty for none.
    std::string medium_here(const Title &title) const
    {
        if (!title.made_for.empty())
            return ""; // what is kept for it is a PS5 disc
        if (std::string own = medium_file(title); game_file_here(own))
            return own;
        const library::EmulatorApp *retroarch = context_.library.emulator.app("retroarch");
        if (!title.is_rom() || retroarch == nullptr)
            return "";
        for (std::string &file : library::esde_media(retroarch->root, title, "physicalmedia"))
        {
            if (game_file_here(file))
                return std::move(file);
        }
        return "";
    }

    // A game whose disc or cartridge has a picture to download: from the art
    // server by its name, or from GameTDB by an ID it has. Homebrew was never
    // sold on one.
    bool wants_medium(const Title &title) const
    {
        if (!title.made_for.empty())
            return false;
        if (!title.is_rom())
            return !art_server_.empty() && library::shelf_of(title) == library::Shelf::games &&
                   title.platform != library::Platform::unknown;
        return !art_server_.empty() || (!library::gametdb_medium_platform(title.system).empty() &&
                                        !library::cover_id(title).empty());
    }

    // A game whose case could have its full cover downloaded: shown as a 3D
    // case, none yet, and a source that keeps them by an ID it has (GameTDB,
    // XboxUnity's sleeves). anew: also one ORION downloaded before, not the
    // player's own.
    bool wants_full_cover(const Title &title, bool anew = false) const
    {
        if (!prefs_.cases_3d || !prefs_.case_backs || !title.made_for.empty() ||
            (!title.full_cover.empty() && !(anew && title.full_cover == full_file(title))))
            return false;
        // With an art server (orion::art_server_address) every keep case
        // can be asked for, by the game's name: a PS4 or PS5 game's, and
        // those of the systems no free source keeps (the PSP's).
        const bool server = !art_server_.empty();
        // Homebrew and tools were never sold in a case: only what stands on
        // the Games shelf is asked for.
        if (!title.is_rom())
            return server && library::shelf_of(title) == library::Shelf::games &&
                   title.platform != library::Platform::unknown;
        const bool has_id = !library::cover_id(title).empty();
        const library::CaseKind kind = library::case_shape(title).kind;
        // A jewel case: its back and spine, the booklet stays the box art.
        // A game whose file says no ID (a .chd) is known to the server by
        // its name. What is kept is the jewel cases', not the long boxes'.
        if (title.system == "Sony - PlayStation")
            return kind == library::CaseKind::jewel && (has_id || server);
        if (kind != library::CaseKind::keep_case)
            return false;
        const std::string platform = library::gametdb_full_platform(title.system);
        return server || (!platform.empty() && (has_id || platform == "switch")) ||
               ((title.system == "Microsoft - Xbox 360" ||
                 title.system == "Sony - PlayStation 2") &&
                has_id);
    }

    // Games for an emulator that have no box art yet. Without retry, games a
    // run already found nothing for are left alone for a while
    // (orion/tried_list.hpp). Then the full covers wanted for games that have
    // their box art (3D cases).
    std::vector<orion::ArtJob> art_jobs(bool retry) const
    {
        const std::string &state = context_.library.state_dir;
        std::vector<orion::ArtJob> jobs;
        if (state.empty())
            return jobs;
        std::unordered_set<std::string> tried;
        if (!retry)
            tried = read_tried("tried.txt");
        // The tab in view first, then the rest: one run takes every game.
        std::vector<int> order(view_.begin(), view_.end());
        std::unordered_set<int> seen(order.begin(), order.end());
        for (int i = 0; i < static_cast<int>(titles().size()); ++i)
        {
            if (seen.insert(i).second)
                order.push_back(i);
        }
        for (const int index : order)
        {
            const Title &title = titles()[static_cast<std::size_t>(index)];
            // A server's game (RomM) is not on the console: its cover comes
            // when it is about to be seen (want_icons), not with the rest.
            if (!title.is_rom() || !title.icon.empty() || !title.remote.empty() ||
                !prefs_.system_enabled(library::shelf_system(title.system)) ||
                tried.count(title.id) != 0 || (!retry && art_asked_.count(title.id) != 0))
                continue;
            jobs.push_back(art_job(title));
        }
        // What a game with box art still lacks: its case's full cover. The
        // picture of its disc or cartridge comes when it is looked at
        // (follow_medium): nobody opens the cases of a whole library.
        const std::unordered_set<std::string> tried_full = read_tried("tried-full.txt");
        for (const int index : order)
        {
            const Title &title = titles()[static_cast<std::size_t>(index)];
            // Whether it wants one comes last: that may read its ID from the
            // game itself, a disc on a USB drive.
            if (title.icon.empty() || !title.remote.empty() || full_asked_.count(title.id) != 0 ||
                tried_full.count(title.id) != 0 || !wants_full_cover(title))
                continue;
            orion::ArtJob job = art_job(title);
            job.full_only = true;
            // A full cover downloaded before but not matched to its game yet
            // (games just found, the library not gone over again): the file
            // decides, or every launch would fetch it again.
            if (!game_file_here(job.full_target))
                jobs.push_back(std::move(job));
        }
        return jobs;
    }

    std::unordered_set<std::string> read_tried(const char *list) const
    {
        return orion::read_tried(context_.library.state_dir + "/art/" + list, std::time(nullptr));
    }

    // The picture of the disc or cartridge of the game being looked at, for
    // its opened case: asked for as the case opens, and before, once the
    // focus has rested on the game a moment, so that it is here by the time
    // the game is started. One game at a time, each once while ORION runs.
    void follow_medium(float dt)
    {
        constexpr float kRest = 1.0f; // seconds on a cover before it is asked for
        const bool scene = launch_scene_.running();
        for (const orion::ArtFound &found : medium_art_.take_found())
        {
            if (scene && found.id == launch_scene_id_)
            {
                context_.disc_wanted = found.path;
                launch_print_ = false;
            }
        }
        if (medium_art_.take_finished())
        {
            remember_tried(medium_art_.take_missing_medium(), "tried-disc.txt");
            if (medium_art_.progress().over)
                art_was_refused();
        }
        static const std::string kNone;
        const bool ahead = prefs_.launch_animation && has_title() && typing_ == Typing::none;
        const std::string &looked_at = scene ? launch_scene_id_ : ahead ? focused().id : kNone;
        if (looked_at != medium_id_)
        {
            medium_id_ = looked_at;
            medium_rest_ = 0.0f;
        }
        medium_rest_ += dt;
        if (looked_at.empty() || (!scene && medium_rest_ < kRest) || !prefs_.auto_art ||
            !sys::on_console() || context_.library.state_dir.empty() || medium_art_.running() ||
            !art_can_be_kept() || !medium_asked_.insert(looked_at).second)
            return;
        const Title *title = find_title(looked_at);
        if (title == nullptr || !wants_medium(*title) || !medium_here(*title).empty() ||
            read_tried("tried-disc.txt").count(title->id) != 0)
            return;
        orion::ArtJob job = art_job(*title);
        job.full_target.clear();
        job.medium_target = medium_file(*title);
        job.full_only = true;
        medium_art_.set_art_server(art_server_);
        medium_art_.set_folder(art_folder_);
        medium_art_.start({std::move(job)}, "");
    }

    // Box art is looked for on a thread of its own (orion/art_fetcher.hpp).
    // False while it is at it, or while nothing could be kept.
    bool run_art(std::vector<orion::ArtJob> jobs)
    {
        if (art_.running() || !art_can_be_kept())
            return false;
        arm_grid();
        art_.set_art_server(art_server_);
        art_.set_folder(art_folder_);
        art_whole_ = false;
        return art_.start(std::move(jobs), context_.library.state_dir + "/art.txt");
    }

    // Stops a run over the whole library, to start again later from the games
    // still without a picture. The few asked for one game, or for the ones in
    // view, are not asked for twice: they come to their end.
    bool pause_art()
    {
        if (!art_whole_ || !art_.running())
            return false;
        art_.stop();
        art_asked_.clear();
        full_asked_.clear();
        return true;
    }

    // Nothing is asked of the internet that could not be kept: while the drive
    // box art is on is not plugged in, or its last round to another folder is
    // on; and nothing more by itself once its folder took no picture.
    bool art_can_be_kept() const
    {
        return art_drive_here_ && !art_refused_ && !art_move_.last_round();
    }
    // A picture could not be kept (ArtFetcher::Progress::over).
    void art_was_refused()
    {
        find_art_folder();
        art_refused_ = art_drive_here_; // else it goes on with its drive
    }
    // Asked for by hand: the drive may be back by now, or have room.
    void try_art_folder_again()
    {
        art_refused_ = false;
        find_art_folder();
    }
    static std::string no_art_drive()
    {
        return trf("Could not get box art: {0}", {orion::reason("the drive is not plugged in")});
    }

    // Every game without its box art is looked for. True while that is done, or
    // when it will be in a moment.
    bool start_art(bool manual)
    {
        if (art_.running())
            return true;
        if (manual)
            try_art_folder_again();
        if (!art_drive_here_ || art_unread_ || art_move_.last_round())
        {
            art_waits_ = true;
            art_manual_ = manual;
            if (art_drive_here_)
                return true;
            say_art(no_art_drive);
            if (manual)
                show_note(false, no_art_drive());
            return false;
        }
        if (art_refused_)
            return false;
        std::vector<orion::ArtJob> jobs = art_jobs(manual);
        const std::size_t count = jobs.size();
        if (count == 0)
        {
            if (manual)
                show_note(true, tr("Every game already has its box art"));
            return false;
        }
        // A run by itself takes each game once while ORION runs.
        for (const orion::ArtJob &job : jobs)
        {
            if (job.full_only)
                full_asked_.insert(job.id);
            else if (!manual)
                art_asked_.insert(job.id);
        }
        sys::art_trace(("starting the art thread for " + std::to_string(count) + " games").c_str());
        if (!run_art(std::move(jobs)))
            return false;
        art_whole_ = true;
        sys::art_trace("art thread started");
        art_manual_ = manual;
        say_art(
            [count = static_cast<long long>(count)]() {
                return trf("Looking for box art for {0}…",
                           {i18n::plural(count, "{0} game", "{0} games")});
            });
        if (manual)
            show_doing(art_status_.text());
        return true;
    }

    // What Settings says under Find box art now.
    void say_art(orion::KeptLine::Words words)
    {
        art_status_.say(std::move(words));
        settings_.set_art_status(art_status_.text());
    }

    // Games' box art is uploaded only once it is about to be seen
    // (library/icon.hpp): the rows around the focus, a little ahead of a
    // held direction. Each picture is asked for once.
    void want_icons()
    {
        // The app let covers go to make room for others (library::Pictures):
        // each is asked for again when it is back in view.
        if (covers_let_go_ != context_.library.covers_let_go)
        {
            covers_let_go_ = context_.library.covers_let_go;
            wanted_icons_.clear();
        }
        const int focus = focus_index();
        // In rows of the grid's own width where tall covers make it wider:
        // counted in the usual width, the first cover of the row above was
        // left out with the focus at the end of some rows.
        const orion::Cells near = orion::cells_near(focus, std::max(kColumns, grid_.style.columns),
                                                    static_cast<int>(view_.size()), 2, 5);
        bool asked = false;
        std::vector<const Title *> unseen;
        // The games in this range are the ones in view: the app keeps their
        // covers whatever else it lets go.
        context_.covers_in_view.clear();
        const auto want = [&](int index)
        {
            const Title &title = titles()[static_cast<std::size_t>(index)];
            if (title.is_rom())
                context_.covers_in_view.push_back(index);
            // A server game in view with no picture: its cover is fetched now.
            if (title.is_rom() && title.icon.empty() && !title.remote.empty() && prefs_.auto_art &&
                !art_.running() && art_can_be_kept() && !art_unread_ &&
                romm_art_asked_.insert(title.id).second)
                unseen.push_back(&title);
            if (!title.is_rom() || title.texture != 0 || title.icon.empty())
                return;
            std::string &wanted = wanted_icons_[title.id];
            if (wanted == title.icon)
                return;
            wanted = title.icon;
            context_.wanted_icons.push_back(title.id);
            asked = true;
        };
        for (int i = near.first; i < near.last; ++i)
            want(view_[static_cast<std::size_t>(i)]);
        // The Continue playing row is in view whenever it shows.
        if (continue_shown())
        {
            for (int index : continue_view_)
                want(index);
        }
        if (asked)
            art_sweep_ = std::max(art_sweep_, 2);
        if (!unseen.empty() && sys::on_console())
            start_remote_art(unseen);
    }

    // The covers of games on a server (RomM) that came into view. Every
    // cover first, that is what is looked at; then their cases' full covers.
    void start_remote_art(const std::vector<const Title *> &games)
    {
        const std::unordered_set<std::string> tried = read_tried("tried.txt");
        const std::unordered_set<std::string> tried_full = read_tried("tried-full.txt");
        std::vector<orion::ArtJob> jobs;
        std::vector<orion::ArtJob> backs;
        for (const Title *title : games)
        {
            if (tried.count(title->id) != 0)
                continue;
            orion::ArtJob job = art_job(*title);
            if (!job.full_target.empty() && tried_full.count(title->id) == 0)
            {
                backs.push_back(job);
                backs.back().full_only = true;
            }
            job.full_target.clear();
            jobs.push_back(std::move(job));
        }
        if (jobs.empty())
            return;
        std::move(backs.begin(), backs.end(), std::back_inserter(jobs));
        run_art(std::move(jobs));
    }

    // Pictures found reach the shell, which uploads them; the covers pick the
    // textures up a frame later. A finished run is reported once.
    void poll_art()
    {
        std::vector<orion::ArtFound> found = art_.take_found();
        for (orion::ArtFound &picture : found)
        {
            if (picture.kind == orion::ArtKind::full)
                context_.new_full_covers.emplace_back(std::move(picture.id),
                                                      std::move(picture.path));
            else if (picture.kind == orion::ArtKind::front)
                new_icon(picture.id, picture.path);
        }
        if (!found.empty())
            art_sweep_ = 2;
        if (art_sweep_ > 0)
        {
            --art_sweep_;
            if (art_sweep_ == 0)
                refresh_covers();
        }
        // A picture loaded again (a newer copy of a home-screen icon) is a
        // new texture, and the old one's number goes to whatever loads next,
        // often a game's: a cover holding the old number showed that game's
        // picture until the tab was built again. Covers follow their titles.
        if (covers_stale())
            refresh_covers();
        if (art_.running())
        {
            remember_missing_art();
            // A run for case backs alone asks no box art: nothing to count.
            if (const orion::ArtFetcher::Progress now = art_.progress(); now.total > 0)
                say_art([found = std::to_string(now.found), total = std::to_string(now.total)]()
                        { return trf("Found {0} of {1} so far…", {found, total}); });
        }
        if (!art_.take_finished())
            return;
        const std::string asked = std::exchange(art_for_, {});
        orion::ArtFetcher::Progress done = art_.progress();
        remember_missing_art();
        if (done.over)
        {
            // The games it did not come to are the next run's.
            art_asked_.clear();
            full_asked_.clear();
            art_was_refused();
            if (!art_drive_here_)
            {
                done.error = "the drive is not plugged in";
                art_waits_ = art_waits_ || art_whole_; // it goes on with the drive
            }
        }
        // Only case backs and disc pictures were asked: no box art to report.
        else if (done.total == 0 && done.failed == 0)
        {
            say_art([]() { return tr("Every game already has its box art"); });
            return;
        }
        const auto summary = [done]()
        {
            std::string text =
                trf("Found {0} of {1}", {std::to_string(done.found), std::to_string(done.total)});
            if (done.missing > 0)
                text += trf(", none for {0}", {std::to_string(done.missing)});
            if (done.failed > 0)
                text += trf(", {0} failed ({1})",
                            {std::to_string(done.failed), orion::reason(done.error)});
            return text;
        };
        const auto fault = [done]()
        { return trf("Could not get box art: {0}", {orion::reason(done.error)}); };
        // One for case backs alone counts no games.
        const bool counted = done.total > 0;
        say_art([summary, fault, counted]()
                { return counted ? trf("Last run: {0}", {summary()}) : fault(); });
        remember([summary, fault, counted]()
                 { return counted ? trf("Box art: {0}", {summary()}) : fault(); },
                 !done.over && (done.found > 0 || done.failed == 0));
        const Title *title = find_title(asked);
        if (done.over || (done.found == 0 && done.failed > 0))
            show_news(false, fault(), audio::Cue::error);
        // It has come, and the tile looks as before.
        else if (done.found > 0 && title != nullptr && !title->own_icon.empty())
            show_news(true,
                      trf("Found box art for {0}; your picture stays until you choose “Use its "
                          "own picture”",
                          {title->name}),
                      audio::Cue::saved);
        else if (art_manual_ || done.found > 0)
            show_news(true,
                      i18n::plural(done.found, "Found box art for {0} game",
                                   "Found box art for {0} games"),
                      done.found > 0 ? audio::Cue::saved : audio::Cue::error);
    }

    // The games the run has asked every place about in vain.
    void remember_missing_art()
    {
        remember_tried(art_.take_missing(), "tried.txt");
        remember_tried(art_.take_missing_full(), "tried-full.txt");
        remember_tried(art_.take_missing_medium(), "tried-disc.txt");
    }

    void remember_tried(const std::vector<std::string> &ids, const char *list) const
    {
        const std::string &state = context_.library.state_dir;
        if (ids.empty() || state.empty() || !orion::make_directories(state + "/art"))
            return;
        orion::add_tried(state + "/art/" + list, ids, std::time(nullptr));
    }

    // Where box art is: asked of the drives here, and kept for all that is
    // looked for in it, a file for every game.
    void find_art_folder()
    {
        const std::string &state = context_.library.state_dir;
        const std::string &drives = context_.library.drives_root;
        art_home_ = orion::art_dir_in_use(prefs_, state, drives);
        art_folder_ = orion::art_folder(prefs_, state, drives);
        const bool was_here = art_drive_here_;
        art_drive_here_ = drives_there_.has(art_folder_, drives);
        if (art_drive_here_ && !was_here)
        {
            // The covers on it are looked for before any is downloaded. What was
            // asked for as it went was lost.
            context_.rescan_requested = art_unread_ = true;
            art_refused_ = false;
            romm_art_asked_.clear();
            medium_asked_.clear();
        }
        // The one it was to go to was not there, and is now: it goes on. What is
        // on that one is noticed too, to know later that it was pulled out.
        const std::string chosen = chosen_art_folder();
        drives_there_.has(chosen, drives);
        art_move_waits_ = art_move_waits_ && !orion::drive_there(chosen, drives);
    }

    // The drive box art is on, comes from or goes to is not plugged in: it is
    // looked for now and then, for nothing tells ORION of a drive.
    void follow_art_drive(float dt)
    {
        art_unread_ = art_unread_ && (context_.rescan_requested || context_.rescan_running);
        const bool rest_is_away = prefs_.art_from && *prefs_.art_from != art_home_;
        if (art_drive_here_ && !art_move_waits_ && !rest_is_away)
            return;
        art_look_ += dt;
        if (art_look_ < 3.0f)
            return;
        art_look_ = 0.0f;
        find_art_folder();
    }

    // And where the player wants it to be.
    std::string chosen_art_folder() const
    {
        return orion::chosen_art_folder(prefs_, context_.library.state_dir,
                                        context_.library.drives_root);
    }

    // A new box art folder. The one before stays in use until what is in it
    // has come along (follow_art_move).
    void art_folder_changed()
    {
        art_move_failed_ = art_move_waits_ = art_refused_ = art_slot_asked_ = false;
        art_chosen_ = true;
        say_art_move({});
        prefs_.art_from.reset();
        if (prefs_.art_dir == art_home_)
            art_move_.give_up();
        else
        {
            prefs_.art_from = art_home_;
            art_move_.ask(1.5f); // a place passed by on the way to another gets nothing
        }
        find_art_folder();
        save_prefs();
        if (settings_.is_open())
            settings_.refresh(look_, prefs_);
        show_note(true, trf("Box art folder: {0}", {chosen_art_folder()}));
    }

    // What Settings says under Box art folder.
    void say_art_move(orion::KeptLine::Words words)
    {
        art_move_status_.say(std::move(words));
        settings_.set_art_move(art_move_status_.text());
    }

    // Box art comes along to its new folder (orion/art_move.hpp).
    void follow_art_move(float dt)
    {
        if (art_move_.last_round() && pause_art())
            art_waits_ = true;
        if (art_move_.due(dt, art_.running() || medium_art_.running()))
            start_art_move();
        if (const std::optional<orion::ArtMove::Progress> now = art_move_.progress())
            settings_.set_art_move(orion::moving_art_text(now->done, now->total));
        if (const std::optional<orion::TreeCopy> done = art_move_.take())
            art_moved(*done);
        // ORION was closed over the rest of it: once the drive it is on is
        // there, and what ORION does as it opens is done.
        if (prefs_.art_from == art_home_ && !art_move_failed_ && !art_move_waits_ &&
            !art_move_.busy())
            art_move_.ask(5.0f);
        // The new folder has been gone over by then: it may hold more.
        if (art_waits_ && art_drive_here_ && !art_move_.busy() && !art_.running() &&
            !context_.rescan_requested && !context_.rescan_running)
        {
            art_waits_ = false;
            say_art({}); // why it waited, or how far it was
            if (art_manual_ || prefs_.auto_art)
                start_art(art_manual_);
        }
    }

    // It is to set out now, if there is a drive where it is to go: a slot with
    // none may well take files, and what is in it is gone when the console is
    // switched off. A drive with nothing on it looks the same. The launch helper
    // tells them apart: it is asked for each choice, and waited for.
    void start_art_move()
    {
        find_art_folder(); // a drive may be at another slot by now, or at none
        if (prefs_.art_from != art_home_)
        {
            art_move_.give_up();
            art_moved({false, 0, 0, ""});
            return;
        }
        const std::string &drives = context_.library.drives_root;
        const std::string chosen = chosen_art_folder();
        if (!orion::drive_there(chosen, drives))
        {
            if (!std::exchange(art_slot_asked_, true))
                ask_drive_space();
            if (drive_space_asked_ >= 0.0f)
            {
                art_move_.ask(0.5f);
                return;
            }
        }
        if (drives_there_.has(chosen, drives))
        {
            art_move_.start(art_folder_, chosen);
            return;
        }
        // As ORION opens nobody is told of it once more: nothing has changed.
        art_move_.give_up();
        art_move_waits_ = true;
        art_stopped(
            [in_use = art_folder_]()
            {
                return trf("Box art stays in {0}: {1}",
                           {in_use, orion::reason("the drive is not plugged in")});
            },
            art_chosen_);
    }

    // It is not where it was to go, or not all of it: under its row in Settings,
    // and told.
    void art_stopped(const orion::KeptLine::Words &words, bool told)
    {
        say_art_move(words);
        if (told)
        {
            remember(words, false);
            show_news(false, words(), audio::Cue::error);
        }
        if (settings_.is_open())
            settings_.refresh(look_, prefs_);
    }

    void art_moved(const orion::TreeCopy &done)
    {
        const std::string &state = context_.library.state_dir;
        const std::string &drives = context_.library.drives_root;
        const std::string chosen = chosen_art_folder();
        sys::log("[ORION] box art: %d pictures copied to %s, %d left behind; %s", done.copied,
                 chosen.c_str(), done.left, done.error.empty() ? "no fault" : done.error.c_str());
        find_art_folder();
        // The folder they came from is gone: with its drive, which brings the
        // rest along once it is back. Or it was deleted, or never there.
        const bool gone = !done.whole && prefs_.art_from != art_home_;
        const bool pulled_out =
            gone && prefs_.art_from &&
            !orion::drive_there(orion::art_dir_folder(*prefs_.art_from, state, drives), drives);
        const bool arrived = done.whole || (gone && !pulled_out);
        if (arrived)
        {
            prefs_.art_from.reset();
            find_art_folder();
            save_prefs();
        }
        if (arrived || pulled_out)
        {
            art_refused_ = false;
            context_.rescan_requested = true; // every picture is looked for there
            art_waits_ = pause_art() || art_waits_;
        }
        else
        {
            // Not tried again until its drive is there, or else until the
            // folder is chosen again or ORION opens.
            art_move_waits_ = !orion::drive_there(chosen, drives);
            art_move_failed_ = !art_move_waits_;
        }
        if (arrived && done.error.empty())
        {
            say_art_move({});
            if (done.copied > 0)
            {
                const auto words = [chosen]() { return trf("Box art copied to {0}", {chosen}); };
                remember(words, true);
                show_news(true, words(), audio::Cue::complete);
            }
        }
        else
        {
            const auto words =
                [arrived, pulled_out, chosen, in_use = art_folder_,
                 why = art_move_waits_ ? std::string("the drive is not plugged in") : done.error]()
            {
                if (pulled_out)
                    return tr("The rest of the box art comes along once its drive is plugged in "
                              "again");
                return arrived ? trf("Not all box art could be copied to {0}: {1}",
                                     {chosen, orion::reason(why)})
                               : trf("Box art stays in {0}: {1}", {in_use, orion::reason(why)});
            };
            art_stopped(words, true);
            return;
        }
        if (settings_.is_open())
            settings_.refresh(look_, prefs_);
    }

    // The covers on screen take the textures the shell has uploaded since.
    // Whether a cover shows a texture its title no longer has.
    bool covers_stale() const
    {
        const bool wide = wide_tab();
        for (int i = 0; i < grid_.count(); ++i)
        {
            const ui::CardItem &item = grid_.items()[static_cast<std::size_t>(i)];
            const Title &title = titles()[static_cast<std::size_t>(item.tag)];
            if (item.texture != title.texture &&
                !(wide && title.wide_texture != 0 && item.texture == title.wide_texture))
                return true;
        }
        for (std::size_t i = 0; i < continue_view_.size(); ++i)
        {
            const ui::CardItem &item = continue_.items()[i];
            if (item.texture != titles()[static_cast<std::size_t>(item.tag)].texture)
                return true;
        }
        return false;
    }

    void refresh_covers()
    {
        const bool wide = wide_tab();
        for (int i = 0; i < grid_.count(); ++i)
        {
            ui::CardItem &item = grid_.item(i);
            const Title &title = titles()[static_cast<std::size_t>(item.tag)];
            // A wide tab's covers keep their wide pictures (update_wide).
            if (item.texture == title.texture ||
                (wide && title.wide_texture != 0 && item.texture == title.wide_texture))
                continue;
            item.texture = title.texture;
            if (title.icon_width > 0 && title.icon_height > 0)
                item.image_aspect =
                    static_cast<float>(title.icon_width) / static_cast<float>(title.icon_height);
        }
        for (std::size_t i = 0; i < continue_view_.size(); ++i)
        {
            ui::CardItem &item = continue_.item(static_cast<int>(i));
            const Title &title = titles()[static_cast<std::size_t>(item.tag)];
            if (item.texture == title.texture)
                continue;
            item.texture = title.texture;
            if (title.icon_width > 0 && title.icon_height > 0)
                item.image_aspect =
                    static_cast<float>(title.icon_width) / static_cast<float>(title.icon_height);
        }
        const int columns = grid_.style.columns;
        apply_cover_shape();
        if (grid_.style.columns != columns)
            rebuild();
    }

    // The card above the hints, for a note that is not a launch.
    // Asks GitHub whether a newer ORION is out: by itself once a launch, a
    // few seconds in (the library first), or when Settings says Check now.
    static std::unique_ptr<orion::UpdateCheck> new_update_check()
    {
        return std::make_unique<orion::UpdateCheck>(
            [](const std::string &url, std::size_t limit, std::string *body, std::string *error)
            { return sys::http_get(url, limit, body, error); });
    }

    // The update log (orion/updates.hpp): every step, kept across starts.
    std::string update_log_path() const
    {
        const std::string &state = context_.library.state_dir;
        if (state.empty())
            return {};
        save::ensure_directory(state + "/update");
        return state + "/update/log.txt";
    }

    // What Settings says under Check now.
    void say_update(orion::KeptLine::Words words)
    {
        update_status_.say(std::move(words));
        settings_.set_update_status(update_status_.text());
        settings_.refresh(look_, prefs_);
    }

    void check_for_updates(bool asked)
    {
        const std::string version = context_.version;
        if (version.empty() || !sys::on_console())
            return say_update(
                [version]()
                {
                    return trf("ORION {0}: checking works on the console only",
                               {version.empty() ? tr("(no version)") : version});
                });
        const std::string log = update_log_path();
        if (updates_->state() == orion::UpdateCheck::State::checking)
        {
            const int waited = static_cast<int>(clock_ - check_started_);
            if (waited < 20)
                return say_update(
                    [version, waited]() {
                        return trf("ORION {0}: still checking ({1} s)",
                                   {version, std::to_string(waited)});
                    });
            // No answer in 20 s: the request hangs. Its thread cannot be
            // stopped; the check is left to it, and a new one starts.
            orion::update_log(log, "check: no answer after " + std::to_string(waited) +
                                       " s; starting a new one");
            hung_checks_.push_back(std::exchange(updates_, new_update_check()));
        }
        updates_->set_log(log);
        updates_->set_source(orion::update_source(context_.library.state_dir));
        if (!updates_->start(context_.version))
            return;
        check_started_ = clock_;
        manual_update_check_ = asked;
        say_update([version]() { return trf("ORION {0}: checking…", {version}); });
    }

    // The themes there are to browse, and what their page says with none.
    void show_shared_themes(orion::KeptLine::Words words)
    {
        shared_status_.say(std::move(words));
        settings_.set_shared_themes(catalogue_.themes(), shared_status_.text());
    }

    // The theme browser's answers (Settings, Appearance, Browse themes): the
    // list goes to its page; a theme that arrived is checked, kept beside the
    // player's own and worn at once, so the preview beside the panel shows it.
    void update_shared_themes(float dt)
    {
        if (catalogue_.take_finished())
        {
            switch (catalogue_.state())
            {
            case orion::ThemeCatalogue::State::listed:
                show_shared_themes([]() { return tr("No themes are shared yet"); });
                shared_failed_.clear();
                break;
            case orion::ThemeCatalogue::State::fetched:
                shared_texts_[catalogue_.file()] = catalogue_.text();
                break;
            case orion::ThemeCatalogue::State::failed:
                if (catalogue_.file().empty())
                    show_shared_themes(
                        [error = catalogue_.error()]()
                        { return trf("Could not reach GitHub: {0}", {orion::reason(error)}); });
                else
                {
                    shared_failed_.insert(catalogue_.file());
                    if (keep_file_ == catalogue_.file())
                        keep_file_.clear();
                    show_news(false, trf("Could not get the theme: {0}",
                                         {orion::reason(catalogue_.error())}));
                }
                break;
            default:
                break;
            }
            if (settings_.is_open())
                settings_.refresh(look_, prefs_);
        }
        // The one that was chosen is kept as soon as its file is here.
        if (!keep_file_.empty())
        {
            if (shared_texts_.count(keep_file_) != 0)
                keep_shared_theme(std::exchange(keep_file_, {}));
            else if (!catalogue_.busy() && !catalogue_.fetch(keep_file_))
                keep_file_.clear();
            return;
        }
        // The one in focus is tried on once the focus has rested on it; with
        // none in focus (the page was left, Settings closed) the look returns.
        const std::string wanted = settings_.focused_shared_theme();
        if (wanted != preview_wanted_)
        {
            preview_wanted_ = wanted;
            preview_wait_ = 0.25f;
        }
        else if (preview_wait_ > 0.0f)
            preview_wait_ -= dt;
        if (wanted == preview_file_ || (preview_wait_ > 0.0f && !wanted.empty()))
            return;
        if (wanted.empty())
            end_theme_preview();
        else if (shared_texts_.count(wanted) != 0)
            show_theme_preview(wanted);
        else if (shared_failed_.count(wanted) == 0 && !catalogue_.busy())
            catalogue_.fetch(wanted);
    }

    // The library wears a shared theme without keeping it: nothing is
    // written, and look_ is what it returns to.
    void show_theme_preview(const std::string &file)
    {
        end_theme_preview();
        preview_file_ = file; // tried once, whether it can be worn or not
        std::string id;
        std::string error;
        const orion::ThemeFile *theme =
            themes_.preview_theme(file, shared_texts_[file], &id, &error) ? themes_.find(id)
                                                                          : nullptr;
        if (theme == nullptr)
        {
            show_note(false, trf("Could not use that theme: {0}", {orion::reason(error)}));
            return;
        }
        preview_look_ = orion::look_of(*theme);
        previewing_theme_ = true;
        restyle();
    }

    void end_theme_preview()
    {
        preview_file_.clear();
        if (!std::exchange(previewing_theme_, false))
            return;
        themes_.end_preview();
        restyle();
    }

    // The player chose it: its file goes beside their own themes and it is
    // the look from now on.
    void keep_shared_theme(const std::string &file)
    {
        end_theme_preview();
        std::string id;
        std::string error;
        const orion::ThemeFile *theme =
            themes_.install_user_theme(file, shared_texts_[file], &id, &error) ? themes_.find(id)
                                                                               : nullptr;
        if (theme != nullptr)
        {
            settings_.leave_look(look_);
            look_ = orion::look_of(*theme);
            orion::save_look(context_.library.state_dir, look_);
            preview_file_ = file; // already what the library wears
            show_note(true, trf("Now wearing “{0}”", {theme->name}));
        }
        else
            show_note(false, trf("Could not use that theme: {0}", {orion::reason(error)}));
        restyle();
        if (settings_.is_open())
            settings_.refresh(look_, prefs_);
    }

    void update_updates()
    {
        if (!update_asked_ && prefs_.check_updates && after_start(4.0f))
        {
            update_asked_ = true;
            check_for_updates(false);
        }
        if (!updates_->take_finished())
            return;
        const std::string version = context_.version;
        const orion::Release latest = updates_->latest();
        switch (updates_->state())
        {
        case orion::UpdateCheck::State::available:
        {
            const auto [tried, why] = failed_update();
            const bool failed = !manual_update_check_ && tried == latest.version;
            const bool downloads = !failed && (prefs_.auto_update || manual_update_check_);
            say_update(
                [version, newest = latest.version, failed, why = why, downloads]()
                {
                    std::string text = trf("ORION {0}. ORION {1} is out", {version, newest});
                    if (failed)
                        text += trf(". It could not be installed ({0}): Check now tries again",
                                    {orion::reason(why)});
                    else if (downloads)
                        text += tr(": downloading it…");
                    return text;
                });
            if (failed)
                orion::update_log(update_log_path(),
                                  "orion: " + latest.version + " failed before; not by itself");
            else if (downloads)
            {
                orion::update_log(update_log_path(), "orion: downloading " + latest.version);
                download_update(latest);
            }
            else
                show_news(true,
                          trf("ORION {0} is out: Settings, About, Check now", {latest.version}));
            break;
        }
        case orion::UpdateCheck::State::up_to_date:
            say_update([version]() { return trf("ORION {0} is the newest", {version}); });
            if (manual_update_check_)
                show_news(true, update_status_.text());
            break;
        default:
            say_update(
                [version, error = updates_->error()]() {
                    return trf("ORION {0}. Could not check: {1}", {version, orion::reason(error)});
                });
            if (manual_update_check_)
                show_news(false, trf("Could not check for updates: {0}",
                                     {orion::reason(updates_->error())}));
            break;
        }
    }

    // The release, downloaded, checked and unpacked beside ORION on a thread
    // of its own (orion/updates.hpp); the player is asked once it is ready.
    void download_update(const orion::Release &release)
    {
        const std::string &state = context_.library.state_dir;
        if (state.empty() || own_title_id().empty())
            return;
        installer_.set_log(update_log_path());
        if (installer_.resume(release, state + "/update"))
            return; // downloaded before, never installed: asked again
        installer_.set_next_title(own_title_id() != kNextTitleId ? kNextTitleId : "");
        if (!installer_.start(release, own_title_id(), state + "/update"))
        {
            orion::update_log(update_log_path(), "orion: a download is already running");
            return;
        }
        // It is big: say so, so nobody closes ORION halfway; a system
        // notification too, which shows over Settings and anything else.
        const std::string note =
            release.zip_size > 0
                ? trf("Downloading ORION {0} ({1}). Keep ORION open; it asks before it "
                      "installs.",
                      {release.version, megabytes(release.zip_size)})
                : trf("Downloading ORION {0}. Keep ORION open; it asks before it installs.",
                      {release.version});
        show_news(true, note);
        sys::notify(note);
    }

    void update_installer()
    {
        if (!installer_.take_finished())
            return;
        const orion::Release release = installer_.release();
        const std::string version = context_.version;
        const bool ready = installer_.state() == orion::UpdateInstaller::State::ready;
        remember(
            [ready, newest = release.version, error = installer_.error()]()
            {
                return ready ? trf("ORION {0} is ready to install", {newest})
                             : trf("ORION {0} could not be downloaded: {1}",
                                   {newest, orion::reason(error)});
            },
            ready);
        if (ready)
        {
            settings_.set_update_ready(release.version);
            say_update(
                [version, newest = release.version]()
                { return trf("ORION {0}. ORION {1} is ready to install", {version, newest}); });
            update_waiting_ = true; // asked as soon as nothing else is open
            sys::notify(trf("ORION {0} is ready to install", {release.version}));
            return;
        }
        say_update(
            [version, error = installer_.error()]()
            {
                return trf("ORION {0}. The update could not be made ready: {1}",
                           {version, orion::reason(error)});
            });
        show_news(false, trf("ORION {0} could not be downloaded: {1}",
                             {release.version, orion::reason(installer_.error())}));
    }

    // Asked once, over the library: now, or later from Settings.
    void ask_update(app::Feedback &feedback)
    {
        update_waiting_ = false;
        const orion::Release release = installer_.release();
        ui::DialogContent content;
        content.icon = ui::StatusKind::info;
        content.title = trf("ORION {0} is ready", {release.version});
        content.body = trf("You have ORION {0}. ORION closes, updates itself and opens "
                           "again;\nyour settings, favourites and box art stay.",
                           {context_.version});
        content.buttons = {{tr("Later")}, {tr("Update now"), ui::ButtonKind::primary, false}};
        content.default_button = 1;
        dialog_update_ = true;
        dialog_.open(std::move(content), feedback);
    }

    // ---- ORION's next title ID ----

    // A release built for the next title ID: installed into its own folder
    // beside this one, which stays. The helper opens the new ORION, or this
    // one again when the system has not listed the new title yet; either
    // way move-pending.txt says what happened at the next start.
    std::string install_beside(const std::string &id, const std::string &update)
    {
        const std::string &self_path = context_.library.self_path;
        const std::string &state = context_.library.state_dir;
        const std::string target = self_path.substr(0, self_path.rfind('/') + 1) + id;
        // The console settings are in this title's own save area, which the
        // new one cannot read: they wait in the shared folder.
        std::string settings;
        save::ensure_directory(state + "/carry");
        if (save::read_file("/download0/hui/settings.bin", &settings, 1u << 20))
            save::write_soon(state + "/carry/settings.bin", settings);
        save::write_soon(state + "/move-pending.txt",
                         id + "\t" + own_title_id() + "\t" + self_path + "\n");
        orion::update_log(update_log_path(), "orion: installing " + id + " beside, in " + target);
        return send_helper(id + "\n@update " + update + "/stage\t" + target + "\n@fallback " +
                           own_title_id() + "\n");
    }

    // At start: the heads-up before the move, or what to do after it.
    void take_new_title_id()
    {
        const std::string &state = context_.library.state_dir;
        const std::string self = own_title_id();
        if (!sys::on_console() || state.empty() || self.empty())
            return;
        // "<new ID>\t<old ID>\t<old folder>", as install_beside writes it; a
        // file in any other shape (an older ORION's) says nothing.
        std::string pending;
        save::read_file(state + "/move-pending.txt", &pending, 1024);
        const std::size_t tab = pending.find('\t');
        const std::size_t second =
            tab == std::string::npos ? std::string::npos : pending.find('\t', tab + 1);
        const bool moved =
            second != std::string::npos && pending.compare(0, tab, kNextTitleId) == 0;
        const std::string old_id =
            tab == std::string::npos ? std::string() : pending.substr(tab + 1, second - tab - 1);
        std::string old_path =
            second == std::string::npos ? std::string() : pending.substr(second + 1);
        old_path = old_path.substr(0, old_path.find_first_of("\r\n"));
        if (moved && self == kNextTitleId)
        {
            // The new ORION, opened for the first time: the play times come
            // along (the old one kept them in its own folder), once.
            const std::string &self_path = context_.library.self_path;
            std::string log;
            struct stat info = {};
            if (!self_path.empty() && ::stat((self_path + "/play-log.txt").c_str(), &info) != 0 &&
                !old_path.empty() && save::read_file(old_path + "/play-log.txt", &log, 8u << 20))
            {
                save::write_atomic(self_path + "/play-log.txt", log);
                plays_ = load_plays(context_.library); // read before it was here
            }
            std::remove((state + "/move-pending.txt").c_str());
            info_title_ = tr("This is the new ORION");
            info_body_ =
                trf("Delete the old ORION ({0}) from the home screen: Options on its tile, "
                    "Delete.\n"
                    "Your settings, favourites, tabs, themes and box art are all here.\n"
                    "Autoboot: point your autoloader at {1}",
                    {old_id.empty() ? std::string("PPSA99061") : old_id, autostart_payload()});
            return;
        }
        if (moved && self != kNextTitleId)
        {
            // This ORION installed the new one, and opened again because the
            // system had not listed it yet.
            info_title_ = tr("The new ORION is installed");
            info_body_ = tr("It appears on the home screen in a moment, with its new icon.\n"
                            "Close this ORION, delete its tile (Options on it, Delete),\n"
                            "then open the new ORION. Everything comes along.");
            return;
        }
        // Before the move: said once.
        std::string told;
        if (self != kNextTitleId && !save::read_file(state + "/new-title-id.txt", &told, 64))
        {
            save::write_atomic(state + "/new-title-id.txt", std::string(kNextTitleId) + "\n");
            info_title_ = tr("A heads-up about the next update");
            info_body_ =
                trf("ORION's next update installs it as a new tile ({0}), with a slightly\n"
                    "different icon. When it appears, delete the old ORION and open the new\n"
                    "one: your settings, favourites, tabs, themes and box art come along.",
                    {kNextTitleId});
        }
    }

    // ORION cannot replace its own files while it runs: the launch helper
    // copies the staged ones over them once ORION has closed, then opens it
    // again (payload/launcher, "@update"). How it went is read at the next
    // start (take_update_result).
    void install_update(app::Feedback &feedback)
    {
        const std::string self = own_title_id();
        const std::string &self_path = context_.library.self_path;
        const std::string update = context_.library.state_dir + "/update";
        std::string why;
        if (!sys::on_console())
            why = tr("not on a console");
        else if (installer_.state() != orion::UpdateInstaller::State::ready)
            why = tr("no update is ready");
        else if (self.empty() || self_path.empty())
            why = tr("ORION does not know its own folder");
        else if (ask_before_closing(
                     tr("Close anyway"), [this](app::Feedback &heard) { install_update(heard); },
                     feedback))
            return;
        else
        {
            std::remove((self_path + "/update-result.txt").c_str());
            // The helper keeps the old files here; it may not make folders in
            // ORION's data folder, so the folder is made for it, open to it.
            save::ensure_directory(update + "/previous");
            save::set_mode(update + "/previous", 0777, true);
            // What is staged says what it is: its own param.json. A release
            // built for another title ID is never installed over this one.
            std::string staged_id;
            std::string staged;
            json::Value root;
            if (save::read_file(update + "/stage/sce_sys/param.json", &staged, 1u << 20) &&
                json::parse(staged, &root))
                staged_id = root["titleId"].string_or("");
            if (staged_id == kNextTitleId && self != kNextTitleId)
                why = install_beside(staged_id, update);
            else if (staged_id != self)
                why = tr("no update is ready");
            else
            {
                orion::update_log(update_log_path(), "orion: handing the install to the helper");
                why = send_helper(self + "\n@update " + update + "/stage\t" + self_path + "\n");
            }
        }
        if (!why.empty())
        {
            show_note(false, why == tr("not on a console")
                                 ? tr("Updating works on the console only")
                                 : trf("Could not update ORION: {0}", {why}));
            feedback.play(audio::Cue::error);
            return;
        }
        show_note(true,
                  trf("Updating to ORION {0}: ORION opens again when done",
                      {installer_.release().version}),
                  kStartNote);
        close_for_helper(1.6f, [this](const std::string &reason) { return not_updated(reason); });
        feedback.play(audio::Cue::select);
    }

    // The version that is here cannot install the one that could: the player has
    // to, once.
    std::string not_updated(const std::string &reason)
    {
        const bool refused = helper_.state() == orion::HelperWatch::State::refused;
        orion::update_log(update_log_path(), "orion: the helper did not run: nothing installed");
        return refused
                   ? trf("This version of ORION does not support firmware {0} yet: copy the new "
                         "one to the console from a PC",
                         {helper_.firmware()})
                   : trf("Could not update ORION: {0}", {reason});
    }

    // What the helper did with an update while ORION was closed, said once.
    void take_update_result()
    {
        const std::string update = context_.library.state_dir + "/update";
        const std::string result = context_.library.self_path + "/update-result.txt";
        std::string text;
        if (context_.library.state_dir.empty() || context_.library.self_path.empty() ||
            !save::read_file(result, &text, 4096) || text.empty())
            return;
        std::remove(result.c_str());
        std::remove((update + "/stage/files.txt").c_str()); // the stage is spent
        // "1 <version>" or "0 <version>\t<why>"
        while (!text.empty() && (text.back() == '\n' || text.back() == '\r'))
            text.pop_back();
        const bool ok = text.rfind("1 ", 0) == 0;
        const std::size_t tab = text.find('\t');
        const std::string version =
            text.size() > 2 ? text.substr(2, tab == std::string::npos ? std::string::npos : tab - 2)
                            : std::string();
        const std::string why = tab == std::string::npos ? std::string() : text.substr(tab + 1);
        orion::update_log(update_log_path(),
                          ok ? "helper: installed " + version
                             : "helper: could not install " + version + ": " + why);
        if (ok)
        {
            show_news(true, trf("ORION is updated to {0}", {version}));
            std::remove((update + "/failed.txt").c_str());
            return;
        }
        show_news(false, trf("ORION could not update to {0}: {1}", {version, orion::reason(why)}));
        // Not fetched again by itself, or it would ask on every start: Check
        // now (Settings, About) tries again.
        save::write_atomic(update + "/failed.txt", version + "\t" + why + "\n");
    }

    // A staged update this ORION is already as new as is spent: tens of MB,
    // removed. "previous" (the files the last update replaced) stays, as
    // the way back; the helper wrote it, and the next update overwrites it.
    void tidy_update_folder()
    {
        const std::string &state = context_.library.state_dir;
        if (state.empty() || context_.version.empty())
            return;
        const std::string stage = state + "/update/stage";
        std::string staged;
        struct stat info = {};
        if (::stat(stage.c_str(), &info) != 0)
            return;
        save::read_file(stage + "/version.txt", &staged, 64);
        while (!staged.empty() && (staged.back() == '\n' || staged.back() == '\r'))
            staged.pop_back();
        if (!staged.empty() && orion::compare_versions(staged, context_.version) > 0)
            return; // newer than this ORION: still to be installed
        const bool gone = save::remove_tree(stage);
        std::remove((state + "/update/" + own_title_id() + ".zip").c_str());
        orion::update_log(update_log_path(), gone ? "orion: removed the spent update files"
                                                  : "orion: could not remove " + stage);
    }

    // The version whose install failed, and why; empty when none did.
    std::pair<std::string, std::string> failed_update() const
    {
        std::string text;
        if (!save::read_file(context_.library.state_dir + "/update/failed.txt", &text, 4096))
            return {};
        while (!text.empty() && (text.back() == '\n' || text.back() == '\r'))
            text.pop_back();
        const std::size_t tab = text.find('\t');
        return {text.substr(0, tab), tab == std::string::npos ? "" : text.substr(tab + 1)};
    }

    // A note: said once, on a card over whatever is open, for as long as it
    // takes to read.
    void show_note(bool ok, std::string message, float seconds = 5.0f)
    {
        // News that nobody can have read yet is told again afterwards.
        if (std::exchange(launch_news_, false) && launch_shown_ > kNewsSeconds - kGlance)
            news_.push_front({launch_ok_, launch_message_, std::nullopt});
        if (std::exchange(launch_progress_, false))
            launch_card_.snap(0.0f); // it comes in anew; it is not a count that changed
        launch_doing_ = false;
        launch_ok_ = ok;
        launch_message_ = std::move(message);
        launch_shown_ = seconds;
    }

    // What ORION does now ("Looking for box art…"): its result takes the
    // note's place the moment it is there.
    void show_doing(std::string message)
    {
        show_note(true, std::move(message));
        launch_doing_ = true;
    }

    // News that comes by itself (a download's end, box art found, a check at
    // the start that failed), with its sound. A note that is up is read
    // first: on a console without a network the news of one start each took
    // the place of the one before, and only the last was ever seen.
    void show_news(bool ok, std::string message, std::optional<audio::Cue> cue = std::nullopt)
    {
        news_.push_back({ok, std::move(message), cue});
        if (news_.size() > kNewsWaiting)
            news_.pop_front(); // Activity (L3) has them all
    }
    void tell_news(app::Feedback &feedback)
    {
        const bool away = launch_shown_ <= 0.0f && launch_card_.value <= 0.01f;
        if (news_.empty() || !(away || launch_progress_ || launch_doing_))
            return;
        const News next = std::move(news_.front());
        news_.pop_front();
        show_note(next.ok, next.message, kNewsSeconds);
        launch_news_ = true;
        if (next.cue)
            feedback.play(*next.cue);
    }

    // How far a download is, on the same card, twice a second. It stays under
    // what is open, and goes for what covers its place (count_covered()). A
    // note that is up is read first: the count took its place at once, and
    // why a game did not come was never seen.
    void show_progress(std::string message)
    {
        if (!launch_progress_ &&
            (launch_shown_ > 0.0f || launch_card_.value > 0.01f || !news_.empty()))
            return;
        launch_ok_ = launch_progress_ = true;
        launch_message_ = std::move(message);
        launch_shown_ = 5.0f;
    }

    // The focused game's home-screen picture, once the focus has rested on it
    // a moment (as the home screen does); the shell loads it (app::Context).
    // What the focused game shows behind the library: "file:<png>" (its
    // home-screen picture, from its folder or ORION's copy of the system's),
    // else "icon:<id>" (its cover, blurred), else nothing.
    std::string backdrop_of(const Title &title) const
    {
        if (!prefs_.game_backgrounds)
            return "";
        if (const std::string own = own_picture(title); !own.empty())
            return "file:" + own;
        return prefs_.blurred_covers && title.texture != 0 ? "icon:" + title.id : std::string();
    }

    // The picture the console's home screen shows behind a title: a file, or
    // empty for one that has none here (every game for an emulator).
    std::string own_picture(const Title &title) const
    {
        if (title.is_rom())
            return "";
        std::vector<std::string> places;
        if (title.source == library::Source::folder)
        {
            places.push_back(title.path + "/sce_sys/pic0.png");
            places.push_back(title.path + "/sce_sys/pic1.png");
        }
        // The system keeps a copy of every registered title's pictures,
        // disc images included, out of ORION's sight; request_backdrops
        // fetches it through the console's FTP server.
        places.push_back(backdrop_folder() + "/" + title.id + ".png");
        for (std::string &place : places)
        {
            struct stat info = {};
            if (::stat(place.c_str(), &info) == 0 && S_ISREG(info.st_mode))
                return std::move(place);
        }
        return "";
    }

    // Asks the shell for a picture once the focus has rested on a cover a
    // moment (as the home screen does), and cross-fades through the sky: the
    // old one fades out before the new one fades in.
    void follow_backdrop(float dt)
    {
        constexpr float kDwell = 0.45f; // seconds on a cover before its picture is asked for
        const std::string wanted =
            !has_title() || typing_ == Typing::search ? std::string() : backdrop_of(focused());
        // It is behind the covers, under a veil; in the full screen view it is
        // what there is to see.
        context_.backdrop_size = full() ? 1920 : 1280;
        if (wanted != backdrop_candidate_)
        {
            backdrop_candidate_ = wanted;
            backdrop_dwell_ = 0.0f;
        }
        backdrop_dwell_ += dt;
        const bool rested = backdrop_dwell_ >= kDwell;
        const bool file = backdrop_candidate_.rfind("file:", 0) == 0;
        if (rested && file)
            context_.backdrop_path = backdrop_candidate_.substr(5);
        const bool ready = rested && !backdrop_candidate_.empty() &&
                           (!file || (context_.backdrop_shown == backdrop_candidate_.substr(5) &&
                                      context_.backdrop_texture != 0));
        // Swap what is drawn only once the old one has gone.
        if (backdrop_drawn_ != backdrop_candidate_ && backdrop_alpha_ <= 0.0f && ready)
            backdrop_drawn_ = backdrop_candidate_;
        const bool in = ready && backdrop_drawn_ == backdrop_candidate_;
        const float speed = context_.settings.reduced_motion ? 10.0f : 2.2f;
        backdrop_alpha_ = std::clamp(backdrop_alpha_ + (in ? speed : -speed) * dt, 0.0f, 1.0f);
    }

    // The player's picture fills the screen (cropped to it) under a veil of
    // the page colour, as light as the words on it allow, and deeper at the
    // bottom where the hints are.
    void draw_wallpaper(gfx::DrawList &scene) const
    {
        const Rect screen = {0.0f, 0.0f, gfx::kVirtualWidth, gfx::kVirtualHeight};
        scene.image(context_.wallpaper_texture, screen, fill_uv(context_.wallpaper_aspect),
                    Color::rgb(0xffffff), 0.0f);
        const orion::Veil veil = page_ink_.own_veil();
        scene.gradient_rect(screen, 0.0f, theme_.page.with_alpha(veil.top),
                            theme_.page.with_alpha(veil.foot));
    }

    // The part of a picture of this aspect that fills the screen.
    static Rect fill_uv(float picture)
    {
        const float screen = gfx::kVirtualWidth / gfx::kVirtualHeight;
        Rect uv = gfx::kFullUv;
        picture = std::max(0.2f, picture);
        if (picture > screen)
        {
            const float keep = screen / picture;
            uv.x += (1.0f - keep) * 0.5f;
            uv.w = keep;
        }
        else
        {
            const float keep = picture / screen;
            uv.y += (1.0f - keep) * 0.5f;
            uv.h = keep;
        }
        return uv;
    }

    // The picture fills the screen (cropped to it), under a veil of the page
    // colour that deepens towards the covers, so text stays readable. A cover
    // icon is a few hundred pixels: stretched over the screen and drawn again
    // at small offsets around itself it becomes a soft blur of its colours.
    void draw_backdrop(gfx::DrawList &scene) const
    {
        if (backdrop_alpha_ <= 0.0f || backdrop_drawn_.empty())
            return;
        // Below full strength the sky and its clouds show through.
        const float seen = tween::smoothstep(backdrop_alpha_);
        const float a = seen * prefs_.background_strength;
        const Rect screen = {0.0f, 0.0f, gfx::kVirtualWidth, gfx::kVirtualHeight};
        const auto veiled = [&]()
        {
            const orion::Veil veil = page_ink_.title_veil();
            scene.gradient_rect(screen, 0.0f, theme_.page.with_alpha(veil.top * seen),
                                theme_.page.with_alpha(veil.foot * seen));
        };
        if (backdrop_drawn_.rfind("file:", 0) == 0)
        {
            if (context_.backdrop_texture == 0)
                return;
            scene.image(context_.backdrop_texture, screen, fill_uv(context_.backdrop_aspect),
                        Color::rgb(0xffffff, a), 0.0f);
            if (one_row())
                full_.draw_veils(scene, seen);
            else
                veiled();
            return;
        }
        const Title *title = find_title(backdrop_drawn_.substr(5));
        if (title == nullptr || title->texture == 0)
            return;
        const float aspect =
            title->icon_width > 0 && title->icon_height > 0
                ? static_cast<float>(title->icon_width) / static_cast<float>(title->icon_height)
                : 1.0f;
        const Rect uv = fill_uv(aspect);
        // Grown a little, so the offset copies still cover the edges.
        const Rect big = {-60.0f, -60.0f, screen.w + 120.0f, screen.h + 120.0f};
        scene.image(title->texture, big, uv, Color::rgb(0xffffff, 0.55f * a), 0.0f);
        constexpr int kTaps = 8;
        for (int i = 0; i < kTaps; ++i)
        {
            const float angle = 6.2831853f * static_cast<float>(i) / kTaps;
            const Rect moved = {big.x + std::cos(angle) * 44.0f, big.y + std::sin(angle) * 44.0f,
                                big.w, big.h};
            scene.image(title->texture, moved, uv, Color::rgb(0xffffff, 0.16f * a), 0.0f);
        }
        veiled();
    }

    // The play records: what the launch helper wrote in ORION's folder
    // (/app0/play-log.txt), and, for the PC preview, one in the state folder,
    // each game's from every port its drive was at; then the system's own time
    // where it has more (system-playtime.txt).
    static orion::PlayLog load_plays(const library::Library &library)
    {
        const std::string &state_dir = library.state_dir;
        std::string text;
        std::string more;
        save::read_file(library.app_dir + "/play-log.txt", &text, 4u << 20);
        if (!state_dir.empty() && save::read_file(state_dir + "/play-log.txt", &more, 4u << 20))
            text += "\n" + more;
        orion::PlayLog log = orion::read_play_log(text);
        orion::join_play_records(library.known_as, &log);
        std::string system;
        if (!state_dir.empty() &&
            save::read_file(state_dir + "/system-playtime.txt", &system, 1u << 20))
            orion::merge_system_play_time(system, &log);
        return log;
    }

    // The system's play time, read by a payload (its database is outside
    // ORION's sandbox): sent a few seconds in, so it does not meet the
    // rest-mode watcher at the loader, and after an installation, as it lists
    // what is installed too; its answer is read when it is written.
    void follow_system_play_time()
    {
        const std::string &state = context_.library.state_dir;
        if (!sys::on_console() || data_missing_ || state.empty())
            return;
        const std::string file = state + "/system-playtime.txt";
        if (playtime_asked_ < 0.0f)
        {
            std::string elf;
            if (!after_start(5.0f) || launch_pending_ > 0.0f)
                return;
            playtime_asked_ = clock_;
            playtime_time_ = changed_at(file);
            if (!save::read_file(own_file(kPlaytimePath), &elf, 8u << 20) || elf.empty())
                return;
            // The loader may not be up yet (just after autoboot): twice more,
            // a while apart. What the last try met is kept for the note.
            auto error = std::make_shared<std::atomic<int>>(-1);
            helper_error_ = error;
            std::thread(
                [elf = std::move(elf), error, wait = context_.library.loader_wait]()
                {
                    int failed = 0;
                    save::settle(); // it reads what was asked for (ask_payload)
                    for (int attempt = 0; attempt < 3; ++attempt)
                    {
                        if (attempt > 0)
                            std::this_thread::sleep_for(std::chrono::seconds(wait));
                        failed = sys::send_payload(elf, kLoaderPort);
                        if (failed == 0)
                            break;
                        sys::log("[HUI] helper: no ELF loader on port %d (errno %d), try %d",
                                 kLoaderPort, failed, attempt + 1);
                    }
                    error->store(failed);
                })
                .detach();
            return;
        }
        note_missing_installs();
        // It copies what was asked for first (ask_payload), which takes a
        // while on the first start.
        if (clock_ - playtime_asked_ > 120.0f ||
            static_cast<int>(clock_ * 2.0f) == static_cast<int>((clock_ - last_dt_) * 2.0f))
            return;
        take_apps_list();
        const std::int64_t answered = changed_at(file);
        if (answered == 0 || answered == playtime_time_)
            return;
        playtime_time_ = answered;
        // The songs and the backgrounds asked for are there: a title that is
        // waiting for its own is looked at again.
        look_for_music_again();
        wide_asked_.clear();
        orion::PlayLog plays = load_plays(context_.library);
        std::unordered_map<std::string, std::uint64_t> sizes = orion::read_sizes(state);
        if (plays == plays_ && sizes == sizes_)
            return; // the covers stay as they are
        plays_ = std::move(plays);
        sizes_ = std::move(sizes);
        sized_id_.clear();
        // An order by play or by size follows, and Continue playing: what was
        // played from the home screen since the last look joins it.
        rebuild();
    }

    // Installed packages are read by the helper, or else by an FTP server: with
    // neither, the library lacks them and says so, once.
    void note_missing_installs()
    {
        if (helper_noted_ || !helper_error_ || helper_error_->load() <= 0 ||
            registered_.running() || registered_.result().ftp_port != 0)
            return;
        helper_noted_ = true;
        show_news(false, trf("Installed games may be missing: no ELF loader answered on port {0}",
                             {std::to_string(kLoaderPort)}));
    }

    const orion::PlayRecord &played(const Title &title) const
    {
        static const orion::PlayRecord kNever;
        const auto at = plays_.find(title.id);
        return at == plays_.end() ? kNever : at->second;
    }

    const Title *find_title(const std::string &id) const
    {
        for (const Title &title : titles())
        {
            if (!id.empty() && title.id == id)
                return &title;
        }
        return nullptr;
    }

    // ORION's own title ID, from its param.json; empty off the console.
    const std::string &own_title_id() const
    {
        return own_id_;
    }
    static std::string read_own_title_id(const std::string &app_dir)
    {
        std::string text;
        json::Value root;
        if (!save::read_file(app_dir + "/sce_sys/param.json", &text, 1u << 20) ||
            !json::parse(text, &root))
            return std::string();
        return root["titleId"].string_or("");
    }
    // A file of ORION's own folder: "assets/payloads/orion-launcher.elf".
    std::string own_file(const char *name) const
    {
        return context_.library.app_dir + "/" + name;
    }
    // The ports ORION serves on and asks at (library::Library names others
    // for a test).
    int key_page_port() const
    {
        const int port = context_.library.key_page_port;
        return port > 0 ? port : orion::kKeyPagePort;
    }
    int package_port() const
    {
        const int port = context_.library.package_port;
        return port > 0 ? port : orion::kPackagePort;
    }
    // The console's own address on its network; empty when it is on none.
    std::string own_address() const
    {
        const std::string &named = context_.library.network_address;
        return named.empty() ? orion::local_address() : named;
    }

    // The undoing of what the launch helper does for a game of RetroArch's,
    // for when it could not: the original is <file>.orion-backup, or there
    // was none (<file>.orion-absent). It gets its name back: one written anew
    // by ORION its launcher could not read. What ORION may not change is left
    // to the helper (orion::put_back_request).
    static void put_back(const std::string &file)
    {
        const std::string absent = file + ".orion-absent";
        std::string bytes;
        if (std::rename((file + ".orion-backup").c_str(), file.c_str()) != 0 &&
            save::read_file(absent, &bytes, 1u << 20))
        {
            std::remove(file.c_str());
            std::remove(absent.c_str());
        }
    }

    // The core a game for an emulator runs with: the player's choice for
    // its system, else the first core that plays it.
    std::string core_for(const Title &title) const
    {
        const std::string shelf = library::shelf_system(title.system);
        std::string chosen = prefs_.system_core(shelf);
        for (const library::System &system : context_.library.emulator.systems)
        {
            if (system.name != shelf)
                continue;
            if (!chosen.empty() &&
                std::find(system.cores.begin(), system.cores.end(), chosen) != system.cores.end())
                return chosen;
            return system.cores.empty() ? std::string() : system.cores.front();
        }
        return chosen;
    }

    // How a game for an emulator is played: the player's choice for it (Play
    // with…), else the emulator that found it, RetroArch with the system's core.
    library::Player player_of(const Title &title) const
    {
        const std::string chosen = prefs_.game_player(title.id);
        if (!chosen.empty())
        {
            for (library::Player &player : players_of(title))
            {
                if (player.key == chosen)
                    return player;
            }
        }
        const library::Emulator &emulator = context_.library.emulator;
        if (const auto came = sets_.find(title.path); came != sets_.end())
            return library::usual_player(emulator, with_files(title, came->second),
                                         core_for(title));
        return library::usual_player(emulator, title, core_for(title));
    }

    // Every way a game for an emulator can be played (library::players_for).
    std::vector<library::Player> players_of(const Title &title) const
    {
        const library::Emulator &emulator = context_.library.emulator;
        if (const auto came = sets_.find(title.path); came != sets_.end())
            return library::players_for(emulator, with_files(title, came->second));
        return library::players_for(emulator, title);
    }

    // The files of a game that is a folder on its RomM server, once they are
    // here. The library's titles have those that were here when it was read;
    // sets_ has what came since.
    const library::GameSet *files_of(const Title &title) const
    {
        const auto came = sets_.find(title.path);
        return came != sets_.end() ? came->second.get() : title.set.get();
    }
    static Title with_files(const Title &title, std::shared_ptr<const library::GameSet> files)
    {
        Title whole;
        whole.system = title.system;
        whole.path = title.path;
        whole.rom = title.rom;
        whole.launcher = title.launcher;
        whole.set = std::move(files);
        return whole;
    }

    // The app a game for an emulator starts in, by name. Every cover of a
    // tab asks: of a game with no player of its own, the rest of how it is
    // played (player_of: the core, the file) is not put together for it.
    std::string emulator_name(const Title &title) const
    {
        if (prefs_.game_player(title.id).empty())
        {
            const library::EmulatorApp *app = library::usual_app(context_.library.emulator, title);
            return app != nullptr ? app->name : tr("not installed");
        }
        const library::Player player = player_of(title);
        return player.app != nullptr ? player.app->name : tr("not installed");
    }

    std::string core_name(const std::string &file) const
    {
        for (const library::Core &core : context_.library.emulator.cores)
        {
            if (core.file == file)
                return core.name;
        }
        return file.empty() ? tr("no core") : file;
    }

    void log_launch(const Title &title, const std::string &what) const
    {
        log_start(line_of(title) + what);
    }
    static std::string line_of(const Title &title)
    {
        return title.id + "  " + title.name + "  ";
    }
    void log_start(const std::string &what) const
    {
        const std::string &dir = context_.library.state_dir;
        if (dir.empty() || !save::ensure_directory(dir))
            return;
        std::string text;
        save::read_file(dir + "/launch.txt", &text, 64u << 10);
        char stamp[32];
        std::snprintf(stamp, sizeof(stamp), "%lld", static_cast<long long>(std::time(nullptr)));
        text += std::string(stamp) + "  orion   " + what + "\n";
        // The newest lines are the ones that matter; keep the file small.
        if (text.size() > 32u << 10)
            text.erase(0, text.find('\n', text.size() - (24u << 10)) + 1);
        save::write_soon(dir + "/launch.txt", text);
    }

    // The files of the player's that could not be used, and why, for them to
    // read; once they were put right there is nothing to read.
    void report_skipped(const char *file, const std::vector<std::string> &problems) const
    {
        const std::string &dir = context_.library.state_dir;
        if (dir.empty())
            return;
        const std::string path = dir + "/" + file;
        std::string report;
        for (const std::string &problem : problems)
            report += problem + "\n";
        if (report.empty())
            save::remove_soon(path);
        else
            save::write_soon(path, report);
    }

    // The look as it is now becomes a theme file of the player's, which the
    // look then wears, so further tweaks start from it.
    void save_theme(app::Feedback &feedback)
    {
        orion::ThemeFile file = orion::theme_of(look_, themes_);
        const auto [id, name] = themes_.naming_for(name_, tr("My theme"));
        file.id = id;
        file.name = name;
        file.author = "";
        file.description = file.family.empty() ? tr("Made in ORION from a theme")
                                               : trf("Made in ORION from {0}", {file.family});
        std::string error;
        if (themes_.save_user_theme(std::move(file), &error))
        {
            look_.base = id;
            orion::save_look(context_.library.state_dir, look_);
            restyle();
            show_note(true, trf("Saved the theme “{0}”", {name}));
            feedback.play(audio::Cue::saved);
        }
        else
        {
            show_note(false, trf("Could not save the theme: {0}", {orion::reason(error)}));
            feedback.play(audio::Cue::error);
        }
        if (settings_.is_open())
            settings_.refresh(look_, prefs_);
    }

    // ---- details ----

    // A title's page (orion/title_details.hpp): what it is, where it lives,
    // its history; Play and Favourite from there.
    void open_details(const std::string &id, app::Feedback &feedback)
    {
        const Title *title = find_title(id);
        if (title == nullptr)
            return;
        details_id_ = id;
        orion::TitleFacts facts;
        facts.name = title->name;
        // What has no ID of the console's is known by its file.
        if (library::is_title_id(title->id))
            facts.id = title->id;
        else
            facts.file = title->path.substr(title->path.rfind('/') + 1);
        if (title->is_rom())
        {
            facts.kind = library::short_system_name(title->system);
            facts.plays_with = player_label(*title);
            if (facts.plays_with.empty())
                facts.plays_with = emulator_name(*title);
            // Of a game that is a folder, not the file that starts it.
            std::string folder = library::game_folder(title->path);
            if (folder.empty() && files_of(*title) != nullptr)
                folder = title->path.substr(0, title->path.rfind('/') + 1) +
                         library::set_folder(title->path);
            if (!folder.empty())
            {
                facts.file.clear();
                facts.kept_as = tr("Folder");
                facts.folder = true;
                facts.path = folder;
            }
        }
        else
        {
            facts.version = title->version;
            facts.kind = tr(shelf_name(library::shelf_of(*title)));
            facts.plays_with = library::platform_name(title->platform);
            facts.kept_as = title->source == library::Source::image       ? tr("Image")
                            : title->source == library::Source::installed ? tr("Installed")
                            : title->source == library::Source::payload   ? tr("ELF program")
                                                                          : tr("Folder");
            facts.folder = title->source == library::Source::folder;
        }
        if (facts.path.empty())
            facts.path = title->path;
        facts.drive = orion::drive_name(orion::drive_of(title->path));
        const orion::PlayRecord &record = played(*title);
        const std::int64_t now = static_cast<std::int64_t>(std::time(nullptr));
        if (record.played())
        {
            facts.play_time = orion::play_time_text(record.seconds);
            // The system counts some titles' time without the day of it.
            if (record.last > 0)
                facts.last_played = orion::ago_text(record.last, now);
        }
        if (title->added > 0)
            facts.added = orion::ago_text(title->added, now);
        facts.favourite = favourite_of(title->id);
        facts.texture = title->sharp_texture != 0 ? title->sharp_texture : title->texture;
        const int w = title->sharp_texture != 0 ? title->sharp_width : title->icon_width;
        const int h = title->sharp_texture != 0 ? title->sharp_height : title->icon_height;
        facts.aspect = w > 0 && h > 0 ? static_cast<float>(w) / static_cast<float>(h) : 1.0f;
        details_.open(std::move(facts), feedback);
    }

    void update_details(const InputFrame &input, app::Feedback &feedback)
    {
        switch (details_.handle(input, feedback))
        {
        case orion::TitleDetails::Choice::play:
            details_.close(feedback);
            launch(details_id_, feedback);
            break;
        case orion::TitleDetails::Choice::favourite:
            toggle_favourite(details_id_, feedback);
            details_.set_favourite(favourite_of(details_id_));
            break;
        case orion::TitleDetails::Choice::closed:
        case orion::TitleDetails::Choice::none:
            break;
        }
    }

    void toggle_favourite(const std::string &id, app::Feedback &feedback)
    {
        const bool star = !favourites_.has(id);
        favourites_.set({id}, star);
        feedback.play(star ? audio::Cue::favorite_on : audio::Cue::favorite_off);
        library::save_favourites(context_.library.state_dir, favourites_.ids());
        // On the Favourites shelf an unstarred title leaves the view.
        rebuild();
    }

    // ---- the view ----

    const std::vector<Title> &titles() const
    {
        return context_.library.titles;
    }

    // The title the buttons act on: the Continue playing row's while it has
    // the focus, else the grid's.
    const Title &focused() const
    {
        if (continue_focus_ && continue_shown())
            return titles()[static_cast<std::size_t>(
                continue_view_[static_cast<std::size_t>(continue_.focus())])];
        return grid_focused();
    }
    // There is one: a tab can be empty, or a search find nothing.
    bool has_title() const
    {
        return grid_.count() > 0 || (continue_focus_ && continue_shown());
    }

    // A title's size: its files' own (a game for an emulator, an ELF
    // program, an image), else the system's figure for what it registered;
    // 0 when neither is known, as it is not of a game that is a folder. An
    // image's file comes first: the system's figure for a mounted image is
    // what it installed, not the image, and Details shows the file (issue
    // #26).
    std::uint64_t size_of(const Title &title)
    {
        const bool one_file = title.is_rom() || title.source == library::Source::payload ||
                              title.source == library::Source::image;
        if (one_file && !title.path.empty())
        {
            const std::uint64_t bytes = game_sizes_.of(title.path);
            if (bytes != 0 || title.is_rom())
                return bytes;
        }
        if (!title.is_rom())
        {
            if (const auto at = sizes_.find(title.id); at != sizes_.end())
                return at->second;
        }
        return 0;
    }

    // The sizes of discs in several files come a moment after they were
    // asked for: a list by size takes its order then.
    void follow_sizes()
    {
        if (!game_sizes_.take_new())
            return;
        sized_id_.clear();
        const Sort sort = sort_of(sort_key());
        if (sort == Sort::largest || sort == Sort::smallest)
            rebuild();
    }
    // A game's file is here now, or gone: its size with it.
    void size_changed(const std::string &file)
    {
        game_sizes_.forget(file);
        sized_id_.clear();
    }

    // The focused title's size, for the line under the covers: worked out
    // here, as the focus moves, since draw() reads no files.
    void follow_focused_size()
    {
        if (!has_title())
            return;
        const Title &title = focused();
        if (title.id == sized_id_)
            return;
        sized_id_ = title.id;
        focused_bytes_ = size_of(title);
    }

    const Title &grid_focused() const
    {
        return titles()[static_cast<std::size_t>(view_[focus_index()])];
    }

    // The IDs of these titles, in the order they are laid out in: how the one
    // in focus is found again (orion/list_focus.hpp). A place in titles() is
    // another title's once the library was read again.
    std::vector<std::string_view> ids_of(const std::vector<int> &view) const
    {
        std::vector<std::string_view> ids;
        ids.reserve(view.size());
        for (const int index : view)
            ids.emplace_back(titles()[static_cast<std::size_t>(index)].id);
        return ids;
    }

    // The row of what was played last, over the All tab's covers.
    bool continue_shown() const
    {
        // Cases want the whole height: the row stays away there. Where the full
        // screen view has all in one row, those titles come first in it
        // (recent_first).
        return !continue_view_.empty() && bar_key() == "all" && query_.empty() &&
               prefs_.continue_row && view() != View::cases && !one_row();
    }

    // The All tab in one row begins with what was played last: the titles of
    // the Continue playing row, for which there is no place there, with the
    // games for an emulator, which are not on the tab (on_active_tab). Not in
    // an order the player gave the tab by hand.
    void recent_first()
    {
        if (!one_row() || !prefs_.continue_row || bar_key() != "all" || !query_.empty() ||
            sort_of(sort_key()) == Sort::custom)
            return;
        const std::unordered_set<int> first(continue_view_.begin(), continue_view_.end());
        std::erase_if(view_, [&](int index) { return first.count(index) != 0; });
        view_.insert(view_.begin(), continue_view_.begin(), continue_view_.end());
    }

    bool favourite_of(const std::string &id) const
    {
        return favourites_.has(id);
    }

    // The tab whose covers show: on the Emulators tab, the system picked
    // under it, so each system keeps its own theme, sort and covers.
    std::string active_key() const
    {
        std::string bar = bar_key();
        const int sub = subtabs_.active();
        if (sub >= 0 && sub < static_cast<int>(sub_keys_.size()))
            return sub_keys_[static_cast<std::size_t>(sub)];
        return bar;
    }

    // The tab active in the tab bar itself.
    std::string bar_key() const
    {
        const int active = tabs_.active();
        return active >= 0 && active < static_cast<int>(tab_keys_.size())
                   ? tab_keys_[static_cast<std::size_t>(active)]
                   : std::string("all");
    }

    bool on_emulators_tab() const
    {
        return bar_key() == kEmulatorsTab;
    }

    // Which titles a tab holds is orion::titles_on_tabs()'s to say
    // (orion/tab_titles.hpp), from these: the settings, the titles removed
    // since the scan, the starred ones.
    orion::TabFacts tab_facts() const
    {
        return {prefs_, removed_ids_, favourites_.ids()};
    }

    // A tab as it is asked about there. A tab with tabs inside it holds
    // theirs too: it is the All at the head of its row of sub-tabs, and its
    // count on the bar is all of them.
    orion::TabRow tab_row(const std::string &key) const
    {
        orion::TabRow row;
        row.key = key;
        if (const auto inside = child_rows_.find(key); inside != child_rows_.end())
        {
            for (const auto &[child, item] : inside->second)
                row.inside.push_back(child);
        }
        return row;
    }

    // The titles the active tab holds, as places in titles(), rising. What
    // shows can be others: fewer in a search, and Continue playing's too.
    std::vector<int> on_active_tab() const
    {
        return orion::titles_on_tabs(titles(), {tab_row(active_key())}, tab_facts()).front();
    }

    // The built-in shelf a title belongs on by itself.
    static std::string shelf_key_of(const Title &title)
    {
        switch (library::shelf_of(title))
        {
        case library::Shelf::games:
            return "games";
        case library::Shelf::homebrew:
            return "homebrew";
        case library::Shelf::media:
            return "media";
        }
        return {};
    }

    int focus_index() const
    {
        return std::clamp(grid_.focus(), 0, std::max(0, static_cast<int>(view_.size()) - 1));
    }

    // A built-in tab's name on the tab bar: the player's, or its own.
    std::string tab_label(const std::string &key, const std::string &own) const
    {
        std::string name = prefs_.tab_name(key);
        return name.empty() ? own : name;
    }

    // The tab row: the built-in shelves, then the player's tabs. The active
    // tab is chosen by key, so it survives tabs being added, moved or removed.
    // A tab inside another (TabPrefs::parent) leaves the bar for that tab's
    // row of sub-tabs, while the other is on the bar. The tabs get their
    // numbers from rebuild(), which follows it every time.
    void rebuild_tabs(const std::string &active)
    {
        emulator_ = orion::emulator_left(context_.library, removed_ids_);
        // A system's tab goes with its last game: the one after it has its
        // place then, on the bar or in its row.
        const bool system = active.rfind("sys:", 0) == 0;
        const int bar_place = system ? tabs_.active() : 0;
        const int row_place = system ? subtabs_.active() : 0;
        tab_keys_.clear();
        std::vector<ui::TabItem> tabs;
        const auto add = [&](std::string key, std::string name)
        {
            ui::TabItem item;
            item.label = std::move(name);
            tabs.push_back(std::move(item));
            tab_keys_.push_back(std::move(key));
        };
        for (const Shelf &shelf : kShelves)
        {
            if (!prefs_.tab_hidden(shelf.key))
                add(shelf.key, tab_label(shelf.key, tr(shelf.name)));
        }
        // The systems: a tab each, or one Emulators tab with a row of them.
        sub_keys_.clear();
        std::vector<ui::TabItem> systems;
        for (const library::System &system : emulator_.systems)
        {
            if (!prefs_.system_enabled(system.name))
                continue;
            ui::TabItem item;
            item.label = tab_label("sys:" + system.name, system.short_name);
            systems.push_back(std::move(item));
            sub_keys_.push_back("sys:" + system.name);
        }
        // Emulators found and no games for them yet: the tab is there all the
        // same, and says where games go (draw_empty).
        const bool grouped =
            prefs_.group_systems && (!sub_keys_.empty() || !emulator_.apps.empty());
        if (grouped && !prefs_.tab_hidden(kEmulatorsTab))
            add(kEmulatorsTab, tab_label(kEmulatorsTab, tr("Emulators")));
        else
        {
            for (std::size_t i = 0; i < sub_keys_.size(); ++i)
                add(sub_keys_[i], systems[i].label);
            sub_keys_.clear();
            systems.clear();
        }
        for (const orion::CustomTab &tab : prefs_.tabs)
        {
            if (!prefs_.tab_hidden("tab:" + tab.id))
                add("tab:" + tab.id, tab.name);
        }
        // Hidden, last, while something is hidden, unless the player hid
        // the tab itself (Settings, Tabs, its page, brings it back).
        if (any_hidden() && !prefs_.tab_hidden(kHiddenTab))
            add(kHiddenTab, tab_label(kHiddenTab, tr("Hidden")));
        // Every tab hidden: All stays, or nothing could be reached (Settings
        // brings the others back).
        if (tab_keys_.empty())
            add("all", tab_label("all", tr("All")));
        // The player's order (Settings, Tabs, a tab's page, Move left/right).
        {
            const std::vector<std::string> order = prefs_.ordered_tabs(tab_keys_);
            std::vector<ui::TabItem> sorted;
            for (const std::string &key : order)
            {
                const auto at = std::find(tab_keys_.begin(), tab_keys_.end(), key);
                sorted.push_back(tabs[static_cast<std::size_t>(at - tab_keys_.begin())]);
            }
            tab_keys_ = order;
            tabs = std::move(sorted);
        }
        // Tabs inside another on the bar go to its row, in the bar's order.
        child_rows_.clear();
        {
            std::vector<std::string> keys;
            std::vector<ui::TabItem> items;
            for (std::size_t i = 0; i < tab_keys_.size(); ++i)
            {
                const std::string parent = prefs_.tab_parent(tab_keys_[i]);
                if (!parent.empty() && parent != tab_keys_[i] &&
                    std::find(tab_keys_.begin(), tab_keys_.end(), parent) != tab_keys_.end())
                    child_rows_[parent].push_back({tab_keys_[i], tabs[i]});
                else
                {
                    keys.push_back(tab_keys_[i]);
                    items.push_back(tabs[i]);
                }
            }
            tab_keys_ = std::move(keys);
            tabs = std::move(items);
        }
        tabs_.set_tabs(std::move(tabs));
        system_keys_ = std::move(sub_keys_);
        system_tabs_ = std::move(systems);
        // A system asked for while grouped is the Emulators tab and its row;
        // a tab inside another, that tab and its row.
        std::string bar = grouped && system ? std::string(kEmulatorsTab) : active;
        if (const std::string parent = prefs_.tab_parent(active); child_rows_.count(parent) != 0)
            bar = parent;
        int index = std::clamp(bar_place, 0, static_cast<int>(tab_keys_.size()) - 1);
        for (std::size_t i = 0; i < tab_keys_.size(); ++i)
        {
            if (tab_keys_[i] == bar)
                index = static_cast<int>(i);
        }
        tabs_.set_active(index, true);
        fill_subrow(active, row_place);
    }

    // The row under the tab bar for the tab on it: Emulators' systems, or a
    // tab's own titles and then the tabs inside it; none for any other.
    // `want` is the one to show, or the one at this place when it is not in
    // the row.
    void fill_subrow(const std::string &want, int otherwise = 0)
    {
        const std::string bar = bar_key();
        std::vector<ui::TabItem> items;
        sub_keys_.clear();
        if (bar == kEmulatorsTab)
        {
            sub_keys_ = system_keys_;
            items = system_tabs_;
        }
        else if (const auto row = child_rows_.find(bar); row != child_rows_.end())
        {
            // All first: the tab itself, which holds its sub-tabs' titles too.
            ui::TabItem all = tabs_.tab(tabs_.active());
            all.label = tr("All");
            sub_keys_.push_back(bar);
            items.push_back(all);
            for (const auto &[key, item] : row->second)
            {
                sub_keys_.push_back(key);
                items.push_back(item);
            }
        }
        subtabs_.set_tabs(std::move(items));
        int sub = std::clamp(otherwise, 0, std::max(static_cast<int>(sub_keys_.size()) - 1, 0));
        for (std::size_t i = 0; i < sub_keys_.size(); ++i)
        {
            if (sub_keys_[i] == want)
                sub = static_cast<int>(i);
        }
        subtabs_.set_active(sub, true);
    }

    // A row of sub-tabs shows under the bar: Emulators always, any tab with
    // tabs inside it.
    bool has_subrow() const
    {
        return on_emulators_tab() || !sub_keys_.empty();
    }

    // Recomputes what the grid shows from the tab, the query and the sort,
    // keeping the focus on its title, or where that was when it has left.
    void rebuild()
    {
        sync_sort();
        // A library read anew may have a title elsewhere, its drive in
        // another port: with it, the music that lies in the title's folder.
        const bool read_anew = generation_ != context_.library.generation;
        if (read_anew)
            music_paths_.clear();
        generation_ = context_.library.generation;
        // The counts follow favourites and placements. Every tab's titles,
        // the shown tab's last, come from one walk over the library: a walk
        // for each tab held the picture still at every visit to a tab, in a
        // library of thousands.
        const std::string key = active_key();
        std::vector<orion::TabRow> rows;
        rows.reserve(tab_keys_.size() + sub_keys_.size() + 1);
        for (const std::string &tab : tab_keys_)
            rows.push_back(tab_row(tab));
        for (const std::string &tab : sub_keys_)
            rows.push_back(tab_row(tab));
        rows.push_back(tab_row(key));
        const std::vector<std::vector<int>> on = orion::titles_on_tabs(titles(), rows, tab_facts());
        for (std::size_t i = 0; i < tab_keys_.size(); ++i)
            tabs_.tab(static_cast<int>(i)).badge = static_cast<int>(on[i].size());
        for (std::size_t i = 0; i < sub_keys_.size(); ++i)
            subtabs_.tab(static_cast<int>(i)).badge =
                static_cast<int>(on[tab_keys_.size() + i].size());
        const std::string in_focus = continue_focus_ ? id_at(continue_ids_, continue_.focus())
                                                     : id_at(grid_ids_, grid_.focus());
        rebuild_continue();
        if (const float in = full() ? 1.0f : 0.0f; room_.target != in)
        {
            room_.snap(in);
            foot_.snap(foot_wanted());
        }
        apply_view();

        const std::string needle = plain_name(query_);
        view_.clear();
        for (const int index : on.back())
        {
            const Title &title = titles()[static_cast<std::size_t>(index)];
            // By name, or by the console's ID. A game for an emulator has one
            // of ORION's own making, which nobody sees: "rom" found them all.
            if (!needle.empty() && plain_name(title.name).find(needle) == std::string::npos &&
                (!library::is_title_id(title.id) ||
                 plain_name(title.id).find(needle) == std::string::npos))
                continue;
            view_.push_back(index);
        }
        // By name first: the scan sorted the console's titles, but games for
        // an emulator come after them, and a tab (Favourites, your own) can
        // hold both. Every other order is a stable sort on top of it, so ties
        // stay alphabetical.
        {
            std::vector<std::pair<std::string, int>> keyed;
            keyed.reserve(view_.size());
            for (const int index : view_)
                keyed.emplace_back(plain_name(titles()[static_cast<std::size_t>(index)].name),
                                   index);
            std::stable_sort(keyed.begin(), keyed.end(),
                             [](const auto &a, const auto &b) { return a.first < b.first; });
            for (std::size_t i = 0; i < keyed.size(); ++i)
                view_[i] = keyed[i].second;
        }
        switch (sort_of(sort_key()))
        {
        case Sort::name_reversed:
            std::reverse(view_.begin(), view_.end());
            break;
        case Sort::recent:
            std::stable_sort(view_.begin(), view_.end(),
                             [&](int a, int b) { return titles()[a].added > titles()[b].added; });
            break;
        case Sort::platform:
            std::stable_sort(view_.begin(), view_.end(), [&](int a, int b)
                             { return titles()[a].platform < titles()[b].platform; });
            break;
        case Sort::tag:
            std::stable_sort(view_.begin(), view_.end(), [&](int a, int b)
                             { return tag_of(titles()[a]) < tag_of(titles()[b]); });
            break;
        case Sort::played:
            std::stable_sort(view_.begin(), view_.end(), [&](int a, int b)
                             { return played(titles()[a]).last > played(titles()[b]).last; });
            break;
        case Sort::most_played:
            std::stable_sort(view_.begin(), view_.end(), [&](int a, int b)
                             { return played(titles()[a]).seconds > played(titles()[b]).seconds; });
            break;
        case Sort::custom:
            if (const std::vector<std::string> *order = prefs_.title_order(key))
            {
                std::unordered_map<std::string, std::size_t> place;
                for (std::size_t i = 0; i < order->size(); ++i)
                    place.emplace((*order)[i], i);
                const auto at = [&](int index)
                {
                    const auto found = place.find(titles()[static_cast<std::size_t>(index)].id);
                    return found == place.end() ? order->size() : found->second;
                };
                std::stable_sort(view_.begin(), view_.end(),
                                 [&](int a, int b) { return at(a) < at(b); });
            }
            break;
        case Sort::largest:
        case Sort::smallest:
        {
            const bool largest = sort_of(sort_key()) == Sort::largest;
            std::unordered_map<int, std::uint64_t> bytes;
            for (const int index : view_)
                bytes[index] = size_of(titles()[static_cast<std::size_t>(index)]);
            std::stable_sort(view_.begin(), view_.end(),
                             [&](int a, int b)
                             {
                                 const std::uint64_t x = bytes[a];
                                 const std::uint64_t y = bytes[b];
                                 if ((x == 0) != (y == 0))
                                     return y == 0; // unknown last
                                 return largest ? x > y : x < y;
                             });
            break;
        }
        default:
            break;
        }
        recent_first();

        std::vector<ui::CardItem> items;
        items.reserve(view_.size());
        orion::FilesHere files;
        for (const int index : view_)
            items.push_back(card_of(titles()[static_cast<std::size_t>(index)], index, &files));
        const std::vector<std::string_view> ids = ids_of(view_);
        const std::string was = id_at(grid_ids_, grid_.focus());
        int focus = orion::focus_again(grid_ids_, grid_.focus(), ids,
                                       key == grid_tab_ && query_ == grid_query_);
        // The full screen view may have one row where the library has the covers
        // and Continue playing over them: as it comes and goes, the title in
        // focus keeps the focus in the one that has it now.
        if (const bool row = one_row(); std::exchange(grid_row_, row) != row && key == grid_tab_)
        {
            const auto cover = std::find(ids.begin(), ids.end(), std::string_view(in_focus));
            const auto recent = std::find(continue_ids_.begin(), continue_ids_.end(), in_focus);
            if (cover != ids.end())
                focus = static_cast<int>(cover - ids.begin());
            else if (continue_shown() && recent != continue_ids_.end())
            {
                continue_.set_focus(static_cast<int>(recent - continue_ids_.begin()), true);
                continue_focus_ = true;
            }
        }
        grid_ids_.assign(ids.begin(), ids.end());
        // Of a game deleted here the server's copy joins the list: the focus
        // goes to it from the title beside, unless the player has moved on.
        if (returning_ && was == returning_->focus)
        {
            const auto copy =
                std::find_if(view_.begin(), view_.end(),
                             [&](int index)
                             {
                                 const Title &title = titles()[static_cast<std::size_t>(index)];
                                 return !title.remote.empty() &&
                                        returning_->game.has(title.system, title.path, title.name);
                             });
            if (copy != view_.end())
                focus = static_cast<int>(copy - view_.begin());
            returning_->focus = id_at(grid_ids_, focus);
        }
        if (read_anew)
            returning_.reset();
        const bool other_tab = key != grid_tab_;
        grid_tab_ = key;
        grid_query_ = query_;
        grid_.set_items(std::move(items));
        // By tag, each tag is a section of its own with its name over it.
        if (sort_of(sort_key()) == Sort::tag)
        {
            std::vector<ui::GridSection> sections;
            for (std::size_t i = 0; i < view_.size(); ++i)
            {
                std::string label = tag_of(titles()[static_cast<std::size_t>(view_[i])]).second;
                if (sections.empty() || sections.back().label != label)
                {
                    ui::GridSection section;
                    section.first = static_cast<int>(i);
                    section.label = std::move(label);
                    sections.push_back(std::move(section));
                }
            }
            grid_.set_sections(std::move(sections));
        }
        if (!view_.empty())
            grid_.set_focus(focus, true);
        if (view() == View::cases)
        {
            cases_.set_items(grid_.items());
            cases_.set_focus(grid_.focus(), true);
        }
        if (full())
            header_focus_ = false; // it has no pickers
        if (one_row())
        {
            full_.set_layout(cover_shape(), has_subrow());
            full_.tiles.set_items(grid_.items());
            full_.tiles.set_focus(grid_.focus(), true);
            if (other_tab)
                full_.tiles.enter();
        }
        else
            full_.tiles.set_items({});
    }

    // What a title is, in the order "Tag" sorts them: games (PS5, PS4 and
    // every emulated system together, by name), homebrew, media. Platform is
    // the order that splits games by system.
    std::pair<int, std::string> tag_of(const Title &title) const
    {
        if (title.is_rom())
            return {0, tr("Games")};
        if (library::shelf_of(title) == library::Shelf::media)
            return {2, tr("Media")};
        if (library::shelf_of(title) == library::Shelf::homebrew)
            return {1, tr("Homebrew")};
        return {0, tr("Games")};
    }

    // A title's cover, for the grid and the Continue playing row; index is
    // its place in titles(). files: see describe().
    ui::CardItem card_of(const Title &title, int index, orion::FilesHere *files = nullptr) const
    {
        ui::CardItem item;
        item.title = title.name;
        item.subtitle = describe(title, emulator_name(title), files);
        // Where the two do not fit the cover (a long language in a wide
        // face), the second alone: what is the matter with it.
        constexpr std::string_view kBetween = "  ·  ";
        if (const std::size_t at = item.subtitle.rfind(kBetween); at != std::string::npos)
            item.subtitle_short = item.subtitle.substr(at + kBetween.size());
        item.badge.clear(); // the art slot draws the category banner
        item.texture = title.texture;
        if (title.icon_width > 0 && title.icon_height > 0)
            item.image_aspect =
                static_cast<float>(title.icon_width) / static_cast<float>(title.icon_height);
        item.top = hashed_color(title.id, 0.55f, 0.42f);
        item.bottom = hashed_color(title.id, 0.7f, 0.2f);
        item.accent = hashed_color(title.id, 0.6f, 1.0f);
        item.tag = index;
        // Ticked while selecting; the one being carried while arranging.
        item.selected = (selecting_ && selected_.count(title.id) > 0) ||
                        (arranging_ && title.id == arranged_id_);
        return item;
    }

    // What was played last through ORION, newest first: console titles and
    // emulators' games alike, for the row over the All tab.
    void rebuild_continue()
    {
        continue_view_.clear();
        for (std::size_t i = 0; i < titles().size(); ++i)
        {
            const Title &title = titles()[i];
            // By the day it was played last, as ORION saw it or as the system
            // counted it: a game the system keeps no day of has no place here.
            if (played(title).last > 0 && !gone(title) && !prefs_.title_hidden(title.id) &&
                (!title.is_rom() || prefs_.system_enabled(library::shelf_system(title.system))))
                continue_view_.push_back(static_cast<int>(i));
        }
        std::stable_sort(continue_view_.begin(), continue_view_.end(), [&](int a, int b)
                         { return played(titles()[a]).last > played(titles()[b]).last; });
        if (continue_view_.size() > kContinueCount)
            continue_view_.resize(kContinueCount);
        std::vector<ui::CardItem> items;
        for (const int index : continue_view_)
        {
            items.push_back(card_of(titles()[static_cast<std::size_t>(index)], index));
            items.back().subtitle.clear(); // a short row: the name is enough
        }
        const std::vector<std::string_view> ids = ids_of(continue_view_);
        const int focus = orion::focus_again(continue_ids_, continue_.focus(), ids, true);
        continue_ids_.assign(ids.begin(), ids.end());
        continue_.set_items(std::move(items));
        if (!continue_view_.empty())
            continue_.set_focus(focus, true);
        if (!continue_shown())
            continue_focus_ = false;
    }

    // ---- drawing ----

    // Nebula clouds: large, faint and slow. They are what the frosted glass
    // picks its colour up from. With ORION's own nebula they are the hues it
    // was designed with; any other nebula lends its colours to them.
    struct Cloud
    {
        float x, y, size, speed;
        std::uint32_t designed;
        bool far;
        float alpha;
    };
    static constexpr Cloud kClouds[] = {
        {300.0f, 300.0f, 900.0f, 0.05f, 0x2448c8, false, 0.16f},
        {1520.0f, 240.0f, 820.0f, 0.04f, 0x1a9ad0, true, 0.15f},
        {1100.0f, 840.0f, 960.0f, 0.03f, 0x1f5f9a, true, 0.1f},
        {380.0f, 920.0f, 700.0f, 0.06f, 0x1c3a9c, false, 0.12f},
    };
    // A cloud in the look's colours, as thick as the player wants them.
    Color hue_of(const Cloud &c) const
    {
        const orion::Look designed = orion::default_look(themes_);
        const bool own = orion::same_rgb(shown_.nebula, designed.nebula) &&
                         orion::same_rgb(shown_.nebula_far, designed.nebula_far);
        const Color hue =
            own ? Color::rgb(c.designed) : lifted(c.far ? shown_.nebula_far : shown_.nebula, 2.0f);
        return hue.with_alpha(std::min(1.0f, c.alpha * shown_.clouds));
    }
    void draw_clouds(gfx::DrawList &scene, float drift) const
    {
        for (std::size_t i = 0; i < std::size(kClouds); ++i)
        {
            const Cloud &c = kClouds[i];
            const Color hue = hue_of(c);
            if (hue.a <= 0.001f)
                continue;
            const float phase = drift * c.speed + static_cast<float>(i) * 1.9f;
            const float cx = c.x + std::sin(phase) * 120.0f;
            const float cy = c.y + std::cos(phase * 1.2f) * 80.0f;
            scene.shadow({cx - c.size * 0.5f, cy - c.size * 0.5f, c.size, c.size}, c.size * 0.5f,
                         c.size * 0.55f, hue);
        }
    }
    // The darkest and the lightest behind the library where no picture is: the
    // look's backdrop, and its clouds over either.
    gfx::BackdropTones behind_the_page() const
    {
        gfx::BackdropTones tones = gfx::backdrop_tones(theme_.backdrop);
        if (theme_.style != ui::SurfaceStyle::glass)
            return tones;
        const Color black = Color::rgb(0x000000);
        const auto light = [&](Color c) { return ui::contrast_ratio(c, black); };
        const gfx::BackdropTones clear = tones;
        for (const Cloud &c : kClouds)
        {
            const Color hue = hue_of(c);
            const Color darker = gfx::mix(clear.dark, hue, hue.a);
            const Color lighter = gfx::mix(clear.light, hue, hue.a);
            if (light(darker) < light(tones.dark))
                tones.dark = {darker.r, darker.g, darker.b, 1.0f};
            if (light(lighter) > light(tones.light))
                tones.light = {lighter.r, lighter.g, lighter.b, 1.0f};
        }
        return tones;
    }

    void draw_header(gfx::DrawList &list, const ui::Painter &paint) const
    {
        const OnThePage page(list, paint.page_halo());
        const ui::Fonts &fonts = context_.fonts;
        const float orbit = context_.settings.reduced_motion ? 0.8f : clock_ * 0.9f;
        const Color accent = page_accent();
        // The small line at the top fades, at both its ends, where a note as
        // wide as the screen would leave half its words.
        constexpr float kTracking = 4.0f;
        const std::string name = tr("ORION MEDIA CENTER");
        const float ends =
            kMargin + 36.0f + fonts.semibold.font->measure(name, 17.0f, kTracking) + kTracking;
        if (const float seen = 1.0f - note_over(kMargin, ends); seen > 0.01f)
        {
            list.push_opacity(seen);
            list.glow({kMargin, 88.0f, 22.0f, 22.0f}, 11.0f, 14.0f,
                      theme_.accent.with_alpha(0.45f));
            list.ring(kMargin + 11.0f, 99.0f, 11.0f, 2.0f, accent.with_alpha(0.85f));
            list.circle(kMargin + 11.0f + std::cos(orbit) * 11.0f, 99.0f + std::sin(orbit) * 11.0f,
                        3.5f, Color::rgb(0xffffff));
            ui::text(list, fonts.semibold, name.c_str(), kMargin + 36.0f, 105, 17, accent,
                     gfx::Align::left, kTracking);
            list.pop_opacity();
        }
        {
            const OnThePage large(list, paint.page_halo_large());
            ui::text(list, fonts.display, tr("Library").c_str(), kMargin, 172, 62,
                     paint.page_text());
        }
        // The count, then the sort picker (drawn with the components).
        const std::size_t count = view_.size();
        const std::string summary =
            i18n::plural(static_cast<long long>(count), "{0} title", "{0} titles");
        ui::text(list, fonts.regular, summary.c_str(), view_pick_.bounds().x - 22.0f, 165, 24,
                 paint.page_text_muted(), gfx::Align::right);
        const float busy = status_.empty() ? 0.0f : std::min(status_shown_.value, 1.0f);
        const float right = gfx::kVirtualWidth - kMargin;
        const float from = right - fonts.semibold.font->measure(home_space_, 17.0f);
        const float seen = (1.0f - busy) * (1.0f - std::max(note_over(from, right), exit_shown()));
        if (!home_space_.empty() && seen > 0.01f)
        {
            list.push_opacity(seen);
            ui::text(list, fonts.semibold, home_space_.c_str(), right, 105, 17,
                     paint.page_text_muted(), gfx::Align::right);
            list.pop_opacity();
        }
        draw_status(list, paint, ends);
    }

    // What ORION is doing in the background, over the sort picker: a turning
    // dot, the words and, when it can be counted, how far along it is. The
    // small line at the left ends at `left`, and a long name before it.
    void draw_status(gfx::DrawList &list, const ui::Painter &paint, float left) const
    {
        const float shown = status_shown_.value;
        if (shown < 0.01f || status_.empty())
            return;
        const OnThePage page(list, paint.page_halo());
        const ui::Fonts &fonts = context_.fonts;
        const float right = gfx::kVirtualWidth - kMargin;
        const auto measure = [&fonts](std::string_view text)
        { return fonts.semibold.font->measure(text, 17.0f); };
        const std::string text =
            ui::fit_part(status_, status_name_, right - left - 80.0f, measure, ui::fit_name);
        const float width = measure(text);
        const float cx = right - width - 20.0f;
        // A card in the middle counts what comes from a server: the same
        // words beside it say nothing more.
        const float hidden = launch_progress_ && status_fetch_ ? tween::clamp01(launch_card_.value)
                                                               : note_over(cx - 8.0f, right);
        const float seen = std::min(shown, 1.0f) * (1.0f - std::max(hidden, exit_shown()));
        if (seen < 0.01f)
            return;
        list.push_opacity(seen);
        const float turn = context_.settings.reduced_motion ? 0.8f : clock_ * 4.0f;
        const Color accent = page_accent();
        list.ring(cx, 99.0f, 7.0f, 1.5f, accent.with_alpha(0.45f));
        list.circle(cx + std::cos(turn) * 7.0f, 99.0f + std::sin(turn) * 7.0f, 2.5f, accent);
        ui::text(list, fonts.semibold, text.c_str(), right, 105, 17, paint.page_text_muted(),
                 gfx::Align::right);
        if (status_progress_ >= 0.0f)
        {
            const Rect track = {right - width, 114.0f, width, 3.0f};
            list.rounded_rect(track, 1.5f, paint.page_text_muted().with_alpha(0.25f));
            list.rounded_rect(
                {track.x, track.y, track.w * std::clamp(status_progress_, 0.0f, 1.0f), track.h},
                1.5f, accent);
        }
        list.pop_opacity();
    }

    // The buttons that turn a tab row, either side of it: bright, with how
    // many, where tabs are out of view on that side; faint where there are
    // none. The count on the left goes above the button, or below it
    // (below: the row under the main one).
    void draw_tab_edges(gfx::DrawList &list, const ui::Painter &paint, const ui::TabBar &row,
                        ui::Button previous, ui::Button next, float size, bool below) const
    {
        const OnThePage page(list, paint.page_halo());
        const ui::Fonts &fonts = context_.fonts;
        const Rect bar = row.bounds();
        int left = 0;
        int right = 0;
        for (int i = 0; i < static_cast<int>(row.tabs().size()); ++i)
        {
            const Rect tab = row.tab_rect(fonts, i);
            if (tab.cx() < bar.x)
                ++left;
            else if (tab.cx() > bar.x + bar.w)
                ++right;
        }
        const float cy = bar.y + bar.h * 0.5f; // draw_button centres on it
        const auto edge = [&](ui::Button button, float x, int hidden, bool after)
        {
            list.push_opacity(hidden > 0 ? 1.0f : 0.35f);
            ui::draw_button(list, fonts, glyphs(true), button, x, cy, size);
            list.pop_opacity();
            if (hidden <= 0)
                return;
            const std::string more = "+" + std::to_string(hidden);
            const float w = ui::button_width(button, size);
            const float y = after ? cy + 7.0f : below ? cy + size * 0.95f : cy - size * 0.5f;
            ui::text(list, fonts.semibold, more.c_str(), after ? x + w + 10.0f : x + w * 0.5f, y,
                     after ? 20.0f : 16.0f, paint.page_text_muted(),
                     after ? gfx::Align::left : gfx::Align::center);
        };
        edge(previous, kMargin, left, false);
        edge(next, bar.x + bar.w + 12.0f, right, true);
    }

    // The active search, at the right of the tab row, with how to clear it.
    void draw_query(gfx::DrawList &list, const ui::Painter &paint) const
    {
        if (query_.empty())
            return;
        const OnThePage page(list, paint.page_halo());
        const ui::Fonts &fonts = context_.fonts;
        const float right = gfx::kVirtualWidth - kMargin;
        const float y = kTabsTop + 37.0f;
        float x = right;
        if (typing_ != Typing::search)
        {
            const float w = ui::button_width(ui::Button::circle, 30);
            ui::draw_button(list, fonts, glyphs(true), ui::Button::circle, right - w, y - 9, 30);
            x -= w + 12.0f;
        }
        // Up to R1 and the number of tabs it hides, whatever was typed.
        constexpr float kFrom = kMargin + kTabEdge + kTabsWidth + 120.0f;
        const auto quoted = [](std::string_view text) { return trf("“{0}”", {std::string(text)}); };
        const std::string label =
            quoted(ui::fit_text(query_, x - kFrom, [&](std::string_view text)
                                { return fonts.semibold.font->measure(quoted(text), 22.0f); }));
        ui::text(list, fonts.semibold, label.c_str(), x, y, 22, paint.page_text(),
                 gfx::Align::right);
    }

    // The category on a cover: a small coloured banner in its top-right corner.
    // ---- labels (orion/prefs.hpp, Label) ----

    // ORION's label for a kind of title: its id, what it is on, its text and
    // colour (the text is dark on every one).
    static constexpr std::uint32_t kLabelInk = 0x08101c;
    orion::LabelEntry builtin_label(const Title &title) const
    {
        if (title.is_rom())
        {
            const std::string name = library::short_system_name(title.system);
            std::string id;
            std::string text;
            for (const char c : name)
            {
                if (std::isalnum(static_cast<unsigned char>(c)) != 0)
                    id += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                text += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            }
            return {id, name, text, 0xcdb6ff, kLabelInk};
        }
        if (title.platform == library::Platform::ps4)
            return console_label("ps4");
        if (library::shelf_of(title) == library::Shelf::media)
            return console_label("media");
        if (library::shelf_of(title) == library::Shelf::homebrew)
            return console_label("homebrew");
        return console_label("ps5");
    }

    // ORION's label for one of the console's kinds of title; any other id
    // gives the PS5 games' one.
    static orion::LabelEntry console_label(std::string_view id)
    {
        if (id == "ps4")
            return {"ps4", tr("PS4 games"), "PS4", 0x8fb0ff, kLabelInk};
        if (id == "media")
            return {"media", tr("Media"), tr("MEDIA"), 0xffc94a, kLabelInk};
        if (id == "homebrew")
            return {"homebrew", tr("Homebrew"), tr("HOMEBREW"), 0x86efb4, kLabelInk};
        return {"ps5", tr("PS5 games"), tr("GAME"), 0x8fe3ff, kLabelInk};
    }

    // The tab a title belongs on: the one it was moved to, else its shelf
    // or its system's.
    std::string home_tab(const Title &title) const
    {
        if (const orion::CustomTab *placed = prefs_.placement(title.id))
            return "tab:" + placed->id;
        if (std::string shelf = prefs_.placed_shelf(title.id); !shelf.empty())
            return shelf;
        return title.is_rom() ? "sys:" + title.system : shelf_key_of(title);
    }

    // The label id a title wears: the one it was given, else its tab's
    // Default label; empty for ORION's own for it.
    std::string worn_label(const Title &title) const
    {
        if (std::string worn = prefs_.title_label(title.id); !worn.empty())
            return worn;
        return prefs_.tab_label(home_tab(title));
    }

    // One of ORION's labels by its id ("homebrew", "gba"); false for any
    // other. Covers ask for it every frame: no walk over the titles.
    bool builtin_by_id(const std::string &id, orion::LabelEntry *entry) const
    {
        if (id == "ps5" || id == "ps4" || id == "homebrew" || id == "media")
        {
            *entry = console_label(id);
            return true;
        }
        for (const library::System &system : context_.library.emulator.systems)
        {
            Title probe;
            probe.system = system.name;
            probe.rom = "x";
            if (const orion::LabelEntry known = builtin_label(probe); known.id == id)
            {
                *entry = known;
                return true;
            }
        }
        return false;
    }

    // The player's label on a title: one of their own it wears, else their
    // changes to the label of ORION's it wears; nullptr for ORION's as it is.
    // own_only: as if it wore nothing given (its tab's default still counts).
    const orion::Label *label_for(const Title &title, bool own_only = false) const
    {
        const std::string worn = own_only ? prefs_.tab_label(home_tab(title)) : worn_label(title);
        if (!worn.empty())
            if (const orion::Label *label = prefs_.label(worn); label != nullptr && label->custom)
                return label;
        return prefs_.label(base_label(title, own_only).id);
    }

    // ORION's label a title shows under any changes: another kind's when
    // given one (a homebrew app wearing GAME), else its own.
    orion::LabelEntry base_label(const Title &title, bool own_only = false) const
    {
        const std::string worn = own_only ? prefs_.tab_label(home_tab(title)) : worn_label(title);
        orion::LabelEntry entry;
        if (!worn.empty() && builtin_by_id(worn, &entry))
            return entry;
        return builtin_label(title);
    }

    // The label a cover wears: ORION's, with the player's text and colours over it.
    orion::LabelEntry banner_of(const Title &title, bool own_only = false) const
    {
        orion::LabelEntry banner = base_label(title, own_only);
        if (const orion::Label *label = label_for(title, own_only))
        {
            if (!label->text.empty())
                banner.text = label->text;
            if (label->fill != orion::kOwnColour)
                banner.fill = label->fill;
            if (label->ink != orion::kOwnColour)
                banner.ink = label->ink;
        }
        return banner;
    }

    // ORION's labels the library has titles for, for Settings: the console's
    // kinds first, then every system with games.
    std::vector<orion::LabelEntry> every_label() const
    {
        std::vector<orion::LabelEntry> out;
        const auto add = [&out](orion::LabelEntry entry)
        {
            for (const orion::LabelEntry &known : out)
            {
                if (known.id == entry.id)
                    return;
            }
            out.push_back(std::move(entry));
        };
        for (const Title &title : titles())
        {
            if (!title.is_rom())
                add(builtin_label(title));
        }
        std::sort(out.begin(), out.end(),
                  [](const orion::LabelEntry &a, const orion::LabelEntry &b)
                  {
                      const auto rank = [](const std::string &id) {
                          return id == "ps5" ? 0 : id == "ps4" ? 1 : id == "homebrew" ? 2 : 3;
                      };
                      return rank(a.id) < rank(b.id);
                  });
        for (const library::System &system : emulator_.systems)
        {
            if (system.games <= 0)
                continue;
            Title probe;
            probe.system = system.name;
            probe.rom = "x";
            if (probe.is_rom())
                add(builtin_label(probe));
        }
        return out;
    }

    std::vector<const orion::Label *> custom_labels() const
    {
        std::vector<const orion::Label *> out;
        for (const orion::Label &label : prefs_.labels)
        {
            if (label.custom)
                out.push_back(&label);
        }
        return out;
    }

    // Console…: the consoles of one maker, a page at a time.
    void open_machine_menu(int maker, app::Feedback &feedback, bool turning = false)
    {
        if (!turning)
            menu_page_ = 0;
        menu_maker_ = maker;
        std::vector<ui::MenuItem> all =
            orion::machines_of(maker, prefs_.title_systems.of(menu_title_));
        const int total = static_cast<int>(all.size()) - 1; // after Back…
        std::vector<ui::MenuItem> items;
        if (!turning || menu_page_ == 0)
            items.push_back(all.front());
        const auto [begin, end] = page_begin(items, PagedMenu::machine, total);
        for (int i = begin; i < end; ++i)
            items.push_back(all[static_cast<std::size_t>(i) + 1]);
        page_end(items, end, total);
        menu_.set_items(std::move(items));
        show_page(turning, feedback);
    }

    // The items of Console…; false for any other.
    bool machine_item(int tag, app::Feedback &feedback)
    {
        const std::span<const library::GameMachine> machines = library::game_machines();
        if (tag == kItemMachineMenu)
        {
            menu_.set_items(orion::machine_menu(prefs_.title_systems.of(menu_title_)));
            open_menu(feedback);
            return true;
        }
        if (tag >= kItemMachineMaker &&
            tag < kItemMachineMaker + static_cast<int>(library::machine_makers().size()))
        {
            open_machine_menu(tag - kItemMachineMaker, feedback);
            return true;
        }
        const bool own = tag == kItemMachineOwn;
        if (!own && (tag < kItemMachine || tag >= kItemMachine + static_cast<int>(machines.size())))
            return false;
        const Title *title = find_title(menu_title_);
        if (title == nullptr)
            return true;
        const library::GameMachine *machine =
            own ? nullptr : &machines[static_cast<std::size_t>(tag - kItemMachine)];
        prefs_.set_title_system(title->id,
                                machine != nullptr ? std::string(machine->system) : std::string());
        save_prefs();
        context_.machines_changed = true;
        // In the grid nothing of it is to be seen.
        show_note(true, machine != nullptr ? trf("{0} looks like a game for {1} now",
                                                 {title->name, std::string(machine->name)})
                                           : trf("{0} has its own case again", {title->name}));
        feedback.play(audio::Cue::place);
        return true;
    }

    // Label…: ORION's label for it, then the player's (the one it wears
    // marked Here) a page at a time, then New label….
    void open_label_menu(app::Feedback &feedback, bool turning = false)
    {
        if (!turning)
            menu_page_ = 0;
        const Title *title = find_title(menu_title_);
        if (title == nullptr)
            return;
        const bool several = selecting_ && !selected_.empty();
        // Ticked titles wear different labels: none is marked Here.
        const std::string worn = several ? std::string(1, '\x01') : prefs_.title_label(menu_title_);
        std::vector<ui::MenuItem> items;
        // Automatic: its tab's Default label, or ORION's for it.
        ui::MenuItem own = menu_item(
            several ? tr("Automatic") : trf("Automatic ({0})", {banner_of(*title, true).text}));
        own.tag = kItemLabelOwn;
        own.disabled = worn.empty();
        own.shortcut = worn.empty() ? tr("Here") : "";
        items.push_back(own);
        // ORION's labels for the console's kinds of title (GAME, PS4,
        // HOMEBREW, MEDIA): a homebrew app can wear GAME. Systems' labels
        // are for their own games.
        std::vector<ui::MenuItem> entries;
        const std::vector<orion::LabelEntry> builtins = every_label();
        std::size_t shown = 0;
        for (std::size_t i = 0; i < builtins.size() && shown < 4; ++i)
        {
            const std::string &id = builtins[i].id;
            if (id != "ps5" && id != "ps4" && id != "homebrew" && id != "media")
                continue;
            ++shown;
            const bool here = id == worn;
            const orion::Label *changed = prefs_.label(id);
            ui::MenuItem item = menu_item(
                changed != nullptr && !changed->text.empty() ? changed->text : builtins[i].text);
            item.tag = kItemLabelBuiltin + static_cast<int>(i);
            item.disabled = here;
            item.shortcut = here ? tr("Here") : "";
            entries.push_back(item);
        }
        const std::vector<const orion::Label *> labels = custom_labels();
        for (std::size_t i = 0; i < labels.size(); ++i)
        {
            const bool here = labels[i]->id == worn;
            ui::MenuItem item = menu_item(labels[i]->text);
            item.tag = kItemLabel + static_cast<int>(i);
            item.disabled = here;
            item.shortcut = here ? tr("Here") : "";
            entries.push_back(item);
        }
        const int total = static_cast<int>(entries.size());
        const auto [begin, end] = page_begin(items, PagedMenu::label, total);
        for (int i = begin; i < end; ++i)
            items.push_back(entries[static_cast<std::size_t>(i)]);
        page_end(items, end, total);
        ui::MenuItem line;
        line.separator = true;
        items.push_back(line);
        ui::MenuItem fresh = menu_item(tr("New label…"));
        fresh.tag = kItemNewLabel;
        items.push_back(fresh);
        menu_.set_items(std::move(items));
        show_page(turning, feedback);
    }

    // The label in a cover's top right corner, and where it stands. It keeps
    // inside the cover: one too long for it is set smaller, and what a
    // player's own may still have too much is cut.
    Rect draw_banner(ui::Canvas &canvas, const Rect &art, const Title &title) const
    {
        const orion::LabelEntry banner = banner_of(title);
        const Color colour = Color::rgb(banner.fill);
        const ui::FontRef &font = canvas.fonts.semibold;
        constexpr float kSize = 14.0f;
        constexpr float kTracking = 1.6f;
        constexpr float kEdge = 10.0f; // round the pill, and beside its text
        const auto measure = [&font](std::string_view text)
        { return font.font->measure(text, kSize, kTracking) + kTracking; };
        const float room = std::max(art.w - 4.0f * kEdge, 1.0f);
        const float fit = std::clamp(room / std::max(measure(banner.text), 1.0f), 0.75f, 1.0f);
        const std::string label = ui::fit_text(banner.text, room / fit + 0.5f, measure);
        const float width = measure(label) * fit + 2.0f * kEdge;
        const Rect pill{art.x + art.w - width - kEdge, art.y + kEdge, width, 26.0f};
        canvas.list.shadow({pill.x, pill.y + 3.0f, pill.w, pill.h}, 13.0f, 10.0f,
                           Color::rgb(0x000000, 0.35f));
        canvas.list.rounded_rect(pill, 13.0f, colour);
        ui::text(canvas.list, font, label.c_str(), pill.cx(),
                 pill.y + 13.0f + 5.5f * fit, // capitals stand in the middle
                 kSize * fit, Color::rgb(banner.ink), gfx::Align::center, kTracking * fit);
        return pill;
    }

    // The focused cover's ring: light whose colour drifts slowly through the
    // spectrum, with a second, shifted hue just inside it so the two blend.
    void draw_aurora_ring(gfx::DrawList &list, const Rect &art, float radius, float focus) const
    {
        const float time = context_.settings.reduced_motion ? 0.0f : clock_;
        const float hue = std::fmod(time * 0.05f, 1.0f);
        const Color outer = hsv(hue, 0.55f, 1.0f);
        const Color inner = hsv(std::fmod(hue + 0.22f, 1.0f), 0.5f, 1.0f);
        list.bordered_rect(art.inset(-5.0f), radius + 5.0f, Color::rgb(0x000000, 0.0f), 3.0f,
                           outer.with_alpha(0.95f * focus));
        list.bordered_rect(art.inset(-1.5f), radius + 1.5f, Color::rgb(0x000000, 0.0f), 1.5f,
                           inner.with_alpha(0.7f * focus));
    }

    // A case as its system's are made: the plastic's colour all round, a
    // header across the top of the sleeve with the system's name, the cover
    // under it. Drawn, not copied: plain type, no printed logos. Homebrew
    // wears ORION's own night sky and ring.
    struct CaseBand
    {
        Color rim;  // the plastic
        Color fill; // the sleeve's header
        Color ink;
        std::string label;
        bool orion = false;
        // A console case as it is moulded: a squarer shell, the clips along
        // its top and bottom edges, a rule under the header and the name set
        // wide, as the console's own cases print it.
        bool console = false;
        Color rule{0.0f, 0.0f, 0.0f, 0.0f}; // under the header; alpha 0: none
        // Its system's sleeves have such a header themselves, so a scan of all
        // of a front has it as well.
        bool printed = false;
    };
    // The header as ORION draws it, with the player's label over it.
    CaseBand case_band(const Title &title) const
    {
        CaseBand band = case_band_own(title);
        // Another kind's label of ORION's: its text and colours on the band.
        if (orion::LabelEntry other = base_label(title); other.id != builtin_label(title).id)
        {
            band.label = other.text;
            band.fill = Color::rgb(other.fill);
            band.ink = Color::rgb(other.ink);
        }
        if (const orion::Label *label = label_for(title))
        {
            if (!label->text.empty())
                band.label = label->text;
            if (label->fill != orion::kOwnColour)
                band.fill = Color::rgb(label->fill);
            if (label->ink != orion::kOwnColour)
                band.ink = Color::rgb(label->ink);
        }
        return band;
    }
    CaseBand case_band_own(const Title &title) const
    {
        const std::string &system = library::look_system(title);
        if (system.empty() && library::shelf_of(title) == library::Shelf::homebrew)
        {
            // ORION's night whatever the theme, whose accent may be dark too.
            const Color night = Color::rgb(0x0b0e20);
            return {Color::rgb(0x161a3d), night, ui::readable(theme_.accent, night, 4.5f),
                    tr("HOMEBREW"), true};
        }
        if (system.empty() && library::shelf_of(title) == library::Shelf::media)
            return {Color::rgb(0x202228), Color::rgb(0xffc94a), Color::rgb(0x1a1204), tr("MEDIA")};
        if (system.empty() && title.platform == library::Platform::ps4)
        {
            CaseBand band{Color::rgb(0x1f56c8), Color::rgb(0x003087), Color::rgb(0xffffff), "PS4"};
            band.console = true;
            band.rule = Color::rgb(0x001b52);
            return band;
        }
        if (system.empty())
        {
            CaseBand band{Color::rgb(0x1d5fe0), Color::rgb(0xfbfbfc), Color::rgb(0x0a0b0d), "PS5"};
            band.console = true;
            band.rule = Color::rgb(0x0b2f8a);
            return band;
        }
        std::string name = library::short_system_name(system);
        for (char &c : name)
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        struct Known
        {
            std::string_view system; // the libretro database name
            std::uint32_t rim;
            std::uint32_t fill;
            std::uint32_t ink;
            bool printed = false; // CaseBand::printed
        };
        constexpr Known kKnown[] = {
            {"Sony - PlayStation", 0x14161b, 0x22252b, 0xffffff},
            {"Sony - PlayStation 2", 0x14161b, 0x0d0f14, 0xffffff, true},
            {"Sony - PlayStation 3", 0x14161b, 0x101216, 0xffffff, true},
            {"Sony - PlayStation Portable", 0x14161b, 0x1b1d22, 0xffffff, true},
            {"Sony - PlayStation Vita", 0x1d5fe0, 0x1f6fd0, 0xffffff, true},
            {"Nintendo - GameCube", 0x16171c, 0x4a3b8c, 0xffffff, true},
            {"Nintendo - Wii", 0xe9edf2, 0xeef1f5, 0x1f5fc0, true},
            {"Nintendo - Wii U", 0x1d7fd0, 0x1470b4, 0xffffff, true},
            {"Nintendo - Switch", 0x14161b, 0xd5121e, 0xffffff, true},
            {"Nintendo - Switch 2", 0xb8111a, 0xd5121e, 0xffffff, true},
            {"Nintendo - Nintendo Entertainment System", 0x16171c, 0x9b1c1c, 0xffffff},
            {"Nintendo - Family Computer Disk System", 0x16171c, 0x8a1f2b, 0xffe9a8},
            {"Nintendo - Super Nintendo Entertainment System", 0x16171c, 0x5f6278, 0xffffff},
            {"Nintendo - Nintendo 64", 0x16171c, 0x2b2b2b, 0xffffff},
            {"Nintendo - Game Boy", 0x16171c, 0x5e6a33, 0xffffff},
            {"Nintendo - Game Boy Color", 0x16171c, 0x5b6b2c, 0xffffff},
            {"Nintendo - Game Boy Advance", 0x16171c, 0x3a3c9a, 0xffffff},
            {"Nintendo - Virtual Boy", 0x16171c, 0x8c1019, 0xffffff},
            {"Nintendo - Nintendo DS", 0x16171c, 0xd9dce3, 0x111111},
            {"Nintendo - Nintendo 3DS", 0xd8dbe1, 0xc8242b, 0xffffff},
            {"Microsoft - Xbox", 0x5aa82c, 0x2c6a1f, 0xffffff, true},
            {"Microsoft - Xbox 360", 0x3f9a2e, 0x347a27, 0xffffff, true},
            {"Sega - Mega Drive - Genesis", 0x16171c, 0x151515, 0xffffff},
            {"Sega - Master System - Mark III", 0x16171c, 0x9c1f27, 0xffffff},
            {"Sega - Game Gear", 0x16171c, 0x1c2b55, 0xffffff},
            {"Sega - Saturn", 0x16171c, 0x26365e, 0xffffff},
            {"Sega - Mega-CD - Sega CD", 0x16171c, 0x1c3f7c, 0xffffff},
            {"Sega - Dreamcast", 0x16171c, 0xe9ebef, 0xc2410c},
            {"Sega - 32X", 0x16171c, 0x1b1b1f, 0xffd24a},
            {"NEC - PC Engine - TurboGrafx 16", 0x16171c, 0xb3400f, 0xffffff},
            {"NEC - PC Engine CD - TurboGrafx-CD", 0x16171c, 0xb3400f, 0xffffff},
            {"SNK - Neo Geo CD", 0x16171c, 0x12447f, 0xffffff},
        };
        for (const Known &known : kKnown)
        {
            if (system != known.system)
                continue;
            CaseBand band{Color::rgb(known.rim), Color::rgb(known.fill), Color::rgb(known.ink),
                          name};
            band.printed = known.printed;
            return band;
        }
        return {Color::rgb(0x16171c), Color::rgb(0x4b3fa6), Color::rgb(0xffffff), name};
    }

    // A cover filled into drawn (trimmed evenly at the edges that differ), or
    // its colours and monogram centred in cover when it has no picture yet.
    void draw_cover_art(ui::Canvas &canvas, const Rect &drawn, const Rect &cover,
                        const ui::CardItem &item, const Title &title, float radius) const
    {
        gfx::DrawList &list = canvas.list;
        const auto [texture, uv] = cover_crop(item, title, drawn.w / std::max(drawn.h, 1.0f));
        if (texture == 0)
        {
            list.gradient_rect(drawn, radius, item.top, item.bottom);
            draw_monogram(canvas, cover, item, cover.w);
            return;
        }
        list.image(texture, drawn, uv, Color::rgb(0xffffff), radius);
    }

    // A cover's letters, for a title with no picture yet.
    // They take no more than most of `room`, the width there is for them: two
    // wide letters are as wide as a narrow case, and a turned one is narrower.
    static void draw_monogram(ui::Canvas &canvas, const Rect &cover, const ui::CardItem &item,
                              float room)
    {
        const std::string letters = orion::monogram(item.title, *canvas.fonts.display.font);
        float size = cover.h * 0.3f;
        const float wide = canvas.fonts.display.font->measure(letters, size);
        size *= std::min(1.0f, room * 0.8f / std::max(wide, 1.0f));
        ui::text(canvas.list, canvas.fonts.display, letters.c_str(), cover.cx(),
                 cover.y + cover.h * 0.5f + size * 0.4f, size, Color::rgb(0xffffff, 0.9f),
                 gfx::Align::center);
    }

    // A title's cover as it is loaded now: the sharp copy where the app has
    // made one (Context::sharp_icons), else the grid's small one.
    struct Cover
    {
        std::uint32_t texture = 0; // 0: it has no picture yet
        Rect uv = gfx::kFullUv;
        float aspect = 1.0f; // width over height
    };
    static Cover cover_of(const ui::CardItem &item, const Title &title)
    {
        if (title.sharp_texture != 0 && title.sharp_height > 0)
            return {title.sharp_texture, gfx::kFullUv,
                    static_cast<float>(title.sharp_width) / static_cast<float>(title.sharp_height)};
        return {item.texture, item.uv, std::max(0.2f, item.image_aspect)};
    }

    // A jewel case's cover is its square booklet, beside the hinge. One wider
    // than this lies over the whole lid: a scan of all of the front, a card as
    // wide as the case (a Mega-CD game's in Europe; many are kept with the
    // spines at both its ends), or a booklet that was not scanned square.
    static constexpr float kOverLid = 1.075f;
    static bool over_lid(const library::CaseShape &made, float cover)
    {
        return made.kind == library::CaseKind::jewel && cover > kOverLid;
    }
    // A cover with its console's name on it, on a system where ORION's picture
    // of the case has that in another place: a PS1 one with the black strip of
    // America's booklets; and a scan of the whole front of an Xbox or a PS3
    // game. The Xbox's strip is taller than the picture's, and the PS3's went
    // from the left edge to the top in 2009: over the later ones the picture
    // cut off the first letters of their titles.
    static bool names_its_machine(const Title &title)
    {
        if (!library::shows_box_art(title))
            return false;
        const std::string &system = library::look_system(title);
        if (system == "Sony - PlayStation")
            return title.side_strip;
        return (system == "Sony - PlayStation 3" || system == "Microsoft - Xbox") &&
               library::shows_whole_front(library::case_shape(title), icon_shape(title));
    }
    // A title's picture, width over height; 0 without one.
    static float icon_shape(const Title &title)
    {
        return static_cast<float>(title.icon_width) /
               static_cast<float>(std::max(title.icon_height, 1));
    }

    // The picture a cover shows and the part of it that fills a frame of
    // the given shape (width over height), trimmed evenly at the edges that
    // differ. Texture 0: it has no picture yet.
    static std::pair<std::uint32_t, Rect> cover_crop(const ui::CardItem &item, const Title &title,
                                                     float shape)
    {
        const Cover cover = cover_of(item, title);
        if (cover.texture == 0)
            return {0u, gfx::kFullUv};
        const float picture = cover.aspect;
        Rect uv = cover.uv;
        if (picture > shape)
        {
            const float keep = shape / picture;
            uv.x += uv.w * (1.0f - keep) * 0.5f;
            uv.w *= keep;
        }
        else
        {
            const float keep = picture / shape;
            uv.y += uv.h * (1.0f - keep) * 0.5f;
            uv.h *= keep;
        }
        return {cover.texture, uv};
    }

    // The picture there is of this title's case: the player's
    // (<state_dir>/cases) or ORION's. ORION's is of the case most of its
    // system's games came in, with the console's name where most covers have
    // it. A cover that has it elsewhere would show two (names_its_machine), a
    // wide one would be drawn out tall in what a PS1 case's strip leaves, and
    // a long box is no jewel case: they stand in ORION's own.
    const library::CaseTemplate *case_template(const Title &title) const
    {
        const library::CaseTemplate *shell = case_picture(title);
        if (shell == nullptr || !shell->sleeve)
            return shell;
        const library::CaseShape made = library::case_shape(title);
        const std::string &system = library::look_system(title);
        const bool own = names_its_machine(title) || over_lid(made, icon_shape(title)) ||
                         (!system.empty() && made.kind != library::case_shape_of(system).kind);
        return own ? nullptr : shell;
    }
    // The picture its console's cases have, whether or not this one is shown
    // in it.
    const library::CaseTemplate *case_picture(const Title &title) const
    {
        if (context_.library.cases.empty() || !prefs_.case_pictures)
            return nullptr;
        std::string alias;
        const std::string key = library::case_key(title, &alias);
        for (const library::CaseTemplate &shell : context_.library.cases)
        {
            if (shell.key == key || (!alias.empty() && shell.key == alias))
                return &shell;
        }
        return nullptr;
    }

    // What a case picture shows in its window: the cover, or 0 for a game
    // without one (its colours and letters go into window), the part of it
    // (uv) and where that lies (at). Over a window that rises beside its
    // middle, bare is what the cover does not fill: a blank sleeve.
    struct InWindow
    {
        Rect window;
        std::uint32_t texture = 0;
        Rect uv;
        Rect at;
        Rect bare;
    };

    // A cover whole in the window of a case picture drawn at `on`, filling it
    // as a printed sleeve fills its case. Cropped, a cover of another shape
    // lost what was near its edges (a square PS5 icon its sides, a wide GBA
    // box most of them), often the game's title; fitted inside a dimmed copy,
    // it read as two pictures with a bar between them. So it is scaled to the
    // window.
    // A scan of a whole box (a PS2 or Xbox 360 cover with its header band)
    // has the case's shape rather than the window's: of that, only what the
    // picture leaves clear shows, or its header would show twice, the case's
    // and its own. A poster (SteamGridDB's are narrower than any case) has no
    // header: as much of it is left out, half at its top and half at its
    // foot, or a title near its top was cut through.
    InWindow cover_in_window(const ui::CardItem &item, const Title &title,
                             const library::CaseTemplate &shell, const Rect &on) const
    {
        InWindow in;
        in.window = {on.x + shell.window_x * on.w, on.y + shell.window_y * on.h,
                     shell.window_w * on.w, shell.window_h * on.h};
        in.at = in.window;
        const float rise = shell.window_rise * on.h;
        in.bare = {in.window.x, in.window.y - rise, in.window.w, rise};
        const Cover cover = cover_of(item, title);
        if (cover.texture == 0 || shell.window_h <= 0.0f)
        {
            std::tie(in.texture, in.uv) =
                cover_crop(item, title, in.window.w / std::max(in.window.h, 1.0f));
            return in;
        }
        const float picture = cover.aspect;
        // By the case as it is made, not by the picture's pixels. A jewel
        // case holds a booklet, whatever shape that was scanned in: taken for
        // a scan with the hinge in it, a wide one lost the first letters of
        // its title.
        const library::CaseShape made = library::case_shape(title);
        const float whole = made.width / made.height;
        const float framed = whole * shell.window_w / shell.window_h;
        Rect uv = cover.uv;
        if (made.kind != library::CaseKind::jewel &&
            std::abs(std::log(picture / whole)) < std::abs(std::log(picture / framed)))
        {
            uv.x += shell.window_x * uv.w;
            uv.w *= shell.window_w;
            if (picture < whole && !library::shows_whole_front(made, picture))
            {
                uv.y += (1.0f - shell.window_h) * 0.5f * uv.h;
                uv.h *= shell.window_h;
            }
            else
            {
                uv.y += (shell.window_y - shell.window_rise) * uv.h;
                uv.h *= shell.window_h + shell.window_rise;
                in.at = {in.window.x, in.bare.y, in.window.w, in.window.h + rise};
                in.bare = {};
            }
        }
        // An older Game Boy Advance box (libretro's scans, nearly square) has
        // its band down the left fifth instead: the case's header stands for it.
        else if (picture > 0.85f && picture < 1.2f && title.is_rom() &&
                 library::short_system_name(title.system) == "GBA")
        {
            uv.x += uv.w * kGbaBand;
            uv.w *= 1.0f - kGbaBand;
        }
        in.texture = cover.texture;
        in.uv = uv;
        return in;
    }

    // How a case stands that is not on a shelf, where its place says that: how
    // far it is turned, and how much there is to see of what the page puts on
    // it (its star).
    struct CaseStance
    {
        float turn = 0.0f;
        float marks = 1.0f;
    };

    // How dark a case is by its distance from the one in focus. It is no fade:
    // that would show each of its layers through the one above, and the stars
    // of the page through them all.
    float night_over(const Rect &art) const
    {
        const float away = std::fabs(art.cx() - gfx::kVirtualWidth * 0.5f) / (art.w + 70.0f);
        return std::min(0.3f * away, 0.8f);
    }

    // The plastic of a flat case whose sleeve is shorter than it, seen above
    // and below that.
    void draw_clear_plastic(gfx::DrawList &list, const Rect &art, float radius, const Title &title,
                            const library::CaseShape &made) const
    {
        CaseFace face;
        face.shape = made;
        const Color rims = face.rims();
        list.rounded_rect(art, radius, case_band_own(title).rim);
        list.gradient_rect(art, radius, rims, gfx::mix(rims, Color::rgb(0x000000), 0.12f));
        list.bordered_rect(art, radius, Color::rgb(0x000000, 0.0f), 1.5f,
                           Color::rgb(0xffffff, 0.28f));
    }

    // A game in a case picture: the cover in its window, the picture over it
    // (or under it, for a flat window), both drawn to the case as it is made
    // (case_place), whatever the picture's own shape. ORION's pictures are of
    // the sleeve: where that is shorter than its case, as the PS3's is, the
    // plastic shows above and below it, and the cover is not squeezed.
    static constexpr float kEdge = 5.0f; // no more of the moulding (mm) is only its edge
    void draw_case_template(ui::Canvas &canvas, const Rect &art, const ui::CardItem &item,
                            const Title &title, const library::CaseTemplate &shell, float focus,
                            float light) const
    {
        gfx::DrawList &list = canvas.list;
        constexpr float kRadius = 7.0f;
        const bool aurora = shown_.chrome.focus == orion::FocusRing::aurora && focus > 0.01f;
        if (aurora)
        {
            const float time = context_.settings.reduced_motion ? 0.0f : clock_;
            const Color glow = hsv(std::fmod(time * 0.05f, 1.0f), 0.55f, 1.0f);
            list.glow(art, kRadius, 30.0f * focus, glow.with_alpha(0.5f * focus));
        }
        const library::CaseShape made = library::case_shape(title);
        Rect on = art;
        list.push_light(light);
        if (shell.sleeve && made.rim_ends > kEdge)
        {
            draw_clear_plastic(list, art, kRadius, title, made);
            const float bare = std::round(made.rim_ends * art.h / made.height);
            on = {art.x, art.y + bare, art.w, art.h - 2.0f * bare};
        }
        const InWindow in = cover_in_window(item, title, shell, on);
        const Rect &window = in.window;
        // A clear window shows the cover through the picture; a flat one
        // (no transparency in the file) has it laid over the picture.
        if (shell.window_solid)
            list.image(shell.texture, on, gfx::kFullUv, Color::rgb(0xffffff));
        if (in.bare.h > 0.0f)
            list.rounded_rect(in.bare, 0.0f, Color::rgb(0xffffff));
        if (in.texture != 0)
            list.image(in.texture, in.at, in.uv, Color::rgb(0xffffff), 0.0f);
        else // its colours and letters
        {
            list.push_clip(window);
            draw_cover_art(canvas, window, window, item, title, 0.0f);
            list.pop_clip();
        }
        if (!shell.window_solid)
            list.image(shell.texture, on, gfx::kFullUv, Color::rgb(0xffffff));
        list.pop_light();
        if (favourite_of(title.id))
        {
            const float r = std::max(16.0f, art.w * 0.06f);
            const float cx = window.x + window.w - r - 12.0f;
            const float cy = window.y + r + 12.0f;
            list.circle(cx, cy, r, Color::rgb(0x0b0e20, 0.72f));
            list.star(cx, cy, r * 0.72f, Color::rgb(0xffc94a));
        }
        if (aurora)
            draw_aurora_ring(list, art, kRadius, focus);
    }

    // ---- 3D cases ----

    // The focused case turned round to show its back (Down): flip_ is its
    // turn now (0 to kHalfTurn), flip_id_ the title it belongs to.
    static constexpr float kHalfTurn = 3.14159265f;

    bool flipped_ = false;
    float flip_ = 0.0f;
    std::string flip_id_;
    // The right stick across, -1..1, as handle() last saw it; stale (not
    // fresh) once update() has used it, so a menu over the shelf lets go.
    float stick_turn_ = 0.0f;
    bool stick_fresh_ = false;

    // How far a title's case is turned round by the player.
    float turned(const std::string &id) const
    {
        return id == flip_id_ ? flip_ : 0.0f;
    }
    // The light round a case is as large as its front, and lies under it: a
    // case that is turning, narrower than that, has none.
    static float facing_light(float turn)
    {
        return tween::smoothstep((std::fabs(std::cos(turn)) - 0.9f) / 0.1f);
    }
    // And with that how far one on the shelf is. The one in focus faces the
    // player; the others turn their fronts toward the middle, a neighbour
    // (about 500 px off it) by more than half a right angle: at its true depth
    // a case's spine shows only when turned that far. Following the case's
    // place, the turn eases as the shelf slides.
    float turn_on_shelf(const Rect &place, const std::string &id) const
    {
        const float from_middle = place.cx() - gfx::kVirtualWidth * 0.5f;
        return turned(id) - std::clamp(from_middle / 520.0f, -1.0f, 1.0f) * 0.95f;
    }

    // Every 3D case turns round to its back: its full cover's when it has
    // one, else one laid out from its front (draw_printed_back).
    bool can_flip(const Title &) const
    {
        return prefs_.cases_3d;
    }

    // The case the shelf is laid out for (library::shelf_case).
    library::ShelfCase shelf_case() const
    {
        std::vector<const Title *> shelf;
        shelf.reserve(cases_.items().size());
        for (const ui::CardItem &item : cases_.items())
            shelf.push_back(&titles()[static_cast<std::size_t>(item.tag)]);
        return library::shelf_case(shelf);
    }

    // How much wider than its place on the shelf that case stands: 0 for a
    // disc's, which has the shape of one, 1 for as wide as a case gets there
    // (case_place).
    float wider_than_a_place(const library::ShelfCase &made) const
    {
        if (!prefs_.cases_3d || made.height <= 0.0f)
            return 0.0f;
        const float places = made.width / (made.height * cases_.style.card.art_aspect);
        return tween::clamp01((places - 1.0f) / (kWidestCase - 1.0f));
    }

    // The scale of the shelf, by the height of that case, and how wide its
    // cases are, as they are shown (both ease to new ones); where they go, and
    // what that was found for (update_cases).
    float shelf_mm_ = 190.0f;
    float shelf_wide_ = 0.0f;
    library::ShelfCase shelf_to_{135.0f, 190.0f};
    std::size_t shelf_count_ = 0;
    int shelf_first_ = -1;
    int shelf_last_ = -1;

    // A case as a box on the shelf (orion/case_box.hpp).
    using CaseBox = orion::CaseBox;

    // A side of a moulded case is rounded where it meets the front and the
    // back: darker toward both, a line of light along the curve nearer the
    // front. Strips of one shade each, a side being a few pixels wide.
    static void round_side(gfx::DrawList &list, const CaseBox &box, float x, bool left, float y0,
                           float y1)
    {
        struct Strip
        {
            float from;
            float to;
            std::uint32_t colour;
            float alpha;
        };
        constexpr Strip kStrips[] = {
            {0.0f, 0.08f, 0x000000, 0.42f},  {0.08f, 0.18f, 0x000000, 0.2f},
            {0.24f, 0.34f, 0xffffff, 0.16f}, {0.34f, 0.42f, 0xffffff, 0.07f},
            {0.8f, 0.9f, 0x000000, 0.2f},    {0.9f, 1.0f, 0x000000, 0.45f},
        };
        const float d = box.depth;
        for (const Strip &strip : kStrips)
        {
            const Color shade = Color::rgb(strip.colour, strip.alpha);
            box.side(list, x, left, d * strip.from, d * strip.to, y0, y1, 0u, gfx::kFullUv, shade,
                     Color::rgb(strip.colour, strip.alpha * 0.6f));
        }
    }

    // The spine of a sleeve nobody scanned: one colour, the cover's own
    // along the edge it folds at (library::edge_colour), a little darker
    // toward the foot, and the title's name on it (draw_side_name). A slice
    // of the picture pulled across it smears. Before the cover is decoded,
    // the title's own colours.
    static std::pair<Color, Color> spine_ink(const Title &title, const ui::CardItem &item)
    {
        const Color dark = Color::rgb(0x000000);
        if (!title.edge_known)
            return {gfx::mix(item.top, dark, 0.35f), gfx::mix(item.bottom, dark, 0.35f)};
        const Color print = Color::rgb(title.edge_colour);
        return {gfx::mix(print, dark, 0.22f), gfx::mix(print, dark, 0.4f)};
    }

    // A title's name along the side of its case, read downward as names on
    // spines are: `ink` is the side's colours, `on` where on it the name
    // goes, x the depths and y the heights. It fades out as the side turns
    // away: of one a few pixels wide it would be a flicker.
    void draw_side_name(ui::Canvas &canvas, const CaseBox &box, float x, bool left, const Rect &on,
                        const std::string &name, const std::pair<Color, Color> &ink) const
    {
        const float heads = left ? on.x : on.x + on.w;
        const float feet = left ? on.x + on.w : on.x;
        const float seen = std::fabs(box.at(x, on.cy(), feet).x - box.at(x, on.cy(), heads).x);
        const float clear = std::clamp((seen - 6.0f) / 6.0f, 0.0f, 1.0f);
        if (clear <= 0.0f || name.empty())
            return;
        // Laid out on a sheet as long as the side is high, which is then
        // pulled over it: the letters stand toward the right on either side.
        const gfx::Font &font = *canvas.fonts.semibold.font;
        const float room = on.h * 0.9f;
        float size = std::min(on.w * 0.56f, on.h * 0.075f);
        size *= std::clamp(room / std::max(font.measure(name, size), 1.0f), 0.72f, 1.0f);
        const std::string shown = ui::fit_name(name, room, [&](std::string_view text)
                                               { return font.measure(text, size); });
        const Color ground = gfx::mix(ink.first, ink.second, 0.5f);
        const Color letters = ui::readable(Color::rgb(0xffffff), ground, 3.0f);
        const gfx::Point corners[4] = {box.at(x, on.y, heads), box.at(x, on.y + on.h, heads),
                                       box.at(x, on.y + on.h, feet), box.at(x, on.y, feet)};
        canvas.list.push_plane({0.0f, 0.0f, on.h, on.w}, corners);
        ui::text(canvas.list, canvas.fonts.semibold, shown, on.h * 0.5f, on.w * 0.5f + size * 0.36f,
                 size, letters.with_alpha(0.9f * clear), gfx::Align::center);
        canvas.list.pop_plane();
    }

    // The back of a sleeve nobody scanned, laid out as backs are from what
    // the front gives: a part of the cover, large and dark, behind its name
    // and three pictures cut from it, lines where the words go, and a pale
    // band along the bottom with a rating box and a barcode. `inner` is the
    // sleeve on the unturned front (its x runs from the opening side, which
    // the back shows on the left).
    void draw_printed_back(ui::Canvas &canvas, const CaseBox &box, const Rect &inner,
                           const ui::CardItem &item, const Title &title, float shape) const
    {
        gfx::DrawList &list = canvas.list;
        const float d = box.depth;
        // A rectangle of the back, in fractions of the sleeve from its top
        // left as the back shows it.
        const auto place = [&](float u, float v, float w, float h, std::uint32_t texture,
                               const Rect &uv, Color top, Color bottom)
        {
            const float xa = inner.x + inner.w * u;
            const float xb = inner.x + inner.w * (u + w);
            const float ya = inner.y + inner.h * v;
            const float yb = inner.y + inner.h * (v + h);
            const gfx::Point q[4] = {box.at(xa, ya, d), box.at(xb, ya, d), box.at(xb, yb, d),
                                     box.at(xa, yb, d)};
            list.quad(texture, q, uv, top, bottom);
        };
        const auto fill = [&](float u, float v, float w, float h, Color colour)
        { place(u, v, w, h, 0u, gfx::kFullUv, colour, colour); };
        const Color dark = Color::rgb(0x000000);
        const Color white = Color::rgb(0xffffff);
        const auto [texture, uv] = cover_crop(item, title, shape);
        // Its middle, half as large again: not the front once more.
        if (texture != 0)
            place(0.0f, 0.0f, 1.0f, 1.0f, texture,
                  {uv.x + uv.w * 0.2f, uv.y + uv.h * 0.24f, uv.w * 0.6f, uv.h * 0.6f},
                  Color::rgb(0x4a4a4a), Color::rgb(0x262626));
        else
            fill(0.0f, 0.0f, 1.0f, 1.0f, gfx::mix(item.bottom, dark, 0.55f));
        fill(0.0f, 0.0f, 1.0f, 1.0f, Color::rgb(0x06070d, 0.35f));
        // Its name, then three pictures: parts of the cover.
        const float size = inner.h * 0.044f;
        const Rect head{inner.x + inner.w * 0.08f, inner.y + inner.h * 0.045f, inner.w * 0.84f,
                        inner.h * 0.1f};
        const float name_w = std::fabs(head.w);
        const ui::ParagraphLines name =
            ui::name_lines(canvas.fonts.semibold, title.name, size, name_w, 2);
        float longest = 1.0f;
        for (const std::string &line : name.lines)
            longest = std::max(longest, canvas.fonts.semibold.font->measure(line, size));
        // Upright and level while the back is seen turned: as large as there
        // is room for it, in the middle of what is left above the pictures.
        const float seen = box.room(head.x, head.x + head.w, head.cy(), d);
        float fit = std::min(1.0f, seen / std::max(name_w, 1.0f));
        const CaseBox::Strip strip = box.level(head, 0.0f, longest * fit, d);
        fit = std::min(fit, std::max((strip.bottom - strip.top) / head.h, 0.1f));
        const CaseBox::Strip there = box.level(head, 0.0f, longest * fit, d);
        const float name_y =
            inner.y + inner.h * 0.085f + ((there.top + there.bottom) * 0.5f - head.cy()) / fit;
        box.push_at(list, head.x, head.cy(), d, fit);
        list.push_opacity(box.legible());
        ui::paragraph(list, canvas.fonts.semibold, name, head.x,
                      name.lines.size() > 1 ? name_y : name_y + size * 0.6f, size, size * 1.15f,
                      Color::rgb(0xffffff, 0.92f));
        list.pop_opacity();
        list.pop_transform();
        for (int i = 0; i < 3; ++i)
        {
            const float u = 0.08f + static_cast<float>(i) * 0.29f;
            fill(u - 0.006f, 0.155f, 0.262f, 0.17f, Color::rgb(0xffffff, 0.9f));
            if (texture != 0)
                place(u, 0.16f, 0.25f, 0.16f, texture,
                      {uv.x + uv.w * (0.1f + 0.27f * static_cast<float>(i)),
                       uv.y + uv.h * (0.22f + 0.14f * static_cast<float>(i)), uv.w * 0.34f,
                       uv.h * 0.2f},
                      white, white);
            else
                place(u, 0.16f, 0.25f, 0.16f, 0u, gfx::kFullUv, item.top, item.bottom);
        }
        // The words: lines of uneven length, in two paragraphs.
        constexpr float kLines[] = {0.84f, 0.8f,  0.83f, 0.62f, 0.0f,
                                    0.82f, 0.78f, 0.84f, 0.7f,  0.4f};
        float v = 0.39f;
        for (const float length : kLines)
        {
            if (length > 0.0f)
                fill(0.08f, v, length, 0.011f, Color::rgb(0xffffff, 0.5f));
            v += 0.028f;
        }
        // Small print in three columns, then the pale band.
        for (int column = 0; column < 3; ++column)
        {
            for (int row = 0; row < 3; ++row)
                fill(0.08f + static_cast<float>(column) * 0.29f,
                     0.7f + static_cast<float>(row) * 0.02f, row == 2 ? 0.14f : 0.24f, 0.007f,
                     Color::rgb(0xffffff, 0.3f));
        }
        fill(0.0f, 0.8f, 1.0f, 0.2f, Color::rgb(0xe9ebef));
        // A rating box, the small print beside it, and the barcode.
        fill(0.06f, 0.83f, 0.1f, 0.14f, Color::rgb(0x15171c));
        fill(0.068f, 0.838f, 0.084f, 0.09f, Color::rgb(0xe9ebef));
        fill(0.085f, 0.855f, 0.05f, 0.056f, Color::rgb(0x15171c));
        for (int row = 0; row < 5; ++row)
            fill(0.2f, 0.84f + static_cast<float>(row) * 0.024f, row == 4 ? 0.2f : 0.36f, 0.008f,
                 Color::rgb(0x15171c, 0.45f));
        fill(0.66f, 0.83f, 0.28f, 0.14f, white);
        constexpr float kBars[] = {0.006f, 0.012f, 0.005f, 0.009f, 0.005f, 0.014f, 0.006f,
                                   0.005f, 0.011f, 0.006f, 0.013f, 0.005f, 0.008f, 0.006f};
        float u = 0.68f;
        for (const float bar : kBars)
        {
            fill(u, 0.845f, bar, 0.1f, Color::rgb(0x0b0c10));
            u += bar + 0.006f;
        }
    }

    // The launch scene over everything: the case that opens in it is the one
    // the shelf shows.
    void draw_launch_scene(ui::Canvas &canvas) const
    {
        orion::LaunchScene::FrontPainter front;
        orion::LaunchScene::CasePainter closed;
        if (const Title *title = find_title(launch_scene_id_))
        {
            front = [this, &canvas, title, face = case_face(*title)](const CaseBox &box,
                                                                     const Rect &art, float px)
            { draw_case_front(canvas, box, art, px, face, launch_scene_item_, *title); };
            // As the page draws it, with the ring and the light it has on the
            // shelf, which fade on the way. A flat one is another picture of
            // the case than the one that opens: that comes over it.
            const float ring = one_row() || !on_covers() ? 0.0f : 1.0f;
            const float across = std::max(library::case_shape(*title).width, 1.0f);
            ui::CardItem item = launch_scene_item_;
            item.tag = static_cast<int>(title - titles().data());
            closed = [this, &canvas, &front, item, ring,
                      across](const orion::LaunchScene::Stand &at, float on_page)
            {
                const ui::CarouselStyle &shelf = cases_.style;
                const float lit = ring * on_page;
                ui::draw_card_halo(canvas, shelf, shelf.card, at.front, item.accent,
                                   lit * facing_light(at.turn));
                draw_case(canvas, at.front, item, lit, CaseStance{at.turn, on_page});
                ui::draw_card_ring(canvas, shelf, shelf.card, at.front, lit);
                if (prefs_.cases_3d)
                    return;
                canvas.list.push_opacity(1.0f - on_page);
                front(CaseBox{}, at.front, at.front.w / across);
                canvas.list.pop_opacity();
            };
        }
        launch_scene_.draw(canvas.list, canvas.fonts, front, closed);
    }

    // What a title's case is made of: settled once for its front, its spine
    // and its back.
    struct CaseFace
    {
        library::CaseShape shape;
        const library::CaseTemplate *shell = nullptr; // a picture of its system's case
        CaseBand band;
        // Its full cover is loaded: the sleeve's own front, spine and back,
        // all three from the one scan (library::sleeve_parts). A real sleeve
        // goes before a picture of the system's case.
        bool full = false;
        // The sleeve's own header: what a console's sleeve prints across its
        // top (the PS5's white band), and the player's label. A game's scan
        // has its system's band printed on it already; so has a full cover.
        // A game with no cover at all wears its system's.
        bool header = false;
        float band_frac = 0.0f; // the header's share of the sleeve's height

        bool keep() const
        {
            return shape.kind == library::CaseKind::keep_case;
        }
        bool jewel() const
        {
            return shape.kind == library::CaseKind::jewel;
        }
        bool boxed() const
        {
            return shape.kind == library::CaseKind::box;
        }
        // Clear plastic: the sides a pale film (the sleeve's spine shows
        // through it), the front's rims nearly as clear as glass.
        Color moulding() const
        {
            const Color plastic = Color::rgb(shape.plastic);
            return shape.clear ? gfx::mix(plastic, Color::rgb(0xffffff), 0.25f).with_alpha(0.9f)
                               : plastic;
        }
        Color rims() const
        {
            const Color plastic = Color::rgb(shape.plastic);
            return shape.clear ? gfx::mix(plastic, Color::rgb(0xffffff), 0.4f).with_alpha(0.28f)
                               : plastic;
        }
        // Corner radii as quad() takes them: fractions of the front.
        gfx::Point round() const
        {
            return {shape.corner / shape.width, shape.corner / shape.height};
        }
    };
    // Whether a title's full cover is loaded and goes on this case of its. One
    // put together before may be another case's, as when the player has given
    // the game a cover of another region; the player's own scan always goes.
    bool wears_full(const Title &title, const library::CaseShape &shape) const
    {
        if (title.full_texture == 0 || title.full_width <= 0 ||
            (!title.made_for.empty() && title.full_cover == full_file(title))) // a PS5 sleeve
            return false;
        const float scan = static_cast<float>(title.full_width) /
                           static_cast<float>(std::max(title.full_height, 1));
        return library::suits(scan, (2.0f * shape.width + shape.depth) / shape.height) ||
               title.full_cover != full_file(title);
    }
    CaseFace case_face(const Title &title) const
    {
        CaseFace face;
        face.shape = library::case_shape(title);
        face.full = face.keep() && wears_full(title, face.shape);
        face.shell = face.full ? nullptr : case_template(title);
        face.band = case_band(title);
        const bool labelled = face.band.label != case_band_own(title).label;
        // No box art on it, which would name its machine.
        const bool plain = title.is_rom()
                               ? title.icon.empty()
                               : !title.made_for.empty() && !library::shows_box_art(title);
        face.header = shown_.chrome.badges && face.shell == nullptr && !face.full &&
                      (plain || (face.keep() && (library::look_system(title).empty() || labelled)));
        face.band_frac = face.header ? (face.band.console ? 0.125f : 0.115f) : 0.0f;
        return face;
    }

    // The two ridges of a hinge, down the left of a case's front.
    static void draw_hinge(gfx::DrawList &list, const CaseBox &box, const Rect &art, float px,
                           const library::CaseShape &shape)
    {
        for (const float at : {0.25f, 0.55f})
        {
            const float x = art.x + shape.rim_spine * px * at;
            box.front(list, {x, art.y + 2.0f, std::max(1.5f, px * 1.2f), art.h - 4.0f},
                      Color::rgb(0xffffff, 0.22f), Color::rgb(0xffffff, 0.1f));
        }
    }

    // The front of a case, turned or not: the moulding, the sleeve inside its
    // rims, the film over both. art is where it lies before it turns, px how
    // many pixels a millimetre of it has. Returns where its cover is.
    Rect draw_case_front(ui::Canvas &canvas, const CaseBox &box, const Rect &art, float px,
                         const CaseFace &face, const ui::CardItem &item, const Title &title) const
    {
        gfx::DrawList &list = canvas.list;
        const library::CaseShape &shape = face.shape;
        const library::CaseTemplate *shell = face.shell;
        const CaseBand &band = face.band;
        const bool keep = face.keep();
        const bool jewel = face.jewel();
        const bool boxed = face.boxed();
        const bool full = face.full;
        const bool header = face.header;
        const float band_frac = face.band_frac;
        const Color white = Color::rgb(0xffffff);
        const Color dark = Color::rgb(0x000000);
        const Color rims = face.rims();
        const gfx::Point round = face.round();
        const float x0 = art.x;
        const float x1 = art.x + art.w;
        const float y0 = art.y;
        const float y1 = art.y + art.h;
        // A full cover's own front, right of its spine.
        const float from = library::sleeve_parts(shape).spine_to;
        const Rect front_uv{from, 0.0f, 1.0f - from, 1.0f};
        Rect sleeve{x0 + shape.rim_spine * px, y0 + shape.rim_ends * px,
                    art.w - (shape.rim_spine + shape.rim_open) * px,
                    art.h - 2.0f * shape.rim_ends * px};
        Rect window = sleeve;
        if (!boxed)
        {
            // The tray shows through a jewel case's lid beside the booklet:
            // without it the light behind the one in focus did.
            const Color tray = Color::rgb(shape.plastic);
            if (jewel)
                box.front(list, art, tray, gfx::mix(tray, dark, 0.3f), round);
            box.front(list, art, 0u, gfx::kFullUv, rims, gfx::mix(rims, dark, 0.12f), round);
            // Moulded, not cut from card: lighter along its top and its
            // spine side where the light falls, darker along the bottom.
            const float lit = std::max(2.0f, px * 1.1f);
            const Color shine = Color::rgb(0xffffff, shape.clear ? 0.3f : 0.38f);
            const Color none = Color::rgb(0xffffff, 0.0f);
            box.front(list, {x0 + art.w * round.x, y0, art.w * (1.0f - 2.0f * round.x), lit}, shine,
                      none);
            box.front(list, {x0, y0 + art.h * round.y, lit * 0.7f, art.h * (1.0f - 2.0f * round.y)},
                      Color::rgb(0xffffff, 0.22f), Color::rgb(0xffffff, 0.08f));
            box.front(list, {x0 + art.w * round.x, y1 - lit, art.w * (1.0f - 2.0f * round.x), lit},
                      Color::rgb(0x000000, 0.0f), Color::rgb(0x000000, 0.3f));
        }
        if (shell != nullptr)
        {
            // A picture of the case, as the flat cases draw it: over the
            // whole front, or (only a sleeve) inside the moulding's rims.
            Rect on = shell->sleeve && keep ? sleeve : art;
            if (shell->sleeve && jewel)
                on = {x0 + shape.rim_open * px, y0 + shape.rim_ends * px,
                      art.w - 2.0f * shape.rim_open * px, art.h - 2.0f * shape.rim_ends * px};
            const InWindow in = cover_in_window(item, title, *shell, on);
            window = in.window;
            if (shell->window_solid)
                box.front(list, on, shell->texture, gfx::kFullUv, white, white);
            if (in.bare.h > 0.0f)
                box.front(list, in.bare, white, white);
            if (in.texture != 0)
                box.front(list, in.at, in.texture, in.uv, white, white);
            else
                box.front(list, window, item.top, item.bottom);
            if (!shell->window_solid)
                box.front(list, on, shell->texture, gfx::kFullUv, white, white);
        }
        else
        {
            if (item.texture != 0 && over_lid(shape, cover_of(item, title).aspect))
                sleeve = {x0 + shape.rim_open * px, sleeve.y, art.w - 2.0f * shape.rim_open * px,
                          sleeve.h};
            else if (shape.hinged)
            {
                draw_hinge(list, box, art, px, shape);
                if (jewel)
                {
                    // The booklet is square, at the lid's right.
                    const float side = std::min(sleeve.w, sleeve.h);
                    sleeve = {x1 - shape.rim_open * px - side, sleeve.y + (sleeve.h - side) * 0.5f,
                              side, side};
                }
            }
            const float band_h = std::round(sleeve.h * band_frac);
            if (header)
            {
                box.front(list, sleeve, band.fill, band.fill);
                if (band.orion)
                    box.front(list, sleeve, Color::rgb(0x1b1450), Color::rgb(0x0b0e20));
            }
            window = {sleeve.x, sleeve.y + band_h, sleeve.w, sleeve.h - band_h};
            const auto [cropped, cropped_uv] =
                cover_crop(item, title, window.w / std::max(window.h, 1.0f));
            const std::uint32_t texture = full ? title.full_texture : cropped;
            const Rect uv = full ? front_uv : cropped_uv;
            const gfx::Point window_round = boxed ? round : gfx::Point{};
            if (texture != 0)
                box.front(list, window, texture, uv, white, white, window_round);
            else
                box.front(list, window, item.top, item.bottom, window_round);
            if (header)
            {
                if (band.rule.a > 0.0f)
                    box.front(list, {sleeve.x, window.y - 2.0f, sleeve.w, 3.0f}, band.rule,
                              band.rule);
                const Rect top{sleeve.x, sleeve.y, sleeve.w, band_h};
                box.push_at(list, top.x, top.cy());
                list.push_opacity(box.legible());
                draw_case_label(canvas, box, top, band);
                list.pop_opacity();
                list.pop_transform();
            }
        }
        if (item.texture == 0 && title.sharp_texture == 0 && !full)
        {
            box.push_at(list, window.cx(), window.cy());
            list.push_opacity(box.legible());
            // The half of it further from the eye has the least room.
            const float half = std::min(box.room(window.cx(), window.x, window.cy()),
                                        box.room(window.cx(), window.x + window.w, window.cy()));
            draw_monogram(canvas, window, item, half * 2.0f);
            list.pop_opacity();
            list.pop_transform();
        }
        // The film over it all: a sheen brighter at the top; a box's
        // printed card has a faint one of its own.
        box.front(list, art, 0u, gfx::kFullUv, Color::rgb(0xffffff, boxed ? 0.05f : 0.12f),
                  Color::rgb(0xffffff, 0.0f), round);
        if (!boxed)
        {
            const gfx::Point gloss[4] = {
                box.at(x0 + art.w * 0.1f, y0), box.at(x0 + art.w * 0.42f, y0),
                box.at(x0 + art.w * 0.2f, y1), box.at(x0 - art.w * 0.12f, y1)};
            list.quad(0u, gloss, gfx::kFullUv, Color::rgb(0xffffff, 0.1f),
                      Color::rgb(0xffffff, 0.0f));
            // The sleeve lies under the rims: their shadow along its
            // top and its opening side.
            const Color lip = Color::rgb(0x000000, 0.3f);
            const Color none = Color::rgb(0x000000, 0.0f);
            const float deep = std::max(2.0f, px * 1.2f);
            box.front(list, {sleeve.x, sleeve.y, sleeve.w, deep}, lip, none);
            box.front(list, {sleeve.x + sleeve.w - deep * 0.6f, sleeve.y, deep * 0.6f, sleeve.h},
                      Color::rgb(0x000000, 0.22f), Color::rgb(0x000000, 0.22f));
        }
        if (jewel)
        {
            const Color lug = Color::rgb(0xffffff, 0.34f);
            const Color dip = Color::rgb(0x000000, 0.3f);
            for (const float at : {0.06f, 0.86f})
            {
                const Rect r{x0, y0 + art.h * at, std::max(4.0f, px * 4.0f), art.h * 0.08f};
                box.front(list, r, lug, Color::rgb(0xffffff, 0.14f));
                box.front(list, {r.x, r.y + r.h, r.w, std::max(1.5f, px * 0.5f)}, dip, dip);
            }
            for (const float at : {0.3f, 0.66f})
                box.front(list, {x1 - px * 6.0f, y0 + art.h * at, px * 4.5f, art.h * 0.035f},
                          Color::rgb(0xffffff, 0.3f), Color::rgb(0xffffff, 0.12f));
            // The lid stands a little off the tray: a line of light down
            // its hinge.
            box.front(list, {x0 + px * 4.6f, y0 + px, std::max(1.5f, px * 0.6f), art.h - 2.0f * px},
                      Color::rgb(0xffffff, 0.3f), Color::rgb(0xffffff, 0.1f));
        }
        // Its lit top edge.
        const gfx::Point left = box.at(x0 + round.x * art.w, y0);
        const gfx::Point right = box.at(x1 - round.x * art.w, y0);
        list.line(left.x, left.y, right.x, right.y, 1.5f,
                  Color::rgb(0xffffff, boxed ? 0.18f : 0.3f));
        return window;
    }

    // A game in Cases view as its case is made (library::case_shape): its
    // system's size, plastic and kind, the sleeve under the plastic, the
    // spine (or, on the other side, the opening edge), turned toward the
    // shelf's middle the further it stands from it, as cases on a shelf look
    // from in front. Sizes keep their proportions along the shelf: a DS case
    // stands shorter than a Wii one. `place` is its front as it stands facing
    // (case_place).
    void draw_case_3d(ui::Canvas &canvas, const Rect &place, const ui::CardItem &item, float focus,
                      const std::optional<CaseStance> &stance) const
    {
        gfx::DrawList &list = canvas.list;
        const Title &title = titles()[static_cast<std::size_t>(item.tag)];
        const CaseFace face = case_face(title);
        const library::CaseShape &shape = face.shape;
        const library::CaseTemplate *shell = face.shell;
        const CaseBand &band = face.band;
        const bool jewel = face.jewel();
        const bool boxed = face.boxed();
        const bool full = face.full;
        // A jewel case's tray card: the full cover's back and spine. Its
        // booklet, under the lid, stays the box art.
        const bool tray_card = jewel && wears_full(title, shape);
        const Color white = Color::rgb(0xffffff);

        const float mm = place.h / std::max(shape.height, 1.0f); // millimetres to pixels
        CaseBox box;
        // Turned round (Down), the spine sweeps past to the back.
        const float yaw = stance ? stance->turn : turn_on_shelf(place, title.id);
        const float width = shape.width * mm;
        // Turned, its near edge comes closer and grows: the case is made
        // smaller by as much and stands higher, so that edge keeps to its
        // place and clears the name under it. It stands on the shelf: the
        // bottom of its place.
        const float fit = box.eye / (box.eye + width * 0.5f * std::fabs(std::sin(yaw)));
        const float w = width * fit;
        const float h = shape.height * mm * fit;
        box.cx = place.cx();
        box.depth = std::max(4.0f, std::round(shape.depth * mm * fit));
        box.turn(yaw);
        const Rect art{place.cx() - w * 0.5f, box.foot_for(place.y + place.h, w) - h, w, h};
        const float x0 = art.x;
        const float x1 = art.x + art.w;
        const float y0 = art.y;
        const float y1 = art.y + art.h;
        const float d = box.depth;
        const float px = mm * fit; // pixels per millimetre here
        const gfx::Point round = face.round();
        const gfx::Point side_round{std::min(0.45f, shape.corner * 0.8f / shape.depth),
                                    shape.corner * 0.5f / shape.height};

        // Its shadow on the shelf, under the end that is further back: the
        // near one stands in front of it.
        const gfx::Point foot_l = box.at(x0, y1, d * 0.5f);
        const gfx::Point foot_r = box.at(x1, y1, d * 0.5f);
        list.shadow({std::min(foot_l.x, foot_r.x) + 6.0f, std::min(foot_l.y, foot_r.y) - 12.0f,
                     std::fabs(foot_r.x - foot_l.x) - 12.0f, 24.0f},
                    12.0f, 20.0f, Color::rgb(0x000000, 0.55f));
        // ORION's own ring and its light: none while it turns round.
        const float lit = shown_.chrome.focus == orion::FocusRing::aurora
                              ? focus * facing_light(stance ? stance->turn : turned(title.id))
                              : 0.0f;
        if (lit > 0.01f)
        {
            const float time = context_.settings.reduced_motion ? 0.0f : clock_;
            const Color light = hsv(std::fmod(time * 0.05f, 1.0f), 0.55f, 1.0f);
            list.glow(art, 7.0f, 30.0f * lit, light.with_alpha(0.5f * lit));
        }

        const library::SleeveParts parts = library::sleeve_parts(shape);
        const Rect spine_uv{parts.spine_from, 0.0f, parts.spine_to - parts.spine_from, 1.0f};
        const Rect back_uv{0.0f, 0.0f, parts.spine_from, 1.0f};
        const Color dark = Color::rgb(0x000000);
        const Color moulding = face.moulding();
        const Color rims = face.rims();

        // The side that shows: the spine on the left, the opening edge on
        // the right. Away from the light, so darker than the front.
        const gfx::Point spine[4] = {box.at(x0, y0, d), box.at(x0, y0), box.at(x0, y1),
                                     box.at(x0, y1, d)};
        const gfx::Point edge[4] = {box.at(x1, y0), box.at(x1, y0, d), box.at(x1, y1, d),
                                    box.at(x1, y1)};
        const bool spine_shows = orion::facing(spine);
        const bool edge_shows = !spine_shows && orion::facing(edge);
        const gfx::Point outline[4] = {box.at(x0, y0), box.at(x1, y0), box.at(x1, y1),
                                       box.at(x0, y1)};
        // Its back, seen from behind: the opening edge on the left.
        const gfx::Point back[4] = {box.at(x1, y0, d), box.at(x0, y0, d), box.at(x0, y1, d),
                                    box.at(x1, y1, d)};
        const bool front_shows = orion::facing(outline);
        const bool back_shows = !front_shows && orion::facing(back);
        const Color dim = Color::rgb(0xa8a8a8);
        Rect window = art;
        if (spine_shows)
        {
            if (boxed)
            {
                // Cardboard printed round its edge, in the cover's colour.
                const std::pair<Color, Color> ink = spine_ink(title, item);
                list.quad(0u, spine, gfx::kFullUv, ink.first, ink.second, side_round);
                draw_side_name(canvas, box, x0, true, {0.0f, y0, d, art.h}, title.name, ink);
            }
            else
            {
                // The moulding, then the sleeve's spine under the film (a
                // jewel case: the tray's printed strip).
                list.quad(0u, spine, gfx::kFullUv, gfx::mix(moulding, dark, 0.3f),
                          gfx::mix(moulding, dark, 0.5f), side_round);
                const float inset = d * 0.12f;
                // One sheet with the front: as tall, for the header to run on.
                const float top = y0 + shape.rim_ends * px;
                const float bottom = y1 - shape.rim_ends * px;
                // A printed sleeve's header runs round onto its spine: the
                // picture's own left edge, down to its window.
                const bool printed = shell != nullptr && shell->sleeve && face.keep();
                const float split =
                    top + (bottom - top) * (printed ? shell->window_y : face.band_frac);
                if (printed)
                    box.side(list, x0, true, inset, d - inset, top, split, shell->texture,
                             {0.0f, 0.0f, library::kPlainEdge, shell->window_y}, dim, dim);
                else if (face.header)
                {
                    const Color fill = gfx::mix(band.fill, dark, 0.25f);
                    box.side(list, x0, true, inset, d - inset, top, split, 0u, gfx::kFullUv, fill,
                             fill);
                }
                if (full || tray_card)
                    box.side(list, x0, true, inset, d - inset, split, bottom, title.full_texture,
                             spine_uv, dim, dim);
                else
                {
                    const std::pair<Color, Color> ink = spine_ink(title, item);
                    box.side(list, x0, true, inset, d - inset, split, bottom, 0u, gfx::kFullUv,
                             ink.first, ink.second);
                    draw_side_name(canvas, box, x0, true,
                                   {inset, split, d - 2.0f * inset, bottom - split}, title.name,
                                   ink);
                }
                round_side(list, box, x0, true, y0, y1);
            }
        }
        else if (edge_shows)
        {
            if (boxed)
            {
                const std::pair<Color, Color> ink = spine_ink(title, item);
                list.quad(0u, edge, gfx::kFullUv, ink.first, ink.second, side_round);
                draw_side_name(canvas, box, x1, false, {0.0f, y0, d, art.h}, title.name, ink);
            }
            else
            {
                list.quad(0u, edge, gfx::kFullUv, gfx::mix(moulding, dark, 0.3f),
                          gfx::mix(moulding, dark, 0.5f), side_round);
                // A keep case's clip, or a jewel case's lid over its tray.
                const float a = jewel ? 0.5f : 0.46f;
                const Color seam = Color::rgb(0x000000, 0.4f);
                box.side(list, x1, false, d * a, d * (a + 0.07f), y0 + art.h * 0.02f,
                         y1 - art.h * 0.02f, 0u, gfx::kFullUv, seam, seam);
                // Where a thumb opens it: a notch across the seam.
                box.side(list, x1, false, d * 0.2f, d * 0.8f, y0 + art.h * 0.44f,
                         y0 + art.h * 0.56f, 0u, gfx::kFullUv, Color::rgb(0x000000, 0.28f),
                         Color::rgb(0x000000, 0.14f));
                round_side(list, box, x1, false, y0, y1);
            }
        }

        if (front_shows)
            window = draw_case_front(canvas, box, art, px, face, item, title);
        else if (back_shows)
        {
            // The back: the moulding, the sleeve's back inside its rims (its
            // spine side now on the right), the film.
            list.quad(0u, back, gfx::kFullUv, rims, gfx::mix(rims, dark, 0.12f), round);
            const float left = x1 - shape.rim_open * px;
            // There is no hinge at the back: a jewel case's tray card runs
            // from edge to edge.
            const float right = x0 + (shape.hinged ? shape.rim_open : shape.rim_spine) * px;
            const float top = y0 + shape.rim_ends * px;
            const float bottom = y1 - shape.rim_ends * px;
            const gfx::Point inner[4] = {box.at(left, top, d), box.at(right, top, d),
                                         box.at(right, bottom, d), box.at(left, bottom, d)};
            if (full || tray_card)
                list.quad(title.full_texture, inner, back_uv, white, white);
            else
                draw_printed_back(canvas, box, {left, top, right - left, bottom - top}, item, title,
                                  shape.width / std::max(shape.height, 1.0f));
            list.quad(0u, back, gfx::kFullUv, Color::rgb(0xffffff, 0.1f),
                      Color::rgb(0xffffff, 0.0f), round);
            const gfx::Point gloss[4] = {
                box.at(x1 - art.w * 0.1f, y0, d), box.at(x1 - art.w * 0.42f, y0, d),
                box.at(x1 - art.w * 0.2f, y1, d), box.at(x1 + art.w * 0.12f, y1, d)};
            if (!boxed)
                list.quad(0u, gloss, gfx::kFullUv, Color::rgb(0xffffff, 0.09f),
                          Color::rgb(0xffffff, 0.0f));
        }
        const float veil = stance ? 0.0f : night_over(art);
        if (veil > 0.01f)
        {
            const Color night = Color::rgb(0x05060f, veil);
            list.quad(0u, front_shows ? outline : back, gfx::kFullUv, night, night, round);
            if (spine_shows)
                list.quad(0u, spine, gfx::kFullUv, night, night, side_round);
            else if (edge_shows)
                list.quad(0u, edge, gfx::kFullUv, night, night, side_round);
        }
        if (favourite_of(title.id) && front_shows)
        {
            const float r = std::max(16.0f, art.w * 0.06f);
            const float cx = window.x + window.w - r - 12.0f;
            const float cy = window.y + r + 12.0f;
            const float fits = box.room(cx, window.x + window.w, cy) / (r + 2.0f);
            list.push_opacity(stance ? stance->marks : 1.0f);
            box.push_at(list, cx, cy, 0.0f, std::min(1.0f, fits));
            list.circle(cx, cy, r, Color::rgb(0x0b0e20, 0.72f));
            list.star(cx, cy, r * 0.72f, Color::rgb(0xffc94a));
            list.pop_transform();
            list.pop_opacity();
        }
        if (lit > 0.01f)
        {
            // Round the face that shows (its back, turned round).
            const gfx::Point(&face)[4] = front_shows ? outline : back;
            float left = face[0].x;
            float right = face[0].x;
            float top = face[0].y;
            float bottom = face[0].y;
            for (const gfx::Point &corner : face)
            {
                left = std::min(left, corner.x);
                right = std::max(right, corner.x);
                top = std::min(top, corner.y);
                bottom = std::max(bottom, corner.y);
            }
            draw_aurora_ring(list, {left, top, right - left, bottom - top}, 7.0f, lit);
        }
    }

    // A flat case as ORION draws it, in its own millimetres: the plastic round
    // the sleeve, and the header across that.
    struct FlatCase
    {
        library::CaseShape made;
        CaseBand band;
        bool hinge = false;
        float left = 0.0f;   // the plastic at the sleeve's left, a hinge's side
        float side = 0.0f;   // at its right
        float ends = 0.0f;   // above and below it
        float header = 0.0f; // the header's height; 0: none
        float height = 0.0f; // the whole case's
    };
    FlatCase flat_case(const Title &title) const
    {
        FlatCase flat;
        flat.made = library::case_shape(title);
        flat.band = case_band(title);
        const library::CaseShape &made = flat.made;
        const float cover = icon_shape(title);
        // A console case's shell is thin at the sides and a little deeper top
        // and bottom, where its clips are. Where the sleeve is shorter than
        // its case both are as they are made: with wider sides a scan of a
        // PS3's cover lost a little of them. A hinge stands beside the
        // sleeve, as on the 3D cases: a sleeve as wide as such a case cut a
        // fifth off a square cover.
        const bool shorter = made.rim_ends > kEdge;
        flat.side = shorter ? (made.rim_spine + made.rim_open) * 0.5f
                            : made.width * (flat.band.console ? 0.018f : 0.024f);
        flat.ends = shorter ? made.rim_ends : flat.band.console ? made.height * 0.02f : flat.side;
        flat.hinge = made.hinged && !over_lid(made, cover);
        flat.left = flat.hinge ? made.rim_spine : flat.side;
        flat.height = made.height;
        // Category banners off: no header, the cover fills the whole sleeve.
        // So it does when the cover names the machine itself, unless the
        // player has a label of their own to show.
        const bool named = names_its_machine(title) ||
                           (flat.band.printed && library::shows_whole_front(made, cover));
        if (!shown_.chrome.badges || (named && flat.band.label == case_band_own(title).label))
            return flat;
        // A game's cover is a scan of all of its box. A header over it hid its
        // title, so that stands above, and the case is as much taller as the
        // cover needs.
        const float share = flat.band.console ? 0.125f : 0.115f;
        const float print = made.height - 2.0f * flat.ends;
        float sleeve = print;
        if (library::shows_box_art(title))
        {
            const float needs = cover > 0.0f        ? (made.width - flat.left - flat.side) / cover
                                : flat.band.printed ? 0.0f
                                                    : print;
            sleeve = std::clamp(needs / (1.0f - share), print, print / (1.0f - share));
        }
        flat.header = sleeve * share;
        flat.height += sleeve - print;
        return flat;
    }

    // Where a title's case stands in its place on the shelf: in the middle of
    // its bottom edge, in the shape its system's cases are made in. Flat, as
    // large as the place allows. In 3D the whole shelf has one scale: its
    // tallest case fills the place's height; one much wider than the place (a
    // SNES box) is made smaller, and so is one that turns out taller than the
    // shelf was measured for. tallest: that one's height, in millimetres; 0
    // for a case that stands alone.
    Rect case_place(const ui::CardItem &item, const Rect &cell) const
    {
        return case_place(item, cell, shelf_mm_);
    }
    Rect case_place(const ui::CardItem &item, const Rect &cell, float tallest) const
    {
        const Title &title = titles()[static_cast<std::size_t>(item.tag)];
        const library::CaseShape made = library::case_shape(title);
        float height = made.height;
        float mm = 0.0f;
        if (prefs_.cases_3d)
        {
            mm = std::min({cell.h / std::max(tallest, 1.0f), cell.h / height,
                           cell.w * kWidestCase / made.width});
        }
        else
        {
            if (case_template(title) == nullptr)
                height = flat_case(title).height;
            mm = std::min(cell.h / height, cell.w / made.width);
        }
        const float w = made.width * mm;
        const float h = height * mm;
        return {cell.cx() - w * 0.5f, cell.y + cell.h - h, w, h};
    }

    // A game in Cases view. The picture is the sharp copy when the app has
    // made one (Context::sharp_icons), else the grid's small one. With the
    // player's picture of its case, the cover goes in that instead. stance:
    // for one that does not stand on the shelf.
    void draw_case(ui::Canvas &canvas, const Rect &art, const ui::CardItem &item, float focus,
                   const std::optional<CaseStance> &stance = {}) const
    {
        if (prefs_.cases_3d)
        {
            draw_case_3d(canvas, art, item, focus, stance);
            return;
        }
        const float light = stance ? 1.0f : 1.0f - night_over(art);
        gfx::DrawList &list = canvas.list;
        const Title &title = titles()[static_cast<std::size_t>(item.tag)];
        if (const library::CaseTemplate *shell = case_template(title))
        {
            draw_case_template(canvas, art, item, title, *shell, focus, light);
            return;
        }
        const FlatCase flat = flat_case(title);
        const CaseBand &band = flat.band;
        const library::CaseShape &made = flat.made;
        const float mm = art.w / std::max(made.width, 1.0f);
        // A console's case is squarer than the drawn ones for other systems,
        // and so is one that may stand beside others in a picture.
        const bool squarer = band.console || case_picture(title) != nullptr;
        const float kRadius = squarer ? 7.0f : 14.0f;
        const float kInner = squarer ? 2.0f : 5.0f;
        const bool aurora = shown_.chrome.focus == orion::FocusRing::aurora && focus > 0.01f;
        if (aurora)
        {
            const float time = context_.settings.reduced_motion ? 0.0f : clock_;
            const Color glow = hsv(std::fmod(time * 0.05f, 1.0f), 0.55f, 1.0f);
            list.glow(art, kRadius, 30.0f * focus, glow.with_alpha(0.5f * focus));
        }
        list.push_light(light);
        // The plastic, lit from the top left.
        if (made.rim_ends > kEdge)
            draw_clear_plastic(list, art, kRadius, title, made);
        else
        {
            list.rounded_rect(art, kRadius, band.rim);
            list.gradient_rect(art, kRadius, Color::rgb(0xffffff, 0.22f),
                               Color::rgb(0x000000, 0.18f));
        }
        // The sleeve inside it: the header, then the cover.
        const float side = std::round(flat.side * mm);
        const float ends = std::round(flat.ends * mm);
        const float left = std::round(flat.left * mm);
        const Rect sleeve{art.x + left, art.y + ends, art.w - left - side, art.h - 2.0f * ends};
        if (flat.hinge)
            draw_hinge(list, CaseBox{}, art, mm, made);
        const float band_h = std::round(flat.header * mm);
        const bool header = band_h > 0.0f;
        if (band.console)
        {
            // The clips: short lighter ridges along the top and bottom edge,
            // and the darker hinge line down the right side.
            const float clip_w = art.w * 0.09f;
            for (const float at : {0.12f, 0.36f, 0.62f, 0.86f})
            {
                const float cx = art.x + art.w * at;
                list.rounded_rect({cx - clip_w * 0.5f, art.y + 1.5f, clip_w, ends * 0.45f}, 1.0f,
                                  Color::rgb(0xffffff, 0.28f));
                list.rounded_rect(
                    {cx - clip_w * 0.5f, art.y + art.h - 1.5f - ends * 0.45f, clip_w, ends * 0.45f},
                    1.0f, Color::rgb(0xffffff, 0.18f));
            }
            list.rounded_rect(
                {art.x + art.w - side * 0.55f, art.y + art.h * 0.3f, 1.5f, art.h * 0.4f}, 0.0f,
                Color::rgb(0x000000, 0.25f));
        }
        list.rounded_rect(sleeve, kInner, band.fill);
        if (band.orion)
            list.gradient_rect(sleeve, kInner, Color::rgb(0x1b1450), Color::rgb(0x0b0e20));
        const Rect cover{sleeve.x, sleeve.y + band_h, sleeve.w, sleeve.h - band_h};
        // Drawn a corner taller and clipped flat: a straight edge under the
        // header, round corners at the bottom.
        const Rect drawn =
            header ? Rect{cover.x, cover.y - kInner, cover.w, cover.h + kInner} : cover;
        list.push_clip(cover);
        draw_cover_art(canvas, drawn, cover, item, title, kInner);
        list.pop_clip();
        if (header)
            draw_case_header(canvas, sleeve, cover, band, band_h);
        // The plastic over the sleeve: a faint sheen and the case's edge.
        list.gradient_rect(cover, kInner, Color::rgb(0xffffff, 0.1f), Color::rgb(0xffffff, 0.0f));
        list.bordered_rect(art, kRadius, Color::rgb(0x000000, 0.0f), 1.5f,
                           Color::rgb(0xffffff, 0.28f));
        list.pop_light();
        if (favourite_of(title.id))
        {
            const float r = std::max(16.0f, art.w * 0.06f);
            const float cx = sleeve.x + sleeve.w - r - 12.0f;
            const float cy = cover.y + r + 12.0f;
            list.circle(cx, cy, r, Color::rgb(0x0b0e20, 0.72f));
            list.star(cx, cy, r * 0.72f, Color::rgb(0xffc94a));
        }
        if (aurora)
            draw_aurora_ring(list, art, kRadius, focus);
    }

    // A drawn case's header: the rule under it and the system's name, large
    // at its left, where a case prints its mark.
    void draw_case_header(ui::Canvas &canvas, const Rect &sleeve, const Rect &cover,
                          const CaseBand &band, float band_h) const
    {
        if (band.rule.a > 0.0f)
            canvas.list.rounded_rect({sleeve.x, cover.y - 2.0f, sleeve.w, 3.0f}, 0.0f, band.rule);
        draw_case_label(canvas, CaseBox{}, {sleeve.x, sleeve.y, sleeve.w, band_h}, band);
    }

    // The system's name on a case's header, large at its left. On a case that
    // stands turned (box, whose push_at() is in force) the letters are upright
    // and level still, while the header is seen narrower and slants: they keep
    // to what is inside it all along.
    void draw_case_label(ui::Canvas &canvas, const CaseBox &box, const Rect &header,
                         const CaseBand &band) const
    {
        gfx::DrawList &list = canvas.list;
        const float band_h = header.h;
        const float size = band_h * 0.6f;
        const float seen = std::min(header.w, box.room(header.x, header.x + header.w, header.cy()));
        const float from = band_h * 0.32f;
        // ORION's ring before the word, as on its header.
        float ring = band.orion ? band_h * 0.22f : 0.0f;
        float gap = band.orion ? band_h * 0.25f : 0.0f;
        // A console's own name is set wide in the display face. A long name
        // (the player's label, WonderSwan Color) is set smaller, or the
        // case's edge would cut it.
        const ui::FontRef &font = band.console ? canvas.fonts.display : canvas.fonts.semibold;
        float letters = band.console ? size * 1.05f : band.orion ? size * 0.72f : size;
        float apart = band.console ? size * 0.16f : letters * 0.06f;
        float wide = font.font->measure(band.label, letters, apart);
        const float room = std::max(seen - 2.0f * (from + ring) - gap, 1.0f);
        const float narrow = std::min(1.0f, room / std::max(wide, 1.0f));
        letters *= narrow;
        apart *= narrow;
        wide *= narrow;
        // Ring and word on one line, in the middle of what the header has for
        // them. Capitals are seven tenths of their size high.
        const auto strip = [&]()
        { return box.level(header, from, from + 2.0f * ring + gap + wide); };
        const CaseBox::Strip most = strip();
        const float tall = std::max(letters * 0.72f, 2.0f * ring);
        const float fit = std::clamp((most.bottom - most.top) * 0.85f / tall, 0.1f, 1.0f);
        letters *= fit;
        apart *= fit;
        wide *= fit;
        ring *= fit;
        gap *= fit;
        const CaseBox::Strip there = strip();
        const float x = header.x + from;
        const float mid = (there.top + there.bottom) * 0.5f;
        if (band.orion)
        {
            list.ring(x + ring, mid, ring, ring * 0.22f, band.ink);
            list.circle(x + ring + std::cos(0.8f) * ring, mid + std::sin(0.8f) * ring, ring * 0.32f,
                        Color::rgb(0xffffff));
        }
        ui::text(list, font, band.label.c_str(), x + 2.0f * ring + gap, mid + letters * 0.36f,
                 letters, band.ink, gfx::Align::left, apart);
    }

    // A title in List view: its cover small, its name, what it is and when
    // it was last played, on one wide row.
    void draw_row(ui::Canvas &canvas, const Rect &cell, const ui::CardItem &item, float focus) const
    {
        gfx::DrawList &list = canvas.list;
        const Title &title = titles()[static_cast<std::size_t>(item.tag)];
        const ui::Fonts &fonts = canvas.fonts;
        const ui::Painter paint(list, fonts, theme_, canvas.glass);
        const float radius = grid_.style.card.radius;
        // The focus lights the whole cell, as a cover would hide it; this row
        // is glass. The page's colour over it leaves the light its edge, and
        // the text what it is written on.
        if (grid_.style.card.ring && focus > 0.01f)
            list.rounded_rect(cell, radius, theme_.page.with_alpha(0.92f * focus));
        list.rounded_rect(cell, radius, Color::rgb(0xffffff, 0.05f + 0.07f * focus));
        list.bordered_rect(cell, radius, Color::rgb(0x000000, 0.0f), 1.0f,
                           Color::rgb(0xffffff, 0.1f + 0.2f * focus));
        const float pad = 12.0f;
        const Rect thumb{cell.x + pad, cell.y + pad, cell.h - 2.0f * pad, cell.h - 2.0f * pad};
        if (item.texture != 0)
        {
            Rect uv = item.uv;
            const float picture = std::max(0.2f, item.image_aspect);
            if (picture > 1.0f)
            {
                uv.x += uv.w * (1.0f - 1.0f / picture) * 0.5f;
                uv.w /= picture;
            }
            else
            {
                uv.y += uv.h * (1.0f - picture) * 0.5f;
                uv.h *= picture;
            }
            list.image(item.texture, thumb, uv, Color::rgb(0xffffff), 10.0f);
        }
        else
        {
            list.gradient_rect(thumb, 10.0f, item.top, item.bottom);
            const std::string letters = orion::monogram(item.title, *fonts.display.font);
            ui::text(list, fonts.display, letters.c_str(), thumb.cx(), thumb.cy() + 10.0f, 28.0f,
                     Color::rgb(0xffffff, 0.9f), gfx::Align::center);
        }
        const float x = thumb.x + thumb.w + 22.0f;
        const CaseBand band = case_band(title);
        // The tag at the right, in its band's colours: what kind, at a glance.
        const float tag_w = fonts.semibold.font->measure(band.label, 15.0f, 1.2f) + 24.0f;
        const Rect tag{cell.x + cell.w - tag_w - 24.0f, cell.cy() - 15.0f, tag_w, 30.0f};
        list.rounded_rect(tag, 15.0f, band.fill);
        ui::text(list, fonts.semibold, band.label.c_str(), tag.cx(), tag.y + 20.5f, 15.0f, band.ink,
                 gfx::Align::center, 1.2f);
        const OnThePage page(list, paint.page_halo());
        // The name, cut to the room left of the tag.
        const std::string name =
            ui::fit_name(title.name, tag.x - 24.0f - x, [&](std::string_view text)
                         { return fonts.semibold.font->measure(text, 24.0f); });
        ui::text(list, fonts.semibold, name.c_str(), x, cell.y + 40.0f, 24.0f, paint.page_text());
        std::string line = item.subtitle;
        if (const std::string plays = orion::played_text(played(title), std::time(nullptr));
            !plays.empty())
            line += "   ·   " + plays;
        if (favourite_of(title.id))
            line += "   ·   " + tr("Favourite");
        ui::text(list, fonts.regular, line.c_str(), x, cell.y + 70.0f, 18.0f,
                 paint.page_text_muted());
    }

    // Where a cover lies in its tile. One of about its shape fills it; one of
    // quite another shape (a box on a tab of square icons, as Favourites
    // mixes them) is there whole, as large as the tile allows, in its middle
    // and on its bottom edge, by the title: so every tile is the same size
    // and every picture looks as it does on its own tab.
    static Rect cover_place(const ui::CardItem &item, const Rect &tile)
    {
        const float picture = std::max(0.2f, item.image_aspect);
        if (item.texture == 0 ||
            std::fabs(std::log(picture * tile.h / std::max(tile.w, 1.0f))) < 0.18f)
            return tile;
        Rect fit = tile;
        if (picture > tile.w / tile.h)
        {
            fit.h = fit.w / picture;
            fit.y = tile.y + tile.h - fit.h;
        }
        else
        {
            fit.w = fit.h * picture;
            fit.x = tile.x + (tile.w - fit.w) * 0.5f;
        }
        return fit;
    }

    // banner: what the title is may stand on it (draw_banner).
    void draw_art(ui::Canvas &canvas, const Rect &art, float radius, const ui::CardItem &item,
                  float focus, bool banner = true) const
    {
        const Title &title = titles()[static_cast<std::size_t>(item.tag)];
        const float picture = std::max(0.2f, item.image_aspect);
        const float cover = art.w / std::max(art.h, 1.0f);
        const bool aurora = shown_.chrome.focus == orion::FocusRing::aurora && focus > 0.01f;
        if (aurora)
        {
            // glow() fills its inside too: drawn first, the art covers that.
            const float time = context_.settings.reduced_motion ? 0.0f : clock_;
            const Color light = hsv(std::fmod(time * 0.05f, 1.0f), 0.55f, 1.0f);
            canvas.list.glow(art, radius, 26.0f * focus, light.with_alpha(0.5f * focus));
        }
        if (item.texture != 0)
        {
            // It fills its place, trimmed evenly at the edges that differ.
            Rect uv = item.uv;
            if (picture > cover)
            {
                const float keep = cover / picture;
                uv.x += uv.w * (1.0f - keep) * 0.5f;
                uv.w *= keep;
            }
            else
            {
                const float keep = picture / cover;
                uv.y += uv.h * (1.0f - keep) * 0.5f;
                uv.h *= keep;
            }
            canvas.list.image(item.texture, art, uv, Color::rgb(0xffffff), radius);
        }
        else
        {
            canvas.list.gradient_rect(art, radius, item.top, item.bottom);
            const std::string letters = orion::monogram(item.title, *canvas.fonts.display.font);
            ui::text(canvas.list, canvas.fonts.display, letters.c_str(), art.cx(),
                     art.y + art.h * 0.5f + art.h * 0.13f, art.h * 0.36f,
                     Color::rgb(0xffffff, 0.9f), gfx::Align::center);
        }
        canvas.list.gradient_rect(art, radius, Color::rgb(0xffffff, 0.14f),
                                  Color::rgb(0xffffff, 0.0f));
        if (shown_.chrome.cover_rim)
            canvas.list.bordered_rect(art, radius, Color::rgb(0x000000, 0.0f), 1.0f,
                                      Color::rgb(0xffffff, 0.16f));
        // Small covers (Continue playing) leave the banner out: it would cover
        // them. By the longer side, which is the tile's.
        Rect label{art.x + art.w, art.y, 0.0f, 0.0f};
        if (banner && shown_.chrome.badges && std::max(art.w, art.h) >= 160.0f)
            label = draw_banner(canvas, art, title);
        if (aurora)
            draw_aurora_ring(canvas.list, art, radius, focus);
        if (favourite_of(title.id))
        {
            // A gold star on a dark disc in the corner the badge leaves free,
            // or under a badge so long that it reaches into that.
            const float r = std::max(14.0f, art.w * 0.075f);
            const float cx = art.x + r + 8.0f;
            const float top = cx + r + 4.0f > label.x ? label.y + label.h : art.y;
            const float cy = top + r + 8.0f;
            canvas.list.circle(cx, cy, r, Color::rgb(0x0b0e20, 0.72f));
            canvas.list.star(cx, cy, r * 0.72f, Color::rgb(0xffc94a));
        }
    }

    // The kind of file a game is kept in, for the line under the covers
    // (issue #31): a game for an emulator or a PS5 game image, by its
    // extension. Empty for anything else, a file with none, and a game that
    // is a folder: its file is only what starts it. Of one that is a folder on
    // RomM it is the kind of its discs, once they are here.
    std::string file_type(const Title &title) const
    {
        const library::GameSet *files = files_of(title);
        const std::string file = library::first_file(title.path, files);
        if ((!title.is_rom() && title.source != library::Source::image) || is_folder_game(title) ||
            (files == nullptr && library::is_folder_on_server(title.path, title.remote)))
            return "";
        const std::size_t slash = file.find_last_of('/');
        const std::size_t dot = file.find_last_of('.');
        if (dot == std::string::npos || (slash != std::string::npos && dot < slash) ||
            dot + 1 >= file.size() || file.size() - dot > 8)
            return "";
        std::string type = file.substr(dot + 1);
        for (char &c : type)
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        // A cue sheet is how a BIN/CUE game is listed.
        return type == "CUE" ? std::string("BIN/CUE") : type;
    }

    // A title's past: "Played 3 h, a day ago", its star, and the player's tab
    // it was moved to.
    std::string past_of(const Title &title, bool starred) const
    {
        std::string text;
        const auto add = [&](const std::string &part)
        { text += (text.empty() ? "" : "   ·   ") + part; };
        const std::string plays = orion::played_text(played(title), std::time(nullptr));
        if (!plays.empty())
            add(plays);
        if (starred)
            add(tr("Favourite"));
        if (const orion::CustomTab *placed = prefs_.placement(title.id))
            add(placed->name);
        return text;
    }

    // The two lines about the title in focus, beside the buttons, and the
    // size below which they are cut instead.
    static constexpr float kFactSize = 20.0f;
    static constexpr float kHistorySize = 18.0f;
    static constexpr float kLeast = 16.0f;
    void draw_details(gfx::DrawList &list, ui::Painter &paint) const
    {
        const Title &title = focused();
        // An ELF program's ID is ORION's own, for ORION alone.
        std::string line = library::is_title_id(title.id) ? title.id : tr("ELF program");
        const library::Player player = title.is_rom() ? player_of(title) : library::Player();
        const std::string type = file_type(title);
        const std::string short_name = library::short_system_name(title.system);
        // A Game Boy Advance game's ".gba" is said once: not "GBA   GBA".
        const std::string system =
            short_name + (type.empty() || type == short_name ? "" : "   " + type);
        std::string shorter; // the core alone: RetroArch's it is, whatever else is cut
        if (player.app != nullptr && player.app->key == "retroarch")
        {
            line = system + "   " + trf("RetroArch, {0}", {core_name(player.core)});
            shorter = system + "   " + core_name(player.core);
        }
        else if (title.is_rom())
            line = system + "   " + emulator_name(title);
        else
        {
            if (!title.version.empty())
                line += "   v" + title.version;
            line += "   " + tr(shelf_name(library::shelf_of(title)));
            if (!type.empty())
                line += "   " + type;
        }
        if (focused_bytes_ > 0 && title.id == sized_id_)
        {
            line += "   " + orion::format_bytes(focused_bytes_);
            if (!shorter.empty())
                shorter += "   " + orion::format_bytes(focused_bytes_);
        }
        // What it is goes on the first line, its history on a second: one
        // line beside the buttons left too little room for both.
        std::string history = past_of(title, favourite_of(title.id));
        // Never under the buttons, whose words are longer in some languages:
        // with no history the line goes on in its place; else it says less,
        // then is a little smaller, and only what does not fit then ends in
        // "…".
        const gfx::Font &font = *context_.fonts.regular.font;
        const float room = gfx::kVirtualWidth - kMargin - hint_row().width - 30.0f - 24.0f -
                           kMargin - 24.0f - 20.0f;
        const auto smaller = [&](const std::string &text, float size)
        {
            while (size > kLeast && font.measure(text, size) > room)
                size -= 1.0f;
            return size;
        };
        const auto fit = [&](std::string text, float size)
        {
            if (font.measure(text, size) <= room)
                return text;
            const std::string dots = "…";
            while (!text.empty() && font.measure(text + dots, size) > room)
            {
                // Back off one UTF-8 character: to the byte its last one starts at.
                std::size_t at = text.size() - 1;
                while (at > 0 && (static_cast<unsigned char>(text[at]) & 0xC0) == 0x80)
                    --at;
                text.erase(at);
            }
            // No separator left dangling before the dots.
            while (text.ends_with(" ") || text.ends_with("·"))
                text.resize(text.size() - (text.back() == ' ' ? 1 : 2));
            return text + dots;
        };
        // A star is on the cover too: its word is the first to go.
        if (font.measure(history, kLeast) > room)
            history = past_of(title, false);
        const bool long_line = font.measure(line, kFactSize) > room;
        if (long_line && !history.empty() && !shorter.empty())
            line = shorter;
        if (long_line && history.empty())
        {
            // As much of it as fits stands above, the rest below.
            std::size_t part = line.rfind("   ");
            while (part != std::string::npos && part > 0 &&
                   font.measure(line.substr(0, part), kFactSize) > room)
                part = line.rfind("   ", part - 1);
            if (part != std::string::npos && part > 0)
            {
                history = line.substr(part + 3);
                line.resize(part);
            }
        }
        const float size = smaller(line, kFactSize);
        const float small = smaller(history, kHistorySize);
        line = fit(line, size);
        history = fit(history, small);
        const float width = std::max(font.measure(line, size),
                                     history.empty() ? 0.0f : font.measure(history, small));
        plate(list, paint, {kMargin - 24.0f, 972.0f, width + 48.0f, 76.0f}, 38.0f);
        const Color quiet = bare_bars() ? paint.page_text_muted() : theme_.text_muted;
        const OnThePage page(list, paint.page_halo(bare_bars()));
        if (history.empty())
        {
            ui::text(list, context_.fonts.regular, line.c_str(), kMargin, 1017, size, quiet);
            return;
        }
        ui::text(list, context_.fonts.regular, line.c_str(), kMargin, 1004, size,
                 bare_bars() ? paint.page_text() : theme_.text);
        ui::text(list, context_.fonts.regular, history.c_str(), kMargin, 1031, small, quiet);
    }

    // The full screen view's row, under the glass, and the case of a title no
    // picture fills the screen for, in a light of its game's colours.
    void draw_full_scene(ui::Canvas &canvas) const
    {
        if (const auto stand = case_in_full())
        {
            const auto [top, bottom] =
                spine_ink(titles()[static_cast<std::size_t>(full_case_.tag)], full_case_);
            full_.draw_light(canvas.list, orion::light_of(top, bottom));
            if (!in_scene(full_.case_id()))
                draw_case(canvas, stand->front, full_case_, 0.0f, CaseStance{stand->turn});
        }
        full_.tiles.draw(canvas);
    }

    // And over it: the tabs, the icons and the clock, which give way to a note
    // or the panel at the screen's top, and the words, to the keyboard.
    void draw_full_screen(ui::Canvas &canvas, const ui::Painter &paint) const
    {
        const ui::TabBar *inner = has_subrow() ? &subtabs_ : nullptr;
        const auto end_of = [this](const ui::TabBar &row)
        {
            const int count = static_cast<int>(row.tabs().size());
            const Rect &room = row.bounds();
            if (count == 0)
                return room.x;
            const Rect last = row.tab_rect(context_.fonts, count - 1);
            return std::min(last.x + last.w, room.x + room.w);
        };
        orion::FullScreen::Shown shown;
        shown.tabs = 1.0f - note_over(kMargin, end_of(tabs_));
        shown.corner = 1.0f - std::max(exit_shown(), note_over(full_.corner_from(),
                                                               gfx::kVirtualWidth - kMargin));
        shown.words = one_row() ? 1.0f - tween::clamp01(keyboard_shown_.value) : 0.0f;
        full_.draw(canvas, tabs_, inner, shown);
        // What an icon does is said in the same place, while it has the focus.
        const orion::FullScreen::Zone zone = full_.zone();
        if (zone != orion::FullScreen::Zone::search && zone != orion::FullScreen::Zone::settings)
            draw_status(canvas.list, paint, inner != nullptr ? end_of(*inner) : kMargin);
    }

    void draw_empty(gfx::DrawList &list, const ui::Painter &paint) const
    {
        const OnThePage page(list, paint.page_halo());
        const ui::Fonts &fonts = context_.fonts;
        const float cx = gfx::kVirtualWidth * 0.5f;
        const std::string key = active_key();
        std::string title = tr("No titles yet");
        std::string first = tr("ORION shows what ShadowMountPlus can mount from /data/homebrew,");
        std::string second = tr("/mnt/ext0/homebrew and USB drives.");
        if (!titles().empty() && !query_.empty())
        {
            title = trf("Nothing matches “{0}”", {query_});
            first = tr("Try fewer letters, or press Circle to clear the search.");
            second.clear();
        }
        else if (!titles().empty() && key == "favourites")
        {
            title = tr("No favourites yet");
            first = tr("Press Square on any title to star it.");
            second = tr("Starred titles collect here and keep their star.");
        }
        else if (key == kEmulatorsTab)
        {
            title = tr("No games for your emulators yet");
            first = tr("Put games in the folders Settings, Emulators lists for each emulator,");
            second = tr("or add a folder of your own there; then Scan for emulators.");
        }
        else if (!titles().empty() && key.rfind("tab:", 0) == 0)
        {
            title = tr("Nothing here yet");
            first = tr("Press Options on any title and choose where to move it.");
            second = tr("Titles you move here stay here.");
        }
        else if (!titles().empty())
        {
            title = tr("Nothing on this shelf");
            first = tr("Press L1 or R1 to look at another one.");
            second.clear();
        }
        {
            const OnThePage large(list, paint.page_halo_large());
            ui::text(list, fonts.display, title.c_str(), cx, 560, 46, paint.page_text(),
                     gfx::Align::center);
        }
        ui::text(list, fonts.regular, first.c_str(), cx, 616, 24, paint.page_text_muted(),
                 gfx::Align::center);
        ui::text(list, fonts.regular, second.c_str(), cx, 650, 24, paint.page_text_muted(),
                 gfx::Align::center);
    }

    // The buttons along the bottom: on the Emulators tab L2 / R2 change
    // system, said first, and seven hints take a little less room each.
    struct HintRow
    {
        const ui::Hint *hints;
        int count;
        ui::HintLayout layout;
        float width;
    };
    HintRow hint_row() const
    {
        if (selecting_ || arranging_)
        {
            HintRow row{selecting_ ? select_hints_.data() : arrange_hints_.data(),
                        selecting_ ? 4 : 3,
                        {},
                        0.0f};
            row.layout.size = 38.0f;
            row.layout.text_size = 21.0f;
            row.layout.cy = 1010.0f;
            row.width = ui::measure_hints(context_.fonts, row.hints, row.count, row.layout);
            return row;
        }
        const bool systems = has_subrow();
        const bool turn = view() == View::cases && prefs_.cases_3d;
        const ui::Hint *plain = turn ? cases_hints_.data() : hints_.data();
        const ui::Hint *nested = turn ? cases_nested_hints_.data() : nested_hints_.data();
        int count = turn ? 8 : 7;
        if (!has_title())
        {
            plain = empty_hints_.data();
            nested = empty_nested_hints_.data();
            count = 4;
        }
        const ui::Hint *all = on_emulators_tab() ? plain : nested;
        HintRow row{systems ? all : plain + 1, systems ? count : count - 1, {}, 0.0f};
        row.layout.size = systems ? 36.0f : 38.0f;
        row.layout.text_size = systems ? 20.0f : 21.0f;
        row.layout.cy = 1010.0f;
        row.width = ui::measure_hints(context_.fonts, row.hints, row.count, row.layout);
        // Where a language has long words for them the buttons stand closer
        // together: what the title is needs its room beside them.
        constexpr float kWidest = 1290.0f;
        constexpr float kClosest = 26.0f;
        const auto gaps = static_cast<float>(row.count - 1);
        const float closer = std::min((row.width - kWidest) / gaps, row.layout.item_gap - kClosest);
        if (closer > 0.0f)
        {
            row.layout.item_gap -= closer;
            row.width -= closer * gaps;
        }
        return row;
    }

    // Over a case opened to look into: how to shut it. It stands where the
    // page has its own buttons, and comes in when those are in the dark.
    void draw_look_hint(gfx::DrawList &list, ui::Painter &paint) const
    {
        const float in =
            tween::smoothstep(tween::clamp01((launch_scene_.covered() - 0.85f) / 0.15f));
        if (in <= 0.0f)
            return;
        list.push_opacity(in);
        ui::HintLayout layout;
        layout.size = 38.0f;
        layout.text_size = 21.0f;
        layout.cy = 1010.0f;
        const float width = ui::measure_hints(context_.fonts, &look_hint_, 1, layout);
        const float right = gfx::kVirtualWidth - kMargin;
        plate(list, paint, {right - width - 30.0f, 972.0f, width + 60.0f, 76.0f}, 38.0f);
        ui::draw_hints(list, context_.fonts, glyphs(bare_bars()), &look_hint_, 1, right, true,
                       layout);
        list.pop_opacity();
    }

    void draw_hints(gfx::DrawList &list, ui::Painter &paint) const
    {
        // They make room for how to shut a case that is looked into.
        const float left = launch_scene_.looking() ? 1.0f - launch_scene_.covered() : 1.0f;
        if (left <= 0.0f)
            return;
        list.push_opacity(left);
        const HintRow row = hint_row();
        const float right = gfx::kVirtualWidth - kMargin;
        plate(list, paint, {right - row.width - 30.0f, 972.0f, row.width + 60.0f, 76.0f}, 38.0f);
        ui::draw_hints(list, context_.fonts, glyphs(bare_bars()), row.hints, row.count, right, true,
                       row.layout);
        list.pop_opacity();
    }

    // A bar at the bottom of the screen, as the look asks: glass, or its rim.
    void plate(gfx::DrawList &list, ui::Painter &paint, const Rect &r, float radius) const
    {
        if (shown_.chrome.plates == orion::Plates::none)
            return;
        if (shown_.chrome.plates == orion::Plates::outline)
        {
            // In the page's ink: a white one cannot be seen on a light page.
            paint.stroke(r, radius, 1.5f, paint.page_text().with_alpha(0.3f));
            return;
        }
        glass_panel(list, paint, r, radius);
    }
    // Nothing fills those bars: what is on them is written on the page, and
    // takes the page's text colours. On glass it takes a panel's.
    bool bare_bars() const
    {
        return shown_.chrome.plates != orion::Plates::glass;
    }

    // How much of that panel is there. The small line it lies on goes for it:
    // its first words stuck out at the left, and a letter past a cut corner.
    static constexpr float kExitShowAfter = 0.2f;
    float exit_shown() const
    {
        return tween::clamp01((hold_back_ - kExitShowAfter) * 6.0f);
    }

    // It ends, with its shadow (a hard one is as wide as a border), above the
    // sort and view pickers: it lay on their upper edge.
    Rect hold_panel() const
    {
        const float width =
            context_.fonts.semibold.font->measure(tr("Keep holding to close ORION"), 22.0f) +
            110.0f;
        return {gfx::kVirtualWidth - kMargin - width, 50.0f, width, 64.0f};
    }

    // While Circle is held: how long is left before ORION closes.
    void draw_hold_to_exit(gfx::DrawList &list, ui::Painter &paint) const
    {
        if (hold_back_ <= kExitShowAfter)
            return;
        const float progress =
            std::clamp((hold_back_ - kExitShowAfter) / (kHoldToExit - kExitShowAfter), 0.0f, 1.0f);
        const ui::Fonts &fonts = context_.fonts;
        const std::string words = tr("Keep holding to close ORION");
        const char *label = words.c_str();
        const Rect r = hold_panel();
        list.push_opacity(exit_shown());
        glass_panel(list, paint, r, 32.0f);
        const float cx = r.x + 40.0f;
        const float cy = r.y + 32.0f;
        list.ring(cx, cy, 14.0f, 3.0f, theme_.text.with_alpha(0.2f));
        list.arc(cx, cy, 14.0f, 3.0f, -1.5707963f, -1.5707963f + 6.2831853f * progress,
                 theme_.accent);
        ui::text(list, fonts.semibold, label, r.x + 70.0f, r.y + 40.0f, 22, theme_.text);
        list.pop_opacity();
    }

    // The theme's panels have a build of their own: a hard shadow, a bevel,
    // pixels, strokes of a pen, cut corners. ORION's glass is round, and its
    // sheen, its shadow and its white rim stood out of them.
    bool built_apart() const
    {
        switch (theme_.style)
        {
        case ui::SurfaceStyle::hard:
        case ui::SurfaceStyle::bevel:
        case ui::SurfaceStyle::pixel:
        case ui::SurfaceStyle::sketch:
            return true;
        default:
            return theme_.corner != ui::Corner::round;
        }
    }

    // A frosted panel with a glossy sheen and a polished rim: the glass ORION's
    // menus are made of. In a theme that builds its panels its own way, one of
    // those.
    void glass_panel(gfx::DrawList &list, ui::Painter &paint, const Rect &r, float radius) const
    {
        glass_panel(list, paint, r, radius, bar_glass_, 0.38f);
    }
    void glass_panel(gfx::DrawList &list, ui::Painter &paint, const Rect &r, float radius,
                     Color tint, float shadow) const
    {
        if (built_apart())
        {
            // A pen's four strokes make a box: its paper has no round ends.
            const bool boxed = theme_.style == ui::SurfaceStyle::sketch;
            paint.surface(r, boxed ? std::min(radius, theme_.radius_card) : radius, tint,
                          theme_.outline, 1.0f);
            return;
        }
        list.shadow({r.x, r.y + 12.0f, r.w, r.h}, radius, 34.0f, Color::rgb(0x000000, shadow));
        paint.surface(r, radius, tint, theme_.light, 1.0f);
        sheen(list, r, radius);
    }

    // Light falling on glass from above: brightest at the top edge and gone
    // by the bottom, inside a faint rim.
    static void sheen(gfx::DrawList &list, const Rect &r, float radius, bool rim = true)
    {
        list.gradient_rect(r, radius, Color::rgb(0xffffff, 0.14f), Color::rgb(0xffffff, 0.0f));
        if (rim)
            list.bordered_rect(r, radius, Color::rgb(0x000000, 0.0f), 1.0f,
                               Color::rgb(0xffffff, 0.14f));
    }

    // Controller glyphs as frosted caps lettered in the theme's text (the
    // page's or a panel's): no grey outline to fight the glass they sit on.
    ui::GlyphStyle glyphs(bool on_page) const
    {
        const ui::Theme &theme = on_page ? page_theme() : theme_;
        const Color ink = on_page && theme.page_text.a > 0.0f ? theme.page_text : theme.text;
        return ui::GlyphStyle::frosted(ink, on_page ? page_ground() : ui::solid_surface(theme),
                                       on_page ? theme.page_halo : Color::rgb(0x000000, 0.0f));
    }

    // The tab bar draws its own frosted track; this adds the same gloss, on
    // the track and no further: with the corners it has, and where the row is
    // longer than its place only on what shows of it.
    void draw_tab_sheen(gfx::DrawList &list, const ui::Painter &paint) const
    {
        const int count = static_cast<int>(tabs_.tabs().size());
        if (count == 0 || shown_.chrome.tabs != orion::TabStyle::pills || built_apart())
            return;
        const Rect first = tabs_.tab_rect(context_.fonts, 0);
        const Rect last = tabs_.tab_rect(context_.fonts, count - 1);
        const Rect track{first.x, first.y, last.x + last.w - first.x, first.h};
        const Rect place = tabs_.bounds();
        list.push_clip({place.x, track.y, place.w, track.h});
        sheen(list, track, paint.control_radius(track), false); // the bar has a rim of its own
        list.pop_clip();
    }

    // What the system said to a launch, or a note: a glass card at the top of
    // the screen, or at its foot (note_card() says where and why).
    void draw_launch_card(gfx::DrawList &list, ui::Painter &paint) const
    {
        const NoteCard note = note_card();
        float shown = tween::cubic_out(launch_card_.value);
        // The panel that counts down to closing ORION has its place while
        // Circle is held; a note that reaches there comes back after it.
        if (!note_low_ && exit_shown() > 0.0f && note.card.x + note.card.w > hold_panel().x - 12.0f)
            shown *= 1.0f - exit_shown();
        if (shown <= 0.01f)
            return;
        list.push_opacity(shown);
        glass_panel(list, paint, note.card, 34.0f);
        const Color dot = launch_ok_ ? theme_.success : theme_.warning;
        const Rect &card = note.card;
        list.glow({card.x + 28.0f, card.y + 27.0f, 14.0f, 14.0f}, 7.0f, 10.0f,
                  dot.with_alpha(0.6f));
        list.circle(card.x + 35.0f, card.y + 34.0f, 7.0f, dot);
        for (std::size_t i = 0; i < note.lines.size(); ++i)
            ui::text(list, context_.fonts.semibold, note.lines[i].c_str(), card.x + 60.0f,
                     card.y + 43.0f + kNoteLine * static_cast<float>(i), 24, theme_.text);
        list.pop_opacity();
    }

    // Where across the screen a note may stand. Over the library, anywhere.
    // What is open has its heading up there, and a note over a part of it left
    // the rest of a word beside it: it stands next to the drawer, or next to
    // the heading, where there is more room.
    struct Span
    {
        float left = kMargin;
        float right = gfx::kVirtualWidth - kMargin;
    };
    Span note_room() const
    {
        const ui::Fonts &fonts = context_.fonts;
        // At the foot, it stands beside the buttons while there are any.
        if (note_low_ && (selecting_ || arranging_) && fonts.semibold.font != nullptr)
            return {kMargin, gfx::kVirtualWidth - kMargin - hint_row().width - 58.0f};
        const auto beside = [](const Rect &panel, float heading_end)
        {
            constexpr float kApart = 28.0f;
            const Span drawer{kMargin, panel.x - kApart};
            const Span heading{heading_end + kApart,
                               std::min(panel.x + panel.w, gfx::kVirtualWidth) - 48.0f};
            return drawer.right - drawer.left > heading.right - heading.left ? drawer : heading;
        };
        if (fonts.semibold.font == nullptr || count_covered())
            return {};
        // The one on top, as draw() has them.
        if (setup_.is_open())
            return beside(setup_.sheet().panel_rect(), setup_.sheet().title_end(fonts));
        if (romm_browser_.is_open())
            return beside(romm_browser_.sheet().panel_rect(), romm_browser_.heading_end(fonts));
        if (settings_.is_open())
            return beside(settings_.sheet().panel_rect(), settings_.sheet().title_end(fonts));
        if (details_.is_open())
            return beside(details_.sheet().panel_rect(), details_.sheet().title_end(fonts));
        return {};
    }

    // Settings, the setup and RomM's screen show how far a download is in a
    // place of their own, over the card's. Under them an edge of the card
    // still looked out.
    bool count_covered() const
    {
        return launch_progress_ &&
               (settings_.is_open() || setup_.is_open() || romm_browser_.is_open());
    }

    // The full screen view has its tabs and its clock at the top, and nothing
    // at its foot: a note lies there. What opens over the view has notes at
    // the top, as it has them everywhere.
    bool note_goes_low() const
    {
        const bool opened = settings_.is_open() || setup_.is_open() || details_.is_open() ||
                            romm_browser_.is_open() || activity_.is_open() ||
                            whats_new_.is_open() || launch_scene_.running();
        return full() && !opened;
    }

    // The card comes and goes; one that is up is moved aside for what opens,
    // and a new one comes in where it will stand. From the foot of the screen
    // to its top it does not fly: it goes, and comes in there.
    void place_note(float dt, float omega)
    {
        const bool coming = launch_card_.value <= 0.01f;
        if (coming)
            note_low_ = note_goes_low();
        const bool there = note_low_ == note_goes_low();
        launch_card_.target = launch_shown_ > 0.0f && !count_covered() && there ? 1.0f : 0.0f;
        launch_card_.update(dt, omega);
        if (coming && launch_card_.target <= 0.0f)
            return; // there is none
        const Span room = note_room();
        for (const auto &[edge, to] :
             {std::pair{&note_left_, room.left}, std::pair{&note_right_, room.right}})
        {
            edge->target = to;
            edge->update(dt, omega);
            if (coming)
                edge->snap(to);
        }
    }

    // A note's lines and the card they stand on. It lies at the top. Further
    // down it covered what the player was at: the last rows of a list, the
    // buttons of a screen, what a search did not find, the names under the
    // covers. (The full screen view has none of these: note_goes_low().)
    struct NoteCard
    {
        std::vector<std::string> lines;
        Rect card;
    };
    NoteCard note_card() const
    {
        const auto measure = [this](std::string_view text)
        { return context_.fonts.semibold.font->measure(text, 24.0f); };
        // A long one (an error with its reason) takes a second line, or a
        // third where it has less room, and only what they cannot hold is cut.
        constexpr float kLongest = 1400.0f;
        const Span room = note_room();
        const float longest = std::min(room.right - room.left - 96.0f, kLongest);
        NoteCard note;
        note.lines = {launch_message_};
        if (measure(launch_message_) > longest)
            note.lines =
                ui::wrap_text(launch_message_, longest, longest < kLongest ? 3 : 2, measure);
        float width = 0.0f;
        for (const std::string &line : note.lines)
            width = std::max(width, measure(line));
        width += 96.0f;
        const float height = 68.0f + kNoteLine * static_cast<float>(note.lines.size() - 1);
        // It comes down from the edge of the screen, or up from it.
        const float away = 24.0f * (1.0f - tween::cubic_out(launch_card_.value));
        const float top = note_low_ ? kNoteFoot - height + away : kNoteTop - away;
        // In the middle of the screen, moved only as far as its room asks.
        const float centre =
            std::min(std::max(gfx::kVirtualWidth * 0.5f, note_left_.value + width * 0.5f),
                     note_right_.value - width * 0.5f);
        note.card = {centre - width * 0.5f, top, width, height};
        return note;
    }
    // How much of a note stands where something else at the screen's top
    // would, from one x to another: 0 none, 1 all of it.
    float note_over(float from, float to) const
    {
        if (note_low_ || launch_card_.value <= 0.01f)
            return 0.0f;
        const Rect card = note_card().card;
        return card.x + card.w > from - 12.0f && card.x < to + 12.0f
                   ? tween::clamp01(launch_card_.value)
                   : 0.0f;
    }

    // The keyboard overlay: a veil, what is being typed in a field, the keys.
    void draw_keyboard(ui::Canvas &canvas, ui::Painter &paint) const
    {
        gfx::DrawList &list = canvas.list;
        const float shown = tween::cubic_out(keyboard_shown_.value);
        // A light veil: the filtered covers above the panel are the point.
        list.rounded_rect({0, 0, gfx::kVirtualWidth, gfx::kVirtualHeight}, 0,
                          Color::rgb(0x000000, 0.22f * shown));
        list.push_opacity(shown);
        list.push_transform(1.0f, 0.0f, 0.0f, 0.0f, 40.0f * (1.0f - shown));
        if (clear_keys())
        {
            // Frosted glass from the sky and covers behind; it is opaque to the
            // overlay, so nothing drawn above the glass capture shows through.
            glass_panel(list, paint, kSearchPanel, theme_.radius_card, Color::rgb(0xffffff, 0.05f),
                        0.25f);
        }
        else
        {
            // The theme's own panel, on its own colour where it is see-through.
            paint.fill(kSearchPanel, theme_.radius_card, ui::solid_surface(theme_));
            paint.panel(kSearchPanel);
        }
        draw_typed(list, paint);
        keys_.draw(canvas);
        list.pop_transform();
        list.pop_opacity();
    }

    // The keyboard is clear glass where that can be read: white letters on
    // the blurred page of a glass theme whose page is dark.
    bool clear_keys() const
    {
        return theme_.style == ui::SurfaceStyle::glass &&
               ui::contrast_ratio(Color::rgb(0xffffff), theme_.page) >= 7.0f;
    }

    // What is being typed, in its field; an empty one says what is wanted.
    void draw_typed(gfx::DrawList &list, ui::Painter &paint) const
    {
        const Rect field = kSearchField;
        const bool search = typing_ == Typing::search || typing_ == Typing::none;
        // A password shows as stars, a character each.
        const std::string typed = orion::typing_shown(typing_, search ? query_ : name_);
        const std::string wanted = orion::typing_hint(typing_);
        const bool empty = typed.empty();
        const bool caret = !empty || std::fmod(clock_, 1.0f) < 0.5f;
        const float room = field.w - 60.0f; // less its round ends and the caret
        // A hint too long for the field (another language) is a little smaller.
        if (!clear_keys())
        {
            const auto width = [&paint](std::string_view text)
            { return paint.body_width(text, 24.0f); };
            const ui::FittedText hint = ui::shrink_body(paint, wanted, 24.0f, room);
            paint.field(field, orion::typing_end(typed, room, width), caret, {}, hint.text,
                        hint.size);
            return;
        }
        list.rounded_rect(field, field.h * 0.5f, Color::rgb(0xffffff, 0.08f));
        list.bordered_rect(field, field.h * 0.5f, Color::rgb(0x000000, 0.0f), 1.0f,
                           Color::rgb(0xffffff, 0.18f));
        const ui::FontRef &font = context_.fonts.regular;
        const float wide = font.font->measure(wanted, 25.0f);
        const float size = empty && wide > room ? std::max(25.0f * room / wide, 18.0f) : 25.0f;
        const auto width = [&font, size](std::string_view text)
        { return font.font->measure(text, size); };
        const std::string text =
            empty ? ui::fit_text(wanted, room, width) : orion::typing_end(typed, room, width);
        ui::text(list, font, text.c_str(), field.x + 28, field.y + 37, size,
                 empty ? Color::rgb(0xffffff, 0.66f) : Color::rgb(0xffffff));
        if (caret)
            list.rounded_rect(
                {empty ? field.x + 26 : field.x + 30 + width(text), field.y + 13, 2.5f, 30}, 1.0f,
                theme_.accent);
    }

    app::Context &context_;
    const std::string own_id_;   // ORION's own title ID (own_title_id)
    orion::ThemeLibrary themes_; // before the look, which is read through it
    orion::LanguageLibrary languages_;
    std::array<std::string, 7> hint_words_; // the hint bar's words (use_language)
    std::array<ui::Hint, 7> hints_{};
    std::array<std::string, 7> mode_words_;
    std::string nested_word_;
    std::array<ui::Hint, 7> nested_hints_{};
    std::array<ui::Hint, 4> empty_hints_{}; // where there is no title
    std::array<ui::Hint, 4> empty_nested_hints_{};
    std::string turn_word_;
    std::array<ui::Hint, 8> cases_hints_{}; // with Turn, in Cases view
    std::array<ui::Hint, 8> cases_nested_hints_{};
    std::array<ui::Hint, 4> select_hints_{};
    std::array<ui::Hint, 3> arrange_hints_{};
    std::string close_word_; // over an opened case (More, Open case)
    ui::Hint look_hint_{};
    orion::Look look_;  // the main look, as Settings edits it
    orion::Look shown_; // what the active tab wears (its own theme, or look_)
    orion::LibraryPrefs prefs_;
    ui::Theme theme_;
    bool reduced_ = false;
    library::TitleSet favourites_;
    orion::PlayLog plays_;
    // Titles' sizes: the system's (orion/sizes.hpp), and their files' own
    // (size_of).
    std::unordered_map<std::string, std::uint64_t> sizes_;
    orion::GameSizes game_sizes_;
    std::string sized_id_; // the focused title focused_bytes_ is for
    std::uint64_t focused_bytes_ = 0;
    std::string home_space_;   // the console's free space, over the covers
    bool space_asked_ = false; // the helper was asked once since ORION opened
    std::string art_folder_;   // where box art is (find_art_folder)
    std::string art_home_;     // that folder as the settings name it (art_dir)
    orion::ArtMove art_move_;  // box art on its way to another one
    orion::DrivesThere drives_there_;
    bool art_drive_here_ = true;   // the drive that folder is on is plugged in
    bool art_unread_ = false;      // it just was: the covers on it are being looked for
    bool art_refused_ = false;     // the folder took no picture, on a full drive say
    float art_look_ = 0.0f;        // since a drive that is not there was looked for
    bool art_move_failed_ = false; // which is not tried again by itself,
    bool art_move_waits_ = false;  // or not until the drive it goes to is there
    bool art_slot_asked_ = false;  // the helper, whether an empty one is
    bool art_chosen_ = false;      // its folder, since ORION opened
    orion::BackdropCopies backdrop_copies_;
    bool backdrops_traced_ = false;  // a run whose numbers are yet to be written down
    bool backdrops_waiting_ = false; // titles joined during a run: another follows it
    bool backdrops_asked_ = false;   // asked for since ORION opened, and so
    bool songs_asked_ = false;       // the games' own songs (request_wanted)
    std::unordered_set<std::string> payload_asked_; // the lines ORION's payload was given
    orion::RegisteredTitles registered_; // the system's titles beyond the homebrew folders
    bool look_due_ = false;              // they are to be looked for once more
    bool helper_listed_ = false;         // what is installed was listed since ORION opened,
    bool look_sees_all_ = false;         // and the look under way reads that
    std::unordered_set<std::string> unlisted_ids_; // the system lost them: in removed_ids_ too
    orion::Arrivals arrivals_;               // installed since ORION opened, not registered yet
    bool scan_asked_ = false;                // someone asked for a scan: its end is told
    orion::BackdropCopies icon_copies_;      // the home screen's icon0.png (request_icons)
    std::vector<std::string> icons_waiting_; // to copy once the FTP server is free
    std::vector<std::string> icon_ids_;      // what the running copy is for
    std::string icon_manual_;                // the title the player asked a copy for
    std::string backdrop_candidate_;         // what the focused game shows (backdrop_of)
    std::string backdrop_drawn_;             // what is drawn now; it changes once faded out
    float backdrop_dwell_ = 0.0f;            // seconds the focus has rested on it
    float backdrop_alpha_ = 0.0f;
    orion::PageInk page_ink_;           // the veils of the pictures behind, and the inks on them
    Color bar_glass_;                   // of the panels that lie on the page
    std::vector<std::string> tab_keys_; // the key of each tab, in tab order
    std::string preview_return_;        // the tab to go back to after a tab's preview
    std::vector<int> view_;             // indices into the library, in display order
    std::vector<std::string> grid_ids_; // the covers as laid out: their titles,
    std::string grid_tab_;              // their tab,
    std::string grid_query_;            // their search,
    bool grid_row_ = false;             // and whether in the full screen view's one row
    std::string query_;
    std::string name_; // a tab name being typed
    Typing typing_ = Typing::none;
    std::string menu_title_; // the title a menu is about
    std::string menu_tab_;   // the tab a menu (or a rename) is about
    ui::TabBar tabs_;
    ui::TabBar subtabs_;        // the systems, under the Emulators tab (grouped)
    ui::TabBarStyle tabs_look_; // both as the usual view has them (restyle)
    ui::TabBarStyle subtabs_look_;
    orion::FullScreen full_;            // in their place, the pickers' and the grid's (full())
    ui::CardItem full_case_;            // the title whose case stands in it
    bool full_case_wanted_ = false;     // the one in focus has no picture to fill the screen
    tween::Spring room_;                // how much of the bars' room the covers have, 0 to 1
    tween::Spring foot_;                // and of the buttons' at the foot of the screen
    float bars_age_ = 0.0f;             // seconds since what is round them came
    float full_clock_ = 0.0f;           // seconds until its clock is read again
    std::vector<std::string> sub_keys_; // the row under the bar: "sys:..." or a tab and its own
    // Emulators' systems, kept for when that tab is on the bar (fill_subrow).
    std::vector<std::string> system_keys_;
    std::vector<ui::TabItem> system_tabs_;
    // The tabs inside each tab on the bar, by that tab's key.
    std::map<std::string, std::vector<std::pair<std::string, ui::TabItem>>> child_rows_;
    ui::GridView grid_;
    ui::Carousel continue_;                 // what was played last, over the All tab
    ui::Carousel cases_;                    // Cases view: the grid's items as a shelf of cases
    std::vector<int> continue_view_;        // indices into the library, newest first
    std::vector<std::string> continue_ids_; // the row as laid out: its titles
    bool continue_focus_ = false;           // the row has the focus
    ui::Select sort_;                       // the tab's order, in the header (Up from the top row)
    ui::Select view_pick_;                  // the tab's view (Grid, Cases, List), left of the sort
    bool header_on_view_ = false;           // of the two, the view picker has the focus
    ui::CardLook grid_card_;                // the grid's card as Grid view wears it
    bool header_focus_ = false;             // the sort picker has the focus
    ui::Pulse header_refusal_;
    std::string status_;            // what ORION is doing in the background, or empty
    std::string status_name_;       // the game's name in it (ActivityJob::name)
    float status_progress_ = -1.0f; // 0..1 when it can be measured
    bool status_fetch_ = false;     // it comes from a server (ActivityJob::fetch)
    tween::Spring status_shown_;
    ui::Keyboard keys_;
    ui::Menu menu_;
    // Remove: the question and what it is about.
    ui::Dialog dialog_;
    int remove_kind_ = 0;                         // the menu tag that asked (kItemRemoveHome, ...)
    std::string remove_id_;                       // the title or game it is about
    std::unordered_set<std::string> remove_ids_;  // or the ticked ones it names
    orion::DeleteHold remove_hold_;               // Cross held on a delete
    std::unordered_set<std::string> removed_ids_; // gone since the scan: on no tab
    orion::FolderDelete folder_delete_;
    // The game in focus was deleted here, and a server may have it too: its
    // copy comes under another ID once the library has been read again.
    struct Returning
    {
        library::OwnedGames game;
        std::string focus; // the title in focus: the game, then the one beside it
    };
    std::optional<Returning> returning_;
    library::Emulator emulator_; // the library's, without those: what the tabs and Settings list
    orion::SettingsPanel settings_;
    orion::SetupPanel setup_;
    bool setup_pending_ = false;     // the setup opens on the first frame (it needs feedback)
    bool launch_after_pick_ = false; // the emulator menu opened because a game was started
    std::string now_playing_;        // the song Settings, Sound was last told of
    tween::Spring keyboard_shown_;
    std::string launch_message_;
    bool launch_ok_ = false;
    bool launch_progress_ = false; // it counts a download (show_progress)
    bool launch_doing_ = false;    // it says what goes on (show_doing)
    bool launch_news_ = false;     // it came by itself (show_news)
    struct News
    {
        bool ok = false;
        std::string message;
        std::optional<audio::Cue> cue;
    };
    static constexpr float kNewsSeconds = 5.0f;
    static constexpr float kGlance = 2.0f; // seconds: seen for less, it was not read
    static constexpr float kNoteTop = 28.0f;
    static constexpr float kNoteFoot = 1052.0f; // where one at the foot ends
    static constexpr float kNoteLine = 32.0f;   // from one line of a note to the next
    static constexpr std::size_t kNewsWaiting = 4;
    static constexpr float kLaunchPending = 30.0f;
    std::deque<News> news_;       // waits until the note that is up has been read
    float launch_shown_ = 0.0f;   // seconds the card stays
    float launch_pending_ = 0.0f; // seconds before another launch is taken
    float launch_exit_ = 0.0f;    // seconds until ORION closes for a launch
    orion::HandOver hand_over_;   // a request on its way to the launch helper, with that
    orion::HelperWatch helper_;   // whether the one that was sent runs
    // While ORION is to close for it: the note, from the reason, should it not.
    std::function<std::string(const std::string &why)> no_helper_;
    std::string started_;        // where that is a start: the title, as the log names it
    bool firmware_told_ = false; // that the helpers do not know the console's
    bool hold_armed_ = false;    // Circle went down while browsing
    float hold_back_ = 0.0f;     // seconds it has been held since
    tween::Spring launch_card_;
    bool note_low_ = false;   // the card lies at the foot of the screen (note_goes_low())
    tween::Spring note_left_; // the room a note has (note_room())
    tween::Spring note_right_;
    orion::LaunchScene launch_scene_;
    std::string launch_scene_id_;    // the title in it
    ui::CardItem launch_scene_item_; // and its card
    bool launch_print_ = false;      // disc_wanted is a print for its disc, no picture of it
    float age_ = 0.0f;
    float clock_ = 0.0f;
    orion::Weather weather_;  // over the player's own picture (prefs_.picture_effect)
    bool art_manual_ = false; // the run was asked for in Settings: report it
    std::string art_for_;     // or in this game's menu, for it alone
    bool art_whole_ = false;  // it goes over the whole library (start_art)
    bool art_waits_ = false;  // it goes on once box art is in its new folder
    int art_sweep_ = 0;       // frames until the covers take new textures
    int generation_ = 0;      // the library's, as last rebuilt for
    // Games whose box art was asked for, and which picture (want_icons).
    std::unordered_map<std::string, std::string> wanted_icons_;
    int covers_let_go_ = 0;       // Library::covers_let_go when wanted_icons_ was last emptied
    std::string folder_emulator_; // the emulator a game folder being typed is for
    std::string medium_id_;       // the game being looked at (follow_medium)
    float medium_rest_ = 0.0f;    // and for how long, seconds
    std::unordered_set<std::string> medium_asked_; // games it was done for
    // Last, so it is destroyed first: its thread stops before what it uses.
    orion::ArtFetcher art_{
        [](const std::string &url, std::size_t limit, std::string *body, std::string *error)
        { return sys::http_get(url, limit, body, error); }};
    // The picture of the disc or cartridge of the game being looked at
    // (follow_medium), beside a run for a whole library.
    orion::ArtFetcher medium_art_{
        [](const std::string &url, std::size_t limit, std::string *body, std::string *error)
        { return sys::http_get(url, limit, body, error); }};
    // A check whose request never returns cannot be stopped, only left
    // behind: Check now starts a new one (check_for_updates).
    std::unique_ptr<orion::UpdateCheck> updates_ = new_update_check();
    std::vector<std::unique_ptr<orion::UpdateCheck>> hung_checks_; // no answer came to them
    // Shared themes: the files fetched this run, by name; the ones that
    // could not be; the one the focus is on and how long until it is tried
    // on; the one the library wears as a preview and its look; and the one
    // chosen, kept when its file is here.
    std::unordered_map<std::string, std::string> shared_texts_;
    std::unordered_set<std::string> shared_failed_;
    std::string preview_wanted_;
    float preview_wait_ = 0.0f;
    std::string preview_file_;
    bool previewing_theme_ = false;
    orion::Look preview_look_;
    std::string keep_file_;
    // The shared themes. A source that is a folder (the PC preview's
    // HUI_THEME_FEED) is read from the disk.
    orion::ThemeCatalogue catalogue_{
        [](const std::string &url, std::size_t limit, std::string *body, std::string *error)
        {
            if (!url.empty() && url.front() == '/')
            {
                if (save::read_file(url, body, limit))
                    return true;
                *error = "cannot read " + url;
                return false;
            }
            return sys::http_get(url, limit, body, error);
        }};
    bool data_missing_ = false;          // no /data in ORION's sandbox (ShadowMountPlus)
    bool console_share_checked_ = false; // the sharing payload sent at start, if it was on
    bool console_share_waiting_ = false; // switched on: the password is being asked for
    float console_share_sent_ = 0.0f;    // clock_ when it was last sent; 0 when it has answered
    // Title music: the player's songs by name, what each title plays (empty:
    // none), the title the focus rests on and for how long, and the copier
    // of the system's snd0.at9 files.
    std::unordered_map<std::string, std::string> hover_names_;
    std::unordered_map<std::string, std::string> music_paths_;
    std::string music_focus_;
    float music_dwell_ = 0.0f;
    orion::BackdropCopies sound_copies_;
    // The title the system is being asked about, and from when (clock_) to ask
    // again about those it gave no answer for.
    std::string music_asking_;
    std::unordered_map<std::string, float> music_later_;
    // Wide covers: the copies being made, and the titles already asked for.
    orion::WideCopies wide_copies_;
    std::unordered_set<std::string> wide_asked_;
    bool picking_music_ = false;            // the browser lists music, not pictures
    bool picking_background_ = false;       // ... a picture for behind the library, not a title
    bool background_from_settings_ = false; // ... opened from Settings, which it returns to
    // Select several: the ticked titles' ids.
    // A new tab: inside which tab it goes (New tab inside this one), or
    // whether to ask once it is named (Settings' New tab), and the asking.
    std::string new_tab_parent_;
    bool new_tab_ask_ = false;
    std::string new_tab_key_;
    std::vector<std::string> place_keys_;
    bool selecting_ = false;
    std::unordered_set<std::string> selected_;
    // Move within this tab: the title carried, and what to go back to.
    bool arranging_ = false;
    std::string arranged_id_;
    std::string arrange_sort_was_;
    std::vector<std::string> arrange_order_was_;
    ui::Pulse arrange_refusal_;
    bool watcher_sent_ = false; // the rest-mode watcher went out while its setting was on
    // Find other art: the title looked through, its picture before, the
    // covers so far, the one shown, and whether the full one is coming.
    orion::GridPicker picker_{grid_http()};
    std::string preview_id_;
    std::string preview_name_;
    std::string preview_query_; // the name searched for
    std::string preview_was_;
    bool preview_asked_ = false;    // false: waiting for the picker to be free
    std::string grid_key_;          // keys.txt's, as last read
    orion::KeyPage key_page_;       // the key typed on a phone or PC (http://<console>:9062)
    orion::WhatsNew whats_new_;     // this version's notes, once after an update
    orion::ActivityPanel activity_; // L3: every install and download, with its progress
    bool whats_new_checked_ = false;
    // RomM: the sync, a game being downloaded, a pairing under way.
    orion::RommSync romm_sync_{[](const std::string &url, const std::vector<std::string> &headers,
                                  std::size_t limit, std::string *body, std::string *error)
                               { return sys::http_get(url, headers, limit, body, error); }};
    // A game from RomM, or from a network drive (smb://, orion/shares.hpp).
    // The files of RomM's games that are folders there, of those that came
    // since the library was read: by the list of them (library/game_set.hpp).
    std::unordered_map<std::string, std::shared_ptr<const library::GameSet>> sets_;
    orion::FileDownload romm_download_{
        [this](const std::string &url, const std::vector<std::string> &headers,
               const std::string &path, std::size_t limit, orion::CameAlong *along,
               std::string *error)
        {
            if (url.rfind(orion::kShareScheme, 0) == 0)
                return orion::download_share_file(context_.library.state_dir, url, path, along,
                                                  error);
            return orion::download_romm_file(context_.library.state_dir, url, headers, path, limit,
                                             along, error);
        }};
    // The network drives' games, looked for at start and from Settings.
    orion::ShareScan share_scan_{
        [](const sys::SmbLogin &login, const std::string &folder, int depth, std::size_t most,
           std::vector<sys::SmbEntry> *entries, std::string *error)
        { return sys::smb_list(login, folder, depth, most, entries, error); }};
    bool shares_scanned_ = false;
    bool share_scan_again_ = false; // a drive was added during the look through the others
    orion::Share pending_share_;    // a drive being typed in: its address, then its user
    std::string pending_password_;  // ... and its password
    bool finding_shares_ = false;   // the drive was found: its folders are asked for next
    orion::DriveFinder finder_{sys::smb_find_servers, sys::smb_shares};
    std::vector<sys::SmbServer> found_servers_;
    std::vector<std::string> found_shares_;
    // Drives being tried before they are kept, the first of them now.
    struct ShareTrial
    {
        orion::Share share;
        std::string password;
    };
    std::deque<ShareTrial> share_trials_;
    orion::ShareListing share_check_{sys::smb_list};
    // Lines of Settings that stay until there is something newer to say:
    // what the last look on the network drives found, and RomM's list.
    orion::KeptLine share_status_;
    orion::Fetch romm_fetch_ = orion::Fetch::romm_game; // what it brings, for its words
    std::string romm_downloading_id_;
    std::string romm_downloading_name_;
    std::shared_ptr<RommPairing> romm_pairing_;
    orion::KeptLine romm_status_;
    bool romm_auto_synced_ = false;
    std::unordered_set<std::string> romm_art_asked_; // RomM games whose cover was asked for
    orion::RommBrowser romm_browser_;
    std::deque<orion::RommEntry> romm_queue_;    // picked games waiting their turn
    bool romm_continue_after_ = false;           // that launch is a Continue
    bool romm_launch_after_ = false;             // the download is a launch's: start it after
    std::unordered_set<std::string> art_asked_;  // games a run by itself took
    std::unordered_set<std::string> full_asked_; // games a run took for a full cover
    // The art server's address (orion::art_server_address), read once.
    std::string art_server_ = orion::art_server_address(context_.library.state_dir);

    bool art_paused_for_romm_ = false;                    // a box art run stopped for a RomM game
    std::unordered_set<std::string> romm_save_checked_;   // games whose RomM save was looked at
    std::unordered_map<std::string, long long> romm_ids_; // RomM's ids by file name
    std::optional<NewerSave> romm_save_coming_;           // a save or state on its way from RomM
    std::string menu_label_;                              // the label a rename is for
    bool continue_next_ = false;  // the next launch continues from the last state
    int romm_picked_here_ = 0;    // picked games that came, in this run of the queue
    int romm_picked_missing_ = 0; // and those that did not
    // Picked games the library does not list yet (file, name): added once in.
    std::vector<std::pair<std::string, std::string>> romm_unlisted_;
    std::vector<std::string> preview_files_;
    int preview_index_ = 0;
    bool keeping_ = false;
    // Choose picture…: where the browser is (empty: the places), what is
    // there, and the page shown.
    std::string pick_dir_;
    std::vector<std::pair<std::string, std::string>> pick_places_;
    std::vector<std::string> pick_dirs_;
    std::vector<std::string> pick_files_;
    // Install a PS5 game…: the drive and folder browsed, what it holds, the
    // game chosen, where it may go, and the job.
    orion::Share install_share_;
    std::string install_dir_;
    bool install_browsing_ = false;
    int install_page_ = 0;
    std::vector<sys::SmbEntry> install_entries_;
    orion::ShareListing install_listing_{sys::smb_list, orion::read_share_head};
    sys::GameSource install_source_;
    std::string install_name_;
    std::uint64_t install_size_ = 0;
    std::vector<orion::InstallPlace> install_places_;
    orion::GameInstall game_install_{sys::copy_game};
    // A package going to the console's installer, streamed from its drive.
    orion::PackageServer package_server_;
    std::string package_token_;
    std::string package_name_;
    float package_asked_ = 0.0f;
    // An ELF program sent (send_program): the loader's answer, -1 until it comes.
    std::shared_ptr<std::atomic<int>> program_sent_;
    std::string program_name_;
    std::string program_id_;
    // The installed app the system is asked to uninstall (start_uninstall).
    std::string uninstall_token_;
    std::deque<std::string> uninstall_queue_; // apps waiting for the system's uninstall
    std::string uninstall_id_;
    std::string uninstall_name_;
    float uninstall_asked_ = 0.0f;
    bool package_answered_ = false;
    bool package_trouble_told_ = false;            // that its drive does not give it
    orion::Installed installed_content_;           // what the console has, for the browser
    PackageJob package_job_;                       // the one going to the installer now
    std::deque<PackageJob> package_queue_;         // the ones waiting their turn
    std::vector<orion::PackageId> packages_taken_; // read whole by the installer this session
    std::vector<orion::ActivityJob> finished_;     // ended this session, the latest first
    std::vector<orion::KeptLine> finished_words_;  // how each of them is said, at its place
    int pick_page_ = 0;
    // The page a menu of tabs or labels shows, which one, and where its
    // first entry on the page is.
    int menu_page_ = 0;
    PagedMenu paged_ = PagedMenu::none;
    int menu_maker_ = 0; // whose consoles the menu shows (library::machine_makers)
    int page_focus_ = 0;
    float check_started_ = 0.0f; // clock_ when the running check began
    // The last scan, the last look for box art, the last check for an update
    // and the themes players shared, as Settings tells of them.
    orion::KeptLine scan_status_;
    orion::KeptLine art_status_;
    orion::KeptLine art_move_status_;
    orion::KeptLine update_status_;
    orion::KeptLine shared_status_;
    bool update_asked_ = false;        // the check this launch makes by itself has started
    bool manual_update_check_ = false; // the running check was asked for: say how it went
    orion::UpdateInstaller installer_{
        [](const std::string &url, std::size_t limit, std::string *body, std::string *error)
        { return sys::http_get(url, limit, body, error); },
        [](const std::string &url, const std::string &path, std::size_t limit, std::string *error)
        { return sys::http_download(url, path, limit, error); }};
    // What ORION has not finished and its end would cut short, as it is
    // written down.
    std::vector<orion::OpenJob> open_jobs_;
    // What happens once the player agrees to the question that is open
    // (ask_first), and that they agreed to cut those short (ask_before_closing).
    std::function<void(app::Feedback &)> if_agreed_;
    bool closing_agreed_ = false;
    bool update_waiting_ = false;       // an update is ready: ask when nothing else is open
    bool dialog_update_ = false;        // the dialog asks about the update, not a removal
    bool dialog_info_ = false;          // the dialog only tells something (OK)
    bool dialog_missing_ = false;       // the dialog asks about a game's missing file
    std::string missing_id_;            // that game
    bool missing_continues_ = false;    // it was to go on from its save state
    std::string start_anyway_;          // the one the player started without its file
    orion::TitleDetails details_;       // a title's page (Details… in its menu)
    bool space_changed_ = false;        // games came or went since (ask_changed_space)
    float drive_space_asked_ = -1.0f;   // clock_ when the helper was sent for the drives' space
    std::int64_t drive_space_time_ = 0; // when the answer shown was written (changed_at)
    float playtime_asked_ = -1.0f;      // clock_ when the play time reader was sent
    // The helper's send: -1 while trying, 0 sent, else the errno of the last try.
    std::shared_ptr<std::atomic<int>> helper_error_;
    bool helper_noted_ = false;
    std::int64_t playtime_time_ = 0; // when the system's play time read was written
    std::int64_t apps_time_ = 0;     // when the payload's list of installed apps was
    float last_dt_ = 0.0f;
    std::string details_id_; // the title it shows
    std::string info_title_; // a message waiting to be shown
    std::string info_body_;
};

} // namespace

std::unique_ptr<app::Concept> make_library(app::Context &context)
{
    return std::make_unique<Library>(context);
}

} // namespace hui::concepts
