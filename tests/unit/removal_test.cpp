// ORION Media Center - Tests: the question before a removal, the hold on Delete, the request.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/removal.hpp"

#include "component_fixture.hpp"
#include "core/i18n.hpp"
#include "orion/languages.hpp"
#include "ui/components/overlay.hpp"
#include "ui/theme.hpp"
#include "ui/widgets.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

#ifndef HUI_SOURCE_DIR
#define HUI_SOURCE_DIR "."
#endif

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

// Several at once: what happens and the warning, then the names of the ones
// that go, by name.
TEST(Removal, AsksOnceForSeveralTitles)
{
    const ui::DialogContent two = orion::removal_question({"Quiet Bay", "Marsh Run"}, 0);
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
    const ui::DialogContent one = orion::removal_question({"Quiet Bay"}, 0);
    EXPECT_EQ(one.title, "Delete 1 title?");
    EXPECT_EQ(last_line(one.body), "Quiet Bay");
}

// The ticked titles that stay are counted between the warning and the names.
TEST(Removal, SaysHowManyTickedTitlesStay)
{
    const std::vector<std::string> names = {"Quiet Bay", "Marsh Run"};
    const std::string two = orion::removal_question(names, 2).body;
    EXPECT_TRUE(has(two, "\n2 ticked titles are not deleted here: they have Remove… in their "
                         "own menus.\n"));
    EXPECT_TRUE(has(orion::removal_question(names, 1).body,
                    "\n1 ticked title is not deleted here: it has Remove… in its own menu.\n"));
    EXPECT_LT(two.find("This cannot be undone."), two.find("2 ticked titles"));
    EXPECT_LT(two.find("2 ticked titles"), two.find("Marsh Run, Quiet Bay"));
    EXPECT_EQ(lines_of(two), 4);
    EXPECT_EQ(last_line(two), "Marsh Run, Quiet Bay");
}

// The names are one paragraph after the warning, however many they are and
// whatever is in them: a line each is what once pushed "This cannot be
// undone." out of the lines the dialog shows.
TEST(Removal, TheNamesOfSeveralTitlesAreOneParagraphAfterTheWarning)
{
    std::vector<std::string> names;
    for (int i = 1; i <= 8; ++i)
        names.push_back("Game " + std::to_string(i));
    const std::string eight = orion::removal_question(names, 0).body;
    EXPECT_EQ(lines_of(eight), 3);
    EXPECT_EQ(last_line(eight), "Game 1, Game 2, Game 3, Game 4, Game 5, Game 6, Game 7, Game 8");
    EXPECT_LT(eight.find("This cannot be undone."), eight.find("Game 1"));
    // A name with a line break of its own adds no line.
    const std::string broken = orion::removal_question({"Two\nLines", "Tab\tbed"}, 0).body;
    EXPECT_EQ(lines_of(broken), 3);
    EXPECT_EQ(last_line(broken), "Tab bed, Two Lines");
    // A library's worth: the names keep to their 150 bytes, and the list
    // says that more follow.
    names.clear();
    for (int i = 4000; i >= 1; --i)
        names.push_back("A Game Of Some Length " + std::to_string(i));
    const ui::DialogContent all = orion::removal_question(names, 0);
    EXPECT_EQ(all.title, "Delete 4000 titles?");
    EXPECT_EQ(lines_of(all.body), 3);
    EXPECT_EQ(last_line(all.body),
              "A Game Of Some Length 1, A Game Of Some Length 10, A Game Of Some Length 100, "
              "A Game Of Some Length 1000, A Game Of Some Length 1001, …");
    // Whole at the budget's last byte, cut one past it.
    const std::string first(100, 'a');
    EXPECT_EQ(last_line(orion::removal_question({first, std::string(48, 'b')}, 0).body),
              first + ", " + std::string(48, 'b'));
    EXPECT_EQ(last_line(orion::removal_question({first, std::string(49, 'b')}, 0).body),
              first + ", …");
    // The first is named whatever its length; the one after it is not.
    const std::string huge(400, 'x');
    EXPECT_EQ(last_line(orion::removal_question({huge}, 0).body), huge);
    EXPECT_EQ(last_line(orion::removal_question({huge, "Zebra Crossing"}, 0).body), huge + ", …");
    EXPECT_EQ(last_line(orion::removal_question({huge, "Quiet Bay"}, 0).body), "Quiet Bay, …");
    // Nothing to name: the warning alone.
    EXPECT_EQ(lines_of(orion::removal_question({}, 0).body), 2);
}

// The ticks come in no order: the names are listed as the library lists
// them, by their letters and capitals aside.
TEST(Removal, TheNamesOfSeveralTitlesAreListedByName)
{
    EXPECT_EQ(last_line(orion::removal_question(
                            {"marsh Run", "Quiet Bay", "Kiln", "blue Hour", "Kiln 2", "Ki"}, 0)
                            .body),
              "blue Hour, Ki, Kiln, Kiln 2, marsh Run, Quiet Bay");
    // Capitals alone between two names: one order, whichever came first.
    EXPECT_EQ(last_line(orion::removal_question({"kiln", "Kiln", "KILN"}, 0).body),
              "KILN, Kiln, kiln");
    EXPECT_EQ(last_line(orion::removal_question({"KILN", "kiln", "Kiln"}, 0).body),
              "KILN, Kiln, kiln");
    // Letters past ASCII sort by their bytes, after every plain letter.
    EXPECT_EQ(last_line(orion::removal_question({"Étoile", "Zenith", "Echo"}, 0).body),
              "Echo, Zenith, Étoile");
}

