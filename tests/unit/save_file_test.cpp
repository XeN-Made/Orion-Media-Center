// ORION Media Center - Save container and atomic write tests.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/save_file.hpp"
#include "core/settings.hpp"

#include <gtest/gtest.h>

#include <sys/stat.h>
#include <unistd.h>

#include <filesystem>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>

namespace
{

using hui::save::Kind;

TEST(SaveFile, LeavesFilesAndFoldersOpenToAnFtpServer)
{
    const std::string root = ::testing::TempDir() + "hui-open-up";
    hui::save::remove_tree(root);
    const mode_t before = ::umask(022); // what most processes run with
    ASSERT_TRUE(hui::save::ensure_directory(root));
    ASSERT_TRUE(hui::save::write_atomic(root + "/keys.txt", "k").empty());
    struct stat info = {};
    ASSERT_EQ(::stat(root.c_str(), &info), 0);
    EXPECT_EQ(info.st_mode & 07777, 0777u);
    ASSERT_EQ(::stat((root + "/keys.txt").c_str(), &info), 0);
    EXPECT_EQ(info.st_mode & 07777, 0666u);

    // A tree made before: shut, then opened up; a link is left alone.
    ASSERT_EQ(::mkdir((root + "/art").c_str(), 0700), 0);
    ASSERT_TRUE(hui::save::write_atomic(root + "/art/a.png", "png").empty());
    ASSERT_EQ(::chmod((root + "/art/a.png").c_str(), 0600), 0);
    ASSERT_EQ(::chmod((root + "/keys.txt").c_str(), 0644), 0);
    ASSERT_EQ(::symlink("/etc/hostname", (root + "/art/link").c_str()), 0);
    EXPECT_EQ(hui::save::open_up_tree(root), 4); // every entry: root, art, a.png, keys.txt
    ASSERT_EQ(::stat((root + "/art").c_str(), &info), 0);
    EXPECT_EQ(info.st_mode & 07777, 0777u);
    ASSERT_EQ(::stat((root + "/art/a.png").c_str(), &info), 0);
    EXPECT_EQ(info.st_mode & 07777, 0666u);
    int failed = -1;
    EXPECT_EQ(hui::save::open_up_tree(root, &failed), 4); // set again, whatever they read as
    EXPECT_EQ(failed, 0);
    ASSERT_EQ(::chmod((root + "/art").c_str(), 0700), 0);
    ASSERT_EQ(::chmod((root + "/art/a.png").c_str(), 0600), 0);
    EXPECT_EQ(hui::save::open_up_tree(root, &failed, false), 2); // the folders alone
    EXPECT_EQ(failed, 0);
    ASSERT_EQ(::stat((root + "/art").c_str(), &info), 0);
    EXPECT_EQ(info.st_mode & 07777, 0777u);
    ASSERT_EQ(::stat((root + "/art/a.png").c_str(), &info), 0);
    EXPECT_EQ(info.st_mode & 07777, 0600u);
    EXPECT_EQ(hui::save::open_up_tree("relative/path"), 0);
    EXPECT_EQ(hui::save::open_up_tree("/"), 0);
    ::umask(before);
    hui::save::remove_tree(root);
}

// One step of a path: what is there already is as good, and stays as it is.
TEST(SaveFile, MakesOneFolderOfAPath)
{
    const std::string root = ::testing::TempDir() + "hui-one-folder";
    hui::save::remove_tree(root);
    ASSERT_TRUE(hui::save::make_directory(root));
    ASSERT_EQ(::chmod(root.c_str(), 0700), 0);
    EXPECT_TRUE(hui::save::make_directory(root));
    struct stat info = {};
    ASSERT_EQ(::stat(root.c_str(), &info), 0);
    EXPECT_EQ(info.st_mode & 07777, 0700u);
    errno = 0;
    EXPECT_FALSE(hui::save::make_directory(root + "/none/below"));
    EXPECT_EQ(errno, ENOENT);
    ASSERT_TRUE(hui::save::write_atomic(root + "/file", "in the way").empty());
    EXPECT_TRUE(hui::save::make_directory(root + "/file")); // the one that needs a folder says so
    EXPECT_FALSE(hui::save::ensure_directory(root + "/file"));
    hui::save::remove_tree(root);
}

TEST(SaveFile, Crc32MatchesReferenceVector)
{
    EXPECT_EQ(hui::save::crc32("123456789"), 0xcbf43926u);
    EXPECT_EQ(hui::save::crc32(""), 0u);
}

TEST(SaveFile, RoundTripsPayloadAndVersion)
{
    const std::string payload("game\0state", 10);
    const std::string encoded = hui::save::encode(Kind::game, 3, payload);
    const auto decoded = hui::save::decode(Kind::game, encoded);
    ASSERT_TRUE(decoded.ok) << decoded.error;
    EXPECT_EQ(decoded.version, 3);
    EXPECT_EQ(decoded.payload, payload);
}

TEST(SaveFile, RejectsCorruptionTruncationKindAndTrailingBytes)
{
    const std::string encoded = hui::save::encode(Kind::settings, 1, "volume=7");
    std::string flipped = encoded;
    flipped[14] ^= 0x01;
    EXPECT_FALSE(hui::save::decode(Kind::settings, flipped).ok);
    EXPECT_FALSE(hui::save::decode(Kind::settings, encoded.substr(0, encoded.size() - 1)).ok);
    EXPECT_FALSE(hui::save::decode(Kind::settings, encoded + "x").ok);
    EXPECT_FALSE(hui::save::decode(Kind::stats, encoded).ok);
    EXPECT_FALSE(hui::save::decode(Kind::settings, "HUIL").ok);
    EXPECT_FALSE(hui::save::decode(Kind::settings, "").ok);
}

TEST(SaveFile, WritesAtomicallyAndReadsBack)
{
    char directory[] = "/tmp/hui-save-XXXXXX";
    ASSERT_NE(mkdtemp(directory), nullptr);
    const std::string root = std::string(directory) + "/data";
    ASSERT_TRUE(hui::save::ensure_directory(root));
    ASSERT_TRUE(hui::save::ensure_directory(root));
    const std::string path = root + "/settings.bin";

    EXPECT_EQ(hui::save::write_atomic(path, "first"), "");
    EXPECT_EQ(hui::save::write_atomic(path, "second"), "");
    std::string data;
    ASSERT_TRUE(hui::save::read_file(path, &data));
    EXPECT_EQ(data, "second");
    EXPECT_NE(access((path + ".tmp").c_str(), F_OK), 0);
    EXPECT_FALSE(hui::save::read_file(root + "/missing.bin", &data));
    EXPECT_FALSE(hui::save::read_file(path, &data, 3));

    unlink(path.c_str());
    rmdir(root.c_str());
    rmdir(directory);
}

// The home screen's picture of a game, which two threads bring as ORION
// opens: the later one found the file it had written beside it gone, and took
// the finished one away. The game kept its small picture until the next start.
TEST(SaveFile, TwoWritersOfOneFileTakeTurns)
{
    char directory[] = "/tmp/hui-save-XXXXXX";
    ASSERT_NE(mkdtemp(directory), nullptr);
    const std::string path = std::string(directory) + "/icon.png";
    constexpr int kWriters = 4;
    std::vector<std::string> pictures;
    for (int i = 0; i < kWriters; ++i)
        pictures.emplace_back(static_cast<std::size_t>(3000 * (i + 1)), static_cast<char>('a' + i));
    for (int round = 0; round < 25; ++round)
    {
        std::vector<std::string> errors(kWriters);
        std::vector<std::thread> writers;
        for (int i = 0; i < kWriters; ++i)
            writers.emplace_back(
                [&, i]()
                {
                    const auto at = static_cast<std::size_t>(i);
                    errors[at] = hui::save::write_atomic(path, pictures[at]);
                });
        for (std::thread &writer : writers)
            writer.join();
        EXPECT_EQ(errors, std::vector<std::string>(kWriters)) << round;
        std::string data;
        ASSERT_TRUE(hui::save::read_file(path, &data)) << round;
        EXPECT_EQ(std::count(pictures.begin(), pictures.end(), data), 1) << round; // a whole one
        EXPECT_NE(access((path + ".tmp").c_str(), F_OK), 0);
    }
    EXPECT_EQ(hui::save::list_directory(directory).size(), 1u);
    EXPECT_TRUE(hui::save::remove_tree(directory));
}

// What was there was deleted before a second try, and nothing was left when
// that failed as well: of the settings, had it been those.
TEST(SaveFile, WhatIsThereStaysUntilAnotherTakesItsPlace)
{
    char directory[] = "/tmp/hui-save-XXXXXX";
    ASSERT_NE(mkdtemp(directory), nullptr);
    const std::string root = directory;
    const std::string path = root + "/settings.bin";
    const auto now_there = [&path]()
    {
        std::string data;
        return hui::save::read_file(path, &data) ? data : std::string("nothing");
    };
    ASSERT_EQ(hui::save::write_atomic(path, "the player's"), "");
    // The new one is not there any more.
    EXPECT_EQ(hui::save::take_place(root + "/gone.tmp", path),
              "rename: " + hui::save::error_text(ENOENT));
    EXPECT_EQ(now_there(), "the player's");
    // It cannot be moved here, as it lies on another file system (on a PC
    // whose /tmp and /dev/shm are one, it can).
    char elsewhere[] = "/dev/shm/hui-save-XXXXXX";
    ASSERT_NE(mkdtemp(elsewhere), nullptr);
    const std::string far = std::string(elsewhere) + "/settings.bin.tmp";
    ASSERT_EQ(hui::save::write_atomic(far, "a new one"), "");
    const std::string error = hui::save::take_place(far, path);
    EXPECT_EQ(now_there(), error.empty() ? "a new one" : "the player's");
    EXPECT_NE(access(far.c_str(), F_OK), 0); // nothing is left lying about
    EXPECT_EQ(hui::save::list_directory(root).size(), 1u);
    // A file beside it takes the place.
    ASSERT_EQ(hui::save::write_atomic(root + "/next", "the next"), "");
    EXPECT_EQ(hui::save::take_place(root + "/next", path), "");
    EXPECT_EQ(now_there(), "the next");
    // A folder of that name is no file to put aside.
    const std::string folder = root + "/folder";
    ASSERT_TRUE(hui::save::ensure_directory(folder));
    ASSERT_EQ(hui::save::write_atomic(folder + "/inside", "x"), "");
    EXPECT_NE(hui::save::write_atomic(folder, "y"), "");
    EXPECT_EQ(access((folder + "/inside").c_str(), F_OK), 0);
    EXPECT_EQ(hui::save::list_directory(root).size(), 2u);
    EXPECT_TRUE(hui::save::remove_tree(root));
    EXPECT_TRUE(hui::save::remove_tree(elsewhere));
}

TEST(Settings, RoundTripsEveryField)
{
    hui::Settings settings;
    settings.music_volume = 3;
    settings.sfx_volume = 9;
    settings.ui_volume = 1;
    settings.reduced_motion = true;
    settings.swap_confirm = true;
    settings.show_fps = true;
    settings.haptics = false;
    settings.light_bar = false;
    settings.resolution = 1;
    settings.hint_size = 2;
    settings.concept_index = 7;
    settings.title_volume = 9;
    hui::Settings read;
    ASSERT_TRUE(hui::decode_settings(hui::encode_settings(settings), &read));
    EXPECT_EQ(read.music_volume, 3);
    EXPECT_EQ(read.sfx_volume, 9);
    EXPECT_EQ(read.ui_volume, 1);
    EXPECT_TRUE(read.reduced_motion);
    EXPECT_TRUE(read.swap_confirm);
    EXPECT_TRUE(read.show_fps);
    EXPECT_FALSE(read.haptics);
    EXPECT_FALSE(read.light_bar);
    EXPECT_EQ(read.resolution, 1);
    EXPECT_EQ(read.hint_size, 2);
    EXPECT_EQ(read.concept_index, 7);
    EXPECT_EQ(read.title_volume, 9);
    EXPECT_FLOAT_EQ(hui::Settings::gain(10), 1.0f);
    EXPECT_FLOAT_EQ(hui::Settings::gain(0), 0.0f);
}

// A file from before the title music volume (version 1) still reads, the
// new volume at its default.
TEST(Settings, ReadsTheFormatBeforeTitleVolume)
{
    hui::Settings settings;
    settings.music_volume = 3;
    std::string data = hui::encode_settings(settings);
    data[0] = 1;     // version 1
    data.pop_back(); // which had no title volume
    hui::Settings read;
    ASSERT_TRUE(hui::decode_settings(data, &read));
    EXPECT_EQ(read.music_volume, 3);
    EXPECT_EQ(read.title_volume, hui::Settings{}.title_volume);
}

TEST(Settings, ClampsOutOfRangeValuesAndRejectsGarbage)
{
    std::string data = hui::encode_settings(hui::Settings{});
    data[1] = 99;  // music volume
    data[9] = 99;  // resolution
    data[10] = 99; // hint size
    hui::Settings read;
    ASSERT_TRUE(hui::decode_settings(data, &read));
    EXPECT_EQ(read.music_volume, 10);
    EXPECT_EQ(read.resolution, hui::Settings::kResolutionCount - 1);
    EXPECT_EQ(read.hint_size, 2);

    hui::Settings untouched;
    untouched.music_volume = 2;
    EXPECT_FALSE(hui::decode_settings("", &untouched));
    EXPECT_FALSE(hui::decode_settings(data.substr(0, 5), &untouched));
    data[0] = 77; // unknown version
    EXPECT_FALSE(hui::decode_settings(data, &untouched));
    EXPECT_EQ(untouched.music_volume, 2);
}

// One dated ahead was written before the clock was put right: a list of that
// kind was not read again until that day came.
TEST(SaveFile, TellsARecentFileFromOneDatedFarAhead)
{
    const std::string file = ::testing::TempDir() + "hui-recent.txt";
    std::filesystem::remove(file);
    EXPECT_FALSE(hui::save::is_recent(file, 3600));
    ASSERT_TRUE(hui::save::write_atomic(file, "text").empty());
    const auto written = [&file](int minutes_ago)
    {
        std::filesystem::last_write_time(file, std::filesystem::file_time_type::clock::now() -
                                                   std::chrono::minutes(minutes_ago));
        return hui::save::is_recent(file, 3600);
    };
    EXPECT_TRUE(written(0));
    EXPECT_TRUE(written(58));
    EXPECT_FALSE(written(62));
    EXPECT_TRUE(written(-58));
    EXPECT_FALSE(written(-62));
    std::filesystem::remove(file);
}

TEST(SaveFile, PutsAnErrorIntoWords)
{
    EXPECT_FALSE(hui::save::error_text(ENOENT).empty());
    EXPECT_NE(hui::save::error_text(ENOENT), hui::save::error_text(EACCES));
    // A number that is no error still gets words, not a crash.
    EXPECT_FALSE(hui::save::error_text(987654).empty());
}

// ".." leads out of a path. Two dots in a name are only that.
TEST(SaveFile, TellsAPathThatGoesUpFromANameWithDots)
{
    for (const char *path : {"..", "../a", "/data/../system", "/data/..", "a/../../b"})
        EXPECT_TRUE(hui::save::goes_up(path)) << path;
    for (const char *path :
         {"", "/", ".", "a", "/mnt/usb0/Wait... What", "/data/..hidden/a", "/data/a../b", "..."})
        EXPECT_FALSE(hui::save::goes_up(path)) << path;
}

TEST(SaveFile, RemovesATreeWithDotsInItsNames)
{
    const std::filesystem::path root = std::filesystem::temp_directory_path() / "hui-remove-dots";
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root / "stage/Wait... What/data..");
    hui::save::write_atomic((root / "stage/Wait... What/data../eboot.bin").string(), "eboot");
    EXPECT_EQ(hui::save::open_up_tree((root / "stage/Wait... What").string()), 3);
    EXPECT_TRUE(hui::save::remove_tree((root / "stage").string()));
    EXPECT_FALSE(std::filesystem::exists(root / "stage"));
    std::filesystem::remove_all(root);
}

