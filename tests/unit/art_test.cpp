// ORION Media Center - Tests: box art matching and ORION's downloader, with a fake server.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/save_file.hpp"
#include "library/art_match.hpp"
#include "orion/art_fetcher.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

namespace hui
{
namespace
{

const std::vector<std::string> kPictures = {
    "Chrono Trigger (USA).png",
    "Chrono Trigger (Japan).png",
    "Legend of Zelda, The - The Minish Cap (USA).png",
    "Ratchet _ Clank (USA).png",
    "Pokemon - Emerald Version (USA, Europe).png",
    "Mario Kart DS (Europe) (En,Fr,De,Es,It).png",
    "Mario Kart DS (USA, Australia).png",
    "Mario Kart DS (USA, Australia) (Beta).png",
};

TEST(ArtMatch, FindsTheReleaseOfTheRomsRegion)
{
    using library::match_art;
    EXPECT_EQ(match_art("3055 - Chrono Trigger (U)(XenoPhobia).nds", kPictures),
              "Chrono Trigger (USA).png");
    EXPECT_EQ(match_art("Chrono Trigger (J).nds", kPictures), "Chrono Trigger (Japan).png");
    EXPECT_EQ(match_art("The Legend of Zelda - The Minish Cap (U).gba", kPictures),
              "Legend of Zelda, The - The Minish Cap (USA).png");
    EXPECT_EQ(match_art("Ratchet & Clank (USA).iso", kPictures), "Ratchet _ Clank (USA).png");
    EXPECT_EQ(match_art("Pokemon - Emerald Version (U) [!].gba", kPictures),
              "Pokemon - Emerald Version (USA, Europe).png");
    EXPECT_EQ(match_art("Mario Kart DS (E).nds", kPictures),
              "Mario Kart DS (Europe) (En,Fr,De,Es,It).png");
    // No region: USA first, and the release before its beta.
    EXPECT_EQ(match_art("Mario Kart DS.nds", kPictures), "Mario Kart DS (USA, Australia).png");
    EXPECT_EQ(match_art("Unknown Game (USA).gba", kPictures), "");
    EXPECT_EQ(match_art("(USA).gba", kPictures), "");
}

TEST(ArtMatch, ReadsAnIndexPageAndEncodesUrls)
{
    const std::string page =
        R"(<a href="../">Parent</a><a href="Chrono%20Trigger%20%28USA%29.png">x</a>)"
        R"(<a href="sub/evil.png">y</a><a href="readme.txt">z</a><a href=".hidden.png">w</a>)";
    const std::vector<std::string> pictures = library::parse_art_index(page);
    ASSERT_EQ(pictures.size(), 1u);
    EXPECT_EQ(pictures[0], "Chrono Trigger (USA).png");
    EXPECT_EQ(library::url_encode("Nintendo - Nintendo DS"), "Nintendo%20-%20Nintendo%20DS");
    EXPECT_EQ(library::url_encode("A&B (USA).png"), "A%26B%20%28USA%29.png");
}

// A server that answers from a map, counting what it was asked; offline,
// nothing reaches it.
struct FakeServer
{
    std::map<std::string, std::string> pages;
    std::vector<std::string> asked;
    bool offline = false;

