// ORION Media Center - Tests: the RomM client, against a fake server.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/romm.hpp"

#include "core/save_file.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace hui
{
namespace
{

TEST(Romm, MakesABaseAddressOfWhatWasTyped)
{
    EXPECT_EQ(orion::romm_base("192.168.1.20:3000"), "http://192.168.1.20:3000");
    EXPECT_EQ(orion::romm_base(" http://nas:3000/ "), "http://nas:3000");
    EXPECT_EQ(orion::romm_base("https://romm.example.com/api"), "https://romm.example.com");
    EXPECT_EQ(orion::romm_base("romm.example.com"), "https://romm.example.com");
    EXPECT_EQ(orion::romm_base(""), "");
    EXPECT_EQ(orion::romm_base("not an address"), "");
}

// A save whose file is gone from the server is still listed there, and ends in
// HTTP 404; one that is empty would take the place of the player's own. A state
// says which core made it, where the server knows.
TEST(Romm, ListsTheSavesItCanGive)
{
    std::vector<orion::RommSave> saves;
    ASSERT_TRUE(orion::parse_romm_saves(
        R"([{"id": 1, "rom_id": 9, "file_name": "a.srm", "emulator": "mgba"},
            {"id": 2, "rom_id": 9, "file_name": "b.srm", "missing_from_fs": true},
            {"id": 5, "rom_id": 9, "file_name": "e.srm", "file_size_bytes": 0},
            {"id": 3, "rom_id": 9, "file_name": "c.srm", "missing_from_fs": false,
             "emulator": null, "core": null},
            {"id": 4, "rom_id": 9, "file_name": "d.state", "emulator": "RetroArch",
             "core": "mednafen_psx_hw"}])",
        false, &saves));
    ASSERT_EQ(saves.size(), 3u);
    EXPECT_EQ(saves[0].emulator, "mgba");
    EXPECT_EQ(saves[1].id, 3);
    EXPECT_EQ(saves[1].emulator, "");
    EXPECT_EQ(saves[2].emulator, "mednafen_psx_hw");
}

TEST(Romm, BuildsItsAddresses)
{
    const std::string base = "http://nas:3000";
    EXPECT_EQ(orion::romm_platforms_url(base), "http://nas:3000/api/platforms");
    const std::string page = orion::romm_games_url(base, 7, 200, 200);
    EXPECT_EQ(
        page.rfind("http://nas:3000/api/roms?platform_ids=7&platform_id=7&limit=200&offset=200", 0),
        0u);
    orion::RommGame game;
    game.id = 12;
    game.fs_name = "Moon Garden (USA).gba";
    EXPECT_EQ(orion::romm_content_url(base, game),
              "http://nas:3000/api/roms/12/content/Moon%20Garden%20%28USA%29.gba");
    game.multi = true;
    game.fs_name = "Quiet Bay";
    EXPECT_EQ(orion::romm_content_url(base, game),
              "http://nas:3000/api/roms/12/content/Quiet%20Bay.zip");
    EXPECT_EQ(orion::romm_game_path("/data/orion/romm/games", game),
              "/data/orion/romm/games//Quiet Bay.m3u"); // no system folder known here
    game.cover = "/assets/romm/resources/roms/1/12/cover/big.png?ts=1";
    EXPECT_EQ(orion::romm_cover_url(base, game),
              "http://nas:3000/assets/romm/resources/roms/1/12/cover/big.png?ts=1");
    // RomM's own paths carry a time with a space in it: escaped.
    game.cover = "/assets/romm/resources/roms/2/7710/cover/big.png?ts=2026-10-05 03:42:40";
    EXPECT_EQ(
        orion::romm_cover_url(base, game),
        "http://nas:3000/assets/romm/resources/roms/2/7710/cover/big.png?ts=2026-10-05%2003:42:40");
    EXPECT_EQ(orion::escaped_url("a b%20c\"d\xc3\xa9"), "a%20b%20c%22d%C3%A9");
    game.cover = "https://images.example/cover.jpg";
    EXPECT_EQ(orion::romm_cover_url(base, game), "https://images.example/cover.jpg");
    EXPECT_EQ(orion::romm_headers("abc"), (std::vector<std::string>{"Authorization: Bearer abc"}));
    EXPECT_TRUE(orion::romm_headers("").empty());
}

