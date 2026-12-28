// ORION Media Center - Tests: where a game's file is as it starts, and the question without it.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/missing_file.hpp"

#include "core/save_file.hpp"
#include "question_fixture.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <string>
#include <vector>

namespace hui
{
namespace
{

using Is = orion::GameFile::Is;

// A console's storage and drives under a folder of the test's own. A slot
// with no drive in it is an empty folder, as on a console.
class MissingFile : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        root_ = ::testing::TempDir() + "orion-missing-file";
        std::filesystem::remove_all(root_);
        for (const char *folder : {"/data", "/mnt/usb0", "/mnt/usb1", "/mnt/usb3", "/mnt/ext0"})
            std::filesystem::create_directories(root_ + folder);
    }
    void TearDown() override
    {
        std::filesystem::remove_all(root_);
    }
    void put(const std::string &path) const
    {
        std::filesystem::create_directories(std::filesystem::path(root_ + path).parent_path());
        ASSERT_TRUE(save::write_atomic(root_ + path, "game").empty()) << path;
    }
    orion::GameFile look(const std::string &path) const
    {
        return orion::find_game_file(root_ + path, root_);
    }

    std::string root_;
};

// Where the library has it, on the console's storage or on a drive; a game
// that is a folder counts like one that is a file.
TEST_F(MissingFile, FindsAGameWhereTheLibraryHasIt)
{
    put("/data/roms/Moss.gba");
    put("/mnt/usb0/gba/Kiln.gba");
    put("/mnt/usb1/PS3/Reef/PS3_GAME/PARAM.SFO");
    for (const char *path : {"/data/roms/Moss.gba", "/mnt/usb0/gba/Kiln.gba", "/mnt/usb1/PS3/Reef"})
    {
        const orion::GameFile file = look(path);
        EXPECT_EQ(file.is, Is::here) << path;
        EXPECT_TRUE(file.path.empty()) << path;
    }
}

// The drive is in another port now: the file is found there, from any slot
// to any other. The first slot that has it is taken.
TEST_F(MissingFile, FollowsADriveToTheSlotItIsAt)
{
    put("/mnt/usb3/gba/Kiln.gba");
    for (const char *path : {"/mnt/usb0/gba/Kiln.gba", "/mnt/ext0/gba/Kiln.gba"})
    {
        const orion::GameFile file = look(path);
        EXPECT_EQ(file.is, Is::moved) << path;
        EXPECT_EQ(file.path, root_ + "/mnt/usb3/gba/Kiln.gba") << path;
        EXPECT_TRUE(file.on_drive) << path;
    }
    // Also from a slot that is not there at all.
    EXPECT_EQ(look("/mnt/usb6/gba/Kiln.gba").is, Is::moved);
    put("/mnt/usb1/gba/Kiln.gba");
    EXPECT_EQ(look("/mnt/usb0/gba/Kiln.gba").path, root_ + "/mnt/usb1/gba/Kiln.gba");
    // The same name in another folder is another game.
    EXPECT_EQ(look("/mnt/usb0/gbc/Kiln.gba").is, Is::missing);
}

// The drive is out: its slot is an empty folder. Or the drive is there, and
// the file, or its folder, was deleted.
TEST_F(MissingFile, TellsAFileThatIsGone)
{
    put("/mnt/usb1/gba/Moss.gba");
    put("/data/roms/Moss.gba");
    for (const char *path : {"/mnt/usb0/gba/Kiln.gba", "/mnt/usb1/gba/Kiln.gba",
                             "/mnt/usb1/gba/Moss.gba/Kiln.gba", "/mnt/ext0/Kiln.gba"})
    {
        const orion::GameFile file = look(path);
        EXPECT_EQ(file.is, Is::missing) << path;
        EXPECT_TRUE(file.on_drive) << path;
        EXPECT_TRUE(file.path.empty()) << path;
    }
    for (const char *path : {"/data/roms/Kiln.gba", "/data/gone/Kiln.gba", "/data/Kiln.gba"})
    {
        const orion::GameFile file = look(path);
        EXPECT_EQ(file.is, Is::missing) << path;
        EXPECT_FALSE(file.on_drive) << path;
    }
}

