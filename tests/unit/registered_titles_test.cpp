// ORION Media Center - Tests: looking for the system's installed titles, and saying how it went.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/registered_titles.hpp"

#include "core/save_file.hpp"
#include "fake_ftp.hpp"
#include "free_port.hpp"
#include "library/library.hpp"
#include "orion/art_fetcher.hpp"

#include <gtest/gtest.h>

#include <arpa/inet.h>
#include <cstdio>
#include <functional>
#include <netinet/in.h>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <unordered_set>
#include <utility>
#include <vector>

namespace hui
{
namespace
{

TEST(RegisteredTitles, RemembersTheFtpPortThatAnswered)
{
    const std::string dir = ::testing::TempDir() + "orion-ftp-port";
    ASSERT_TRUE(save::ensure_directory(dir));
    std::remove((dir + "/ftp-port.txt").c_str());
    EXPECT_EQ(orion::ftp_port_of(dir, 2121), 2121); // nothing found yet
    ASSERT_TRUE(save::write_atomic(dir + "/ftp-port.txt", "1337\n").empty());
    EXPECT_EQ(orion::ftp_port_of(dir, 2121), 1337);
    ASSERT_TRUE(save::write_atomic(dir + "/ftp-port.txt", "nonsense").empty());
    EXPECT_EQ(orion::ftp_port_of(dir, 2121), 2121);
    EXPECT_EQ(orion::ftp_port_of("", 21), 21);
}

// ShadowMountPlus's API on a port of the test's own (orion/shadowmount_api.hpp):
// it lists these games, by ID and name, and has a small picture of each.
class ShadowMountStandIn
{
  public:
    explicit ShadowMountStandIn(const std::vector<std::pair<std::string, std::string>> &games)
    {
        for (const auto &[id, name] : games)
            games_ += std::string(games_.empty() ? "" : ", ") + R"({"title_id": ")" + id +
                      R"(", "title_name": ")" + name +
                      R"(", "platform": "ps5", "installed": true})";
        listener_ = ::socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        socklen_t size = sizeof(address);
        EXPECT_EQ(::bind(listener_, reinterpret_cast<const sockaddr *>(&address), sizeof(address)),
                  0);
        EXPECT_EQ(::listen(listener_, 4), 0);
        EXPECT_EQ(::getsockname(listener_, reinterpret_cast<sockaddr *>(&address), &size), 0);
        port_ = ntohs(address.sin_port);
        thread_ = std::thread([this]() { serve(); });
    }
    ~ShadowMountStandIn()
    {
        stop();
    }
    ShadowMountStandIn(const ShadowMountStandIn &) = delete;
    ShadowMountStandIn &operator=(const ShadowMountStandIn &) = delete;

    int port() const
    {
        return port_;
    }
    // Ends it: what it was asked for, a path each, can be read from then on.
    const std::vector<std::string> &stop()
    {
        if (thread_.joinable())
        {
            ::shutdown(listener_, SHUT_RDWR);
            thread_.join();
            ::close(listener_);
        }
        return asked_;
    }
    static std::string small_picture()
    {
        return std::string("\x89PNG\r\n\x1a\n", 8) + "a small one";
    }
    // What happens while it is asked for a picture; said before the run.
    std::function<void()> on_picture;

  private:
    void serve()
    {
        for (;;)
        {
            const int client = ::accept(listener_, nullptr, nullptr);
            if (client < 0)
                return;
            std::string request;
            char chunk[4096];
            // The question about the games comes with a body, {...}.
            while (request.find("\r\n\r\n") == std::string::npos ||
                   (request.rfind("POST", 0) == 0 && request.back() != '}'))
            {
                const ssize_t got = ::recv(client, chunk, sizeof(chunk), 0);
                if (got <= 0)
                    break;
                request.append(chunk, static_cast<std::size_t>(got));
            }
            const std::size_t from = request.find(' ') + 1;
            asked_.push_back(request.substr(from, request.find(' ', from) - from));
            const bool games = asked_.back() == "/api/v1/games";
            if (!games && on_picture)
                on_picture();
            const std::string body =
                games ? R"({"status": 0, "games": [)" + games_ + "]}" : small_picture();
            const std::string answer =
                "HTTP/1.1 200 OK\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" +
                body;
            ::send(client, answer.data(), answer.size(), MSG_NOSIGNAL);
            ::close(client);
        }
    }

    std::string games_;
    std::vector<std::string> asked_;
    std::thread thread_;
    int listener_ = -1;
    int port_ = 0;
};