const char *kPlatforms = R"([
    {"id": 1, "slug": "gba", "fs_slug": "gba", "name": "Game Boy Advance",
     "display_name": "Game Boy Advance", "rom_count": 3},
    {"id": 2, "slug": "psx", "fs_slug": "psx", "name": "PlayStation", "rom_count": 0},
    {"id": 0, "slug": "broken"}
])";

TEST(Romm, ReadsSystemsGamesAndPairing)
{
    std::vector<orion::RommPlatform> platforms;
    ASSERT_TRUE(orion::parse_romm_platforms(kPlatforms, &platforms));
    ASSERT_EQ(platforms.size(), 2u);
    EXPECT_EQ(platforms[0].fs_slug, "gba");
    EXPECT_EQ(platforms[0].rom_count, 3);
    EXPECT_FALSE(orion::parse_romm_platforms("not json", &platforms));

    std::vector<orion::RommGame> games;
    long long total = 0;
    int listed = 0;
    ASSERT_TRUE(orion::parse_romm_games(
        R"({"items": [
            {"id": 10, "platform_id": 1, "name": "Moon Garden", "fs_name": "Moon Garden (USA).gba",
             "fs_size_bytes": 4194304, "path_cover_large": "/assets/romm/resources/a.png",
             "has_multiple_files": false},
            {"id": 11, "platform_id": 1, "name": null, "fs_name": "Comet Post.gba",
             "fs_name_no_ext": "Comet Post"},
            {"id": 12, "platform_id": 1, "name": "Escape", "fs_name": "../../etc"},
            {"id": 13, "platform_id": 9, "name": "No System", "fs_name": "x.bin"}
        ], "total": 3})",
        platforms, &games, &total, &listed));
    EXPECT_EQ(total, 3);
    EXPECT_EQ(listed, 4); // what the page held, the two left out included
    // The token goes to the server itself and nowhere else.
    EXPECT_EQ(
        orion::romm_headers_for("http://nas:8080", "t", "http://nas:8080/assets/a.png").size(), 1u);
    EXPECT_TRUE(
        orion::romm_headers_for("http://nas:8080", "t", "https://covers.example/a.png").empty());
    EXPECT_TRUE(
        orion::romm_headers_for("http://nas:8080", "t", "http://nas:8080.evil/a.png").empty());
    EXPECT_TRUE(orion::romm_headers_for("", "t", "/a.png").empty());
    ASSERT_EQ(games.size(), 2u); // a file name with a slash, and a game of no known system, go
    EXPECT_EQ(games[0].fs_slug, "gba");
    EXPECT_EQ(games[0].size, 4194304u);
    EXPECT_EQ(games[0].cover, "/assets/romm/resources/a.png");
    EXPECT_EQ(games[1].name, "Comet Post"); // unidentified: its file's name

    EXPECT_EQ(orion::parse_romm_pairing(R"({"id": 3, "raw_token": "rmm_abc123"})"), "rmm_abc123");
    EXPECT_EQ(orion::parse_romm_pairing(R"({"detail": "Invalid code"})"), "");

    // Known by a name that cannot be read here: its file's, too.
    std::vector<orion::RommGame> far;
    ASSERT_TRUE(orion::parse_romm_games(
        R"json({"items": [
            {"id": 20, "platform_id": 1, "name": "星の庭", "fs_name": "Star Garden (Japan).gba",
             "fs_name_no_ext": "Star Garden (Japan)"},
            {"id": 21, "platform_id": 1, "name": "星の庭", "fs_name": "庭.gba"}
        ], "total": 2})json",
        platforms, &far, &total, &listed));
    ASSERT_EQ(far.size(), 2u);
    EXPECT_EQ(far[0].name, "Star Garden (Japan)");
    EXPECT_EQ(far[1].name, "星の庭");

    // The catalogue keeps them as they were.
    const std::vector<orion::RommGame> back =
        orion::read_romm_catalogue(orion::romm_catalogue_text(games) + "junk line\n");
    ASSERT_EQ(back.size(), 2u);
    EXPECT_EQ(back[0].id, 10);
    EXPECT_EQ(back[0].name, "Moon Garden");
    EXPECT_EQ(back[0].fs_name, "Moon Garden (USA).gba");
    EXPECT_EQ(back[0].fs_slug, "gba");
    EXPECT_EQ(back[0].size, 4194304u);
    EXPECT_EQ(back[0].cover, "/assets/romm/resources/a.png");
    EXPECT_EQ(back[1].cover, "");
}

