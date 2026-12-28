// ORION Media Center - Tests: Settings in the library, each row used as a player uses it.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/i18n.hpp"
#include "core/save_file.hpp"
#include "fake_ftp.hpp"
#include "library_scenes.hpp"
#include "orion/console_share.hpp"
#include "orion/picture_wishes.hpp"
#include "orion/prefs.hpp"
#include "orion/romm.hpp"
#include "orion/shares.hpp"
#include "orion/steamgriddb.hpp"
#include "reading.hpp"
#include "ui/components/component.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

namespace
{

using hui::Action;
using hui::Direction;
using hui::audio::Cue;

class LibrarySettings : public hui::testing::LibraryScenes
{
  protected:
    void SetUp() override
    {
        LibraryScenes::SetUp();
        // ORION's own themes and languages, as the app has them beside it.
        library_.themes_dir = std::string(HUI_SOURCE_DIR) + "/assets/themes";
    }
    void TearDown() override
    {
        hui::i18n::use(nullptr); // a language a test chose was its design's
        LibraryScenes::TearDown();
    }
    std::string key(const char *service) const
    {
        return hui::orion::read_service_key(dir_, service);
    }
    static bool there(const std::string &path)
    {
        return std::filesystem::exists(path);
    }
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
};

// The Library section's switches and choices are kept the moment they change.
TEST_F(LibrarySettings, TheLibrarysSwitchesAreKeptAsTheyChange)
{
    auto design = show();
    press_setting(*design, "Only your tabs and your games");
    EXPECT_TRUE(played(Cue::toggle));
    EXPECT_TRUE(saved().full_screen);
    send(*design, press(Action::confirm));
    EXPECT_FALSE(saved().full_screen);
    press_setting(*design, "Cases view puts each cover");
    EXPECT_FALSE(saved().case_pictures);
    press_setting(*design, "Cases view shows each case with its depth");
    EXPECT_FALSE(saved().cases_3d);
    press_setting(*design, "Starting a game opens its case");
    EXPECT_FALSE(saved().launch_animation);
    press_setting(*design, "ORION starts on the tab you left it on");
    EXPECT_FALSE(saved().reopen_last_tab);
    press_setting(*design, "A row of what you played last");
    EXPECT_FALSE(saved().continue_row);
    press_setting(*design, "A title moved to your own tab leaves");
    EXPECT_FALSE(saved().moved_leave_shelf);
    // Cross again switches one back on.
    send(*design, press(Action::confirm));
    EXPECT_TRUE(saved().moved_leave_shelf);

    next_setting(*design, "Grid of covers, big cases");
    EXPECT_EQ(saved().view, "cases");
    send(*design, nav(Direction::left));
    EXPECT_EQ(saved().view, "grid");
    next_setting(*design, "The order of the covers, on every tab");
    EXPECT_NE(saved().sort, "name");
}

// Emulators, System and About: more switches of the same kind, and the
// rows that open something else.
// Some sections end in facts, a folder or a log, that the focus cannot be
// on: down goes on to them, and up comes back.
TEST_F(LibrarySettings, TheFactsASectionEndsWithAreSeen)
{
    ASSERT_TRUE(hui::orion::write_service_key(dir_, hui::orion::kRommUrl, "http://nas").empty());
    ASSERT_TRUE(hui::orion::write_service_key(dir_, hui::orion::kRommToken, "tok").empty());
    auto design = show({});
    std::vector<std::string> ends = {"Downloaded games", "Your music", "Settings and play records",
                                     "Update log"};
    send(*design, press(Action::r3));
    send(*design, nav(Direction::right), 0.0f);
    for (int section = 0; section < 14; ++section)
    {
        for (int row = 0; row < 80; ++row)
        {
            send(*design, nav(Direction::down), 0.0f);
            if (!played(Cue::focus))
                break;
        }
        send(*design, idle(), 0.8f);
        said(*design);
        for (const hui::testing::Reading &one :
             hui::testing::FrameReader(frame_, hui::gfx::Color::rgb(0x02040b)).read())
        {
            const bool whole = one.ink.a > 0.9f && one.box.y > one.clip.y &&
                               one.box.y + one.box.h < one.clip.y + one.clip.h;
            if (whole)
                std::erase(ends, one.text);
        }
        send(*design, press(Action::page_next), 0.0f);
        if (played(Cue::error))
            break; // that was the last section
    }
    EXPECT_TRUE(ends.empty()) << ends.front();
}

// A game joins the library while its systems are listed in Settings: the row
// in focus stays the one of its system, and Cross answers for that one. The
// rows stood as they were, each by its place in a list that had changed.
TEST_F(LibrarySettings, ASystemThatJoinsLeavesTheCursorOnItsRow)
{
    auto design = show({});
    to_setting(*design, "Nintendo - Super Nintendo Entertainment System: on shows its tab");
    hui::library::System joined;
    joined.name = "Atari - 2600";
    joined.short_name = "2600";
    joined.games = 1;
    library_.emulator.systems.insert(library_.emulator.systems.begin(), joined);
    ++library_.generation;
    send(*design, idle());
    EXPECT_TRUE(says(*design, "2600  (1 game)")) << screen(*design);
    send(*design, press(Action::confirm));
    EXPECT_FALSE(saved().system_enabled("Nintendo - Super Nintendo Entertainment System"));
    EXPECT_TRUE(saved().system_enabled("Nintendo - Game Boy Advance"));
    EXPECT_TRUE(saved().system_enabled("Atari - 2600"));
}

TEST_F(LibrarySettings, TheOtherSwitchesAreKeptToo)
{
    auto design = show();
    press_setting(*design, "A game more than one emulator plays asks");
    EXPECT_FALSE(saved().ask_player);
    press_setting(*design, "Close a game from the PS button menu");
    EXPECT_FALSE(saved().return_on_close);
    press_setting(*design, "When the console wakes on the home screen");
    EXPECT_TRUE(saved().reopen_after_rest);
    press_setting(*design, "ORION opens on its own after each jailbreak");
    EXPECT_TRUE(saved().autostart);
    press_setting(*design, "Each time ORION opens, it asks GitHub");
    EXPECT_FALSE(saved().check_updates);
    press_setting(*design, "A newer ORION is made ready in the background");
    EXPECT_FALSE(saved().auto_update);
    press_setting(*design, "One Emulators tab, with a row for each system");
    EXPECT_FALSE(saved().group_systems);
    press_setting(*design, "When ORION starts, new games get covers");
    EXPECT_FALSE(saved().auto_art);
    press_setting(*design, "3D cases get their real back and spine");
    EXPECT_FALSE(saved().case_backs);
    next_setting(*design, "Square suits tabs with square icons");
    EXPECT_TRUE(saved().square_covers);
    press_setting(*design, "A focused game plays its own music");
    EXPECT_FALSE(saved().title_music);

    // Every version of a game changes what a scan lists: it asks for one.
    context_.rescan_requested = false;
    press_setting(*design, "Bad dumps, hacks, translations");
    EXPECT_TRUE(saved().every_version);
    EXPECT_TRUE(context_.rescan_requested);
    // A system switched off takes its tab away.
    press_setting(*design, "Nintendo - Game Boy Advance: on shows its tab");
    EXPECT_FALSE(saved().system_enabled("Nintendo - Game Boy Advance"));
}

// The volumes are the app's to apply and keep: it is told they changed.
// Next song is told the same way.
TEST_F(LibrarySettings, SoundIsHandedToTheApp)
{
    auto design = show();
    const int before = settings_.sfx_volume;
    to_setting(*design, "Launching, saving, refusing");
    send(*design, nav(before >= 10 ? Direction::left : Direction::right));
    EXPECT_NE(settings_.sfx_volume, before);
    EXPECT_TRUE(std::exchange(context_.settings_changed, false));
    const int music = settings_.music_volume;
    to_setting(*design, "The songs behind ORION");
    send(*design, nav(music >= 10 ? Direction::left : Direction::right));
    EXPECT_NE(settings_.music_volume, music);
    EXPECT_TRUE(context_.settings_changed);

    EXPECT_FALSE(context_.skip_song);
    press_setting(*design, "Your own songs join when ORION starts");
    EXPECT_TRUE(played(Cue::select));
    EXPECT_TRUE(context_.skip_song);
}

// A language chosen is spoken at once, by Settings and by the library
// under them, and kept.
TEST_F(LibrarySettings, ALanguageChosenIsSpokenAtOnce)
{
    auto design = show();
    to_setting(*design, "Automatic follows the console's language");
    ASSERT_EQ(hui::i18n::current(), nullptr);
    // Automatic, then English by name, then the languages ORION ships.
    send(*design, nav(Direction::right));
    EXPECT_TRUE(played(Cue::select));
    EXPECT_EQ(saved().language, "en");
    EXPECT_EQ(hui::i18n::current(), nullptr);
    send(*design, nav(Direction::right));
    EXPECT_FALSE(saved().language.empty());
    EXPECT_NE(saved().language, "en");
    ASSERT_NE(hui::i18n::current(), nullptr);
    // The rail and the row itself are in it now.
    EXPECT_NE(hui::i18n::tr("Appearance"), "Appearance");
    EXPECT_TRUE(says(*design, hui::i18n::tr("Appearance"))); // on the rail of sections
    EXPECT_TRUE(shows(*design, hui::i18n::tr("Automatic follows the console's language")));
    // Back to Automatic: English on this PC.
    send(*design, nav(Direction::left));
    send(*design, nav(Direction::left));
    EXPECT_EQ(saved().language, "");
    EXPECT_EQ(hui::i18n::current(), nullptr);
    EXPECT_TRUE(in_settings(*design));
}

// What's new opens this version's notes over the library; a build with no
// notes says so and stays in Settings.
TEST_F(LibrarySettings, WhatsNewShowsTheNotesTheVersionShips)
{
    const std::filesystem::path was = std::filesystem::current_path();
    // The notes are beside the app: assets/whats-new.txt from where it runs.
    std::filesystem::current_path(HUI_SOURCE_DIR);
    auto design = show();
    press_setting(*design, "What changed in this version");
    EXPECT_TRUE(shows(*design, "What's new in ORION "));
    EXPECT_FALSE(in_settings(*design)); // Settings made way
    send(*design, press(Action::back));
    send(*design, idle(), 1.0f);
    EXPECT_FALSE(shows(*design, "What's new in ORION "));

    std::filesystem::current_path(dir_);
    press_setting(*design, "What changed in this version");
    EXPECT_TRUE(played(Cue::error));
    EXPECT_TRUE(says(*design, "This version has no notes"));
    EXPECT_TRUE(in_settings(*design));
    std::filesystem::current_path(was);
}

// Run setup again closes Settings for the first-run steps; Check now, on a
// PC, says where updates are checked.
TEST_F(LibrarySettings, TheSetupAndTheUpdateCheckStartFromSettings)
{
    auto design = show();
    press_setting(*design, "ORION (no version): checking works on the console only");
    EXPECT_TRUE(played(Cue::select));
    EXPECT_TRUE(shows(*design, "ORION (no version): checking works on the console only"));

    press_setting(*design, "The first-run steps: look, emulators");
    EXPECT_FALSE(in_settings(*design));
    expect_drawable(*design);
    hui::orion::LibraryPrefs prefs = saved();
    EXPECT_FALSE(prefs.setup_done);
}

// Right goes from the list of sections to the rows beside it. Held a little
// longer than a tap, it went on in there and changed the first setting.
TEST_F(LibrarySettings, RightHeldIntoTheRowsChangesNothing)
{
    auto design = show();
    const std::string prefs = read("library.json");
    send(*design, press(Action::r3));
    hui::InputFrame held = nav(Direction::right);
    held.nav_repeat = true;
    int sections = 0;
    for (; sections < 20; ++sections)
    {
        send(*design, nav(Direction::right), 1.0f); // the page has come to rest
        const std::string was = screen(*design);
        for (int i = 0; i < 4; ++i)
            send(*design, held, 0.11f);
        EXPECT_EQ(screen(*design), was);
        send(*design, press(Action::back)); // to the list again
        send(*design, nav(Direction::down));
        if (!played(Cue::focus))
            break; // the last section
    }
    EXPECT_GT(sections, 5);
    send(*design, press(Action::back)); // which saves what was changed
    EXPECT_FALSE(in_settings(*design));
    EXPECT_EQ(read("library.json"), prefs);
}

// Left goes out a level where a row has no use for it. Held, it went on
// through every level there was.
TEST_F(LibrarySettings, LeftHeldGoesOutOneLevel)
{
    hui::orion::LibraryPrefs prefs;
    prefs.add_label("mine", 0xffc94a, 0x08101c);
    auto design = show(prefs);
    press_setting(*design, "Your label: its text and colours");
    EXPECT_TRUE(shows(*design, "What the label says")) << screen(*design);
    send(*design, nav(Direction::left)); // to the labels
    EXPECT_TRUE(played(Cue::back));
    hui::InputFrame held = nav(Direction::left);
    held.nav_repeat = true;
    for (int i = 0; i < 4; ++i)
    {
        send(*design, held);
        EXPECT_TRUE(feedback_.cues.empty());
    }
    send(*design, nav(Direction::left)); // to the sections
    EXPECT_TRUE(played(Cue::back));
}

// The key SteamGridDB gives a player is typed here, kept in keys.txt and
// taken away by typing nothing; Circle leaves it as it was.
TEST_F(LibrarySettings, TheSteamGridDbKeyIsTypedAndTakenAway)
{
    auto design = show();
    press_setting(*design, "Free at steamgriddb.com");
    EXPECT_TRUE(played(Cue::modal_open));
    type(*design, "k3y");
    done(*design);
    EXPECT_TRUE(played(Cue::saved));
    EXPECT_TRUE(says(*design, "SteamGridDB key saved")) << screen(*design);
    EXPECT_EQ(key(hui::orion::kSteamGridDb), "k3y");
    // The row is in focus still, and the keyboard opens on the key.
    send(*design, press(Action::confirm));
    erase(*design, 3);
    done(*design);
    EXPECT_TRUE(says(*design, "SteamGridDB key removed")) << screen(*design);
    EXPECT_EQ(key(hui::orion::kSteamGridDb), "");
    send(*design, press(Action::confirm));
    type(*design, "zz");
    send(*design, press(Action::back));
    EXPECT_EQ(key(hui::orion::kSteamGridDb), "");
}

// RomM is set up in order: the server, then the pairing, then its games.
// Each step taken early says which one comes first, and what asks RomM
// itself is the console's to do.
TEST_F(LibrarySettings, RommIsSetUpInOrderAndAskedOnTheConsole)
{
    auto design = show();
    press_setting(*design, "In RomM: your profile, Client tokens");
    type(*design, "123");
    done(*design);
    EXPECT_TRUE(played(Cue::error));
    EXPECT_TRUE(says(*design, "Set the RomM server first")) << screen(*design);
    send(*design, idle(), 5.5f);
    press_setting(*design, "Asks RomM which games it has");
    EXPECT_TRUE(played(Cue::error));
    EXPECT_TRUE(says(*design, "Set the RomM server first")) << screen(*design);

    // An address with a space in it is none.
    press_setting(*design, "Its address with the port");
    type(*design, "no good");
    done(*design);
    EXPECT_TRUE(says(*design, "no good is not an address RomM can be reached at"))
        << screen(*design);
    EXPECT_EQ(key(hui::orion::kRommUrl), "");
    // A name on the home network is asked over plain http.
    send(*design, press(Action::confirm));
    type(*design, "nas:8080");
    done(*design);
    EXPECT_TRUE(played(Cue::saved));
    EXPECT_TRUE(says(*design, "RomM server: http://nas:8080. Now pair with it")) << screen(*design);
    EXPECT_EQ(key(hui::orion::kRommUrl), "http://nas:8080");

    press_setting(*design, "In RomM: your profile, Client tokens");
    type(*design, "123");
    done(*design);
    EXPECT_TRUE(says(*design, "Pairing is done on the console")) << screen(*design);
    press_setting(*design, "Asks RomM which games it has");
    EXPECT_TRUE(says(*design, "Pair with RomM first")) << screen(*design);
    // Paired, as the console leaves it: the games are read there.
    ASSERT_TRUE(hui::orion::write_service_key(dir_, hui::orion::kRommToken, "token").empty());
    send(*design, press(Action::confirm));
    EXPECT_TRUE(says(*design, "RomM is synced on the console")) << screen(*design);

    // The address typed away: the server goes, and its token with it.
    press_setting(*design, "Its address with the port");
    erase(*design, 15); // http://nas:8080
    done(*design);
    EXPECT_TRUE(says(*design, "RomM server removed")) << screen(*design);
    EXPECT_EQ(key(hui::orion::kRommUrl), "");
    EXPECT_EQ(key(hui::orion::kRommToken), "");
}

// Browse RomM games lists what the last sync read, a tab per system. Cross
// ticks, Square hands the ticked games over, Options looks for a name.
TEST_F(LibrarySettings, RommsGamesAreTickedToDownload)
{
    ASSERT_TRUE(
        hui::orion::write_service_key(dir_, hui::orion::kRommUrl, "http://nas:8080").empty());
    std::vector<hui::orion::RommGame> games(2);
    const char *names[] = {"Moss Engine", "Quiet Orbit"};
    for (std::size_t i = 0; i < games.size(); ++i)
    {
        games[i].id = static_cast<long long>(i + 1);
        games[i].platform_id = 1;
        games[i].fs_slug = "gba";
        games[i].name = names[i];
        games[i].fs_name = std::string(names[i]) + ".gba";
        games[i].size = 4u << 20;
    }
    put(dir_ + "/romm-games.tsv", hui::orion::romm_catalogue_text(games));
    auto design = show();
    press_setting(*design, "A tab per system: tick the games");
    EXPECT_FALSE(in_settings(*design));      // Settings made way
    send(*design, press(Action::jump_next)); // past Saves, to GBA
    EXPECT_TRUE(says(*design, "Moss Engine")) << screen(*design);
    EXPECT_TRUE(says(*design, "Quiet Orbit")) << screen(*design);

    send(*design, press(Action::confirm)); // ticks the first
    send(*design, press(Action::west));
    EXPECT_TRUE(played(Cue::select));
    EXPECT_TRUE(says(*design, "Downloading 1 game from RomM")) << screen(*design);

    send(*design, press(Action::menu));
    EXPECT_TRUE(played(Cue::modal_open));
    type(*design, "quiet");
    done(*design);
    EXPECT_TRUE(says(*design, "Quiet Orbit")) << screen(*design);
    EXPECT_FALSE(says(*design, "Moss Engine")) << screen(*design);
    send(*design, press(Action::back));
    send(*design, idle(), 1.0f);
    EXPECT_FALSE(says(*design, "Quiet Orbit")) << screen(*design);
    expect_drawable(*design);
}

// A network drive is its address, a user and a password, tried before it
// is kept; the PC preview reaches none, so none is kept.
TEST_F(LibrarySettings, ANetworkDriveIsTriedBeforeItIsKept)
{
    auto design = show();
    press_setting(*design, "A Windows share or a NAS (SMB)");
    EXPECT_TRUE(played(Cue::modal_open));
    type(*design, "nas");
    done(*design);
    EXPECT_TRUE(played(Cue::error));
    EXPECT_TRUE(says(*design, "That is not a share's address: \\\\server\\share"))
        << screen(*design);

    send(*design, press(Action::confirm));
    type(*design, "nas/games");
    done(*design); // on to who signs in
    type(*design, "kit");
    done(*design); // and with what
    type(*design, "pw");
    send(*design, press(Action::menu), 0.0f); // Done, and a look before the answer comes
    EXPECT_TRUE(says(*design, "Checking \\\\nas\\games…")) << screen(*design);
    EXPECT_TRUE(wait_for(*design, "Could not open \\\\nas\\games: the PC preview has no network"))
        << screen(*design);
    EXPECT_TRUE(hui::orion::load_shares(dir_).empty());

    // Looking for drives: a PC with no network says so at once; with one it
    // looks, and the PC preview finds none.
    send(*design, idle(), 5.5f);
    to_setting(*design, "The PCs and NAS drives sharing folders here");
    send(*design, press(Action::confirm), 0.0f);
    if (!says(*design, "The console is not on a network"))
    {
        // Whole: a title's menu would be too narrow for it.
        EXPECT_EQ(menu_text(*design), "Looking for drives on your network…");
        EXPECT_TRUE(wait_for(*design, "No drive answered on this network")) << screen(*design);
    }
}

// A drive that is kept has a page of its own: games are installed from it
// there, and it is removed there, which asks for the library to be read
// again.
TEST_F(LibrarySettings, AKeptNetworkDriveIsLookedOnAndRemoved)
{
    std::vector<hui::orion::Share> shares;
    hui::orion::Share share;
    share.server = "nas";
    share.share = "games";
    share.user = "kit";
    const std::string id = hui::orion::add_share(shares, share).id;
    ASSERT_TRUE(hui::orion::save_shares(dir_, shares));
    ASSERT_TRUE(
        hui::orion::write_service_key(dir_, hui::orion::share_password_key(id), "pw").empty());
    auto design = show();

    // Looking for games on the drives is the console's.
    press_setting(*design, "Folders named for their systems");
    EXPECT_TRUE(played(Cue::error));
    // The drive's row is the next one; Cross opens its page.
    send(*design, nav(Direction::down));
    send(*design, press(Action::confirm));
    EXPECT_TRUE(says(*design, "Install from this drive…")) << screen(*design);

    to_setting(*design, "PS5 games (folders, .ffpkg");
    send(*design, press(Action::confirm), 0.0f);
    EXPECT_EQ(menu_text(*design), "Looking on the network drive…") << screen(*design);
    EXPECT_TRUE(wait_for(*design, "Network drive: the PC preview has no network"))
        << screen(*design);

    context_.rescan_requested = false;
    down_to_setting(*design, "Its games leave the library");
    send(*design, press(Action::confirm));
    agree(*design);
    EXPECT_TRUE(played(Cue::saved));
    EXPECT_TRUE(says(*design, "Network drive removed")) << screen(*design);
    EXPECT_TRUE(context_.rescan_requested);
    EXPECT_TRUE(hui::orion::load_shares(dir_).empty());
    EXPECT_EQ(key(hui::orion::share_password_key(id).c_str()), "");
}

// Sharing the console's own drives needs a password first: the switch asks
// for one, and goes back off when none is given.
TEST_F(LibrarySettings, TheConsolesDrivesAreSharedOnceThereIsAPassword)
{
    auto design = show();
    press_setting(*design, "Its storage and USB drives as network drives");
    EXPECT_TRUE(played(Cue::modal_open));
    EXPECT_TRUE(says(*design, "Choose a password: Windows asks for it, with the user name"))
        << screen(*design);
    send(*design, press(Action::back));
    EXPECT_FALSE(hui::orion::read_console_share(dir_).on);

    send(*design, press(Action::confirm));
    type(*design, "pw1");
    done(*design);
    EXPECT_TRUE(played(Cue::saved));
    EXPECT_TRUE(shows(*design, "Sharing this console's drives")) << screen(*design);
    hui::orion::ConsoleShare kept = hui::orion::read_console_share(dir_);
    EXPECT_TRUE(kept.on);
    EXPECT_EQ(kept.password, "pw1");
    EXPECT_EQ(kept.user, "ps5");

    // The user name is the next row: typed anew, kept.
    send(*design, nav(Direction::down));
    send(*design, press(Action::confirm));
    erase(*design, 3);
    type(*design, "kit");
    done(*design);
    EXPECT_EQ(hui::orion::read_console_share(dir_).user, "kit");
    // Typed away, it is ORION's again; blanks are no name.
    for (const char *typed : {"", "  "})
    {
        send(*design, press(Action::confirm));
        erase(*design, 3);
        type(*design, typed);
        done(*design);
        EXPECT_EQ(hui::orion::read_console_share(dir_).user, "ps5");
    }

    // Off again: said, and kept.
    send(*design, nav(Direction::up));
    send(*design, press(Action::confirm));
    EXPECT_TRUE(says(*design, "This console's drives are no longer shared")) << screen(*design);
    kept = hui::orion::read_console_share(dir_);
    EXPECT_FALSE(kept.on);
    EXPECT_EQ(kept.password, "pw1");
}

// Find box art now asks the internet about every game without a cover, and
// says how the run went: the PC preview reaches nothing, so it gives up
// after a few games, and the row keeps the run's numbers.
TEST_F(LibrarySettings, BoxArtIsAskedForAndTheRunIsReported)
{
    auto design = show();
    to_setting(*design, "Covers from the internet");
    send(*design, press(Action::confirm), 0.0f);
    EXPECT_TRUE(played(Cue::select));
    // The five games without a cover, and the console's titles for the
    // backs of their cases.
    EXPECT_TRUE(shows(*design, "Looking for box art for 8 games")) << screen(*design);
    EXPECT_TRUE(wait_for(*design, "Could not get box art: the PC preview has no network"))
        << screen(*design);
    send(*design, idle(), kUnfold);
    EXPECT_TRUE(shows(*design, "Last run: Found 0 of ")) << screen(*design);

    // Case backs again: the list of games none was found for is forgotten.
    put(dir_ + "/art/tried-full.txt", "rom-000000000001\n");
    send(*design, idle(), 5.5f);
    to_setting(*design, "Asks again for the games none was found for");
    send(*design, press(Action::confirm), 0.0f);
    EXPECT_FALSE(there(dir_ + "/art/tried-full.txt"));
    EXPECT_TRUE(wait_for(*design, "Could not get box art: ")) << screen(*design);
}

// Copy them again forgets the copies of the console's pictures and asks its
// FTP server for each anew; what the server has arrives in ORION's folder.
TEST_F(LibrarySettings, TheConsolesBackgroundsAreCopiedAgainOnRequest)
{
    const std::string folder = dir_ + "/backdrops";
    const std::vector<std::string> wanted = hui::orion::backdrops_wanted(library_.titles, folder);
    ASSERT_FALSE(wanted.empty());
    hui::testing::FakeFtp server;
    server.files["/user/appmeta/" + wanted[0] + "/pic0.png"] = "a background";
    server.start();
    put(dir_ + "/ftp-port.txt", std::to_string(server.port()));
    put(folder + "/OLD.png", "a copy made before");
    put(folder + "/OLD.none", "none");
    {
        auto design = show();
        press_setting(*design, "Asks the console for every missing picture once more");
        EXPECT_TRUE(played(Cue::select));
        EXPECT_TRUE(says(*design, "Copying the game backgrounds again (2 cleared)"))
            << screen(*design);
        EXPECT_FALSE(there(folder + "/OLD.png"));
        // ORION's payload is told what is wanted too.
        EXPECT_NE(read(dir_ + "/system-want.txt").find("pic0 " + wanted[0] + "\n"),
                  std::string::npos);
        for (int tries = 0; tries < 800 && !there(folder + "/" + wanted[0] + ".png"); ++tries)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            send(*design, idle(), 0.05f);
        }
        EXPECT_EQ(read(folder + "/" + wanted[0] + ".png"), "a background");
    } // the design goes first: its copier has said goodbye to the server
    server.stop();
}

