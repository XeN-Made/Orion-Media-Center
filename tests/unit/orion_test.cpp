// ORION Media Center - Tests: ORION's saved preferences and look.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/save_file.hpp"
#include "library/json.hpp"
#include "orion/look.hpp"
#include "orion/prefs.hpp"
#include "orion/theme_file.hpp"

#include <gtest/gtest.h>

#include <cstdio>
#include <string>

namespace hui
{
namespace
{

std::string fresh_dir(const char *name)
{
    const std::string dir = ::testing::TempDir() + name;
    EXPECT_TRUE(save::ensure_directory(dir));
    std::remove((dir + "/library.json").c_str());
    std::remove((dir + "/theme.json").c_str());
    return dir;
}

TEST(Json, QuotesWhatAWriterNeeds)
{
    EXPECT_EQ(json::quote("plain"), "\"plain\"");
    EXPECT_EQ(json::quote("a\"b\\c\nd\x01"), "\"a\\\"b\\\\c\\nd\\u0001\"");
    json::Value back;
    ASSERT_TRUE(json::parse(json::quote("RPGs \xe2\x98\x85 \"best\""), &back));
    EXPECT_EQ(back.string_or(""), "RPGs \xe2\x98\x85 \"best\"");
}

TEST(OrionPrefs, TabsAndPlacementsRoundTrip)
{
    const std::string dir = fresh_dir("orion-prefs");
    orion::LibraryPrefs prefs = orion::load_prefs(dir);
    EXPECT_TRUE(prefs.tabs.empty());
    EXPECT_EQ(prefs.last_tab, "all");
    EXPECT_TRUE(prefs.reopen_last_tab);
    EXPECT_TRUE(prefs.group_systems); // one Emulators tab unless asked otherwise
    prefs.group_systems = false;
    ASSERT_TRUE(orion::save_prefs(dir, prefs));
    EXPECT_FALSE(orion::load_prefs(dir).group_systems);
    prefs.group_systems = true;

    const std::string rpgs = prefs.add_tab("  RPGs \"2026\"  ").id;
    const std::string kids = prefs.add_tab("").id;
    EXPECT_NE(rpgs, kids);
    EXPECT_EQ(prefs.tab(kids)->name, "New tab");
    EXPECT_TRUE(prefs.place("PPSA01234", rpgs));
    EXPECT_TRUE(prefs.place("CUSA00001", kids));
    EXPECT_FALSE(prefs.place("PPSA01234", "nope"));
    EXPECT_FALSE(prefs.place("not an id", rpgs));
    // Moving a title takes it out of the tab it was in.
    EXPECT_TRUE(prefs.place("CUSA00001", rpgs));
    EXPECT_EQ(prefs.placement("CUSA00001")->id, rpgs);
    prefs.last_tab = "tab:" + rpgs;
    prefs.sort = "recent";
    prefs.moved_leave_shelf = false;
    ASSERT_TRUE(orion::save_prefs(dir, prefs));

    const orion::LibraryPrefs back = orion::load_prefs(dir);
    ASSERT_EQ(back.tabs.size(), 2u);
    EXPECT_EQ(back.tabs[0].name, "RPGs \"2026\"");
    EXPECT_EQ(back.placement("PPSA01234")->id, rpgs);
    EXPECT_EQ(back.placement("CUSA00001")->id, rpgs);
    EXPECT_EQ(back.last_tab, "tab:" + rpgs);
    EXPECT_EQ(back.sort, "recent");
    EXPECT_FALSE(back.moved_leave_shelf);
}

TEST(OrionPrefs, SystemsKeepTheirSwitchAndCore)
{
    const std::string dir = fresh_dir("orion-prefs-systems");
    orion::LibraryPrefs prefs;
    EXPECT_TRUE(prefs.system_enabled("Nintendo - Game Boy Advance")); // on until turned off
    prefs.set_system_enabled("Nintendo - Game Boy Advance", false);
    prefs.set_system_core("Nintendo - Nintendo DS", "desmume_libretro.so");
    ASSERT_TRUE(orion::save_prefs(dir, prefs));
    const orion::LibraryPrefs back = orion::load_prefs(dir);
    EXPECT_FALSE(back.system_enabled("Nintendo - Game Boy Advance"));
    EXPECT_TRUE(back.system_enabled("Nintendo - Nintendo DS"));
    EXPECT_EQ(back.system_core("Nintendo - Nintendo DS"), "desmume_libretro.so");
    EXPECT_EQ(back.system_core("Sega - Saturn"), "");
    // A core is a file name, never a path.
    ASSERT_TRUE(save::write_atomic(dir + "/library.json",
                                   R"({"systems": {"X": {"core": "../../evil.so"}}})")
                    .empty());
    EXPECT_EQ(orion::load_prefs(dir).system_core("X"), "");
}

TEST(OrionPrefs, TabsKeepTheirOwnThemes)
{
    const std::string dir = fresh_dir("orion-prefs-tab-themes");
    orion::LibraryPrefs prefs;
    EXPECT_EQ(prefs.tab_theme("games"), ""); // the main look until chosen
    prefs.set_tab_theme("games", "candy");
    prefs.set_tab_theme("sys:Nintendo - Game Boy Advance", "sunset-nebula");
    prefs.set_tab_theme("games", "paper"); // a second choice replaces the first
    ASSERT_TRUE(orion::save_prefs(dir, prefs));
    orion::LibraryPrefs back = orion::load_prefs(dir);
    EXPECT_EQ(back.tab_theme("games"), "paper");
    EXPECT_EQ(back.tab_theme("sys:Nintendo - Game Boy Advance"), "sunset-nebula");
    EXPECT_EQ(back.tab_theme("all"), "");
    back.set_tab_theme("games", ""); // back to the main look
    EXPECT_EQ(back.tab_theme("games"), "");
    EXPECT_EQ(back.tab_prefs.size(), 1u);
}

TEST(OrionPrefs, EachTabKeepsItsCoversSortAndPlace)
{
    const std::string dir = fresh_dir("orion-prefs-tab-settings");
    orion::LibraryPrefs prefs;
    EXPECT_EQ(prefs.tab_cover("games"), orion::CoverShape::automatic);
    prefs.set_tab_cover("sys:Sony - PlayStation 2", orion::CoverShape::portrait);
    prefs.set_tab_sort("sys:Sony - PlayStation 2", "recent");
    prefs.set_tab_hidden("media", true);
    prefs.set_tab_hidden("all", true); // any tab hides, All too
    prefs.set_tab_name("games", "  My \"Games\"\n ");
    prefs.set_tab_name("emulators", std::string(orion::kMaxTitleName + 1, 'x')); // too long
    ASSERT_TRUE(orion::save_prefs(dir, prefs));
    orion::LibraryPrefs back = orion::load_prefs(dir);
    EXPECT_EQ(back.tab_cover("sys:Sony - PlayStation 2"), orion::CoverShape::portrait);
    EXPECT_EQ(back.tab_sort("sys:Sony - PlayStation 2"), "recent");
    EXPECT_EQ(back.tab_sort("games"), "");
    EXPECT_TRUE(back.tab_hidden("media"));
    EXPECT_TRUE(back.tab_hidden("all"));
    EXPECT_EQ(back.tab_name("games"), "My \"Games\""); // one line, trimmed
    EXPECT_EQ(back.tab_name("emulators"), "");
    EXPECT_EQ(back.tab_name("media"), "");
    // Back to every default: the entry goes.
    back.set_tab_hidden("media", false);
    back.set_tab_hidden("all", false);
    back.set_tab_name("games", "");
    back.set_tab_cover("sys:Sony - PlayStation 2", orion::CoverShape::automatic);
    back.set_tab_sort("sys:Sony - PlayStation 2", "");
    EXPECT_TRUE(back.tab_prefs.empty());

    // A file from before tab_settings: its themes still apply.
    ASSERT_TRUE(
        save::write_atomic(dir + "/library.json", R"({"tab_themes": {"games": "candy"}})").empty());
    EXPECT_EQ(orion::load_prefs(dir).tab_theme("games"), "candy");
}

// The Library's view and a tab's own; a key ORION does not know is no view.
TEST(OrionPrefs, EachTabKeepsItsView)
{
    const std::string dir = fresh_dir("orion-prefs-views");
    orion::LibraryPrefs prefs;
    EXPECT_EQ(prefs.view, "grid");
    prefs.view = "list";
    prefs.set_tab_view("favourites", "cases");
    prefs.set_tab_view("games", "carousel");
    ASSERT_TRUE(orion::save_prefs(dir, prefs));
    orion::LibraryPrefs back = orion::load_prefs(dir);
    EXPECT_EQ(back.view, "list");
    EXPECT_EQ(back.tab_view("favourites"), "cases");
    EXPECT_EQ(back.tab_view("games"), "");
    back.set_tab_view("favourites", "");
    EXPECT_TRUE(back.tab_prefs.empty());
    ASSERT_TRUE(save::write_atomic(dir + "/library.json", R"({"view": "shelf"})").empty());
    EXPECT_EQ(orion::load_prefs(dir).view, "grid");
}

TEST(OrionPrefs, BoxArtLivesWhereThePlayerSays)
{
    const std::string dir = fresh_dir("orion-prefs-art-dir");
    orion::LibraryPrefs prefs;
    EXPECT_EQ(orion::art_folder(prefs, "/data/orion"), "/data/orion/art");
    prefs.art_dir = "/mnt/usb0/ORION/art";
    ASSERT_TRUE(orion::save_prefs(dir, prefs));
    EXPECT_EQ(orion::art_folder(orion::load_prefs(dir), "/data/orion"), "/mnt/usb0/ORION/art");
    EXPECT_TRUE(orion::valid_art_dir("/data/my art"));
    EXPECT_FALSE(orion::valid_art_dir("/system/art"));     // not under /data or /mnt
    EXPECT_FALSE(orion::valid_art_dir("/data/../system")); // no way out
    EXPECT_FALSE(orion::valid_art_dir("/data/art/"));
    EXPECT_FALSE(orion::valid_art_dir("art"));
    // A hand-edited file with a bad folder falls back to ORION's own.
    ASSERT_TRUE(save::write_atomic(dir + "/library.json", R"({"art_dir": "/etc/x"})").empty());
    EXPECT_EQ(orion::load_prefs(dir).art_dir, "");
}

TEST(OrionPrefs, GamesBringOrionBackUnlessToldNot)
{
    const std::string dir = fresh_dir("orion-prefs-return");
    orion::LibraryPrefs prefs;
    EXPECT_TRUE(prefs.return_on_close);
    prefs.return_on_close = false;
    ASSERT_TRUE(orion::save_prefs(dir, prefs));
    const orion::LibraryPrefs back = orion::load_prefs(dir);
    EXPECT_FALSE(back.return_on_close);
}

TEST(OrionPrefs, AGameKeepsTheEmulatorChosenForIt)
{
    const std::string dir = fresh_dir("orion-prefs-players");
    orion::LibraryPrefs prefs;
    prefs.set_game_player("rom-0123456789ab", "retroarch:snes9x_libretro.so");
    prefs.set_game_player("rom-00000000000c", "porpoise");
    prefs.set_game_player("not an id", "porpoise"); // refused
    ASSERT_TRUE(orion::save_prefs(dir, prefs));
    orion::LibraryPrefs back = orion::load_prefs(dir);
    EXPECT_EQ(back.game_player("rom-0123456789ab"), "retroarch:snes9x_libretro.so");
    EXPECT_EQ(back.game_player("rom-00000000000c"), "porpoise");
    EXPECT_EQ(back.game_players.size(), 2u);
    // Default again: the entry goes.
    back.set_game_player("rom-00000000000c", "");
    EXPECT_EQ(back.game_player("rom-00000000000c"), "");
    EXPECT_EQ(back.game_players.size(), 1u);
}

TEST(OrionPrefs, TitlesKeepThePlayersNames)
{
    const std::string dir = fresh_dir("orion-prefs-names");
    orion::LibraryPrefs prefs;
    prefs.set_title_name("PPSA90180", "Bay \"Deluxe\"");
    prefs.set_title_name("rom-0123456789ab", "Moon");
    prefs.set_title_name("not an id", "Nope");                                     // refused
    prefs.set_title_name("PPSA90181", std::string(orion::kMaxTitleName + 1, 'x')); // too long
    ASSERT_TRUE(orion::save_prefs(dir, prefs));
    orion::LibraryPrefs back = orion::load_prefs(dir);
    EXPECT_EQ(back.title_name("PPSA90180"), "Bay \"Deluxe\"");
    EXPECT_EQ(back.title_name("rom-0123456789ab"), "Moon");
    EXPECT_EQ(back.title_names.size(), 2u);
    back.set_title_name("PPSA90180", ""); // its own name again
    EXPECT_EQ(back.title_name("PPSA90180"), "");
    EXPECT_EQ(back.title_names.size(), 1u);
}

// The player's labels and their changes to ORION's come back from the file;
// a built-in label put back as it was is not kept, and a label deleted takes
// its titles and the tabs that default to it with it. A title can wear one
// of ORION's labels for another kind (a homebrew app wearing GAME).
TEST(OrionPrefs, LabelsKeepTheirTextColoursAndTitles)
{
    const std::string dir = fresh_dir("orion-prefs-labels");
    orion::LibraryPrefs prefs;
    orion::Label gba;
    gba.id = "gba";
    gba.fill = 0xff7aa8;
    prefs.set_label(gba);
    const std::string coop = prefs.add_label("  CO-OP  ", 0x3fe0c5, 0x08101c).id;
    EXPECT_EQ(coop, "l1");
    prefs.set_title_label("PPSA90180", coop);
    prefs.set_title_label("PPSA90181", "ps5");        // ORION's GAME on another kind
    prefs.set_title_label("PPSA90182", "Not an id!"); // not a label's id: not kept
    prefs.set_tab_label("homebrew", coop);
    prefs.set_tab_label("media", "Not an id!");
    ASSERT_TRUE(orion::save_prefs(dir, prefs));

    orion::LibraryPrefs back = orion::load_prefs(dir);
    ASSERT_NE(back.label("gba"), nullptr);
    EXPECT_EQ(back.label("gba")->fill, 0xff7aa8u);
    EXPECT_EQ(back.label("gba")->ink, orion::kOwnColour);
    EXPECT_TRUE(back.label("gba")->text.empty());
    ASSERT_NE(back.label(coop), nullptr);
    EXPECT_EQ(back.label(coop)->text, "CO-OP");
    EXPECT_TRUE(back.label(coop)->custom);
    EXPECT_EQ(back.label(coop)->ink, 0x08101cu);
    EXPECT_EQ(back.title_label("PPSA90180"), coop);
    EXPECT_EQ(back.title_label("PPSA90181"), "ps5");
    EXPECT_EQ(back.title_labels.size(), 2u);
    EXPECT_EQ(back.tab_label("homebrew"), coop);
    EXPECT_TRUE(back.tab_label("media").empty());

    gba.fill = orion::kOwnColour; // ORION's again: nothing to keep
    back.set_label(gba);
    EXPECT_EQ(back.label("gba"), nullptr);
    EXPECT_FALSE(back.remove_label("gba"));
    EXPECT_TRUE(back.remove_label(coop));
    EXPECT_EQ(back.title_labels.size(), 1u);
    EXPECT_TRUE(back.tab_label("homebrew").empty());
    EXPECT_TRUE(back.tab_prefs.empty()); // nothing else kept for it
    EXPECT_EQ(back.add_label("", 0, 0).text, "New label");
}

TEST(OrionPrefs, AutobootAndRestModeAreOffUntilTurnedOn)
{
    const std::string dir = fresh_dir("orion-prefs-wake");
    EXPECT_FALSE(orion::load_prefs(dir).autostart);
    EXPECT_FALSE(orion::load_prefs(dir).reopen_after_rest);
    orion::LibraryPrefs prefs;
    prefs.reopen_after_rest = true;
    ASSERT_TRUE(orion::save_prefs(dir, prefs));
    const orion::LibraryPrefs back = orion::load_prefs(dir);
    EXPECT_TRUE(back.reopen_after_rest);
    EXPECT_FALSE(back.autostart);
}

TEST(OrionPrefs, RomFoldersAreKept)
{
    const std::string dir = fresh_dir("orion-prefs-rom-folders");
    orion::LibraryPrefs prefs;
    prefs.rom_folders.push_back({"/mnt/usb0/roms", "", ""});
    prefs.rom_folders.push_back({"/data/games/psp", "Sony - PlayStation Portable", ""});
    prefs.rom_folders.push_back({"/mnt/usb0/games", "", "porpoise"});
    prefs.rom_folders.push_back({"/etc/nope", "", ""}); // not under /data or /mnt: dropped on load
    ASSERT_TRUE(orion::save_prefs(dir, prefs));
    const orion::LibraryPrefs back = orion::load_prefs(dir);
    ASSERT_EQ(back.rom_folders.size(), 3u);
    EXPECT_EQ(back.rom_folders[0].path, "/mnt/usb0/roms");
    EXPECT_EQ(back.rom_folders[1].system, "Sony - PlayStation Portable");
    EXPECT_EQ(back.rom_folders[1].emulator, ""); // RetroArch
    EXPECT_EQ(back.rom_folders[2].emulator, "porpoise");
    ASSERT_EQ(orion::game_folders(back).size(), 3u);
    EXPECT_EQ(orion::game_folders(back)[2].emulator, "porpoise");
}

TEST(OrionPrefs, BackgroundsCanBeToldApart)
{
    const std::string dir = fresh_dir("orion-prefs-backgrounds");
    orion::LibraryPrefs prefs;
    EXPECT_TRUE(prefs.game_backgrounds);
    EXPECT_FALSE(prefs.blurred_covers); // the sky, unless asked for
    EXPECT_TRUE(prefs.case_pictures);
    prefs.case_pictures = false;
    EXPECT_FALSE(prefs.square_covers); // SteamGridDB's portrait covers, unless asked for
    prefs.square_covers = true;
    EXPECT_TRUE(prefs.cases_3d);
    prefs.cases_3d = false;
    EXPECT_FLOAT_EQ(prefs.background_strength, 1.0f);
    prefs.blurred_covers = true;
    prefs.background_strength = 0.5f;
    ASSERT_TRUE(orion::save_prefs(dir, prefs));
    orion::LibraryPrefs back = orion::load_prefs(dir);
    EXPECT_TRUE(back.blurred_covers);
    EXPECT_FALSE(back.case_pictures);
    EXPECT_TRUE(back.square_covers);
    EXPECT_FALSE(back.cases_3d);
    EXPECT_NEAR(back.background_strength, 0.5f, 0.01f);
    // Out of range by hand: kept within it.
    ASSERT_TRUE(save::write_atomic(dir + "/library.json", R"({"background_strength": 7})").empty());
    EXPECT_FLOAT_EQ(orion::load_prefs(dir).background_strength, 1.0f);
}

TEST(OrionPrefs, PictureEffectIsKeptAndCheckedOnLoad)
{
    const std::string dir = fresh_dir("orion-prefs-picture-effect");
    orion::LibraryPrefs prefs;
    EXPECT_EQ(prefs.picture_effect, "none"); // the picture as it is, unless asked
    prefs.picture_effect = "snow";
    ASSERT_TRUE(orion::save_prefs(dir, prefs));
    EXPECT_EQ(orion::load_prefs(dir).picture_effect, "snow");
    // A key ORION does not know (by hand, or from a newer ORION) reads as none.
    ASSERT_TRUE(save::write_atomic(dir + "/library.json", R"({"picture_effect": "hail"})").empty());
    EXPECT_EQ(orion::load_prefs(dir).picture_effect, "none");
}

TEST(OrionPrefs, RemovingATabSendsItsTitlesHome)
{
    orion::LibraryPrefs prefs;
    const std::string a = prefs.add_tab("A").id;
    const std::string b = prefs.add_tab("B").id;
    prefs.place("PPSA01234", a);
    prefs.last_tab = "tab:" + a;
    EXPECT_TRUE(prefs.move_tab(b, -1));
    EXPECT_EQ(prefs.tabs[0].id, b);
    EXPECT_FALSE(prefs.move_tab(b, -1)); // already first
    EXPECT_TRUE(prefs.rename_tab(a, "Shooters"));
    EXPECT_TRUE(prefs.remove_tab(a));
    EXPECT_EQ(prefs.placement("PPSA01234"), nullptr);
    EXPECT_EQ(prefs.last_tab, "all");
    EXPECT_FALSE(prefs.remove_tab(a));
}

// Built-in tabs move like the player's own, and a title can move onto a
// built-in shelf (a homebrew app with the games).
TEST(OrionPrefs, BuiltInTabsMoveAndTakeTitles)
{
    const std::string dir = fresh_dir("orion-prefs-order");
    orion::LibraryPrefs prefs;
    const std::vector<std::string> tabs = {"all", "games", "homebrew", "media", "tab:t1"};
    EXPECT_EQ(prefs.ordered_tabs(tabs), tabs); // ORION's own order to begin with
    EXPECT_TRUE(prefs.move_tab_key("tab:t1", -1, tabs));
    EXPECT_TRUE(prefs.move_tab_key("tab:t1", -1, tabs));
    EXPECT_TRUE(prefs.move_tab_key("games", 1, tabs));
    EXPECT_FALSE(prefs.move_tab_key("all", -1, tabs)); // already first
    EXPECT_FALSE(prefs.move_tab_key("tab:gone", 1, tabs));
    const std::vector<std::string> moved = {"all", "tab:t1", "games", "homebrew", "media"};
    EXPECT_EQ(prefs.ordered_tabs(tabs), moved);
    // A tab the order has not seen goes after the tab before it.
    EXPECT_EQ(
        prefs.ordered_tabs({"all", "games", "favourites", "homebrew", "media", "tab:t1"}),
        (std::vector<std::string>{"all", "tab:t1", "games", "favourites", "homebrew", "media"}));

    EXPECT_TRUE(prefs.place("PPSA01234", "games"));
    EXPECT_FALSE(prefs.place("PPSA01235", "favourites")); // not a shelf
    EXPECT_EQ(prefs.placed_shelf("PPSA01234"), "games");
    EXPECT_EQ(prefs.placement("PPSA01234"), nullptr); // no tab of the player's
    ASSERT_TRUE(orion::save_prefs(dir, prefs));
    const orion::LibraryPrefs back = orion::load_prefs(dir);
    EXPECT_EQ(back.ordered_tabs(tabs), moved);
    EXPECT_EQ(back.placed_shelf("PPSA01234"), "games");
}

// Issue #19: with Games and Homebrew hidden, Emulators moved left goes past
// both to before All, as the bar shows it, not one hidden place.
TEST(OrionPrefs, MovingATabStepsOverHiddenOnes)
{
    orion::LibraryPrefs prefs;
    const std::vector<std::string> tabs = {"all", "games", "homebrew", "emulators", "media"};
    prefs.set_tab_hidden("games", true);
    prefs.set_tab_hidden("homebrew", true);
    EXPECT_TRUE(prefs.move_tab_key("emulators", -1, tabs));
    EXPECT_EQ(prefs.ordered_tabs(tabs),
              (std::vector<std::string>{"emulators", "all", "games", "homebrew", "media"}));
    EXPECT_FALSE(prefs.move_tab_key("emulators", -1, tabs)); // first of those shown
    // Right again: past All, the hidden ones staying where they were.
    EXPECT_TRUE(prefs.move_tab_key("emulators", 1, tabs));
    EXPECT_EQ(prefs.ordered_tabs(tabs),
              (std::vector<std::string>{"all", "emulators", "games", "homebrew", "media"}));
    EXPECT_TRUE(prefs.move_tab_key("emulators", 1, tabs));
    EXPECT_EQ(prefs.ordered_tabs(tabs),
              (std::vector<std::string>{"all", "games", "homebrew", "media", "emulators"}));
    EXPECT_FALSE(prefs.move_tab_key("emulators", 1, tabs));
}

// Issue #25: a tab moves past the next tab on its own row. Tabs on the bar
// step over sub-tabs; a sub-tab stays inside its tab and stops at the ends.
TEST(OrionPrefs, MovingATabStaysOnItsOwnRow)
{
    orion::LibraryPrefs prefs;
    const std::string ps4 = "tab:" + prefs.add_tab("PS4").id;
    const std::string ps5 = "tab:" + prefs.add_tab("PS5").id;
    const std::vector<std::string> tabs = {"all", "games", "homebrew", ps4, ps5};
    ASSERT_TRUE(prefs.set_tab_parent(ps4, "games"));
    ASSERT_TRUE(prefs.set_tab_parent(ps5, "games"));
    EXPECT_TRUE(prefs.move_tab_key("homebrew", -1, tabs));
    EXPECT_EQ(prefs.ordered_tabs(tabs),
              (std::vector<std::string>{"all", "homebrew", "games", ps4, ps5}));
    EXPECT_FALSE(prefs.move_tab_key(ps4, -1, tabs)); // first inside Games
    EXPECT_FALSE(prefs.move_tab_key(ps5, 1, tabs));  // last inside Games
    EXPECT_TRUE(prefs.move_tab_key(ps5, -1, tabs));
    EXPECT_EQ(prefs.ordered_tabs(tabs),
              (std::vector<std::string>{"all", "homebrew", "games", ps5, ps4}));
    EXPECT_TRUE(prefs.move_tab_key("games", -1, tabs));
    EXPECT_EQ(prefs.ordered_tabs(tabs),
              (std::vector<std::string>{"all", "games", "homebrew", ps5, ps4}));
}

// Issue #24: a title shows on more of the player's tabs than the one it was
// moved to; the copies are kept, and go with their tab.
TEST(OrionPrefs, ATitleShowsOnMoreThanOneTab)
{
    const std::string dir = fresh_dir("orion-prefs-copies");
    orion::LibraryPrefs prefs;
    const std::string exfat = prefs.add_tab("exFAT").id;
    const std::string series = prefs.add_tab("Series").id;
    const std::string spare = prefs.add_tab("Spare").id;
    ASSERT_TRUE(prefs.place("PPSA01234", exfat));
    EXPECT_FALSE(prefs.copy_to("PPSA01234", exfat)); // moved there already
    EXPECT_TRUE(prefs.copy_to("PPSA01234", series));
    EXPECT_FALSE(prefs.copy_to("PPSA01234", series)); // shown there already
    EXPECT_FALSE(prefs.copy_to("PPSA01234", "nope"));
    EXPECT_TRUE(prefs.copy_to("PPSA01234", spare));
    ASSERT_TRUE(orion::save_prefs(dir, prefs));
    orion::LibraryPrefs back = orion::load_prefs(dir);
    EXPECT_EQ(back.placement("PPSA01234")->id, exfat);
    EXPECT_TRUE(back.copied_to("PPSA01234", series));
    EXPECT_TRUE(back.copied_to("PPSA01234", spare));
    // Moved where it was shown: once is enough.
    ASSERT_TRUE(back.place("PPSA01234", series));
    EXPECT_FALSE(back.copied_to("PPSA01234", series));
    EXPECT_TRUE(back.remove_tab(spare));
    EXPECT_FALSE(back.copied_to("PPSA01234", spare));
    back.uncopy("PPSA01234", series);
    EXPECT_TRUE(back.copies.empty());
}

// Issue #16: a tab sits inside another, one level deep, and it is kept.
TEST(OrionPrefs, TabsGoInsideOtherTabsOneLevelDeep)
{
    const std::string dir = fresh_dir("orion-prefs-parents");
    orion::LibraryPrefs prefs;
    const std::string ps4 = "tab:" + prefs.add_tab("PS4").id;
    EXPECT_TRUE(prefs.set_tab_parent(ps4, "games"));
    EXPECT_EQ(prefs.tab_parent(ps4), "games");
    EXPECT_FALSE(prefs.set_tab_parent("games", "homebrew")); // it holds PS4
    EXPECT_FALSE(prefs.set_tab_parent("media", ps4));        // PS4 is inside Games
    EXPECT_FALSE(prefs.set_tab_parent("media", "media"));
    EXPECT_FALSE(prefs.set_tab_parent("media", "all"));
    EXPECT_FALSE(prefs.set_tab_parent("media", "emulators"));
    EXPECT_FALSE(prefs.set_tab_parent("all", "games"));
    EXPECT_FALSE(prefs.set_tab_parent("sys:Nintendo - Game Boy Advance", "games"));
    EXPECT_TRUE(prefs.set_tab_parent("media", "games"));
    ASSERT_TRUE(orion::save_prefs(dir, prefs));
    orion::LibraryPrefs back = orion::load_prefs(dir);
    EXPECT_EQ(back.tab_parent(ps4), "games");
    EXPECT_EQ(back.tab_parent("media"), "games");
    EXPECT_TRUE(back.set_tab_parent(ps4, "")); // back on the bar
    EXPECT_EQ(back.tab_parent(ps4), "");
}

TEST(OrionPrefs, BrokenOrHandEditedFilesAreForgiven)
{
    const std::string dir = fresh_dir("orion-prefs-edited");
    ASSERT_TRUE(save::write_atomic(dir + "/library.json",
                                   R"({"tabs": [{"id": "x1", "name": "Kept"}, {"id": "bad id!"},
                                        {"id": "x1", "name": "Duplicate"}],
                                       "placements": {"PPSA01234": "x1", "PPSA00002": "gone"},
                                       "extra": [1, 2, 3]})")
                    .empty());
    const orion::LibraryPrefs prefs = orion::load_prefs(dir);
    ASSERT_EQ(prefs.tabs.size(), 1u);
    EXPECT_EQ(prefs.tabs[0].name, "Kept");
    EXPECT_NE(prefs.placement("PPSA01234"), nullptr);
    EXPECT_EQ(prefs.placement("PPSA00002"), nullptr);

