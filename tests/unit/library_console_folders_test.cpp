// ORION Media Center - Tests: games in the library that are folders or several files.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "console_scenes.hpp"

#include "library/library.hpp"
#include "orion/prefs.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <string>
#include <vector>

#include <sys/stat.h>
#include <unistd.h>

namespace
{

using hui::Action;
using hui::Direction;
using hui::audio::Cue;

// Every game of these tests is in the scenes' own folder (dir_), and so is
// all that is deleted.
class ConsoleFolders : public hui::testing::ConsoleScenes
{
  protected:
    void TearDown() override
    {
        for (const std::string &folder : closed_)
            ::chmod(folder.c_str(), 0755);
        ConsoleScenes::TearDown();
    }
    // The game as a scan lists one that is a folder: by the file that starts
    // it. Returns the folder, with six thousand bytes in it.
    std::string in_a_folder(const char *name, const std::string &folder)
    {
        const std::string at = dir_ + "/" + folder;
        write(at + "/PS3_DISC.SFB", std::string(500, 'x'));
        write(at + "/PS3_GAME/PARAM.SFO", std::string(500, 'x'));
        write(at + "/PS3_GAME/USRDIR/EBOOT.BIN", std::string(3000, 'x'));
        write(at + "/PS3_GAME/USRDIR/media/one.bin", std::string(2000, 'x'));
        game(name).path = game(name).rom = start(at);
        return at;
    }
    static std::string start(const std::string &folder)
    {
        return folder + "/PS3_GAME/PARAM.SFO";
    }
    static bool there(const std::string &path)
    {
        return std::filesystem::exists(path);
    }
    // Nothing in this folder can be erased, until the test's end.
    void close(const std::string &folder)
    {
        ASSERT_EQ(::chmod(folder.c_str(), 0555), 0);
        closed_.push_back(folder);
    }
    // The names under the tab bar, from the top.
    std::vector<std::string> listed(const hui::app::Concept &design,
                                    const std::vector<std::string> &names)
    {
        std::vector<Placed> rows;
        for (const Placed &text : placed(design))
        {
            if (text.y > 250.0f && std::find(names.begin(), names.end(), text.text) != names.end())
                rows.push_back(text);
        }
        std::stable_sort(rows.begin(), rows.end(),
                         [](const Placed &a, const Placed &b) { return a.y < b.y; });
        std::vector<std::string> order;
        for (const Placed &row : rows)
            order.push_back(row.text);
        return order;
    }
    // The page the title in focus has under Details….
    void open_details(hui::app::Concept &design)
    {
        choose(design, "Details…");
        send(design, idle(), 0.5f);
    }

