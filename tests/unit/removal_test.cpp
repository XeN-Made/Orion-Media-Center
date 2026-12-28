// ORION Media Center - Tests: the question before a removal, the hold on Delete, the request.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/removal.hpp"

#include "core/i18n.hpp"
#include "core/save_file.hpp"
#include "question_fixture.hpp"
#include "ui/theme.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <unistd.h>
#include <unordered_set>
#include <vector>

namespace hui
{
namespace
{

library::Title title_of(library::Source source, const char *name, const char *path)
{
    library::Title title;
    title.id = "PPSA90001";
    title.name = name;
    title.path = path;
    title.source = source;
    return title;
}

int lines_of(const std::string &text)
{
    return 1 + static_cast<int>(std::count(text.begin(), text.end(), '\n'));
}

bool has(const std::string &text, const char *part)
{
    return text.find(part) != std::string::npos;
}

std::string last_line(const std::string &text)
{
    return text.substr(text.rfind('\n') + 1);
}

// Leaving the home screen is asked with a plain button: nothing is erased.
TEST(Removal, LeavingTheHomeScreenIsAskedWithoutAHold)
{
    const library::Title title =
        title_of(library::Source::folder, "Quiet Bay", "/data/homebrew/Quiet Bay");
    const ui::DialogContent ask = orion::removal_question(orion::Removal::home, title, {});
    EXPECT_EQ(ask.icon, ui::StatusKind::warning);
    EXPECT_EQ(ask.title, "Remove Quiet Bay from the home screen?");
    EXPECT_TRUE(has(ask.body, "/data/homebrew/Quiet Bay"));
    EXPECT_TRUE(has(ask.body, "Hidden tab"));
    ASSERT_EQ(ask.buttons.size(), 2u);
    EXPECT_EQ(ask.buttons[1].label, "Remove");
    EXPECT_FALSE(ask.buttons[1].destructive);
    EXPECT_EQ(ask.default_button, 0); // the focus opens on Cancel
}

// Every delete says it cannot be undone, opens on Cancel and asks for a hold.
TEST(Removal, EveryDeleteWarnsAndAsksForAHold)
{
    const library::Title folder =
        title_of(library::Source::folder, "Quiet Bay", "/data/homebrew/Quiet Bay");
    const library::Title installed = title_of(library::Source::installed, "Tide Player", "");
    const library::Title elf =
        title_of(library::Source::payload, "Lamp", "/data/payloads/lamp.elf");
    library::Title game = title_of(library::Source::folder, "Marsh Run", "/data/roms/marsh.sfc");
    const std::vector<std::string> none;
    for (const ui::DialogContent &ask :
         {orion::removal_question(orion::Removal::erase, folder, none),
          orion::removal_question(orion::Removal::erase, installed, none),
          orion::removal_question(orion::Removal::file, elf, none),
          orion::removal_question(orion::Removal::file, game, none),
          orion::removal_question(orion::Removal::file, game, {"/data/roms/marsh (Track 1).bin"})})
    {
        EXPECT_EQ(ask.icon, ui::StatusKind::danger) << ask.body;
        EXPECT_TRUE(has(ask.body, "This cannot be undone.")) << ask.body;
        ASSERT_EQ(ask.buttons.size(), 2u);
        EXPECT_EQ(ask.buttons[0].label, "Cancel");
        EXPECT_EQ(ask.buttons[1].label, "Hold Cross to delete");
        EXPECT_TRUE(ask.buttons[1].destructive);
        EXPECT_EQ(ask.buttons[1].kind, ui::ButtonKind::primary);
        // Room from the start for what a hold ends on.
        EXPECT_EQ(ask.buttons[1].room_for, "Keep holding… 100%");
        EXPECT_EQ(ask.default_button, 0);
    }
    EXPECT_EQ(orion::removal_question(orion::Removal::erase, folder, none).title,
              "Delete Quiet Bay?");
}

// Each kind of title is told what happens to it.
TEST(Removal, SaysWhatHappensToEachKindOfTitle)
{
    const std::vector<std::string> none;
    const library::Title folder =
        title_of(library::Source::folder, "Quiet Bay", "/data/homebrew/Quiet Bay");
    const std::string erased = orion::removal_question(orion::Removal::erase, folder, none).body;
    EXPECT_TRUE(has(erased, "/data/homebrew/Quiet Bay"));
    EXPECT_TRUE(has(erased, "leaves the home screen"));
    // An installed app: the system uninstalls it, and no path is named.
    const library::Title installed = title_of(library::Source::installed, "Tide Player", "/x");
    const std::string uninstalled =
        orion::removal_question(orion::Removal::erase, installed, none).body;
    EXPECT_TRUE(has(uninstalled, "The console uninstalls it"));
    EXPECT_TRUE(has(uninstalled, "saved data stays"));
    EXPECT_FALSE(has(uninstalled, "/x"));
    // An ELF program is one file, whatever is said to go with it.
    const library::Title elf =
        title_of(library::Source::payload, "Lamp", "/data/payloads/lamp.elf");
    const std::string program =
        orion::removal_question(orion::Removal::file, elf, {"/data/payloads/other.bin"}).body;
    EXPECT_TRUE(has(program, "The ELF file is erased for good"));
    EXPECT_TRUE(has(program, "/data/payloads/lamp.elf"));
    EXPECT_FALSE(has(program, "other.bin"));
    // A game of one file.
    const library::Title game = title_of(library::Source::folder, "Marsh Run", "/roms/marsh.sfc");
    const std::string one = orion::removal_question(orion::Removal::file, game, none).body;
    EXPECT_TRUE(has(one, "Its game file is erased for good"));
    EXPECT_TRUE(has(one, "/roms/marsh.sfc"));
}

// A disc's tracks are named, without their folders, after the warning: the
// dialog cuts what is past its lines, which must be the list.
TEST(Removal, ADiscsTracksAreNamedAfterTheWarning)
{
    const library::Title disc = title_of(library::Source::folder, "Reef", "/roms/psx/Reef.cue");
    const std::string two =
        orion::removal_question(orion::Removal::file, disc,
                                {"/roms/psx/Reef (Track 1).bin", "/roms/psx/Reef (Track 2).bin"})
            .body;
    EXPECT_TRUE(has(two, "Its game files are erased for good"));
    EXPECT_TRUE(has(two, "\nReef (Track 1).bin\nReef (Track 2).bin"));
    EXPECT_FALSE(has(two, "/roms/psx/Reef (Track 1).bin"));
    EXPECT_LT(two.find("This cannot be undone."), two.find("/roms/psx/Reef.cue"));
    EXPECT_LT(two.find("/roms/psx/Reef.cue"), two.find("Reef (Track 1).bin"));
    // Five are named; past that the list ends in an ellipsis.
    std::vector<std::string> many;
    for (int track = 1; track <= 9; ++track)
        many.push_back("/roms/psx/Reef (Track " + std::to_string(track) + ").bin");
    const std::string nine = orion::removal_question(orion::Removal::file, disc, many).body;
    EXPECT_TRUE(has(nine, "Reef (Track 5).bin\n…"));
    EXPECT_FALSE(has(nine, "Track 6"));
    EXPECT_EQ(nine.substr(nine.size() - 3), "…");
    // The warning is within the dialog's lines whatever the list.
    const std::string warning = nine.substr(0, nine.find("/roms/psx/Reef.cue"));
    EXPECT_LE(lines_of(warning), 3);
}

// Of a game that is a folder the folder is named, and not the file that
// starts it: that file is all that was erased before.
TEST(Removal, AGameThatIsAFolderIsAskedAboutAsOne)
{
    library::Title title =
        title_of(library::Source::image, "Reef", "/mnt/usb0/PS3/Reef/PS3_GAME/PARAM.SFO");
    title.system = "Handheld";
    const ui::DialogContent content = orion::removal_question(orion::Removal::file, title, {});
    EXPECT_EQ(content.title, "Delete Reef?");
    EXPECT_EQ(content.body, "Its folder is erased for good, with everything in it:\n"
                            "/mnt/usb0/PS3/Reef\nThis cannot be undone.");
}

// It goes with the game only where it is the game's own.
TEST(Removal, AFolderGoesOnlyWhereItIsTheGamesAlone)
{
    library::Title game =
        title_of(library::Source::image, "Reef", "/mnt/usb0/PS3/Reef/PS3_GAME/PARAM.SFO");
    game.system = "Handheld";
    library::Library library;
    library.titles = {game};
    EXPECT_TRUE(orion::in_own_folder(game, library));
    // Games are looked for in the folders above it and beside it; not in it.
    library.emulator.places = {"/mnt/usb0/PS3", "/mnt/usb0", "/mnt/usb0/PS3/Reef 2", ""};
    library.roots = {"/mnt/usb0/PS3", ""};
    EXPECT_TRUE(orion::in_own_folder(game, library));
    for (const char *place : {"/mnt/usb0/PS3/Reef", "/mnt/usb0/PS3/Reef/", "/mnt/usb0/ps3/reef",
                              "/mnt/usb0/PS3/Reef/x"})
    {
        library.emulator.places.back() = place;
        EXPECT_FALSE(orion::in_own_folder(game, library)) << place;
        library.emulator.places.back().clear();
        library.roots.back() = place;
        EXPECT_FALSE(orion::in_own_folder(game, library)) << place;
        library.roots.back().clear();
    }
    // Another title in it keeps it; one beside it does not, nor the same
    // game listed once more in other letters.
    for (const auto &[path, own] :
         {std::pair("/mnt/usb0/PS3/Reef 2/PS3_GAME/PARAM.SFO", true),
          std::pair("/mnt/usb0/ps3/Reef/PS3_GAME/PARAM.SFO", true), std::pair("", true),
          std::pair("/mnt/usb0/PS3/Reef/extra/Vale.iso", false),
          std::pair("/mnt/usb0/ps3/reef/Vale.iso", false), std::pair("/mnt/usb0/PS3/Reef", false)})
    {
        library.titles = {game, title_of(library::Source::image, "Vale", path)};
        EXPECT_EQ(orion::in_own_folder(game, library), own) << path;
    }
    library.titles = {game};
    // The drive is the disc: all of it would go.
    for (const char *path : {"/mnt/usb0/PS3_GAME/PARAM.SFO", "/data/PS3_GAME/PARAM.SFO"})
    {
        game.path = path;
        EXPECT_FALSE(orion::in_own_folder(game, library)) << path;
    }
    // One file goes by itself, wherever it is.
    game.path = "/mnt/usb0/Reef.iso";
    library.emulator.places = {"/mnt/usb0"};
    EXPECT_TRUE(orion::in_own_folder(game, library));
}

// A game in an archive: how many go with it and the warning, then their
// names, then where the archive is.
TEST(Removal, AnArchivesOtherGamesAreNamedAfterTheWarning)
{
    const library::Title game =
        title_of(library::Source::image, "Kiln", "/mnt/usb0/roms/gba/Set.zip");
    const ui::DialogContent two =
        orion::removal_question(orion::Removal::file, game, {}, {"Reef", "Marsh Run"});
    EXPECT_EQ(two.title, "Delete Kiln?");
    EXPECT_EQ(two.body, "Its archive is erased for good, with 2 other games in it.\n"
                        "This cannot be undone.\nMarsh Run, Reef\n/mnt/usb0/roms/gba/Set.zip");
    EXPECT_EQ(two.icon, ui::StatusKind::danger);
    ASSERT_EQ(two.buttons.size(), 2u);
    EXPECT_EQ(two.buttons[1].label, "Hold Cross to delete");
    EXPECT_EQ(two.default_button, 0);
    EXPECT_EQ(orion::removal_question(orion::Removal::file, game, {}, {"Reef"}).body,
              "Its archive is erased for good, with the other game in it.\n"
              "This cannot be undone.\nReef\n/mnt/usb0/roms/gba/Set.zip");
    // An archive with a whole set in it: the names keep to their room, and
    // the count says how many there are.
    std::vector<std::string> set;
    for (int i = 1; i <= 900; ++i)
        set.push_back("A Game Of Some Length " + std::to_string(i));
    const std::string all = orion::removal_question(orion::Removal::file, game, {}, set).body;
    EXPECT_TRUE(has(all, "with 900 other games in it"));
    EXPECT_EQ(lines_of(all), 4);
    EXPECT_LT(all.size(), 300u);
    EXPECT_TRUE(has(all, ", …\n/mnt/usb0/roms/gba/Set.zip"));
}

// Which those are: the games in the same archive, whatever system each is
// for, and none for a title that has a file of its own. A folder's scan lists
// the archive too, beside its games: it is none of them.
TEST(Removal, AnArchivesOtherGamesAreFoundInTheLibrary)
{
    const auto game = [](const char *name, const std::string &path, const std::string &rom)
    {
        library::Title title = title_of(library::Source::image, name, path.c_str());
        title.system = "Handheld";
        title.rom = rom;
        return title;
    };
    const std::string set = "/mnt/usb0/Set.zip";
    std::vector<library::Title> titles = {
        game("Kiln", set, set + "#kiln.gba"),
        game("Reef", set, set + "#reef.sfc"),
        game("Dune", "/mnt/usb0/Dune.zip", "/mnt/usb0/Dune.zip#dune.gba"),
        game("Moss", "/mnt/usb0/moss.gba", "/mnt/usb0/moss.gba"),
        game("Ash", set, set + "#ash.gba"),
        game("Set", set, set),
        title_of(library::Source::installed, "Quiet Bay", ""),
    };
    titles[1].system = "Console";
    EXPECT_EQ(orion::archive_mates(titles, titles[0]), (std::vector<std::string>{"Reef", "Ash"}));
    EXPECT_EQ(orion::archive_mates(titles, titles[5]),
              (std::vector<std::string>{"Kiln", "Reef", "Ash"}));
    for (const std::size_t alone : {2u, 3u, 6u})
        EXPECT_TRUE(orion::archive_mates(titles, titles[alone]).empty()) << titles[alone].name;
}

// Several at once: what happens and the warning, then the names of the ones
// that go, by name.
TEST(Removal, AsksOnceForSeveralTitles)
{
    const ui::DialogContent two = orion::removal_question({"Quiet Bay", "Marsh Run"}, {});
    EXPECT_EQ(two.icon, ui::StatusKind::danger);
    EXPECT_EQ(two.title, "Delete 2 titles?");
    EXPECT_EQ(two.body,
              "Game files and ELF files are erased; installed apps are uninstalled by the "
              "console. Saved data stays.\nThis cannot be undone.\nMarsh Run, Quiet Bay");
    EXPECT_FALSE(has(two.body, "ticked"));
    ASSERT_EQ(two.buttons.size(), 2u);
    EXPECT_EQ(two.buttons[0].label, "Cancel");
    EXPECT_EQ(two.buttons[1].label, "Hold Cross to delete");
    EXPECT_TRUE(two.buttons[1].destructive);
    EXPECT_EQ(two.buttons[1].kind, ui::ButtonKind::primary);
    EXPECT_EQ(two.buttons[1].room_for, "Keep holding… 100%");
    EXPECT_EQ(two.default_button, 0);
    const ui::DialogContent one = orion::removal_question({"Quiet Bay"}, {});
    EXPECT_EQ(one.title, "Delete 1 title?");
    EXPECT_EQ(last_line(one.body), "Quiet Bay");
}

// The ticked titles that stay are counted between the warning and the names:
// the ones with Remove… in their own menus, then the ones with no file here.
TEST(Removal, SaysHowManyTickedTitlesStay)
{
    const std::vector<std::string> names = {"Quiet Bay", "Marsh Run"};
    const std::string two = orion::removal_question(names, {.kept = 2}).body;
    EXPECT_TRUE(has(two, "\n2 ticked titles are not deleted here: they have Remove… in their "
                         "own menus.\n"));
    EXPECT_TRUE(has(orion::removal_question(names, {.kept = 1}).body,
                    "\n1 ticked title is not deleted here: it has Remove… in its own menu.\n"));
    EXPECT_LT(two.find("This cannot be undone."), two.find("2 ticked titles"));
    EXPECT_LT(two.find("2 ticked titles"), two.find("Marsh Run, Quiet Bay"));
    EXPECT_EQ(lines_of(two), 4);
    EXPECT_EQ(last_line(two), "Marsh Run, Quiet Bay");
    EXPECT_FALSE(has(two, "not on this console"));

    const std::string away = orion::removal_question(names, {.away = 3}).body;
    EXPECT_TRUE(has(away, "\nThis cannot be undone.\n3 ticked titles are not on this console.\n"
                          "Marsh Run, Quiet Bay"));
    EXPECT_FALSE(has(away, "deleted here"));
    const std::string both = orion::removal_question(names, {.kept = 2, .away = 1}).body;
    EXPECT_TRUE(has(both, "own menus.\n1 ticked title is not on this console.\nMarsh Run"));
    EXPECT_EQ(lines_of(both), 5);
}

// "Game files are erased" says nothing of a game that is a folder, which
// goes with all that is in it: how many those are is said as well. And one
// whose folder is not its alone has no menu of its own to be sent to, where
// it is refused too.
TEST(Removal, SaysOfTickedGamesThatAreFolders)
{
    const std::vector<std::string> names = {"Quiet Bay", "Marsh Run"};
    EXPECT_TRUE(has(orion::removal_question(names, {.folders = 1}).body,
                    "\nThis cannot be undone.\n1 game is a folder: everything in it is erased.\n"
                    "Marsh Run, Quiet Bay"));
    EXPECT_TRUE(has(orion::removal_question(names, {.folders = 2}).body,
                    "\n2 games are folders: everything in them is erased.\n"));
    const std::string one = orion::removal_question(names, {.shared = 1}).body;
    EXPECT_TRUE(has(one, "\nThis cannot be undone.\n1 ticked title is not deleted: its folder is "
                         "not its alone.\nMarsh Run, Quiet Bay"));
    EXPECT_FALSE(has(one, "Remove…"));
    EXPECT_TRUE(has(orion::removal_question(names, {.shared = 2}).body,
                    "\n2 ticked titles are not deleted: their folders are not theirs alone.\n"));
    // All that can be said: what goes first, then what stays, then the names.
    const std::string all =
        orion::removal_question(names, {.folders = 1, .kept = 1, .shared = 1, .away = 1}).body;
    EXPECT_EQ(lines_of(all), 7);
    EXPECT_LT(all.find("everything in it"), all.find("Remove…"));
    EXPECT_LT(all.find("Remove…"), all.find("its alone"));
    EXPECT_LT(all.find("its alone"), all.find("not on this console"));
    EXPECT_EQ(last_line(all), "Marsh Run, Quiet Bay");
}

// The names are one paragraph after the warning, however many they are and
// whatever is in them: a line each is what once pushed "This cannot be
// undone." out of the lines the dialog shows.
TEST(Removal, TheNamesOfSeveralTitlesAreOneParagraphAfterTheWarning)
{
    std::vector<std::string> names;
    for (int i = 1; i <= 8; ++i)
        names.push_back("Game " + std::to_string(i));
    const std::string eight = orion::removal_question(names, {}).body;
    EXPECT_EQ(lines_of(eight), 3);
    EXPECT_EQ(last_line(eight), "Game 1, Game 2, Game 3, Game 4, Game 5, Game 6, Game 7, Game 8");
    EXPECT_LT(eight.find("This cannot be undone."), eight.find("Game 1"));
    // A name with a line break of its own adds no line.
    const std::string broken = orion::removal_question({"Two\nLines", "Tab\tbed"}, {}).body;
    EXPECT_EQ(lines_of(broken), 3);
    EXPECT_EQ(last_line(broken), "Tab bed, Two Lines");
    // A library's worth: the names keep to their 150 bytes, and the list
    // says that more follow.
    names.clear();
    for (int i = 4000; i >= 1; --i)
        names.push_back("A Game Of Some Length " + std::to_string(i));
    const ui::DialogContent all = orion::removal_question(names, {});
    EXPECT_EQ(all.title, "Delete 4000 titles?");
    EXPECT_EQ(lines_of(all.body), 3);
    EXPECT_EQ(last_line(all.body),
              "A Game Of Some Length 1, A Game Of Some Length 10, A Game Of Some Length 100, "
              "A Game Of Some Length 1000, A Game Of Some Length 1001, …");
    // Whole at the budget's last byte, cut one past it.
    const std::string first(100, 'a');
    EXPECT_EQ(last_line(orion::removal_question({first, std::string(48, 'b')}, {}).body),
              first + ", " + std::string(48, 'b'));
    EXPECT_EQ(last_line(orion::removal_question({first, std::string(49, 'b')}, {}).body),
              first + ", …");
    // The first is named whatever its length; the one after it is not.
    const std::string huge(400, 'x');
    EXPECT_EQ(last_line(orion::removal_question({huge}, {}).body), huge);
    EXPECT_EQ(last_line(orion::removal_question({huge, "Zebra Crossing"}, {}).body), huge + ", …");
    EXPECT_EQ(last_line(orion::removal_question({huge, "Quiet Bay"}, {}).body), "Quiet Bay, …");
    // Nothing to name: the warning alone.
    EXPECT_EQ(lines_of(orion::removal_question({}, {}).body), 2);
}

// The ticks come in no order: the names are listed as the library lists
// them, by their letters and capitals aside.
TEST(Removal, TheNamesOfSeveralTitlesAreListedByName)
{
    EXPECT_EQ(last_line(orion::removal_question(
                            {"marsh Run", "Quiet Bay", "Kiln", "blue Hour", "Kiln 2", "Ki"}, {})
                            .body),
              "blue Hour, Ki, Kiln, Kiln 2, marsh Run, Quiet Bay");
    // Capitals alone between two names: one order, whichever came first.
    EXPECT_EQ(last_line(orion::removal_question({"kiln", "Kiln", "KILN"}, {}).body),
              "KILN, Kiln, kiln");
    EXPECT_EQ(last_line(orion::removal_question({"KILN", "kiln", "Kiln"}, {}).body),
              "KILN, Kiln, kiln");
    // An accent changes nothing about where a name stands.
    EXPECT_EQ(last_line(orion::removal_question({"Étoile", "Zenith", "Echo", "echo"}, {}).body),
              "Echo, echo, Étoile, Zenith");
}

// What ORION's dialog shows of these questions (question_fixture.hpp).
class RemovalShown : public testing::QuestionShown
{
};

// A path too long for a line is shown whole, over as many lines as it takes:
// the folders it lies in and, at its end, the file's name. In every theme
// and language the question about it shows all it says with nothing cut;
// its lines hold that and a path of a hundred and fifty characters. A word
// wider than a line was once cut at the line's end, and a path without a
// space is one word: the question named the folder and not the file.
TEST_F(RemovalShown, ALongPathIsShownWholeInEveryThemeAndLanguage)
{
    library::Title title;
    title.name = "Doomed";
    const std::string paths[] = {
        "/mnt/usb0/roms/Doomed.cue",
        "/mnt/usb0/homebrew/emulator/content/Lantern - Handheld/Legend of the Hollow Deep (Disc "
        "2).cue",
        "/mnt/ext0/homebrew/emulator/downloads/Lantern_-_Handheld/Legend_of_the_Hollow_Deep_and_"
        "the_Keepers_of_the_Lantern_(Europe)_(En,Fr,De,Es,It)_(Disc_2).cue",
    };
    EXPECT_GE(paths[2].size(), 150u);
    int asked = 0;
    for (const i18n::Language *language : every_language())
    {
        i18n::use(language);
        for (const std::string &path : paths)
        {
            title.path = path;
            for (int kind = 0; kind < 4; ++kind)
            {
                title.source = kind == 3 ? library::Source::payload : library::Source::folder;
                const orion::Removal removal = kind == 0   ? orion::Removal::home
                                               : kind == 1 ? orion::Removal::erase
                                                           : orion::Removal::file;
                const ui::DialogContent ask = orion::removal_question(removal, title, {});
                ASSERT_NE(ask.body.find(path), std::string::npos);
                for (const ui::Theme &theme : ui::themes())
                {
                    const std::string text = shown(ask, theme);
                    EXPECT_EQ(letters(text), letters(ask.body))
                        << (language != nullptr ? language->code : "en") << ", " << theme.name
                        << ", kind " << kind << ": " << text;
                    ++asked;
                }
            }
        }
    }
    EXPECT_GE(asked, 6 * 3 * 4 * 30);
}

// The reason for the order and for the lines ORION's dialog is given. In
// every theme and language, whatever is ticked, the dialog shows all of the
// warning, how many ticked titles stay and why, and the first of the names.
TEST_F(RemovalShown, ADialogShowsTheWarningTheOnesThatStayAndTheFirstNames)
{
    std::vector<std::string> names;
    for (int i = 1; i <= 40; ++i)
        names.push_back("A Game Of Some Length " + std::to_string(i));
    constexpr orion::TickedCounts kTicked[] = {{},
                                               {.kept = 1},
                                               {.kept = 3},
                                               {.kept = 2000},
                                               {.away = 1},
                                               {.away = 2000},
                                               {.kept = 1, .away = 1},
                                               {.kept = 2000, .away = 2000},
                                               {.folders = 1},
                                               {.folders = 2000},
                                               {.shared = 1},
                                               {.shared = 2000},
                                               {.folders = 1, .kept = 1, .away = 1},
                                               {.folders = 2000, .kept = 2000, .shared = 2000}};
    int asked = 0;
    for (const i18n::Language *language : every_language())
    {
        i18n::use(language);
        for (const ui::Theme &theme : ui::themes())
        {
            for (const orion::TickedCounts &ticked : kTicked)
            {
                const ui::DialogContent ask = orion::removal_question(names, ticked);
                // All that is said before the names, as the question has it.
                const std::string said = ask.body.substr(0, ask.body.rfind('\n'));
                EXPECT_EQ(lines_of(said),
                          2 + (ticked.folders > 0 ? 1 : 0) + (ticked.kept > 0 ? 1 : 0) +
                              (ticked.shared > 0 ? 1 : 0) + (ticked.away > 0 ? 1 : 0));
                const std::string text = shown(ask, theme);
                EXPECT_EQ(text.rfind(on_one_line(said) + " A Game Of Some Length 1,", 0), 0u)
                    << (language != nullptr ? language->code : "en") << ", " << theme.name << ": "
                    << text;
                ++asked;
            }
        }
    }
    EXPECT_GE(asked, 6 * 30 * 14);
}

// What the dialog's lines are counted for: half a dozen ticked games are all
// named, under the warning and the ones that stay, in every theme and
// language. Nothing of such a question is cut.
TEST_F(RemovalShown, ADialogNamesSixGamesInEveryThemeAndLanguage)
{
    const std::vector<std::string> names = {"Blue Hour",    "Farlight",       "Kiln",
                                            "Signal Fires", "Thousand Steps", "Understory"};
    for (const i18n::Language *language : every_language())
    {
        i18n::use(language);
        for (const ui::Theme &theme : ui::themes())
        {
            for (int kinds = 0; kinds < 16; ++kinds)
            {
                const auto some = [kinds](int kind) { return (kinds & kind) != 0 ? 19 : 0; };
                const ui::DialogContent ask = orion::removal_question(
                    names,
                    {.folders = some(1), .kept = some(2), .shared = some(4), .away = some(8)});
                // With all there is to say at once the names may be cut, and
                // nothing else.
                const std::string all = on_one_line(ask.body);
                const std::string text = shown(ask, theme);
                const std::string said = all.substr(0, all.find(" Blue Hour"));
                EXPECT_EQ(kinds == 15 ? text.substr(0, said.size()) : text,
                          kinds == 15 ? said : all)
                    << (language != nullptr ? language->code : "en") << ", " << theme.name << ", "
                    << kinds;
            }
        }
    }
}

// Why the answers go one under the other where they do. In every theme and
// language ORION's dialog draws both answers whole, also when the hold has
// come to its end, and the hold moves nothing: side by side where both fit
// (English in most themes), one under the other where "Hold Cross to delete"
// beside Cancel was cut (German, Hungarian, the Pixel theme's wide face).
TEST_F(RemovalShown, ADialogDrawsBothAnswersWholeInEveryThemeAndLanguage)
{
    list_.keep_text(true);
    int rows = 0;
    int stacks = 0;
    for (const i18n::Language *language : every_language())
    {
        i18n::use(language);
        const ui::DialogContent ask = orion::removal_question({"Kiln", "Reef"}, {});
        ui::DialogContent held = ask;
        held.buttons[1].label = orion::delete_label(orion::kHoldToDelete);
        for (const ui::Theme &theme : ui::themes())
        {
            const std::string where =
                std::string(language != nullptr ? language->code : "en") + ", " + theme.name;
            ui::Dialog dialog;
            orion::style_questions(&dialog.style);
            dialog.style.theme = theme;
            ui::Canvas target = canvas();
            dialog.draw(target); // closed: it has seen the fonts, as it has in ORION
            dialog.open(ask, feedback_);
            list_.clear();
            dialog.draw(target);
            EXPECT_TRUE(drew(ask.buttons[0].label)) << where;
            EXPECT_TRUE(drew(ask.buttons[1].label)) << where << ": " << ask.buttons[1].label;
            const gfx::Rect before = dialog.panel_rect(target);

            ui::Dialog row;
            row.style.theme = theme;
            row.open(ask, feedback_);
            const bool stacked = before.h > row.panel_rect(target).h;
            stacks += stacked ? 1 : 0;
            rows += stacked ? 0 : 1;
            // In English the two sit side by side in ORION's own look, and
            // not in the Pixel theme's wide face.
            if (language == nullptr && std::string(theme.id) == "orion")
                EXPECT_FALSE(stacked);
            if (language == nullptr && std::string(theme.id) == "pixel")
                EXPECT_TRUE(stacked);

            dialog.set_content(held);
            list_.clear();
            dialog.draw(target);
            EXPECT_TRUE(drew(held.buttons[1].label)) << where << ": " << held.buttons[1].label;
            EXPECT_FLOAT_EQ(dialog.panel_rect(target).h, before.h) << where;
        }
    }
    // Both happen: neither arrangement is the only one ORION ever shows.
    EXPECT_GT(rows, 30);
    EXPECT_GT(stacks, 30);
}

// The same for one game of many files: all of the warning is shown before
// the tracks, and the list is what the dialog cuts.
TEST_F(RemovalShown, ADialogShowsTheWholeWarningBeforeADiscsTracks)
{
    const library::Title disc = title_of(library::Source::folder, "Reef", "/roms/psx/Reef.cue");
    std::vector<std::string> tracks;
    for (int track = 1; track <= 9; ++track)
        tracks.push_back("/roms/psx/Reef (Track " + std::to_string(track) + ").bin");
    for (const i18n::Language *language : every_language())
    {
        i18n::use(language);
        const ui::DialogContent ask = orion::removal_question(orion::Removal::file, disc, tracks);
        const std::string said = ask.body.substr(0, ask.body.find("\n/roms/psx/Reef.cue"));
        EXPECT_EQ(lines_of(said), 2);
        for (const ui::Theme &theme : ui::themes())
        {
            const std::string text = shown(ask, theme);
            EXPECT_EQ(text.rfind(on_one_line(said) + " /roms/psx/Reef.cue Reef (Track 1).bin", 0),
                      0u)
                << (language != nullptr ? language->code : "en") << ", " << theme.name << ": "
                << text;
        }
    }
}

// A file's name with all that is written into it is longer than the dialog's
// title has room for. The end of the question went with it: "Delete Legend of
// the Hollow…" did not say of what kind, or that it was a question.
TEST_F(RemovalShown, ALongNameLeavesItsQuestionWhole)
{
    library::Title title = title_of(library::Source::folder, "", "/data/homebrew/Hollow");
    title.name = "Legend of the Hollow Deep and the Keepers of the Lantern - The Long Way Home "
                 "(Europe) (En,Fr,De,Es,It) (Disc 2 of 4) (Rev 1) [Collector's Edition]";
    const library::Title brief =
        title_of(library::Source::folder, "Quiet Bay", "/data/homebrew/Quiet Bay");
    for (const i18n::Language *language : every_language())
    {
        i18n::use(language);
        for (const ui::Theme &theme : ui::themes())
        {
            const std::string where =
                std::string(language != nullptr ? language->code : "en") + ", " + theme.name;
            for (const orion::Removal kind : {orion::Removal::home, orion::Removal::erase})
            {
                expect_title_whole(orion::removal_question(kind, title, {}), title.name, theme,
                                   where);
                // One there is room for is all there.
                const ui::DialogContent ask = orion::removal_question(kind, brief, {});
                std::string read;
                for (const std::string &line : title_shown(ask, theme))
                    read += (read.empty() ? "" : " ") + line;
                EXPECT_EQ(plain(letters(read)), plain(letters(ask.title))) << where;
            }
        }
    }
}

// The same for a game in an archive. In every theme and language all is shown
// of how many go with it, the warning, half a dozen of their names and a path
// of a usual length; of a whole set, the first of the names.
TEST_F(RemovalShown, ADialogShowsWhatGoesWithAGameInAnArchive)
{
    const library::Title game =
        title_of(library::Source::image, "Kiln", "/mnt/usb0/roms/gba/Six Handheld Games.zip");
    const std::vector<std::string> six = {"Blue Hour",    "Farlight",       "Reef",
                                          "Signal Fires", "Thousand Steps", "Understory"};
    std::vector<std::string> set;
    for (int i = 1; i <= 900; ++i)
        set.push_back("A Game Of Some Length " + std::to_string(i));
    int asked = 0;
    for (const i18n::Language *language : every_language())
    {
        i18n::use(language);
        const ui::DialogContent one =
            orion::removal_question(orion::Removal::file, game, {}, {"Reef"});
        const ui::DialogContent some = orion::removal_question(orion::Removal::file, game, {}, six);
        const ui::DialogContent all = orion::removal_question(orion::Removal::file, game, {}, set);
        const std::string said = all.body.substr(0, all.body.find("\nA Game Of"));
        EXPECT_EQ(lines_of(said), 2);
        for (const ui::Theme &theme : ui::themes())
        {
            const std::string where =
                std::string(language != nullptr ? language->code : "en") + ", " + theme.name;
            EXPECT_EQ(shown(one, theme), on_one_line(one.body)) << where;
            EXPECT_EQ(shown(some, theme), on_one_line(some.body)) << where;
            const std::string text = shown(all, theme);
            EXPECT_EQ(text.rfind(on_one_line(said) + " A Game Of Some Length 1,", 0), 0u)
                << where << ": " << text;
            ++asked;
        }
    }
    EXPECT_GE(asked, 6 * 30);
}

// At its longest a question still leaves the screen its margins: a name of
// two lines, a text that fills every line and the answers one under the
// other.
TEST_F(RemovalShown, TheLongestQuestionStaysOnTheScreen)
{
    library::Title game = title_of(library::Source::image, "", "");
    for (int i = 0; i < 40; ++i)
        game.name += "Six Handheld Games ";
    game.path = "/mnt/usb0/roms/" + game.name + ".zip";
    const std::vector<std::string> others(200, "A Game Of Some Length");
    for (const i18n::Language *language : every_language())
    {
        i18n::use(language);
        const ui::DialogContent ask =
            orion::removal_question(orion::Removal::file, game, {}, others);
        for (const ui::Theme &theme : ui::themes())
        {
            ui::Dialog dialog;
            orion::style_questions(&dialog.style);
            dialog.style.theme = theme;
            dialog.open(ask, feedback_);
            const gfx::Rect panel = dialog.panel_rect(canvas());
            EXPECT_GE(panel.y, 54.0f)
                << (language != nullptr ? language->code : "en") << ", " << theme.name;
            EXPECT_LE(panel.y + panel.h, 1080.0f - 54.0f)
                << (language != nullptr ? language->code : "en") << ", " << theme.name;
        }
    }
}

// The dialog the questions are asked in: thirteen lines of text, and the
// answers side by side only while both fit.
TEST(Removal, DressesTheDialogOfItsQuestions)
{
    ui::DialogStyle style;
    ASSERT_EQ(style.body_lines, 6);
    ASSERT_EQ(style.buttons, ui::DialogButtons::row);
    orion::style_questions(&style);
    EXPECT_EQ(style.body_lines, orion::kQuestionLines);
    EXPECT_EQ(orion::kQuestionLines, 13);
    EXPECT_EQ(style.buttons, ui::DialogButtons::fit);
    // Nothing else of it is touched.
    const ui::DialogStyle plain;
    EXPECT_FLOAT_EQ(style.width, plain.width);
    EXPECT_FLOAT_EQ(style.body_size, plain.body_size);
}

TEST(Removal, TheDeleteButtonCountsUpWhileHeld)
{
    EXPECT_EQ(orion::delete_label(orion::kHoldToDelete), "Keep holding… 100%");
    EXPECT_EQ(orion::delete_label(0.0f), "Hold Cross to delete");
    EXPECT_EQ(orion::delete_label(-1.0f), "Hold Cross to delete");
    EXPECT_EQ(orion::delete_label(orion::kHoldToDelete * 0.5f), "Keep holding… 50%");
    EXPECT_EQ(orion::delete_label(orion::kHoldToDelete * 0.999f), "Keep holding… 99%");
}

// Held for the whole time, it fires once; the label changes on the way.
TEST(Removal, AHoldFiresOnceWhenItIsLongEnough)
{
    orion::DeleteHold hold;
    const float dt = 1.0f / 60.0f;
    int labels = 0;
    int fired = 0;
    int frames = 0;
    for (; frames < 600 && fired == 0; ++frames)
    {
        const orion::DeleteHold::Step step = hold.update(true, dt);
        labels += step == orion::DeleteHold::Step::label ? 1 : 0;
        fired += step == orion::DeleteHold::Step::fire ? 1 : 0;
    }
    EXPECT_EQ(fired, 1);
    // A second and a half of frames, give or take the rounding of one.
    EXPECT_NEAR(static_cast<float>(frames) * dt, orion::kHoldToDelete, 2.0f * dt);
    // The first frame, then every tenth of a second.
    EXPECT_GE(labels, 14);
    EXPECT_LE(labels, 16);
    // Fired, it starts over: the next press counts from nothing.
    EXPECT_EQ(hold.held(), 0.0f);
    EXPECT_EQ(hold.update(true, dt), orion::DeleteHold::Step::label);
    EXPECT_GT(hold.held(), 0.0f);
}

// Let go too soon: nothing is deleted, the button says so again, and the
// next hold starts from nothing.
TEST(Removal, LettingGoTooSoonDeletesNothing)
{
    orion::DeleteHold hold;
    EXPECT_EQ(hold.update(false, 0.1f), orion::DeleteHold::Step::nothing); // never pressed
    for (int frame = 0; frame < 80; ++frame)                               // 1.33 s of the 1.5
        EXPECT_NE(hold.update(true, 1.0f / 60.0f), orion::DeleteHold::Step::fire);
    EXPECT_EQ(hold.update(false, 1.0f / 60.0f), orion::DeleteHold::Step::label);
    EXPECT_EQ(hold.held(), 0.0f);
    EXPECT_EQ(orion::delete_label(hold.held()), "Hold Cross to delete");
    EXPECT_EQ(hold.update(false, 1.0f / 60.0f), orion::DeleteHold::Step::nothing);
    // Eighty more frames are not enough again.
    for (int frame = 0; frame < 80; ++frame)
        EXPECT_NE(hold.update(true, 1.0f / 60.0f), orion::DeleteHold::Step::fire);
    // A frame that took long still counts as it went.
    EXPECT_EQ(hold.update(true, 0.5f), orion::DeleteHold::Step::fire);
    hold.update(true, 0.5f);
    hold.reset();
    EXPECT_EQ(hold.held(), 0.0f);
}

// The helper's request: one title a line, whatever its name holds.
TEST(Removal, AsksTheHelperInLinesOfItsOwn)
{
    library::Title title =
        title_of(library::Source::folder, "Quiet\tBay\r\n@remove erase\tX", "/p");
    EXPECT_EQ(
        orion::removal_request("PPSA99062", "/data/homebrew/ORION", orion::Removal::home, title),
        "PPSA99062\n@remove home\tPPSA90001\tQuiet Bay  @remove erase X\n"
        "@remove-result /data/homebrew/ORION/remove-result.txt\n");
    title.name = "Quiet Bay";
    const std::string erase =
        orion::removal_request("PPSA99062", "/data/homebrew/ORION", orion::Removal::erase, title);
    EXPECT_TRUE(has(erase, "\n@remove erase\tPPSA90001\tQuiet Bay\n"));
    // Never anything but home or erase: a game's file is ORION's own to delete.
    EXPECT_TRUE(
        has(orion::removal_request("A", "/b", orion::Removal::file, title), "@remove erase\t"));
    EXPECT_EQ(orion::one_line("a\nb\rc\td e"), "a b c d e");
}

TEST(Removal, ReadsTheHelpersAnswer)
{
    orion::RemovalResult result;
    ASSERT_TRUE(orion::read_removal_result("home 1 PPSA90001\t\n", &result));
    EXPECT_EQ(result.kind, orion::Removal::home);
    EXPECT_TRUE(result.ok);
    EXPECT_EQ(result.id, "PPSA90001");
    EXPECT_EQ(result.message, "");
    ASSERT_TRUE(orion::read_removal_result("erase 0 CUSA90002\tits folder is in use\r\n", &result));
    EXPECT_EQ(result.kind, orion::Removal::erase);
    EXPECT_FALSE(result.ok);
    EXPECT_EQ(result.id, "CUSA90002");
    EXPECT_EQ(result.message, "its folder is in use");
    // No message at all.
    ASSERT_TRUE(orion::read_removal_result("erase 1 CUSA90002", &result));
    EXPECT_TRUE(result.ok);
    EXPECT_EQ(result.id, "CUSA90002");
    EXPECT_EQ(result.message, "");
    // What is no answer is not taken for one.
    for (const char *text : {"", "home", "home 1", "\thome 1 PPSA90001", "home\t1 PPSA90001"})
        EXPECT_FALSE(orion::read_removal_result(text, &result)) << text;
}

TEST(Removal, SumsUpSeveralDeletions)
{
    EXPECT_EQ(orion::removal_note(1, 0, 0, 0), "1 file deleted");
    EXPECT_EQ(orion::removal_note(5, 0, 0, 0), "5 files deleted");
    EXPECT_EQ(orion::removal_note(3, 0, 1, 0), "3 files deleted   ·   1 app to uninstall");
    EXPECT_EQ(orion::removal_note(3, 0, 2, 1),
              "3 files deleted   ·   2 apps to uninstall   ·   1 could not be deleted");
    EXPECT_EQ(orion::removal_note(2, 0, 0, 4), "2 files deleted   ·   4 could not be deleted");
    EXPECT_EQ(orion::removal_note(2, 1, 1, 0),
              "2 files deleted   ·   1 game folder to delete   ·   1 app to uninstall");
    // No files were to be deleted, or none could be: not counted as 0.
    EXPECT_EQ(orion::removal_note(0, 2, 0, 0), "2 game folders to delete");
    EXPECT_EQ(orion::removal_note(0, 0, 2, 0), "2 apps to uninstall");
    EXPECT_EQ(orion::removal_note(0, 0, 2, 1), "2 apps to uninstall   ·   1 could not be deleted");
    EXPECT_EQ(orion::removal_note(0, 0, 0, 1), "1 could not be deleted");
    // Nothing at all still says something.
    EXPECT_EQ(orion::removal_note(0, 0, 0, 0), "0 files deleted");
}

// What was deleted is off its tabs until it is back: once its file is there
// again, or at once when a server has the game. A console title stays off
// them, whatever is at its path, and so does what is not listed now.
TEST(Removal, ForgetsTheTitlesThatAreBack)
{
    const std::string root =
        ::testing::TempDir() + "hui-removal-" + std::to_string(::getpid()) + "/";
    save::remove_tree(root);
    ASSERT_TRUE(save::ensure_directory(root));
    std::vector<library::Title> titles;
    const auto add = [&](library::Source source, const char *id, const std::string &path)
    {
        library::Title title = title_of(source, id, path.c_str());
        title.id = id;
        title.system = source == library::Source::image ? "Handheld" : "";
        titles.push_back(title);
    };
    add(library::Source::image, "marsh", root + "marsh.gba");
    add(library::Source::image, "reef", root + "reef.gba");
    titles.back().remote = "http://nas/reef.gba";
    add(library::Source::payload, "lamp", root + "lamp.elf");
    add(library::Source::folder, "PPSA90001", root);
    add(library::Source::installed, "PPSA90002", root);
    add(library::Source::image, "kiln", root + "kiln.gba"); // never deleted
    const auto put = [&](const char *name)
    { ASSERT_TRUE(save::write_atomic(root + name, "x").empty()) << name; };
    put("kiln.gba");

    using Ids = std::unordered_set<std::string>;
    Ids removed = {"marsh", "reef", "lamp", "PPSA90001", "PPSA90002", "not listed"};
    orion::forget_returned(&removed, titles); // reef: a server has it
    EXPECT_EQ(removed, (Ids{"marsh", "lamp", "PPSA90001", "PPSA90002", "not listed"}));
    put("marsh.gba");
    orion::forget_returned(&removed, titles);
    EXPECT_EQ(removed, (Ids{"lamp", "PPSA90001", "PPSA90002", "not listed"}));
    put("lamp.elf");
    orion::forget_returned(&removed, titles);
    EXPECT_EQ(removed, (Ids{"PPSA90001", "PPSA90002", "not listed"}));
    // What starts a game whose folder is being deleted is there to the last.
    removed = {"marsh", "kiln"};
    orion::forget_returned(&removed, titles, {root + "kiln.gba"});
    EXPECT_EQ(removed, Ids{"kiln"});
    orion::forget_returned(&removed, titles);
    EXPECT_TRUE(removed.empty());
    orion::forget_returned(&removed, titles);
    EXPECT_TRUE(removed.empty());
    save::remove_tree(root);
}

// Until the library is read again it counts the games that were deleted: the
// tabs and Settings go by what is left, and a system without a game is not
// among them.
TEST(Removal, TheSystemsAreCountedWithoutWhatWasDeleted)
{
    library::Library library;
    const auto add_system = [&](const char *name, int games)
    {
        library::System system;
        system.name = name;
        system.games = games;
        library.emulator.systems.push_back(system);
    };
    add_system("Handheld", 2);
    add_system("Console", 1);
    add_system("Arcade", 0); // listed with no game the library knows of
    library::EmulatorApp app;
    app.key = "retroarch";
    app.title_id = "PPSA99169";
    app.games = 3;
    library.emulator.apps.push_back(app);
    for (const char *id : {"marsh", "reef", "kiln"})
    {
        library::Title title = title_of(library::Source::image, id, id);
        title.id = id;
        title.rom = id;
        title.launcher = "PPSA99169";
        title.system = std::string(id) == "kiln" ? "Console" : "Handheld";
        library.titles.push_back(title);
    }
    const auto told = [&](const std::unordered_set<std::string> &removed)
    {
        const library::Emulator emulator = orion::emulator_left(library, removed);
        std::string text = std::to_string(emulator.apps.front().games);
        for (const library::System &system : emulator.systems)
            text += " " + system.name + ":" + std::to_string(system.games);
        return text;
    };
    EXPECT_EQ(told({}), "3 Handheld:2 Console:1 Arcade:0");
    EXPECT_EQ(told({"not listed"}), "3 Handheld:2 Console:1 Arcade:0");
    EXPECT_EQ(told({"marsh"}), "2 Handheld:1 Console:1 Arcade:0");
    EXPECT_EQ(told({"kiln", "marsh"}), "1 Handheld:1 Arcade:0");
    EXPECT_EQ(told({"kiln", "marsh", "reef"}), "0 Arcade:0");
}

} // namespace
} // namespace hui
