// ORION Media Center - Tests: ORION's folders, counted and copied.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/save_file.hpp"
#include "library/icon.hpp"
#include "orion/art_fetcher.hpp"
#include "orion/storage.hpp"
#include "slow_file.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <thread>

#include <sys/stat.h>
#include <unistd.h>

namespace hui
{
namespace
{

TEST(Storage, CopiesAFolderWithoutOverwriting)
{
    const std::filesystem::path root = std::filesystem::temp_directory_path() / "hui-storage";
    std::filesystem::remove_all(root);
    const auto write = [](const std::filesystem::path &file, const char *text)
    {
        std::filesystem::create_directories(file.parent_path());
        std::ofstream(file) << text;
    };
    write(root / "art/Nintendo - Nintendo DS/Chrono Trigger.png", "ds");
    write(root / "art/Sony - PlayStation 2/Dragon Ball.png", "ps2");
    write(root / "art/tried.txt", "rom-1\n");
    write(root / "usb/art/Sony - PlayStation 2/Dragon Ball.png", "mine"); // already there

    EXPECT_EQ(orion::copy_tree((root / "art").string(), (root / "usb/art").string()).copied, 2);
    std::string text;
    ASSERT_TRUE(save::read_file(
        (root / "usb/art/Nintendo - Nintendo DS/Chrono Trigger.png").string(), &text));
    EXPECT_EQ(text, "ds");
    ASSERT_TRUE(
        save::read_file((root / "usb/art/Sony - PlayStation 2/Dragon Ball.png").string(), &text));
    EXPECT_EQ(text, "mine"); // the copy there wins
    EXPECT_EQ(orion::count_files((root / "usb/art").string()), 3);
    EXPECT_EQ(orion::count_files((root / "usb/art").string(), ".png"), 2);
    EXPECT_EQ(orion::copy_tree((root / "art").string(), (root / "art").string()).copied, 0);

    write(root / "backdrops/PPSA08560.png", "x");
    write(root / "backdrops/PPSA99000.none", "");
    EXPECT_EQ(orion::remove_files((root / "backdrops").string(), ".none"), 1);
    EXPECT_EQ(orion::count_files((root / "backdrops").string()), 1);
    std::filesystem::remove_all(root);
}

// A folder of box art and the one it is copied to.
class CopyTree : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        root_ = std::filesystem::temp_directory_path() /
                ("hui-copy-tree-" + std::to_string(::getpid()));
        std::filesystem::remove_all(root_);
        from_ = (root_ / "art").string();
        to_ = (root_ / "usb/art").string();
        std::filesystem::create_directories(from_);
    }
    void TearDown() override
    {
        // The tests lock folders of theirs.
        std::error_code failed;
        for (const std::string &folder : {from_ + "/GBA", to_})
            std::filesystem::permissions(folder, std::filesystem::perms::owner_all, failed);
        std::filesystem::remove_all(root_);
    }
    static void write(const std::string &file, const std::string &text)
    {
        std::filesystem::create_directories(std::filesystem::path(file).parent_path());
        std::ofstream(file) << text;
    }
    static std::string read(const std::string &file)
    {
        std::string text;
        save::read_file(file, &text);
        return text;
    }
    // Copies them, and has something happen while it reads this file, which is
    // made for it. What happens has until then to be ready.
    orion::TreeCopy copy_while(const std::string &file, const std::function<void()> &happens)
    {
        orion::TreeCopy copy;
        std::filesystem::create_directories(std::filesystem::path(file).parent_path());
        testing::SlowFile slow(file);
        EXPECT_TRUE(slow.made()) << file;
        std::thread copying([&]() { copy = orion::copy_tree(from_, to_, nullptr, &seen_); });
        for (int tries = 0; tries < 5000 && !slow.being_read(); ++tries)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        EXPECT_TRUE(slow.being_read());
        happens();
        slow.finish("slow");
        if (then_)
            then_();
        copying.join();
        return copy;
    }

    std::atomic<int> seen_{0};
    std::function<void()> then_; // once that file has been read
    std::filesystem::path root_;
    std::string from_;
    std::string to_;
};

