// ORION Media Center - Tests: the launch helper's files, written, copied and compared.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../payload/launcher/files.h"

#include "core/save_file.hpp"

#include <gtest/gtest.h>

#include <sys/stat.h>

#include <cerrno>
#include <filesystem>
#include <string>

namespace
{

namespace fs = std::filesystem;

class LaunchFiles : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        dir_ = ::testing::TempDir() + "orion-launch-files";
        fs::remove_all(dir_);
        fs::create_directories(dir_);
    }
    void TearDown() override
    {
        fs::remove_all(dir_);
    }

    std::string at(const std::string &name) const
    {
        return dir_ + "/" + name;
    }
    void put(const std::string &name, const std::string &text) const
    {
        ASSERT_TRUE(hui::save::write_atomic(at(name), text).empty());
    }
    std::string read(const std::string &name) const
    {
        std::string text;
        return hui::save::read_file(at(name), &text, 16u << 20) ? text : "(not there)";
    }
    // What is in the folder, for what must not be left behind.
    int files() const
    {
        int count = 0;
        for ([[maybe_unused]] const auto &entry : fs::directory_iterator(dir_))
            ++count;
        return count;
    }

    std::string dir_;
};

// ORION and the titles are other users than the helper: what it writes is
// readable for them, whatever the umask.
TEST_F(LaunchFiles, AreReadableForEveryApp)
{
    const mode_t before = ::umask(077);
    EXPECT_EQ(file_write(at("args.txt").c_str(), "a longer text", 13), 1);
    EXPECT_EQ(file_write(at("args.txt").c_str(), "-L", 2), 1);
    put("staged.bin", "new");
    EXPECT_EQ(file_copy(at("staged.bin").c_str(), at("icon0.png").c_str()), 1);
    ::umask(before);
    EXPECT_EQ(read("args.txt"), "-L"); // the whole of it, not over the old one
    struct stat info = {};
    ASSERT_EQ(::stat(at("args.txt").c_str(), &info), 0);
    EXPECT_EQ(info.st_mode & 0777, 0666u);
    ASSERT_EQ(::stat(at("icon0.png").c_str(), &info), 0);
    EXPECT_EQ(info.st_mode & 0777, 0777u);
    char bytes[8] = {};
    EXPECT_EQ(file_read(at("args.txt").c_str(), bytes, sizeof(bytes)), 2);
    EXPECT_EQ(file_read(at("icon0.png").c_str(), bytes, 2), 2); // no more than asked for
    EXPECT_EQ(file_read(at("none.txt").c_str(), bytes, sizeof(bytes)), -1);
}

TEST_F(LaunchFiles, AreCopiedWhole)
{
    // Longer than the piece it is copied in.
    std::string big(700u << 10, 'x');
    big += "end";
    put("staged.bin", big);
    put("eboot.bin", "old");
    EXPECT_EQ(file_copy(at("staged.bin").c_str(), at("eboot.bin").c_str()), 1);
    EXPECT_EQ(read("eboot.bin"), big);
    EXPECT_EQ(files(), 2);
}

// A copy that does not work out leaves the file that was there, and says why
// by the system's number: that is what ORION tells the player.
TEST_F(LaunchFiles, StayAsTheyWereWhenACopyFails)
{
    put("eboot.bin", "old");
    errno = 0;
    EXPECT_EQ(file_copy(at("none.bin").c_str(), at("eboot.bin").c_str()), 0);
    EXPECT_EQ(errno, ENOENT);
    EXPECT_EQ(read("eboot.bin"), "old");
    put("staged.bin", std::string(300u << 10, 'x'));
    // A disk that is full: what is written goes to the device that always is.
    fs::create_symlink("/dev/full", at("eboot.bin.orion-new"));
    errno = 0;
    EXPECT_EQ(file_copy(at("staged.bin").c_str(), at("eboot.bin").c_str()), 0);
    EXPECT_EQ(errno, ENOSPC);
    EXPECT_EQ(read("eboot.bin"), "old");
    EXPECT_EQ(files(), 2); // the half that fitted is gone again
    errno = 0;
    EXPECT_EQ(file_write("/dev/full", "text", 4), 0);
    EXPECT_EQ(errno, ENOSPC);
    errno = 0;
    EXPECT_EQ(file_copy(at("staged.bin").c_str(), at("no/such/eboot.bin").c_str()), 0);
    EXPECT_EQ(errno, ENOENT);
    errno = 0;
    EXPECT_EQ(file_copy(at("staged.bin").c_str(), at(std::string(1300, 'n')).c_str()), 0);
    EXPECT_EQ(errno, ENAMETOOLONG);
    // A place so deep that the name of the copy beside it would be cut: that
    // is some other file's name.
    std::string deep = dir_;
    while (deep.size() < 1195)
        deep += "/" + std::string(std::min<std::size_t>(200, 1200 - deep.size()), 'd');
    fs::create_directories(deep);
    errno = 0;
    EXPECT_EQ(file_copy(at("staged.bin").c_str(), (deep + "/eboot.bin").c_str()), 0);
    EXPECT_EQ(errno, ENAMETOOLONG);
    EXPECT_TRUE(fs::is_empty(deep));
}

