// ORION Media Center - Tests: copies of the system's pictures, with a fake FTP server.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/backdrop_copies.hpp"

#include "core/save_file.hpp"
#include "fake_ftp.hpp"
#include "free_port.hpp"

#include <gtest/gtest.h>

#include <algorithm>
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
        payload_ = folder_ + "/system-apps";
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
        EXPECT_TRUE(copies.start(std::move(ids), folder_, server.port(), {"/icon0.png"}, ".png",
                                 anew, payload_));
        copies.wait();
        server.stop();
        return copies.result();
    }

    // ORION's payload copied this title's icon0.png, with this in it.
    void payload_has(const std::string &id, const std::string &bytes) const
    {
        fs::create_directories(payload_ + "/" + id);
        ASSERT_TRUE(save::write_atomic(payload_ + "/" + id + "/icon0.png", bytes).empty());
    }

    // How often the server was asked with this verb ("SIZE", "MLSD", "RETR").
    static int count(const testing::FakeFtp &server, const std::string &verb)
    {
        int times = 0;
        for (const std::string &command : server.commands)
            times += command.rfind(verb + " ", 0) == 0 || command == verb ? 1 : 0;
        return times;
    }
    // Six titles with copies made before, as large as the server's pictures
    // but for the fourth's, which is another size there now.
    std::vector<std::string> six_copied(testing::FakeFtp &server)
    {
        std::vector<std::string> ids;
        for (int i = 1; i <= 6; ++i)
        {
            const std::string id = "PPSA9000" + std::to_string(i);
            ids.push_back(id);
            server.files[icon(id)] = i == 4 ? "CHANGED-PICTURE" : "PNG-" + std::to_string(i);
            EXPECT_TRUE(save::write_atomic(folder_ + "/" + id + ".png", "OLD-" + std::to_string(i))
                            .empty());
        }
        return ids;
    }
    // What must hold however the sizes were asked for: the changed picture
    // is fetched again, and no other.
    void expect_only_the_changed_one(const orion::BackdropCopies::Result &result,
                                     const testing::FakeFtp &server)
    {
        EXPECT_TRUE(result.finished);
        EXPECT_EQ(result.copied_ids, (std::vector<std::string>{"PPSA90004"}));
        EXPECT_EQ(result.unanswered, 0);
        EXPECT_EQ(result.none, 0);
        EXPECT_EQ(read("PPSA90004.png"), "CHANGED-PICTURE");
        for (const int i : {1, 2, 3, 5, 6})
            EXPECT_EQ(read("PPSA9000" + std::to_string(i) + ".png"), "OLD-" + std::to_string(i));
        EXPECT_EQ(server.asked, (std::vector<std::string>{icon("PPSA90004")}));
    }

    std::string folder_;
    std::string payload_; // where ORION's payload keeps its copies
};

// Going over the copies made before: one SIZE question for each once the
// server's SIZE has named the size a listing names, where each took a listing
// (four questions and a data connection).
TEST_F(BackdropCopiesTest, GoesOverCopiesWithOneQuestionEachOnceSizeAgreedWithAListing)
{
    testing::FakeFtp server;
    const std::vector<std::string> ids = six_copied(server);
    const orion::BackdropCopies::Result result = run(server, ids);
    expect_only_the_changed_one(result, server);
    EXPECT_EQ(count(server, "SIZE"), 6);
    EXPECT_EQ(count(server, "MLSD"), 1); // the first title's, which SIZE agreed with
    EXPECT_EQ(result.listed, 1);
    EXPECT_EQ(result.sized, 5);
}

// A server that has no SIZE is asked once, and listings do the rest.
TEST_F(BackdropCopiesTest, AServerWithoutSizeIsAskedByListings)
{
    testing::FakeFtp server;
    server.sizes = testing::FakeFtp::Sizes::unknown;
    const std::vector<std::string> ids = six_copied(server);
    const orion::BackdropCopies::Result result = run(server, ids);
    expect_only_the_changed_one(result, server);
    EXPECT_EQ(count(server, "SIZE"), 1);
    EXPECT_EQ(count(server, "MLSD"), 6);
    EXPECT_EQ(result.listed, 6);
    EXPECT_EQ(result.sized, 0);
}

// One that goes silent at SIZE: the run goes on over a new connection, by
// listings, and nothing is lost.
TEST_F(BackdropCopiesTest, AServerThatGoesSilentAtSizeIsAskedByListings)
{
    testing::FakeFtp server;
    server.sizes = testing::FakeFtp::Sizes::hangs_up;
    const std::vector<std::string> ids = six_copied(server);
    const orion::BackdropCopies::Result result = run(server, ids);
    expect_only_the_changed_one(result, server);
    EXPECT_TRUE(result.server);
    EXPECT_EQ(count(server, "SIZE"), 1);
    EXPECT_EQ(count(server, "USER"), 2); // signed in again after the silence
    EXPECT_EQ(result.listed, 6);
}

