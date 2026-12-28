// ORION Media Center - Tests: ORION's own files, replaced by the launch helper.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../payload/launcher/update.h"

#include "core/save_file.hpp"

#include <gtest/gtest.h>

#include <sys/stat.h>

#include <cerrno>
#include <filesystem>
#include <map>
#include <string>

namespace
{

namespace fs = std::filesystem;

using Files = std::map<std::string, std::string>; // by path in its folder

class LaunchUpdate : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        dir_ = ::testing::TempDir() + "orion-launch-update";
        fs::remove_all(dir_);
        stage_ = dir_ + "/update/stage";
        target_ = dir_ + "/homebrew/PPSA99062";
        previous_ = dir_ + "/update/previous";
        fs::create_directories(previous_);
    }
    void TearDown() override
    {
        fs::remove_all(dir_);
    }

    static void put(const std::string &folder, const Files &files)
    {
        for (const auto &[name, text] : files)
        {
            const std::string path = folder + "/" + name;
            fs::create_directories(fs::path(path).parent_path());
            ASSERT_TRUE(hui::save::write_atomic(path, text).empty()) << path;
        }
    }
    // The update as ORION stages it: the files, and the list of them.
    void stage(const Files &files) const
    {
        put(stage_, files);
        std::string list;
        for (const auto &[name, text] : files)
            list += name + "\n";
        put(stage_, {{"files.txt", list}});
    }
    static Files files_in(const std::string &folder)
    {
        Files found;
        for (const auto &entry : fs::recursive_directory_iterator(folder))
        {
            std::string text;
            if (entry.is_regular_file() &&
                hui::save::read_file(entry.path().string(), &text, 16u << 20))
                found[fs::relative(entry.path(), folder).generic_string()] = text;
        }
        return found;
    }
    int update()
    {
        char error[256] = "";
        const int files =
            update_files(stage_.c_str(), target_.c_str(), previous_.c_str(), error, sizeof(error));
        error_ = error;
        return files;
    }

    std::string dir_;
    std::string stage_;
    std::string target_;
    std::string previous_;
    std::string error_;
};

const Files kOld = {{"assets/lang/de.lang", "alt"},
                    {"assets/audio/dawn.ogg", "music"},
                    {"eboot.bin", "old program"},
                    {"play-log.txt", "1 2 PPSA90108\n"}};
const Files kNew = {{"assets/lang/de.lang", "neu"},
                    {"assets/audio/dawn.ogg", "music"},
                    {"assets/themes/new/dusk.theme", "added"},
                    {"eboot.bin", "new program"}};

// What differs is replaced and kept aside, what is new is added, and what is
// the same is left alone. ORION's own notes in its folder stay.
TEST_F(LaunchUpdate, ReplacesWhatIsNew)
{
    put(target_, kOld);
    stage(kNew);
    // An earlier update kept a file under a name this one adds, and another
    // that stays: neither belongs to the version this one replaces.
    put(previous_,
        {{"assets/themes/new/dusk.theme", "much older"}, {"assets/audio/dawn.ogg", "older music"}});
    struct stat before = {};
    ASSERT_EQ(::stat((target_ + "/assets/audio/dawn.ogg").c_str(), &before), 0);
    EXPECT_EQ(update(), 3) << error_;
    Files now = kNew;
    now["play-log.txt"] = kOld.at("play-log.txt");
    EXPECT_EQ(files_in(target_), now); // and nothing left beside them
    struct stat after = {};
    ASSERT_EQ(::stat((target_ + "/assets/audio/dawn.ogg").c_str(), &after), 0);
    EXPECT_EQ(after.st_ino, before.st_ino);
    // The way back: what is kept, over the new version, is the old one.
    const Files kept = {{"assets/lang/de.lang", "alt"}, {"eboot.bin", "old program"}};
    EXPECT_EQ(files_in(previous_), kept);
}

// Into a folder that has nothing yet: ORION under a new title ID.
TEST_F(LaunchUpdate, FillsANewFolder)
{
    fs::create_directories(target_);
    stage(kNew);
    EXPECT_EQ(update(), 4) << error_;
    EXPECT_EQ(files_in(target_), kNew);
    EXPECT_TRUE(files_in(previous_).empty());
}