TEST(SaveFile, RemovesATreeButNothingOutsideIt)
{
    const std::filesystem::path root = std::filesystem::temp_directory_path() / "hui-remove-tree";
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root / "stage/assets/audio");
    std::filesystem::create_directories(root / "keep");
    hui::save::write_atomic((root / "stage/eboot.bin").string(), "eboot");
    hui::save::write_atomic((root / "stage/assets/audio/song.ogg").string(), "ogg");
    hui::save::write_atomic((root / "keep/log.txt").string(), "log");
    EXPECT_TRUE(hui::save::remove_tree((root / "stage").string()));
    EXPECT_FALSE(std::filesystem::exists(root / "stage"));
    EXPECT_TRUE(std::filesystem::exists(root / "keep/log.txt"));
    EXPECT_TRUE(hui::save::remove_tree((root / "stage").string())); // already gone
    EXPECT_FALSE(hui::save::remove_tree("relative/path"));
    EXPECT_FALSE(hui::save::remove_tree("/"));
    EXPECT_FALSE(hui::save::remove_tree((root / "keep/../keep").string()));
    EXPECT_TRUE(std::filesystem::exists(root / "keep/log.txt"));
    std::filesystem::remove_all(root);
}

TEST(SaveFile, ListFilesPrefersTheIndex)
{
    const std::string dir = ::testing::TempDir() + "hui_list_files";
    ASSERT_TRUE(hui::save::ensure_directory(dir));
    ::unlink((dir + "/index.txt").c_str());
    ASSERT_EQ(hui::save::write_atomic(dir + "/b.wav", "x"), "");
    ASSERT_EQ(hui::save::write_atomic(dir + "/a.wav", "x"), "");
    std::vector<std::string> listed = hui::save::list_files(dir);
    std::sort(listed.begin(), listed.end());
    EXPECT_EQ(listed, (std::vector<std::string>{"a.wav", "b.wav"}));

    ASSERT_EQ(hui::save::write_atomic(dir + "/index.txt", "one.ogg\r\ntwo.ogg\n\n../x\n"), "");
    EXPECT_EQ(hui::save::list_files(dir), (std::vector<std::string>{"one.ogg", "two.ogg"}));
    EXPECT_TRUE(hui::save::list_files(dir + "/missing").empty());
}