// A SIZE that names other sizes than the listings is not believed: believed,
// every picture would be fetched again at every start.
TEST_F(BackdropCopiesTest, ASizeThatDisagreesWithTheListingIsNotBelieved)
{
    testing::FakeFtp server;
    server.sizes = testing::FakeFtp::Sizes::wrong;
    const std::vector<std::string> ids = six_copied(server);
    const orion::BackdropCopies::Result result = run(server, ids);
    expect_only_the_changed_one(result, server);
    EXPECT_EQ(count(server, "SIZE"), 1);
    EXPECT_EQ(result.listed, 6);
    EXPECT_EQ(result.sized, 0);
}

// Nor one that says "no such file" of files the listing shows, or names no
// size: believed, a picture that changed would never be fetched again.
TEST_F(BackdropCopiesTest, ASizeThatSaysNoneOrNothingIsNotBelieved)
{
    for (const testing::FakeFtp::Sizes sizes :
         {testing::FakeFtp::Sizes::all_none, testing::FakeFtp::Sizes::all_zero})
    {
        TearDown();
        SetUp();
        testing::FakeFtp server;
        server.sizes = sizes;
        const std::vector<std::string> ids = six_copied(server);
        const orion::BackdropCopies::Result result = run(server, ids);
        expect_only_the_changed_one(result, server);
        EXPECT_EQ(count(server, "SIZE"), 1);
        EXPECT_EQ(result.listed, 6);
        EXPECT_EQ(result.sized, 0);
    }
}

// A server whose listings tell no sizes cannot say whether a picture
// changed: no copy is fetched again, as before, and SIZE alone is not
// believed.
TEST_F(BackdropCopiesTest, WithoutSizesInItsListingsNoCopyIsFetchedAgain)
{
    testing::FakeFtp server;
    server.list_sizes = false;
    const std::vector<std::string> ids = six_copied(server);
    const orion::BackdropCopies::Result result = run(server, ids);
    EXPECT_EQ(result.copied, 0);
    EXPECT_TRUE(server.asked.empty());
    EXPECT_EQ(count(server, "SIZE"), 1);
    EXPECT_EQ(result.listed, 6);
    EXPECT_EQ(read("PPSA90004.png"), "OLD-4");
}

// Once believed, "no such file" from SIZE is the answer: the system has no
// picture of that title any more, and its copy stays.
TEST_F(BackdropCopiesTest, ACopyStaysWhenTheSystemsPictureIsGone)
{
    testing::FakeFtp server;
    const std::vector<std::string> ids = six_copied(server);
    server.files.erase(icon("PPSA90005"));
    const orion::BackdropCopies::Result result = run(server, ids);
    expect_only_the_changed_one(result, server);
    EXPECT_EQ(count(server, "MLSD"), 1);
    EXPECT_EQ(read("PPSA90005.png"), "OLD-5");
    EXPECT_FALSE(there("PPSA90005.none"));
}

// A SIZE that agreed and then gives no answer for a file says nothing of
// that file: its title is gone over by a listing, and so are the rest.
TEST_F(BackdropCopiesTest, ASizeThatStopsAnsweringIsLeftForListings)
{
    testing::FakeFtp server;
    const std::vector<std::string> ids = six_copied(server);
    server.size_busy.insert(icon("PPSA90004")); // the one that changed
    const orion::BackdropCopies::Result result = run(server, ids);
    expect_only_the_changed_one(result, server);
    EXPECT_EQ(count(server, "SIZE"), 4);
    EXPECT_EQ(count(server, "MLSD"), 4); // the first title's, then from the fourth on
    EXPECT_EQ(result.sized, 2);
    EXPECT_EQ(result.listed, 4);
}

// A title the system has no picture of proves nothing about SIZE either
// way: the next title's is what it is checked with.
TEST_F(BackdropCopiesTest, ATitleWithoutAPictureLeavesSizeUntried)
{
    testing::FakeFtp server;
    const std::vector<std::string> ids = six_copied(server);
    server.files.erase(icon("PPSA90001"));
    server.files["/user/appmeta/PPSA90001/param.json"] = "{}"; // its folder is there
    const orion::BackdropCopies::Result result = run(server, ids);
    expect_only_the_changed_one(result, server);
    EXPECT_EQ(read("PPSA90001.png"), "OLD-1");
    EXPECT_EQ(count(server, "SIZE"), 6);
    EXPECT_EQ(count(server, "MLSD"), 2); // the first two titles'
    EXPECT_EQ(result.listed, 2);
    EXPECT_EQ(result.sized, 4);
}