// The box art folder is one of three places or a folder of the player's,
// which goes under /data or /mnt: anything else is refused, and the row
// stays where it was.
TEST_F(LibrarySettings, TheBoxArtFolderMovesOrIsRefused)
{
    auto design = show();
    next_setting(*design, "Looked in first, and where downloads go");
    EXPECT_EQ(saved().art_dir, "/mnt/usb0/ORION/art");
    EXPECT_TRUE(says(*design, "Box art folder: /mnt/usb0/ORION/art")) << screen(*design);
    send(*design, nav(Direction::right));
    EXPECT_EQ(saved().art_dir, "/mnt/ext0/ORION/art");
    // Your own folder: typed.
    send(*design, nav(Direction::right));
    EXPECT_TRUE(played(Cue::modal_open));
    erase(*design, 19);              // /mnt/ext0/ORION/art
    type(*design, "/mnt/usb1/art/"); // a slash at its end is no fault
    done(*design);
    EXPECT_EQ(saved().art_dir, "/mnt/usb1/art");
    // One step off it and back: it is there to be taken again, and a player
    // who thinks better of it stays where they were.
    send(*design, nav(Direction::left));
    EXPECT_EQ(saved().art_dir, "/mnt/ext0/ORION/art");
    send(*design, nav(Direction::right));
    EXPECT_TRUE(says(*design, "/mnt/usb1/art")) << screen(*design);
    send(*design, press(Action::back), 1.0f);
    EXPECT_EQ(saved().art_dir, "/mnt/ext0/ORION/art");
    EXPECT_FALSE(says(*design, "Your own folder")) << screen(*design);
    send(*design, nav(Direction::right));
    done(*design);
    EXPECT_EQ(saved().art_dir, "/mnt/usb1/art");
    send(*design, nav(Direction::left));
    send(*design, nav(Direction::right));
    erase(*design, 13); // /mnt/usb1/art
    type(*design, "nowhere");
    done(*design);
    EXPECT_TRUE(played(Cue::error));
    EXPECT_TRUE(
        says(*design, "A box art folder goes under /data or /mnt, like /mnt/usb0/ORION/art"))
        << screen(*design);
    EXPECT_EQ(saved().art_dir, "/mnt/ext0/ORION/art");
    send(*design, nav(Direction::left));
    send(*design, nav(Direction::left));
    EXPECT_EQ(saved().art_dir, "");
}

