// ORION Media Center - Tests: a file a title reads as it starts, changed for one start.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../payload/launcher/start_file.h"

#include "core/save_file.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <csignal>
#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include <sys/resource.h>

namespace
{

namespace fs = std::filesystem;

// A drive that is full, for as long as this stands: no file grows past ten
// bytes.
class FullDrive
{
  public:
    FullDrive() : signal_(std::signal(SIGXFSZ, SIG_IGN))
    {
        getrlimit(RLIMIT_FSIZE, &usual_);
        rlimit full = usual_;
        full.rlim_cur = 10;
        setrlimit(RLIMIT_FSIZE, &full);
    }
    ~FullDrive()
    {
        setrlimit(RLIMIT_FSIZE, &usual_);
        std::signal(SIGXFSZ, signal_);
    }
    FullDrive(const FullDrive &) = delete;
    FullDrive &operator=(const FullDrive &) = delete;

  private:
    void (*signal_)(int);
    rlimit usual_{};
};

std::vector<std::string> &said()
{
    static std::vector<std::string> lines;
    return lines;
}

void hear(const char *format, ...)
{
    char line[512];
    va_list arguments;
    va_start(arguments, format);
    std::vsnprintf(line, sizeof(line), format, arguments);
    va_end(arguments);
    said().emplace_back(line);
}

class LaunchStartFile : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        dir_ = ::testing::TempDir() + "orion-start-file";
        fs::remove_all(dir_);
        fs::create_directories(dir_ + "/title");
        said().clear();
        put("staged.txt", "ORION's, for this start");
    }
    void TearDown() override
    {
        fs::remove_all(dir_);
    }

    void put(const std::string &name, const std::string &text) const
    {
        ASSERT_TRUE(hui::save::write_atomic(dir_ + "/" + name, text).empty());
    }
    std::string read(const std::string &name) const
    {
        std::string text;
        return hui::save::read_file(dir_ + "/" + name, &text, 16u << 20) ? text : "(not there)";
    }
    // Every file in the title's folder and what is in it.
    std::string title() const
    {
        std::vector<std::string> files;
        for (const auto &entry : fs::recursive_directory_iterator(dir_ + "/title"))
        {
            if (entry.is_regular_file())
                files.push_back(entry.path().filename().string());
        }
        std::sort(files.begin(), files.end());
        std::string all;
        for (const std::string &file : files)
            all += file + ": " + read("title/" + file) + "\n";
        return all;
    }
    // One start's file. It points into what the fixture keeps, which stays
    // where it is as the next one is made.
    std::unique_ptr<start_file_t> one(const std::string &name = "title/args.txt")
    {
        if (path_ != dir_ + "/" + name)
            path_ = dir_ + "/" + name;
        if (staged_.empty())
            staged_ = dir_ + "/staged.txt";
        auto file = std::make_unique<start_file_t>();
        file->staged = staged_.c_str();
        file->path = path_.c_str();
        return file;
    }

    std::string dir_;
    std::string path_;
    std::string staged_;
};

TEST_F(LaunchStartFile, IsTheStagedOneForOneStart)
{
    put("title/args.txt", "the player's");
    const auto file = one();
    ASSERT_EQ(start_file_put(file.get(), 0, hear), 1);
    EXPECT_EQ(title(), "args.txt: ORION's, for this start\nargs.txt.orion-backup: the player's\n");
    start_file_back(file.get(), hear);
    EXPECT_EQ(title(), "args.txt: the player's\n");
    // Once is enough: the same game started again has the same file there, and
    // that one is not the first start's to take away.
    const auto again = one();
    ASSERT_EQ(start_file_put(again.get(), 0, hear), 1);
    start_file_back(file.get(), hear);
    EXPECT_EQ(title(), "args.txt: ORION's, for this start\nargs.txt.orion-backup: the player's\n");
    start_file_back(again.get(), hear);
    EXPECT_EQ(title(), "args.txt: the player's\n");
}

// Where there was none, there is none afterwards, whether the title took it
// away itself, as PS5SX2 does with its note, or not.
TEST_F(LaunchStartFile, LeavesNothingWhereThereWasNothing)
{
    auto file = one();
    ASSERT_EQ(start_file_put(file.get(), 0, hear), 1);
    EXPECT_EQ(title(), "args.txt: ORION's, for this start\nargs.txt.orion-absent: \n");
    start_file_back(file.get(), hear);
    EXPECT_EQ(title(), "");
    file = one();
    ASSERT_EQ(start_file_put(file.get(), 0, hear), 1);
    fs::remove(path_);
    start_file_back(file.get(), hear);
    EXPECT_EQ(title(), "");
}