// Each picture is asked about in turn, as it is fetched in turn.
TEST_F(BackdropCopiesTest, GoesOverTheSecondPictureWhereThereIsNoFirst)
{
    testing::FakeFtp server;
    for (const char *id : {"PPSA90001", "PPSA90002", "PPSA90003"})
    {
        server.files["/user/appmeta/" + std::string(id) + "/pic1.png"] = "PIC1";
        ASSERT_TRUE(save::write_atomic(folder_ + "/" + id + ".png", "OLD1").empty());
    }
    server.files["/user/appmeta/PPSA90001/pic0.png"] = "PIC0";
    server.files["/user/appmeta/PPSA90003/pic1.png"] = "ANOTHER-PIC1";
    server.start();
    orion::BackdropCopies copies;
    ASSERT_TRUE(copies.start({"PPSA90001", "PPSA90002", "PPSA90003"}, folder_, server.port()));
    copies.wait();
    server.stop();
    const orion::BackdropCopies::Result result = copies.result();
    EXPECT_EQ(result.copied_ids, (std::vector<std::string>{"PPSA90003"}));
    EXPECT_EQ(read("PPSA90003.png"), "ANOTHER-PIC1");
    EXPECT_EQ(read("PPSA90002.png"), "OLD1");
    EXPECT_EQ(count(server, "MLSD"), 1);
    // One question for the first title, two for each of the others.
    EXPECT_EQ(count(server, "SIZE"), 5);
    EXPECT_EQ(result.sized, 2);
}

// An empty first picture is passed over as a fetch passes it over: the copy
// is of the second, and is compared with the second.
TEST_F(BackdropCopiesTest, AnEmptyFirstPictureIsNoPictureToGoBy)
{
    testing::FakeFtp server;
    for (const char *id : {"PPSA90001", "PPSA90002", "PPSA90003"})
    {
        server.files["/user/appmeta/" + std::string(id) + "/pic0.png"] = "";
        server.files["/user/appmeta/" + std::string(id) + "/pic1.png"] = "PIC1";
        ASSERT_TRUE(save::write_atomic(folder_ + "/" + id + ".png", "OLD1").empty());
    }
    server.files["/user/appmeta/PPSA90002/pic1.png"] = "ANOTHER-PIC1";
    server.start();
    orion::BackdropCopies copies;
    ASSERT_TRUE(copies.start({"PPSA90001", "PPSA90002", "PPSA90003"}, folder_, server.port()));
    copies.wait();
    server.stop();
    const orion::BackdropCopies::Result result = copies.result();
    EXPECT_EQ(result.copied_ids, (std::vector<std::string>{"PPSA90002"}));
    EXPECT_EQ(read("PPSA90002.png"), "ANOTHER-PIC1");
    EXPECT_EQ(read("PPSA90003.png"), "OLD1");
    EXPECT_EQ(result.listed, 1);
    EXPECT_EQ(result.sized, 2);
}

// The titles with no copy yet are fetched before the copies made earlier
// are gone over.
TEST_F(BackdropCopiesTest, FetchesNewPicturesBeforeGoingOverTheCopies)
{
    testing::FakeFtp server;
    std::vector<std::string> ids = six_copied(server);
    for (const char *id : {"PPSA90007", "PPSA90008"})
        server.files[icon(id)] = std::string("NEW-") + id;
    ids.insert(ids.begin() + 2, "PPSA90007");
    ids.push_back("PPSA90008");
    ids.push_back("PPSA90009"); // the system has none
    const orion::BackdropCopies::Result result = run(server, ids);
    EXPECT_EQ(result.copied_ids, (std::vector<std::string>{"PPSA90007", "PPSA90008", "PPSA90004"}));
    EXPECT_EQ(result.none, 1);
    EXPECT_EQ(read("PPSA90007.png"), "NEW-PPSA90007");
    EXPECT_TRUE(there("PPSA90009.none"));
    // The three without a copy were asked for before any size was.
    std::size_t first_size = server.commands.size();
    std::size_t last_new = 0;
    for (std::size_t i = 0; i < server.commands.size(); ++i)
    {
        const std::string &command = server.commands[i];
        if (command.rfind("SIZE ", 0) == 0)
            first_size = std::min(first_size, i);
        if (command == "RETR " + icon("PPSA90009"))
            last_new = i;
    }
    EXPECT_NE(last_new, 0u);
    EXPECT_LT(last_new, first_size);
}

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