    orion::HttpGet get()
    {
        return
            [this](const std::string &url, std::size_t limit, std::string *body, std::string *error)
        {
            asked.push_back(url);
            if (offline)
            {
                *error = "Could not connect to server";
                return false;
            }
            const auto page = pages.find(url);
            if (page == pages.end())
            {
                *error = "HTTP 404";
                return false;
            }
            if (page->second.size() > limit)
            {
                *error = "too large";
                return false;
            }
            *body = page->second;
            return true;
        };
    }
};

const std::string kPng = std::string("\x89PNG\r\n\x1a\n", 8) + "picture";
const std::string kDs =
    "https://thumbnails.libretro.com/Nintendo%20-%20Nintendo%20DS/Named_Boxarts/";

orion::ArtJob job(const std::string &id, const std::string &rom, const std::string &dir)
{
    orion::ArtJob out;
    out.id = id;
    out.system = "Nintendo - Nintendo DS";
    out.rom_file = rom;
    const std::size_t dot = rom.rfind('.');
    out.target = dir + "/art/Nintendo - Nintendo DS/" + rom.substr(0, dot) + ".png";
    return out;
}

TEST(ArtFetcher, DownloadsWhatMatchesAndReportsTheRest)
{
    const std::string dir = ::testing::TempDir() + "hui-art-fetcher";
    std::remove((dir + "/art/Nintendo - Nintendo DS/3055 - Chrono Trigger (U).png").c_str());
    FakeServer server;
    server.pages[kDs] = R"(<a href="Chrono%20Trigger%20%28USA%29.png">)"
                        R"(<a href="Moon%20Garden%20%28Japan%29.png">)";
    server.pages[kDs + "Chrono%20Trigger%20%28USA%29.png"] = kPng;
    server.pages[kDs + "Moon%20Garden%20%28Japan%29.png"] = "<html>not a picture</html>";
    orion::ArtFetcher art(server.get());
    ASSERT_TRUE(art.start({job("rom-000000000001", "3055 - Chrono Trigger (U).nds", dir),
                           job("rom-000000000002", "Starfall (USA).nds", dir),
                           job("rom-000000000003", "Moon Garden (Japan).nds", dir)},
                          dir + "/art.txt"));
    art.wait();
    EXPECT_FALSE(art.running());
    EXPECT_TRUE(art.take_finished());
    EXPECT_FALSE(art.take_finished()); // once

    const orion::ArtFetcher::Progress done = art.progress();
    EXPECT_EQ(done.total, 3);
    EXPECT_EQ(done.done, 3);
    EXPECT_EQ(done.found, 1);
    EXPECT_EQ(done.missing, 1);
    EXPECT_EQ(done.failed, 1); // the page that is not a PNG
    EXPECT_EQ(done.error, "not a PNG");
    // One index for the system, however many games it has.
    EXPECT_EQ(std::count(server.asked.begin(), server.asked.end(), kDs), 1);

    const std::vector<orion::ArtFound> found = art.take_found();
    ASSERT_EQ(found.size(), 1u);
    EXPECT_EQ(found[0].id, "rom-000000000001");
    std::string bytes;
    ASSERT_TRUE(save::read_file(found[0].path, &bytes));
    EXPECT_EQ(bytes, kPng);
    EXPECT_TRUE(art.take_found().empty());
    EXPECT_EQ(art.take_missing(), std::vector<std::string>{"rom-000000000002"});
}

TEST(ArtFetcher, AsksSteamGridDbForWhatTheOthersLack)
{
    const std::string dir = ::testing::TempDir() + "hui-art-grid";
    std::remove((dir + "/art/Nintendo - Nintendo DS/Starfall (USA).png").c_str());
    FakeServer server;
    server.pages[kDs] = R"(<a href="Chrono%20Trigger%20%28USA%29.png">)";
    server.pages["https://cdn.example/starfall.png"] = kPng;
    std::vector<std::string> searched;
    const orion::HttpGetWith grid = [&](const std::string &url, const std::vector<std::string> &,
                                        std::size_t, std::string *body, std::string *)
    {
        searched.push_back(url);
        *body = url.find("/search/") != std::string::npos
                    ? R"({"success": true, "data": [{"id": 3}]})"
                    : R"({"success": true, "data": [{"mime": "image/png",
                          "url": "https://cdn.example/starfall.png"}]})";
        return true;
    };
    orion::ArtFetcher art(server.get());
    art.set_grid_source("k", grid);
    ASSERT_TRUE(art.start({job("rom-000000000002", "Starfall (USA).nds", dir)}, dir + "/art.txt"));
    art.wait();
    EXPECT_EQ(art.progress().found, 1);
    EXPECT_EQ(art.progress().missing, 0);
    ASSERT_EQ(searched.size(), 2u);
    EXPECT_NE(searched[0].find("/autocomplete/Starfall"), std::string::npos);
    std::string bytes;
    ASSERT_TRUE(save::read_file(dir + "/art/Nintendo - Nintendo DS/Starfall (USA).png", &bytes));
    EXPECT_EQ(bytes, kPng);

    // No key: SteamGridDB is not asked, and the game stays missing.
    searched.clear();
    art.set_grid_source("", grid);
    ASSERT_TRUE(
        art.start({job("rom-000000000004", "Comet Post (USA).nds", dir)}, dir + "/art.txt"));
    art.wait();
    EXPECT_EQ(art.progress().missing, 1);
    EXPECT_TRUE(searched.empty());
}