    ASSERT_TRUE(save::write_atomic(dir + "/library.json", "{nope").empty());
    EXPECT_TRUE(orion::load_prefs(dir).tabs.empty());
    EXPECT_FALSE(orion::save_prefs("", prefs));
}

// The kit's themes, as a library: what ORION falls back to with no files.
const orion::ThemeLibrary &kit()
{
    static const orion::ThemeLibrary themes = []
    {
        orion::ThemeLibrary library;
        library.load("", "");
        return library;
    }();
    return themes;
}

TEST(OrionLook, DefaultIsTheOrionTheme)
{
    const orion::Look look = orion::default_look(kit());
    EXPECT_EQ(look.base, "orion");
    EXPECT_EQ(look.background, gfx::BackdropMode::stars);
    const ui::Theme theme = orion::themed(look, kit());
    EXPECT_STREQ(theme.id, "orion");
    EXPECT_TRUE(orion::same_rgb(theme.accent, kit().find("orion")->theme.accent));
    // An unknown base falls back to ORION.
    orion::Look lost = look;
    lost.base = "no such theme";
    EXPECT_STREQ(orion::themed(lost, kit()).id, "orion");
}

TEST(OrionLook, ChoicesSurviveASaveAndShortFilesKeepTheBase)
{
    const std::string dir = fresh_dir("orion-look");
    orion::Look look = orion::default_look(kit());
    look.background = gfx::BackdropMode::aurora;
    look.accent = gfx::Color::rgb(0xffc94a);
    look.glass = gfx::Color::rgb(0xffffff, 0.25f);
    look.clouds = 1.5f;
    look.motion = false;
    look.corners = 30.0f;
    ASSERT_TRUE(orion::save_look(dir, look));

    const orion::Look back = orion::load_look(dir, kit());
    EXPECT_EQ(back.background, gfx::BackdropMode::aurora);
    EXPECT_TRUE(orion::same_rgb(back.accent, gfx::Color::rgb(0xffc94a)));
    EXPECT_NEAR(back.glass.a, 0.25f, 0.01f);
    EXPECT_NEAR(back.clouds, 1.5f, 0.01f);
    EXPECT_FALSE(back.motion);
    EXPECT_FLOAT_EQ(back.corners, 30.0f);

    // A file that names only a base takes everything else from that theme.
    ASSERT_TRUE(save::write_atomic(dir + "/theme.json", R"({"base": "acrylic"})").empty());
    const orion::Look acrylic = orion::load_look(dir, kit());
    EXPECT_EQ(acrylic.base, "acrylic");
    EXPECT_TRUE(orion::same_rgb(acrylic.accent, kit().find("acrylic")->theme.accent));
    // Junk values are clamped or ignored.
    ASSERT_TRUE(save::write_atomic(dir + "/theme.json",
                                   R"({"accent": "pink", "clouds": 900, "corners": -5})")
                    .empty());
    const orion::Look junk = orion::load_look(dir, kit());
    EXPECT_TRUE(orion::same_rgb(junk.accent, orion::default_look(kit()).accent));
    EXPECT_FLOAT_EQ(junk.clouds, 2.0f);
    EXPECT_FLOAT_EQ(junk.corners, 0.0f);
}

