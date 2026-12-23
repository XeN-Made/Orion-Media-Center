// ORION Media Center - Tests: the Library design's views, every kind of case in each.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/save_file.hpp"
#include "library/case_templates.hpp"
#include "library/library.hpp"
#include "library_scenes.hpp"
#include "orion/prefs.hpp"
#include "orion/shares.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <string>
#include <vector>

namespace
{

using hui::Direction;
using hui::audio::Cue;
using hui::testing::kSceneGames;
using hui::testing::SceneGame;

class LibraryViews : public hui::testing::LibraryScenes
{
  protected:
    // The line under a title's name in the list: what it is and where it
    // is kept. The list writes it under the name's first letter.
    std::string line_under(const hui::app::Concept &design, const std::string &name)
    {
        const std::vector<Placed> all = placed(design);
        const Placed *title = nullptr;
        for (const Placed &one : all)
        {
            if (one.text == name)
                title = &one;
        }
        if (title == nullptr)
            return "(no row of that name)";
        const Placed *line = nullptr;
        for (const Placed &one : all)
        {
            if (std::fabs(one.x - title->x) < 1.0f && one.y > title->y &&
                one.y < title->y + 60.0f && (line == nullptr || one.y < line->y))
                line = &one;
        }
        return line != nullptr ? line->text : std::string();
    }
};

// The list: a row a title, with its name, a tag for what it is and a line
// for where it is kept. A star is said there, a picture is drawn whatever
// its shape, and a name too long for its row ends in an ellipsis.
TEST_F(LibraryViews, TheListSaysWhatEveryTitleIs)
{
    std::string long_name = "Glyph Garden";
    while (long_name.size() < 260)
        long_name += " and the Thousand Lanterns of the Northern Shore";
    game("Glyph Garden").name = long_name;
    hui::library::Title &wide = game("Lantern Row");
    wide.texture = 31;
    wide.icon_width = 1280;
    wide.icon_height = 720;
    hui::library::Title &tall = game("Pocket Cinema");
    tall.texture = 32;
    tall.icon_width = 600;
    tall.icon_height = 900;
    // Pocket Cinema was played for three quarters of an hour, a moment ago.
    const std::time_t ended = std::time(nullptr) - 100;
    ASSERT_TRUE(hui::save::write_atomic(dir_ + "/play-log.txt", std::to_string(ended - 45 * 60) +
                                                                    " " + std::to_string(ended) +
                                                                    " PPSA90102\n")
                    .empty());
    auto design = show(in_view("list"));
    EXPECT_TRUE(says(*design, "Default (List)"));
    EXPECT_TRUE(says(*design, "PS5  \xc2\xb7  Folder   \xc2\xb7   Played 45 m, today"));
    for (const char *name : {"Ciel Ouvert", "Lantern Row", "Pocket Cinema", "Starfall Arcade"})
        EXPECT_TRUE(says(*design, name)) << name;
    for (const char *tag : {"HOMEBREW", "MEDIA", "PS4", "PS5"})
        EXPECT_TRUE(says(*design, tag)) << tag;
    EXPECT_TRUE(says(*design, "PS4  \xc2\xb7  Folder"));
    // What was played lately is offered above the list too (its last rows
    // are below the fold for it: they are looked at further down).
    EXPECT_TRUE(says(*design, "Continue playing"));
    // Pictures in place of the letters, a wide one and a tall one.
    EXPECT_TRUE(draws(*design, 31));
    EXPECT_TRUE(draws(*design, 32));
    EXPECT_FALSE(says(*design, "LR"));
    EXPECT_FALSE(says(*design, "PC"));
    EXPECT_TRUE(says(*design, "SA"));
    // The long name: its beginning and an ellipsis, not all of it.
    EXPECT_FALSE(says(*design, long_name));
    bool cut = false;
    for (const std::string &text : said(*design))
        cut = cut || (text.rfind("Glyph Garden and", 0) == 0 && text.size() < long_name.size() &&
                      text.ends_with("\xe2\x80\xa6"));
    EXPECT_TRUE(cut);
    // A star is said in the row (Square on Ciel Ouvert, the first by name).
    EXPECT_FALSE(says(*design, "PS5  \xc2\xb7  Folder   \xc2\xb7   Favourite"));
    send(*design, press(hui::Action::west));
    EXPECT_TRUE(played(Cue::favorite_on));
    EXPECT_TRUE(says(*design, "PS5  \xc2\xb7  Folder   \xc2\xb7   Favourite"));
    // Down the list and past its end.
    for (int row = 0; row < 6; ++row)
    {
        send(*design, nav(Direction::down));
        EXPECT_TRUE(played(Cue::focus)) << row;
    }
    EXPECT_TRUE(says(*design, "Velvet Circuit"));
    EXPECT_TRUE(says(*design, "PS5  \xc2\xb7  Image"));
    send(*design, nav(Direction::down));
    EXPECT_TRUE(played(Cue::error));
    expect_drawable(*design);

    // The systems' games: each its row, tagged with its system.
    to_emulators(*design);
    for (const SceneGame &one : kSceneGames)
    {
        EXPECT_TRUE(says(*design, one.name)) << one.name;
        EXPECT_TRUE(says(*design, one.tag)) << one.name;
        expect_drawable(*design);
        next_system(*design);
    }
    EXPECT_TRUE(played(Cue::error)); // past the last system
}

// A game kept on a server says where it is until its file is on the
// console; then it says what plays it, as any other game does.
TEST_F(LibraryViews, AGameOnAServerSaysSoUntilItsFileIsHere)
{
    // Two more games of the first system, so three share its tab: one on a
    // RomM server, one on a network drive, and the one that was always here.
    const std::string fetched = dir_ + "/romm/games/gba";
    hui::library::Title vault = game("Amber Vault");
    vault.id = "rom-000000000097";
    vault.name = "Amber Wake";
    vault.path = fetched + "/Amber Wake.gba";
    vault.rom = vault.path;
    vault.remote = "http://server.invalid/api/roms/7/content/Amber%20Wake.gba";
    library_.titles.push_back(vault);
    vault.id = "rom-000000000098";
    vault.name = "Amber Yard";
    vault.path = dir_ + "/shares/one/gba/Amber Yard.gba";
    vault.rom = vault.path;
    vault.remote = std::string(hui::orion::kShareScheme) + "one/gba/Amber Yard.gba";
    library_.titles.push_back(vault);
    library_.emulator.systems.front().games = 3;
    auto design = show(in_view("list"));
    to_emulators(*design);
    for (const char *name : {"Amber Vault", "Amber Wake", "Amber Yard"})
        EXPECT_TRUE(says(*design, name)) << name;
    // No emulator is installed in this library, which is what a game on the
    // console says of what plays it.
    EXPECT_TRUE(says(*design, "GBA  \xc2\xb7  not installed")) << screen(*design);
    EXPECT_TRUE(says(*design, "GBA  \xc2\xb7  On RomM")) << screen(*design);
    EXPECT_TRUE(says(*design, "GBA  \xc2\xb7  On a network drive")) << screen(*design);

    // The RomM game was fetched: seen the next time its tab is shown.
    ASSERT_TRUE(std::filesystem::create_directories(fetched));
    ASSERT_TRUE(hui::save::write_atomic(fetched + "/Amber Wake.gba", "game").empty());
    next_system(*design);
    send(*design, press(hui::Action::jump_prev));
    EXPECT_TRUE(says(*design, "Amber Wake"));
    EXPECT_FALSE(says(*design, "GBA  \xc2\xb7  On RomM")) << screen(*design);
    EXPECT_TRUE(says(*design, "GBA  \xc2\xb7  On a network drive"));
    // And gone again, it is on its server again.
    ASSERT_TRUE(std::filesystem::remove(fetched + "/Amber Wake.gba"));
    next_system(*design);
    send(*design, press(hui::Action::jump_prev));
    EXPECT_TRUE(says(*design, "GBA  \xc2\xb7  On RomM")) << screen(*design);
}

// The line under a game for an emulator names the app that plays it: the
// one that found it, or the one the player chose for this game (Play
// with…). Every cover of a tab asks, at every visit to the tab.
TEST_F(LibraryViews, AGameSaysWhichEmulatorPlaysIt)
{
    hui::library::EmulatorApp found; // the one whose cores play every system here
    found.key = "retroarch";
    found.name = "Arcade Deck";
    found.title_id = "PPSA90120";
    found.starts_games = true;
    library_.emulator.apps.push_back(found);
    hui::library::EmulatorApp other; // plays one system by itself
    other.key = "psswanstation";
    other.name = "Disc Player";
    other.title_id = "PPSA90121";
    other.starts_games = true;
    library_.emulator.apps.push_back(other);
    game("Amber Vault").launcher = "PPSA90120";
    hui::library::Title &cinder = game("Cinder Atlas");
    cinder.launcher = "PPSA90120";
    cinder.path = dir_ + "/Cinder Atlas.chd"; // a disc's picture, which the other one takes
    cinder.rom = cinder.path;
    const std::string id = cinder.id;

    const auto third_system = [this](hui::app::Concept &design)
    {
        to_emulators(design);
        next_system(design);
        next_system(design);
    };
    auto design = show(in_view("list"));
    to_emulators(*design);
    EXPECT_EQ(line_under(*design, "Amber Vault"), "GBA  \xc2\xb7  Arcade Deck");
    next_system(*design); // its system has no emulator
    EXPECT_EQ(line_under(*design, "Brass Meridian"), "SNES  \xc2\xb7  not installed");
    next_system(*design);
    EXPECT_EQ(line_under(*design, "Cinder Atlas"), "PS1  \xc2\xb7  Arcade Deck");

    // The player chose the other one for this game.
    hui::orion::LibraryPrefs chosen = in_view("list");
    chosen.set_game_player(id, "psswanstation");
    design = show(chosen);
    third_system(*design);
    EXPECT_EQ(line_under(*design, "Cinder Atlas"), "PS1  \xc2\xb7  Disc Player");
    // And only for this game.
    send(*design, press(hui::Action::jump_prev));
    send(*design, press(hui::Action::jump_prev));
    EXPECT_EQ(line_under(*design, "Amber Vault"), "GBA  \xc2\xb7  Arcade Deck");

    // A choice that plays it no more (the emulator was removed) is passed
    // over for the one that found the game.
    hui::orion::LibraryPrefs gone = in_view("list");
    gone.set_game_player(id, "ps5sx2");
    design = show(gone);
    third_system(*design);
    EXPECT_EQ(line_under(*design, "Cinder Atlas"), "PS1  \xc2\xb7  Arcade Deck");
}

// A server may list thousands of games for a system: which of them are on
// the console is read off their folder (orion/files_here.hpp), and each row
// still says of its own game where it is.
TEST_F(LibraryViews, EachOfManyGamesOnAServerSaysWhereItIs)
{
    const std::string fetched = dir_ + "/romm/games/gba";
    ASSERT_TRUE(std::filesystem::create_directories(fetched));
    for (int number = 11; number <= 70; ++number)
    {
        hui::library::Title more = game("Amber Vault");
        more.id = "rom-0000000001" + std::to_string(number);
        more.name = "Amber Wake " + std::to_string(number);
        more.path = fetched + "/" + more.name + ".gba";
        more.rom = more.path;
        more.remote = "http://server.invalid/api/roms/" + std::to_string(number) + "/content";
        library_.titles.push_back(more);
        // Two near the top were fetched, and the very last.
        if (number == 11 || number == 13 || number == 70)
            ASSERT_TRUE(hui::save::write_atomic(more.path, "game").empty());
    }
    library_.emulator.systems.front().games = 61;
    auto design = show(in_view("list"));
    to_emulators(*design);
    const std::string here = "GBA  \xc2\xb7  not installed"; // no emulator in this library
    const std::string away = "GBA  \xc2\xb7  On RomM";
    EXPECT_EQ(line_under(*design, "Amber Vault"), here);
    EXPECT_EQ(line_under(*design, "Amber Wake 11"), here);
    EXPECT_EQ(line_under(*design, "Amber Wake 12"), away);
    EXPECT_EQ(line_under(*design, "Amber Wake 13"), here);
    EXPECT_EQ(line_under(*design, "Amber Wake 14"), away);
    EXPECT_EQ(line_under(*design, "Amber Wake 15"), away);
    // The other end of the list, by name from Z to A.
    hui::orion::LibraryPrefs backwards = in_view("list");
    backwards.sort = "name_reversed";
    design = show(backwards);
    to_emulators(*design);
    EXPECT_EQ(line_under(*design, "Amber Wake 70"), here);
    EXPECT_EQ(line_under(*design, "Amber Wake 69"), away);
    EXPECT_EQ(line_under(*design, "Amber Wake 68"), away);
}

// Cases: a game stands in its system's case, and Down turns the one in
// focus round to its back; Down again, or Circle, turns it to the front. The
// right stick turns it as far as it is pushed and lets it swing back.
TEST_F(LibraryViews, ACaseTurnsRoundAndBack)
{
    settings_.reduced_motion = true; // a turn is done at once
    auto design = show(in_view("cases"));
    EXPECT_TRUE(says(*design, "Default (Cases)"));
    to_emulators(*design);
    for (const SceneGame &one : kSceneGames)
    {
        EXPECT_TRUE(says(*design, one.name)) << one.name;
        const std::size_t front = shapes(*design);
        send(*design, nav(Direction::down));
        EXPECT_TRUE(played(Cue::toggle)) << one.name;
        const std::size_t back = shapes(*design);
        EXPECT_NE(back, front) << one.name;
        expect_drawable(*design);
        send(*design, press(hui::Action::back));
        EXPECT_TRUE(played(Cue::back)) << one.name;
        EXPECT_EQ(shapes(*design), front) << one.name;
        // Circle on a case that faces front is not the case's.
        send(*design, nav(Direction::down));
        EXPECT_EQ(shapes(*design), back) << one.name;
        send(*design, nav(Direction::down));
        EXPECT_TRUE(played(Cue::toggle)) << one.name;
        EXPECT_EQ(shapes(*design), front) << one.name;
        // A held Down turns nothing and stays quiet.
        hui::InputFrame held = nav(Direction::down);
        held.nav_repeat = true;
        send(*design, held);
        EXPECT_FALSE(played(Cue::toggle)) << one.name;
        EXPECT_FALSE(played(Cue::error)) << one.name;
        EXPECT_EQ(shapes(*design), front) << one.name;
        // The stick, pushed all the way: its back, while it is held.
        hui::InputFrame stick = idle();
        stick.stick2_x = 1.0f;
        send(*design, stick, 0.0f);
        EXPECT_EQ(shapes(*design), back) << one.name;
        send(*design, idle());
        EXPECT_EQ(shapes(*design), front) << one.name;
        next_system(*design);
    }
}

// Flat cases have no back: Down refuses, once, and a held Down stays quiet.
TEST_F(LibraryViews, AFlatCaseDoesNotTurn)
{
    settings_.reduced_motion = true;
    auto design = show(in_view("cases", false));
    to_emulators(*design);
    for (const SceneGame &one : kSceneGames)
    {
        EXPECT_TRUE(says(*design, one.name)) << one.name;
        const std::size_t front = shapes(*design);
        send(*design, nav(Direction::down));
        EXPECT_TRUE(played(Cue::error)) << one.name;
        EXPECT_FALSE(played(Cue::toggle)) << one.name;
        hui::InputFrame held = nav(Direction::down);
        held.nav_repeat = true;
        send(*design, held);
        EXPECT_FALSE(played(Cue::error)) << one.name;
        hui::InputFrame stick = idle();
        stick.stick2_x = 1.0f;
        send(*design, stick, 0.0f);
        EXPECT_EQ(shapes(*design), front) << one.name;
        expect_drawable(*design);
        next_system(*design);
    }
}

// The console's own titles stand in its Blu-ray cases, a header across the
// sleeve saying what each is; they turn round as the games' cases do.
TEST_F(LibraryViews, ConsoleTitlesStandInCasesWithAHeader)
{
    settings_.reduced_motion = true;
    auto design = show(in_view("cases"));
    // A case turned round faces front again once the focus has left it.
    send(*design, idle()); // its entrance over
    const std::size_t first = shapes(*design);
    send(*design, nav(Direction::down));
    EXPECT_NE(shapes(*design), first);
    send(*design, nav(Direction::right));
    send(*design, nav(Direction::left));
    EXPECT_EQ(shapes(*design), first);
    const char *titles[][2] = {{"Ciel Ouvert", "HOMEBREW"}, {"Glyph Garden", "HOMEBREW"},
                               {"Lantern Row", "PS4"},      {"Pocket Cinema", "MEDIA"},
                               {"Starfall Arcade", "PS5"},  {"Tidal Echo", "PS5"},
                               {"Velvet Circuit", "PS5"}};
    for (const auto &[name, tag] : titles)
    {
        EXPECT_TRUE(says(*design, name)) << name;
        EXPECT_TRUE(says(*design, tag)) << name;
        const std::size_t front = shapes(*design);
        send(*design, nav(Direction::down));
        EXPECT_TRUE(played(Cue::toggle)) << name;
        EXPECT_NE(shapes(*design), front) << name;
        expect_drawable(*design);
        // The focus moves on: the case left behind faces front again.
        send(*design, nav(Direction::right));
    }
    EXPECT_TRUE(played(Cue::error)); // the shelf's end
}

// The player's own pictures of cases stand in for ORION's drawing, flat and
// in 3D, with the game's cover in the picture's window; Settings turns them
// off. A picture of a sleeve alone goes inside the moulding ORION draws.
TEST_F(LibraryViews, ThePlayersCasePicturesHoldTheCovers)
{
    settings_.reduced_motion = true;
    hui::library::Title &gba = game("Amber Vault");
    gba.texture = 41;
    gba.icon_width = 512;
    gba.icon_height = 512;
    int shown = 0;
    for (const bool cases_3d : {false, true})
    {
        for (const bool solid : {false, true})
        {
            for (const bool sleeve : {false, true})
            {
                hui::library::CaseTemplate shell;
                shell.key = hui::library::case_key(gba, nullptr);
                shell.texture = 51;
                shell.width = 600;
                shell.height = 760;
                shell.window_x = 0.1f;
                shell.window_y = 0.12f;
                shell.window_w = 0.8f;
                shell.window_h = 0.76f;
                shell.window_solid = solid;
                shell.sleeve = sleeve;
                library_.cases = {shell};
                hui::orion::LibraryPrefs prefs = in_view("cases", cases_3d);
                auto design = show(prefs);
                to_emulators(*design);
                const std::string where = std::string(cases_3d ? "3D" : "flat") +
                                          (solid ? ", solid window" : ", clear window") +
                                          (sleeve ? ", a sleeve" : ", a whole case");
                EXPECT_TRUE(draws(*design, 51)) << where;
                EXPECT_TRUE(draws(*design, 41)) << where;
                expect_drawable(*design);
                if (cases_3d)
                {
                    send(*design, nav(Direction::down));
                    EXPECT_TRUE(played(Cue::toggle)) << where;
                    expect_drawable(*design);
                }
                // The next system's game has no picture of its case.
                next_system(*design);
                EXPECT_FALSE(draws(*design, 51)) << where;
                prefs.case_pictures = false;
                auto plain = show(prefs);
                to_emulators(*plain);
                EXPECT_FALSE(draws(*plain, 51)) << where;
                EXPECT_TRUE(draws(*plain, 41)) << where;
                ++shown;
            }
        }
    }
    EXPECT_EQ(shown, 8);
}

// A full cover (the sleeve laid flat: back, spine, front) dresses a 3D case
// all round: its front part faces the player, its back shows when the case
// is turned. A jewel case's tray card is the full cover's back.
TEST_F(LibraryViews, AFullCoverGoesAllRoundItsCase)
{
    settings_.reduced_motion = true;
    std::uint32_t texture = 60;
    for (const char *name : {"Cinder Atlas", "Dusk Harbour", "Ember Run"})
    {
        hui::library::Title &title = game(name);
        title.texture = ++texture; // 61, 63, 65: the box art
        title.icon_width = 500;
        title.icon_height = 500;
        title.full_texture = ++texture; // 62, 64, 66: the full cover
        title.full_width = 1600;
    }
    auto design = show(in_view("cases"));
    to_emulators(*design);
    next_system(*design); // GBA, SNES, then the jewel case
    next_system(*design);
    // A jewel case: the booklet under its lid stays the box art, the tray
    // card behind is the full cover's.
    EXPECT_TRUE(says(*design, "Cinder Atlas"));
    EXPECT_TRUE(draws(*design, 61));
    send(*design, nav(Direction::down));
    EXPECT_TRUE(draws(*design, 62));
    // Moulded cases: the full cover in front and behind, the box art nowhere.
    for (const std::uint32_t full : {64u, 66u})
    {
        next_system(*design);
        EXPECT_TRUE(draws(*design, full)) << full;
        EXPECT_FALSE(draws(*design, full - 1)) << full;
        send(*design, nav(Direction::down));
        EXPECT_TRUE(played(Cue::toggle)) << full;
        EXPECT_TRUE(draws(*design, full)) << full;
        expect_drawable(*design);
    }
}

// Open case shows what a game comes on, with the game's own picture on it:
// a disc, or a cartridge, which is drawn as it is made for a system ORION
// has the drawing of. The library waits meanwhile, and Circle closes the
// case.
TEST_F(LibraryViews, OpeningACaseShowsWhatIsInIt)
{
    settings_.reduced_motion = true;
    std::uint32_t texture = 40;
    for (const char *name : {"Amber Vault", "Brass Meridian", "Cinder Atlas"})
    {
        hui::library::Title &title = game(name);
        title.texture = ++texture;
        title.icon_width = 512;
        title.icon_height = 512;
    }
    auto design = show(in_view("cases"));
    to_emulators(*design);
    std::size_t opened[3] = {0, 0, 0};
    std::size_t which = 0;
    for (const char *name : {"Amber Vault", "Brass Meridian", "Cinder Atlas"})
    {
        ASSERT_TRUE(says(*design, name));
        const std::size_t closed = shapes(*design);
        choose(*design, "Open case");
        EXPECT_TRUE(played(Cue::toggle)) << name;
        opened[which] = shapes(*design);
        EXPECT_GT(opened[which], closed) << name;
        EXPECT_TRUE(draws(*design, 41u + static_cast<std::uint32_t>(which))) << name;
        expect_drawable(*design);
        // Nothing else has the input: the shelf does not turn, no menu opens.
        send(*design, press(hui::Action::jump_next));
        send(*design, press(hui::Action::menu));
        EXPECT_TRUE(says(*design, name)) << name;
        EXPECT_FALSE(says(*design, "Rename\xe2\x80\xa6")) << name;
        send(*design, press(hui::Action::back));
        EXPECT_EQ(shapes(*design), closed) << name;
        next_system(*design);
        ++which;
    }
    // A cartridge and a disc are not the same drawing, nor is the cartridge
    // ORION has the moulding of the plain one any other game comes on.
    EXPECT_NE(opened[0], opened[2]);
    EXPECT_NE(opened[1], opened[2]);
    EXPECT_GT(opened[0], opened[1]);
}

} // namespace