// A change of the look shows at once and is kept; the look can be saved as
// a theme of the player's, and ORION's own comes back on request.
TEST_F(LibrarySettings, TheLookIsChangedKeptAndRestored)
{
    const std::string theme = dir_ + "/theme.json";
    auto design = show();
    next_setting(*design, "What moves behind the glass");
    const std::string moved = read(theme);
    EXPECT_FALSE(moved.empty());
    press_setting(*design, "The sky drifts slowly; off holds it still");
    const std::string still = read(theme);
    EXPECT_NE(still, moved);
    next_setting(*design, "Built in, or a theme file of yours");
    EXPECT_NE(read(theme), still);

    press_setting(*design, "Keeps this look as a theme file");
    EXPECT_TRUE(played(Cue::modal_open));
    type(*design, "dusk");
    done(*design);
    EXPECT_TRUE(played(Cue::saved));
    EXPECT_TRUE(says(*design, "Saved the theme “dusk”")) << screen(*design);
    EXPECT_TRUE(there(dir_ + "/themes/dusk.json"));
    // No name given, or one nobody can see: it is "My theme".
    press_setting(*design, "Keeps this look as a theme file");
    type(*design, "  ");
    done(*design);
    EXPECT_TRUE(says(*design, "Saved the theme “My theme”")) << screen(*design);
    EXPECT_TRUE(there(dir_ + "/themes/my-theme.json"));
    // Another one without a name stands beside it, not in its place.
    press_setting(*design, "Keeps this look as a theme file");
    done(*design);
    EXPECT_TRUE(says(*design, "Saved the theme “My theme 2”")) << screen(*design);
    EXPECT_TRUE(there(dir_ + "/themes/my-theme.json"));
    EXPECT_TRUE(there(dir_ + "/themes/my-theme-2.json"));

    press_setting(*design, "Back to the galaxy glass ORION starts with");
    agree(*design);
    EXPECT_TRUE(played(Cue::saved));
    EXPECT_TRUE(says(*design, "The sky is back")) << screen(*design);
    // ORION's look again: the same one change gives the same look as before.
    next_setting(*design, "What moves behind the glass");
    EXPECT_EQ(read(theme), moved);
}