    std::vector<std::string> closed_;
};

// A game that is a folder goes with all that is in it, and the question names
// the folder. Only the file that starts it was erased: the game left the
// library, and its gigabytes stayed where nothing listed them.
TEST_F(ConsoleFolders, AGameThatIsAFolderIsDeletedWhole)
{
    const std::string reef = in_a_folder("Amber Vault", "ps3/Reef");
    const std::string vale = in_a_folder("Cinder Atlas", "ps3/Reef 2");
    auto design = show();
    to_emulators(*design);
    choose(*design, "Remove…");
    pick(*design, "Delete the game's folder…");
    EXPECT_TRUE(says(*design, "Delete Amber Vault?")) << screen(*design);
    EXPECT_TRUE(says(*design, "Its folder is erased for good, with everything in it:"))
        << screen(*design);
    EXPECT_TRUE(shows_path(*design, "", reef)) << screen(*design);
    // Cancel, where the question opens, erases nothing.
    send(*design, press(Action::confirm));
    send(*design, idle(), 1.0f);
    EXPECT_TRUE(there(reef + "/PS3_GAME/USRDIR/media/one.bin"));
    EXPECT_EQ(on_bar(*design, "Emulators"), 5);

    choose(*design, "Remove…");
    pick(*design, "Delete the game's folder…");
    hold_delete(*design);
    EXPECT_EQ(on_bar(*design, "Emulators"), 4) << screen(*design); // at once
    ASSERT_TRUE(until(*design, [&]() { return says(*design, "Deleted Amber Vault"); }))
        << screen(*design);
    EXPECT_TRUE(heard(Cue::erase));
    EXPECT_FALSE(there(reef));
    EXPECT_TRUE(there(vale + "/PS3_GAME/USRDIR/media/one.bin"));
    EXPECT_EQ(on_bar(*design, "Emulators"), 4);
    // Nothing is left for the next start to tell of.
    send(*design, idle());
    EXPECT_FALSE(there(dir_ + "/unfinished.txt"));
    // The library changes, and does not bring it back.
    ++library_.generation;
    send(*design, idle());
    EXPECT_EQ(on_bar(*design, "Emulators"), 4);
}

// Where part of it cannot be erased the game is on its tabs again, with what
// could not go and why, and can be deleted once more.
TEST_F(ConsoleFolders, AGameWhoseFolderCannotGoIsListedAgain)
{
    if (::geteuid() == 0)
        GTEST_SKIP() << "nothing is closed to root";
    const std::string reef = in_a_folder("Amber Vault", "ps3/Reef");
    const std::string media = reef + "/PS3_GAME/USRDIR/media";
    close(media);
    auto design = show();
    to_emulators(*design);
    choose(*design, "Remove…");
    pick(*design, "Delete the game's folder…");
    hold_delete(*design);
    ASSERT_TRUE(until(*design, [&]() { return mentions(*design, "Could not delete"); }))
        << screen(*design);
    EXPECT_TRUE(heard(Cue::error));
    EXPECT_FALSE(heard(Cue::erase));
    EXPECT_TRUE(shows_path(*design, "Could not delete ", media + "/one.bin")) << screen(*design);
    EXPECT_EQ(on_bar(*design, "Emulators"), 5);
    EXPECT_TRUE(there(start(reef)));
    ASSERT_EQ(::chmod(media.c_str(), 0755), 0);
    // Its system went with it, being its only game, and is back as well.
    EXPECT_EQ(on_row(*design, "GBA"), 1);
    send(*design, press(Action::jump_prev));
    ASSERT_TRUE(says(*design, "Amber Vault")) << screen(*design);
    choose(*design, "Remove…");
    pick(*design, "Delete the game's folder…");
    hold_delete(*design);
    ASSERT_TRUE(until(*design, [&]() { return says(*design, "Deleted Amber Vault"); }))
        << screen(*design);
    EXPECT_FALSE(there(reef));
    EXPECT_EQ(on_bar(*design, "Emulators"), 4);
}

// A folder that holds more than the game is left alone, before anything is
// asked: with it would go what the player did not think of.
TEST_F(ConsoleFolders, AFolderThatIsNotTheGamesAloneStays)
{
    const std::string reef = in_a_folder("Amber Vault", "ps3/Reef");
    const std::string kiln = reef + "/more/Kiln.iso";
    write(kiln, "game");
    game("Cinder Atlas").path = game("Cinder Atlas").rom = kiln;
    auto design = show();
    to_emulators(*design);
    choose(*design, "Remove…");
    listen();
    pick(*design, "Delete the game's folder…");
    EXPECT_TRUE(heard(Cue::error));
    EXPECT_TRUE(says(*design, "Could not delete Amber Vault (its folder is not this game's alone)"))
        << screen(*design);
    EXPECT_FALSE(mentions(*design, "Delete Amber Vault?")) << screen(*design);
    send(*design, idle(), 1.0f);
    EXPECT_TRUE(there(start(reef)));
    EXPECT_TRUE(there(kiln));
    EXPECT_EQ(on_bar(*design, "Emulators"), 5);
}

// Ticked with others, folders go as files do; the note counts each kind.
TEST_F(ConsoleFolders, TickedGamesThatAreFoldersGoWhole)
{
    const std::string reef = in_a_folder("Amber Vault", "ps3/Reef");
    const std::string vale = in_a_folder("Cinder Atlas", "ps3/Vale");
    const std::string brass = game("Brass Meridian").path;
    auto design = show();
    to_emulators(*design);
    choose(*design, "Select several…"); // ticks Amber Vault
    for (int i = 0; i < 2; ++i)
    {
        next_system(*design);
        send(*design, press(Action::confirm));
    }
    send(*design, press(Action::menu));
    pick(*design, "Delete…");
    EXPECT_TRUE(says(*design, "Delete 3 titles?")) << screen(*design);
    EXPECT_TRUE(says(*design, "2 games are folders: everything in them is erased."))
        << screen(*design);
    hold_delete(*design);
    EXPECT_TRUE(shows(*design, "1 file deleted   ·   2 game folders to delete")) << screen(*design);
    EXPECT_FALSE(there(brass));
    EXPECT_EQ(on_bar(*design, "Emulators"), 2);
    ASSERT_TRUE(until(*design, [&]() { return says(*design, "Deleted Cinder Atlas"); }))
        << screen(*design);
    EXPECT_FALSE(there(reef));
    EXPECT_FALSE(there(vale));
    EXPECT_EQ(on_bar(*design, "Emulators"), 2);
}

// While its files go one by one the game stays away, though what starts it is
// there to the last; and ORION keeps what it is doing for its next start.
// (A folder is gone soon: it is watched again until one was seen on its way.)
TEST_F(ConsoleFolders, AFolderOnItsWayIsKnownToGo)
{
    bool kept = false;
    for (int tries = 0; tries < 10 && !kept; ++tries)
    {
        const std::string reef = in_a_folder("Amber Vault", "ps3/Reef");
        for (int i = 0; i < 1500; ++i)
            write(reef + "/PS3_GAME/USRDIR/media/" + std::to_string(i), "x");
        auto design = show();
        to_emulators(*design);
        choose(*design, "Remove…");
        pick(*design, "Delete the game's folder…");
        send(*design, nav(Direction::right));
        hui::InputFrame held = idle();
        held.held = hui::action_bit(Action::confirm);
        send(*design, press(Action::confirm), 0.0f);
        for (int frame = 0; frame < 200 && on_bar(*design, "Emulators") == 5; ++frame)
            send(*design, held, 0.0f);
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(20);
        while (there(start(reef)) && std::chrono::steady_clock::now() < end)
        {
            ++library_.generation;
            send(*design, idle(), 0.0f);
            EXPECT_EQ(on_bar(*design, "Emulators"), 4);
            kept = kept || read("unfinished.txt") == "delete\tAmber Vault\n";
        }
        ASSERT_TRUE(until(*design, [&]() { return says(*design, "Deleted Amber Vault"); }))
            << screen(*design);
        EXPECT_EQ(on_bar(*design, "Emulators"), 4);
    }
    EXPECT_TRUE(kept);
}

// Details tells of the folder and not of the file that starts the game.
TEST_F(ConsoleFolders, DetailsTellsOfTheFolder)
{
    const std::string reef = in_a_folder("Amber Vault", "ps3/Reef");
    auto design = show();
    to_emulators(*design);
    // Nothing of that file under the covers either, neither kind nor size.
    EXPECT_FALSE(mentions(*design, "SFO")) << screen(*design);
    EXPECT_FALSE(mentions(*design, " KB")) << screen(*design);
    open_details(*design);
    EXPECT_TRUE(says(*design, "Folder")) << screen(*design);
    EXPECT_FALSE(mentions(*design, "PARAM.SFO")) << screen(*design);
    EXPECT_TRUE(shows_path(*design, "", reef)) << screen(*design);
    EXPECT_TRUE(until(*design, [&]() { return says(*design, "6 KB"); })) << screen(*design);
}

// A disc in several files is as large as they are, not as its sheet, and
// takes that place in a list by size once ORION has read the sheet. A folder
// is of no known size: last either way, and not as small as its file.
TEST_F(ConsoleFolders, ADiscInSeveralFilesIsAsLargeAsTheyAre)
{
    in_a_folder("Amber Vault", "ps3/Reef");
    write(game("Brass Meridian").path, std::string(9000, 'x'));
    const std::string cue = dir_ + "/psx/Moss.cue";
    write(cue, "FILE \"Moss (Track 1).bin\" BINARY\nFILE \"Moss (Track 2).bin\" BINARY\n");
    write(dir_ + "/psx/Moss (Track 1).bin", std::string(15000, 'x'));
    write(dir_ + "/psx/Moss (Track 2).bin", std::string(4000, 'x'));
    game("Cinder Atlas").path = game("Cinder Atlas").rom = cue;
    write(game("Dusk Harbour").path, std::string(30000, 'x'));
    write(game("Ember Run").path, std::string(2000, 'x'));
    const std::vector<std::string> up = {"Ember Run", "Brass Meridian", "Cinder Atlas",
                                         "Dusk Harbour", "Amber Vault"};
    std::vector<std::string> ids;
    for (const std::string &name : up)
        ids.push_back(game(name.c_str()).id);
    ASSERT_TRUE(hui::library::save_favourites(dir_, ids));
    for (const bool largest : {true, false})
    {
        std::vector<std::string> order = up;
        if (largest)
            std::reverse(order.begin(), order.end() - 1);
        hui::orion::LibraryPrefs prefs = in_view("list");
        prefs.sort = largest ? "largest" : "smallest";
        auto design = show(prefs);
        for (int i = 0; i < 4; ++i) // All, Games, Homebrew, Media, Favourites
            send(*design, press(Action::page_next));
        EXPECT_TRUE(until(*design, [&]() { return listed(*design, up) == order; }))
            << screen(*design);
        // The line under the list has its size, too.
        for (int i = 0; i < 6 && !mentions(*design, "BIN/CUE"); ++i)
            send(*design, nav(Direction::down));
        EXPECT_TRUE(mentions(*design, "   19 KB")) << screen(*design);
    }
}

} // namespace
