// ORION Media Center - Tests: the folder of a game that is one, erased with all that is in it.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/folder_delete.hpp"

#include "core/save_file.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <cerrno>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include <sys/stat.h>
#include <unistd.h>

namespace
{

namespace fs = std::filesystem;
using hui::library::Erased;
using hui::orion::FolderDelete;
using hui::orion::may_be_erased;

// Which folders may be erased is asked of their paths alone. Never test it by
// erasing one: a mistake in the rule would cost the PC the tests run on.
TEST(FolderDeleteRule, AGamesFolderIsBelowTheTopOfItsDrive)
{
    for (const char *folder :
         {"/mnt/usb0/Reef", "/mnt/usb0/PS3/Reef", "/mnt/ext1/games/Wait... What", "/data/Reef",
          "/data/homebrew/PPSA99303/rpcs3/games/Reef", "/user/data/Reef", "/mnt/usb0/.hidden"})
        EXPECT_TRUE(may_be_erased(folder)) << folder;
    for (const char *folder : {"",
                               "/",
                               "//",
                               "/data",
                               "/data/",
                               "/user",
                               "/user/data",
                               "/mnt",
                               "/mnt/usb0",
                               "/mnt/ext1",
                               "/mnt/usb0/",
                               "/mnt/c",
                               "/home/player",
                               "Reef",
                               "PS3/Reef/more",
                               "./PS3/Reef",
                               "/mnt/usb0/PS3/",
                               "/mnt/usb0//Reef",
                               "/mnt/usb0/PS3/..",
                               "/mnt/usb0/../usb1",
                               "/mnt/usb0/PS3/../../usb1/Reef",
                               "/mnt/usb0/./Reef",
                               "/mnt/usb0/PS3/."})
        EXPECT_FALSE(may_be_erased(folder)) << folder;
}

class FolderDeletes : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        root_ = ::testing::TempDir() + "orion-folder-delete-" + std::to_string(::getpid());
        fs::remove_all(root_);
    }
    void TearDown() override
    {
        for (const std::string &folder : closed_)
            ::chmod(folder.c_str(), 0755);
        fs::remove_all(root_);
    }
    // Every deletion of these tests: in their own folder, or not at all.
    Erased erase(const std::string &folder, const std::string &last,
                 const std::atomic<bool> *stop = nullptr) const
    {
        if (folder.starts_with(root_ + "/"))
            return hui::orion::erase_folder(folder, last, stop);
        ADD_FAILURE() << folder << " is not the tests' own";
        return {};
    }
    static void put(const std::string &path)
    {
        fs::create_directories(fs::path(path).parent_path());
        ASSERT_TRUE(hui::save::write_atomic(path, "bytes").empty()) << path;
    }
    // A PS3 disc's folder: seven files, one of them hidden, and an empty folder.
    std::string a_game(const std::string &name) const
    {
        const std::string folder = root_ + "/" + name;
        for (const char *file :
             {"PS3_DISC.SFB", ".origin", "PS3_GAME/PARAM.SFO", "PS3_GAME/ICON0.PNG",
              "PS3_GAME/USRDIR/EBOOT.BIN", "PS3_GAME/USRDIR/media/one.bin",
              "PS3_GAME/USRDIR/media/deep/two.bin"})
            put(folder + "/" + file);
        fs::create_directories(folder + "/PS3_UPDATE");
        return folder;
    }
    static std::string start(const std::string &folder)
    {
        return folder + "/PS3_GAME/PARAM.SFO";
    }
    // Nothing in it can be erased (r-x), or it cannot even be read.
    void close(const std::string &folder, mode_t mode)
    {
        ASSERT_EQ(::chmod(folder.c_str(), mode), 0);
        closed_.push_back(folder);
    }

    std::string root_;
    std::vector<std::string> closed_;
};

TEST_F(FolderDeletes, AGameGoesWithAllThatIsInItsFolder)
{
    const std::string game = a_game("Reef");
    const std::string beside = a_game("Reef 2");
    const Erased gone = erase(game, start(game));
    EXPECT_EQ(gone.failed, "");
    EXPECT_EQ(gone.error, 0);
    EXPECT_EQ(gone.files, 7);
    EXPECT_FALSE(fs::exists(game));
    EXPECT_TRUE(fs::exists(start(beside)));
    EXPECT_TRUE(fs::exists(beside + "/PS3_GAME/USRDIR/media/deep/two.bin"));
}