TEST(OrionThemeFile, EveryKitThemeSurvivesAWriteAndARead)
{
    for (const ui::Theme &theme : ui::themes())
    {
        const orion::ThemeFile file = orion::from_kit(theme);
        orion::ThemeFile back;
        std::string error;
        ASSERT_TRUE(orion::parse_theme(orion::write_theme(file), nullptr, &back, &error))
            << theme.id << ": " << error;
        EXPECT_EQ(back.id, file.id);
        EXPECT_STREQ(back.theme.id, theme.id);
        EXPECT_EQ(back.theme.style, theme.style) << theme.id;
        EXPECT_EQ(back.theme.corner, theme.corner) << theme.id;
        EXPECT_EQ(back.theme.backdrop.mode, theme.backdrop.mode) << theme.id;
        EXPECT_FLOAT_EQ(back.theme.radius, theme.radius) << theme.id;
        EXPECT_EQ(back.theme.heading, theme.heading) << theme.id;
        EXPECT_EQ(back.theme.sounds, theme.sounds) << theme.id;
        EXPECT_TRUE(orion::same_rgb(back.theme.accent, theme.accent)) << theme.id;
        EXPECT_NEAR(back.theme.surface.a, theme.surface.a, 0.01f) << theme.id;
        EXPECT_TRUE(orion::same_rgb(back.theme.backdrop.colors[2], theme.backdrop.colors[2]))
            << theme.id;
    }
}

