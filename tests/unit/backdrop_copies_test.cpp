// ORION Media Center - Tests: copies of the system's pictures, with a fake FTP server.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/backdrop_copies.hpp"

#include "core/save_file.hpp"
#include "fake_ftp.hpp"

#include <gtest/gtest.h>

#include <ctime>
#include <filesystem>
#include <string>
#include <unistd.h>
#include <vector>

namespace hui
{
namespace
{

namespace fs = std::filesystem;

class BackdropCopiesTest : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        folder_ =
            (fs::temp_directory_path() / ("hui-copies-" + std::to_string(::getpid()))).string();
        fs::remove_all(folder_);
        fs::create_directories(folder_);
    }
    void TearDown() override
    {
        fs::remove_all(folder_);
    }
    bool there(const std::string &name) const
    {
        return fs::exists(folder_ + "/" + name);
    }
    std::string read(const std::string &name) const
    {
        std::string bytes;
        save::read_file(folder_ + "/" + name, &bytes, 1u << 20);
        return bytes;
    }
    static std::string icon(const std::string &id)
    {
        return "/user/appmeta/" + id + "/icon0.png";
    }
    // One run for these titles' icon0.png against a server with these files.
    orion::BackdropCopies::Result run(testing::FakeFtp &server, std::vector<std::string> ids,
                                      bool anew = false)
    {
        server.start();
        orion::BackdropCopies copies;
        EXPECT_TRUE(
            copies.start(std::move(ids), folder_, server.port(), {"/icon0.png"}, ".png", anew));
        copies.wait();
        server.stop();
        return copies.result();
    }

    std::string folder_;
};

// Only the server's own "no such file" is written down as "none". A server
// that went away mid-run used to leave every title after it marked so, and a
// title marked so was never asked about again.
TEST_F(BackdropCopiesTest, MarksNoneOnlyWhatTheServerSaysItHasNot)
{
    testing::FakeFtp server;
    server.files[icon("PPSA90001")] = "PNG-1";
    server.files[icon("PPSA90003")] = "PNG-3";
    server.busy.insert(icon("PPSA90003"));
    server.hang_up_at = icon("PPSA90004");
    server.files[icon("PPSA90005")] = "PNG-5";
    const orion::BackdropCopies::Result result =
        run(server, {"PPSA90001", "PPSA90002", "PPSA90003", "PPSA90004", "PPSA90005", "PPSA90006"});
    EXPECT_TRUE(result.finished);
    EXPECT_TRUE(result.server);
    EXPECT_EQ(result.copied_ids, (std::vector<std::string>{"PPSA90001"}));
    EXPECT_EQ(result.copied, 1);
    EXPECT_EQ(result.none, 1);
    // Busy for one, gone at the next, and the two after were never asked.
    EXPECT_EQ(result.unanswered, 4);
    EXPECT_EQ(read("PPSA90001.png"), "PNG-1");
    EXPECT_TRUE(there("PPSA90002.none")); // the server said so
    for (const char *id : {"PPSA90003", "PPSA90004", "PPSA90005", "PPSA90006"})
    {
        EXPECT_FALSE(there(std::string(id) + ".none")) << id;
        EXPECT_FALSE(there(std::string(id) + ".png")) << id;
    }
    ASSERT_FALSE(server.asked.empty());
    EXPECT_EQ(server.asked.back(), icon("PPSA90004"));
}

TEST_F(BackdropCopiesTest, WithoutAServerNothingIsWritten)
{
    testing::FakeFtp gone;
    gone.start();
    const int port = gone.port();
    gone.stop(); // a port nobody listens on any more
    orion::BackdropCopies copies;
    ASSERT_TRUE(copies.start({"PPSA90001", "PPSA90002"}, folder_, port, {"/icon0.png"}));
    copies.wait();
    const orion::BackdropCopies::Result result = copies.result();
    EXPECT_TRUE(result.finished);
    EXPECT_FALSE(result.server);
    EXPECT_EQ(result.unanswered, 2);
    EXPECT_EQ(result.none, 0);
    EXPECT_FALSE(there("PPSA90001.none"));
    EXPECT_FALSE(there("PPSA90002.none"));
}

// A picture that came after all: the "none" from before goes with it.
TEST_F(BackdropCopiesTest, ACopyTakesAnOlderNoneAway)
{
    ASSERT_TRUE(save::write_atomic(folder_ + "/PPSA90001.none", "").empty());
    testing::FakeFtp server;
    server.files[icon("PPSA90001")] = "PNG-1";
    EXPECT_EQ(run(server, {"PPSA90001"}).copied, 1);
    EXPECT_EQ(read("PPSA90001.png"), "PNG-1");
    EXPECT_FALSE(there("PPSA90001.none"));
}

