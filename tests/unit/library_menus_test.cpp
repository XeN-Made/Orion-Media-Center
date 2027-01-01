// ORION Media Center - Tests: a title's menu in the library, chosen from as a player chooses.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library_scenes.hpp"

#include "core/save_file.hpp"
#include "library/game_machines.hpp"
#include "library/library.hpp"
#include "orion/prefs.hpp"
#include "orion/romm.hpp"
#include "orion/shares.hpp"
#include "orion/steamgriddb.hpp"
#include "reading.hpp"

#include <gtest/gtest.h>

#include <algorithm>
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
    // A picture and songs that are what they say.
    static std::string picture()
    {
        return read(HUI_SOURCE_DIR "/tests/fixtures/library/homebrew/PPSA90101/sce_sys/icon0.png");
    }
    static std::string song(const std::string &name = "menu_main.ogg")
    {
        return read(HUI_SOURCE_DIR "/tests/fixtures/music/" + name);
    }
    static bool there(const std::string &path)
    {
        return std::filesystem::exists(path);
    }
    // These games in one archive, as RetroArch's playlists list them, and
    // Ember Run the archive itself, as a folder's scan lists it beside them.
    // Returns where it is.
    std::string in_one_archive(const std::vector<const char *> &names)
    {
        const std::string archive = dir_ + "/Set.zip";
        put(archive, "games");
        game("Ember Run").path = game("Ember Run").rom = archive;
        for (const char *name : names)
        {
            game(name).path = archive;
            game(name).rom = archive + "#" + name + ".bin";
        }
        return archive;
    }
    // A game as the library lists it from the player's RomM server, its file
    // not on the console yet.
    void only_on_the_server(const char *name)
    {
        game(name).remote = "http://nas:8080/api/roms/7/content/" + std::string(name);
        std::filesystem::remove(game(name).path);
    }
    // The library as a scan leaves it: without this title, or with it as it
    // is given.
    void scan_loses(hui::app::Concept &design, const std::string &id)
    {
        std::erase_if(library_.titles,
                      [&](const hui::library::Title &title) { return title.id == id; });
        ++library_.generation;
        send(design, idle());
    }
    void scan_finds(hui::app::Concept &design, const hui::library::Title &title)
    {
        std::erase_if(library_.titles,
                      [&](const hui::library::Title &other) { return other.id == title.id; });
        library_.titles.push_back(title);
        ++library_.generation;
        send(design, idle());
    }
    // The title in focus is one file: its Remove…, the question answered.
    void delete_file(hui::app::Concept &design, const char *entry = "Delete the game file…")
    {
        choose(design, "Remove…");
        pick(design, entry);
        hold_delete(design);
        EXPECT_TRUE(heard(Cue::erase)) << screen(design);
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
    EXPECT_TRUE(says(*design, "nova 2 has its own name again: Ciel Ouvert"));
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

// Console…: the maker, then the console, a page at a time; Automatic takes it
// back.
TEST_F(LibraryMenus, ARebuiltGameIsShownAsTheOneItWas)
{
    auto design = show();
    choose(*design, "Console…");
    EXPECT_EQ(menu_rows(*design)[0].label, "Automatic");
    EXPECT_TRUE(menu_rows(*design)[0].here);
    pick(*design, "Nintendo");
    pick(*design, "More…");
    pick(*design, "Game Boy Advance");
    EXPECT_TRUE(played(Cue::place));
    EXPECT_EQ(saved().title_systems.of(kFirst), "Nintendo - Game Boy Advance");
    EXPECT_TRUE(std::exchange(context_.machines_changed, false));
    EXPECT_TRUE(
        says(*design, std::string(kFirstName) + " looks like a game for Game Boy Advance now"))
        << screen(*design);

    // Back… from a maker's first page goes to the makers.
    choose(*design, "Console…");
    EXPECT_FALSE(menu_rows(*design)[0].here);
    pick(*design, "Sega");
    pick(*design, "Back…");
    pick(*design, "Automatic");
    EXPECT_EQ(saved().title_systems.of(kFirst), "");
    EXPECT_TRUE(context_.machines_changed);
}

// What the app does with the choice, in the 3D cases and over the whole
// screen: every console in turn, and back to none.
TEST_F(LibraryMenus, EveryConsoleCanBeChosenWhileItsCaseIsInView)
{
    hui::orion::LibraryPrefs prefs = saved();
    prefs.view = "cases";
    prefs.cases_3d = prefs.case_backs = prefs.full_screen = true;
    ASSERT_TRUE(hui::orion::save_prefs(dir_, prefs));
    auto design = show();
    const auto applied = [&]
    {
        ASSERT_TRUE(std::exchange(context_.machines_changed, false));
        EXPECT_EQ(hui::library::apply_machines(library_, saved().title_systems), 1);
        ++library_.generation;
        send(*design, idle(), 0.3f);
        EXPECT_FALSE(screen(*design).empty());
    };
    for (const hui::library::GameMachine &machine : hui::library::game_machines())
    {
        SCOPED_TRACE(std::string(machine.system));
        choose(*design, "Console…");
        pick(*design, machine.maker.empty() ? "Others" : std::string(machine.maker));
        const auto offered = [&]
        {
            const std::vector<MenuRow> rows = menu_rows(*design);
            return std::any_of(rows.begin(), rows.end(),
                               [&](const MenuRow &row) { return row.label == machine.name; });
        };
        while (!offered())
            pick(*design, "More…");
        pick(*design, std::string(machine.name));
        applied();
    }
    choose(*design, "Console…");
    pick(*design, "Automatic");
    applied();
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

// A label stands in the middle of a pill made for it. Every letter was
// counted by its bytes, and one with an accent, or a Cyrillic one, is two.
TEST_F(LibraryMenus, ALabelsPillFitsItInEveryAlphabet)
{
    hui::orion::LibraryPrefs prefs;
    const std::string plain = "FAVOURED";
    const std::string cyrillic = "ЛЮБИМЫЕ!"; // as many letters
    prefs.add_label(plain, 0xffc94a, 0x08101c);
    prefs.add_label(cyrillic, 0x3fe0c5, 0x08101c);
    const auto fits = [&](const hui::app::Concept &design, const char *where)
    {
        (void)placed(design); // drawn, with its texts kept
        const float room = hui::testing::room_beside(frame_, plain);
        EXPECT_GT(room, 5.0f) << where << ": " << screen(design);
        EXPECT_LT(room, 40.0f) << where << ": " << screen(design);
        EXPECT_NEAR(hui::testing::room_beside(frame_, cyrillic), room, 3.0f) << where;
    };
    // No cover wears them yet: what is found is in the panel.
    auto design = show(prefs);
    to_setting(*design, "Your label: its text and colours");
    send(*design, nav(Direction::down)); // the other one: both are in view
    fits(*design, "in Settings");
    press_setting(*design, "The first-run steps: look, emulators");
    for (int step = 0; step < 3; ++step)
        send(*design, press(Action::page_next));
    for (int row = 0; row < 20; ++row)
        send(*design, nav(Direction::down)); // the player's own are the last
    fits(*design, "in the setup");
    prefs.set_title_label(kFirst, prefs.labels[0].id);
    prefs.set_title_label("PPSA90103", prefs.labels[1].id); // Glyph Garden, beside it
    design = show(prefs);
    fits(*design, "on the covers");
}

// Choose picture… looks through the player's folders, ten entries to a
// page, pictures only; the one chosen is copied beside the others under the
// title's ID, and the app is told to look at the pictures again.
TEST_F(LibraryMenus, APictureIsChosenFromThePlayersFolders)
{
    const std::string art = dir_ + "/custom-art";
    put(art + "/covers/night.png", picture());
    put(art + "/covers/notes.txt", "not a picture");
    put(art + "/covers/.hidden.png", "not shown");
    const std::string harbour = "Harbour Lights and the Long Night over the Bay, seen from the "
                                "lighthouse keeper's window at the end of the pier, ";
    put(art + "/covers/" + harbour + "front.png", picture());
    put(art + "/covers/" + harbour + "back.png", picture());
    for (int i = 0; i < 12; ++i)
        put(art + "/many/" + std::string(i < 10 ? "0" : "") + std::to_string(i) + ".jpg", "one");
    std::filesystem::create_directories(art + "/nothing");
    auto design = show();

    choose(*design, "Choose picture…");
    EXPECT_TRUE(says(*design, "Choose a picture"));
    pick(*design, "Your pictures");
    // Its heading is the folder it shows; where it is longer than the menu is
    // wide, its end, which says where one is.
    EXPECT_NE(menu_text(*design).find("custom-art | Up one folder"), std::string::npos)
        << menu_text(*design);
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
    // Two whose long names differ at the end are told apart.
    const std::string rows = menu_text(*design);
    EXPECT_NE(rows.find("back.png | Harbour Lights"), std::string::npos) << rows;
    EXPECT_NE(rows.find("front.png | night.png"), std::string::npos) << rows;
    pick(*design, "night.png");
    EXPECT_TRUE(played(Cue::saved));
    EXPECT_TRUE(says(*design, std::string("New picture for ") + kFirstName));
    EXPECT_EQ(read(art + "/" + kFirst + ".png"), picture());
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
    put(music + "/tunes/calm.ogg", song());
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
    EXPECT_EQ(read(music + "/" + kFirst + ".ogg"), song());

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

// Details is where a file's place is read off. A long one was cut after two
// lines, and its end, the file's own name, is what tells two copies apart.
TEST_F(LibraryMenus, DetailsShowsALongPathWhole)
{
    std::string path = "/mnt/usb0";
    for (int depth = 1; depth <= 8; ++depth)
        path += "/a folder in a folder, number " + std::to_string(depth);
    path += "/Amber Vault (Europe, second printing).bin";
    game("Amber Vault").path = path;
    auto design = show();
    to_emulators(*design);
    choose(*design, "Details…");
    std::erase(path, ' ');
    bool whole = false;
    // The sheet scrolls: the path may be under its lower edge at first.
    for (int row = 0; row < 12 && !whole; ++row)
    {
        std::string lines;
        for (const std::string &one : said(*design))
            lines += one;
        std::erase(lines, ' ');
        whole = lines.find(path) != std::string::npos;
        send(*design, nav(Direction::down));
    }
    EXPECT_TRUE(whole) << screen(*design);
}

// What could never be shown or heard is refused as it is chosen, with the
// reason, and the title keeps what it had. ORION said "New picture" and "New
// music" for these, and the title had neither from then on.
TEST_F(LibraryMenus, WhatWouldNotShowOrPlayIsRefusedAndTheOldOneStays)
{
    const std::string art = dir_ + "/custom-art";
    const std::string music = dir_ + "/hover-music";
    const std::string had_picture = art + "/" + kFirst + ".jpg";
    const std::string had_song = music + "/" + kFirst + ".at9";
    put(had_picture, "the picture it had");
    put(had_song, "the song it had");
    put(art + "/new/broken.png", "a picture");
    // 12000 x 12000 pixels, by its header.
    put(art + "/new/huge.png", std::string("\x89PNG\r\n\x1a\n\0\0\0\x0dIHDR\0\0\x2e\xe0\0\0\x2e\xe0"
                                           "\x08\x06\0\0\0sum.\0\0\0\0IDATsum.",
                                           45));
    for (const std::string &file : {art + "/new/heavy.png", music + "/new/long.ogg"})
    {
        put(file, "x");
        std::filesystem::resize_file(file, (32u << 20) + 1);
    }
    put(music + "/new/slow.ogg", song("wrong_rate.ogg"));
    put(music + "/new/torn.ogg", song().substr(0, 60));
    auto design = show();
    context_.custom_art_changed = false;

    const auto refused = [&](const char *what, const char *place, const char *file, const char *why)
    {
        choose(*design, what);
        pick(*design, place);
        pick(*design, "new/");
        pick(*design, file);
        EXPECT_TRUE(played(Cue::error)) << file;
        EXPECT_TRUE(says(*design, why)) << screen(*design);
        send(*design, idle(), 6.0f); // the note goes
    };
    refused("Choose picture…", "Your pictures", "broken.png", "Could not read broken.png");
    refused("Choose picture…", "Your pictures", "huge.png",
            "huge.png is too large: at most 7680 x 4320");
    refused("Choose picture…", "Your pictures", "heavy.png", "heavy.png is over 32 MB: too large");
    refused("Choose music…", "Your music", "torn.ogg", "Could not read torn.ogg");
    refused("Choose music…", "Your music", "slow.ogg", "slow.ogg is not 48 kHz, so it cannot play");
    refused("Choose music…", "Your music", "long.ogg", "long.ogg is over 32 MB: too large");
    EXPECT_EQ(read(had_picture), "the picture it had");
    EXPECT_EQ(read(had_song), "the song it had");
    EXPECT_FALSE(there(art + "/" + kFirst + ".png"));
    EXPECT_FALSE(there(music + "/" + kFirst + ".ogg"));
    EXPECT_FALSE(context_.custom_art_changed);
}

// A new one of another kind takes the old one's place, once it is written:
// where it cannot be (here a folder is in the way), the old one stays.
TEST_F(LibraryMenus, TheOldPictureGoesOnceTheNewOneIsWritten)
{
    const std::string art = dir_ + "/custom-art";
    const std::string had = art + "/" + kFirst + ".jpg";
    put(had, "the picture it had");
    put(art + "/new/night.png", picture());
    put(art + "/" + kFirst + ".png/in the way", "x");
    auto design = show();
    const auto again = [&]()
    {
        choose(*design, "Choose picture…");
        pick(*design, "Your pictures");
        pick(*design, "new/");
        pick(*design, "night.png");
    };
    again();
    EXPECT_TRUE(played(Cue::error));
    EXPECT_TRUE(shows(*design, "Could not save the picture")) << screen(*design);
    EXPECT_EQ(read(had), "the picture it had");

    std::filesystem::remove_all(art + "/" + kFirst + ".png");
    again();
    EXPECT_TRUE(played(Cue::saved));
    EXPECT_EQ(read(art + "/" + kFirst + ".png"), picture());
    EXPECT_FALSE(there(had));
}

TEST_F(LibraryMenus, ASongNamedAfterATitleIsThePlayersToRemove)
{
    const std::string song = dir_ + "/hover-music/Ciel Ouvert.ogg";
    put(song, "a song");
    auto design = show();
    choose(*design, "Use its own music");
    EXPECT_TRUE(played(Cue::error));
    // The file is named after it; a long path is cut to the note's room.
    EXPECT_TRUE(shows_path(*design, std::string(kFirstName) + " plays ", song)) << screen(*design);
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
        EXPECT_TRUE(says(*design, "Launching works on the console only")) << screen(*design);
    }
}

// A search looks in the names and in the console's IDs. What ORION numbers
// itself, a game for an emulator or an ELF program, has an ID nobody sees:
// "rom" found every game there is, and a program was introduced by its.
TEST_F(LibraryMenus, AnIdOfOrionsOwnMakingStaysItsOwn)
{
    hui::library::Title &program = game("Velvet Circuit");
    program.id = "elf-0123456789ab";
    program.source = hui::library::Source::payload;
    program.path = dir_ + "/payloads/velvet.elf";
    auto design = show();
    const auto search = [&](std::string_view text)
    {
        send(*design, press(Action::north));
        type(*design, text);
        done(*design);
    };
    search("90108");
    EXPECT_TRUE(says(*design, "Ciel Ouvert")) << screen(*design);
    EXPECT_FALSE(says(*design, "Glyph Garden")) << screen(*design);
    send(*design, press(Action::back));
    search("elf");
    EXPECT_TRUE(shows(*design, "Nothing matches")) << screen(*design);
    send(*design, press(Action::back));
    search("velvet");
    EXPECT_TRUE(shows(*design, "ELF program   Game")) << screen(*design);
    EXPECT_FALSE(mentions(*design, program.id)) << screen(*design);
    choose(*design, "Details…");
    EXPECT_TRUE(says(*design, "velvet.elf")) << screen(*design);
    EXPECT_FALSE(says(*design, "Title ID")) << screen(*design);
    EXPECT_FALSE(mentions(*design, program.id)) << screen(*design);
    send(*design, press(Action::back));
    send(*design, press(Action::back));

    to_emulators(*design);
    ASSERT_TRUE(says(*design, "Amber Vault")) << screen(*design);
    search("rom");
    EXPECT_TRUE(shows(*design, "Nothing matches")) << screen(*design);
    send(*design, press(Action::back));
    search("amber");
    EXPECT_TRUE(says(*design, "Amber Vault")) << screen(*design);
}

// The keyboard has no letter with an accent and no typographic sign, so a
// name that has them is found by the plain ones.
TEST_F(LibraryMenus, ANameIsFoundByTheLettersTheKeyboardHas)
{
    game("Ciel Ouvert").name = "Élan’s Café™ Noir";
    auto design = show();
    for (const char *typed : {"elan's", "cafe noir", "ELAN"})
    {
        send(*design, press(Action::north));
        type(*design, typed);
        done(*design);
        EXPECT_TRUE(says(*design, "Élan’s Café™ Noir")) << typed << "\n" << screen(*design);
        EXPECT_FALSE(says(*design, "Glyph Garden")) << typed;
        send(*design, press(Action::back));
    }
}

// On a PC no game starts, whatever became of its file: only a console asks
// about one that is missing.
TEST_F(LibraryMenus, AMissingFileIsNotAskedAboutOnAPc)
{
    library_.drives_root = dir_ + "/console";
    std::filesystem::create_directories(library_.drives_root + "/mnt/usb0");
    game("Amber Vault").path = library_.drives_root + "/mnt/usb0/Amber Vault.bin";
    auto design = show();
    to_emulators(*design);
    send(*design, press(Action::confirm));
    EXPECT_TRUE(shows(*design, "Could not start Amber Vault: the emulator for it is not"))
        << screen(*design);
    EXPECT_FALSE(says(*design, "The file of Amber Vault is not there")) << screen(*design);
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
    choose(*design, "Move to tab…");
    pick(*design, "New tab…");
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

// Without a tab of the player's a title still goes to ORION's own shelves:
// the menu had only a new tab to offer. A game for an emulator stays with its
// system, and is offered no shelf that would not take it.
TEST_F(LibraryMenus, ATitleGoesToAShelfWithoutTabsOfThePlayers)
{
    auto design = show();
    choose(*design, "Move to tab…");
    EXPECT_EQ(menu_text(*design), "Games | Homebrew (here) | Media | New tab…");
    pick(*design, "Games");
    EXPECT_TRUE(played(Cue::place));
    EXPECT_EQ(saved().placed_shelf(kFirst), "games");
    to_emulators(*design);
    choose(*design, "Move to a new tab…");
    EXPECT_TRUE(played(Cue::modal_open));
    hui::orion::LibraryPrefs prefs;
    prefs.add_tab("kept");
    design = show(prefs);
    to_emulators(*design);
    choose(*design, "Move to tab…");
    EXPECT_EQ(menu_text(*design), "kept | New tab…");
}

// Hiding says how the title is seen again, by what is on the player's screen:
// the Hidden tab is off the tab bar until they show it, and the note sent them
// to a tab that was not there.
TEST_F(LibraryMenus, HidingSaysHowTheTitleIsSeenAgain)
{
    auto design = show();
    choose(*design, "Hide this title");
    EXPECT_TRUE(says(*design,
                     std::string(kFirstName) + " is hidden. To bring back: Settings, Tabs, Hidden"))
        << screen(*design);
    choose(*design, "Select several…");
    choose(*design, "Hide titles");
    EXPECT_TRUE(says(*design, "1 title hidden. To bring back: Settings, Tabs, Hidden"))
        << screen(*design);
    hui::orion::LibraryPrefs prefs;
    prefs.set_tab_hidden("hidden", false);
    design = show(prefs);
    choose(*design, "Hide this title");
    EXPECT_TRUE(
        says(*design, std::string(kFirstName) + " is hidden: it is on the Hidden tab, at the end"))
        << screen(*design);
}

// Moved from the Hidden tab, a title is on the tab it was moved to: its own
// shelf was marked Here, and any other took it and left it hidden.
TEST_F(LibraryMenus, AHiddenTitleMovedToATabShowsThere)
{
    hui::orion::LibraryPrefs prefs;
    prefs.set_tab_hidden("hidden", false);
    prefs.set_title_hidden(kFirst, true);
    prefs.last_tab = "hidden";
    // Its own shelf, another, and a tab made for it.
    for (const std::string to : {"Homebrew", "Games", "New tab…"})
    {
        auto design = show(prefs);
        ASSERT_TRUE(says(*design, kFirstName)) << screen(*design);
        choose(*design, "Move to tab…");
        EXPECT_EQ(menu_text(*design), "Games | Homebrew | Media | New tab…");
        pick(*design, to);
        if (to == "New tab…")
        {
            type(*design, "kept");
            done(*design);
            ASSERT_NE(saved().placement(kFirst), nullptr);
        }
        else
            EXPECT_EQ(saved().placed_shelf(kFirst), to == "Games" ? "games" : "");
        EXPECT_TRUE(saved().hidden_titles.empty()) << to;
        expect_drawable(*design);
    }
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

// A menu's heading says what the menu is about and is no entry of it: the
// menu opens on its first entry, and from there Up goes round to the last.
TEST_F(LibraryMenus, AMenusHeadingIsPassedOver)
{
    put(dir_ + "/custom-art/one.png", "a picture");
    hui::orion::LibraryPrefs prefs;
    prefs.add_tab("kept");
    prefs.add_tab("more");
    auto design = show(prefs);
    const auto last_entry = [&]()
    {
        send(*design, nav(Direction::up));
        send(*design, press(Action::confirm));
    };
    choose(*design, "Also show in…");
    EXPECT_EQ(menu_text(*design), "Also show in | kept | more");
    last_entry();
    EXPECT_TRUE(says(*design, "Shown in more too")) << screen(*design);

    // The ticked titles' menu ends in Stop selecting.
    choose(*design, "Select several…");
    send(*design, press(Action::menu));
    EXPECT_TRUE(menu_text(*design).starts_with("1 title ticked | Move to tab…"));
    last_entry();
    EXPECT_TRUE(played(Cue::back)) << screen(*design);

    // Where they go: in New tab…, which asks for its name.
    choose(*design, "Select several…");
    send(*design, press(Action::menu));
    pick(*design, "Move to tab…");
    EXPECT_TRUE(menu_text(*design).starts_with("Move 1 title to | Games")) << menu_text(*design);
    last_entry();
    EXPECT_TRUE(played(Cue::modal_open)) << screen(*design);

    // The places pictures are looked for in, the first of them at once, and
    // from the folder's first entry back up to them.
    design = show(prefs);
    choose(*design, "Choose picture…");
    EXPECT_TRUE(menu_text(*design).starts_with("Choose a picture | Your pictures"));
    send(*design, press(Action::confirm));
    EXPECT_TRUE(menu_text(*design).ends_with("Up one folder | one.png")) << menu_text(*design);
    send(*design, press(Action::confirm));
    EXPECT_TRUE(menu_text(*design).starts_with("Choose a picture | Your pictures"))
        << menu_text(*design);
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
TEST_F(LibraryMenus, TickedTitlesAreStarredUntilAllHaveAStar)
{
    ASSERT_TRUE(hui::library::save_favourites(dir_, {game("Ciel Ouvert").id}));
    auto design = show();
    choose(*design, "Select several…");
    send(*design, nav(Direction::right));
    send(*design, press(Action::confirm));
    send(*design, press(Action::menu));
    EXPECT_TRUE(says(*design, "2 titles ticked"));
    pick(*design, "Add to Favourites");
    EXPECT_TRUE(played(Cue::favorite_on));
    EXPECT_EQ(hui::library::load_favourites(dir_),
              hui::library::TitleSet({game("Ciel Ouvert").id, game("Glyph Garden").id}).ids());
}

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

    hold_delete(*design);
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
    EXPECT_EQ(on_row(*design, "SNES"), -1); // it was that system's only game
    // Selecting ended with them: Options on the game left is its own menu.
    send(*design, press(Action::menu));
    EXPECT_TRUE(says(*design, "Rename…")) << screen(*design);
}

// The games in one archive are one file. The question before one of them is
// deleted names the others, which leave their shelves with it: they stayed,
// with no file to start.
TEST_F(LibraryMenus, DeletingAGameTakesTheOthersInItsArchive)
{
    const std::string archive = in_one_archive({"Amber Vault", "Cinder Atlas", "Brass Meridian"});
    const std::string dusk = game("Dusk Harbour").path;
    auto design = show();
    to_emulators(*design);
    EXPECT_EQ(on_bar(*design, "Emulators"), 5);
    choose(*design, "Remove…");
    pick(*design, "Delete the game file…");
    EXPECT_TRUE(says(*design, "Delete Amber Vault?")) << screen(*design);
    EXPECT_TRUE(says(*design, "Its archive is erased for good, with 2 other games in it."))
        << screen(*design);
    EXPECT_TRUE(says(*design, "Brass Meridian, Cinder Atlas")) << screen(*design);
    // Cancel, where the question opens, erases nothing.
    send(*design, press(Action::confirm));
    EXPECT_TRUE(there(archive));
    EXPECT_EQ(on_bar(*design, "Emulators"), 5);
    choose(*design, "Remove…");
    pick(*design, "Delete the game file…");
    hold_delete(*design);
    EXPECT_TRUE(heard(Cue::erase));
    EXPECT_TRUE(says(*design, "Deleted Amber Vault")) << screen(*design);
    EXPECT_FALSE(there(archive));
    EXPECT_TRUE(there(dusk));
    EXPECT_EQ(on_bar(*design, "Emulators"), 1);
    for (const char *shelf : {"GBA", "SNES", "PS1", "GENESIS"})
        EXPECT_EQ(on_row(*design, shelf), -1) << shelf;
    EXPECT_EQ(on_row(*design, "PSP"), 1);
}

// An archive that could not be erased (another program erased it while the
// question was open, or the drive cannot be written): that is said, and its
// games stay.
TEST_F(LibraryMenus, GamesWhoseArchiveIsNotErasedStay)
{
    const std::string archive = in_one_archive({"Amber Vault", "Brass Meridian"});
    auto design = show();
    to_emulators(*design);
    choose(*design, "Remove…");
    pick(*design, "Delete the game file…");
    std::filesystem::remove(archive);
    hold_delete(*design);
    EXPECT_TRUE(heard(Cue::error));
    EXPECT_FALSE(heard(Cue::erase));
    EXPECT_TRUE(shows_path(*design, "Could not delete ", archive)) << screen(*design);
    EXPECT_EQ(on_bar(*design, "Emulators"), 5);
    // Ticked together, the same for each.
    send(*design, idle(), 1.0f); // the question fades away
    put(archive, "games");
    choose(*design, "Select several…");
    next_system(*design);
    send(*design, press(Action::confirm));
    send(*design, press(Action::menu));
    pick(*design, "Delete…");
    EXPECT_TRUE(says(*design, "Delete 2 titles?")) << screen(*design);
    std::filesystem::remove(archive);
    hold_delete(*design);
    EXPECT_TRUE(heard(Cue::error));
    EXPECT_TRUE(says(*design, "2 could not be deleted")) << screen(*design);
    EXPECT_EQ(on_bar(*design, "Emulators"), 5);
}

// Of an archive's games only some are ticked: Delete… leaves the archive
// where it is, since nothing goes that was not ticked, and says that they
// stay. With all of them ticked it is one file, erased once.
TEST_F(LibraryMenus, TickedGamesOfAnArchiveAreDeletedOnlyTogether)
{
    const std::string archive = in_one_archive({"Amber Vault", "Brass Meridian"});
    const std::string cinder = game("Cinder Atlas").path;
    auto design = show();
    to_emulators(*design);
    choose(*design, "Select several…"); // ticks Amber Vault
    // Alone, there is nothing it could delete.
    send(*design, press(Action::menu));
    EXPECT_EQ(menu_text(*design).find("Delete…"), std::string::npos) << menu_text(*design);
    send(*design, press(Action::back));
    next_system(*design);
    next_system(*design);
    send(*design, press(Action::confirm)); // Cinder Atlas too
    send(*design, press(Action::menu));
    EXPECT_TRUE(says(*design, "2 titles ticked")) << screen(*design);
    pick(*design, "Delete…");
    EXPECT_TRUE(says(*design, "Delete 1 title?")) << screen(*design);
    EXPECT_TRUE(shows(*design, "1 ticked title is not deleted here")) << screen(*design);
    EXPECT_TRUE(says(*design, "Cinder Atlas")) << screen(*design);
    hold_delete(*design);
    EXPECT_TRUE(says(*design, "1 file deleted")) << screen(*design);
    EXPECT_FALSE(there(cinder));
    EXPECT_TRUE(there(archive));
    EXPECT_EQ(on_bar(*design, "Emulators"), 4);

    // Both of the archive's games. Its own entry is not ticked, and goes too.
    send(*design, idle(), 1.0f); // the question fades away
    EXPECT_EQ(on_row(*design, "PS1"), -1);
    send(*design, press(Action::jump_prev)); // from the PSP, now next to it
    choose(*design, "Select several…");      // Brass Meridian
    send(*design, press(Action::jump_prev));
    send(*design, press(Action::confirm)); // Amber Vault
    send(*design, press(Action::menu));
    EXPECT_TRUE(says(*design, "2 titles ticked")) << screen(*design);
    pick(*design, "Delete…");
    EXPECT_TRUE(says(*design, "Delete 2 titles?")) << screen(*design);
    EXPECT_TRUE(says(*design, "Amber Vault, Brass Meridian")) << screen(*design);
    EXPECT_FALSE(shows(*design, "1 ticked title")) << screen(*design);
    hold_delete(*design);
    EXPECT_TRUE(heard(Cue::erase));
    EXPECT_TRUE(says(*design, "1 file deleted")) << screen(*design); // and none that failed
    EXPECT_FALSE(there(archive));
    EXPECT_EQ(on_bar(*design, "Emulators"), 1);
}

// A deleted game leaves its tabs at once and stays away while its file is
// gone, whatever else changes in the library. Copied to the console again,
// it is back with the next scan: it stayed away until ORION was reopened.
TEST_F(LibraryMenus, ADeletedGameIsBackWithItsFile)
{
    const hui::library::Title amber = game("Amber Vault");
    auto design = show();
    to_emulators(*design);
    delete_file(*design);
    EXPECT_FALSE(there(amber.path));
    EXPECT_EQ(on_bar(*design, "Emulators"), 4);
    EXPECT_FALSE(context_.rescan_requested); // no server that may have it
    ++library_.generation;                   // a title renamed
    send(*design, idle());
    EXPECT_EQ(on_bar(*design, "Emulators"), 4);
    scan_loses(*design, amber.id);
    EXPECT_EQ(on_bar(*design, "Emulators"), 4);
    put(amber.path, "game");
    scan_finds(*design, amber);
    EXPECT_EQ(on_bar(*design, "Emulators"), 5) << screen(*design);
    EXPECT_EQ(on_row(*design, "GBA"), 1);
    // And it can be deleted once more.
    send(*design, press(Action::page_prev));
    send(*design, press(Action::page_next));
    ASSERT_TRUE(says(*design, "Amber Vault")) << screen(*design);
    delete_file(*design);
    EXPECT_FALSE(there(amber.path));
    EXPECT_EQ(on_bar(*design, "Emulators"), 4);
}

// A deleted game leaves Continue playing as it leaves its tabs, and is there
// again with its file. It stayed in the row until the next scan, and choosing
// it closed ORION for a game that was gone.
TEST_F(LibraryMenus, ADeletedGameLeavesContinuePlaying)
{
    put(dir_ + "/play-log.txt", "1766600000 1766603600 rom-000000000001\n"
                                "1766500000 1766503600 rom-000000000002\n");
    const hui::library::Title amber = game("Amber Vault");
    auto design = show();
    const auto to_all = [&]
    {
        for (int i = 0; i < 5; ++i)
            send(*design, press(Action::page_prev));
    };
    EXPECT_TRUE(says(*design, "Continue playing")) << screen(*design);
    EXPECT_TRUE(says(*design, "Amber Vault")) << screen(*design);
    EXPECT_TRUE(shows(*design, "Brass Meridi")) << screen(*design); // cut to its card
    to_emulators(*design);
    delete_file(*design);
    to_all();
    EXPECT_TRUE(says(*design, "Continue playing")) << screen(*design);
    EXPECT_FALSE(says(*design, "Amber Vault")) << screen(*design);
    EXPECT_TRUE(shows(*design, "Brass Meridi")) << screen(*design);
    put(amber.path, "game");
    scan_finds(*design, amber);
    EXPECT_TRUE(says(*design, "Amber Vault")) << screen(*design);
    // The row goes with the last game in it.
    to_emulators(*design);
    delete_file(*design);
    EXPECT_EQ(in_focus(*design), game("Brass Meridian").id); // its system is the first now
    delete_file(*design);
    to_all();
    EXPECT_FALSE(says(*design, "Continue playing")) << screen(*design);
}

// A title is moved within its tab from the Continue playing row too: the focus
// goes with it to the covers, whose order that is. A game for an emulator is
// in the row and not on the tab, which has no place to move it to.
TEST_F(LibraryMenus, FromContinuePlayingATitleIsMovedAmongTheCovers)
{
    constexpr const char *kMove = "Move within this tab";
    put(dir_ + "/play-log.txt", "100 200 PPSA90103\n300 900 rom-000000000001\n");
    auto design = show();
    send(*design, nav(Direction::up));
    ASSERT_EQ(in_focus(*design), game("Amber Vault").id);
    send(*design, press(Action::menu));
    EXPECT_TRUE(says(*design, "Launch")) << screen(*design);
    EXPECT_FALSE(says(*design, kMove)) << screen(*design);
    send(*design, press(Action::back));

    send(*design, nav(Direction::right));
    ASSERT_EQ(in_focus(*design), "PPSA90103"); // Glyph Garden, the second cover
    choose(*design, kMove);
    send(*design, nav(Direction::right)); // past Lantern Row
    send(*design, press(Action::confirm));
    EXPECT_EQ(in_focus(*design), "PPSA90103");
    send(*design, nav(Direction::left));
    EXPECT_EQ(in_focus(*design), "CUSA90106");
}

// All can be empty under the row, with every title of the console hidden. The
// buttons and what is said, seen and heard are about the row's title there
// too: Options opened Settings.
TEST_F(LibraryMenus, ContinuePlayingStandsOverAnEmptyTab)
{
    constexpr std::uint32_t kCover = 71;
    hui::library::Title &amber = game("Amber Vault");
    amber.texture = kCover;
    const std::string tune = dir_ + "/hover-music/" + amber.id + ".ogg";
    put(tune, song());
    put(dir_ + "/play-log.txt", "300 900 " + amber.id + "\n");
    // Its cover, larger than the screen: blurred behind the library.
    const auto behind_everything = [&](const hui::app::Concept &design)
    {
        said(design);
        const std::vector<hui::gfx::Instance> &shapes = frame_.scene.instances();
        for (const hui::gfx::Run &run : frame_.scene.runs())
        {
            for (std::size_t i = 0; run.texture == kCover && i < run.count; ++i)
            {
                if (shapes[run.first + i].rect[2] > hui::gfx::kVirtualWidth)
                    return true;
            }
        }
        return false;
    };
    hui::orion::LibraryPrefs prefs;
    prefs.blurred_covers = true;
    for (const hui::library::Title &title : library_.titles)
    {
        if (!title.is_rom())
            prefs.set_title_hidden(title.id, true);
    }
    auto design = show(prefs);
    EXPECT_TRUE(says(*design, "Nothing on this shelf")) << screen(*design);
    EXPECT_FALSE(behind_everything(*design));
    send(*design, nav(Direction::up), 1.5f);
    EXPECT_TRUE(mentions(*design, "Played 10 m")) << screen(*design);
    EXPECT_TRUE(mentions(*design, "1 KB")) << screen(*design);
    EXPECT_TRUE(behind_everything(*design));
    EXPECT_EQ(context_.title_music, tune);
    send(*design, press(Action::menu));
    EXPECT_FALSE(in_settings(*design));
    EXPECT_TRUE(says(*design, "Launch")) << screen(*design);
    pick(*design, "Add to Favourites");
    EXPECT_EQ(hui::library::load_favourites(dir_), std::vector<std::string>{amber.id});
}

// A game is the same one at every port its drive is at (library::keep_titles):
// what was played at another is its play time too, from the start and from the
// search that finds the drive there.
TEST_F(LibraryMenus, PlayAtAnotherPortIsTheGames)
{
    put(dir_ + "/play-log.txt", "1766600000 1766603600 rom-0000000000a1\n"
                                "1766500000 1766507200 rom-000000000001\n"
                                "1766400000 1766414400 rom-0000000000a2\n");
    library_.known_as = {{"rom-0000000000a1", game("Amber Vault").id}};
    auto design = show(in_view("list"));
    EXPECT_TRUE(says(*design, "Continue playing")) << screen(*design);
    to_emulators(*design);
    EXPECT_TRUE(mentions(*design, "Played 3 h")) << screen(*design);
    next_system(*design); // Brass Meridian's
    EXPECT_FALSE(mentions(*design, "Played")) << screen(*design);
    library_.known_as = {{"rom-0000000000a1", game("Amber Vault").id},
                         {"rom-0000000000a2", game("Brass Meridian").id}};
    ++library_.generation;
    send(*design, idle());
    EXPECT_TRUE(mentions(*design, "Played 4 h")) << screen(*design);
}

// A file that is listed twice has two IDs, and the next search may know the game
// by either: hidden by the one it has, it came back as the other. By itself, and
// ticked with others.
TEST_F(LibraryMenus, AGameIsHiddenByEveryIdItHas)
{
    const std::string amber = game("Amber Vault").id;
    const std::string brass = game("Brass Meridian").id;
    library_.known_as = {{"rom-0000000000a1", amber}, {"rom-0000000000a2", brass}};
    auto design = show();
    const auto hidden = [this] { return saved().hidden_titles.ids(); };
    to_emulators(*design);
    choose(*design, "Hide this title");
    EXPECT_EQ(hidden(), (std::vector<std::string>{amber, "rom-0000000000a1"}));
    // Shown again, from the Hidden tab, which comes after the Emulators'.
    hui::orion::LibraryPrefs prefs = saved();
    prefs.set_tab_hidden("hidden", false);
    design = show(prefs);
    to_emulators(*design);
    send(*design, press(Action::page_next));
    choose(*design, "Show this title");
    EXPECT_EQ(hidden(), std::vector<std::string>{});
    to_emulators(*design);
    choose(*design, "Select several…");
    choose(*design, "Hide titles");
    EXPECT_EQ(hidden(), (std::vector<std::string>{amber, "rom-0000000000a1"}));
}

// The same for a program for the ELF loader, which stays listed until ORION
// closes.
TEST_F(LibraryMenus, ADeletedProgramIsBackWithItsFile)
{
    hui::library::Title lamp;
    lamp.id = "elf-lamp";
    lamp.name = "Acorn Lamp"; // the first of All
    lamp.path = dir_ + "/payloads/lamp.elf";
    lamp.source = hui::library::Source::payload;
    put(lamp.path, "elf");
    library_.titles.push_back(lamp);
    auto design = show();
    const int all = on_bar(*design, "All");
    ASSERT_TRUE(says(*design, "Acorn Lamp")) << screen(*design);
    delete_file(*design, "Delete the ELF file…");
    EXPECT_FALSE(there(lamp.path));
    EXPECT_EQ(on_bar(*design, "All"), all - 1);
    ++library_.generation;
    send(*design, idle());
    EXPECT_EQ(on_bar(*design, "All"), all - 1);
    put(lamp.path, "elf");
    ++library_.generation;
    send(*design, idle());
    EXPECT_EQ(on_bar(*design, "All"), all) << screen(*design);
}

// The setup, run again after a program was deleted: it is not among the games
// the setup asks a tab for.
TEST_F(LibraryMenus, ADeletedProgramIsNotInTheSetup)
{
    hui::library::Title lamp;
    lamp.id = "elf-lamp";
    lamp.name = "Acorn Lamp"; // the first of All, and of the setup's list
    lamp.path = dir_ + "/payloads/lamp.elf";
    lamp.source = hui::library::Source::payload;
    put(lamp.path, "elf");
    library_.titles.push_back(lamp);
    auto design = show();
    ASSERT_TRUE(says(*design, "Acorn Lamp")) << screen(*design);
    delete_file(*design, "Delete the ELF file…");
    to_setting(*design, "The first-run steps: look, emulators");
    send(*design, press(Action::confirm));
    for (int step = 0; step < 5; ++step) // Welcome, Look, Emulators, Labels, Tabs
        send(*design, press(Action::page_next));
    EXPECT_TRUE(shows(*design, "Left and right: its tab")) << screen(*design);
    EXPECT_TRUE(says(*design, "Ciel Ouvert")) << screen(*design);
    EXPECT_FALSE(says(*design, "Acorn Lamp")) << screen(*design);
}

// The file of a game a server has is deleted: the game stays on its tab,
// marked as on the server, to be fetched again. It vanished with its file.
TEST_F(LibraryMenus, AServersGameStaysWhenItsFileIsDeleted)
{
    const std::string file = game("Amber Vault").path;
    game("Amber Vault").remote = "http://nas:8080/api/roms/7/content/Amber.gba";
    auto design = show();
    to_emulators(*design);
    EXPECT_FALSE(shows(*design, "GBA  ·  On RomM")) << screen(*design); // it was fetched
    delete_file(*design);
    EXPECT_TRUE(says(*design, "Deleted Amber Vault")) << screen(*design);
    EXPECT_FALSE(there(file));
    EXPECT_FALSE(context_.rescan_requested); // the server's copy is listed already
    send(*design, idle(), 1.0f);             // the question fades away
    EXPECT_EQ(on_bar(*design, "Emulators"), 5);
    EXPECT_EQ(on_row(*design, "GBA"), 1);
    EXPECT_TRUE(shows(*design, "GBA  ·  On RomM")) << screen(*design);
    // Nothing of it is here to delete a second time.
    send(*design, press(Action::menu));
    EXPECT_EQ(menu_text(*design).find("Remove…"), std::string::npos) << menu_text(*design);
}

// While the console has a game, a server's copy of it is not listed. Once
// the console's is deleted the library is read again, and lists the
// server's: only where there is a server its games show from.
TEST_F(LibraryMenus, AServersCopyOfADeletedGameIsLookedFor)
{
    hui::orion::LibraryPrefs off;
    off.romm_show = "off";
    const auto looks_again = [&](const hui::orion::LibraryPrefs &prefs)
    {
        put(game("Amber Vault").path, "game");
        context_.rescan_requested = false;
        auto design = show(prefs);
        to_emulators(*design);
        EXPECT_FALSE(context_.rescan_requested);
        delete_file(*design);
        return context_.rescan_requested;
    };
    EXPECT_FALSE(looks_again({}));
    ASSERT_TRUE(
        hui::orion::write_service_key(dir_, hui::orion::kRommUrl, "http://nas:8080").empty());
    EXPECT_FALSE(looks_again(off));
    EXPECT_TRUE(looks_again({}));
    // A network drive's games show whatever is chosen for RomM's.
    ASSERT_TRUE(hui::orion::write_service_key(dir_, hui::orion::kRommUrl, "").empty());
    EXPECT_FALSE(looks_again({}));
    std::vector<hui::orion::Share> shares;
    hui::orion::Share share;
    share.server = "192.0.2.7";
    share.share = "games";
    hui::orion::add_share(shares, share);
    ASSERT_TRUE(hui::orion::save_shares(dir_, shares));
    EXPECT_TRUE(looks_again(off));

    // Ticked, the same: for a game of the console's own, not for one that
    // is listed from the server as it is.
    const auto ticked_looks_again = [&]()
    {
        put(game("Amber Vault").path, "game");
        context_.rescan_requested = false;
        auto design = show();
        to_emulators(*design);
        choose(*design, "Select several…");
        send(*design, press(Action::menu));
        pick(*design, "Delete…");
        hold_delete(*design);
        EXPECT_TRUE(says(*design, "1 file deleted")) << screen(*design);
        return context_.rescan_requested;
    };
    EXPECT_TRUE(ticked_looks_again());
    game("Amber Vault").remote = "http://nas:8080/api/roms/7/content/Amber.gba";
    EXPECT_FALSE(ticked_looks_again());
    EXPECT_FALSE(looks_again({}));
}

// What that scan finds is the server's copy, under the ID the console's had
// when it was fetched from there: it is on the tab, though its file is not.
TEST_F(LibraryMenus, ADeletedGameIsBackFromTheServer)
{
    hui::library::Title amber = game("Amber Vault");
    auto design = show();
    to_emulators(*design);
    delete_file(*design);
    EXPECT_EQ(on_bar(*design, "Emulators"), 4);
    amber.remote = "http://nas:8080/api/roms/7/content/Amber.gba";
    scan_finds(*design, amber);
    EXPECT_EQ(on_bar(*design, "Emulators"), 5) << screen(*design);
    EXPECT_EQ(on_row(*design, "GBA"), 1);
}

// That scan lists the games in other places. The focus stays on the game it
// went to when its neighbour was deleted: it jumped to the one at its old
// place, which the next Cross started.
TEST_F(LibraryMenus, TheFocusStaysOnItsGameInANewList)
{
    const std::string amber = game("Amber Vault").id;
    const std::string brass = game("Brass Meridian").id;
    const std::string cinder = game("Cinder Atlas").id;
    game("Brass Meridian").system = game("Cinder Atlas").system = game("Amber Vault").system;
    auto design = show();
    to_emulators(*design);
    ASSERT_EQ(in_focus(*design), amber);
    delete_file(*design);
    EXPECT_EQ(in_focus(*design), brass);
    scan_loses(*design, amber);
    EXPECT_EQ(in_focus(*design), brass) << screen(*design);
    // Moved on by a button, it is the new game that is kept.
    send(*design, nav(Direction::right));
    scan_loses(*design, kFirst);
    EXPECT_EQ(in_focus(*design), cinder) << screen(*design);
}

// The same for the row of what was played last.
TEST_F(LibraryMenus, ContinuePlayingKeepsItsFocusInANewList)
{
    put(dir_ + "/play-log.txt", "1766600000 1766603600 rom-000000000001\n"
                                "1766500000 1766503600 rom-000000000002\n"
                                "1766400000 1766403600 rom-000000000003\n");
    const std::string brass = game("Brass Meridian").id;
    auto design = show();
    send(*design, nav(Direction::up)); // from the covers to the row over them
    send(*design, nav(Direction::right));
    ASSERT_EQ(in_focus(*design), brass) << screen(*design);
    scan_loses(*design, kFirst);
    EXPECT_EQ(in_focus(*design), brass) << screen(*design);
}

// A title that leaves the list gives the focus to the one after it, or at the
// end to the one before. It went to the first title of the tab, however far
// up that was, and the next Cross started that one.
TEST_F(LibraryMenus, TheFocusStaysWhereAGameWasDeleted)
{
    const char *const names[] = {"Amber Vault", "Brass Meridian", "Cinder Atlas", "Dusk Harbour",
                                 "Ember Run"};
    for (const char *name : names)
        game(name).system = game("Amber Vault").system;
    for (const char *view : {"grid", "list", "cases"})
    {
        SCOPED_TRACE(view);
        const Direction on = std::string(view) == "list" ? Direction::down : Direction::right;
        const Direction back = on == Direction::down ? Direction::up : Direction::left;
        for (const char *name : names)
            put(game(name).path, "game");
        auto design = show(in_view(view));
        to_emulators(*design);
        send(*design, nav(on));
        send(*design, nav(on));
        ASSERT_EQ(in_focus(*design), game("Cinder Atlas").id);
        delete_file(*design);
        EXPECT_EQ(in_focus(*design), game("Dusk Harbour").id) << screen(*design);
        delete_file(*design);
        EXPECT_EQ(in_focus(*design), game("Ember Run").id) << screen(*design);
        delete_file(*design); // the last of the list
        EXPECT_EQ(in_focus(*design), game("Brass Meridian").id) << screen(*design);
        send(*design, nav(back));
        delete_file(*design); // the first
        EXPECT_EQ(in_focus(*design), game("Brass Meridian").id) << screen(*design);
    }
}

// A system's tab goes with its last game. It stood there empty until the
// library was read again. Its file back, copied by a PC, so is the tab.
TEST_F(LibraryMenus, ASystemsTabGoesWithItsLastGame)
{
    auto design = show();
    to_emulators(*design);
    next_system(*design); // Brass Meridian, the only game for the SNES
    ASSERT_EQ(in_focus(*design), game("Brass Meridian").id);
    ASSERT_EQ(on_row(*design, "SNES"), 1);
    delete_file(*design);
    EXPECT_EQ(on_row(*design, "SNES"), -1) << screen(*design);
    EXPECT_EQ(on_row(*design, "GBA"), 1);
    EXPECT_EQ(in_focus(*design), game("Cinder Atlas").id); // the one after it
    // Nor is it among the tabs Settings lists.
    to_setting(*design, "One Emulators tab, with a row for each system");
    EXPECT_TRUE(says(*design, "GBA")) << screen(*design);
    EXPECT_FALSE(says(*design, "SNES")) << screen(*design);
    for (int i = 0; i < 4 && in_settings(*design); ++i)
        send(*design, press(Action::back));
    put(game("Brass Meridian").path, "game");
    ++library_.generation;
    send(*design, idle());
    EXPECT_EQ(on_row(*design, "SNES"), 1) << screen(*design);
    EXPECT_EQ(in_focus(*design), game("Cinder Atlas").id);
    // The last system's: the one before it. On the bar each, the same.
    for (int i = 0; i < 3; ++i)
        next_system(*design);
    ASSERT_EQ(in_focus(*design), game("Ember Run").id);
    delete_file(*design);
    EXPECT_EQ(in_focus(*design), game("Dusk Harbour").id);

    hui::orion::LibraryPrefs apart;
    apart.group_systems = false;
    design = show(apart);
    for (int i = 0; i < 6; ++i)
        send(*design, press(Action::page_next));
    ASSERT_EQ(in_focus(*design), game("Brass Meridian").id) << screen(*design);
    delete_file(*design);
    EXPECT_EQ(in_focus(*design), game("Cinder Atlas").id) << screen(*design);
}

// Hidden, moved to another tab, unstarred on Favourites or gone with others
// that were ticked, a title leaves its list as a deleted one does.
TEST_F(LibraryMenus, TheFocusStaysWhereATitleLeft)
{
    std::vector<std::string> all; // the console's seven, as All lists them
    {
        auto design = show();
        for (int i = 0; i < 7; ++i)
        {
            all.push_back(in_focus(*design));
            send(*design, nav(Direction::right));
        }
    }
    const auto on_the_third = [&]
    {
        auto design = show();
        send(*design, nav(Direction::right));
        send(*design, nav(Direction::right));
        EXPECT_EQ(in_focus(*design), all[2]);
        return design;
    };
    {
        auto design = on_the_third();
        choose(*design, "Hide this title");
        EXPECT_EQ(in_focus(*design), all[3]) << screen(*design);
    }
    {
        // Two of them ticked, the one in focus and the one after it.
        auto design = on_the_third();
        choose(*design, "Select several…");
        send(*design, nav(Direction::right));
        send(*design, press(Action::confirm));
        send(*design, nav(Direction::left));
        send(*design, press(Action::menu));
        pick(*design, "Hide titles");
        EXPECT_EQ(in_focus(*design), all[4]) << screen(*design);
    }
    {
        // From its shelf to another: Homebrew holds two.
        hui::orion::LibraryPrefs prefs;
        prefs.add_tab("kept"); // else there is only a new tab to move to
        auto design = show(prefs);
        send(*design, press(Action::page_next));
        send(*design, press(Action::page_next));
        const std::string first = in_focus(*design);
        send(*design, nav(Direction::right));
        ASSERT_NE(in_focus(*design), first);
        choose(*design, "Move to tab…");
        pick(*design, "Media");
        EXPECT_EQ(in_focus(*design), first) << screen(*design);
    }
    // On Favourites, where Square takes the star: the second of three leaves,
    // and Square again takes the third's, not the first's.
    ASSERT_TRUE(hui::library::save_favourites(dir_, {all[0], all[1], all[2]}));
    auto design = show();
    for (int i = 0; i < 4; ++i)
        send(*design, press(Action::page_next));
    send(*design, nav(Direction::right));
    send(*design, press(Action::west));
    EXPECT_EQ(hui::library::load_favourites(dir_), hui::library::TitleSet({all[0], all[2]}).ids());
    send(*design, press(Action::west));
    EXPECT_EQ(hui::library::load_favourites(dir_), std::vector<std::string>{all[0]});
}

// The row of what was played last, the same.
TEST_F(LibraryMenus, ContinuePlayingKeepsThePlaceOfAGameThatLeft)
{
    put(dir_ + "/play-log.txt", "1766600000 1766603600 rom-000000000001\n"
                                "1766500000 1766503600 rom-000000000002\n"
                                "1766400000 1766403600 rom-000000000003\n");
    auto design = show();
    send(*design, nav(Direction::up)); // from the covers to the row over them
    send(*design, nav(Direction::right));
    ASSERT_EQ(in_focus(*design), game("Brass Meridian").id) << screen(*design);
    delete_file(*design);
    EXPECT_EQ(in_focus(*design), game("Cinder Atlas").id) << screen(*design);
    delete_file(*design);
    EXPECT_EQ(in_focus(*design), game("Amber Vault").id) << screen(*design);
    // The last one takes the row with it, and the covers have the focus.
    delete_file(*design);
    EXPECT_EQ(in_focus(*design), kFirst) << screen(*design);
}

// Another list starts on its first title: another tab, and what a search
// finds. Within the search, a title that leaves is one that left.
TEST_F(LibraryMenus, AnotherListStartsOnItsFirstTitle)
{
    for (const char *name : {"Brass Meridian", "Cinder Atlas"})
        game(name).system = game("Amber Vault").system;
    game("Ember Run").system = game("Dusk Harbour").system;
    auto design = show();
    // Pocket Cinema is no game: on Games, the ones on either side of it are.
    for (int i = 0; i < 3; ++i)
        send(*design, nav(Direction::right));
    ASSERT_EQ(in_focus(*design), game("Pocket Cinema").id) << screen(*design);
    send(*design, press(Action::page_next));
    EXPECT_EQ(in_focus(*design), game("Lantern Row").id) << screen(*design);
    send(*design, press(Action::page_prev));

    to_emulators(*design);
    send(*design, nav(Direction::right));
    ASSERT_EQ(in_focus(*design), game("Brass Meridian").id);
    for (int i = 0; i < 3; ++i)
        next_system(*design); // past two that have no games now
    EXPECT_EQ(in_focus(*design), game("Dusk Harbour").id) << screen(*design);
    for (int i = 0; i < 3; ++i)
        send(*design, press(Action::jump_prev));
    EXPECT_EQ(in_focus(*design), game("Amber Vault").id) << screen(*design);
    send(*design, nav(Direction::right));
    ASSERT_EQ(in_focus(*design), game("Brass Meridian").id);
    // The one in focus has no "l", the one before it and the one after do.
    send(*design, press(Action::north));
    type(*design, "l");
    done(*design);
    EXPECT_EQ(in_focus(*design), game("Amber Vault").id) << screen(*design);
    send(*design, press(Action::back)); // the search is cleared
    send(*design, press(Action::north));
    type(*design, "er"); // all three
    done(*design);
    send(*design, nav(Direction::right));
    ASSERT_EQ(in_focus(*design), game("Brass Meridian").id) << screen(*design);
    delete_file(*design);
    EXPECT_EQ(in_focus(*design), game("Cinder Atlas").id) << screen(*design);
}

// A new list is laid out once, not in every frame from then on: the titles
// still slide as the focus goes down them.
TEST_F(LibraryMenus, ANewListIsLaidOutOnce)
{
    for (int number = 10; number < 60; ++number)
    {
        hui::library::Title title;
        title.id = "PPSA800" + std::to_string(number);
        title.name = "Zinnia " + std::to_string(number);
        library_.titles.push_back(title);
    }
    auto design = show(in_view("list"));
    ++library_.generation;
    send(*design, idle());
    for (int step = 0; step < 20; ++step)
        send(*design, nav(Direction::down), 0.0f);
    send(*design, idle(), 0.0f);
    // The first of them on the screen.
    const auto top = [&]
    {
        for (const std::string &one : said(*design))
        {
            if (one.starts_with("Zinnia"))
                return one;
        }
        return std::string();
    };
    const std::string sliding = top();
    send(*design, idle(), 1.0f);
    EXPECT_NE(top(), sliding) << screen(*design);
}

// A new list can be shorter than the place the focus had in the old one: that
// place was read past the list's end. The last title that is left has it.
TEST_F(LibraryMenus, AShorterListHasNoPlaceForTheOldFocus)
{
    put(dir_ + "/play-log.txt", "1766600000 1766603600 rom-000000000001\n");
    auto design = show();
    const std::vector<hui::library::Title> all = library_.titles;
    // A list of its own length, with nothing behind it.
    const auto only = [&](std::size_t count)
    {
        library_.titles = std::vector<hui::library::Title>(all.begin(), all.begin() + count);
        ++library_.generation;
        send(*design, idle());
    };
    for (int i = 0; i < 6; ++i)
        send(*design, nav(Direction::right)); // the last of the console's seven
    only(2);
    const std::string left = in_focus(*design);
    EXPECT_EQ(left, all[1].id) << screen(*design);
    only(all.size());
    send(*design, nav(Direction::up)); // the row: a game, after the console's titles
    ASSERT_EQ(in_focus(*design), "rom-000000000001") << screen(*design);
    only(2);
    EXPECT_EQ(in_focus(*design), left) << screen(*design);
}

// A game that is only on the server has no file on the console: Remove… was
// offered for it and could only end in an error. The same for one on a
// drive that was pulled out.
TEST_F(LibraryMenus, AGameWithNoFileHereHasNoRemove)
{
    only_on_the_server("Amber Vault");
    std::filesystem::remove(game("Brass Meridian").path);
    auto design = show();
    to_emulators(*design);
    for (const char *name : {"Amber Vault", "Brass Meridian", "Cinder Atlas"})
    {
        const bool here = there(game(name).path);
        ASSERT_TRUE(says(*design, name)) << screen(*design);
        send(*design, press(Action::menu));
        EXPECT_EQ(menu_text(*design).find("Remove…") != std::string::npos, here)
            << name << ": " << menu_text(*design);
        send(*design, press(Action::back));
        next_system(*design);
    }
    // Ticked and nothing else with it, there is no Delete… either.
    for (int i = 0; i < 3; ++i)
        send(*design, press(Action::jump_prev));
    choose(*design, "Select several…"); // Amber Vault
    next_system(*design);
    send(*design, press(Action::confirm)); // Brass Meridian
    send(*design, press(Action::menu));
    EXPECT_TRUE(says(*design, "2 titles ticked")) << screen(*design);
    EXPECT_EQ(menu_text(*design).find("Delete…"), std::string::npos) << menu_text(*design);
}

// Ticked with games that are here, the ones that are not stay: that is said
// before, and nothing fails. The delete takes the titles the question named
// and no other, also when a game's file arrives while it is open.
TEST_F(LibraryMenus, TickedGamesWithNoFileHereStay)
{
    only_on_the_server("Brass Meridian");
    const std::string amber = game("Amber Vault").path;
    const std::string brass = game("Brass Meridian").path;
    auto design = show();
    to_emulators(*design);
    choose(*design, "Select several…"); // Amber Vault
    next_system(*design);
    send(*design, press(Action::confirm)); // Brass Meridian
    send(*design, press(Action::menu));
    pick(*design, "Delete…");
    EXPECT_TRUE(says(*design, "Delete 1 title?")) << screen(*design);
    EXPECT_TRUE(says(*design, "1 ticked title is not on this console.")) << screen(*design);
    EXPECT_FALSE(shows(*design, "1 ticked title is not deleted here")) << screen(*design);
    EXPECT_TRUE(says(*design, "Amber Vault")) << screen(*design);
    put(brass, "fetched meanwhile");
    hold_delete(*design);
    EXPECT_TRUE(heard(Cue::erase));
    EXPECT_TRUE(says(*design, "1 file deleted")) << screen(*design); // and none that failed
    EXPECT_FALSE(there(amber));
    EXPECT_TRUE(there(brass));
    EXPECT_EQ(on_bar(*design, "Emulators"), 4);
}

// An archive fetched from the server, with games of it in RetroArch's
// playlists: one file, erased once. Its games leave their shelves, and the
// server's entry for the archive stays.
TEST_F(LibraryMenus, AnArchiveTheServerHasIsErasedOnce)
{
    const std::string archive = in_one_archive({"Amber Vault", "Brass Meridian"});
    game("Ember Run").remote = "http://nas:8080/api/roms/9/content/Set.zip";
    auto design = show();
    to_emulators(*design);
    choose(*design, "Select several…"); // Amber Vault
    next_system(*design);
    send(*design, press(Action::confirm)); // Brass Meridian
    for (int i = 0; i < 3; ++i)
        next_system(*design);
    send(*design, press(Action::confirm)); // Ember Run
    send(*design, press(Action::menu));
    EXPECT_TRUE(says(*design, "3 titles ticked")) << screen(*design);
    pick(*design, "Delete…");
    EXPECT_TRUE(says(*design, "Amber Vault, Brass Meridian, Ember Run")) << screen(*design);
    hold_delete(*design);
    EXPECT_TRUE(heard(Cue::erase));
    EXPECT_TRUE(says(*design, "1 file deleted")) << screen(*design); // and none that failed
    EXPECT_FALSE(there(archive));
    EXPECT_EQ(on_row(*design, "GBA"), -1);
    EXPECT_EQ(on_row(*design, "SNES"), -1);
    EXPECT_EQ(on_row(*design, "GENESIS"), 1);
    EXPECT_EQ(on_bar(*design, "Emulators"), 3);
}

} // namespace
