// ORION Media Center - Tests: one file fetched on a thread of its own, and what comes with it.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/file_download.hpp"

#include "core/save_file.hpp"

#include <gtest/gtest.h>

#include <cstdio>
#include <future>
#include <string>
#include <vector>

namespace hui
{
namespace
{

// A game fetched the first time it is played: its folders made, the
// server's answer reported.
TEST(FileDownload, BringsAGame)
{
    const std::string dir = ::testing::TempDir() + "orion-romm-download";
    std::string seen;
    std::vector<std::string> keys;
    bool works = true;
    orion::FileDownload download(
        [&](const std::string &url, const std::vector<std::string> &with, const std::string &path,
            std::size_t, orion::CameAlong *, std::string *error)
        {
            seen = url;
            keys = with;
            if (!works)
            {
                *error = "HTTP 404";
                return false;
            }
            return save::write_atomic(path, "rom").empty();
        });
    const std::vector<std::string> headers = {"Authorization: Bearer rmm_token"};
    const std::string path = dir + "/games/gba/Moon Garden.gba";
    std::remove(path.c_str());
    ASSERT_TRUE(download.start("http://nas:3000/api/roms/10/content/a.gba", headers, path));
    download.wait();
    EXPECT_TRUE(download.take_finished());
    EXPECT_EQ(download.error(), "");
    EXPECT_EQ(seen, "http://nas:3000/api/roms/10/content/a.gba");
    EXPECT_EQ(keys, headers);
    std::string bytes;
    ASSERT_TRUE(save::read_file(path, &bytes));
    EXPECT_EQ(bytes, "rom");

    works = false;
    ASSERT_TRUE(download.start("http://nas:3000/x", {}, dir + "/games/gba/b.gba"));
    download.wait();
    EXPECT_TRUE(download.take_finished());
    EXPECT_EQ(download.error(), "HTTP 404");
}

// An empty file is what an upload that was cut off leaves on a server. It is no
// game and no save, and does not stay.
TEST(FileDownload, AnEmptyFileDidNotCome)
{
    const std::string path = ::testing::TempDir() + "orion-romm-empty/Moon Garden.srm";
    orion::FileDownload download([](const std::string &, const std::vector<std::string> &,
                                    const std::string &to, std::size_t, orion::CameAlong *,
                                    std::string *) { return save::write_atomic(to, "").empty(); });
    ASSERT_TRUE(download.start("http://nas:3000/x", {}, path));
    download.wait();
    EXPECT_TRUE(download.take_finished());
    EXPECT_EQ(download.error(), "the file on the server is empty");
    std::string bytes;
    EXPECT_FALSE(save::read_file(path, &bytes));
}

// A download that is done and not told of yet still counts as running, so
// the next one of a queue cannot start over it. When it could, the end of the
// one before was taken for the next one's, and its error was lost.
TEST(FileDownload, ItsEndIsToldBeforeTheNextStarts)
{
    const std::string dir = ::testing::TempDir() + "orion-romm-queue";
    std::promise<void> answer;
    std::shared_future<void> answered = answer.get_future().share();
    orion::FileDownload download(
        [&](const std::string &url, const std::vector<std::string> &, const std::string &path,
            std::size_t, orion::CameAlong *, std::string *error)
        {
            answered.wait();
            if (url == "http://nas:3000/gone")
            {
                *error = "HTTP 404";
                return false;
            }
            return save::write_atomic(path, "rom").empty();
        });
    EXPECT_FALSE(download.running());
    EXPECT_FALSE(download.take_finished()); // nothing has run
    EXPECT_EQ(download.path(), "");

    ASSERT_TRUE(download.start("http://nas:3000/gone", {}, dir + "/gone.gba"));
    EXPECT_TRUE(download.running());
    EXPECT_EQ(download.path(), dir + "/gone.gba");
    EXPECT_FALSE(download.take_finished()); // still on its way
    EXPECT_TRUE(download.running());
    answer.set_value();
    download.wait();
    EXPECT_TRUE(download.running());
    EXPECT_FALSE(download.start("http://nas:3000/next", {}, dir + "/next.gba"));
    EXPECT_EQ(download.path(), dir + "/gone.gba"); // not told of yet
    EXPECT_TRUE(download.take_finished());
    EXPECT_EQ(download.error(), "HTTP 404");
    EXPECT_FALSE(download.running());
    EXPECT_EQ(download.path(), "");
    EXPECT_FALSE(download.take_finished()); // told once

    ASSERT_TRUE(download.start("http://nas:3000/next", {}, dir + "/next.gba"));
    download.wait();
    EXPECT_TRUE(download.take_finished());
    EXPECT_EQ(download.error(), "");
}

// A disc's tracks come with its sheet: the count is of all of them, though
// the file it is asked for is a few hundred bytes.
TEST(FileDownload, CountsWhatComesAlong)
{
    const std::string dir = ::testing::TempDir() + "orion-download-along";
    std::promise<void> half;
    std::promise<void> go_on;
    orion::FileDownload download(
        [&](const std::string &, const std::vector<std::string> &, const std::string &path,
            std::size_t, orion::CameAlong *along, std::string *error)
        {
            if (path.ends_with("Plain.bin"))
                return true;
            *error = save::write_atomic(path + ".part", "a sheet");
            along->whole = 5000;
            along->running = 300;
            half.set_value();
            go_on.get_future().wait();
            std::remove((path + ".part").c_str());
            return error->empty();
        });
    ASSERT_TRUE(download.start("smb://s1/psx/Fen.cue", {}, dir + "/psx/Fen.cue"));
    half.get_future().wait();
    EXPECT_EQ(download.written(), 5307u);
    go_on.set_value();
    download.wait();
    EXPECT_TRUE(download.take_finished());
    EXPECT_EQ(download.error(), "");
    // The next one starts from nothing.
    ASSERT_TRUE(download.start("smb://s1/psx/Plain.bin", {}, dir + "/psx/Plain.bin"));
    download.wait();
    EXPECT_EQ(download.written(), 0u);
}

} // namespace
} // namespace hui