// The next start's file is not this one's to take away; what was there before
// both comes back after that one.
TEST_F(LaunchStartFile, ALaterStartsIsLeftToIt)
{
    put("title/args.txt", "the player's");
    const auto file = one();
    ASSERT_EQ(start_file_put(file.get(), 0, hear), 1);
    put("staged.txt", "ORION's, for the next start");
    auto next = std::make_unique<start_file_t>();
    next->staged = file->staged;
    next->path = file->path;
    ASSERT_EQ(start_file_put(next.get(), 0, hear), 1);
    start_file_back(file.get(), hear);
    EXPECT_EQ(title(),
              "args.txt: ORION's, for the next start\nargs.txt.orion-backup: the player's\n");
    start_file_back(next.get(), hear);
    EXPECT_EQ(title(), "args.txt: the player's\n");
}

// Nothing is changed by a start that cannot be: no staged copy, one that is
// too long, or a place that is not there.
TEST_F(LaunchStartFile, ChangesNothingWhereItCannot)
{
    put("title/args.txt", "the player's");
    put("staged.txt", std::string(START_FILE_MAX, 'x'));
    auto file = one();
    EXPECT_EQ(start_file_put(file.get(), 0, hear), 0);
    fs::remove(dir_ + "/staged.txt");
    EXPECT_EQ(start_file_put(file.get(), 0, hear), 0);
    start_file_back(file.get(), hear);
    EXPECT_EQ(title(), "args.txt: the player's\n");
    put("staged.txt", std::string(START_FILE_MAX - 1, 'x'));
    EXPECT_EQ(start_file_put(file.get(), 0, hear), 1);
    file = one("title/data/logs/launch.txt");
    EXPECT_EQ(start_file_put(file.get(), 0, hear), 0);
    EXPECT_FALSE(fs::exists(dir_ + "/title/data"));
    // A note's folders are made: the emulator would make them at its first run.
    EXPECT_EQ(start_file_put(file.get(), 1, hear), 1);
    EXPECT_EQ(read("title/data/logs/launch.txt").size(), START_FILE_MAX - 1u);
    start_file_back(file.get(), hear);
    EXPECT_EQ(read("title/data/logs/launch.txt"), "(not there)");
    EXPECT_FALSE(said().empty());
    for (const std::string &line : said())
        EXPECT_EQ(line.find('%'), std::string::npos) << line;
}

// A full drive takes a part of a file, and says so only then. The title has
// its own again at once: half a note is not known for ORION's later, and
// Mariachii opens the last game for one that is empty.
TEST_F(LaunchStartFile, AFullDriveLeavesTheTitlesOwn)
{
    const auto on_a_full_drive = [&]()
    {
        const auto file = one();
        const FullDrive full;
        return start_file_put(file.get(), 0, hear);
    };
    put("title/args.txt", "the player's");
    EXPECT_EQ(on_a_full_drive(), 0);
    EXPECT_EQ(title(), "args.txt: the player's\n");
    // Where there was none, there is none.
    fs::remove(path_);
    EXPECT_EQ(on_a_full_drive(), 0);
    EXPECT_EQ(title(), "");
    // The original was aside already, from a start that was cut short.
    put("title/args.txt", "the player's");
    ASSERT_EQ(start_file_put(one().get(), 0, hear), 1);
    EXPECT_EQ(on_a_full_drive(), 0);
    EXPECT_EQ(title(), "args.txt: the player's\n");
}

// The console went off during a game. ORION sees that by what is left beside
// the file, and the next helper puts it back: only a file that is still as
// ORION staged it.
TEST_F(LaunchStartFile, OfAStartThatWasCutShortIsPutBackLater)
{
    put("title/args.txt", "the player's");
    ASSERT_EQ(start_file_put(one().get(), 0, hear), 1);
    start_file_left(one().get(), hear);
    EXPECT_EQ(title(), "args.txt: the player's\n");
    // There was none before, and the title took its note away or did not.
    fs::remove(path_);
    ASSERT_EQ(start_file_put(one().get(), 0, hear), 1);
    start_file_left(one().get(), hear);
    EXPECT_EQ(title(), "");
    ASSERT_EQ(start_file_put(one().get(), 0, hear), 1);
    fs::remove(path_);
    start_file_left(one().get(), hear);
    EXPECT_EQ(title(), "");
    // Written by somebody else since: it stays, whatever is staged by now.
    ASSERT_EQ(start_file_put(one().get(), 0, hear), 1);
    put("title/args.txt", "the title's own");
    start_file_left(one().get(), hear);
    EXPECT_EQ(read("title/args.txt"), "the title's own");
    fs::remove(dir_ + "/staged.txt");
    start_file_left(one().get(), hear);
    EXPECT_EQ(read("title/args.txt"), "the title's own");
}

} // namespace