// A disk that fills up on the way: ORION is as it was, every file of it, and
// the player is told why by the system's number. The files before used to be
// replaced already, and putting them back needed room there was none of.
TEST_F(LaunchUpdate, ChangesNothingWhenTheDiskIsFull)
{
    put(target_, kOld);
    stage(kNew);
    fs::create_symlink("/dev/full", target_ + "/eboot.bin.orion-next.orion-new");
    EXPECT_EQ(update(), -1);
    EXPECT_EQ(error_, "could not replace eboot.bin (errno " + std::to_string(ENOSPC) + ")");
    EXPECT_EQ(files_in(target_), kOld);
    // Room for the old files is part of it.
    fs::create_symlink("/dev/full", previous_ + "/eboot.bin.orion-new");
    EXPECT_EQ(update(), -1);
    EXPECT_EQ(files_in(target_), kOld);
    // With room again it goes through.
    EXPECT_EQ(update(), 3) << error_;
    EXPECT_EQ(files_in(target_).at("eboot.bin"), "new program");
}

// A file of the update that is not there, the last of them.
TEST_F(LaunchUpdate, ChangesNothingWhenAFileIsMissing)
{
    put(target_, kOld);
    stage(kNew);
    fs::remove(stage_ + "/eboot.bin");
    EXPECT_EQ(update(), -1);
    EXPECT_EQ(error_, "could not replace eboot.bin (errno " + std::to_string(ENOENT) + ")");
    EXPECT_EQ(files_in(target_), kOld);
}

// One that cannot take its place once others have: those go back.
TEST_F(LaunchUpdate, TakesBackWhatIsInPlace)
{
    put(target_, kOld);
    stage(kNew);
    // Listed twice, it is not there any more the second time.
    put(stage_, {{"files.txt", "assets/lang/de.lang\nassets/themes/new/dusk.theme\n"
                               "assets/audio/dawn.ogg\nassets/lang/de.lang\neboot.bin\n"}});
    EXPECT_EQ(update(), -1);
    EXPECT_EQ(error_,
              "could not replace assets/lang/de.lang (errno " + std::to_string(ENOENT) + ")");
    EXPECT_EQ(files_in(target_), kOld);
}

TEST_F(LaunchUpdate, NeedsAListOfItsFiles)
{
    put(target_, kOld);
    EXPECT_EQ(update(), -1);
    EXPECT_EQ(error_, "the update has no file list");
    // Nothing outside ORION's folder, whatever the list says.
    put(stage_, {{"files.txt", "../../escaped.txt\n/tmp/escaped.txt\n\n"}, {"x", "x"}});
    EXPECT_EQ(update(), -1);
    EXPECT_EQ(error_, "the update has no file list");
    std::string list;
    for (int i = 0; i < 5000; ++i)
        list += "f" + std::to_string(i) + "\n";
    put(stage_, {{"files.txt", list}});
    EXPECT_EQ(update(), -1);
    EXPECT_EQ(error_, "too many files");
    put(stage_, {{"files.txt", std::string(300u << 10, 'n') + "\n"}});
    EXPECT_EQ(update(), -1);
    EXPECT_EQ(error_, "too many files");
    EXPECT_EQ(files_in(target_), kOld);
}

// The old files go beside the stage or, where no folder can be made there,
// into a hidden one in ORION's own.
TEST_F(LaunchUpdate, KeepsTheOldFilesWhereItCan)
{
    char kept[512] = "";
    fs::remove(previous_);
    EXPECT_EQ(update_keep_in(stage_.c_str(), target_.c_str(), kept, sizeof(kept)), 1);
    EXPECT_EQ(kept, previous_);
    EXPECT_TRUE(fs::is_directory(previous_));
    EXPECT_EQ(update_keep_in(stage_.c_str(), target_.c_str(), kept, sizeof(kept)), 1); // there
    EXPECT_EQ(kept, previous_);
    put(target_, kOld);
    const std::string nowhere = target_ + "/eboot.bin/stage";
    EXPECT_EQ(update_keep_in(nowhere.c_str(), target_.c_str(), kept, sizeof(kept)), 1);
    EXPECT_EQ(kept, target_ + "/.orion-previous");
    EXPECT_TRUE(fs::is_directory(target_ + "/.orion-previous"));
    errno = 0;
    EXPECT_EQ(update_keep_in(nowhere.c_str(), nowhere.c_str(), kept, sizeof(kept)), 0);
    EXPECT_EQ(errno, ENOTDIR);
}

} // namespace
