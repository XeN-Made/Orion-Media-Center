// ORION Media Center - Tests: which files are there, told from one reading of their folder.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/files_here.hpp"

#include "core/save_file.hpp"

#include <gtest/gtest.h>

#include <sys/stat.h>
#include <unistd.h>

#include <cstddef>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

namespace
{

using hui::orion::FilesHere;

// What the file system itself says of a path: what FilesHere must say too.
bool stat_says(const std::string &path)
{
    struct stat info = {};
    return ::stat(path.c_str(), &info) == 0;
}

// Asks about enough files of a folder for it to be read: the answers that
// follow come from its names.
void read_folder(FilesHere &files, const std::string &folder)
{
    for (int i = 0; i <= FilesHere::kAskedFirst; ++i)
        EXPECT_FALSE(files.has(folder + "/not a file " + std::to_string(i)));
}

// A folder of its own for each test, gone again after it.
class OrionFilesHere : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        root_ = ::testing::TempDir() + "hui-files-here-" + std::to_string(::getpid()) + "-" +
                ::testing::UnitTest::GetInstance()->current_test_info()->name();
        hui::save::remove_tree(root_);
        ASSERT_TRUE(hui::save::ensure_directory(root_));
    }
    void TearDown() override
    {
        // Whatever a test left closed is opened, or it could not be removed.
        (void)::chmod((root_ + "/closed").c_str(), 0700);
        hui::save::remove_tree(root_);
    }
    void put(const std::string &path)
    {
        ASSERT_TRUE(hui::save::write_atomic(path, "game").empty()) << path;
    }

    std::string root_;
};

TEST_F(OrionFilesHere, AFileInTheFolderIsThereAndNoOtherIs)
{
    put(root_ + "/Amber Vault.gba");
    put(root_ + "/Brass Meridian.gba");
    for (const bool read : {false, true}) // asked of the file system, then of the folder's names
    {
        FilesHere files;
        if (read)
            read_folder(files, root_);
        EXPECT_TRUE(files.has(root_ + "/Amber Vault.gba")) << read;
        EXPECT_FALSE(files.has(root_ + "/Cinder Atlas.gba")) << read;
        EXPECT_TRUE(files.has(root_ + "/Brass Meridian.gba")) << read;
        EXPECT_FALSE(files.has(root_ + "/Amber Vault.gb")) << read;
        EXPECT_FALSE(files.has(root_ + "/Amber Vault.gba.part")) << read;
        EXPECT_TRUE(files.has(root_ + "/Amber Vault.gba")) << read; // asked again
    }
}

// A system no game was fetched for yet has no folder, or an empty one.
TEST_F(OrionFilesHere, AFolderThatIsNotThereOrIsEmptyHoldsNothing)
{
    put(root_ + "/a file");
    ASSERT_TRUE(hui::save::ensure_directory(root_ + "/empty"));
    for (const bool read : {false, true})
    {
        FilesHere files;
        if (read)
        {
            read_folder(files, root_ + "/snes");
            read_folder(files, root_ + "/empty");
            read_folder(files, root_ + "/a file"); // a file taken for a folder
            read_folder(files, "/no/such/folder/anywhere");
        }
        EXPECT_FALSE(files.has(root_ + "/snes/Brass Meridian.sfc")) << read;
        EXPECT_FALSE(files.has(root_ + "/snes/Cinder Atlas.sfc")) << read;
        EXPECT_FALSE(files.has(root_ + "/snes/\xc3\x89toile du Nord.sfc")) << read;
        EXPECT_FALSE(files.has(root_ + "/empty/Brass Meridian.sfc")) << read;
        EXPECT_FALSE(files.has(root_ + "/empty/\xc3\x89toile du Nord.sfc")) << read;
        EXPECT_FALSE(files.has(root_ + "/a file/Dusk Harbour.iso")) << read;
        EXPECT_FALSE(files.has("/no/such/folder/anywhere/Ember Run.md")) << read;
    }
}