// Files of the player's that cannot be used are named in a file of their
// own, which goes once they were put right.
TEST_F(LibrarySettings, WhatWasSkippedIsReportedUntilItIsPutRight)
{
    put(dir_ + "/themes/broken.theme", "[palette\n");
    put(dir_ + "/lang/xx.lang", "not a line of it");
    {
        auto design = show();
        EXPECT_NE(read(dir_ + "/themes.txt").find("/themes/broken.theme: "), std::string::npos);
        EXPECT_NE(read(dir_ + "/languages.txt").find("/lang/xx.lang: "), std::string::npos);
    }
    hui::i18n::use(nullptr);
    put(dir_ + "/themes/broken.theme", "name = Broken\n");
    std::filesystem::remove(dir_ + "/lang/xx.lang");
    auto design = show();
    EXPECT_FALSE(there(dir_ + "/themes.txt"));
    EXPECT_FALSE(there(dir_ + "/languages.txt"));
}

// Background picture opens the picture browser in Settings' place: a file
// that is no picture is refused there, one that is becomes the background
// and Settings return; Use the sky gives it up.
TEST_F(LibrarySettings, ABackgroundPictureIsChosenFromSettingsAndGivenUp)
{
    const std::string art = dir_ + "/custom-art";
    std::filesystem::create_directories(art);
    std::filesystem::copy_file(std::string(HUI_SOURCE_DIR) +
                                   "/tests/fixtures/library/homebrew/PPSA90108/sce_sys/icon0.png",
                               art + "/sky.png");
    put(art + "/broken.png", "not a picture");
    auto design = show();
    press_setting(*design, "A PNG, JPEG or WebP of your own");
    EXPECT_FALSE(in_settings(*design));
    pick(*design, "Your pictures");
    pick(*design, "broken.png");
    EXPECT_TRUE(played(Cue::error));
    EXPECT_TRUE(shows(*design, "Could not read ")) << screen(*design);
    EXPECT_TRUE(context_.wallpaper_path.empty());
    pick(*design, "sky.png");
    EXPECT_TRUE(says(*design, "Your picture is the background now")) << screen(*design);
    EXPECT_EQ(context_.wallpaper_path, dir_ + "/background.png");
    EXPECT_TRUE(there(dir_ + "/background.png"));
    send(*design, idle(), 1.0f);
    EXPECT_TRUE(in_settings(*design)) << screen(*design); // Settings again

    press_setting(*design, "Your picture goes; game backgrounds still show");
    EXPECT_TRUE(played(Cue::saved));
    EXPECT_TRUE(says(*design, "The sky is back")) << screen(*design);
    EXPECT_FALSE(there(dir_ + "/background.png"));
    EXPECT_TRUE(context_.wallpaper_path.empty());

    // Circle in a folder goes up to the places, and from them to Settings.
    press_setting(*design, "A PNG, JPEG or WebP of your own");
    pick(*design, "Your pictures");
    send(*design, press(Action::back));
    EXPECT_FALSE(in_settings(*design)) << screen(*design);
    send(*design, press(Action::back));
    EXPECT_TRUE(in_settings(*design)) << screen(*design);
}