TEST(OrionThemeFile, AShortFileExtendsAnotherTheme)
{
    const char *text = R"({
        "format": "orion-theme", "version": 1,
        "id": "nebula-noir", "name": "Nebula Noir", "author": "test",
        "extends": "acrylic",
        "page": {"background": "galaxy", "colors": ["#000000", "#010203"]},
        "palette": {"accent": "#ffc94a80"},
        "shape": {"radius": 999, "style": "no such style"},
        "orion": {"clouds": 50, "cover_corners": 30}
    })";
    orion::ThemeFile file;
    std::string error;
    ASSERT_TRUE(orion::parse_theme(text, nullptr, &file, &error)) << error;
    const ui::Theme &acrylic = kit().find("acrylic")->theme;
    EXPECT_STREQ(file.theme.id, "nebula-noir");
    EXPECT_EQ(file.author, "test");
    EXPECT_EQ(file.theme.backdrop.mode, gfx::BackdropMode::stars);
    EXPECT_TRUE(orion::same_rgb(file.theme.backdrop.colors[1], gfx::Color::rgb(0x010203)));
    // What the file leaves out is Acrylic's.
    EXPECT_TRUE(orion::same_rgb(file.theme.backdrop.colors[2], acrylic.backdrop.colors[2]));
    EXPECT_EQ(file.theme.style, acrylic.style);
    EXPECT_TRUE(orion::same_rgb(file.theme.accent, gfx::Color::rgb(0xffc94a)));
    EXPECT_NEAR(file.theme.accent.a, 128.0f / 255.0f, 0.01f);
    EXPECT_FLOAT_EQ(file.theme.radius, 200.0f); // clamped
    EXPECT_FLOAT_EQ(file.clouds, 0.5f);
    EXPECT_FLOAT_EQ(file.cover_corners, 30.0f);
}