// A folder that may be entered but not listed: its names are not known,
// so each of its files is asked of the file system, as before.
TEST_F(OrionFilesHere, AFolderThatCannotBeListedIsAskedFileByFile)
{
    const std::string closed = root_ + "/closed";
    ASSERT_TRUE(hui::save::ensure_directory(closed));
    put(closed + "/Amber Vault.gba");
    ASSERT_EQ(::chmod(closed.c_str(), 0300), 0); // enter and write, not read
    FilesHere files;
    read_folder(files, closed);
    EXPECT_TRUE(files.has(closed + "/Amber Vault.gba"));
    EXPECT_FALSE(files.has(closed + "/Brass Meridian.gba"));
    EXPECT_EQ(::chmod(closed.c_str(), 0700), 0);
}

// Folders are told apart: the same name may be in one and not in another.
TEST_F(OrionFilesHere, EachFolderIsReadForItself)
{
    ASSERT_TRUE(hui::save::ensure_directory(root_ + "/gba"));
    ASSERT_TRUE(hui::save::ensure_directory(root_ + "/snes"));
    put(root_ + "/gba/Amber Vault.bin");
    put(root_ + "/snes/Brass Meridian.bin");
    FilesHere files;
    // Back and forth between them, until both were read and after.
    for (int round = 0; round < FilesHere::kAskedFirst; ++round)
    {
        EXPECT_TRUE(files.has(root_ + "/gba/Amber Vault.bin")) << round;
        EXPECT_FALSE(files.has(root_ + "/snes/Amber Vault.bin")) << round;
        EXPECT_TRUE(files.has(root_ + "/snes/Brass Meridian.bin")) << round;
        EXPECT_FALSE(files.has(root_ + "/gba/Brass Meridian.bin")) << round;
    }
}

// For a few files, asking is less work than reading a folder that may hold
// thousands: nothing is kept of those answers.
TEST_F(OrionFilesHere, TheFirstFilesOfAFolderAreAskedOfTheFileSystem)
{
    FilesHere files;
    for (int i = 0; i < FilesHere::kAskedFirst / 2; ++i)
    {
        const std::string path = root_ + "/game " + std::to_string(i);
        EXPECT_FALSE(files.has(path)) << i;
        put(path);
        EXPECT_TRUE(files.has(path)) << i;
    }
}

// What makes it worth having, and why one is made for a walk and dropped:
// it does not go back to a folder it has read.
TEST_F(OrionFilesHere, WhatWasReadOfAFolderIsKept)
{
    put(root_ + "/Amber Vault.gba");
    FilesHere files;
    read_folder(files, root_);
    EXPECT_TRUE(files.has(root_ + "/Amber Vault.gba"));
    EXPECT_FALSE(files.has(root_ + "/Brass Meridian.gba"));
    put(root_ + "/Brass Meridian.gba");
    ASSERT_EQ(std::remove((root_ + "/Amber Vault.gba").c_str()), 0);
    EXPECT_TRUE(files.has(root_ + "/Amber Vault.gba"));
    EXPECT_FALSE(files.has(root_ + "/Brass Meridian.gba"));
    // The next one made sees the folder as it is now, read or not.
    for (const bool read : {false, true})
    {
        FilesHere fresh;
        if (read)
            read_folder(fresh, root_);
        EXPECT_FALSE(fresh.has(root_ + "/Amber Vault.gba")) << read;
        EXPECT_TRUE(fresh.has(root_ + "/Brass Meridian.gba")) << read;
    }
}

TEST_F(OrionFilesHere, AFolderAndALinkAreThereAsStatSaysTheyAre)
{
    ASSERT_TRUE(hui::save::ensure_directory(root_ + "/a folder"));
    put(root_ + "/Amber Vault.gba");
    ASSERT_EQ(::symlink((root_ + "/Amber Vault.gba").c_str(), (root_ + "/to a file").c_str()), 0);
    for (const bool dangling : {false, true}) // a link to nothing is among them, or not
    {
        if (dangling)
            ASSERT_EQ(::symlink((root_ + "/nothing").c_str(), (root_ + "/to nothing").c_str()), 0);
        for (const bool read : {false, true})
        {
            FilesHere files;
            if (read)
                read_folder(files, root_);
            EXPECT_TRUE(files.has(root_ + "/a folder")) << read << dangling;
            EXPECT_TRUE(files.has(root_ + "/to a file")) << read << dangling;
            EXPECT_FALSE(files.has(root_ + "/to nothing")) << read << dangling; // stat() fails
            EXPECT_TRUE(files.has(root_ + "/Amber Vault.gba")) << read << dangling;
            EXPECT_FALSE(files.has(root_ + "/Brass Meridian.gba")) << read << dangling;
        }
    }
}