// A link is a name: what it stands for is somebody else's.
TEST_F(FolderDeletes, ALinkGoesAndWhatItPointsToStays)
{
    const std::string game = a_game("Reef");
    put(root_ + "/saves/one.sav");
    fs::create_directory_symlink(root_ + "/saves", game + "/PS3_GAME/USRDIR/saves");
    fs::create_symlink(root_ + "/saves/one.sav", game + "/PS3_GAME/one.sav");
    const Erased gone = erase(game, start(game));
    EXPECT_EQ(gone.failed, "");
    EXPECT_FALSE(fs::exists(game));
    EXPECT_TRUE(fs::exists(root_ + "/saves/one.sav"));
}

// The game's own folder can be a link: the game goes, and the link.
TEST_F(FolderDeletes, AGameReachedThroughALinkGoes)
{
    const std::string game = a_game("kept/Reef");
    fs::create_directories(root_ + "/PS3");
    const std::string link = root_ + "/PS3/Reef";
    fs::create_directory_symlink(game, link);
    const Erased gone = erase(link, start(link));
    EXPECT_EQ(gone.failed, "");
    EXPECT_EQ(gone.files, 7);
    EXPECT_FALSE(fs::is_symlink(link));
    EXPECT_TRUE(fs::is_empty(game));
}

// Where a file cannot be erased, or a folder not be read, the game is still
// listed: what starts it goes last. Then it can be deleted again.
TEST_F(FolderDeletes, WhatStartsTheGameGoesLast)
{
    if (::geteuid() == 0)
        GTEST_SKIP() << "nothing is closed to root";
    const std::string game = a_game("Reef");
    const std::string media = game + "/PS3_GAME/USRDIR/media";
    close(media, 0555);
    Erased gone = erase(game, start(game));
    EXPECT_EQ(gone.failed, media + "/one.bin");
    EXPECT_EQ(gone.error, EACCES);
    EXPECT_TRUE(fs::exists(start(game)));
    close(media, 0);
    gone = erase(game, start(game));
    EXPECT_EQ(gone.failed, media);
    EXPECT_EQ(gone.error, EACCES);
    EXPECT_TRUE(fs::exists(start(game)));
    close(media, 0755);
    gone = erase(game, start(game));
    EXPECT_EQ(gone.failed, "");
    EXPECT_FALSE(fs::exists(game));
}

// A drive that takes capitals for small letters lists the file as it was
// written, and the game may be known by the other spelling. (Such a drive is
// made here with links of the other names.)
TEST_F(FolderDeletes, WhatStartsTheGameIsKnownHoweverItIsSpelled)
{
    if (::geteuid() == 0)
        GTEST_SKIP() << "nothing is closed to root";
    const std::string game = a_game("Reef");
    fs::create_symlink("PARAM.SFO", game + "/PS3_GAME/param.sfo");
    fs::create_directory_symlink("PS3_GAME", game + "/ps3_game");
    const std::string media = game + "/PS3_GAME/USRDIR/media";
    close(media, 0555);
    const Erased gone = erase(game, game + "/ps3_game/param.sfo");
    EXPECT_EQ(gone.failed, media + "/one.bin");
    EXPECT_TRUE(fs::exists(start(game)));
    EXPECT_TRUE(fs::is_symlink(game + "/PS3_GAME/param.sfo"));
}

// The folder can be the one thing that cannot go: it is named, and empty.
TEST_F(FolderDeletes, AFolderThatCannotGoIsNamed)
{
    if (::geteuid() == 0)
        GTEST_SKIP() << "nothing is closed to root";
    const std::string game = a_game("shelf/Reef");
    close(root_ + "/shelf", 0555);
    const Erased gone = erase(game, start(game));
    EXPECT_EQ(gone.files, 7);
    EXPECT_EQ(gone.failed, game);
    EXPECT_EQ(gone.error, EACCES);
    EXPECT_TRUE(fs::is_empty(game));
}