// A RomM game: its server's cover is asked first, with the token; a game
// it has no cover for goes on to the usual sources.
TEST(ArtFetcher, AsksTheGamesOwnServerFirst)
{
    const std::string dir = ::testing::TempDir() + "hui-art-server";
    std::remove((dir + "/art/Nintendo - Nintendo DS/Starfall (USA).png").c_str());
    FakeServer server;
    server.pages[kDs] = R"(<a href="Comet%20Post%20%28USA%29.png">)";
    server.pages[kDs + "Comet%20Post%20%28USA%29.png"] = kPng;
    std::vector<std::string> asked;
    std::vector<std::string> keys;
    const orion::HttpGetWith with = [&](const std::string &url,
                                        const std::vector<std::string> &headers, std::size_t,
                                        std::string *body, std::string *error)
    {
        asked.push_back(url);
        keys = headers;
        if (url != "http://nas:3000/c/1.png")
        {
            *error = "HTTP 404";
            return false;
        }
        *body = kPng;
        return true;
    };
    orion::ArtFetcher art(server.get());
    art.set_grid_source("", with);
    orion::ArtJob starfall = job("rom-000000000011", "Starfall (USA).nds", dir);
    starfall.first_url = "http://nas:3000/c/1.png";
    starfall.first_headers = {"Authorization: Bearer rmm_token"};
    orion::ArtJob comet = job("rom-000000000012", "Comet Post (USA).nds", dir);
    comet.first_url = "http://nas:3000/c/2.png"; // the server has none
    ASSERT_TRUE(art.start({starfall, comet}, dir + "/art.txt"));
    art.wait();
    EXPECT_EQ(art.progress().found, 2);
    EXPECT_EQ(asked.size(), 2u);
    EXPECT_EQ(keys, std::vector<std::string>{}); // the second job had no headers
    std::string bytes;
    ASSERT_TRUE(save::read_file(dir + "/art/Nintendo - Nintendo DS/Starfall (USA).png", &bytes));
    EXPECT_EQ(bytes, kPng);
    // The libretro index was asked only for the game the server lacked.
    EXPECT_EQ(std::count(server.asked.begin(), server.asked.end(), kDs), 1);
}

TEST(ArtFetcher, StopsAskingWhenTheNetworkIsGone)
{
    const std::string dir = ::testing::TempDir() + "hui-art-offline";
    FakeServer server;
    server.offline = true; // every request fails
    orion::ArtFetcher art(server.get());
    std::vector<orion::ArtJob> jobs;
    const char *systems[] = {"A - One", "B - Two", "C - Three", "D - Four", "E - Five"};
    for (const char *system : systems)
    {
        orion::ArtJob next = job("rom-00000000000a", "Game (USA).bin", dir);
        next.system = system;
        jobs.push_back(next);
    }
    ASSERT_TRUE(art.start(std::move(jobs), ""));
    art.wait();
    const orion::ArtFetcher::Progress done = art.progress();
    EXPECT_EQ(done.failed, 5);
    EXPECT_EQ(done.error, "Could not connect to server");
    EXPECT_EQ(server.asked.size(), 3u);      // then it gives up
    EXPECT_TRUE(art.take_missing().empty()); // failures are worth another try
}

// A system libretro keeps no covers for answers 404: no picture there, not a
// failure (the network works), and SteamGridDB is asked instead.
TEST(ArtFetcher, TakesAMissingIndexAsNoPictures)
{
    const std::string dir = ::testing::TempDir() + "hui-art-no-index";
    FakeServer server; // knows no page: every one is a 404
    orion::ArtFetcher art(server.get());
    std::vector<orion::ArtJob> jobs;
    const char *systems[] = {"A - One", "B - Two", "C - Three", "D - Four", "E - Five"};
    for (const char *system : systems)
    {
        orion::ArtJob next = job("rom-00000000000b", "Game (USA).bin", dir);
        next.system = system;
        jobs.push_back(next);
    }
    ASSERT_TRUE(art.start(std::move(jobs), ""));
    art.wait();
    const orion::ArtFetcher::Progress done = art.progress();
    EXPECT_EQ(done.failed, 0);
    EXPECT_EQ(done.missing, 5);
    EXPECT_TRUE(done.error.empty());
    EXPECT_EQ(server.asked.size(), 5u); // each system's index, none given up on
}

// GameTDB: covers by a game's ID, its region first; Switch games by name,
// through an index of GameTDB's list.
TEST(ArtMatch, FindsGameTdbCoversByIdAndSwitchGamesByName)
{
    EXPECT_EQ(library::gametdb_platform("Nintendo - Wii U"), "wiiu");
    EXPECT_EQ(library::gametdb_platform("Nintendo - Switch"), "switch");
    EXPECT_EQ(library::gametdb_platform("Nintendo - Game Boy"), "");
    const std::vector<std::string> wiiu = library::gametdb_covers("wiiu", "AQBP01");
    ASSERT_EQ(wiiu.size(), 6u);
    EXPECT_EQ(wiiu[0], "https://art.gametdb.com/wiiu/coverHQ/EN/AQBP01.jpg"); // P: Europe
    EXPECT_EQ(wiiu[1], "https://art.gametdb.com/wiiu/coverHQ/US/AQBP01.jpg");
    EXPECT_EQ(wiiu[3], "https://art.gametdb.com/wiiu/coverM/EN/AQBP01.jpg");
    EXPECT_EQ(library::gametdb_covers("switch", "AQB7A")[0],
              "https://art.gametdb.com/switch/coverHQ/US/AQB7A.jpg");

    const char *xml = R"xml(<datafile>
        <game name="Moon Garden: Second Bloom (EN,FR)"><id>AMG2A</id><region>ALL</region></game>
        <game name="Moon Garden: Second Bloom (JA)"><id>AMG2B</id></game>
        <game name="Quiet Bay &amp; Friends (EN)"><id>AQBFA</id></game>
        <game name="No Id Here (EN)"></game>
    </datafile>)xml";
    const std::string index = library::gametdb_title_index(xml);
    EXPECT_EQ(library::gametdb_id(index, "Moon Garden Second Bloom"), "AMG2A"); // the first
    EXPECT_EQ(library::gametdb_id(index, "Quiet Bay & Friends"), "AQBFA");
    EXPECT_EQ(library::gametdb_id(index, "No Id Here"), "");
    EXPECT_EQ(library::gametdb_id(index, "Elsewhere"), "");
}