// A game mounted from an image, where no FTP server runs: its picture is the
// home screen's sharp one, which ORION's payload copied. It was
// ShadowMountPlus's small one, and stayed that.
TEST(RegisteredTitles, ThePayloadsPictureComesBeforeShadowMountPlussSmallOne)
{
    const std::string dir = ::testing::TempDir() + "orion-registered-pictures";
    save::remove_tree(dir);
    ASSERT_TRUE(orion::make_directories(dir + "/" + orion::kSystemApps + "/PPSA90180"));
    ASSERT_TRUE(
        save::write_atomic(dir + "/" + orion::kSystemApps + "/PPSA90180/icon0.png", "a sharp one")
            .empty());
    ShadowMountStandIn mounted({{"PPSA90180", "Quiet Bay"}, {"PPSA90181", "Paper Kites"}});
    const testing::HeldPort nobody;
    orion::RegisteredTitles registered;
    ASSERT_TRUE(registered.start(dir, nobody.port(), mounted.port()));
    registered.wait();
    EXPECT_EQ(registered.result().titles, 2);
    EXPECT_EQ(registered.result().icons, 2);
    std::string icon;
    ASSERT_TRUE(save::read_file(dir + "/icons/PPSA90180.png", &icon));
    EXPECT_EQ(icon, "a sharp one");
    ASSERT_TRUE(save::read_file(dir + "/icons/PPSA90181.png", &icon));
    EXPECT_EQ(icon, ShadowMountStandIn::small_picture());
    // The next run finds both here.
    ASSERT_TRUE(registered.start(dir, nobody.port(), mounted.port()));
    registered.wait();
    EXPECT_EQ(registered.result().icons, 0);
    EXPECT_EQ(mounted.stop(),
              (std::vector<std::string>{"/api/v1/games", "/api/v1/games/icon?title_id=PPSA90181",
                                        "/api/v1/games"}));
    save::remove_tree(dir);
}

// The sharp one comes from another thread (orion::BackdropCopies), and may do
// so while ShadowMountPlus is asked for its own: that one no longer goes over it.
TEST(RegisteredTitles, ASharpPictureThatCameMeanwhileStays)
{
    const std::string dir = ::testing::TempDir() + "orion-registered-meanwhile";
    save::remove_tree(dir);
    ASSERT_TRUE(orion::make_directories(dir));
    const std::string path = dir + "/icons/PPSA90181.png";
    ShadowMountStandIn mounted({{"PPSA90181", "Paper Kites"}});
    mounted.on_picture = [&path]() { save::write_atomic(path, "a sharp one"); };
    const testing::HeldPort nobody;
    orion::RegisteredTitles registered;
    ASSERT_TRUE(registered.start(dir, nobody.port(), mounted.port()));
    registered.wait();
    EXPECT_EQ(registered.result().titles, 1);
    EXPECT_EQ(registered.result().icons, 0);
    std::string icon;
    ASSERT_TRUE(save::read_file(path, &icon));
    EXPECT_EQ(icon, "a sharp one");
    save::remove_tree(dir);
}

// With no FTP server and no ShadowMountPlus (as on a PC), the run still
// says which ports it tried, so a player's file shows what was missing.
TEST(RegisteredTitles, SaysWhatItTried)
{
    const std::string dir = ::testing::TempDir() + "orion-registered-log";
    ASSERT_TRUE(save::ensure_directory(dir));
    std::remove((dir + "/registered.txt").c_str());
    orion::RegisteredTitles registered;
    ASSERT_TRUE(registered.start(dir, 39999)); // a port nothing listens on
    registered.wait();
    EXPECT_TRUE(registered.take_finished());
    std::string log;
    ASSERT_TRUE(save::read_file(dir + "/registered.txt", &log));
    EXPECT_NE(log.find("FTP ports 39999 no, 2121 "), std::string::npos) << log;
    EXPECT_NE(log.find("1337 "), std::string::npos) << log;
    EXPECT_NE(log.find("ShadowMountPlus: "), std::string::npos) << log;
}