// A drive may hold "amber.gba" and "AMBER.GBA" as two files or take them
// for one: only it can tell, so it is asked.
TEST_F(OrionFilesHere, ANameInOtherCaseIsLeftToTheFileSystem)
{
    put(root_ + "/Amber Vault.gba");
    put(root_ + "/\xc3\x89toile du Nord.gba"); // "Étoile du Nord"
    for (const bool read : {false, true})
    {
        FilesHere files;
        if (read)
            read_folder(files, root_);
        for (const char *name : {"/amber vault.gba", "/AMBER VAULT.GBA", "/Amber Vault.GBA",
                                 "/\xc3\xa9toile du Nord.gba", "/\xc3\x89toile du nord.gba",
                                 "/\xc3\x89toile du Sud.gba"})
            EXPECT_EQ(files.has(root_ + name), stat_says(root_ + name)) << name << read;
        EXPECT_TRUE(files.has(root_ + "/\xc3\x89toile du Nord.gba")) << read;
        EXPECT_TRUE(files.has(root_ + "/Amber Vault.gba")) << read;
    }
}

TEST_F(OrionFilesHere, APathWithNoFolderOrNoNameIsAskedOfTheFileSystem)
{
    put(root_ + "/Amber Vault.gba");
    FilesHere files;
    for (int round = 0; round <= FilesHere::kAskedFirst + 1; ++round) // also once folders were read
    {
        for (const std::string &path :
             {std::string(), std::string("no-such-name-in-the-working-folder"), std::string("."),
              std::string("/"), root_, root_ + "/", root_ + "/.", root_ + "/..",
              root_ + "/nothing/", root_ + "/nothing/.", root_ + "//Amber Vault.gba",
              root_ + "//Brass Meridian.gba", std::string("/tmp"),
              std::string("/no-such-entry-at-the-root")})
            ASSERT_EQ(files.has(path), stat_says(path)) << "\"" << path << "\", round " << round;
    }
}

// Whatever is in a folder and whatever is asked of it, in any order: the
// answer is stat()'s.
TEST_F(OrionFilesHere, SaysWhatStatSaysOfEveryName)
{
    const std::vector<std::string> names = {"Amber Vault.gba",
                                            "amber vault.gba",
                                            "AMBER VAULT.GBA",
                                            "Brass Meridian.sfc",
                                            "Brass Meridian",
                                            "brass",
                                            "Cinder Atlas (Disc 1).chd",
                                            "Cinder Atlas (Disc 2).chd",
                                            "\xc3\x89toile.gba",
                                            "\xc3\xa9toile.gba",
                                            "a",
                                            "A",
                                            "z.zip",
                                            "Z.ZIP",
                                            " leading space",
                                            "trailing space ",
                                            "dots...",
                                            "UPPER",
                                            "upper",
                                            "Upper"};
    const std::vector<std::string> folders = {"/gba", "/snes", "/never made"};
    std::mt19937 dice(20261223u);
    int there = 0;
    int asked = 0;
    for (int round = 0; round < 30; ++round)
    {
        hui::save::remove_tree(root_);
        ASSERT_TRUE(hui::save::ensure_directory(root_));
        ASSERT_TRUE(hui::save::ensure_directory(root_ + "/gba"));
        ASSERT_TRUE(hui::save::ensure_directory(root_ + "/snes"));
        for (const char *folder : {"/gba", "/snes"})
        {
            for (const std::string &name : names)
            {
                if (dice() % 3 == 0)
                    put(root_ + folder + "/" + name);
            }
        }
        // Enough asks for each folder to be read on the way.
        FilesHere files;
        for (int ask = 0; ask < 8 * FilesHere::kAskedFirst; ++ask)
        {
            const std::string path =
                root_ + folders[dice() % folders.size()] + "/" + names[dice() % names.size()];
            const bool is_there = stat_says(path);
            ASSERT_EQ(files.has(path), is_there) << "round " << round << ": " << path;
            there += is_there ? 1 : 0;
            ++asked;
        }
    }
    // The dice threw both answers often.
    EXPECT_GT(there, 800);
    EXPECT_GT(asked - there, 800);
}

} // namespace