TEST(ArtFetcher, DownloadsGameTdbCoversByIdAndName)
{
    const std::string dir = ::testing::TempDir() + "hui-art-gametdb";
    const std::string wiiu = dir + "/art/Nintendo - Wii U";
    const std::string nx = dir + "/art/Nintendo - Switch";
    for (const std::string &file : {wiiu + "/Quiet Bay.png", nx + "/Moon Garden.png"})
        std::remove(file.c_str());
    ASSERT_TRUE(orion::make_directories(nx));
    // The Switch index, as a run before left it.
    ASSERT_TRUE(save::write_atomic(nx + "/gametdb-switch.tsv", "moongarden\tAMG7A\n").empty());
    const std::string jpeg = std::string("\xff\xd8\xff\xe0", 4) + "cover";
    FakeServer server;
    server.pages["https://art.gametdb.com/wiiu/coverHQ/US/AQBE01.jpg"] = jpeg;
    server.pages["https://art.gametdb.com/switch/coverM/US/AMG7A.jpg"] = jpeg; // no HQ one
    orion::ArtFetcher art(server.get());
    orion::ArtJob bay;
    bay.id = "rom-00000000000b";
    bay.system = "Nintendo - Wii U";
    bay.rom_file = "title.tmd";
    bay.serial = "AQBE01";
    bay.target = wiiu + "/Quiet Bay.png";
    orion::ArtJob moon;
    moon.id = "rom-00000000000c";
    moon.system = "Nintendo - Switch";
    moon.rom_file = "Moon Garden [0100AAAA00000000][v0][US].xci";
    moon.name = "Moon Garden";
    moon.target = nx + "/Moon Garden.png";
    orion::ArtJob unknown = moon;
    unknown.id = "rom-00000000000d";
    unknown.name = "Not In The List";
    ASSERT_TRUE(art.start({bay, moon, unknown}, ""));
    art.wait();
    const orion::ArtFetcher::Progress done = art.progress();
    EXPECT_EQ(done.found, 2);
    EXPECT_EQ(done.missing, 1);
    std::string bytes;
    ASSERT_TRUE(save::read_file(wiiu + "/Quiet Bay.png", &bytes));
    EXPECT_EQ(bytes, jpeg);
    // No libretro index was asked for: GameTDB has these.
    EXPECT_TRUE(std::none_of(server.asked.begin(), server.asked.end(), [](const std::string &url)
                             { return url.find("libretro") != std::string::npos; }));
}