TEST(SaveFile, ListsADirectorySortedWithItsFolders)
{
    const std::string dir = std::string(HUI_SOURCE_DIR) + "/tests/fixtures/library/homebrew";
    const std::vector<hui::save::DirectoryEntry> entries = hui::save::list_directory(dir);
    ASSERT_GE(entries.size(), 10u);
    EXPECT_TRUE(std::is_sorted(entries.begin(), entries.end(),
                               [](const auto &a, const auto &b) { return a.name < b.name; }));
    const auto find = [&](const std::string &name)
    {
        return std::find_if(entries.begin(), entries.end(),
                            [&](const auto &entry) { return entry.name == name; });
    };
    ASSERT_NE(find("PPSA90101"), entries.end());
    EXPECT_TRUE(find("PPSA90101")->directory);
    ASSERT_NE(find("readme.txt"), entries.end());
    EXPECT_FALSE(find("readme.txt")->directory);
    EXPECT_EQ(find("."), entries.end());
    EXPECT_EQ(find(".."), entries.end());
    EXPECT_TRUE(hui::save::list_directory(dir + "/missing").empty());
}

// A drive's bin and indexes, as the computers it was in name them: no one's
// games are in there.
TEST(SaveFile, KnowsTheFoldersAComputerKeepsForItself)
{
    using hui::save::is_computers_own;
    for (const char *folder :
         {"$RECYCLE.BIN", "$Recycle.Bin", "System Volume Information", "#recycle", "@Recycle",
          "@eaDir", ".Trashes", ".Spotlight-V100", "lost+found"})
        EXPECT_TRUE(is_computers_own(folder)) << folder;
    for (const char *folder :
         {"", ".", "RECYCLE", "Recycle Bay", "System", "$RECYCLE.BIN2", "roms", ".hidden", "@home"})
        EXPECT_FALSE(is_computers_own(folder)) << folder;
}

} // namespace