// PS5SX2's note goes into a folder that PS5SX2 makes as it first runs, and
// writes its log in later: what is missing of it is made for every app, and
// what is there stays as it is.
TEST_F(LaunchFiles, GoIntoFoldersThatAreMadeForThem)
{
    const std::string note = at("PCSX2/logs/disc-launch.txt");
    ASSERT_EQ(::mkdir(at("PCSX2").c_str(), 0700), 0);
    const mode_t before = ::umask(077);
    EXPECT_EQ(file_make_folders(note.c_str()), 1);
    EXPECT_EQ(file_write(note.c_str(), "a game", 6), 1);
    EXPECT_EQ(file_make_folders(note.c_str()), 1);
    ::umask(before);
    struct stat info = {};
    ASSERT_EQ(::stat(at("PCSX2/logs").c_str(), &info), 0);
    EXPECT_EQ(info.st_mode & 0777, 0777u);
    ASSERT_EQ(::stat(at("PCSX2").c_str(), &info), 0);
    EXPECT_EQ(info.st_mode & 0777, 0700u);
    EXPECT_EQ(read("PCSX2/logs/disc-launch.txt"), "a game");
    EXPECT_EQ(files(), 1);
    // A file where a folder is to be, and a name too long to be one.
    put("logs", "a file");
    errno = 0;
    EXPECT_EQ(file_make_folders(at("logs/deep/disc-launch.txt").c_str()), 0);
    EXPECT_EQ(errno, ENOTDIR);
    errno = 0;
    EXPECT_EQ(file_make_folders(at(std::string(600, 'n') + "/a.txt").c_str()), 0);
    EXPECT_EQ(errno, ENAMETOOLONG);
    EXPECT_EQ(files(), 2);
}

TEST_F(LaunchFiles, AreTheSameByEveryByte)
{
    std::string bytes(600u << 10, 'x');
    put("a.bin", bytes);
    put("b.bin", bytes);
    EXPECT_EQ(file_same(at("a.bin").c_str(), at("b.bin").c_str()), 1);
    bytes.back() = 'y';
    put("b.bin", bytes);
    EXPECT_EQ(file_same(at("a.bin").c_str(), at("b.bin").c_str()), 0);
    bytes.pop_back();
    put("b.bin", bytes);
    EXPECT_EQ(file_same(at("a.bin").c_str(), at("b.bin").c_str()), 0);
    // Nor when the longer one goes on from where the other ends.
    bytes.resize(1000);
    put("b.bin", bytes);
    EXPECT_EQ(file_same(at("b.bin").c_str(), at("a.bin").c_str()), 0);
    EXPECT_EQ(file_same(at("a.bin").c_str(), at("none.bin").c_str()), 0);
    EXPECT_EQ(file_same(at("none.bin").c_str(), at("a.bin").c_str()), 0);
    // Two that hold nothing are the same; two folders are no files.
    put("a.bin", "");
    put("b.bin", "");
    EXPECT_EQ(file_same(at("a.bin").c_str(), at("b.bin").c_str()), 1);
    fs::create_directories(at("folder"));
    EXPECT_EQ(file_same(at("folder").c_str(), at("folder").c_str()), 0);
}

} // namespace