TEST(OrionThemeFile, RefusesWhatIsNotATheme)
{
    const char *broken[] = {
        "{",
        R"([1, 2])",
        R"({"format": "something-else", "id": "a", "name": "A"})",
        R"({"version": 9, "id": "a", "name": "A"})",
        R"({"id": "Has Spaces", "name": "A"})",
        R"({"id": "ok"})",
    };
    for (const char *text : broken)
    {
        orion::ThemeFile file;
        std::string error;
        EXPECT_FALSE(orion::parse_theme(text, nullptr, &file, &error)) << text;
        EXPECT_FALSE(error.empty()) << text;
    }
    EXPECT_EQ(orion::theme_id_from_name("Nebula Noir!"), "nebula-noir");
    EXPECT_EQ(orion::theme_id_from_name("  --  "), "");
}

// A .theme file: sections for the JSON's objects, comments that never eat a
// colour, lists, an id made from the name, the later of two values.
TEST(OrionThemeFile, ReadsTheThemeTextFormat)
{
    const char *text = "# a comment\n"
                       "name    = Nebula Noir   # shown in Settings\n"
                       "author  = \"you # and me\"\n"
                       "extends = acrylic\n"
                       "\n"
                       "[page]\n"
                       "background = galaxy\n"
                       "colors     = #000000, #010203 #3a1f6a\n"
                       "[palette]\n"
                       "accent  = #ffc94a80 ; labels\n"
                       "accent  = #ffc94a\n"
                       "[orion]\n"
                       "clouds = 50\r\n"
                       "badges = false\n";
    std::string json;
    std::string error;
    ASSERT_TRUE(orion::theme_text_to_json(text, &json, &error)) << error;
    orion::ThemeFile file;
    ASSERT_TRUE(orion::parse_theme(json, nullptr, &file, &error)) << error << "\n" << json;
    EXPECT_EQ(file.id, "nebula-noir");
    EXPECT_EQ(file.name, "Nebula Noir");
    EXPECT_EQ(file.author, "you # and me");
    EXPECT_EQ(file.theme.style, kit().find("acrylic")->theme.style);
    EXPECT_EQ(file.theme.backdrop.mode, gfx::BackdropMode::stars);
    EXPECT_TRUE(orion::same_rgb(file.theme.backdrop.colors[2], gfx::Color::rgb(0x3a1f6a)));
    EXPECT_TRUE(orion::same_rgb(file.theme.accent, gfx::Color::rgb(0xffc94a)));
    EXPECT_NEAR(file.theme.accent.a, 1.0f, 0.01f); // the later value
    EXPECT_FLOAT_EQ(file.clouds, 0.5f);
    EXPECT_FALSE(file.chrome.badges);

    // A line it cannot read is named.
    for (const char *broken : {"name = A\n[page\n", "name = A\njust words\n", "Name = A\n"})
    {
        EXPECT_FALSE(orion::theme_text_to_json(broken, &json, &error)) << broken;
        EXPECT_EQ(error.rfind("line ", 0), 0u) << error;
    }

    // The template ORION's docs offer reads as a theme of every key.
    std::string template_text;
    ASSERT_TRUE(save::read_file(std::string(HUI_SOURCE_DIR) + "/docs/themes/template.theme",
                                &template_text, 1u << 20));
    ASSERT_TRUE(orion::theme_text_to_json(template_text, &json, &error)) << error;
    ASSERT_TRUE(orion::parse_theme(json, nullptr, &file, &error)) << error << "\n" << json;
    EXPECT_EQ(file.id, "template");
    EXPECT_FLOAT_EQ(file.cover_corners, 22.0f);
    EXPECT_TRUE(orion::same_rgb(file.theme.accent, gfx::Color::rgb(0x8fe3ff)));
}