// Download HD picture asks for a copy anew. The copy the game shows stays
// until another arrives: it used to be deleted first, and a run that brought
// nothing (no FTP server, a busy one) left the game without its HD picture.
TEST_F(BackdropCopiesTest, AskedAnewTheCopyStaysUntilAnotherArrives)
{
    ASSERT_TRUE(save::write_atomic(folder_ + "/PPSA90001.png", "OLD-1").empty());
    {
        // The system's picture is the same size: an ordinary run leaves the copy.
        testing::FakeFtp server;
        server.files[icon("PPSA90001")] = "NEW-1";
        EXPECT_EQ(run(server, {"PPSA90001"}).copied, 0);
        EXPECT_EQ(read("PPSA90001.png"), "OLD-1");
    }
    {
        testing::FakeFtp server;
        server.files[icon("PPSA90001")] = "NEW-1";
        EXPECT_EQ(run(server, {"PPSA90001"}, true).copied, 1);
        EXPECT_EQ(read("PPSA90001.png"), "NEW-1");
    }
    {
        // Busy: nothing is known, and nothing changes.
        testing::FakeFtp server;
        server.files[icon("PPSA90001")] = "NEWER";
        server.busy.insert(icon("PPSA90001"));
        const orion::BackdropCopies::Result result = run(server, {"PPSA90001"}, true);
        EXPECT_EQ(result.copied, 0);
        EXPECT_EQ(result.unanswered, 1);
        EXPECT_EQ(read("PPSA90001.png"), "NEW-1");
        EXPECT_FALSE(there("PPSA90001.none"));
    }
    {
        // The system has none now: said so, and the copy stays.
        testing::FakeFtp server;
        const orion::BackdropCopies::Result result = run(server, {"PPSA90001"}, true);
        EXPECT_EQ(result.none, 1);
        EXPECT_EQ(result.unanswered, 0);
        EXPECT_EQ(read("PPSA90001.png"), "NEW-1");
    }
    {
        testing::FakeFtp gone;
        gone.start();
        const int port = gone.port();
        gone.stop();
        orion::BackdropCopies copies;
        ASSERT_TRUE(copies.start({"PPSA90001"}, folder_, port, {"/icon0.png"}, ".png", true));
        copies.wait();
        EXPECT_FALSE(copies.result().server);
        EXPECT_EQ(read("PPSA90001.png"), "NEW-1");
    }
}

// The second picture is tried when the server has no first, and a title is
// "none" only when it has neither.
TEST_F(BackdropCopiesTest, TriesEachPictureInTurn)
{
    testing::FakeFtp server;
    server.files["/user/appmeta/PPSA90001/pic1.png"] = "PIC1";
    server.start();
    orion::BackdropCopies copies;
    ASSERT_TRUE(copies.start({"PPSA90001", "PPSA90002"}, folder_, server.port()));
    copies.wait();
    server.stop();
    const orion::BackdropCopies::Result result = copies.result();
    EXPECT_EQ(result.copied, 1);
    EXPECT_EQ(result.none, 1);
    EXPECT_EQ(result.unanswered, 0);
    EXPECT_EQ(read("PPSA90001.png"), "PIC1");
    EXPECT_TRUE(there("PPSA90002.none"));
}

// "The system has none" is asked again after half a day.
TEST_F(BackdropCopiesTest, NoneIsNotForEver)
{
    const std::string marker = folder_ + "/PPSA90001.none";
    const std::time_t now = std::time(nullptr);
    EXPECT_FALSE(orion::still_none(marker, now)); // no marker at all
    ASSERT_TRUE(save::write_atomic(marker, "").empty());
    EXPECT_TRUE(orion::still_none(marker, now + 60));
    EXPECT_TRUE(orion::still_none(marker, now + orion::kNoneFor - 60));
    EXPECT_TRUE(there("PPSA90001.none"));
    EXPECT_FALSE(orion::still_none(marker, now + orion::kNoneFor + 60));
    EXPECT_FALSE(there("PPSA90001.none")); // gone: the next run asks
    // Written while the console's clock ran a day ahead: it does not hold
    // until the clock catches up.
    ASSERT_TRUE(save::write_atomic(marker, "").empty());
    EXPECT_FALSE(orion::still_none(marker, now - 24 * 60 * 60));
    EXPECT_FALSE(there("PPSA90001.none"));
}

} // namespace
} // namespace hui