// No FTP server: the titles ORION's payload copied out of /user/app join
// all the same, with their icons, and only the ones still installed.
TEST(RegisteredTitles, ListsWhatThePayloadFoundWithoutFtp)
{
    const std::string dir = ::testing::TempDir() + "orion-registered-payload";
    const std::string apps = dir + "/" + orion::kSystemApps;
    ASSERT_TRUE(save::ensure_directory(dir));
    ASSERT_TRUE(save::ensure_directory(apps));
    ASSERT_TRUE(save::ensure_directory(apps + "/PPSA90108"));
    ASSERT_TRUE(save::ensure_directory(apps + "/PPSA90999"));
    std::remove((dir + "/registered.tsv").c_str());
    std::remove((dir + "/icons/PPSA90108.png").c_str());
    std::string param;
    ASSERT_TRUE(save::read_file(std::string(HUI_SOURCE_DIR) +
                                    "/tests/fixtures/library/homebrew/PPSA90108/sce_sys/param.json",
                                &param));
    ASSERT_TRUE(save::write_atomic(apps + "/PPSA90108/param.json", param).empty());
    ASSERT_TRUE(save::write_atomic(apps + "/PPSA90108/icon0.png", "png").empty());
    // Copied before, uninstalled since: not in the list any more.
    ASSERT_TRUE(save::write_atomic(apps + "/PPSA90999/param.json", param).empty());
    ASSERT_TRUE(save::write_atomic(apps + "/index.txt", "PPSA90108\nnot-an-id\n").empty());

    orion::RegisteredTitles registered;
    ASSERT_TRUE(registered.start(dir, 39999));
    registered.wait();
    EXPECT_TRUE(registered.take_finished());
    const orion::RegisteredTitles::Result result = registered.result();
    EXPECT_TRUE(result.server);
    EXPECT_EQ(result.titles, 1);
    std::string cache;
    ASSERT_TRUE(save::read_file(dir + "/registered.tsv", &cache));
    EXPECT_EQ(cache.rfind("PPSA90108\t", 0), 0u) << cache;
    EXPECT_EQ(cache.find("PPSA90999"), std::string::npos);
    std::string icon;
    ASSERT_TRUE(save::read_file(dir + "/icons/PPSA90108.png", &icon));
    EXPECT_EQ(icon, "png");
    std::string log;
    ASSERT_TRUE(save::read_file(dir + "/registered.txt", &log));
    EXPECT_NE(log.find("ORION's payload: 1 more"), std::string::npos) << log;
}

TEST(RegisteredTitles, TheTitlesOfAList)
{
    EXPECT_TRUE(orion::listed_ids("").empty());
    // As the payload lists them, and as registered.tsv does; the last line
    // may have no end.
    EXPECT_EQ(orion::listed_ids("PPSA90101\n\nPPSA90102\t0\t0\t0\tQuiet Bay\nCUSA90103"),
              (std::unordered_set<std::string>{"PPSA90101", "PPSA90102", "CUSA90103"}));
}