TEST(OrionThemeFile, TheLibraryReadsBothFoldersAndSavesThePlayers)
{
    const std::string root = ::testing::TempDir() + "orion-themes";
    const std::string builtin = root + "/builtin";
    const std::string user = root + "/user";
    for (const std::string &dir : {root, builtin, user})
        ASSERT_TRUE(save::ensure_directory(dir));
    for (const char *name : {"/zeta.json", "/orion.json"})
        std::remove((builtin + name).c_str());
    for (const char *name :
         {"/mine.json", "/broken.json", "/clash.json", "/saved.json", "/fancy.theme"})
        std::remove((user + name).c_str());

    ASSERT_TRUE(save::write_atomic(builtin + "/zeta.json",
                                   R"({"id": "zeta", "name": "Zeta", "extends": "brutal"})")
                    .empty());
    ASSERT_TRUE(save::write_atomic(builtin + "/orion.json",
                                   orion::write_theme(orion::from_kit(kit().find("orion")->theme)))
                    .empty());
    ASSERT_TRUE(save::write_atomic(user + "/mine.json",
                                   R"({"id": "mine", "name": "Mine", "extends": "zeta"})")
                    .empty());
    ASSERT_TRUE(save::write_atomic(user + "/broken.json", "{nope").empty());
    ASSERT_TRUE(
        save::write_atomic(user + "/fancy.theme", "name = Fancy\nextends = zeta\n").empty());
    ASSERT_TRUE(
        save::write_atomic(user + "/clash.json", R"({"id": "zeta", "name": "Again"})").empty());

    orion::ThemeLibrary themes;
    themes.load(builtin, user);
    ASSERT_EQ(themes.size(), 4u);
    ASSERT_NE(themes.find("fancy"), nullptr);
    EXPECT_EQ(themes.find("fancy")->theme.style, kit().find("brutal")->theme.style);
    EXPECT_EQ(themes.at(0).id, "orion"); // ORION leads
    EXPECT_FALSE(themes.at(0).user);
    const orion::ThemeFile *mine = themes.find("mine");
    ASSERT_NE(mine, nullptr);
    EXPECT_TRUE(mine->user);
    // "mine" extends "zeta", which extends Brutal.
    EXPECT_EQ(mine->theme.style, kit().find("brutal")->theme.style);
    EXPECT_EQ(themes.problems().size(), 2u); // broken.json and the clashing id

    orion::ThemeFile saved = *mine;
    saved.id = "saved";
    saved.name = "Saved";
    std::string error;
    ASSERT_TRUE(themes.save_user_theme(saved, &error)) << error;
    EXPECT_NE(themes.find("saved"), nullptr);
    orion::ThemeFile builtin_clash = saved;
    builtin_clash.id = "orion";
    EXPECT_FALSE(themes.save_user_theme(builtin_clash, &error));

    // Read again from disk: the saved theme is there.
    orion::ThemeLibrary again;
    again.load(builtin, user);
    EXPECT_NE(again.find("saved"), nullptr);
}

TEST(OrionLook, HexRoundTrips)
{
    gfx::Color colour;
    ASSERT_TRUE(orion::from_hex("#1aa6d9", &colour));
    EXPECT_EQ(orion::to_hex(colour), "#1aa6d9");
    ASSERT_TRUE(orion::from_hex("FFC94A", &colour));
    EXPECT_EQ(orion::to_hex(colour), "#ffc94a");
    EXPECT_FALSE(orion::from_hex("#12345", &colour));
    EXPECT_FALSE(orion::from_hex("#12345g", &colour));
    for (const orion::Background &kind : orion::backgrounds())
        EXPECT_STREQ(orion::background_id(kind.mode), kind.id);
}

} // namespace
} // namespace hui