// An FTP server on a console is another user than ORION: it can add covers to
// the folders ORION makes for them, and take them away. A folder that was there
// is its owner's business.
TEST_F(CopyTree, MakesFoldersThatAreOpenToAnFtpServer)
{
    const auto mode = [](const std::string &folder)
    {
        struct stat info = {};
        EXPECT_EQ(::stat(folder.c_str(), &info), 0) << folder;
        return info.st_mode & 0777;
    };
    write(from_ + "/GBA/Boxarts/a.png", "a cover");
    std::filesystem::permissions(root_, std::filesystem::perms::owner_all);
    const mode_t before = ::umask(022); // what most processes run with
    EXPECT_TRUE(orion::copy_tree(from_, to_).whole);
    const std::string own = (root_ / "orion/art/picks").string();
    EXPECT_TRUE(orion::make_directories(own));
    ::umask(before);
    for (const std::string &made :
         {to_, to_ + "/GBA", to_ + "/GBA/Boxarts", (root_ / "orion").string(),
          (root_ / "orion/art").string(), own})
        EXPECT_EQ(mode(made), 0777u) << made;
    EXPECT_EQ(mode(root_.string()), 0700u);
}

// What a copy left that was cut off by the power is no picture: it is not
// copied on, and does not stay where it is in the way.
TEST_F(CopyTree, LeavesNothingUnfinishedBehind)
{
    write(from_ + "/GBA/a.png", "whole");
    write(from_ + "/GBA/.coming", "half of ano");
    write(to_ + "/GBA/.coming", "wh");
    write(to_ + "/GBA/.coming.tmp", "w");
    std::atomic<int> seen{0};
    const orion::TreeCopy copy = orion::copy_tree(from_, to_, nullptr, &seen);
    EXPECT_TRUE(copy.whole);
    EXPECT_EQ(copy.copied, 1);
    EXPECT_EQ(seen.load(), 1);
    EXPECT_EQ(read(to_ + "/GBA/a.png"), "whole");
    EXPECT_FALSE(std::filesystem::exists(to_ + "/GBA/.coming"));
    EXPECT_FALSE(std::filesystem::exists(to_ + "/GBA/.coming.tmp"));
}

// It is through with every file it counted, copied or not; a file ORION would
// not read is passed over without a word.
TEST_F(CopyTree, IsThroughWithEveryFile)
{
    write(from_ + "/GBA/a.png", "a");
    write(from_ + "/GBA/b.png", "b");
    write(from_ + "/full/GBA/a.png", "a case");
    write(from_ + "/huge.png", "");
    std::filesystem::resize_file(from_ + "/huge.png", library::kPictureFile + 1);
    write(from_ + "/large.png", "");
    std::filesystem::resize_file(from_ + "/large.png", library::kPictureFile);
    write(to_ + "/GBA/b.png", "there");
    std::atomic<int> seen{0};
    const orion::TreeCopy copy = orion::copy_tree(from_, to_, nullptr, &seen);
    EXPECT_TRUE(copy.whole);
    EXPECT_EQ(copy.copied, 3);
    EXPECT_EQ(copy.left, 0);
    EXPECT_EQ(copy.error, "");
    EXPECT_EQ(seen.load(), orion::count_files(from_));
    EXPECT_TRUE(std::filesystem::exists(to_ + "/large.png"));
    EXPECT_FALSE(std::filesystem::exists(to_ + "/huge.png"));
}

TEST_F(CopyTree, StopsWhenItIsTold)
{
    write(from_ + "/a.png", "a");
    const std::atomic<bool> stop{true};
    const orion::TreeCopy copy = orion::copy_tree(from_, to_, &stop);
    EXPECT_FALSE(copy.whole);
    EXPECT_EQ(copy.copied, 0);
    EXPECT_FALSE(std::filesystem::exists(to_));
}

// The folder it copies to may be inside of the one it copies from ("covers",
// then "covers/ORION"): that one is not copied into itself.
TEST_F(CopyTree, DoesNotCopyAFolderIntoItself)
{
    write(from_ + "/GBA/a.png", "a");
    to_ = from_ + "/ORION";
    write(to_ + "/GBA/b.png", "b");
    const orion::TreeCopy copy = orion::copy_tree(from_, to_);
    EXPECT_TRUE(copy.whole);
    EXPECT_EQ(copy.copied, 1);
    EXPECT_EQ(read(to_ + "/GBA/a.png"), "a");
    EXPECT_FALSE(std::filesystem::exists(to_ + "/ORION"));
}