// New tab names a shelf, then asks where it goes: on the tab bar (Circle
// leaves it there) or inside a tab that holds others. A tab's page renames
// it and makes tabs inside it.
TEST_F(LibrarySettings, TabsAreMadeNamedAndPlaced)
{
    auto design = show();
    press_setting(*design, "A shelf of your own");
    EXPECT_TRUE(played(Cue::modal_open));
    type(*design, "indie");
    done(*design);
    const std::string asked = menu_text(*design);
    EXPECT_TRUE(asked.starts_with("Where does indie go? | On the tab bar | Inside Games")) << asked;
    pick(*design, "Inside Games");
    EXPECT_TRUE(played(Cue::place));
    hui::orion::LibraryPrefs prefs = saved();
    ASSERT_EQ(prefs.tabs.size(), 1u);
    EXPECT_EQ(prefs.tabs[0].name, "indie");
    EXPECT_EQ(prefs.tab_parent("tab:" + prefs.tabs[0].id), "games");

    press_setting(*design, "A shelf of your own");
    type(*design, "later");
    done(*design);
    send(*design, press(Action::back));
    prefs = saved();
    ASSERT_EQ(prefs.tabs.size(), 2u);
    EXPECT_EQ(prefs.tab_parent("tab:" + prefs.tabs[1].id), "");

    // Its page: a tab inside it, and a new name (the row over Delete tab).
    to_row(*design, "Theme, covers, sort and whether it shows", "later");
    send(*design, press(Action::confirm));
    down_to_setting(*design, "One of this tab's sub-tabs");
    send(*design, press(Action::confirm));
    EXPECT_TRUE(played(Cue::modal_open));
    type(*design, "inner");
    done(*design);
    prefs = saved();
    ASSERT_EQ(prefs.tabs.size(), 3u);
    EXPECT_EQ(prefs.tab_parent("tab:" + prefs.tabs[2].id), "tab:" + prefs.tabs[1].id);
    down_to_setting(*design, "Its games go back to their shelves");
    send(*design, nav(Direction::up));
    send(*design, press(Action::confirm));
    EXPECT_TRUE(played(Cue::modal_open));
    erase(*design, 5);
    type(*design, "soon");
    done(*design);
    EXPECT_TRUE(played(Cue::saved));
    prefs = saved();
    ASSERT_EQ(prefs.tabs.size(), 3u);
    EXPECT_EQ(prefs.tabs[1].name, "soon");

    // One of ORION's tabs takes a name of the player's, kept beside its own.
    to_row(*design, "Theme, covers, sort and whether it shows", "Homebrew");
    send(*design, press(Action::confirm));
    down_to_setting(*design, "A name of your own on the tab bar");
    send(*design, press(Action::confirm));
    type(*design, "tools");
    done(*design);
    EXPECT_EQ(saved().tab_name("homebrew"), "tools");
}