// An app uninstalled leaves every list kept of what the system has, and
// nothing else does.
TEST(RegisteredTitles, AnAppThatIsGoneIsForgotten)
{
    const std::string dir = ::testing::TempDir() + "orion-registered-forget";
    const std::string apps = dir + "/" + orion::kSystemApps;
    save::remove_tree(dir);
    ASSERT_TRUE(save::ensure_directory(dir));
    ASSERT_TRUE(save::ensure_directory(apps));
    const auto text = [&](const std::string &file)
    {
        std::string out;
        save::read_file(dir + "/" + file, &out, 1u << 20);
        return out;
    };
    const std::string registered = "CUSA90103\t0\t0\t0\tPPSA90102\nPPSA90102\t0\t0\t0\tQuiet Bay\n"
                                   "PPSA90109\t0\t0\t0\tTin Orchard\n";
    ASSERT_EQ(save::write_atomic(dir + "/registered.tsv", registered), "");
    ASSERT_EQ(save::write_atomic(apps + "/index.txt", "PPSA90101\nPPSA90102"), "");
    ASSERT_EQ(save::write_atomic(apps + "/addcont.txt",
                                 "PPSA90102\tNIGHTPACK0000001\nPPSA90101\tSEEDS00000000001\n"
                                 "PPSA90102\tSEEDS00000000001\n"),
              "");
    orion::forget_registered(dir, "PPSA90102");
    EXPECT_EQ(text("registered.tsv"),
              "CUSA90103\t0\t0\t0\tPPSA90102\nPPSA90109\t0\t0\t0\tTin Orchard\n");
    EXPECT_EQ(text("system-apps/index.txt"), "PPSA90101\n");
    EXPECT_EQ(text("system-apps/addcont.txt"), "PPSA90101\tSEEDS00000000001\n");
    // One that is on none of them changes nothing, nor does it where there
    // are no lists yet.
    orion::forget_registered(dir, "PPSA9010");
    EXPECT_EQ(text("system-apps/index.txt"), "PPSA90101\n");
    save::remove_tree(apps);
    orion::forget_registered(dir, "PPSA90109");
    EXPECT_EQ(text("registered.tsv"), "CUSA90103\t0\t0\t0\tPPSA90102\n");
    save::remove_tree(dir);
}

// A console whose FTP server lists its installed titles: a PS5 game with its
// metadata where the system keeps it, a tile a payload installed with its own,
// and a folder that is no title.
class RegisteredTitlesOverFtp : public ::testing::Test
{
  protected:
    static constexpr const char *kGame = "PPSA90101";
    static constexpr const char *kTile = "PPSA90102";
    static constexpr const char *kLast = "PPSA90103";

    void SetUp() override
    {
        dir_ = ::testing::TempDir() + "orion-registered-ftp";
        save::remove_tree(dir_);
        ASSERT_TRUE(save::ensure_directory(dir_));
        installed(kGame, "Harbour Lights");
        ftp_.files[std::string("/user/app/") + kTile + "/sce_sys/param.json"] =
            param(kTile, "Payload Page");
        ftp_.files[std::string("/user/app/") + kTile + "/sce_sys/icon0.png"] = "its own icon";
        installed(kLast, "Tin Orchard");
        ftp_.files["/user/app/NPXS40000/app.pkg"] = "a system app";  // no title ID of a game's
        ftp_.files["/user/app/PPSA90109/app.pkg"] = "a placeholder"; // and no metadata at all
    }
    void TearDown() override
    {
        ftp_.stop();
        save::remove_tree(dir_);
    }
    static std::string param(const std::string &id, const std::string &name)
    {
        return R"({"titleId": ")" + id +
               R"(", "applicationCategoryType": 0, "localizedParameters": {"defaultLanguage": )"
               R"("en-US", "en-US": {"titleName": ")" +
               name + "\"}}}";
    }
    void installed(const std::string &id, const std::string &name)
    {
        ftp_.files["/user/app/" + id + "/app.pkg"] = "a game";
        ftp_.files["/user/appmeta/" + id + "/param.json"] = param(id, name);
        ftp_.files["/user/appmeta/" + id + "/icon0.png"] = "icon of " + name;
    }
    orion::RegisteredTitles::Result look()
    {
        orion::RegisteredTitles registered;
        // Nothing listens for ShadowMountPlus's part of it.
        EXPECT_TRUE(registered.start(dir_, ftp_.port(), nobody_.port()));
        registered.wait();
        EXPECT_TRUE(registered.take_finished());
        return registered.result();
    }
    std::string text(const std::string &file) const
    {
        std::string out;
        save::read_file(dir_ + "/" + file, &out, 1u << 20);
        return out;
    }
    // The titles the cache lists: "Harbour Lights, Tin Orchard".
    std::string listed() const
    {
        library::Library library;
        library::merge_registered(library, text("registered.tsv"), dir_ + "/icons", "");
        std::string names;
        for (const library::Title &title : library.titles)
            names += (names.empty() ? "" : ", ") + title.name;
        return names;
    }

    std::string dir_;
    testing::FakeFtp ftp_;
    testing::HeldPort nobody_;
};

