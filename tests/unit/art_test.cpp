// ORION Media Center - Tests: box art matching and ORION's downloader, with a fake server.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/save_file.hpp"
#include "library/art_match.hpp"
#include "library/sleeve.hpp"
#include "orion/art_fetcher.hpp"

#include "picture_files.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <functional>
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
    EXPECT_EQ(match_art("Pokémon – Emerald Version (U).gba", kPictures), // the same letters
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

// libretro's repositories, where its server cannot say: a list of files, and
// the files themselves.
TEST(ArtMatch, ReadsLibretrosRepositories)
{
    EXPECT_EQ(library::github_art_list("Nintendo - Game Boy"),
              "https://api.github.com/repos/libretro-thumbnails/Nintendo_-_Game_Boy/git/trees/"
              "HEAD:Named_Boxarts");
    EXPECT_EQ(library::github_art_url("Nintendo - Game Boy", "Moon Garden & Friends (USA).png"),
              "https://raw.githubusercontent.com/libretro-thumbnails/Nintendo_-_Game_Boy/HEAD/"
              "Named_Boxarts/Moon%20Garden%20%26%20Friends%20%28USA%29.png");
    const std::string tree = R"json({"sha":"5f2a","url":"https://api.example/path","tree":[
        {"path":"Moon Garden (USA).png","mode":"100644","type":"blob","sha":"1","size":9},
        {"path" : "\u00c9lan \"Caf\u00e9\".png","mode":"120000"},
        {"mode":"100644","path":"Quiet Bay (Japan).PNG"},
        {"path":"readme.md"},{"path":".hidden.png"},{"path":"sub/evil.png"},{"path":7},
        {"type":"path","path":"Tidal Echo.png"}
        ],"truncated":false})json";
    EXPECT_EQ(library::parse_art_tree(tree),
              (std::vector<std::string>{"Moon Garden (USA).png", "\xc3\x89lan \"Caf\xc3\xa9\".png",
                                        "Quiet Bay (Japan).PNG", "Tidal Echo.png"}));
    // Cut off anywhere it is read as far as it goes.
    for (std::size_t end = 0; end < tree.size(); ++end)
        EXPECT_LE(library::parse_art_tree(tree.substr(0, end)).size(), 4u);
    EXPECT_TRUE(library::parse_art_tree("").empty());

    // One file of the folder that says only which other one it is.
    EXPECT_EQ(library::art_link("Moon Garden (USA).png"), "Moon Garden (USA).png");
    EXPECT_EQ(library::art_link("./Moon Garden (USA).png"), "Moon Garden (USA).png");
    for (const char *other : {"", ".png", "../Moon Garden (USA).png", "sub/Moon.png",
                              "404: Not Found", "Moon\nGarden.png", "\x89PNG\r\n\x1a\n.png"})
        EXPECT_EQ(library::art_link(other), "") << other;
    EXPECT_EQ(library::art_link(std::string(300, 'a') + ".png"), "");
}

// A server that answers from a map, counting what it was asked; offline,
// nothing reaches it. An error of a page's own goes before.
struct FakeServer
{
    std::map<std::string, std::string> pages;
    std::map<std::string, std::string> errors;
    std::vector<std::string> asked;
    bool offline = false;

    // How often a page was asked for, or every one with this in its address.
    long long times(const std::string &part) const
    {
        return std::count_if(asked.begin(), asked.end(), [&](const std::string &url)
                             { return url.find(part) != std::string::npos; });
    }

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
            if (const auto own = errors.find(url); own != errors.end())
            {
                *error = own->second;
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

// A ZIP with one file in it, stored as it is.
std::string zip_of(const std::string &name, const std::string &text)
{
    const auto u16 = [](std::size_t value)
    { return std::string{static_cast<char>(value & 0xff), static_cast<char>(value >> 8 & 0xff)}; };
    const auto u32 = [&](std::size_t value) { return u16(value & 0xffff) + u16(value >> 16); };
    const std::string size = u32(text.size());
    const std::string about = u32(0) + size + size + u16(name.size()) + u16(0);
    const std::string file =
        std::string("PK\x03\x04", 4) + u16(20) + std::string(8, '\0') + about + name + text;
    const std::string entry = std::string("PK\x01\x02", 4) + u16(20) + u16(20) +
                              std::string(8, '\0') + about + std::string(14, '\0') + name;
    return file + entry + std::string("PK\x05\x06", 4) + u32(0) + u16(1) + u16(1) +
           u32(entry.size()) + u32(file.size()) + u16(0);
}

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
    EXPECT_EQ(done.failed, 1); // the page that is no picture
    EXPECT_EQ(done.error, "not a picture");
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
    // libretro's server and its repositories, then it gives both up.
    EXPECT_EQ(server.asked.size(), 6u);
    EXPECT_TRUE(art.take_missing().empty()); // failures are worth another try
}

// What games' own server gives, each its own cover; a run over these.
struct Kept
{
    explicit Kept(const char *name) : dir(::testing::TempDir() + name), art(server.get())
    {
        std::filesystem::remove_all(dir);
        std::filesystem::create_directories(dir);
        art.set_folder(dir + "/art");
        art.set_grid_source("",
                            [this](const std::string &url, const std::vector<std::string> &,
                                   std::size_t, std::string *body, std::string *)
                            {
                                asked.push_back(url);
                                if (on_asking)
                                    on_asking(url);
                                *body = kPng;
                                return true;
                            });
    }
    orion::ArtFetcher::Progress run(const std::vector<std::string> &games)
    {
        std::vector<orion::ArtJob> jobs;
        for (const std::string &name : games)
        {
            jobs.push_back(job("rom-" + name.substr(0, 1), name + ".nds", dir));
            jobs.back().first_url = "http://nas:3000/" + name.substr(0, 1);
        }
        EXPECT_TRUE(art.start(std::move(jobs), ""));
        art.wait();
        EXPECT_TRUE(art.take_finished());
        return art.progress();
    }