// A game that is a folder on the server comes as its files, whatever is in the
// folder. Each version of RomM says it in its own words.
TEST(Romm, TellsAGameThatIsAFolder)
{
    std::vector<orion::RommPlatform> platforms;
    ASSERT_TRUE(orion::parse_romm_platforms(kPlatforms, &platforms));
    // As the server words a game called "Vale", or "Vale.gba".
    const auto folder = [&platforms](const std::string &words, const char *name = "Vale")
    {
        std::vector<orion::RommGame> games;
        long long total = 0;
        int listed = 0;
        EXPECT_TRUE(orion::parse_romm_games(
            R"({"items": [{"id": 10, "platform_id": 1, "name": "Vale", "fs_name": ")" +
                std::string(name) + "\"" + (words.empty() ? "" : ", ") + words +
                R"(}], "total": 1})",
            platforms, &games, &total, &listed));
        return games.size() == 1 && games[0].multi;
    };
    const char *const kOne = R"("has_simple_single_file": true, "has_nested_single_file": false,
                                "has_multiple_files": false, "fs_extension": "gba")";
    const char *const kNested = R"("has_simple_single_file": false, "has_nested_single_file": true,
                                   "has_multiple_files": false, "fs_extension": "")";
    const char *const kSeveral = R"("has_simple_single_file": false,
                                    "has_nested_single_file": false, "has_multiple_files": true)";
    const char *const kDeeper = R"("has_simple_single_file": false,
                                   "has_nested_single_file": false, "has_multiple_files": false)";
    EXPECT_FALSE(folder("", "Vale.gba"));
    EXPECT_FALSE(folder("")); // a file without an ending, for all that is said
    EXPECT_TRUE(folder(R"("multi": true)"));
    EXPECT_FALSE(folder(R"("multi": false)", "Vale.gba"));
    EXPECT_FALSE(folder(kOne, "Vale.gba"));
    EXPECT_TRUE(folder(kNested));
    EXPECT_TRUE(folder(kSeveral));
    EXPECT_TRUE(folder(kDeeper)); // folders in the folder, and no file
    EXPECT_TRUE(folder(kDeeper + std::string(R"(, "fs_extension": "")"), "Vale v1.2"));
    EXPECT_FALSE(folder(kDeeper + std::string(R"(, "fs_extension": "gba")"), "Vale.gba"));
}

// RomM also lists what it only knows of: a game on a shelf at home, one from a
// store's library, one whose file is gone. They were games here that ended in
// "HTTP 404".
TEST(Romm, LeavesOutGamesWithoutAFile)
{
    std::vector<orion::RommPlatform> platforms;
    ASSERT_TRUE(orion::parse_romm_platforms(kPlatforms, &platforms));
    const char *const kWords[] = {
        R"("has_file_on_disk": true, "missing_from_fs": false, "is_physical": false)",
        R"("has_file_on_disk": false)", R"("missing_from_fs": true)", R"("is_physical": true)",
        R"("is_metadata_only": true)"};
    std::string items;
    for (const char *words : kWords)
        items +=
            (items.empty() ? "" : ", ") +
            std::string(R"({"id": 10, "platform_id": 1, "name": "Vale", "fs_name": "Vale.gba", )") +
            words + "}";
    std::vector<orion::RommGame> games;
    long long total = 0;
    int listed = 0;
    ASSERT_TRUE(orion::parse_romm_games("{\"items\": [" + items + "], \"total\": 5}", platforms,
                                        &games, &total, &listed));
    EXPECT_EQ(games.size(), 1u);
    EXPECT_EQ(listed, 5); // or the page would look like the last one
}

// "Vale.m3u" beside the folder "Vale" there is that folder's list of discs: the
// folder is the game, and the list would have been a second one like it.
TEST(Romm, AFoldersListIsNoGameOfItsOwn)
{
    std::vector<orion::RommGame> games(4);
    const char *const kNames[] = {"Vale", "Vale.m3u", "Moor.m3u", "Vale.m3u"};
    for (std::size_t i = 0; i < games.size(); ++i)
    {
        games[i].id = static_cast<long long>(i) + 1;
        games[i].fs_slug = i < 3 ? "psx" : "saturn";
        games[i].name = kNames[i];
        games[i].fs_name = kNames[i];
    }
    games[0].multi = true;
    std::string ids;
    for (const orion::RommGame &game :
         orion::read_romm_catalogue(orion::romm_catalogue_text(games)))
        ids += std::to_string(game.id) + (game.multi ? " a folder, " : ", ");
    EXPECT_EQ(ids, "1 a folder, 3, 4, ");
}