// What an emulator sees and ORION does not is not said to be gone: its own
// storage, a folder that is closed to ORION, a slot ORION is not shown, a
// game with no path at all.
TEST_F(MissingFile, LeavesWhatItCannotSeeToTheEmulator)
{
    for (const char *path : {"/app0/roms/Kiln.gba", "/download0/Kiln.gba", "/mnt/disc/Kiln.gba",
                             "/mnt/usb5/gba/Kiln.gba", "/database/Kiln.gba", "/Kiln.gba"})
        EXPECT_EQ(look(path).is, Is::here) << path;
    EXPECT_EQ(orion::find_game_file("", root_).is, Is::here);
    EXPECT_EQ(orion::find_game_file("Kiln.gba", root_).is, Is::here);

    put("/data/closed/Kiln.gba");
    std::filesystem::permissions(root_ + "/data/closed", std::filesystem::perms::none);
    EXPECT_EQ(look("/data/closed/Kiln.gba").is, Is::here);
    std::filesystem::permissions(root_ + "/data/closed", std::filesystem::perms::owner_all);
    // No /data for ORION: nothing is known of what is in it.
    std::filesystem::remove_all(root_ + "/data");
    EXPECT_EQ(look("/data/roms/Kiln.gba").is, Is::here);
}

// The question names the game and says where its file was looked for. Only a
// game of a drive is asked about its drive. It opens on Cancel.
TEST(MissingFileQuestion, SaysWhereItLookedAndWhatMayHaveHappened)
{
    const ui::DialogContent drive =
        orion::missing_question("Quiet Bay", "/mnt/usb0/gba/Bay.gba", true);
    EXPECT_EQ(drive.icon, ui::StatusKind::warning);
    EXPECT_EQ(drive.title, "The file of Quiet Bay is not there");
    EXPECT_EQ(drive.body,
              "ORION looked for it here:\n/mnt/usb0/gba/Bay.gba\nIs its drive plugged in?");
    ASSERT_EQ(drive.buttons.size(), 2u);
    EXPECT_EQ(drive.buttons[0].label, "Cancel");
    EXPECT_EQ(drive.buttons[1].label, "Start anyway");
    EXPECT_FALSE(drive.buttons[1].destructive);
    EXPECT_EQ(drive.default_button, 0);
    const ui::DialogContent data =
        orion::missing_question("Quiet Bay", "/data/roms/Bay.gba", false);
    EXPECT_EQ(data.body, "ORION looked for it here:\n/data/roms/Bay.gba\nIt was moved or deleted.");
}

class MissingFileShown : public testing::QuestionShown
{
};

// With a file's long name the title said "The file of Legend of the Hollow…",
// and not what about it.
TEST_F(MissingFileShown, SaysWhatIsWrongWhateverTheGameIsCalled)
{
    const std::string name = "Legend of the Hollow Deep and the Keepers of the Lantern - The Long "
                             "Way Home (Europe) (En,Fr,De,Es,It) (Disc 2 of 4) (Rev 1)";
    for (const i18n::Language *language : every_language())
    {
        i18n::use(language);
        for (const ui::Theme &theme : ui::themes())
            expect_title_whole(
                orion::missing_question(name, "/data/roms/Hollow.cue", false), name, theme,
                std::string(language != nullptr ? language->code : "en") + ", " + theme.name);
    }
}

// In every theme and language the dialog shows the whole of it, with a path
// of a hundred and fifty characters, and both answers.
TEST_F(MissingFileShown, IsWholeInEveryThemeAndLanguage)
{
    const std::string file = "/homebrew/emulator/downloads/Lantern_-_Handheld/Legend_of_the_Hollow_"
                             "Deep_and_the_Keepers_of_the_Lantern_(Europe)_(En,Fr,De,Es,It)_"
                             "(Disc_2).cue";
    list_.keep_text(true);
    for (const i18n::Language *language : every_language())
    {
        i18n::use(language);
        for (const bool on_drive : {false, true})
        {
            const ui::DialogContent ask = orion::missing_question(
                "Doomed", (on_drive ? "/mnt/ext0" : "/data") + file, on_drive);
            for (const ui::Theme &theme : ui::themes())
            {
                const std::string where =
                    std::string(language != nullptr ? language->code : "en") + ", " + theme.name;
                EXPECT_EQ(letters(shown(ask, theme)), letters(ask.body)) << where;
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
            }
        }
    }
}

} // namespace
} // namespace hui