// A name the other drive does not take, and a picture that cannot be read, stay
// behind alone: the others come.
TEST_F(CopyTree, OnePictureThatCannotComeKeepsNoOther)
{
    // Every folder has a longest path. This one has room below it for a short
    // name, and for none as long as the second.
    while (to_.size() < 3800)
        to_ += "/" + std::string(std::min<std::size_t>(200, 3950 - to_.size()), 'x');
    const std::string longest(250, 'b');
    write(from_ + "/a.png", "a");
    write(from_ + "/" + longest, "b");
    write(from_ + "/c.png", "c");
    std::atomic<int> seen{0};
    orion::TreeCopy copy = orion::copy_tree(from_, to_, nullptr, &seen);
    EXPECT_TRUE(copy.whole);
    EXPECT_EQ(copy.copied, 2);
    EXPECT_EQ(copy.left, 1);
    EXPECT_EQ(copy.error, "the drive does not take every file name");
    EXPECT_EQ(seen.load(), 3);
    EXPECT_EQ(read(to_ + "/c.png"), "c");
    EXPECT_FALSE(std::filesystem::exists(to_ + "/.coming"));

    if (::geteuid() == 0)
        GTEST_SKIP() << "root reads and writes everything";
    to_ = (root_ / "usb/art").string();
    std::filesystem::permissions(from_ + "/a.png", std::filesystem::perms::none);
    copy = orion::copy_tree(from_, to_);
    EXPECT_TRUE(copy.whole);
    EXPECT_EQ(copy.copied, 2);
    EXPECT_EQ(copy.left, 1);
    EXPECT_EQ(copy.error, "cannot read " + from_ + "/a.png (errno 13)");
}

// A drive that takes nothing more ends it, and so does one that is gone: what
// it holds is not known then, and must not look copied.
TEST_F(CopyTree, EndsWhereItCannotGoOn)
{
    if (::geteuid() == 0)
        GTEST_SKIP() << "root reads and writes everything";
    write(from_ + "/a.png", "a");
    write(from_ + "/GBA/b.png", "b");
    write(from_ + "/z.png", "z");
    std::filesystem::create_directories(to_);
    std::filesystem::permissions(to_, std::filesystem::perms::owner_read |
                                          std::filesystem::perms::owner_exec);
    orion::TreeCopy copy = orion::copy_tree(from_, to_);
    EXPECT_FALSE(copy.whole);
    EXPECT_EQ(copy.copied, 0);
    // GBA comes first, and its folder cannot be made.
    EXPECT_EQ(copy.error, "could not make " + to_ + "/GBA (errno 13)");
    std::filesystem::remove_all(from_ + "/GBA");
    copy = orion::copy_tree(from_, to_);
    EXPECT_FALSE(copy.whole);
    EXPECT_EQ(copy.error, "Permission denied");
    std::filesystem::permissions(to_, std::filesystem::perms::owner_all);

    write(from_ + "/GBA/b.png", "b");
    std::filesystem::permissions(from_ + "/GBA", std::filesystem::perms::none);
    copy = orion::copy_tree(from_, to_);
    EXPECT_FALSE(copy.whole);
    EXPECT_EQ(copy.error, "cannot read " + from_ + "/GBA (errno 13)");
    EXPECT_FALSE(orion::copy_tree(from_ + "/gone", to_).whole);
}

// The drive it reads is pulled out over its last folder: that was listed before,
// and no other is to come. Each picture that is left is missing alone then, and
// all of them together were taken for a few that cannot be read.
TEST_F(CopyTree, EndsWhenTheDriveItReadsIsPulledOut)
{
    write(from_ + "/GBA/a.png", "a");
    for (int i = 0; i < 300; ++i)
        write(from_ + "/SNES/z" + std::to_string(i) + ".png", "z");
    const orion::TreeCopy copy = copy_while(
        from_ + "/SNES/b.png", [&]() { std::filesystem::rename(from_, root_ / "pulled out"); });
    EXPECT_FALSE(copy.whole);
    EXPECT_EQ(copy.copied, 2);
    EXPECT_EQ(copy.left, 0);
    EXPECT_EQ(copy.error, "cannot read " + from_ + "/SNES (errno 2)");
    EXPECT_EQ(read(to_ + "/SNES/b.png"), "slow");
}