// Where such a game is: ORION's list of its files, unless an older ORION has
// it here as the server's archive, or as the one file of the folder.
TEST(Romm, KeepsAnOlderCopyOfAFolder)
{
    namespace fs = std::filesystem;
    const fs::path state = fs::temp_directory_path() / "orion-romm-place";
    const fs::path folder = state / "romm/games";
    fs::remove_all(state);
    fs::create_directories(folder / "psx");
    orion::RommGame game;
    game.id = 51;
    game.fs_slug = "psx";
    game.fs_name = "Vale";
    game.name = "Vale";
    game.multi = true;
    const auto place = [&]()
    {
        orion::FilesHere files;
        const std::string path = orion::romm_game_place(folder.string(), game, &files);
        EXPECT_EQ(path.rfind((folder / "psx/").string(), 0), 0u) << path;
        // The library's list of the server's games says the same.
        const auto listed = orion::romm_remote_games({game}, "http://nas:8080", state.string());
        EXPECT_EQ(listed.size(), 1u);
        EXPECT_EQ(listed.empty() ? "" : listed[0].path, path);
        return path.substr((folder / "psx/").string().size());
    };
    EXPECT_EQ(place(), "Vale.m3u");
    // Its files, on their way in or left by a list that was deleted.
    fs::create_directories(folder / "psx/Vale");
    EXPECT_EQ(place(), "Vale.m3u");
    ASSERT_EQ(save::write_atomic((folder / "psx/Vale.zip").string(), "a game"), "");
    EXPECT_EQ(place(), "Vale.zip");
    ASSERT_EQ(save::write_atomic((folder / "psx/Vale.m3u").string(), "a list"), "");
    EXPECT_EQ(place(), "Vale.m3u");
    fs::remove_all(folder / "psx");
    fs::create_directories(folder / "psx");
    ASSERT_EQ(save::write_atomic((folder / "psx/Vale").string(), "a game"), "");
    EXPECT_EQ(place(), "Vale");
    game.multi = false;
    game.fs_name = "Vale.gba";
    EXPECT_EQ(place(), "Vale.gba");

    // Which of the library's titles are such an older copy.
    library::Title title;
    title.path = (folder / "psx/Vale").string();
    title.remote = "http://nas:8080/api/roms/51/content/Vale.zip";
    EXPECT_TRUE(orion::is_older_copy(title));
    title.path += ".m3u";
    EXPECT_FALSE(orion::is_older_copy(title));
    title.path = (folder / "psx/Vale (USA).zip").string();
    title.remote = "http://nas:8080/api/roms/51/content/Vale%20%28USA%29.zip";
    EXPECT_FALSE(orion::is_older_copy(title)); // a game that is an archive there
    title.remote = "smb://s1/psx/Moor.zip";
    title.path = (folder / "psx/Vale").string();
    EXPECT_FALSE(orion::is_older_copy(title));

    EXPECT_TRUE(orion::is_romm_copy(state.string(), (folder / "psx/Vale.m3u").string()));
    EXPECT_FALSE(orion::is_romm_copy(state.string(), (state / "shares/s1/psx/Vale.m3u").string()));
    EXPECT_FALSE(orion::is_romm_copy("", "/romm/games/psx/Vale.m3u"));
    fs::remove_all(state);
}

TEST(Romm, PairsWithACode)
{
    std::string asked;
    std::string sent;
    const orion::HttpPost post = [&](const std::string &url, const std::vector<std::string> &,
                                     const std::string &body, std::size_t, std::string *answer,
                                     std::string *)
    {
        asked = url;
        sent = body;
        *answer = R"({"raw_token": "rmm_token"})";
        return true;
    };
    std::string token;
    EXPECT_EQ(orion::romm_pair(post, "http://nas:3000", " AB12CD ", &token), "");
    EXPECT_EQ(token, "rmm_token");
    EXPECT_EQ(asked, "http://nas:3000/api/client-tokens/exchange");
    EXPECT_EQ(sent, R"({"code": "AB12CD"})");
    EXPECT_EQ(orion::romm_pair(post, "http://nas:3000", "bad\"code", &token), "no pairing code");
    EXPECT_EQ(orion::romm_pair(post, "", "AB12CD", &token), "no RomM address");
}