// A new tab can go inside any of many: past a page of them More… shows the
// next ones, with the focus on the first.
TEST_F(LibrarySettings, ANewTabGoesInsideOneOfMany)
{
    hui::orion::LibraryPrefs prefs;
    for (int i = 1; i <= 10; ++i)
        prefs.add_tab("Shelf " + std::to_string(i));
    auto design = show(prefs);
    press_setting(*design, "A shelf of your own");
    type(*design, "indie");
    done(*design);
    pick(*design, "More…");
    EXPECT_EQ(menu_text(*design),
              "Where does indie go? | On the tab bar | Back… | Inside Shelf 5 | Inside Shelf 6 | "
              "Inside Shelf 7 | Inside Shelf 8 | Inside Shelf 9 | Inside Shelf 10");
    send(*design, press(Action::confirm));
    EXPECT_TRUE(played(Cue::place));
    prefs = saved();
    ASSERT_EQ(prefs.tabs.size(), 11u);
    EXPECT_EQ(prefs.tab_parent("tab:" + prefs.tabs[10].id), "tab:" + prefs.tabs[4].id);
}

// A label of the player's is made, renamed and deleted in Settings; one of
// ORION's takes other words, and its own back when they are typed away.
TEST_F(LibrarySettings, LabelsAreMadeRenamedAndDeleted)
{
    auto design = show();
    press_setting(*design, "A label of your own: give it to any game");
    EXPECT_TRUE(played(Cue::modal_open));
    type(*design, "rare");
    done(*design);
    EXPECT_TRUE(played(Cue::saved));
    hui::orion::LibraryPrefs prefs = saved();
    ASSERT_EQ(prefs.labels.size(), 1u);
    EXPECT_EQ(prefs.labels[0].text, "rare");

    press_setting(*design, "Your label: its text and colours");
    down_to_setting(*design, "What the label says");
    send(*design, press(Action::confirm));
    erase(*design, 4);
    type(*design, "gold");
    done(*design);
    EXPECT_EQ(saved().labels[0].text, "gold");
    down_to_setting(*design, "Games wearing it go back to ORION's label");
    send(*design, press(Action::confirm));
    agree(*design);
    EXPECT_TRUE(saved().labels.empty()) << screen(*design);

    // One of ORION's: other words, then its own again.
    press_setting(*design, "ORION's label: its text and colours");
    down_to_setting(*design, "What the label says");
    send(*design, press(Action::confirm));
    type(*design, "mine");
    done(*design);
    prefs = saved();
    ASSERT_EQ(prefs.labels.size(), 1u);
    EXPECT_EQ(prefs.labels[0].text, "mine");
}