// The rule is asked before anything is touched, and so is the file that
// starts the game: in another folder, or not there, it is another game's.
TEST_F(FolderDeletes, NothingIsTouchedWhereTheGameIsNotTheOneAskedAbout)
{
    const std::string game = a_game("Reef");
    const std::string beside = a_game("Reef 2");
    struct
    {
        std::string folder, last, failed;
        int error;
    } const cases[] = {
        {game + "/", game + "//PS3_GAME/PARAM.SFO", game + "/", EINVAL},
        {root_ + "/Reef 2/../Reef", root_ + "/Reef 2/../Reef/PS3_GAME/PARAM.SFO",
         root_ + "/Reef 2/../Reef", EINVAL},
        {game, start(beside), game, EINVAL},
        {game, game, game, EINVAL},
        {game, game + "/PS3_GAME/GONE.SFO", game + "/PS3_GAME/GONE.SFO", ENOENT},
        {root_ + "/Gone", start(root_ + "/Gone"), start(root_ + "/Gone"), ENOENT},
    };
    for (const auto &one : cases)
    {
        const Erased gone = erase(one.folder, one.last);
        EXPECT_EQ(gone.files, 0) << one.folder;
        EXPECT_EQ(gone.failed, one.failed);
        EXPECT_EQ(gone.error, one.error) << one.folder << " " << one.last;
    }
    for (const std::string &folder : {game, beside})
    {
        EXPECT_TRUE(fs::exists(start(folder)));
        EXPECT_TRUE(fs::exists(folder + "/PS3_GAME/USRDIR/media/deep/two.bin"));
    }
}

TEST_F(FolderDeletes, ItStopsWhenItIsTold)
{
    const std::string game = a_game("Reef");
    const std::atomic<bool> stop{true};
    const Erased gone = erase(game, start(game), &stop);
    EXPECT_EQ(gone.files, 0);
    EXPECT_EQ(gone.error, EINTR);
    EXPECT_TRUE(fs::exists(game + "/PS3_GAME/USRDIR/EBOOT.BIN"));
}

// One after another, each told of once, in turn; the next can be added
// whenever.
TEST_F(FolderDeletes, SeveralGamesGoOneAfterAnother)
{
    FolderDelete deletes;
    EXPECT_FALSE(deletes.take());
    EXPECT_TRUE(deletes.games().empty());
    const auto add = [&](const std::string &name)
    {
        const std::string folder = root_ + "/" + name;
        deletes.add({"id " + name, name, folder, start(folder)});
    };
    for (const char *name : {"Reef", "Vale", "Kiln"})
        a_game(name);
    add("Reef");
    add("Vale");
    add("Gone"); // its drive was unplugged since
    add("Kiln");
    deletes.wait();
    EXPECT_TRUE(deletes.games().empty());
    for (const char *name : {"Reef", "Vale", "Gone", "Kiln"})
    {
        const std::optional<FolderDelete::Done> done = deletes.take();
        ASSERT_TRUE(done) << name;
        EXPECT_EQ(done->game.name, name);
        EXPECT_EQ(done->game.id, std::string("id ") + name);
        const bool there = std::string(name) != "Gone";
        EXPECT_EQ(done->erased.failed, there ? "" : done->game.file);
        EXPECT_EQ(done->erased.error, there ? 0 : ENOENT);
        EXPECT_FALSE(fs::exists(done->game.folder));
    }
    EXPECT_FALSE(deletes.take());
    a_game("Dune");
    add("Dune");
    deletes.wait();
    ASSERT_TRUE(deletes.take());
    EXPECT_FALSE(fs::exists(root_ + "/Dune"));
}

// Let go of in the middle, it ends soon, and no game is left that is not
// listed any more: what starts it is there, or nothing is.
TEST_F(FolderDeletes, LetGoOfItEndsWithTheFileItIsAt)
{
    const std::string game = a_game("Reef");
    for (int i = 0; i < 400; ++i)
        put(game + "/PS3_GAME/USRDIR/media/" + std::to_string(i) + ".bin");
    {
        FolderDelete deletes;
        deletes.add({"reef", "Reef", game, start(game)});
        EXPECT_LE(deletes.games().size(), 1u);
    }
    EXPECT_TRUE(!fs::exists(game) || fs::exists(start(game)));
}

} // namespace
