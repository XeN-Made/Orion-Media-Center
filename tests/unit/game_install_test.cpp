// ORION Media Center - Tests: PS5 games installed off a network drive.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/save_file.hpp"
#include "orion/game_install.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <string>
#include <sys/stat.h>
#include <vector>

namespace
{

using hui::orion::archive_volumes;
using hui::orion::game_root;
using hui::orion::GameInstall;
using hui::orion::install_kind;
using hui::orion::install_name;
using hui::sys::GameSourceKind;

bool exists(const std::string &path)
{
    struct stat info = {};
    return ::stat(path.c_str(), &info) == 0;
}

// A place made empty for one test.
std::string fresh_place(const std::string &name)
{
    const std::string place = ::testing::TempDir() + "orion-install-" + name;
    hui::save::remove_tree(place);
    hui::save::ensure_directory(place);
    return place;
}

// Where a place's game is made before it moves in: beside it.
std::string staging_of(const std::string &place)
{
    return place.substr(0, place.find_last_of('/')) + "/.orion-install";
}

// Writes files under `into` as a copier would, each "path" with a little in it.
GameInstall::Copier writes(std::vector<std::string> files, bool ok = true)
{
    return [files = std::move(files), ok](const hui::sys::GameSource &, const std::string &into,
                                          hui::sys::CopyProgress *progress, std::string *error)
    {
        for (const std::string &file : files)
        {
            std::string folder = into;
            std::size_t at = 0;
            while ((at = file.find('/', at)) != std::string::npos)
            {
                folder = into + "/" + file.substr(0, at);
                hui::save::ensure_directory(folder);
                ++at;
            }
            hui::save::write_atomic(into + "/" + file, "data");
            progress->done += 4;
        }
        if (!ok)
            *error = "the share went away";
        return ok;
    };
}

GameInstall::Result install(GameInstall &job, GameSourceKind kind, const std::string &name,
                            const std::string &place)
{
    hui::sys::GameSource source;
    source.kind = kind;
    source.paths = {name};
    EXPECT_TRUE(job.start(source, name, place));
    job.wait();
    GameInstall::Result result;
    EXPECT_TRUE(job.take_finished(&result));
    EXPECT_FALSE(job.running());
    return result;
}

TEST(GameInstall, KnowsWhatItCanInstallByName)
{
    EXPECT_EQ(install_kind("Moon Garden.ffpkg"), GameSourceKind::file);
    EXPECT_EQ(install_kind("games/Moon Garden.EXFAT"), GameSourceKind::file);
    EXPECT_EQ(install_kind("Moon Garden.zip"), GameSourceKind::archive);
    EXPECT_EQ(install_kind("Moon Garden.7z"), GameSourceKind::archive);
    EXPECT_EQ(install_kind("Moon Garden.rar"), GameSourceKind::archive);
    // Only the first volume stands for the archive.
    EXPECT_EQ(install_kind("Moon Garden.part1.rar"), GameSourceKind::archive);
    EXPECT_EQ(install_kind("Moon Garden.part01.rar"), GameSourceKind::archive);
    EXPECT_EQ(install_kind("Moon Garden.part02.rar"), GameSourceKind::none);
    EXPECT_EQ(install_kind("Moon Garden.r00"), GameSourceKind::none);
    EXPECT_EQ(install_kind("Moon Garden.7z.001"), GameSourceKind::archive);
    EXPECT_EQ(install_kind("Moon Garden.7z.002"), GameSourceKind::none);
    EXPECT_EQ(install_kind("Moon Garden.gba"), GameSourceKind::none);
    EXPECT_EQ(install_kind("notes.txt.001"), GameSourceKind::none);
}

TEST(GameInstall, PutsAnArchivesVolumesInOrder)
{
    const std::vector<std::string> folder = {"Moon Garden.part10.rar",
                                             "Moon Garden.part2.rar",
                                             "Moon Garden.part1.rar",
                                             "Other.part1.rar",
                                             "Old.r01",
                                             "Old.rar",
                                             "Old.r00",
                                             "Split.7z.002",
                                             "Split.7z.001",
                                             "Alone.zip"};
    EXPECT_EQ(archive_volumes(folder, "Moon Garden.part1.rar"),
              (std::vector<std::string>{"Moon Garden.part1.rar", "Moon Garden.part2.rar",
                                        "Moon Garden.part10.rar"}));
    EXPECT_EQ(archive_volumes(folder, "Old.rar"),
              (std::vector<std::string>{"Old.rar", "Old.r00", "Old.r01"}));
    EXPECT_EQ(archive_volumes(folder, "Split.7z.001"),
              (std::vector<std::string>{"Split.7z.001", "Split.7z.002"}));
    EXPECT_EQ(archive_volumes(folder, "Alone.zip"), (std::vector<std::string>{"Alone.zip"}));
}

TEST(GameInstall, FindsTheGamesFolderAndNamesIt)
{
    std::string root = "x";
    EXPECT_TRUE(
        game_root({"readme.txt", "PPSA01234/sce_sys/param.json", "PPSA01234/eboot.bin"}, &root));
    EXPECT_EQ(root, "PPSA01234");
    EXPECT_TRUE(game_root({"sce_sys/param.json", "deeper/sce_sys/param.json"}, &root));
    EXPECT_EQ(root, ""); // the archive is the game
    EXPECT_FALSE(game_root({"readme.txt", "sce_sys/icon0.png"}, &root));

    EXPECT_EQ(install_name("games/Moon Garden.part1.rar"), "Moon Garden");
    EXPECT_EQ(install_name("Moon Garden.7z.001"), "Moon Garden");
    EXPECT_EQ(install_name("Moon: Garden?.zip"), "Moon_ Garden_");
    EXPECT_EQ(install_name("..."), "Game");
}

// An archive with the game in a folder: the folder lands in the place, and
// the hidden folder it was unpacked into is gone.
TEST(GameInstall, MovesTheGameIntoItsPlace)
{
    const std::string place = fresh_place("folder");
    GameInstall job(writes({"Moon Garden/sce_sys/param.json", "Moon Garden/eboot.bin"}));
    const GameInstall::Result result =
        install(job, GameSourceKind::archive, "Moon Garden.part1.rar", place);
    EXPECT_TRUE(result.ok);
    EXPECT_EQ(result.installed, std::vector<std::string>{place + "/Moon Garden"});
    EXPECT_TRUE(exists(place + "/Moon Garden/sce_sys/param.json"));
    EXPECT_FALSE(exists(staging_of(place)));
    EXPECT_EQ(job.done(), 8u);

    // The same again: it is already there, and nothing else is left.
    const GameInstall::Result again =
        install(job, GameSourceKind::archive, "Moon Garden.part1.rar", place);
    EXPECT_FALSE(again.ok);
    EXPECT_EQ(again.problem, GameInstall::Problem::already_there);
    EXPECT_FALSE(exists(staging_of(place)));
}

// The archive's top is the game: it is named after the archive.
TEST(GameInstall, NamesAGameWithNoFolderAfterItsArchive)
{
    const std::string place = fresh_place("top");
    GameInstall job(writes({"sce_sys/param.json", "eboot.bin"}));
    const GameInstall::Result result = install(job, GameSourceKind::archive, "Star Path.7z", place);
    EXPECT_TRUE(result.ok);
    EXPECT_TRUE(exists(place + "/Star Path/eboot.bin"));
}

TEST(GameInstall, SaysWhenThereIsNoGameOrTheCopyFails)
{
    const std::string place = fresh_place("none");
    GameInstall nothing(writes({"readme.txt"}));
    EXPECT_EQ(install(nothing, GameSourceKind::archive, "Notes.zip", place).problem,
              GameInstall::Problem::no_game);
    GameInstall broken(writes({"half/sce_sys/param.json"}, false));
    const GameInstall::Result failed = install(broken, GameSourceKind::archive, "Half.zip", place);
    EXPECT_EQ(failed.problem, GameInstall::Problem::copy);
    EXPECT_EQ(failed.detail, "the share went away");
    EXPECT_FALSE(exists(place + "/half"));
    EXPECT_FALSE(exists(staging_of(place)));
}

// An image is copied by its name; an archive of images lets them out.
TEST(GameInstall, LetsImagesOutByTheirNames)
{
    const std::string place = fresh_place("images");
    GameInstall copy(writes({"Moon Garden.ffpkg"}));
    EXPECT_TRUE(install(copy, GameSourceKind::file, "Moon Garden.ffpkg", place).ok);
    EXPECT_TRUE(exists(place + "/Moon Garden.ffpkg"));
    GameInstall unpack(writes({"inside/Star Path.exfat", "readme.txt"}));
    EXPECT_TRUE(install(unpack, GameSourceKind::archive, "Star Path.zip", place).ok);
    EXPECT_TRUE(exists(place + "/Star Path.exfat"));
    EXPECT_FALSE(exists(place + "/readme.txt"));
}

// An archive may hold several images: each is a game of its own.
TEST(GameInstall, NamesEveryGameAnArchiveHeld)
{
    const std::string place = fresh_place("several");
    GameInstall unpack(writes({"one/Star Path.exfat", "two/Moon Garden.ffpkg", "readme.txt"}));
    const GameInstall::Result result =
        install(unpack, GameSourceKind::archive, "Two games.zip", place);
    EXPECT_TRUE(result.ok);
    std::vector<std::string> installed = result.installed;
    std::sort(installed.begin(), installed.end());
    EXPECT_EQ(installed,
              (std::vector<std::string>{place + "/Moon Garden.ffpkg", place + "/Star Path.exfat"}));
}

// ORION closed over an installation: the folder the game was made in stays,
// beside its place or in it. ORION's next start clears those, and nothing else.
TEST(GameInstall, ClearsWhatOneCutShortLeft)
{
    const std::string beside = fresh_place("cleared") + "/homebrew";
    const std::string inside = beside + "-of-its-own/homebrew";
    const std::string untouched = beside + "-untouched/homebrew";
    for (const std::string &folder :
         {staging_of(beside), inside + "/.orion-install", beside + "/Moon Garden"})
    {
        std::filesystem::create_directories(folder + "/deep/er");
        hui::save::write_atomic(folder + "/deep/er/eboot.bin", "half of it");
    }
    GameInstall job(writes({"Star Path/sce_sys/param.json", "Star Path/eboot.bin"}));
    std::vector<std::string> log;
    job.set_log([&](const std::string &line) { log.push_back(line); });
    job.clear_leftovers({beside, inside, untouched});
    // An installation started at once waits for it, and its own is not taken
    // for one of them.
    EXPECT_TRUE(install(job, GameSourceKind::archive, "Star Path.zip", beside).ok);
    EXPECT_TRUE(job.take_cleared());
    EXPECT_FALSE(job.take_cleared()) << "said once";
    EXPECT_FALSE(exists(staging_of(beside)));
    EXPECT_FALSE(exists(inside + "/.orion-install"));
    EXPECT_TRUE(exists(inside));
    EXPECT_TRUE(exists(beside + "/Moon Garden/deep/er/eboot.bin"));
    EXPECT_TRUE(exists(beside + "/Star Path/eboot.bin"));
    ASSERT_GE(log.size(), 2u);
    EXPECT_EQ(log[0], "install: cleared " + staging_of(beside));
    EXPECT_EQ(log[1], "install: cleared " + inside + "/.orion-install");
}

// Of many it is said when the last one is gone, and once: ORION asks the console
// how full its drives are then, and asked after each of them.
TEST(GameInstall, SaysThatTheyAreClearedOnceTheLastOneIs)
{
    const std::string root = fresh_place("cleared-many");
    std::vector<std::string> places;
    for (int drive = 0; drive < 40; ++drive)
    {
        places.push_back(root + "/" + std::to_string(drive) + "/homebrew");
        for (int file = 0; file < 20; ++file)
            std::filesystem::create_directories(staging_of(places.back()) + "/" +
                                                std::to_string(file));
    }
    GameInstall job(writes({}));
    job.clear_leftovers(places);
    int said = 0;
    const auto over = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    while (said == 0 && std::chrono::steady_clock::now() < over)
        said += job.take_cleared() ? 1 : 0;
    EXPECT_EQ(said, 1);
    for (const std::string &place : places)
        EXPECT_FALSE(exists(staging_of(place))) << place;
    EXPECT_FALSE(job.take_cleared());
}

TEST(GameInstall, ClearsNothingWhereNothingWasLeft)
{
    const std::string place = fresh_place("nothing-left") + "/homebrew";
    GameInstall job(writes({"Star Path/sce_sys/param.json"}));
    int lines = 0;
    job.set_log([&](const std::string &) { ++lines; });
    job.clear_leftovers({place});
    job.wait();
    EXPECT_FALSE(job.take_cleared());
    EXPECT_EQ(lines, 0);
}

// How it ended, with the reason: Activity had "Could not install Half" alone.
TEST(GameInstall, SaysHowItEndedAndWhy)
{
    using Problem = GameInstall::Problem;
    const auto told = [](Problem problem, const std::string &detail)
    {
        GameInstall::Result result;
        result.ok = problem == Problem::none;
        result.problem = problem;
        result.detail = detail;
        return hui::orion::install_end_text("Moon Garden", result);
    };
    EXPECT_EQ(told(Problem::none, ""), "Installed Moon Garden");
    EXPECT_EQ(told(Problem::stopped, "stopped"), "Stopped installing Moon Garden");
    EXPECT_EQ(told(Problem::no_game, ""),
              "Moon Garden has no PS5 game in it (no sce_sys/param.json)");
    EXPECT_EQ(told(Problem::already_there, "/data/homebrew/Moon Garden"),
              "Moon Garden is already there: /data/homebrew/Moon Garden");
    EXPECT_EQ(told(Problem::cannot_write, "/data/homebrew"),
              "Could not install Moon Garden: could not write /data/homebrew");
    EXPECT_EQ(told(Problem::copy, "Read/Write failed with (0xc00000b5) SMB2_STATUS_IO_TIMEOUT"),
              "Could not install Moon Garden: the server did not answer");
}

// ShadowMountPlus can be told of a folder that is not there yet, nor the one
// it is in: they are made.
TEST(GameInstall, MakesTheFolderAGameGoesInto)
{
    const std::string place = fresh_place("deep") + "/games/ps5";
    GameInstall job(writes({"Moon Garden/sce_sys/param.json", "Moon Garden/eboot.bin"}));
    EXPECT_TRUE(install(job, GameSourceKind::archive, "Moon Garden.zip", place).ok);
    EXPECT_TRUE(exists(place + "/Moon Garden/eboot.bin"));
    EXPECT_FALSE(exists(staging_of(place)));
}

// A game goes where ShadowMountPlus looks for games: homebrew on each drive,
// or the first folder on it that ShadowMountPlus was told of.
TEST(GameInstall, OffersTheFoldersShadowMountPlusLooksIn)
{
    namespace fs = std::filesystem;
    const std::string root = ::testing::TempDir() + "orion-install-places";
    fs::remove_all(root);
    for (const char *drive : {"/data", "/mnt/ext0", "/mnt/usb0", "/mnt/usb1", "/mnt/usb3"})
        fs::create_directories(root + drive);
    const hui::orion::SpaceOf space = [](const std::string &path, hui::orion::DriveSpace *out)
    {
        if (path == "/mnt/usb3")
            return false;
        // An empty slot answers with next to nothing.
        *out = {path == "/mnt/usb1" ? 4096u : 64ull << 30, 5ull << 30};
        return true;
    };
    const auto places = [&](const std::vector<std::string> &looked_in)
    {
        std::vector<std::string> paths;
        for (const hui::orion::InstallPlace &place :
             hui::orion::install_places(space, root, looked_in))
        {
            EXPECT_EQ(place.free, 5ull << 30);
            EXPECT_EQ(place.path.rfind(root + place.drive, 0), 0u) << place.path;
            paths.push_back(place.path.substr(root.size()));
        }
        return paths;
    };
    EXPECT_EQ(places({}), (std::vector<std::string>{"/data/homebrew", "/mnt/ext0/homebrew",
                                                    "/mnt/usb0/homebrew"}));
    EXPECT_EQ(places(hui::library::console_defaults().roots), places({}));
    // Told of two folders on one drive and of the root of another; of none
    // on extended storage, where a game would be on no home screen.
    EXPECT_EQ(places({"/mnt/usb0", "/data/games/ps5", "/data/homebrew"}),
              (std::vector<std::string>{"/data/games/ps5", "/mnt/usb0"}));
    fs::remove_all(root);
}

// Folders first, then files, each by name whatever its capitals and accents.
TEST(GameInstall, ListsAFolderOfTheShareFoldersFirst)
{
    hui::orion::ShareListing listing(
        [](const hui::sys::SmbLogin &, const std::string &folder, int depth, std::size_t,
           std::vector<hui::sys::SmbEntry> *entries, std::string *)
        {
            EXPECT_EQ(folder, "games/ps5");
            EXPECT_EQ(depth, 0);
            hui::sys::SmbEntry archive;
            archive.path = "moon.zip";
            hui::sys::SmbEntry star;
            star.path = "Star Path";
            star.directory = true;
            hui::sys::SmbEntry apple;
            apple.path = "äpple";
            apple.directory = true;
            *entries = {archive, star, apple};
            return true;
        });
    listing.start({}, "games/ps5");
    listing.wait();
    std::vector<hui::sys::SmbEntry> entries;
    std::string error = "x";
    ASSERT_TRUE(listing.take_finished(&entries, &error));
    EXPECT_TRUE(error.empty());
    ASSERT_EQ(entries.size(), 3u);
    EXPECT_EQ(entries[0].path, "äpple");
    EXPECT_EQ(entries[1].path, "Star Path");
    EXPECT_EQ(entries[2].path, "moon.zip");
}

// A folder that is listed is listed, whatever was said of a link in it that
// leads nowhere; and one that is not has a reason, the server's or none.
TEST(GameInstall, OnlyAFolderThatIsNotListedHasAnError)
{
    struct Case
    {
        bool listed;
        const char *said;
        const char *error;
    };
    for (const Case &one :
         {Case{true, "STATUS_STOPPED_ON_SYMLINK", ""}, Case{true, "", ""},
          Case{false, "no such folder", "no such folder"}, Case{false, "", "no answer"}})
    {
        hui::orion::ShareListing listing(
            [one](const hui::sys::SmbLogin &, const std::string &, int, std::size_t,
                  std::vector<hui::sys::SmbEntry> *, std::string *error)
            {
                *error = one.said;
                return one.listed;
            });
        listing.start({}, "games");
        listing.wait();
        std::vector<hui::sys::SmbEntry> entries;
        std::string error = "x";
        ASSERT_TRUE(listing.take_finished(&entries, &error));
        EXPECT_EQ(error, one.error) << one.listed << " " << one.said;
    }
}

} // namespace