// Full covers for 3D cases: GameTDB's (PNG for GameCube and Wii discs),
// asked with the box art or alone, and remembered when it has none.
TEST(ArtFetcher, DownloadsFullCoversWithTheBoxArtAndAlone)
{
    EXPECT_EQ(library::gametdb_full_platform("Nintendo - GameCube"), "wii");
    EXPECT_EQ(library::gametdb_full_platform("Nintendo - Wii U"), "wiiu");
    EXPECT_EQ(library::gametdb_full_platform("Sega - Saturn"), "");
    EXPECT_EQ(library::gametdb_full_covers("wii", "GQBP01")[0],
              "https://art.gametdb.com/wii/coverfullHQ/EN/GQBP01.png");
    EXPECT_EQ(library::gametdb_full_covers("ds", "AQBE")[0],
              "https://art.gametdb.com/ds/coverfullHQ/US/AQBE.jpg");
    // Its own ID in every region and size, then the other regions' releases.
    const std::vector<std::string> sleeves = library::gametdb_full_covers("ds", "AQBE");
    ASSERT_EQ(sleeves.size(), 10u);
    EXPECT_EQ(sleeves[6], "https://art.gametdb.com/ds/coverfullHQ/EN/AQBP.jpg");
    EXPECT_EQ(sleeves[9], "https://art.gametdb.com/ds/coverfull/JA/AQBJ.jpg");
    EXPECT_EQ(library::gametdb_full_covers("switch", "AQB7A").size(), 6u);

    const std::string dir = ::testing::TempDir() + "hui-art-full";
    const std::string full = dir + "/art/full/Nintendo - Wii U";
    ASSERT_TRUE(orion::make_directories(dir));
    for (const char *name : {"/Quiet Bay.png", "/Moon Garden.png"})
        std::remove((full + name).c_str());
    const std::string jpeg = std::string("\xff\xd8\xff\xe0", 4) + "cover";
    const std::string sleeve = std::string("\xff\xd8\xff\xe0", 4) + "sleeve";
    FakeServer server;
    server.pages["https://art.gametdb.com/wiiu/coverHQ/US/AQBE01.jpg"] = jpeg;
    server.pages["https://art.gametdb.com/wiiu/coverfullHQ/US/AQBE01.jpg"] = sleeve;
    server.pages["https://art.gametdb.com/wiiu/coverfull/US/AMGE01.jpg"] = sleeve; // no HQ one
    orion::ArtFetcher art(server.get());
    orion::ArtJob bay;
    bay.id = "rom-00000000001b";
    bay.system = "Nintendo - Wii U";
    bay.rom_file = "title.tmd";
    bay.serial = "AQBE01";
    bay.target = dir + "/art/Nintendo - Wii U/Quiet Bay.png";
    bay.full_target = full + "/Quiet Bay.png";
    orion::ArtJob moon = bay; // its box art is there: only the full cover
    moon.id = "rom-00000000001c";
    moon.serial = "AMGE01";
    moon.full_target = full + "/Moon Garden.png";
    moon.full_only = true;
    orion::ArtJob none = moon;
    none.id = "rom-00000000001d";
    none.serial = "ANONE1";
    none.full_target = full + "/Nothing.png";
    ASSERT_TRUE(art.start({bay, moon, none}, dir + "/art.txt"));
    art.wait();
    const orion::ArtFetcher::Progress done = art.progress();
    EXPECT_EQ(done.total, 1); // the box art asked for; full covers aside
    EXPECT_EQ(done.found, 1);
    EXPECT_EQ(done.full, 2);
    EXPECT_EQ(done.done, 3);
    std::string bytes;
    ASSERT_TRUE(save::read_file(full + "/Quiet Bay.png", &bytes));
    EXPECT_EQ(bytes, sleeve);
    ASSERT_TRUE(save::read_file(full + "/Moon Garden.png", &bytes));
    EXPECT_EQ(bytes, sleeve);
    int fulls = 0;
    for (const orion::ArtFound &found : art.take_found())
        fulls += found.full ? 1 : 0;
    EXPECT_EQ(fulls, 2);
    EXPECT_EQ(art.take_missing_full(), std::vector<std::string>{"rom-00000000001d"});
    EXPECT_TRUE(art.take_missing().empty());
}