// It is there again at once: nothing is left behind for that.
TEST_F(CopyTree, AsksOnceMoreForAPictureItCannotRead)
{
    write(from_ + "/GBA/a.png", "a");
    write(from_ + "/GBA/c.png", "c");
    write(from_ + "/GBA/d.png", "d");
    then_ = [&]()
    {
        for (int tries = 0; tries < 5000 && seen_.load() < 2; ++tries)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        std::filesystem::rename(root_ / "away", from_);
    };
    const orion::TreeCopy copy =
        copy_while(from_ + "/GBA/b.png", [&]() { std::filesystem::rename(from_, root_ / "away"); });
    EXPECT_TRUE(copy.whole);
    EXPECT_EQ(copy.copied, 4);
    EXPECT_EQ(copy.left, 0);
    EXPECT_EQ(copy.error, "");
    EXPECT_EQ(seen_.load(), 4);
    EXPECT_EQ(read(to_ + "/GBA/c.png"), "c");
}

// It waits for one that cannot be read, and not for each of many.
TEST_F(CopyTree, WaitsOnceForManyItCannotRead)
{
    if (::geteuid() == 0)
        GTEST_SKIP() << "root reads and writes everything";
    for (int i = 0; i < 20; ++i)
    {
        const std::string file = from_ + "/m" + std::to_string(i) + ".png";
        write(file, "m");
        std::filesystem::permissions(file, std::filesystem::perms::none);
    }
    write(from_ + "/z.png", "z");
    const auto start = std::chrono::steady_clock::now();
    const orion::TreeCopy copy = orion::copy_tree(from_, to_);
    EXPECT_LT(std::chrono::steady_clock::now() - start, std::chrono::seconds(20)); // forty
    EXPECT_TRUE(copy.whole);
    EXPECT_EQ(copy.left, 20);
    EXPECT_EQ(copy.copied, 1);
}

// The drive it copies to is pulled out: nothing is made in the empty slot,
// where the rest of them would have gone.
TEST_F(CopyTree, EndsWhenTheDriveItWritesToIsPulledOut)
{
    // Over a folder that has some there, over one that has none yet, and over
    // the one at the top.
    for (const char *name : {"/GBA/b.png", "/SNES/b.png", "/z.png"})
    {
        std::filesystem::remove_all(root_);
        write(from_ + "/GBA/a.png", "a");
        write(from_ + "/GBA/c.png", "c");
        write(from_ + "/SNES/d.png", "d");
        write(to_ + "/there.png", "there");
        const orion::TreeCopy copy = copy_while(
            from_ + name, [&]() { std::filesystem::rename(root_ / "usb", root_ / "away"); });
        EXPECT_FALSE(copy.whole) << name;
        EXPECT_NE(copy.error, "") << name;
        EXPECT_FALSE(std::filesystem::exists(root_ / "usb")) << name;
        EXPECT_EQ(read((root_ / "away/art/GBA/a.png").string()), "a") << name;
    }
}

// Told to stop as it waits, it does.
TEST_F(CopyTree, DoesNotWaitWhenItIsToStop)
{
    if (::geteuid() == 0)
        GTEST_SKIP() << "root reads and writes everything";
    write(from_ + "/a.png", "a");
    std::filesystem::permissions(from_ + "/a.png", std::filesystem::perms::none);
    std::atomic<bool> stop{false};
    std::thread stopping(
        [&]()
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            stop = true;
        });
    const auto start = std::chrono::steady_clock::now();
    const orion::TreeCopy copy = orion::copy_tree(from_, to_, &stop);
    const auto took = std::chrono::steady_clock::now() - start;
    stopping.join();
    EXPECT_FALSE(copy.whole);
    EXPECT_EQ(copy.error, "stopped");
    EXPECT_LT(took, std::chrono::milliseconds(1900)); // it would be two seconds
}

} // namespace
} // namespace hui