TEST_F(RegisteredTitlesOverFtp, ListsWhatTheSystemHas)
{
    ftp_.start();
    const orion::RegisteredTitles::Result found = look();
    EXPECT_EQ(listed(), "Harbour Lights, Payload Page, Tin Orchard");
    EXPECT_EQ(found.titles, 3);
    EXPECT_EQ(found.icons, 3);
    EXPECT_TRUE(found.server);
    EXPECT_TRUE(found.changed);
    EXPECT_EQ(found.ftp_port, ftp_.port());
    EXPECT_EQ(text("ftp-port.txt"), std::to_string(ftp_.port()) + "\n");
    EXPECT_EQ(text("icons/PPSA90101.png"), "icon of Harbour Lights");
    EXPECT_EQ(text("icons/PPSA90102.png"), "its own icon");
    EXPECT_NE(text("registered.txt").find("5 folders, 2 without metadata, 0 without an answer"),
              std::string::npos)
        << text("registered.txt");

    // The same again is no news, and the icons are here already.
    const orion::RegisteredTitles::Result again = look();
    EXPECT_FALSE(again.changed);
    EXPECT_EQ(again.titles, 3);
    EXPECT_EQ(again.icons, 0);
}

// A reply that does not come ends the connection. The scan went on without
// one, so every title after it was left out of the library until the next
// start; it connects again.
TEST_F(RegisteredTitlesOverFtp, OneReplyThatDoesNotComeCostsNoTitle)
{
    const std::string first = std::string("/user/appmeta/") + kGame;
    ftp_.drops = {first + "/param.json", first + "/icon0.png"};
    ftp_.start();
    const orion::RegisteredTitles::Result found = look();
    EXPECT_EQ(listed(), "Harbour Lights, Payload Page, Tin Orchard");
    EXPECT_EQ(found.icons, 3);
}

// A picture the server does not give is the payload's, where it copied one.
TEST_F(RegisteredTitlesOverFtp, APictureTheServerDoesNotGiveIsThePayloads)
{
    ftp_.busy = {std::string("/user/appmeta/") + kGame + "/icon0.png"};
    ftp_.files.erase(std::string("/user/app/") + kTile + "/sce_sys/icon0.png");
    ASSERT_TRUE(orion::make_directories(dir_ + "/" + orion::kSystemApps + "/" + kGame));
    ASSERT_TRUE(save::write_atomic(dir_ + "/" + orion::kSystemApps + "/" + kGame + "/icon0.png",
                                   "the payload's")
                    .empty());
    ftp_.start();
    EXPECT_EQ(look().icons, 2);
    EXPECT_EQ(text("icons/PPSA90101.png"), "the payload's");
    EXPECT_EQ(text("icons/PPSA90102.png"), ""); // neither has one of this
    EXPECT_EQ(text("icons/PPSA90103.png"), "icon of Tin Orchard");
}

// A title the server lists and says nothing more about, however often it is
// asked, is still the one an earlier run read.
TEST_F(RegisteredTitlesOverFtp, ATitleNobodyAnswersAboutStaysAsItWas)
{
    ftp_.start();
    look();
    ftp_.stop();
    const std::string game = std::string("/user/appmeta/") + kGame + "/param.json";
    const std::string last = std::string("/user/appmeta/") + kLast + "/param.json";
    ftp_.busy = {game, "/system_data/priv/appmeta/PPSA90101/param.sfo"};
    ftp_.files.erase(last); // and this one has lost its metadata
    ftp_.start();
    const orion::RegisteredTitles::Result found = look();
    EXPECT_EQ(listed(), "Harbour Lights, Payload Page");
    EXPECT_EQ(found.titles, 2);
    EXPECT_NE(text("registered.txt").find("3 without metadata, 1 without an answer"),
              std::string::npos)
        << text("registered.txt");
    ftp_.stop();

    // A server that ends every connection is not asked for ever.
    ftp_.asked.clear();
    ftp_.busy.clear();
    for (int i = 0; i < 50; ++i)
        ftp_.drops.insert({game, last});
    ftp_.start();
    look();
    EXPECT_EQ(listed(), "Harbour Lights, Payload Page");
    ftp_.stop();
    EXPECT_LE(ftp_.asked.size(), 20u);
}

} // namespace
} // namespace hui