// The art server: asked for the back, the spine and (for a console title)
// the front when no free source has a full cover; what it has not is
// remembered, and a server that cannot say is left alone for the run.
TEST(ArtFetcher, AsksTheArtServerForTheSleevesNoFreeSourceHas)
{
    const std::string dir = ::testing::TempDir() + "hui-art-server";
    ASSERT_TRUE(orion::make_directories(dir));
    // Its address: the file's first line, no slash at its end; else the one
    // built in; "off" for none.
    const std::string built_in = orion::art_server_address("");
    EXPECT_EQ(built_in.rfind("https://", 0), 0u);
    EXPECT_EQ(orion::art_server_address(dir), built_in);
    ASSERT_TRUE(
        save::write_atomic(dir + "/art-server.txt", "https://art.example.org/ \nmore\n").empty());
    EXPECT_EQ(orion::art_server_address(dir), "https://art.example.org");
    ASSERT_TRUE(save::write_atomic(dir + "/art-server.txt", "art.example.org\n").empty());
    EXPECT_EQ(orion::art_server_address(dir), built_in);
    ASSERT_TRUE(save::write_atomic(dir + "/art-server.txt", "off\n").empty());
    EXPECT_EQ(orion::art_server_address(dir), "");
    std::remove((dir + "/art-server.txt").c_str());

    // A 4 x 4 PNG of two colours: what the server sends, and the box art a
    // game has.
    const unsigned char pixels[] = {
        0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48,
        0x44, 0x52, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x04, 0x08, 0x02, 0x00, 0x00,
        0x00, 0x26, 0x93, 0x09, 0x29, 0x00, 0x00, 0x00, 0x18, 0x49, 0x44, 0x41, 0x54, 0x78,
        0xda, 0x63, 0x78, 0x30, 0x41, 0xc1, 0x20, 0xe1, 0x00, 0x84, 0x64, 0x80, 0xb3, 0x80,
        0x24, 0x03, 0x4e, 0x19, 0x00, 0x57, 0xd2, 0x17, 0x01, 0x59, 0x4f, 0xf6, 0xd6, 0x00,
        0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82};
    const std::string png(reinterpret_cast<const char *>(pixels), sizeof(pixels));
    // One of a single colour: the sheet sent for a back there is no scan of.
    const unsigned char sheet[] = {
        0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44,
        0x52, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x04, 0x08, 0x02, 0x00, 0x00, 0x00, 0x26,
        0x93, 0x09, 0x29, 0x00, 0x00, 0x00, 0x10, 0x49, 0x44, 0x41, 0x54, 0x78, 0xda, 0x63, 0x38,
        0xa1, 0xa1, 0x01, 0x47, 0x0c, 0xc4, 0x71, 0x00, 0xd1, 0x43, 0x11, 0x81, 0xa0, 0xd3, 0x6e,
        0x64, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82};
    const std::string blank(reinterpret_cast<const char *>(sheet), sizeof(sheet));
    const std::string full = dir + "/art/full";
    for (const char *name : {"/Sony - PlayStation Portable/Quiet Bay (USA).png",
                             "/Console/PPSA90108.png", "/Console/PPSA90109.png"})
        std::remove((full + name).c_str());
    ASSERT_TRUE(save::write_atomic(dir + "/front.png", png).empty());

    const std::string host = "https://art.example.org";
    const auto page = [&](const std::string &system, const std::string &name, const char *kind)
    {
        return host + "/v1/cover?system=" + library::url_encode(system) +
               "&name=" + library::url_encode(name) + "&kind=" + kind;
    };
    const std::string psp = "Sony - PlayStation Portable";
    FakeServer server;
    server.pages[page(psp, "Quiet Bay (USA).iso", "back")] = png;
    server.pages[page(psp, "Quiet Bay (USA).iso", "side")] = png;
    server.pages[page("ps5", "Moon Garden", "back")] = png; // no spine: the back's colour
    server.pages[page("ps5", "Moon Garden", "front")] = png;
    server.pages[page("ps5", "Comet Post", "back")] = png; // no front: no sleeve
    orion::ArtFetcher art(server.get());
    art.set_art_server(host);
    orion::ArtJob bay;
    bay.id = "rom-00000000002a";
    bay.system = psp;
    bay.rom_file = "Quiet Bay (USA).iso";
    bay.name = "Quiet Bay";
    bay.full_target = full + "/" + psp + "/Quiet Bay (USA).png";
    bay.full_only = true;
    bay.front_file = dir + "/front.png";
    orion::ArtJob moon;
    moon.id = "PPSA90108";
    moon.system = "ps5";
    moon.name = "Moon Garden";
    moon.console = true;
    moon.full_only = true;
    moon.full_target = full + "/Console/PPSA90108.png";
    moon.front_file = dir + "/front.png"; // its icon: not a cover, not used
    orion::ArtJob comet = moon;
    comet.id = "PPSA90109";
    comet.name = "Comet Post";
    comet.full_target = full + "/Console/PPSA90109.png";
    ASSERT_TRUE(art.start({bay, moon, comet}, dir + "/art.txt"));
    art.wait();
    EXPECT_EQ(art.progress().full, 2);
    EXPECT_EQ(art.progress().total, 0);
    std::string bytes;
    EXPECT_TRUE(save::read_file(bay.full_target, &bytes));
    EXPECT_FALSE(bytes.empty());
    EXPECT_TRUE(save::read_file(moon.full_target, &bytes));
    EXPECT_FALSE(save::read_file(comet.full_target, &bytes));
    EXPECT_EQ(art.take_missing_full(), std::vector<std::string>{"PPSA90109"});
    // The game's own box art was its front: the server's was not asked.
    EXPECT_EQ(std::count(server.asked.begin(), server.asked.end(),
                         page(psp, "Quiet Bay (USA).iso", "front")),
              0);
    EXPECT_EQ(
        std::count(server.asked.begin(), server.asked.end(), page("ps5", "Moon Garden", "front")),
        1);

    // A server that does not answer: nothing is remembered as missing, and
    // after three games in a row it is not asked again in the run.
    server.asked.clear();
    server.offline = true;
    orion::ArtJob other = bay;
    other.id = "rom-00000000002b";
    other.rom_file = "Starfall (USA).iso";
    other.full_target = full + "/" + psp + "/Starfall (USA).png";
    std::vector<orion::ArtJob> many;
    for (int i = 0; i < 5; ++i)
    {
        many.push_back(i % 2 == 0 ? other : comet);
        many.back().id += std::to_string(i);
        many.back().full_target += std::to_string(i);
    }
    ASSERT_TRUE(art.start(many, dir + "/art.txt"));
    art.wait();
    EXPECT_TRUE(art.take_missing_full().empty());
    EXPECT_EQ(server.asked.size(), 3u);

    // A back that is a blank sheet is no back: no sleeve is made of it.
    server.offline = false;
    server.pages[page("ps5", "Flat Field", "back")] = blank;
    server.pages[page("ps5", "Flat Field", "front")] = png;
    orion::ArtJob field = moon;
    field.id = "PPSA90110";
    field.name = "Flat Field";
    field.full_target = full + "/Console/PPSA90110.png";
    std::remove(field.full_target.c_str());
    ASSERT_TRUE(art.start({field}, dir + "/art.txt"));
    art.wait();
    EXPECT_FALSE(save::read_file(field.full_target, &bytes));
    EXPECT_EQ(art.take_missing_full(), std::vector<std::string>{"PPSA90110"});

    // A game whose box art is found in this run gets its back in the same
    // go ("Download box art again" on one game brings both).
    const std::string boxes =
        "https://thumbnails.libretro.com/Sony%20-%20PlayStation%20Portable/Named_Boxarts/";
    server.pages[boxes] = R"(<a href="Paper%20Lanterns%20%28USA%29.png">)";
    server.pages[boxes + "Paper%20Lanterns%20%28USA%29.png"] = png;
    server.pages[page(psp, "Paper Lanterns (USA).iso", "back")] = png;
    server.pages[page(psp, "Paper Lanterns (USA).iso", "side")] = png;
    orion::ArtJob lanterns;
    lanterns.id = "rom-00000000002c";
    lanterns.system = psp;
    lanterns.rom_file = "Paper Lanterns (USA).iso";
    lanterns.name = "Paper Lanterns";
    lanterns.target = dir + "/art/" + psp + "/Paper Lanterns (USA).png";
    lanterns.full_target = full + "/" + psp + "/Paper Lanterns (USA).png";
    lanterns.front_file = lanterns.target;
    std::remove(lanterns.target.c_str());
    std::remove(lanterns.full_target.c_str());
    ASSERT_TRUE(art.start({lanterns}, dir + "/art.txt"));
    art.wait();
    EXPECT_EQ(art.progress().found, 1);
    EXPECT_EQ(art.progress().full, 1);
    EXPECT_TRUE(save::read_file(lanterns.target, &bytes));
    EXPECT_TRUE(save::read_file(lanterns.full_target, &bytes));

    // With no server nothing is asked of one, and the games are given up.
    server.asked.clear();
    server.offline = false;
    art.set_art_server("");
    ASSERT_TRUE(art.start({other}, dir + "/art.txt"));
    art.wait();
    EXPECT_TRUE(server.asked.empty());
    EXPECT_EQ(art.take_missing_full(), std::vector<std::string>{"rom-00000000002b"});
}