// Most consoles run no FTP server. What ORION's payload copied of the same
// pictures is taken there, by the same rules: a title without a copy gets
// one, and so does one whose picture is another size now.
TEST_F(BackdropCopiesTest, WithoutAServerThePayloadsCopiesAreTaken)
{
    payload_has("PPSA90001", "PNG-1");
    payload_has("PPSA90002", "SAME!");
    payload_has("PPSA90003", "ANOTHER-PICTURE");
    payload_has("PPSA90004", ""); // an empty file is no picture
    ASSERT_TRUE(save::write_atomic(folder_ + "/PPSA90001.none", "").empty());
    ASSERT_TRUE(save::write_atomic(folder_ + "/PPSA90002.png", "OLD-2").empty());
    ASSERT_TRUE(save::write_atomic(folder_ + "/PPSA90003.png", "OLD-3").empty());
    const testing::HeldPort nobody;
    const auto run_without = [&](std::vector<std::string> ids, bool anew)
    {
        orion::BackdropCopies copies;
        EXPECT_TRUE(copies.start(std::move(ids), folder_, nobody.port(), {"/icon0.png"}, ".png",
                                 anew, payload_));
        copies.wait();
        return copies.result();
    };
    orion::BackdropCopies::Result result =
        run_without({"PPSA90001", "PPSA90002", "PPSA90003", "PPSA90004", "PPSA90005"}, false);
    EXPECT_FALSE(result.server);
    EXPECT_EQ(result.copied_ids, (std::vector<std::string>{"PPSA90001", "PPSA90003"}));
    EXPECT_EQ(result.copied, 2);
    EXPECT_EQ(result.helped, 2);
    EXPECT_EQ(result.unanswered, 2); // the empty one, and the one it knows nothing of
    EXPECT_EQ(result.none, 0);
    EXPECT_EQ(read("PPSA90001.png"), "PNG-1");
    EXPECT_FALSE(there("PPSA90001.none"));
    EXPECT_EQ(read("PPSA90002.png"), "OLD-2"); // as large: the same picture
    EXPECT_EQ(read("PPSA90003.png"), "ANOTHER-PICTURE");
    EXPECT_FALSE(there("PPSA90004.png"));
    EXPECT_FALSE(there("PPSA90005.none"));
    // The player asked for it: whatever its size.
    result = run_without({"PPSA90002"}, true);
    EXPECT_EQ(result.copied, 1);
    EXPECT_EQ(read("PPSA90002.png"), "SAME!");
}

// A server has the picture as it is now, so what it gives comes first. For
// the rest (it has none, it is busy, it went away) the payload's is taken.
TEST_F(BackdropCopiesTest, ThePayloadsCopyIsForWhatTheServerDoesNotGive)
{
    for (const char *id : {"PPSA90001", "PPSA90002", "PPSA90003", "PPSA90004", "PPSA90005"})
        payload_has(id, std::string("payload's ") + id);
    testing::FakeFtp server;
    server.files[icon("PPSA90001")] = "the server's";
    server.files[icon("PPSA90003")] = "busy";
    server.busy.insert(icon("PPSA90003"));
    server.hang_up_at = icon("PPSA90004");
    const orion::BackdropCopies::Result result =
        run(server, {"PPSA90001", "PPSA90002", "PPSA90003", "PPSA90004", "PPSA90005", "PPSA90006"});
    EXPECT_TRUE(result.server);
    EXPECT_EQ(result.copied, 5);
    EXPECT_EQ(result.helped, 4);
    EXPECT_EQ(result.unanswered, 1);
    EXPECT_EQ(result.none, 0);
    EXPECT_EQ(read("PPSA90001.png"), "the server's");
    for (const char *id : {"PPSA90002", "PPSA90003", "PPSA90004", "PPSA90005"})
    {
        EXPECT_EQ(read(std::string(id) + ".png"), std::string("payload's ") + id);
        EXPECT_FALSE(there(std::string(id) + ".none")) << id;
    }
    EXPECT_FALSE(there("PPSA90006.png"));
}

// The payload's may be from before the app's last update.
TEST_F(BackdropCopiesTest, ThePayloadIsNotAskedAboutWhatTheServerSaysIsHere)
{
    ASSERT_TRUE(save::write_atomic(folder_ + "/PPSA90001.png", "PNG-1").empty());
    payload_has("PPSA90001", "an older one");
    testing::FakeFtp server;
    server.files[icon("PPSA90001")] = "PNG-1";
    EXPECT_EQ(run(server, {"PPSA90001"}).copied, 0);
    EXPECT_EQ(read("PPSA90001.png"), "PNG-1");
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