// An emulator's page adds a folder of games, picked on the drives or typed:
// one that is not under /data or /mnt, or is not there, is refused.
TEST_F(LibrarySettings, AGameFolderThatIsNotThereIsRefused)
{
    hui::library::EmulatorApp retroarch;
    retroarch.key = "retroarch";
    retroarch.name = "RetroArch";
    retroarch.title_id = "PPSA90120";
    retroarch.root = dir_ + "/retroarch";
    retroarch.starts_games = true;
    library_.emulator.apps.push_back(retroarch);
    auto design = show();
    // RetroArch's row is the one under Scan for emulators; Cross opens its page.
    to_setting(*design, "Finds the emulators on this");
    send(*design, nav(Direction::down));
    send(*design, press(Action::confirm));
    down_to_setting(*design, "A system's folder (roms/gba)");
    send(*design, press(Action::confirm)); // the drives to pick it on
    down_to_setting(*design, "Any folder under /data or /mnt");
    send(*design, press(Action::confirm));
    EXPECT_TRUE(played(Cue::modal_open));
    erase(*design, 14); // /mnt/usb0/roms
    type(*design, "nowhere");
    done(*design);
    EXPECT_TRUE(played(Cue::error));
    EXPECT_TRUE(says(*design, "No folder at nowhere (it goes under /data or /mnt)"))
        << screen(*design);
    EXPECT_TRUE(saved().rom_folders.empty());
}

// The picture browser lists folders, then files, each by name whatever its
// capitals and accents; not the bin of the PC a drive was in.
TEST_F(LibrarySettings, ThePictureBrowserListsByName)
{
    const std::string art = dir_ + "/custom-art";
    for (const char *folder :
         {"zebra", "Ära", "Birch", "$RECYCLE.BIN", "System Volume Information"})
        std::filesystem::create_directories(art + "/" + folder);
    for (const char *file : {"zoo.png", "Élan.png", "ember.png", "Fable.png"})
        put(art + "/" + file, "a picture");
    auto design = show();
    press_setting(*design, "A PNG, JPEG or WebP of your own");
    pick(*design, "Your pictures");
    std::vector<std::string> rows;
    for (const MenuRow &row : menu_rows(*design))
        rows.push_back(row.label);
    const std::vector<std::string> listed = {"Ära/",      "Birch/",    "zebra/", "Élan.png",
                                             "ember.png", "Fable.png", "zoo.png"};
    ASSERT_GE(rows.size(), listed.size()) << screen(*design);
    EXPECT_EQ(std::vector<std::string>(rows.end() - 7, rows.end()), listed) << screen(*design);
}