// A disc's own picture, for the launch scene: GameTDB's by the game's ID,
// the larger size where its folder has one, with the box art or alone, and
// remembered when it has none.
TEST(ArtFetcher, DownloadsDiscPictures)
{
    EXPECT_EQ(library::gametdb_disc_platform("Nintendo - GameCube"), "wii");
    EXPECT_EQ(library::gametdb_disc_platform("Nintendo - Wii U"), "wiiu");
    EXPECT_EQ(library::gametdb_disc_platform("Nintendo - Nintendo DS"), "");
    EXPECT_EQ(library::gametdb_discs("wii", "GQBP01")[0],
              "https://art.gametdb.com/wii/disc/EN/GQBP01.png");
    EXPECT_EQ(library::gametdb_discs("wiiu", "AQBE01")[0],
              "https://art.gametdb.com/wiiu/discM/US/AQBE01.png");

    const std::string dir = ::testing::TempDir() + "hui-art-disc";
    const std::string discs = dir + "/art/disc/Nintendo - Wii U";
    ASSERT_TRUE(orion::make_directories(dir));
    for (const char *name : {"/Quiet Bay.png", "/Moon Garden.png", "/Nothing.png"})
        std::remove((discs + name).c_str());
    const std::string jpeg = std::string("\xff\xd8\xff\xe0", 4) + "cover";
    const std::string disc = std::string("\xff\xd8\xff\xe0", 4) + "disc";
    FakeServer server;
    server.pages["https://art.gametdb.com/wiiu/coverHQ/US/AQBE01.jpg"] = jpeg;
    server.pages["https://art.gametdb.com/wiiu/discM/US/AQBE01.png"] = disc;
    server.pages["https://art.gametdb.com/wiiu/disc/US/AMGE01.png"] = disc; // no larger one
    orion::ArtFetcher art(server.get());
    orion::ArtJob bay;
    bay.id = "rom-00000000002b";
    bay.system = "Nintendo - Wii U";
    bay.rom_file = "title.tmd";
    bay.serial = "AQBE01";
    bay.target = dir + "/art/Nintendo - Wii U/Quiet Bay.png";
    bay.disc_target = discs + "/Quiet Bay.png";
    orion::ArtJob moon = bay; // its box art is there: only the disc
    moon.id = "rom-00000000002c";
    moon.serial = "AMGE01";
    moon.disc_target = discs + "/Moon Garden.png";
    moon.full_only = true;
    orion::ArtJob none = moon;
    none.id = "rom-00000000002d";
    none.serial = "ANONE1";
    none.disc_target = discs + "/Nothing.png";
    ASSERT_TRUE(art.start({bay, moon, none}, dir + "/art.txt"));
    art.wait();
    const orion::ArtFetcher::Progress done = art.progress();
    EXPECT_EQ(done.total, 1); // the box art asked for; discs aside
    EXPECT_EQ(done.found, 1);
    // Every game looked at is counted, so "done of jobs" ends whole.
    EXPECT_EQ(done.jobs, 3);
    EXPECT_EQ(done.done, 3);
    std::string bytes;
    ASSERT_TRUE(save::read_file(discs + "/Quiet Bay.png", &bytes));
    EXPECT_EQ(bytes, disc);
    ASSERT_TRUE(save::read_file(discs + "/Moon Garden.png", &bytes));
    EXPECT_EQ(bytes, disc);
    EXPECT_FALSE(save::read_file(discs + "/Nothing.png", &bytes));
    EXPECT_EQ(art.take_missing_disc(), std::vector<std::string>{"rom-00000000002d"});
    // A disc alone asks no full cover, and none is remembered as missing.
    EXPECT_TRUE(art.take_missing_full().empty());
}