    std::string dir;
    FakeServer server; // has nothing
    std::vector<std::string> asked;
    std::function<void(const std::string &url)> on_asking;
    orion::ArtFetcher art;
};

// A full drive, or one that takes nothing, keeps out every picture: the first
// one tells, and no other is asked for. A library of thousands was downloaded
// for nothing, at every start.
TEST(ArtFetcher, WhatCannotBeKeptEndsTheRun)
{
    Kept kept("hui-art-not-kept");
    ASSERT_TRUE(save::write_atomic(kept.dir + "/art", "a file where the folder goes").empty());
    const orion::ArtFetcher::Progress done = kept.run({"A", "B", "C"});
    EXPECT_TRUE(done.over);
    EXPECT_EQ(done.done, 1);
    EXPECT_EQ(done.found, 0);
    EXPECT_EQ(done.failed, 1);
    EXPECT_EQ(done.error, "could not make " + kept.dir + "/art/Nintendo - Nintendo DS (errno 20)");
    EXPECT_EQ(kept.asked.size(), 1u);
    EXPECT_TRUE(kept.art.take_missing().empty());
    // The next run starts afresh.
    std::filesystem::remove(kept.dir + "/art");
    const orion::ArtFetcher::Progress again = kept.run({"A", "B", "C"});
    EXPECT_FALSE(again.over);
    EXPECT_EQ(again.found, 3);
}

// The same for a full cover and a disc's picture, which are no box art.
TEST(ArtFetcher, ACaseThatCannotBeKeptEndsTheRunToo)
{
    Kept kept("hui-art-case-not-kept");
    ASSERT_TRUE(save::write_atomic(kept.dir + "/full", "a file where the folder goes").empty());
    const std::string host = "https://art.example.org";
    const std::string psp = "Sony - PlayStation Portable";
    kept.art.set_art_server(host);
    for (const char *kind : {"front", "back", "media"})
        kept.server.pages[host + "/v1/cover?system=" + library::url_encode(psp) +
                          "&name=Quiet%20Bay.iso&kind=" + kind + "&sure=1"] =
            std::string(kind) == "back" ? testing::png_picture(27, 46) : testing::small_png();
    orion::ArtJob one = job("rom-1", "Quiet Bay.iso", kept.dir);
    one.system = psp;
    one.full_only = true;
    one.full_target = kept.dir + "/full/Quiet Bay.png";
    one.medium_target = kept.dir + "/disc/Quiet Bay.png";
    orion::ArtJob two = one;
    two.id = "rom-2";
    ASSERT_TRUE(kept.art.start({one, two}, ""));
    kept.art.wait();
    const orion::ArtFetcher::Progress done = kept.art.progress();
    EXPECT_TRUE(done.over) << done.error;
    EXPECT_EQ(done.done, 1);
    EXPECT_NE(done.error, "");
    EXPECT_FALSE(std::filesystem::exists(kept.dir + "/disc"));
    EXPECT_TRUE(kept.art.take_missing_full().empty());
    EXPECT_TRUE(kept.art.take_missing_medium().empty());
}

// A name its drive does not take keeps out that one picture.
TEST(ArtFetcher, ANameThatIsRefusedEndsNothing)
{
    Kept kept("hui-art-name");
    const orion::ArtFetcher::Progress done = kept.run({"A" + std::string(300, 'a'), "B"});
    EXPECT_FALSE(done.over);
    EXPECT_EQ(done.failed, 1);
    EXPECT_EQ(done.error, "open: File name too long");
    EXPECT_EQ(done.found, 1);
}

// The drive is pulled out in the middle of a run: it ends, and nothing is made
// in the empty slot. A folder that was not there before the run is made.
TEST(ArtFetcher, NothingIsMadeWhereADriveWas)
{
    Kept kept("hui-art-pulled");
    kept.on_asking = [&](const std::string &url)
    {
        if (url.ends_with("/B"))
            std::filesystem::rename(kept.dir + "/art", kept.dir + "/pulled out");
    };
    const orion::ArtFetcher::Progress done = kept.run({"A", "B", "C"});
    EXPECT_TRUE(done.over);
    EXPECT_EQ(done.found, 1);
    EXPECT_EQ(done.failed, 1);
    EXPECT_EQ(kept.asked.size(), 2u);
    EXPECT_FALSE(std::filesystem::exists(kept.dir + "/art"));
    EXPECT_TRUE(std::filesystem::exists(kept.dir + "/pulled out/Nintendo - Nintendo DS/A.png"));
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
    // Each system's index, from its server and its repository: none given up.
    EXPECT_EQ(server.asked.size(), 10u);
}

const std::string kDsSystem = "Nintendo - Nintendo DS";

// The files of a repository's folder, as GitHub lists them.
std::string tree_of(const std::vector<std::string> &files)
{
    std::string list;
    for (const std::string &file : files)
        list +=
            std::string(list.empty() ? "" : ",") + R"({"path":")" + file + R"(","mode":"100644"})";
    return "{\"tree\":[" + list + "],\"truncated\":false}";
}

// Everything a run says of its games: found, missing, failed.
std::vector<int> counts(const orion::ArtFetcher &art)
{
    const orion::ArtFetcher::Progress done = art.progress();
    return {done.found, done.missing, done.failed};
}

// libretro's server was up and empty for weeks, every folder a page without
// a file: no cover was found for anybody, and each game was written down as
// one there is none of. The repositories it is filled from have them.
TEST(ArtFetcher, AsksTheRepositoryWhereLibretrosServerIsEmpty)
{
    const std::string dir = ::testing::TempDir() + "hui-art-github";
    std::filesystem::remove_all(dir);
    const std::string gba = "Nintendo - Game Boy Advance";
    FakeServer server;
    server.pages[kDs] = "<html><h1>Index</h1></html>";
    server.pages[library::github_art_list(kDsSystem)] =
        tree_of({"Chrono Trigger (USA).png", "Moon Garden (Japan).png"});
    server.pages[library::github_art_url(kDsSystem, "Chrono Trigger (USA).png")] = kPng;
    server.pages[library::github_art_list(gba)] = tree_of({"Amber Vault (USA).png"});
    server.pages[library::github_art_url(gba, "Amber Vault (USA).png")] = kPng;
    orion::ArtFetcher art(server.get());
    orion::ArtJob amber = job("rom-3", "Amber Vault (USA).gba", dir);
    amber.system = gba;
    ASSERT_TRUE(art.start({job("rom-1", "Chrono Trigger (U).nds", dir),
                           job("rom-2", "Starfall (USA).nds", dir), amber},
                          dir + "/art.txt"));
    art.wait();
    EXPECT_EQ(counts(art), (std::vector<int>{2, 1, 0}));
    EXPECT_EQ(art.take_missing(), std::vector<std::string>{"rom-2"});
    // Seen to be empty once it is not asked about the next system, and each
    // system's list is read once.
    EXPECT_EQ(server.times("thumbnails.libretro.com"), 1);
    EXPECT_EQ(server.times("api.github.com"), 2);
}

// A server that has given one list is believed about the systems it has none
// for: most libraries have a few of those, and GitHub answers only so many
// questions an hour.
TEST(ArtFetcher, BelievesAServerThatHasGivenAList)
{
    const std::string dir = ::testing::TempDir() + "hui-art-believed";
    FakeServer server;
    server.pages[kDs] = R"(<a href="Chrono%20Trigger%20%28USA%29.png">)";
    server.pages[kDs + "Chrono%20Trigger%20%28USA%29.png"] = kPng;
    std::vector<orion::ArtJob> jobs = {job("rom-1", "Chrono Trigger (U).nds", dir)};
    for (const char *system : {"Sega - Saturn", "Nobody - Lantern"})
    {
        jobs.push_back(job("rom-2", "Moon Garden (USA).bin", dir));
        jobs.back().system = system;
    }
    orion::ArtFetcher art(server.get());
    ASSERT_TRUE(art.start(jobs, ""));
    art.wait();
    EXPECT_EQ(counts(art), (std::vector<int>{1, 2, 0}));
    EXPECT_EQ(server.times("github"), 0);
}

// Out of reach, or in the middle of the pictures: the repository serves.
// Both of them out of reach say nothing about a game.
TEST(ArtFetcher, AsksTheRepositoryWhereLibretrosServerDoesNotAnswer)
{
    const std::string dir = ::testing::TempDir() + "hui-art-down";
    const std::string file = "Chrono%20Trigger%20%28USA%29.png";
    const std::vector<orion::ArtJob> chrono = {job("rom-1", "Chrono Trigger (U).nds", dir)};
    FakeServer server;
    server.errors[kDs] = "HTTP 503";
    server.pages[library::github_art_list(kDsSystem)] = tree_of({"Chrono Trigger (USA).png"});
    server.pages[library::github_art_url(kDsSystem, "Chrono Trigger (USA).png")] = kPng;
    orion::ArtFetcher art(server.get());
    ASSERT_TRUE(art.start(chrono, ""));
    art.wait();
    EXPECT_EQ(counts(art), (std::vector<int>{1, 0, 0}));

    server.errors.clear();
    server.pages[kDs] = "<a href=\"" + file + "\">";
    server.errors[kDs + file] = "Timeout was reached";
    ASSERT_TRUE(art.start(chrono, ""));
    art.wait();
    EXPECT_EQ(counts(art), (std::vector<int>{1, 0, 0}));

    server.errors[library::github_art_url(kDsSystem, "Chrono Trigger (USA).png")] = "HTTP 404";
    ASSERT_TRUE(art.start(chrono, ""));
    art.wait();
    EXPECT_EQ(counts(art), (std::vector<int>{0, 0, 1})); // libretro may still have it
    EXPECT_EQ(art.progress().error, "Timeout was reached");

    server.errors[kDs] = "HTTP 503";
    server.errors[library::github_art_list(kDsSystem)] = "HTTP 403"; // asked too often
    ASSERT_TRUE(art.start(chrono, ""));
    art.wait();
    EXPECT_EQ(counts(art), (std::vector<int>{0, 0, 1}));
    EXPECT_EQ(art.progress().error, "HTTP 503");
    EXPECT_TRUE(art.take_missing().empty());
}

// Some files of a repository are links: what is in them is the name of the
// file they stand for, now and then one more link.
TEST(ArtFetcher, FollowsTheLinksOfARepository)
{
    const std::string dir = ::testing::TempDir() + "hui-art-links";
    std::filesystem::remove_all(dir);
    FakeServer server;
    const auto raw = [&](const std::string &file) -> std::string &
    { return server.pages[library::github_art_url(kDsSystem, file)]; };
    server.pages[library::github_art_list(kDsSystem)] =
        tree_of({"Chrono Trigger (USA).png", "Moon Garden (USA).png", "Round (USA).png"});
    raw("Chrono Trigger (USA).png") = "Chrono Trigger (USA) (Rev 1).png";
    raw("Chrono Trigger (USA) (Rev 1).png") = "./Chrono Trigger (World).png";
    raw("Chrono Trigger (World).png") = kPng;
    raw("Moon Garden (USA).png") = "<html>Sign in</html>"; // neither
    raw("Round (USA).png") = "Round (USA).png";
    orion::ArtFetcher art(server.get());
    ASSERT_TRUE(
        art.start({job("rom-1", "Chrono Trigger (U).nds", dir),
                   job("rom-2", "Moon Garden (U).nds", dir), job("rom-3", "Round (U).nds", dir)},
                  ""));
    art.wait();
    EXPECT_EQ(counts(art), (std::vector<int>{1, 1, 1}));
    std::string bytes;
    ASSERT_TRUE(save::read_file(dir + "/art/" + kDsSystem + "/Chrono Trigger (U).png", &bytes));
    EXPECT_EQ(bytes, kPng);
    EXPECT_EQ(server.times("Round%20%28USA%29.png"), 4); // not for ever
}

// The front of a game no name helps to find: from where the full covers come
// from, by the ID in the game itself. The whole sleeve it is cut from is kept
// for the case, not fetched twice.
TEST(ArtFetcher, FindsAFrontByTheGamesId)
{
    const std::string dir = ::testing::TempDir() + "hui-art-by-id";
    std::filesystem::remove_all(dir);
    std::string sleeve; // 32 x 16: back, spine and front
    ASSERT_TRUE(
        save::read_file(std::string(HUI_SOURCE_DIR) + "/tests/fixtures/images/cover.jpg", &sleeve));
    FakeServer server;
    server.pages[library::gametdb_full_covers("wii", "GQBE01")[1]] = sleeve;
    server.pages[library::opl_art_url("SLUS-90210", "COV", "PS2")] = kPng;
    server.pages[library::opl_art_url("SLUS-90211", "COV", "PS1")] = kPng;
    orion::ArtJob bay = job("rom-1", "disc.iso", dir);
    bay.system = "Nintendo - GameCube";
    bay.serial = "GQBE01";
    bay.full_target = dir + "/art/full/Quiet Bay.png";
    orion::ArtJob echo = job("rom-2", "track01.iso", dir);
    echo.system = "Sony - PlayStation 2";
    echo.serial = "SLUS-90210";
    orion::ArtJob atlas = job("rom-3", "track01.bin", dir);
    atlas.system = "Sony - PlayStation";
    atlas.serial = "SLUS-90211";
    orion::ArtJob nobody = echo; // a serial nobody has a picture of
    nobody.id = "rom-4";
    nobody.serial = "SLUS-90212";
    orion::ArtFetcher art(server.get());
    ASSERT_TRUE(art.start({bay, echo, atlas, nobody}, ""));
    art.wait();
    EXPECT_EQ(counts(art), (std::vector<int>{3, 1, 0}));
    EXPECT_EQ(art.progress().full, 1);
    EXPECT_EQ(server.times("coverfull"), 2); // the first region has none
    std::string bytes;
    library::Image front;
    ASSERT_TRUE(save::read_file(bay.target, &bytes));
    ASSERT_TRUE(library::decode_png(bytes, 1024, &front));
    EXPECT_EQ(front.height, 16);
    EXPECT_LT(front.width, 16);
    ASSERT_TRUE(save::read_file(bay.full_target, &bytes));
    EXPECT_EQ(bytes, sleeve);
}

// The art server asks others in its turn. "424": one of them cannot say just
// now, so the game is not written down as one without; "400": it does not
// know the system, and is not asked about its other games.
TEST(ArtFetcher, TellsWhatTheArtServerIsSureOf)
{
    const std::string dir = ::testing::TempDir() + "hui-art-sure";
    std::filesystem::remove_all(dir);
    const std::string host = "https://art.example.org";
    const auto page = [&](const std::string &system, const std::string &name, const char *kind)
    {
        return host + "/v1/cover?system=" + library::url_encode(system) +
               "&name=" + library::url_encode(name) + "&kind=" + kind + "&sure=1";
    };
    const std::string psp = "Sony - PlayStation Portable";
    const auto game = [&](const std::string &id, const std::string &system, const std::string &rom)
    {
        orion::ArtJob made = job(id, rom, dir);
        made.system = system;
        made.target = dir + "/art/" + system + "/" + id + ".png";
        return made;
    };
    FakeServer server;
    server.pages[page(psp, "Quiet Bay.iso", "front")] = testing::small_png();
    server.errors[page(psp, "Moon Garden.iso", "front")] = "HTTP 424";
    server.errors[page("Nobody - Lantern", "One.bin", "front")] = "HTTP 400";
    orion::ArtFetcher art(server.get());
    art.set_art_server(host);
    ASSERT_TRUE(art.start(
        {game("rom-1", psp, "Quiet Bay.iso"), game("rom-2", psp, "Moon Garden.iso"),
         game("rom-3", psp, "Comet Post.iso"), game("rom-4", "Nobody - Lantern", "One.bin"),
         game("rom-5", "Nobody - Lantern", "Two.bin")},
        ""));
    art.wait();
    // Nothing went wrong that a player should be told of.
    EXPECT_EQ(counts(art), (std::vector<int>{1, 4, 0}));
    EXPECT_EQ(art.take_missing(), (std::vector<std::string>{"rom-3", "rom-4", "rom-5"}));
    EXPECT_EQ(server.times(host), 4);

    // A case is put together once: without its spine for now is not the same
    // as without one for good.
    orion::ArtJob bay = game("rom-1", psp, "Quiet Bay.iso");
    bay.full_only = true;
    bay.full_target = dir + "/art/full/Quiet Bay.png";
    bay.front_file = bay.target;
    server.pages[page(psp, "Quiet Bay.iso", "back")] = testing::png_picture(27, 46);
    server.errors[page(psp, "Quiet Bay.iso", "side")] = "HTTP 424";
    std::string bytes;
    ASSERT_TRUE(art.start({bay}, ""));
    art.wait();
    EXPECT_FALSE(save::read_file(bay.full_target, &bytes));
    EXPECT_TRUE(art.take_missing_full().empty());
    server.errors.clear();
    ASSERT_TRUE(art.start({bay}, ""));
    art.wait();
    EXPECT_TRUE(save::read_file(bay.full_target, &bytes));

    // The picture of what is in the case, the same way.
    orion::ArtJob disc = bay;
    disc.full_target.clear();
    disc.medium_target = dir + "/art/disc/Quiet Bay.png";
    server.errors[page(psp, "Quiet Bay.iso", "media")] = "HTTP 424";
    ASSERT_TRUE(art.start({disc}, ""));
    art.wait();
    EXPECT_TRUE(art.take_missing_medium().empty());
    server.errors.clear();
    ASSERT_TRUE(art.start({disc}, ""));
    art.wait();
    EXPECT_EQ(art.take_missing_medium(), std::vector<std::string>{"rom-1"});
    server.pages[page(psp, "Quiet Bay.iso", "media")] = testing::small_png();
    art.take_found();
    ASSERT_TRUE(art.start({disc}, ""));
    art.wait();
    const std::vector<orion::ArtFound> found = art.take_found();
    ASSERT_EQ(found.size(), 1u);
    EXPECT_EQ(found[0].kind, orion::ArtKind::medium);
    EXPECT_EQ(found[0].path, disc.medium_target);
    EXPECT_TRUE(save::read_file(disc.medium_target, &bytes));
}

// A server with an older program knows no pictures of discs, and says so
// with the same "400" as for a system it does not know. It is still asked for
// the covers, and no game is written down as one without a disc.
TEST(ArtFetcher, AnOlderArtServerIsStillAskedForWhatItKnows)
{
    const std::string dir = ::testing::TempDir() + "hui-art-older";
    std::filesystem::remove_all(dir);
    const std::string host = "https://art.example.org";
    const std::string psp = "Sony - PlayStation Portable";
    const auto page = [&](const std::string &name, const char *kind)
    {
        return host + "/v1/cover?system=" + library::url_encode(psp) +
               "&name=" + library::url_encode(name) + "&kind=" + kind + "&sure=1";
    };
    FakeServer server;
    std::vector<orion::ArtJob> games;
    for (const char *name : {"Quiet Bay", "Moon Garden"})
    {
        const std::string file = std::string(name) + ".iso";
        orion::ArtJob game = job(name, file, dir);
        game.system = psp;
        game.target = dir + "/art/" + name + ".png";
        game.medium_target = dir + "/art/disc/" + name + ".png";
        games.push_back(std::move(game));
        server.pages[page(file, "front")] = testing::small_png();
        server.errors[page(file, "media")] = "HTTP 400";
    }
    orion::ArtFetcher art(server.get());
    art.set_art_server(host);
    ASSERT_TRUE(art.start(games, ""));
    art.wait();
    EXPECT_EQ(counts(art), (std::vector<int>{2, 0, 0}));
    EXPECT_EQ(server.times("kind=media"), 1);
    EXPECT_TRUE(art.take_missing_medium().empty());
}

// A key SteamGridDB refuses finds nothing, today or tomorrow: it is offered
// once a run, and the games count as looked for. Trouble of its server's is
// another matter.
TEST(ArtFetcher, OffersARefusedKeyOnce)
{
    const std::string dir = ::testing::TempDir() + "hui-art-key";
    FakeServer server;
    std::string answer;
    int asked = 0;
    const orion::HttpGetWith grid = [&](const std::string &, const std::vector<std::string> &,
                                        std::size_t, std::string *, std::string *error)
    {
        ++asked;
        *error = answer;
        return false;
    };
    orion::ArtFetcher art(server.get());
    art.set_grid_source("k", grid);
    const std::vector<orion::ArtJob> games = {job("rom-1", "Starfall (USA).nds", dir),
                                              job("rom-2", "Comet Post (USA).nds", dir)};
    for (const char *refusal : {"HTTP 401", "HTTP 403"})
    {
        answer = refusal;
        asked = 0;
        ASSERT_TRUE(art.start(games, ""));
        art.wait();
        EXPECT_EQ(asked, 1);
        EXPECT_EQ(counts(art), (std::vector<int>{0, 2, 0})) << refusal;
    }
    answer = "HTTP 500";
    asked = 0;
    ASSERT_TRUE(art.start(games, ""));
    art.wait();
    EXPECT_EQ(asked, 2);
    EXPECT_EQ(counts(art), (std::vector<int>{0, 0, 2}));
}

// Stopped on the way (a RomM game comes first): the games not looked for
// everywhere are none of them found, missing or failed.
TEST(ArtFetcher, SaysNothingOfTheGamesItWasStoppedAt)
{
    const std::string dir = ::testing::TempDir() + "hui-art-stopped";
    orion::ArtFetcher *running = nullptr;
    orion::ArtFetcher art(
        [&](const std::string &, std::size_t, std::string *, std::string *error)
        {
            running->stop();
            *error = "HTTP 404";
            return false;
        });
    running = &art;
    orion::ArtJob back = job("rom-2", "Moon Garden (USA).nds", dir);
    back.full_only = true;
    back.serial = "AQBE";
    back.full_target = dir + "/art/full/Moon Garden.png";
    orion::ArtJob disc = back;
    disc.full_target.clear();
    disc.medium_target = dir + "/art/disc/Moon Garden.png";
    for (const orion::ArtJob &first : {job("rom-1", "Starfall (USA).nds", dir), back, disc})
    {
        ASSERT_TRUE(art.start({first, job("rom-3", "Comet Post (USA).nds", dir)}, ""));
        art.wait();
        EXPECT_EQ(counts(art), (std::vector<int>{0, 0, 0}));
        EXPECT_TRUE(art.take_missing().empty());
        EXPECT_TRUE(art.take_missing_full().empty());
        EXPECT_TRUE(art.take_missing_medium().empty());
        EXPECT_TRUE(art.take_finished());
    }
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
    ASSERT_TRUE(save::write_atomic(nx + "/gametdb-switch.tsv", "# plain names\nmoongarden\tAMG7A\n")
                    .empty());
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
    // libretro was asked about the one GameTDB does not know, and about none
    // it has. Nor was GameTDB's list, which is a few days old at most.
    EXPECT_EQ(server.times("thumbnails.libretro.com"), 1);
    EXPECT_EQ(server.times("Nintendo%20-%20Switch/Named_Boxarts/"), 1);
    EXPECT_EQ(server.times("switchtdb"), 0);
}

// GameTDB's list of Switch games is kept for a month: games are added to it,
// and one that was fetched once and never again knew none of them. One an
// older ORION kept has its names under other keys, and is fetched again too.
// Until there is a newer one, the old one serves.
TEST(ArtFetcher, FetchesGameTdbsListAgainWhenItIsOld)
{
    const std::string nx = ::testing::TempDir() + "hui-art-gametdb-list/art/Nintendo - Switch";
    const std::string list = nx + "/gametdb-switch.tsv";
    const std::string url = "https://www.gametdb.com/switchtdb.zip?LANG=EN";
    ASSERT_TRUE(orion::make_directories(nx));
    const std::string jpeg = std::string("\xff\xd8\xff\xe0", 4) + "cover";
    const std::string fresh =
        zip_of("switchtdb.xml", "<datafile><game name=\"Élan Café (EN,FR)\"><id>AELNA</id></game>\n"
                                "<game name=\"Moon Garden (EN)\"><id>AMG9A</id></game></datafile>");
    // What finds the covers of "Elan Cafe" and "Moon Garden", with this list
    // kept from a while ago, and GameTDB there or not.
    const auto fetched = [&](const std::string &kept, int days, bool there)
    {
        std::vector<std::string> asked;
        for (const char *name : {"Elan Cafe", "Moon Garden"})
            std::remove((nx + "/" + name + ".png").c_str());
        std::remove(list.c_str());
        if (!kept.empty())
        {
            EXPECT_TRUE(save::write_atomic(list, kept).empty());
            std::filesystem::last_write_time(list, std::filesystem::file_time_type::clock::now() -
                                                       std::chrono::hours(24 * days));
        }
        FakeServer server;
        for (const char *id : {"AELNA", "AMG7A", "AMG9A"})
            server.pages["https://art.gametdb.com/switch/coverHQ/US/" + std::string(id) + ".jpg"] =
                jpeg;
        if (there)
            server.pages[url] = fresh;
        orion::ArtFetcher art(server.get());
        std::vector<orion::ArtJob> jobs;
        for (const char *name : {"Elan Cafe", "Moon Garden"})
        {
            orion::ArtJob job;
            job.id = "rom-00000000000" + std::to_string(jobs.size());
            job.system = "Nintendo - Switch";
            job.rom_file = std::string(name) + ".nsp";
            job.name = name;
            job.target = nx + "/" + name + ".png";
            jobs.push_back(job);
        }
        EXPECT_TRUE(art.start(jobs, ""));
        art.wait();
        for (const std::string &page : server.asked)
        {
            const std::size_t id = page.rfind('/') + 1;
            if (page == url)
                asked.emplace_back("the list");
            else if (server.pages.count(page) != 0)
                asked.push_back(page.substr(id, 5));
        }
        return asked;
    };
    using Asked = std::vector<std::string>;
    const std::string mine = "# plain names\nmoongarden\tAMG7A\n";
    EXPECT_EQ(fetched("", 0, true), (Asked{"the list", "AELNA", "AMG9A"}));
    std::string kept;
    ASSERT_TRUE(save::read_file(list, &kept));
    EXPECT_EQ(kept, "# plain names\nelancafe\tAELNA\nmoongarden\tAMG9A\n");
    EXPECT_EQ(fetched(kept, 29, true), (Asked{"AELNA", "AMG9A"}));
    EXPECT_EQ(fetched(mine, 31, true), (Asked{"the list", "AELNA", "AMG9A"}));
    EXPECT_EQ(fetched("moongarden\tAMG7A\n", 1, true), (Asked{"the list", "AELNA", "AMG9A"}));
    // Dated ahead, by a clock that has been put right since.
    EXPECT_EQ(fetched(mine, -400, true), (Asked{"the list", "AELNA", "AMG9A"}));
    // Not to be had: the old list goes on, and stays where it is.
    EXPECT_EQ(fetched(mine, 31, false), (Asked{"the list", "AMG7A"}));
    ASSERT_TRUE(save::read_file(list, &kept));
    EXPECT_EQ(kept, mine);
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
        fulls += found.kind == orion::ArtKind::full ? 1 : 0;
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

    // What the server sends, and the box art a game has.
    const std::string png = testing::small_png();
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
               "&name=" + library::url_encode(name) + "&kind=" + kind + "&sure=1";
    };
    const std::string psp = "Sony - PlayStation Portable";
    FakeServer server;
    server.pages[page(psp, "Quiet Bay (USA).iso", "back")] = testing::png_picture(27, 46);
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
    server.pages[page(psp, "Paper Lanterns (USA).iso", "back")] = testing::png_picture(27, 46);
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

// Saturn games came in a tall case in North America and in a jewel case
// elsewhere: a sleeve is put together for the case its front was printed for,
// or its back would be stretched over the wrong one.
TEST(ArtFetcher, PutsASleeveTogetherForTheCaseOfItsFront)
{
    const std::string dir = ::testing::TempDir() + "hui-art-sleeves";
    std::filesystem::remove_all(dir);
    ASSERT_TRUE(orion::make_directories(dir));
    const std::string host = "https://art.example.org";
    const std::string saturn = "Sega - Saturn";
    FakeServer server;
    const std::string asked = host + "/v1/cover?system=" + library::url_encode(saturn) +
                              "&name=" + library::url_encode("Quiet Bay.chd") + "&kind=";
    server.pages[asked + "side&sure=1"] = testing::small_png();
    float across[2] = {0.0f, 0.0f};
    for (const bool square : {false, true})
    {
        server.pages[asked + "back&sure=1"] =
            square ? testing::png_picture(47, 40) : testing::png_picture(28, 41);
        orion::ArtFetcher art(server.get());
        art.set_art_server(host);
        orion::ArtJob bay;
        bay.id = "rom-00000000002a";
        bay.system = saturn;
        bay.rom_file = "Quiet Bay.chd";
        bay.name = "Quiet Bay";
        bay.full_target = dir + (square ? "/square.png" : "/tall.png");
        bay.full_only = true;
        bay.front_file =
            testing::write_picture(dir + "/front.tga", 300, square ? 300 : 500, 0x3060a0);
        ASSERT_TRUE(art.start({bay}, dir + "/art.txt"));
        art.wait();
        std::string bytes;
        library::Image sleeve;
        ASSERT_TRUE(save::read_file(bay.full_target, &bytes)) << square;
        ASSERT_TRUE(library::decode_png(bytes, 4096, &sleeve)) << square;
        across[square ? 1 : 0] =
            static_cast<float>(sleeve.width) / static_cast<float>(sleeve.height);
    }
    EXPECT_NEAR(across[0], (140.0f * 2.0f + 19.0f) / 208.0f, 0.01f);
    EXPECT_NEAR(across[1], (142.0f * 2.0f + 10.0f) / 125.0f, 0.01f);

    // A console title's is for the PS5's Blu-ray case, whatever its front is.
    for (const char *kind : {"back", "side", "front"})
        server.pages[host + "/v1/cover?system=ps5&name=Moon%20Garden&kind=" + kind + "&sure=1"] =
            testing::small_png();
    orion::ArtFetcher art(server.get());
    art.set_art_server(host);
    orion::ArtJob moon;
    moon.id = "PPSA90108";
    moon.system = "ps5";
    moon.name = "Moon Garden";
    moon.console = true;
    moon.full_only = true;
    moon.full_target = dir + "/console.png";
    ASSERT_TRUE(art.start({moon}, dir + "/art.txt"));
    art.wait();
    std::string bytes;
    library::Image sleeve;
    ASSERT_TRUE(save::read_file(moon.full_target, &bytes));
    ASSERT_TRUE(library::decode_png(bytes, 4096, &sleeve));
    EXPECT_NEAR(static_cast<float>(sleeve.width) / static_cast<float>(sleeve.height),
                (135.0f * 2.0f + 13.0f) / 170.0f, 0.01f);
    std::filesystem::remove_all(dir);
}

// A game's back in another region is another case's: a jewel case's, drawn
// out over the back of America's tall one, was nearly twice as tall as it is
// wide. The game goes without, and is asked for again a month later.
TEST(ArtFetcher, TheBackOfAnotherCaseIsNotUsed)
{
    const std::string dir = ::testing::TempDir() + "hui-art-other-case";
    std::filesystem::remove_all(dir);
    ASSERT_TRUE(orion::make_directories(dir));
    const std::string host = "https://art.example.org";
    const std::string saturn = "Sega - Saturn";
    FakeServer server;
    const std::string asked = host + "/v1/cover?system=" + library::url_encode(saturn) +
                              "&name=" + library::url_encode("Quiet Bay.chd") + "&kind=";
    orion::ArtJob bay = job("rom-1", "Quiet Bay.chd", dir);
    bay.system = saturn;
    bay.full_only = true;
    bay.full_target = dir + "/full.png";
    struct Shape
    {
        int front; // both by 300
        int back;
        bool one_case;
    };
    for (const Shape &shape :
         {Shape{180, 353, false}, Shape{180, 200, true}, Shape{195, 193, true},
          Shape{300, 200, false}, Shape{300, 353, true}, Shape{353, 300, true}})
    {
        SCOPED_TRACE(std::to_string(shape.front) + ", " + std::to_string(shape.back));
        std::filesystem::remove(bay.full_target);
        bay.front_file = testing::write_picture(dir + "/front.tga", shape.front, 300, 0x3060a0);
        server.pages[asked + "back&sure=1"] = testing::png_picture(shape.back / 5, 60);
        orion::ArtFetcher art(server.get());
        art.set_art_server(host);
        ASSERT_TRUE(art.start({bay}, dir + "/art.txt"));
        art.wait();
        EXPECT_EQ(std::filesystem::exists(bay.full_target), shape.one_case);
        EXPECT_EQ(art.take_missing_full().size(), shape.one_case ? 0u : 1u);
    }
    std::filesystem::remove_all(dir);
}

// The art server is asked once the places that cost nothing have said that
// they do not have a picture. One of them that is busy today may have it, and
// is asked again another day: nothing is written down of the game, and
// nothing half as good is kept in the meantime.
TEST(ArtFetcher, WaitsForAFreePlaceThatIsBusy)
{
    const std::string dir = ::testing::TempDir() + "hui-art-busy";
    std::filesystem::remove_all(dir);
    const std::string host = "https://art.example.org";
    const std::string ps2 = "Sony - PlayStation 2";
    FakeServer server;
    for (const char *kind : {"back", "side", "media"})
        server.pages[host + "/v1/cover?system=" + library::url_encode(ps2) +
                     "&name=Quiet%20Bay.iso&kind=" + kind + "&sure=1"] = testing::small_png();
    orion::ArtFetcher art(server.get());
    art.set_art_server(host);
    orion::ArtJob bay = job("rom-1", "Quiet Bay.iso", dir);
    bay.system = ps2;
    bay.serial = "SLUS-90210";
    bay.full_only = true;
    bay.full_target = dir + "/full.png";
    bay.front_file = testing::write_picture(dir + "/front.tga", 270, 380, 0x3060a0);
    const std::string back = library::opl_art_url(bay.serial, "COV2", "PS2");
    const std::string spine = library::opl_art_url(bay.serial, "LAB", "PS2");
    std::string bytes;
    const auto run = [&](const orion::ArtJob &wanted)
    {
        server.asked.clear();
        EXPECT_TRUE(art.start({wanted}, ""));
        art.wait();
        return art.take_missing_full().size() + art.take_missing_medium().size();
    };
    server.errors[back] = "HTTP 503";
    EXPECT_EQ(run(bay), 0u);
    EXPECT_EQ(server.times(host), 0);
    // Its back is there and its spine not for now: a case is put together
    // once, so it waits for that.
    server.errors.clear();
    server.pages[back] = testing::png_picture(27, 38);
    server.errors[spine] = "HTTP 503";
    EXPECT_EQ(run(bay), 0u);
    EXPECT_FALSE(save::read_file(bay.full_target, &bytes));
    // It has no spine: the case is made without.
    server.errors.clear();
    EXPECT_EQ(run(bay), 0u);
    EXPECT_TRUE(save::read_file(bay.full_target, &bytes));
    EXPECT_EQ(server.times(host), 0);

    // GameTDB's picture of a disc, the same way.
    const std::string wiiu = "Nintendo - Wii U";
    orion::ArtJob disc = job("rom-2", "Moon Garden.wua", dir);
    disc.system = wiiu;
    disc.serial = "AMGE01";
    disc.full_only = true;
    disc.medium_target = dir + "/disc.png";
    server.pages[host + "/v1/cover?system=" + library::url_encode(wiiu) +
                 "&name=Moon%20Garden.wua&kind=media&sure=1"] = testing::small_png();
    server.errors[library::gametdb_media("wiiu", disc.serial)[0]] = "HTTP 503";
    EXPECT_EQ(run(disc), 0u);
    EXPECT_EQ(server.times(host), 0);
    EXPECT_FALSE(save::read_file(disc.medium_target, &bytes));
    server.errors.clear();
    EXPECT_EQ(run(disc), 0u);
    EXPECT_EQ(server.times(host), 1);
    EXPECT_TRUE(save::read_file(disc.medium_target, &bytes));

    // One that came and could not be kept is not told of as there.
    art.take_found();
    disc.medium_target = dir + "/front.tga/disc.png"; // a file, not a folder
    EXPECT_EQ(run(disc), 0u);
    EXPECT_EQ(server.times(host), 1);
    EXPECT_TRUE(art.take_found().empty());
    std::filesystem::remove_all(dir);
}

// A cover on the game's own server that the console cannot show stays one:
// the game is looked for elsewhere, and is not asked about for ever.
TEST(ArtFetcher, ACoverOfAnUnknownKindIsNone)
{
    const std::string dir = ::testing::TempDir() + "hui-art-unfit";
    std::filesystem::remove_all(dir);
    FakeServer server;
    orion::ArtFetcher art(server.get());
    art.set_grid_source("",
                        [](const std::string &, const std::vector<std::string> &, std::size_t,
                           std::string *body, std::string *)
                        {
                            *body = "RIFF    WEBP";
                            return true;
                        });
    orion::ArtJob bay = job("rom-1", "Quiet Bay (USA).nds", dir);
    bay.first_url = "http://nas:3000/c/1.webp";
    ASSERT_TRUE(art.start({bay}, ""));
    art.wait();
    EXPECT_EQ(counts(art), (std::vector<int>{0, 1, 0}));
    EXPECT_EQ(art.take_missing(), std::vector<std::string>{"rom-1"});
}

// SteamGridDB is the last to be asked: its covers are the players' own, and
// it costs a key. The art server's are scans of the game's.
TEST(ArtFetcher, AsksTheArtServerBeforeSteamGridDb)
{
    const std::string dir = ::testing::TempDir() + "hui-art-last";
    std::filesystem::remove_all(dir);
    FakeServer server;
    server.pages["https://art.example.org/v1/cover?system=" + library::url_encode(kDsSystem) +
                 "&name=Quiet%20Bay%20%28USA%29.nds&kind=front&sure=1"] = testing::small_png();
    int asked = 0;
    orion::ArtFetcher art(server.get());
    art.set_art_server("https://art.example.org");
    art.set_grid_source("k",
                        [&asked](const std::string &, const std::vector<std::string> &, std::size_t,
                                 std::string *, std::string *error)
                        {
                            ++asked;
                            *error = "HTTP 500";
                            return false;
                        });
    ASSERT_TRUE(art.start({job("rom-1", "Quiet Bay (USA).nds", dir)}, ""));
    art.wait();
    EXPECT_EQ(counts(art), (std::vector<int>{1, 0, 0}));
    EXPECT_EQ(asked, 0);
}

// A Switch game is found at GameTDB by its name, through a list. While that
// cannot be had, a name that is in no list is not known to have no cover.
TEST(ArtFetcher, AGameIsNotGivenUpWithoutTheList)
{
    const std::string dir = ::testing::TempDir() + "hui-art-no-list";
    std::filesystem::remove_all(dir);
    FakeServer server;
    server.errors["https://www.gametdb.com/switchtdb.zip?LANG=EN"] = "HTTP 503";
    orion::ArtFetcher art(server.get());
    orion::ArtJob moon = job("rom-1", "Moon Garden.nsp", dir);
    moon.system = "Nintendo - Switch";
    moon.name = "Moon Garden";
    ASSERT_TRUE(art.start({moon}, ""));
    art.wait();
    EXPECT_EQ(counts(art), (std::vector<int>{0, 0, 1}));
    EXPECT_TRUE(art.take_missing().empty());
}

// libretro goes by the name of a game's file: it is not asked about one that
// has none.
TEST(ArtFetcher, AsksLibretroByTheNameOfAFile)
{
    const std::string dir = ::testing::TempDir() + "hui-art-no-file";
    std::filesystem::remove_all(dir);
    FakeServer server;
    orion::ArtFetcher art(server.get());
    orion::ArtJob bay = job("rom-1", "Quiet Bay (USA).nds", dir);
    bay.name = "Quiet Bay";
    bay.rom_file.clear();
    ASSERT_TRUE(art.start({bay}, ""));
    art.wait();
    EXPECT_EQ(counts(art), (std::vector<int>{0, 1, 0}));
    EXPECT_TRUE(server.asked.empty());
}

// An arcade game's file has a short name, which is in no list. The name the
// library shows, RetroArch's for it, is looked for then: at libretro, and at
// the art server, whose other pictures of the game are asked for by the name
// it had the first by.
TEST(ArtFetcher, LooksForTheNameShownWhereTheFilesFindsNothing)
{
    const std::string dir = ::testing::TempDir() + "hui-art-shown";
    std::filesystem::remove_all(dir);
    const std::string arcade = "FBNeo - Arcade Games";
    const std::string folder =
        "https://thumbnails.libretro.com/" + library::url_encode(arcade) + "/Named_Boxarts/";
    const std::string host = "https://art.example.org";
    const auto page = [&](const std::string &name, const char *kind)
    {
        return host + "/v1/cover?system=" + library::url_encode(arcade) +
               "&name=" + library::url_encode(name) + "&kind=" + kind + "&sure=1";
    };
    const auto game = [&](const std::string &file, const std::string &name)
    {
        orion::ArtJob out = job(file, file, dir);
        out.system = arcade;
        out.name = name;
        out.target = dir + "/art/" + arcade + "/" + file + ".png";
        return out;
    };
    FakeServer server;
    const std::string night = "Quiet Bay - The Long Night.png";
    server.pages[folder] = "<a href=\"" + library::url_encode(night) + "\">x</a>";
    server.pages[folder + library::url_encode(night)] = kPng;
    orion::ArtFetcher art(server.get());
    art.set_art_server(host);
    ASSERT_TRUE(art.start({game("qbay.zip", "Quiet Bay - The Long Night")}, ""));
    art.wait();
    EXPECT_EQ(counts(art), (std::vector<int>{1, 0, 0}));
    EXPECT_EQ(server.times(host), 0);

    orion::ArtJob moon = game("moong.zip", "Moon Garden");
    moon.front_file = moon.target;
    moon.full_target = dir + "/art/full/moong.png";
    moon.medium_target = dir + "/art/disc/moong.png";
    for (const char *kind : {"front", "back", "side", "media"})
        server.pages[page("Moon Garden", kind)] = testing::small_png();
    art.take_found();
    ASSERT_TRUE(art.start({moon}, ""));
    art.wait();
    EXPECT_EQ(art.take_found().size(), 3u);
    EXPECT_EQ(server.times("moong.zip"), 1);
    EXPECT_EQ(server.times("Moon%20Garden"), 4); // its front is at hand for the sleeve

    // The same name with a tag is no other one, and no name is none.
    ASSERT_TRUE(
        art.start({game("Comet Post (USA).zip", "Comet Post"), game("nobody.zip", "")}, ""));
    art.wait();
    EXPECT_EQ(art.take_missing().size(), 2u);
    EXPECT_EQ(server.times("Comet%20Post"), 1);
    EXPECT_EQ(server.times("nobody"), 1);

    // It cannot say just now by the one, and has nothing by the other: asked
    // again another day. Where it has by the other, that is taken.
    server.errors[page("tidal.zip", "front")] = "HTTP 424";
    ASSERT_TRUE(art.start({game("tidal.zip", "Tidal Echo")}, ""));
    art.wait();
    EXPECT_TRUE(art.take_missing().empty());
    server.pages[page("Tidal Echo", "front")] = testing::small_png();
    ASSERT_TRUE(art.start({game("tidal.zip", "Tidal Echo")}, ""));
    art.wait();
    EXPECT_EQ(counts(art), (std::vector<int>{1, 0, 0}));
    // One that does not answer at all is not asked by the other name too.
    server.errors[page("ember.zip", "front")] = "HTTP 503";
    ASSERT_TRUE(art.start({game("ember.zip", "Ember Run")}, ""));
    art.wait();
    EXPECT_TRUE(art.take_missing().empty());
    EXPECT_EQ(server.times("Ember%20Run"), 0);
}

// GameTDB's pictures of GameCube and Wii discs are 160 pixels across: there
// the art server is asked first, and theirs taken where it has none or knows
// no such pictures, not while it is only busy. Everywhere else GameTDB goes
// first, which costs nothing.
TEST(ArtFetcher, AsksTheArtServerFirstWhereGameTdbsDiscsAreSmall)
{
    const std::string dir = ::testing::TempDir() + "hui-art-small-disc";
    std::filesystem::remove_all(dir);
    const std::string host = "https://art.example.org";
    const std::string small = std::string("\xff\xd8\xff\xe0", 4) + "small disc";
    const auto game = [&](const char *name, const char *system, const char *serial)
    {
        orion::ArtJob out = job(name, std::string(name) + ".rvz", dir);
        out.system = system;
        out.serial = serial;
        out.full_only = true;
        out.medium_target = dir + "/art/disc/" + name + ".png";
        return out;
    };
    const auto page = [&](const char *system, const char *name)
    {
        return host + "/v1/cover?system=" + library::url_encode(system) +
               "&name=" + library::url_encode(name) + "&kind=media&sure=1";
    };
    const char *const wii = "Nintendo - Wii";
    const char *const cube = "Nintendo - GameCube";
    FakeServer server;
    for (const char *id : {"RQBE01", "RMGE01", "GTEE01", "RCPE01"})
        server.pages["https://art.gametdb.com/wii/disc/US/" + std::string(id) + ".png"] = small;
    server.pages["https://art.gametdb.com/wiiu/discM/US/AQBE01.png"] = small;
    server.pages[page(wii, "Quiet Bay.rvz")] = testing::small_png();
    server.errors[page(cube, "Tidal Echo.rvz")] = "HTTP 400";
    server.errors[page(wii, "Comet Post.rvz")] = "HTTP 503";
    orion::ArtFetcher art(server.get());
    art.set_art_server(host);
    ASSERT_TRUE(art.start({game("Quiet Bay", wii, "RQBE01"), game("Moon Garden", wii, "RMGE01"),
                           game("Tidal Echo", cube, "GTEE01"), game("Comet Post", wii, "RCPE01"),
                           game("Lantern Row", wii, "RLRE01"),
                           game("Ember Run", cube, "GERE01"), // which neither has, for now
                           game("Harbor", "Nintendo - Wii U", "AQBE01")},
                          ""));
    art.wait();
    const auto disc = [&](const char *name)
    {
        std::string bytes;
        save::read_file(dir + "/art/disc/" + name + ".png", &bytes);
        return bytes;
    };
    EXPECT_EQ(disc("Quiet Bay"), testing::small_png());
    EXPECT_EQ(server.times("RQBE01"), 0);
    EXPECT_EQ(disc("Moon Garden"), small);
    EXPECT_EQ(disc("Tidal Echo"), small);
    EXPECT_EQ(disc("Comet Post"), "");
    EXPECT_EQ(art.take_missing_medium(), std::vector<std::string>{"Lantern Row"});
    EXPECT_EQ(disc("Harbor"), small);
    EXPECT_EQ(server.times("Harbor"), 0);
}

// For a game sold in a shop's card some catalogues have that card as the
// picture of its disc. It is not taken for one: the next source is asked, and
// without another the disc is drawn. A cartridge's has any shape.
TEST(ArtFetcher, TakesNoCardForADisc)
{
    const std::string dir = ::testing::TempDir() + "hui-art-card";
    std::filesystem::remove_all(dir);
    const std::string host = "https://art.example.org";
    const std::string card = testing::png_picture(35, 50);
    const std::string disc = std::string("\xff\xd8\xff\xe0", 4) + "disc";
    FakeServer server;
    std::vector<orion::ArtJob> jobs;
    const auto add = [&](const char *name, const char *system, bool console, const char *serial)
    {
        orion::ArtJob game = job(name, std::string(name) + ".iso", dir);
        game.system = system;
        game.console = console;
        game.serial = serial;
        game.full_only = true;
        game.medium_target = dir + "/" + name + ".png";
        jobs.push_back(game);
        for (const char *ending : {".iso", ""})
            server.pages[host + "/v1/cover?system=" + library::url_encode(system) + "&name=" +
                         library::url_encode(std::string(name) + ending) + "&kind=media&sure=1"] =
                card;
    };
    add("Quiet Bay", "Sony - PlayStation", false, "");
    add("Moon Garden", "ps5", true, "");
    add("Comet Post", "Nintendo - Wii", false, "RCPE01");
    add("Fen", "Sony - PlayStation Vita", false, "");
    server.pages["https://art.gametdb.com/wii/disc/US/RCPE01.png"] = disc;
    orion::ArtFetcher art(server.get());
    art.set_art_server(host);
    ASSERT_TRUE(art.start(jobs, dir + "/art.txt"));
    art.wait();
    const auto kept = [&](const char *name)
    {
        std::string bytes;
        save::read_file(dir + "/" + name + ".png", &bytes);
        return bytes;
    };
    EXPECT_EQ(kept("Quiet Bay"), "");
    EXPECT_EQ(kept("Moon Garden"), "");
    EXPECT_EQ(kept("Comet Post"), disc);
    EXPECT_EQ(kept("Fen"), card);
    EXPECT_EQ(art.take_missing_medium(), (std::vector<std::string>{"Quiet Bay", "Moon Garden"}));
}

// The picture of a disc or a cartridge, for the opened case: GameTDB's by the
// game's ID, the larger size where its folder has one, with the box art or
// alone, and remembered when it has none.
TEST(ArtFetcher, DownloadsPicturesOfDiscsAndCartridges)
{
    EXPECT_EQ(library::gametdb_medium_platform("Nintendo - GameCube"), "wii");
    EXPECT_EQ(library::gametdb_medium_platform("Nintendo - Wii U"), "wiiu");
    EXPECT_EQ(library::gametdb_medium_platform("Nintendo - Nintendo DS"), "ds");
    EXPECT_EQ(library::gametdb_medium_platform("Sega - Saturn"), "");
    EXPECT_EQ(library::gametdb_media("wii", "GQBP01")[0],
              "https://art.gametdb.com/wii/disc/EN/GQBP01.png");
    EXPECT_EQ(library::gametdb_media("wiiu", "AQBE01")[0],
              "https://art.gametdb.com/wiiu/discM/US/AQBE01.png");
    EXPECT_EQ(library::gametdb_media("ds", "AQBE")[0],
              "https://art.gametdb.com/ds/cart/US/AQBE.png");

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
    bay.medium_target = discs + "/Quiet Bay.png";
    orion::ArtJob moon = bay; // its box art is there: only the disc
    moon.id = "rom-00000000002c";
    moon.serial = "AMGE01";
    moon.medium_target = discs + "/Moon Garden.png";
    moon.full_only = true;
    orion::ArtJob none = moon;
    none.id = "rom-00000000002d";
    none.serial = "ANONE1";
    none.medium_target = discs + "/Nothing.png";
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
    EXPECT_EQ(art.take_missing_medium(), std::vector<std::string>{"rom-00000000002d"});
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