// The whole catalogue, a page at a time, then the player's saves and
// states (no covers: the box art downloader asks for those a game needs).
TEST(Romm, SyncsTheCatalogueAndItsCovers)
{
    const std::string dir = ::testing::TempDir() + "orion-romm-sync";
    ASSERT_TRUE(save::ensure_directory(dir));
    std::remove((dir + "/romm-games.tsv").c_str());
    std::remove((dir + "/romm/covers/10.png").c_str());
    std::map<std::string, std::string> pages;
    pages["http://nas:3000/api/platforms"] = kPlatforms;
    pages[orion::romm_games_url("http://nas:3000", 1, 0, 50)] =
        R"({"items": [{"id": 10, "platform_id": 1, "name": "Moon Garden", "fs_name": "a.gba",
                       "path_cover_large": "/c/10.png"},
                      {"id": 11, "platform_id": 1, "name": "Comet Post", "fs_name": "b.gba"}],
            "total": 2})";
    pages["http://nas:3000/api/saves"] =
        R"([{"id": 5, "rom_id": 10, "file_name": "Moon Garden.srm", "emulator": "mgba",
             "file_size_bytes": 131072, "updated_at": "2026-10-12T13:44:10+00:00"}])";
    pages["http://nas:3000/api/states"] =
        R"([{"id": 6, "rom_id": 10, "file_name": "Moon Garden.state1", "emulator": "mgba",
             "slot": "1", "file_size_bytes": 2048}])";
    std::remove((dir + "/romm-saves.tsv").c_str());
    std::vector<std::string> asked;
    std::vector<std::string> keys;
    const orion::HttpGetWith get = [&](const std::string &url,
                                       const std::vector<std::string> &headers, std::size_t,
                                       std::string *body, std::string *error)
    {
        asked.push_back(url);
        keys = headers;
        const auto page = pages.find(url);
        if (page == pages.end())
        {
            *error = "HTTP 404";
            return false;
        }
        *body = page->second;
        return true;
    };
    orion::RommSync sync(get);
    ASSERT_TRUE(sync.start("http://nas:3000", "rmm_token", dir));
    sync.wait();
    EXPECT_TRUE(sync.take_finished());
    const orion::RommSync::Progress done = sync.progress();
    EXPECT_EQ(done.error, "");
    EXPECT_EQ(done.platforms, 2);
    EXPECT_EQ(done.total, 3); // the systems' counts: the progress bar's whole
    EXPECT_EQ(done.games, 2);
    EXPECT_EQ(done.saves, 2);
    EXPECT_TRUE(done.listed);
    EXPECT_EQ(done.saves_error, "");
    EXPECT_EQ(orion::romm_result_text(done), "Last sync: 2 games on 2 systems, 2 saves");
    EXPECT_EQ(orion::romm_failure_note(done), "");
    // The systems, one page (the empty system is not asked), the saves and
    // the states.
    EXPECT_EQ(asked.size(), 4u);
    EXPECT_EQ(keys, (std::vector<std::string>{"Authorization: Bearer rmm_token"}));
    std::string text;
    ASSERT_TRUE(save::read_file(dir + "/romm-games.tsv", &text));
    EXPECT_EQ(orion::read_romm_catalogue(text).size(), 2u);
    std::string saves_text;
    ASSERT_TRUE(save::read_file(dir + "/romm-saves.tsv", &saves_text));
    const std::vector<orion::RommSave> saves = orion::read_romm_saves(saves_text);
    ASSERT_EQ(saves.size(), 2u);
    EXPECT_EQ(saves[0].rom_id, 10);
    EXPECT_FALSE(saves[0].state);
    EXPECT_EQ(saves[0].file_name, "Moon Garden.srm");
    EXPECT_EQ(saves[0].size, 131072u);
    EXPECT_TRUE(saves[1].state);
    EXPECT_EQ(saves[1].slot, "1");

    // A sync that stopped part way goes on from the systems it had read.
    ASSERT_TRUE(save::write_atomic(dir + "/romm-sync-done.txt", "http://nas:3000\n1\n").empty());
    ASSERT_TRUE(save::write_atomic(dir + "/romm-sync-games.tsv", text).empty());
    asked.clear();
    ASSERT_TRUE(sync.start("http://nas:3000", "rmm_token", dir));
    sync.wait();
    EXPECT_EQ(sync.progress().resumed, 1);
    EXPECT_EQ(asked.size(),
              3u); // the systems and the saves: the one read before is not asked again
    EXPECT_EQ(sync.progress().games, 2);
    std::string none;
    EXPECT_FALSE(save::read_file(dir + "/romm-sync-done.txt", &none)); // whole now: gone
    // Nor is one days old, or dated days ahead by a clock put right since.
    for (const int days : {3, -3, 1})
    {
        ASSERT_TRUE(
            save::write_atomic(dir + "/romm-sync-done.txt", "http://nas:3000\n1\n").empty());
        ASSERT_TRUE(save::write_atomic(dir + "/romm-sync-games.tsv", text).empty());
        std::filesystem::last_write_time(dir + "/romm-sync-done.txt",
                                         std::filesystem::file_time_type::clock::now() -
                                             std::chrono::hours(24 * days));
        ASSERT_TRUE(sync.start("http://nas:3000", "rmm_token", dir));
        sync.wait();
        EXPECT_EQ(sync.progress().resumed, days == 1 ? 1 : 0) << days;
    }
    // Another server's progress is not used.
    ASSERT_TRUE(save::write_atomic(dir + "/romm-sync-done.txt", "http://other:3000\n1\n").empty());
    asked.clear();
    ASSERT_TRUE(sync.start("http://nas:3000", "rmm_token", dir));
    sync.wait();
    EXPECT_EQ(sync.progress().resumed, 0);
    EXPECT_EQ(asked.size(), 4u);

    // The saves alone: two requests, the games' list left as it was.
    asked.clear();
    std::remove((dir + "/romm-saves.tsv").c_str());
    ASSERT_TRUE(sync.start("http://nas:3000", "rmm_token", dir, true));
    sync.wait();
    EXPECT_TRUE(sync.progress().saves_only);
    EXPECT_EQ(sync.progress().saves, 2);
    EXPECT_FALSE(sync.progress().listed); // no list of this run's to read again
    EXPECT_EQ(orion::romm_result_text(sync.progress()), "2 saves on RomM");
    EXPECT_EQ(asked, (std::vector<std::string>{"http://nas:3000/api/saves",
                                               "http://nas:3000/api/states"}));
    EXPECT_TRUE(save::read_file(dir + "/romm-saves.tsv", &saves_text));

    // Saves that cannot be read do not hold the games back: the list is
    // written and is to be read, and the failure is the saves' own.
    const std::string saves_page = pages["http://nas:3000/api/saves"];
    pages.erase("http://nas:3000/api/saves");
    std::remove((dir + "/romm-games.tsv").c_str());
    ASSERT_TRUE(sync.start("http://nas:3000", "rmm_token", dir));
    sync.wait();
    EXPECT_EQ(sync.progress().error, "");
    EXPECT_EQ(sync.progress().saves_error, "HTTP 404");
    EXPECT_EQ(sync.progress().saves, -1);
    EXPECT_TRUE(sync.progress().listed);
    ASSERT_TRUE(save::read_file(dir + "/romm-games.tsv", &text));
    EXPECT_EQ(orion::read_romm_catalogue(text).size(), 2u);
    EXPECT_EQ(orion::romm_result_text(sync.progress()),
              "Last sync: 2 games on 2 systems  ·  RomM saves could not be read: HTTP 404");
    EXPECT_EQ(orion::romm_failure_note(sync.progress()), "RomM saves could not be read: HTTP 404");
    // Asked for alone, they say the same, once.
    ASSERT_TRUE(sync.start("http://nas:3000", "rmm_token", dir, true));
    sync.wait();
    EXPECT_FALSE(sync.progress().listed);
    EXPECT_EQ(orion::romm_result_text(sync.progress()), "RomM saves could not be read: HTTP 404");
    pages["http://nas:3000/api/saves"] = saves_page;

    // A system that cannot be read now keeps the games the last sync had.
    pages.erase(orion::romm_games_url("http://nas:3000", 1, 0, 50));
    ASSERT_TRUE(sync.start("http://nas:3000", "rmm_token", dir));
    sync.wait();
    EXPECT_EQ(sync.progress().error, "Game Boy Advance: HTTP 404");
    ASSERT_TRUE(save::read_file(dir + "/romm-games.tsv", &text));
    EXPECT_EQ(orion::read_romm_catalogue(text).size(), 2u);
    // The list is written all the same and is to be read: the line says what
    // it holds, then what was not read.
    EXPECT_TRUE(sync.progress().listed);
    EXPECT_EQ(orion::romm_result_text(sync.progress()),
              "Last sync: 2 games on 2 systems, 2 saves  ·  Game Boy Advance: HTTP 404");
    EXPECT_EQ(orion::romm_failure_note(sync.progress()), "RomM: Game Boy Advance: HTTP 404");

    // No token, no start; a server that does not answer is reported.
    EXPECT_FALSE(sync.start("http://nas:3000", "", dir));
    pages.clear();
    ASSERT_TRUE(sync.start("http://nas:3000", "rmm_token", dir));
    sync.wait();
    EXPECT_EQ(sync.progress().error, "HTTP 404");
    EXPECT_FALSE(sync.progress().listed);
    EXPECT_EQ(orion::romm_result_text(sync.progress()), "Last sync failed: HTTP 404");
    EXPECT_EQ(orion::romm_failure_note(sync.progress()), "RomM: HTTP 404");
}