// Xbox 360 games: XboxUnity's covers by title ID, the official one first,
// cut to the front of the sleeve; a title it has none for goes on to the
// other sources and is remembered with its ID.
TEST(ArtFetcher, DownloadsXboxUnityCoversByTitleId)
{
    EXPECT_EQ(orion::pick_xboxunity_cover(R"({"Covers":[{"CoverID":"7","Rating":"5","Official":"0"},
        {"CoverID":"464","Rating":null,"Official":"1"}]})"),
              "464");
    EXPECT_EQ(orion::pick_xboxunity_cover(R"({"Covers":[],"CoversCount":0})"), "");
    library::Image tall;
    tall.width = 2;
    tall.height = 3;
    tall.rgba.assign(24, 9);
    library::Image front;
    ASSERT_TRUE(orion::front_of_sleeve(tall, &front));
    EXPECT_EQ(front.width, 2);

    const std::string dir = ::testing::TempDir() + "hui-art-xboxunity";
    const std::string x360 = dir + "/art/Microsoft - Xbox 360";
    std::remove((x360 + "/Harbor Lights.png").c_str());
    std::string sleeve; // 32 x 16: back, spine and front
    ASSERT_TRUE(
        save::read_file(std::string(HUI_SOURCE_DIR) + "/tests/fixtures/images/cover.jpg", &sleeve));
    const std::string unity = "https://xboxunity.net/Resources/Lib/";
    FakeServer server;
    server.pages[unity + "CoverInfo.php?titleid=454107D9"] =
        R"({"Covers":[{"CoverID":"7","Rating":"4","Official":"0"},{"CoverID":"464","Rating":null,"Official":"1"}]})";
    server.pages[unity + "Cover.php?size=large&cid=464"] = sleeve;
    server.pages[unity + "CoverInfo.php?titleid=4D5307E6"] = R"({"Covers":[],"CoversCount":0})";
    server.pages["https://thumbnails.libretro.com/Microsoft%20-%20Xbox%20360/Named_Boxarts/"] = "";
    orion::ArtFetcher art(server.get());
    orion::ArtJob harbor;
    harbor.id = "rom-0000000000a1";
    harbor.system = "Microsoft - Xbox 360";
    harbor.rom_file = "default.xex";
    harbor.name = "Harbor Lights";
    harbor.serial = "454107D9";
    harbor.target = x360 + "/Harbor Lights.png";
    orion::ArtJob relay = harbor;
    relay.id = "rom-0000000000a2";
    relay.rom_file = "Night Relay (USA).iso";
    relay.serial = "4D5307E6";
    relay.target = x360 + "/Night Relay (USA).png";
    ASSERT_TRUE(art.start({harbor, relay}, ""));
    art.wait();
    const orion::ArtFetcher::Progress done = art.progress();
    EXPECT_EQ(done.found, 1);
    EXPECT_EQ(done.missing, 1);
    EXPECT_EQ(art.take_missing(), std::vector<std::string>{"rom-0000000000a2"});
    std::string bytes;
    ASSERT_TRUE(save::read_file(harbor.target, &bytes));
    library::Image cover;
    ASSERT_TRUE(library::decode_png(bytes, 1024, &cover));
    EXPECT_EQ(cover.width, 11); // 16 tall, as wide as a case's front
    EXPECT_EQ(cover.height, 16);
}

} // namespace
} // namespace hui
