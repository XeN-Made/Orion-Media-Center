// ORION Media Center - Tests: a title's menu in the library, chosen from as a player chooses.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library_scenes.hpp"

#include "core/save_file.hpp"
#include "library/library.hpp"
#include "orion/prefs.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace
{

using hui::Action;
using hui::Direction;
using hui::audio::Cue;

// The console title the library opens on, All being sorted by name.
constexpr const char *kFirst = "PPSA90108";
constexpr const char *kFirstName = "Ciel Ouvert";

class LibraryMenus : public hui::testing::LibraryScenes
{
  protected:
    // A file of the player's, in a folder made for it.
    static void put(const std::string &path, const std::string &bytes)
    {
        std::filesystem::create_directories(std::filesystem::path(path).parent_path());
        ASSERT_TRUE(hui::save::write_atomic(path, bytes).empty()) << path;
    }
    static std::string read(const std::string &path)
    {
        std::string bytes;
        hui::save::read_file(path, &bytes, 1u << 20);
        return bytes;
    }
    static bool there(const std::string &path)
    {
        return std::filesystem::exists(path);
    }
};

// Rename… opens the keyboard on the name the title has. What is typed is
// kept, said, and handed to the app, which shows it; the title's own name
// typed again takes the player's away.
TEST_F(LibraryMenus, ATitleTakesANameOfThePlayersAndItsOwnBack)
{
    auto design = show();
    choose(*design, "Rename…");
    EXPECT_TRUE(played(Cue::modal_open));
    erase(*design, 11); // Ciel Ouvert
    type(*design, "nova 2");
    done(*design);
    EXPECT_TRUE(played(Cue::saved));
    EXPECT_TRUE(says(*design, "Renamed to nova 2"));
    EXPECT_EQ(saved().title_name(kFirst), "nova 2");
    ASSERT_EQ(context_.new_names.size(), 1u);
    EXPECT_EQ(context_.new_names[0], std::make_pair(std::string(kFirst), std::string("nova 2")));

    // Spaces round a name are not part of it; its own name is no name of
    // the player's.
    choose(*design, "Rename…");
    type(*design, " ");
    done(*design);
    EXPECT_TRUE(says(*design, "PPSA90108 has its own name again: Ciel Ouvert"));
    EXPECT_EQ(saved().title_name(kFirst), "");
    ASSERT_EQ(context_.new_names.size(), 2u);
    EXPECT_EQ(context_.new_names[1].second, "");

    // Circle leaves the name as it is.
    choose(*design, "Rename…");
    type(*design, "x");
    send(*design, press(Action::back));
    EXPECT_TRUE(played(Cue::modal_close));
    EXPECT_EQ(saved().title_name(kFirst), "");
    EXPECT_EQ(context_.new_names.size(), 2u);
}

// Label…: ORION's labels for the console's kinds of title, the player's
// own, and a new one typed there and then. The one a title wears is marked
// Here and cannot be chosen again.
TEST_F(LibraryMenus, ATitleWearsALabelOfThePlayersChoosing)
{
    auto design = show();
    choose(*design, "Label…");
    // A homebrew app wears HOMEBREW by itself: Automatic is where it is.
    ASSERT_GE(menu_rows(*design).size(), 6u);
    EXPECT_EQ(menu_rows(*design)[0].label, "Automatic (HOMEBREW)");
    EXPECT_TRUE(menu_rows(*design)[0].here);
    pick(*design, "PS4");
    EXPECT_TRUE(played(Cue::place));
    EXPECT_EQ(saved().title_label(kFirst), "ps4");
    EXPECT_TRUE(std::exchange(context_.kinds_changed, false)); // PS4 makes it a game

    // Now PS4 is Here, and Automatic can be chosen. A label of the
    // player's: named, made and worn in one go.
    choose(*design, "Label…");
    pick(*design, "New label…");
    EXPECT_TRUE(played(Cue::modal_open));
    type(*design, "rare");
    done(*design);
    EXPECT_TRUE(played(Cue::saved));
    hui::orion::LibraryPrefs prefs = saved();
    ASSERT_EQ(prefs.labels.size(), 1u);
    EXPECT_EQ(prefs.labels[0].text, "rare");
    EXPECT_TRUE(prefs.labels[0].custom);
    EXPECT_EQ(prefs.title_label(kFirst), prefs.labels[0].id);

    // It is in the menu from now on, marked while the title wears it.
    choose(*design, "Label…");
    bool marked = false;
    for (const MenuRow &row : menu_rows(*design))
        marked = marked || (row.label == "rare" && row.here);
    EXPECT_TRUE(marked);
    pick(*design, "Automatic (HOMEBREW)");
    EXPECT_TRUE(played(Cue::place));
    EXPECT_EQ(saved().title_label(kFirst), "");
    EXPECT_TRUE(context_.kinds_changed);

    // The player's label, chosen from the menu.
    choose(*design, "Label…");
    pick(*design, "rare");
    EXPECT_EQ(saved().title_label(kFirst), prefs.labels[0].id);
}

// Choose picture… looks through the player's folders, ten entries to a
// page, pictures only; the one chosen is copied beside the others under the
// title's ID, and the app is told to look at the pictures again.
TEST_F(LibraryMenus, APictureIsChosenFromThePlayersFolders)
{
    const std::string art = dir_ + "/custom-art";
    put(art + "/covers/night.png", "a picture");
    put(art + "/covers/notes.txt", "not a picture");
    put(art + "/covers/.hidden.png", "not shown");
    for (int i = 0; i < 12; ++i)
        put(art + "/many/" + std::string(i < 10 ? "0" : "") + std::to_string(i) + ".jpg", "one");
    std::filesystem::create_directories(art + "/nothing");
    auto design = show();

    choose(*design, "Choose picture…");
    EXPECT_TRUE(says(*design, "Choose a picture"));
    pick(*design, "Your pictures");
    // Its heading is the folder it shows, cut to the menu's width.
    EXPECT_TRUE(shows(*design, art.substr(0, 12)));
    EXPECT_TRUE(says(*design, "covers/"));
    EXPECT_TRUE(says(*design, "many/"));

    // Ten to a page: More… and Back… turn it.
    pick(*design, "many/");
    EXPECT_TRUE(says(*design, "00.jpg"));
    EXPECT_TRUE(says(*design, "09.jpg"));
    EXPECT_FALSE(says(*design, "10.jpg"));
    EXPECT_FALSE(says(*design, "Back…"));
    pick(*design, "More…");
    EXPECT_FALSE(says(*design, "09.jpg"));
    EXPECT_TRUE(says(*design, "10.jpg"));
    EXPECT_TRUE(says(*design, "11.jpg"));
    EXPECT_FALSE(says(*design, "More…"));
    pick(*design, "Back…");
    EXPECT_TRUE(says(*design, "00.jpg"));

    // Up, into a folder with nothing to choose, up again.
    pick(*design, "Up one folder");
    pick(*design, "nothing/");
    EXPECT_TRUE(says(*design, "No pictures or folders here"));
    pick(*design, "Up one folder");

    // Only pictures are listed, and not the hidden ones.
    pick(*design, "covers/");
    EXPECT_FALSE(says(*design, "notes.txt"));
    EXPECT_FALSE(says(*design, ".hidden.png"));
    pick(*design, "night.png");
    EXPECT_TRUE(played(Cue::saved));
    EXPECT_TRUE(says(*design, std::string("New picture for ") + kFirstName));
    EXPECT_EQ(read(art + "/" + kFirst + ".png"), "a picture");
    EXPECT_TRUE(context_.custom_art_changed);

    // Up from the player's pictures are the places again; Circle closes them.
    choose(*design, "Choose picture…");
    pick(*design, "Your pictures");
    pick(*design, "Up one folder");
    EXPECT_TRUE(says(*design, "Choose a picture"));
    send(*design, press(Action::back));
    EXPECT_FALSE(says(*design, "Choose a picture"));
}

// Choose music… is the same browser over the player's music. A title with
// music of the player's can be given its own back; a song named after the
// title is the player's file, and is said, not deleted.
TEST_F(LibraryMenus, MusicIsChosenForATitleAndTakenBack)
{
    const std::string music = dir_ + "/hover-music";
    put(music + "/tunes/calm.ogg", "a song");
    put(music + "/tunes/cover.png", "not music");
    auto design = show();

    choose(*design, "Choose music…");
    EXPECT_TRUE(says(*design, "Choose music"));
    pick(*design, "Your music");
    pick(*design, "tunes/");
    EXPECT_FALSE(says(*design, "cover.png"));
    pick(*design, "calm.ogg");
    EXPECT_TRUE(played(Cue::saved));
    EXPECT_TRUE(says(*design, std::string("New music for ") + kFirstName));
    EXPECT_EQ(read(music + "/" + kFirst + ".ogg"), "a song");

    // Its menu offers its own music back now.
    choose(*design, "Use its own music");
    EXPECT_TRUE(played(Cue::select));
    EXPECT_TRUE(says(*design, std::string(kFirstName) + " has its own music again"));
    EXPECT_FALSE(there(music + "/" + kFirst + ".ogg"));
    send(*design, press(Action::menu));
    for (const MenuRow &row : menu_rows(*design))
        EXPECT_NE(row.label, "Use its own music");
    send(*design, press(Action::back));
}

TEST_F(LibraryMenus, ASongNamedAfterATitleIsThePlayersToRemove)
{
    const std::string song = dir_ + "/hover-music/Ciel Ouvert.ogg";
    put(song, "a song");
    auto design = show();
    choose(*design, "Use its own music");
    EXPECT_TRUE(played(Cue::error));
    // The file is named after it; a long path is cut to the note's room.
    EXPECT_TRUE(shows(*design, std::string(kFirstName) + " plays "));
    EXPECT_TRUE(there(song));
}

// Pictures come from the internet on the console; the PC preview says so
// for each way of asking, and looks for nothing.
TEST_F(LibraryMenus, ArtFromTheInternetIsForTheConsole)
{
    auto design = show();
    choose(*design, "Find other art…");
    EXPECT_TRUE(played(Cue::error));
    EXPECT_TRUE(says(*design, "Pictures are downloaded on the console"));

    // By name: the keyboard opens on the title's name.
    send(*design, idle(), 5.5f); // the note goes
    EXPECT_FALSE(says(*design, "Pictures are downloaded on the console"));
    choose(*design, "Find art by name…");
    EXPECT_TRUE(played(Cue::modal_open));
    done(*design);
    EXPECT_TRUE(says(*design, "Pictures are downloaded on the console"));

    // A game's box art, asked for again.
    to_emulators(*design);
    send(*design, idle(), 5.5f);
    choose(*design, "Download box art again");
    EXPECT_TRUE(played(Cue::error));
    EXPECT_TRUE(says(*design, "Pictures are downloaded on the console"));
}

// A game more than one emulator plays is asked about the first time it is
// started, and Play with… changes the answer; Default takes it back.
TEST_F(LibraryMenus, AGameIsPlayedWithTheEmulatorChosen)
{
    hui::library::EmulatorApp retroarch;
    retroarch.key = "retroarch";
    retroarch.name = "RetroArch";
    retroarch.title_id = "PPSA90120";
    retroarch.root = dir_ + "/retroarch";
    retroarch.starts_games = true;
    library_.emulator.apps.push_back(retroarch);
    for (const char *name : {"mGBA", "VBA-M"})
    {
        hui::library::Core core;
        core.name = name;
        core.file = std::string(name) + "_libretro.so";
        core.databases = {"Nintendo - Game Boy Advance"};
        core.extensions = {"bin"};
        library_.emulator.cores.push_back(core);
        library_.emulator.systems[0].cores.push_back(core.file); // Amber Vault's system
    }
    hui::library::Title &amber = game("Amber Vault");
    amber.launcher = "PPSA90120";
    const std::string id = amber.id;
    auto design = show();
    to_emulators(*design);

    // Cross: which emulator? The one picked is kept, then the game starts
    // (on a PC, it says where it would).
    send(*design, press(Action::confirm));
    EXPECT_TRUE(shows(*design, "Which emulator for Amber Vault?"));
    EXPECT_EQ(menu_text(*design), "RetroArch · mGBA | RetroArch · VBA-M");
    pick(*design, "RetroArch · VBA-M");
    EXPECT_EQ(saved().game_player(id), "retroarch:VBA-M_libretro.so");
    EXPECT_TRUE(says(*design, "Launching works on the console only"));
    send(*design, idle(), 8.0f); // the note and the case it opened go

    // Asked once: the next start goes straight on.
    send(*design, press(Action::confirm));
    EXPECT_FALSE(shows(*design, "Which emulator for Amber Vault?"));
    EXPECT_TRUE(says(*design, "Launching works on the console only"));
    send(*design, idle(), 8.0f);

    // Play with…: the one in use is marked, Default is what it would be.
    choose(*design, "Play with…");
    EXPECT_EQ(menu_text(*design),
              "Default (RetroArch · mGBA) | RetroArch · mGBA | RetroArch · VBA-M");
    pick(*design, "RetroArch · mGBA");
    EXPECT_TRUE(played(Cue::select));
    EXPECT_TRUE(says(*design, "Amber Vault plays with mGBA"));
    EXPECT_EQ(saved().game_player(id), "retroarch:mGBA_libretro.so");
    choose(*design, "Play with…");
    pick(*design, "Default (RetroArch · mGBA)");
    EXPECT_EQ(saved().game_player(id), "");

    // Backing out of the question starts nothing and keeps nothing.
    send(*design, idle(), 6.0f);
    send(*design, press(Action::confirm));
    EXPECT_TRUE(shows(*design, "Which emulator for Amber Vault?"));
    send(*design, press(Action::back));
    EXPECT_EQ(saved().game_player(id), "");
    EXPECT_FALSE(says(*design, "Launching works on the console only"));
}

// A start that cannot happen says why, in the player's words.
TEST_F(LibraryMenus, AStartThatCannotHappenSaysWhy)
{
    // No emulator for its system is installed.
    {
        auto design = show();
        to_emulators(*design);
        send(*design, press(Action::confirm));
        EXPECT_TRUE(played(Cue::error));
        EXPECT_TRUE(shows(*design, "Could not start Amber Vault: the emulator for it is not"));
    }
    // RetroArch is there, with no core for it.
    hui::library::EmulatorApp retroarch;
    retroarch.key = "retroarch";
    retroarch.name = "RetroArch";
    retroarch.title_id = "PPSA90120";
    retroarch.root = dir_ + "/retroarch";
    retroarch.starts_games = true;
    library_.emulator.apps.push_back(retroarch);
    game("Amber Vault").launcher = "PPSA90120";
    {
        auto design = show();
        to_emulators(*design);
        send(*design, press(Action::confirm));
        EXPECT_TRUE(played(Cue::error));
        EXPECT_TRUE(says(*design, "Could not start Amber Vault: no core plays GBA"));
    }
    // A program is sent to the console's loader; a game kept on a server is
    // fetched first. Neither on a PC.
    hui::library::Title &program = game("Brass Meridian");
    program.source = hui::library::Source::payload;
    hui::library::Title &remote = game("Cinder Atlas");
    remote.remote = "http://romm.invalid/api/roms/7/content/cinder.bin";
    remote.path = dir_ + "/not-here-yet.bin";
    remote.rom = remote.path;
    {
        auto design = show();
        to_emulators(*design);
        next_system(*design);
        send(*design, press(Action::confirm));
        EXPECT_TRUE(played(Cue::error));
        EXPECT_TRUE(says(*design, "Programs are sent on the console"));
        next_system(*design);
        send(*design, idle(), 5.5f);
        send(*design, press(Action::confirm));
        EXPECT_TRUE(played(Cue::error));
        EXPECT_TRUE(says(*design, "Could not download Cinder Atlas"));
    }
}

// A title moved to a tab of the player's, or shown on one too, has Remove
// from <tab> in its menu; a shelf of ORION's can be chosen as well, and
// its own shelf takes the move back.
TEST_F(LibraryMenus, ATitleLeavesATabAndChangesShelf)
{
    hui::orion::LibraryPrefs prefs;
    const std::string kept = prefs.add_tab("kept").id;
    const std::string more = prefs.add_tab("more").id;
    ASSERT_TRUE(prefs.place(kFirst, kept));
    ASSERT_TRUE(prefs.copy_to(kFirst, more));
    auto design = show(prefs);

    // On All, Remove from kept undoes the move.
    choose(*design, "Remove from kept");
    EXPECT_TRUE(played(Cue::place));
    EXPECT_EQ(saved().placement(kFirst), nullptr);
    EXPECT_TRUE(saved().copied_to(kFirst, more));

    // On the tab it is shown on too, Remove from more takes it off there.
    prefs = saved();
    prefs.last_tab = "tab:" + more;
    design = show(prefs);
    EXPECT_TRUE(says(*design, kFirstName));
    choose(*design, "Remove from more");
    EXPECT_TRUE(played(Cue::place));
    EXPECT_TRUE(says(*design, "Not shown in more any more"));
    EXPECT_FALSE(saved().copied_to(kFirst, more));

    // Move to tab…: ORION's shelves, then the player's tabs. The shelf a
    // title is on by itself is marked Here; another keeps it, and its own
    // takes the move back.
    prefs = saved();
    prefs.last_tab = "all";
    design = show(prefs);
    choose(*design, "Move to tab…");
    EXPECT_EQ(menu_text(*design), "Games | Homebrew (here) | Media | kept | more | New tab…");
    pick(*design, "Games");
    EXPECT_TRUE(played(Cue::place));
    EXPECT_EQ(saved().placed_shelf(kFirst), "games");
    choose(*design, "Move to tab…");
    EXPECT_EQ(menu_text(*design), "Games (here) | Homebrew | Media | kept | more | New tab…");
    pick(*design, "Homebrew");
    EXPECT_EQ(saved().placed_shelf(kFirst), "");

    // Also show in…: the tab it shows on is marked; choosing it again
    // takes it off.
    choose(*design, "Also show in…");
    pick(*design, "more");
    EXPECT_TRUE(says(*design, "Shown in more too"));
    EXPECT_TRUE(saved().copied_to(kFirst, more));
    choose(*design, "Also show in…");
    pick(*design, "more");
    EXPECT_TRUE(says(*design, "Not shown in more any more"));
    EXPECT_FALSE(saved().copied_to(kFirst, more));
}

// Move to a new tab…: named on the keyboard, made, and the title put on it.
TEST_F(LibraryMenus, ATitleMovesToATabMadeForIt)
{
    auto design = show();
    choose(*design, "Move to a new tab…");
    EXPECT_TRUE(played(Cue::modal_open));
    type(*design, "kept");
    done(*design);
    EXPECT_TRUE(played(Cue::saved));
    const hui::orion::LibraryPrefs prefs = saved();
    ASSERT_EQ(prefs.tabs.size(), 1u);
    EXPECT_EQ(prefs.tabs[0].name, "kept");
    ASSERT_NE(prefs.placement(kFirst), nullptr);
    EXPECT_EQ(prefs.placement(kFirst)->id, prefs.tabs[0].id);
    EXPECT_TRUE(says(*design, "kept")); // on the tab bar
}

// Remove… on a console title: off the home screen, or deleted. Both are
// the launch helper's work, so a PC says where it is done; nothing is
// asked twice, and Cancel asks for nothing at all.
TEST_F(LibraryMenus, RemovingAConsoleTitleIsForTheConsole)
{
    auto design = show();
    choose(*design, "Remove…");
    ASSERT_EQ(menu_rows(*design).size(), 2u);
    EXPECT_EQ(menu_rows(*design)[1].label, "Delete from the console…");
    pick(*design, "Remove from home screen…");
    expect_drawable(*design);
    send(*design, press(Action::confirm)); // the question opens on Cancel
    EXPECT_FALSE(says(*design, "Removing works on the console only"));

    choose(*design, "Remove…");
    pick(*design, "Remove from home screen…");
    send(*design, nav(Direction::right));
    send(*design, press(Action::confirm));
    EXPECT_TRUE(played(Cue::error));
    EXPECT_TRUE(says(*design, "Removing works on the console only"));
}

// While selecting, Options acts on the ticked titles: stars them or takes
// their stars, ticks the whole tab or none of it, and stops.
TEST_F(LibraryMenus, TickedTitlesAreStarredUnstarredAndLetGo)
{
    auto design = show();
    choose(*design, "Select several…");
    EXPECT_TRUE(shows(*design, "Cross ticks titles"));
    send(*design, nav(Direction::right));
    send(*design, press(Action::confirm)); // the second title too
    EXPECT_TRUE(played(Cue::toggle));
    send(*design, press(Action::menu));
    EXPECT_TRUE(says(*design, "2 titles ticked"));
    pick(*design, "Add to Favourites");
    EXPECT_TRUE(played(Cue::favorite_on));
    EXPECT_TRUE(says(*design, "2 titles starred"));

    // Both starred: the same entry takes the stars away. The focus is on
    // the second of them still.
    choose(*design, "Select several…");
    send(*design, nav(Direction::left));
    send(*design, press(Action::confirm));
    send(*design, press(Action::menu));
    EXPECT_TRUE(says(*design, "2 titles ticked"));
    pick(*design, "Remove from Favourites");
    EXPECT_TRUE(played(Cue::favorite_off));
    EXPECT_TRUE(says(*design, "2 titles unstarred"));

    // Tick all in this tab, then Untick all in its place.
    choose(*design, "Select several…");
    send(*design, press(Action::menu));
    pick(*design, "Tick all in this tab");
    EXPECT_TRUE(played(Cue::toggle));
    send(*design, press(Action::menu));
    EXPECT_TRUE(says(*design, "7 titles ticked"));
    pick(*design, "Untick all");
    // Nothing ticked: Options has nothing to act on, and says so.
    send(*design, press(Action::menu));
    EXPECT_TRUE(played(Cue::error));
    EXPECT_TRUE(says(*design, "Tick titles with Cross first"));

    // Square ticks them all as well; Stop selecting ends it.
    send(*design, press(Action::west));
    EXPECT_TRUE(played(Cue::toggle));
    send(*design, press(Action::menu));
    EXPECT_TRUE(says(*design, "7 titles ticked"));
    pick(*design, "Stop selecting");
    EXPECT_TRUE(played(Cue::back));
    send(*design, press(Action::menu));
    EXPECT_TRUE(says(*design, "Rename…")); // a title's own menu again
}

// Ticked games are deleted together, once Cross has been held on Delete:
// their files go and they leave their shelves, whichever system each is
// for; a game that was not ticked keeps its file and its place.
TEST_F(LibraryMenus, TickedGamesAreDeletedTogetherOnceCrossIsHeld)
{
    // A second game for the first system, so its shelf is not left empty.
    hui::library::Title wake = game("Amber Vault");
    wake.id = "rom-000000000099";
    wake.name = "Amber Wake";
    wake.rom = dir_ + "/Amber Wake.bin";
    wake.path = wake.rom;
    put(wake.rom, "game");
    library_.titles.push_back(wake);
    library_.emulator.systems.front().games = 2;
    const std::string amber = game("Amber Vault").rom;
    const std::string brass = game("Brass Meridian").rom;
    auto design = show();
    to_emulators(*design);
    EXPECT_EQ(on_bar(*design, "Emulators"), 6);
    EXPECT_EQ(on_row(*design, "GBA"), 2);
    next_system(*design);
    choose(*design, "Select several…"); // ticks Brass Meridian
    EXPECT_TRUE(shows(*design, "Cross ticks titles"));
    send(*design, press(Action::jump_prev)); // the first system again
    send(*design, press(Action::confirm));   // and Amber Vault
    send(*design, press(Action::menu));
    EXPECT_TRUE(says(*design, "2 titles ticked"));
    pick(*design, "Delete…");
    EXPECT_TRUE(says(*design, "Delete 2 titles?"));
    EXPECT_TRUE(says(*design, "Amber Vault, Brass Meridian"));

    // The question opens on Cancel. Onto Delete, and Cross held for its
    // second and a half.
    send(*design, nav(Direction::right));
    send(*design, press(Action::confirm), 0.0f);
    hui::InputFrame held = idle();
    held.held = hui::action_bit(Action::confirm);
    for (int frame = 0; frame < 100; ++frame)
        send(*design, held, 0.0f);
    EXPECT_FALSE(there(amber));
    EXPECT_FALSE(there(brass));
    EXPECT_TRUE(there(wake.rom));
    EXPECT_TRUE(says(*design, "2 files deleted"));
    send(*design, idle(), 1.0f); // the question fades away
    EXPECT_FALSE(says(*design, "Delete 2 titles?"));
    EXPECT_FALSE(says(*design, "Amber Vault"));
    EXPECT_TRUE(says(*design, "Amber Wake"));
    // The tabs count what is left.
    EXPECT_EQ(on_bar(*design, "Emulators"), 4);
    EXPECT_EQ(on_row(*design, "GBA"), 1);
    EXPECT_EQ(on_row(*design, "SNES"), 0);
    // Selecting ended with them: Options on the game left is its own menu.
    send(*design, press(Action::menu));
    EXPECT_TRUE(says(*design, "Rename…")) << screen(*design);
}

} // namespace