// What Settings says of a sync: each count in its own number (a server with
// one system read "on 1 systems"), and what was not read after what was.
TEST(Romm, ASyncsLineCountsEachInItsOwnNumber)
{
    orion::RommSync::Progress now;
    now.games = 1;
    now.platforms = 1;
    EXPECT_EQ(orion::romm_progress_text(now), "1 game on 1 system so far…");
    now.games = 120;
    now.platforms = 3;
    EXPECT_EQ(orion::romm_progress_text(now), "120 games on 3 systems so far…");
    now.resumed = 2;
    EXPECT_EQ(orion::romm_progress_text(now),
              "120 games on 3 systems so far, going on from 2 read before…");

    orion::RommSync::Progress done;
    done.listed = true;
    done.games = 1;
    done.platforms = 1;
    done.saves = 1;
    EXPECT_EQ(orion::romm_result_text(done), "Last sync: 1 game on 1 system, 1 save");
    done.games = 0;
    done.platforms = 2;
    done.saves = 0;
    EXPECT_EQ(orion::romm_result_text(done), "Last sync: 0 games on 2 systems, 0 saves");
    EXPECT_EQ(orion::romm_failure_note(done), "");

    // Saves the token may not read: the games are listed, and the line says
    // how to pair for the saves.
    done.games = 120;
    done.platforms = 3;
    done.saves = -1;
    done.saves_error = "HTTP 403";
    EXPECT_EQ(orion::romm_result_text(done),
              "Last sync: 120 games on 3 systems  ·  Pair again with a token that may read saves "
              "(RomM: Client tokens, the assets.read permission)");
    EXPECT_EQ(orion::romm_failure_note(done), "RomM saves could not be read: HTTP 403");
    // Saves that failed another way: the reason, which fits the row's line.
    done.saves_error = "HTTP 500";
    EXPECT_EQ(orion::romm_result_text(done),
              "Last sync: 120 games on 3 systems  ·  RomM saves could not be read: HTTP 500");
    done.saves_error = "HTTP 403";
    // The saves alone: the reason once, not "saves: " before it again.
    done.saves_only = true;
    done.listed = false;
    EXPECT_EQ(orion::romm_result_text(done),
              "RomM saves could not be read: HTTP 403  ·  Pair again with a token that may read "
              "saves (RomM: Client tokens, the assets.read permission)");
    done.saves = 1;
    done.saves_error.clear();
    EXPECT_EQ(orion::romm_result_text(done), "1 save on RomM");

    // No list written: the sync failed, and a token the server refuses is
    // told how to pair.
    orion::RommSync::Progress failed;
    failed.error = "HTTP 401";
    EXPECT_EQ(orion::romm_result_text(failed),
              "Last sync failed: HTTP 401  ·  Pair again with a token that may read saves (RomM: "
              "Client tokens, the assets.read permission)");
    EXPECT_EQ(orion::romm_failure_note(failed), "RomM: HTTP 401");
}

} // namespace
} // namespace hui