// The places the folder browser starts from have names of ORION's: in the
// language chosen since it opened.
TEST_F(LibrarySettings, ThePlacesOfTheFolderBrowserAreInTheLanguageChosen)
{
    using hui::i18n::tr;
    hui::library::EmulatorApp retroarch;
    retroarch.key = "retroarch";
    retroarch.name = "RetroArch";
    retroarch.root = dir_ + "/retroarch";
    library_.emulator.apps.push_back(retroarch);
    auto design = show();
    const auto browse = [&]()
    {
        // RetroArch's row is the one under Scan for emulators; Cross opens its page.
        to_setting(*design, hui::ui::first_letters(
                                tr("Finds the emulators on this console, and their games"), 30));
        send(*design, nav(Direction::down));
        send(*design, press(Action::confirm));
        down_to_setting(*design, hui::ui::first_letters(
                                     tr("A system's folder (roms/gba) or a folder of them (roms), "
                                        "under /data or /mnt"),
                                     30));
        send(*design, press(Action::confirm));
    };
    browse();
    EXPECT_TRUE(says(*design, "This folder (PC preview)")) << screen(*design);
    send(*design, press(Action::back));
    send(*design, press(Action::back));
    speak(*design, "de");
    browse();
    EXPECT_NE(tr("This folder (PC preview)"), "This folder (PC preview)");
    EXPECT_TRUE(says(*design, tr("This folder (PC preview)"))) << screen(*design);
}

// Themes players shared. Their list is asked of ORION's GitHub; a PC gives
// a folder in its place. The one in focus is tried on by the library beside
// Settings, with nothing kept; Cross keeps one, its file beside the player's
// own themes, and it is the look.
TEST_F(LibrarySettings, ASharedThemeIsTriedOnAndThenKept)
{
    ::setenv("HUI_THEME_FEED", HUI_SOURCE_DIR "/themes/", 1);
    auto design = show();
    ::unsetenv("HUI_THEME_FEED"); // read once, as the library is made
    press_setting(*design, "Themes players made and shared");
    // The list comes and the focus rests on its first theme: the library
    // wears it, and Settings with it, capitals and all. (How soon is another
    // thread's business: the list is not looked at before the theme is on.)
    ASSERT_TRUE(wait_for(*design, "ARCADE GRID")) << screen(*design);
    EXPECT_TRUE(says(*design, "A neon floor, glowing outlines and capitals"));
    EXPECT_TRUE(says(*design, "GAMES"));
    EXPECT_TRUE(says(*design, "CIEL OUVERT"));
    // On to the second, which the library changes into. Neither is kept by
    // being looked at: no file, and the list does not say so.
    send(*design, nav(Direction::down));
    ASSERT_TRUE(wait_for(*design, "Deep Tide")) << screen(*design);
    EXPECT_TRUE(says(*design, "Slow teal ribbons, pill tabs and frosted bars"));
    for (const char *name : {"Arcade Grid", "Ember Dusk", "Morning Paper", "Try them on"})
        EXPECT_TRUE(says(*design, name)) << name;
    EXPECT_TRUE(says(*design, "by ORION"));
    EXPECT_TRUE(says(*design, "Games"));
    EXPECT_FALSE(says(*design, "On this console")) << screen(*design);
    EXPECT_FALSE(there(dir_ + "/themes"));
    EXPECT_FALSE(there(dir_ + "/theme.json"));

    // Cross keeps it.
    send(*design, press(Action::confirm));
    ASSERT_TRUE(wait_for(*design, "Now wearing")) << screen(*design);
    EXPECT_TRUE(says(*design, "Now wearing \xe2\x80\x9c"
                              "Deep Tide\xe2\x80\x9d"));
    EXPECT_TRUE(says(*design, "In use"));
    EXPECT_FALSE(says(*design, "On this console"));
    EXPECT_EQ(read(dir_ + "/themes/deep-tide.theme"),
              read(HUI_SOURCE_DIR "/themes/deep-tide.theme"));
    EXPECT_NE(read(dir_ + "/theme.json").find("deep-tide"), std::string::npos);

    // Another is tried on from there; leaving the page gives the look back,
    // and the theme kept is one of the player's.
    send(*design, nav(Direction::up));
    ASSERT_TRUE(wait_for(*design, "ARCADE GRID")) << screen(*design);
    send(*design, press(Action::back));
    ASSERT_TRUE(wait_for(*design, "Deep Tide (yours)")) << screen(*design);
    EXPECT_TRUE(says(*design, "Games"));
    EXPECT_TRUE(in_settings(*design));
    EXPECT_NE(read(dir_ + "/theme.json").find("deep-tide"), std::string::npos);
    EXPECT_FALSE(there(dir_ + "/themes/arcade-grid.theme"));
}

// What the list cannot give is said: no list at all, a theme that is not
// there, a file that is no theme. Nothing is kept of any of them.
TEST_F(LibrarySettings, ASharedThemeThatCannotBeWornSaysWhy)
{
    const std::string feed = dir_ + "/feed/";
    ::setenv("HUI_THEME_FEED", feed.c_str(), 1);
    auto design = show();
    ::unsetenv("HUI_THEME_FEED");
    // No list: the row that asks again says why.
    press_setting(*design, "Themes players made and shared");
    ASSERT_TRUE(wait_for(*design, "Could not reach GitHub")) << screen(*design);
    EXPECT_TRUE(says(*design, "Look again"));
    // (The folder's path is as long as the test's own: it is not read whole.)
    EXPECT_TRUE(shows(*design, "Could not reach GitHub: cannot read"));

    // A list of two: a file that is no theme, and one that is not there.
    put(feed + "index.tsv", "broken.theme\tBroken\tsomeone\tNot a theme at all\n"
                            "absent.theme\tAbsent\tsomeone\tListed and not there\n");
    put(feed + "broken.theme", "<html>404</html>");
    send(*design, press(Action::confirm)); // Look again
    ASSERT_TRUE(wait_for(*design, "Broken")) << screen(*design);
    EXPECT_FALSE(says(*design, "Look again"));
    ASSERT_TRUE(wait_for(*design, "Could not use that theme")) << screen(*design);
    send(*design, idle(), 5.5f); // the note goes
    send(*design, nav(Direction::down));
    ASSERT_TRUE(wait_for(*design, "Could not get the theme")) << screen(*design);
    EXPECT_TRUE(shows(*design, "Could not get the theme: cannot read"));
    // Cross on it keeps nothing, and says so once more.
    send(*design, idle(), 5.5f);
    send(*design, press(Action::confirm));
    ASSERT_TRUE(wait_for(*design, "Could not get the theme")) << screen(*design);
    EXPECT_FALSE(there(dir_ + "/themes"));
    EXPECT_FALSE(there(dir_ + "/theme.json"));
}

} // namespace