// What ORION's dialog shows of a question: its body as ui::Dialog breaks it
// into lines, in a theme's faces. The design leaves the dialog's width,
// padding and text size as they come and dresses it with style_questions.
struct RemovalShown : testing::ComponentFixture
{
    ~RemovalShown() override
    {
        i18n::use(nullptr);
    }

    // The lines, a space between them: the text as it is read.
    std::string shown(const ui::DialogContent &ask, const ui::Theme &theme)
    {
        ui::DialogStyle knobs;
        orion::style_questions(&knobs);
        const ui::Painter paint(list_, fonts_, theme, 0);
        std::string text;
        for (const std::string &line :
             ui::wrap_body(paint, ask.body, knobs.body_size, knobs.width - 2.0f * knobs.padding,
                           knobs.body_lines))
            text += (text.empty() ? "" : " ") + line;
        return text;
    }

    // English, then every language ORION ships.
    std::vector<const i18n::Language *> every_language()
    {
        languages_.load(std::string(HUI_SOURCE_DIR) + "/assets/lang", "");
        EXPECT_TRUE(languages_.problems().empty());
        std::vector<const i18n::Language *> all = {nullptr};
        for (const char *code : {"de", "es", "hu", "pt-BR", "sv"})
        {
            all.push_back(languages_.pick(code, ""));
            EXPECT_NE(all.back(), nullptr) << code;
        }
        return all;
    }

    static std::string on_one_line(std::string text)
    {
        std::replace(text.begin(), text.end(), '\n', ' ');
        return text;
    }

    orion::LanguageLibrary languages_;
};

// A path too long for a line is shown whole, over as many lines as it takes:
// the folders it lies in and, at its end, the file's name. In every theme
// and language the question about it shows all it says with nothing cut;
// nine lines hold that and a path of a hundred and fifty characters. A word
// wider than a line was once cut at the line's end, and a path without a
// space is one word: the question named the folder and not the file.
TEST_F(RemovalShown, ALongPathIsShownWholeInEveryThemeAndLanguage)
{
    // What is read, whatever the lines it is broken into.
    const auto letters = [](std::string text)
    {
        std::erase_if(text, [](char c) { return c == ' ' || c == '\n'; });
        return text;
    };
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
// warning, how many ticked titles stay, and the first of the names.
TEST_F(RemovalShown, ADialogShowsTheWarningTheOnesThatStayAndTheFirstNames)
{
    std::vector<std::string> names;
    for (int i = 1; i <= 40; ++i)
        names.push_back("A Game Of Some Length " + std::to_string(i));
    int asked = 0;
    for (const i18n::Language *language : every_language())
    {
        i18n::use(language);
        for (const ui::Theme &theme : ui::themes())
        {
            for (int kept : {0, 1, 3, 2000})
            {
                const ui::DialogContent ask = orion::removal_question(names, kept);
                // All that is said before the names, as the question has it.
                const std::string said = ask.body.substr(0, ask.body.rfind('\n'));
                EXPECT_EQ(lines_of(said), kept > 0 ? 3 : 2);
                const std::string text = shown(ask, theme);
                EXPECT_EQ(text.rfind(on_one_line(said) + " A Game Of Some Length 1,", 0), 0u)
                    << (language != nullptr ? language->code : "en") << ", " << theme.name << ", "
                    << kept << " kept: " << text;
                ++asked;
            }
        }
    }
    EXPECT_GE(asked, 6 * 30 * 4);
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
            for (int kept : {0, 19})
            {
                const ui::DialogContent ask = orion::removal_question(names, kept);
                EXPECT_EQ(shown(ask, theme), on_one_line(ask.body))
                    << (language != nullptr ? language->code : "en") << ", " << theme.name << ", "
                    << kept << " kept";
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
    // A theme may set its labels in capitals: letter for letter, whatever
    // their case, and nothing drawn ends in the dots of a cut.
    const auto plain = [](const std::string &text)
    {
        std::string letters;
        for (const char c : text)
        {
            if (static_cast<unsigned char>(c) < 0x80)
                letters += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        return letters;
    };
    const auto drew = [&](const std::string &label)
    {
        bool found = false;
        for (const std::string &text : list_.kept_text())
        {
            if (text.size() >= 3 && text.compare(text.size() - 3, 3, "...") == 0)
                return false;
            found = found || plain(text) == plain(label);
        }
        return found;
    };
    list_.keep_text(true);
    int rows = 0;
    int stacks = 0;
    for (const i18n::Language *language : every_language())
    {
        i18n::use(language);
        const ui::DialogContent ask = orion::removal_question({"Kiln", "Reef"}, 0);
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

// The dialog the questions are asked in: nine lines of text, and the answers
// side by side only while both fit.
TEST(Removal, DressesTheDialogOfItsQuestions)
{
    ui::DialogStyle style;
    ASSERT_EQ(style.body_lines, 6);
    ASSERT_EQ(style.buttons, ui::DialogButtons::row);
    orion::style_questions(&style);
    EXPECT_EQ(style.body_lines, orion::kQuestionLines);
    EXPECT_EQ(orion::kQuestionLines, 9);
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
    EXPECT_EQ(orion::removal_note(1, 0, 0), "1 file deleted");
    EXPECT_EQ(orion::removal_note(5, 0, 0), "5 files deleted");
    EXPECT_EQ(orion::removal_note(3, 1, 0), "3 files deleted   ·   1 app to uninstall");
    EXPECT_EQ(orion::removal_note(0, 2, 1),
              "0 files deleted   ·   2 apps to uninstall   ·   1 could not be deleted");
    EXPECT_EQ(orion::removal_note(2, 0, 4), "2 files deleted   ·   4 could not be deleted");
}

} // namespace
} // namespace hui
