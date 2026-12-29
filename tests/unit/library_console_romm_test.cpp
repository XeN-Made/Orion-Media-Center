// ORION Media Center - Tests: RomM and RetroArch's saves, on a console.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "console_scenes.hpp"

#include "core/i18n.hpp"
#include "library/art_match.hpp"
#include "library/emulators.hpp"
#include "library/game_set.hpp"
#include "orion/art_fetcher.hpp"
#include "orion/launch_request.hpp"
#include "orion/prefs.hpp"
#include "orion/romm.hpp"
#include "orion/romm_saves.hpp"
#include "orion/steamgriddb.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace
{

using hui::Action;
using hui::Direction;
using hui::audio::Cue;
using hui::orion::RommGame;
using hui::orion::RommSave;
using hui::testing::Hold;
using hui::testing::StandInConsole;

constexpr const char *kServer = "http://nas:8080";
constexpr const char *kToken = "tok-51";
// Made after anything this PC writes, and long before.
constexpr const char *kLater = "2099-01-01T00:00:00";
constexpr const char *kLongAgo = "2001-01-01T00:00:00";

// A RomM server at kServer, answered by the stand-in console's network:
// two systems, three games. RetroArch is installed with one core for the
// Game Boy Advance, so Amber Vault (the server's game 7) is played by it.
class ConsoleRomm : public hui::testing::ConsoleScenes
{
  protected:
    void SetUp() override
    {
        ConsoleScenes::SetUp();
        ASSERT_TRUE(hui::orion::write_service_key(dir_, hui::orion::kRommUrl, kServer).empty());
        install_retroarch();
        root_ = retroarch_;

        amber_ = listed(7, "gba", "Amber Vault", "Amber Vault.bin");
        moss_ = listed(8, "gba", "Moss Engine", "Moss Engine.gba");
        orbit_ = listed(9, "snes", "Quiet Orbit", "Quiet Orbit.sfc");
        pages_[at("/api/client-tokens/exchange")] =
            std::string("{\"raw_token\": \"") + kToken + "\"}";
        pages_[at("/api/platforms")] =
            "[{\"id\": 1, \"slug\": \"gba\", \"fs_slug\": \"gba\", \"name\": \"gba\", "
            "\"rom_count\": 2}, {\"id\": 2, \"slug\": \"snes\", \"fs_slug\": \"snes\", "
            "\"name\": \"snes\", \"rom_count\": 1}]";
        pages_[at("/api/roms?platform_ids=1&")] = page_of({amber_, moss_});
        pages_[at("/api/roms?platform_ids=2&")] = page_of({orbit_});
        pages_[at("/api/saves")] = "[]";
        pages_[at("/api/states")] = "[]";
    }

    static std::string at(const std::string &path)
    {
        return kServer + path;
    }
    static RommGame listed(long long id, const char *folder, const std::string &name,
                           const std::string &file)
    {
        RommGame game;
        game.id = id;
        game.platform_id = std::string(folder) == "gba" ? 1 : 2;
        game.fs_slug = folder;
        game.name = name;
        game.fs_name = file;
        game.size = 4;
        return game;
    }
    // A page of games as the server lists them.
    static std::string page_of(const std::vector<RommGame> &games)
    {
        std::string items;
        for (const RommGame &game : games)
            items += std::string(items.empty() ? "" : ", ") +
                     "{\"id\": " + std::to_string(game.id) +
                     ", \"platform_id\": " + std::to_string(game.platform_id) +
                     ", \"platform_fs_slug\": \"" + game.fs_slug + "\", \"name\": \"" + game.name +
                     "\", \"fs_name\": \"" + game.fs_name + "\", \"fs_size_bytes\": 4}";
        return "{\"items\": [" + items + "], \"total\": " + std::to_string(games.size()) + "}";
    }
    // A save (or a save state) of Amber Vault's that the server keeps.
    static RommSave kept(long long id, bool state, const char *emulator, const char *updated)
    {
        RommSave save;
        save.id = id;
        save.rom_id = 7;
        save.state = state;
        save.emulator = emulator;
        save.file_name = state ? "Amber Vault.state" : "Amber Vault.srm";
        save.size = 4;
        save.updated = updated;
        return save;
    }
    // The saves and states the server keeps: its two lists, and ORION's
    // copy of them as its last sync left it.
    void keeps(const std::vector<RommSave> &saves)
    {
        std::string lists[2];
        for (const RommSave &save : saves)
        {
            std::string &list = lists[save.state ? 1 : 0];
            list += std::string(list.empty() ? "" : ", ") + "{\"id\": " + std::to_string(save.id) +
                    ", \"rom_id\": " + std::to_string(save.rom_id) + ", \"emulator\": \"" +
                    save.emulator + "\", \"file_name\": \"" + save.file_name +
                    "\", \"file_size_bytes\": 4, \"updated_at\": \"" + save.updated + "\"}";
        }
        pages_[at("/api/saves")] = "[" + lists[0] + "]";
        pages_[at("/api/states")] = "[" + lists[1] + "]";
        write(dir_ + "/romm-saves.tsv", hui::orion::romm_saves_text(saves));
    }
    // ORION's list of the server's games as a sync left it a moment ago:
    // at start the games are not read again, only the saves.
    void lists(const std::vector<RommGame> &games)
    {
        write(dir_ + "/romm-games.tsv", hui::orion::romm_catalogue_text(games));
    }
    // Paired, as an earlier run of ORION left it.
    void paired()
    {
        ASSERT_TRUE(hui::orion::write_service_key(dir_, hui::orion::kRommToken, kToken).empty());
    }
    // The network from here on: the server's pages (a request gets the page
    // of the longest address it starts with; a page that begins "HTTP " is
    // the error it answers with there), nothing at any other site. Like
    // RomM, the server refuses what comes without the token, but for the
    // exchange of a pairing code.
    void serve()
    {
        console_.set_web(
            [pages = pages_, slow = slow_, held = held_](const StandInConsole::Request &asked)
            {
                while (!slow.empty() && asked.url.rfind(slow, 0) == 0 && held->load())
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                StandInConsole::Answer answer;
                answer.error = "HTTP 404";
                if (asked.url.rfind(std::string(kServer) + "/", 0) != 0)
                    return answer;
                const std::string token = std::string("Authorization: Bearer ") + kToken;
                if (asked.url != at("/api/client-tokens/exchange") &&
                    std::find(asked.headers.begin(), asked.headers.end(), token) ==
                        asked.headers.end())
                {
                    answer.error = "HTTP 401";
                    return answer;
                }
                const std::string *page = nullptr;
                std::size_t length = 0;
                for (const auto &[address, body] : pages)
                {
                    if (asked.url.rfind(address, 0) == 0 && address.size() >= length)
                    {
                        page = &body;
                        length = address.size();
                    }
                }
                if (page == nullptr)
                    return answer;
                if (page->rfind("HTTP ", 0) == 0)
                    answer.error = *page;
                else
                {
                    answer.ok = true;
                    answer.body = *page;
                    answer.error.clear();
                }
                return answer;
            });
    }

    std::string key(const char *service) const
    {
        return hui::orion::read_service_key(dir_, service);
    }
    static std::string contents(const std::string &path)
    {
        std::string bytes;
        hui::save::read_file(path, &bytes, 1u << 20);
        return bytes;
    }
    // The files of a folder by name, in order.
    static std::vector<std::string> names_in(const std::string &folder)
    {
        std::vector<std::string> names;
        std::error_code failed;
        for (std::filesystem::directory_iterator it(folder, failed), end; !failed && it != end;
             it.increment(failed))
            names.push_back(it->path().filename().string());
        std::sort(names.begin(), names.end());
        return names;
    }
    // Settings, on Refresh RomM's game list. The row explains itself by how
    // the last sync went, so it is found by the row over it.
    void to_sync_row(hui::app::Concept &design)
    {
        to_setting(design, "A game already on the console (the same file");
        send(design, nav(Direction::down));
    }
    // The first of the server's games for the Game Boy Advance, ticked on
    // RomM's screen and downloaded.
    void download_ticked(hui::app::Concept &design, int games)
    {
        press_setting(design, "A tab per system: tick the games");
        send(design, press(Action::jump_next)); // past Saves, to GBA
        for (int i = 0; i < games; ++i)
        {
            if (i > 0)
                send(design, nav(Direction::down));
            send(design, press(Action::confirm));
        }
        listen();
        send(design, press(Action::west), 0.0f);
        EXPECT_TRUE(played(Cue::select)) << screen(design);
    }
    // What a game's row on RomM's screen says beside its name: its badge and
    // its size ("Waiting, 1 KB"). The screen is drawn over the library, and
    // what is beside a name just before it.
    std::string row_of(const hui::app::Concept &design, const std::string &name)
    {
        const std::vector<Placed> all = placed(design);
        const auto row = std::find_if(all.rbegin(), all.rend(),
                                      [&name](const Placed &one) { return one.text == name; });
        if (row == all.rend())
            return "not there";
        std::string beside;
        for (auto one = std::next(row); one != all.rend() && std::fabs(one->y - row->y) < 20.0f;
             ++one)
            beside += (beside.empty() ? "" : ", ") + one->text;
        return beside;
    }
    // Neither Cross nor Square takes the game under the cursor.
    void expect_not_taken(hui::app::Concept &design)
    {
        send(design, press(Action::confirm), 0.1f);
        EXPECT_TRUE(played(Cue::error)) << screen(design);
        send(design, press(Action::west), 0.1f);
        EXPECT_TRUE(played(Cue::error)) << screen(design);
    }
    // How many requests so far went to exactly this kind of address, and
    // whether each carried the token.
    int asked_with_token(const std::string &address) const
    {
        int count = 0;
        for (const StandInConsole::Request &asked : console_.requests())
        {
            if (asked.url.rfind(address, 0) != 0)
                continue;
            ++count;
            EXPECT_EQ(asked.headers,
                      std::vector<std::string>{std::string("Authorization: Bearer ") + kToken})
                << asked.url;
        }
        return count;
    }
    // Where RetroArch keeps Amber Vault's save, and its states.
    std::string save_file() const
    {
        return root_ + "/savefiles/mGBA/Amber Vault.srm";
    }
    std::string states() const
    {
        return root_ + "/savestates/mGBA/";
    }
    // Written by a console whose clock is years behind.
    static void long_ago(const std::string &file)
    {
        std::filesystem::last_write_time(file, std::filesystem::file_time_type::clock::now() -
                                                   std::chrono::hours(24 * 365 * 20));
    }
    // Amber Vault is on a USB drive (its slot a folder of the test's own),
    // where its file is, or the drive is out. Returns the file's path.
    std::string on_a_drive(bool there)
    {
        library_.drives_root = dir_ + "/console";
        const std::string folder = library_.drives_root + "/mnt/usb0";
        const std::string file = folder + "/gba/Amber Vault.bin";
        std::filesystem::create_directories(folder);
        if (there)
            write(file, "game");
        game("Amber Vault").path = game("Amber Vault").rom = file;
        return file;
    }
    // Cinder Atlas is a folder on the server, its game 51, with these files in
    // it, and nothing of it is here yet. RetroArch has a core for PS1 discs
    // that reads lists of them. With numbered, the server gives its files one
    // at a time, as RomM does since it numbers them.
    hui::library::Title &folder_game(const std::vector<std::pair<std::string, std::string>> &files,
                                     bool numbered = true)
    {
        constexpr const char *kPs1 = "Sony - PlayStation";
        hui::library::Core core;
        core.name = "Swan";
        core.file = "swan_libretro.so";
        core.databases = {kPs1};
        core.extensions = {"cue", "chd", "m3u"};
        library_.emulator.cores.push_back(core);
        for (hui::library::System &system : library_.emulator.systems)
        {
            if (system.name == kPs1)
                system.cores.push_back(core.file);
        }
        hui::library::Title &atlas = game("Cinder Atlas");
        std::filesystem::remove(atlas.path);
        atlas.path = atlas.rom = psx() + "Cinder Atlas.m3u";
        atlas.id = hui::library::rom_id(atlas.path);
        atlas.launcher = kRetroArch;
        atlas.remote = at("/api/roms/51/content/Cinder%20Atlas.zip");
        pages_[at("/api/roms/51/content/")] = "HTTP 404";
        pages_[atlas.remote] = "a zip of all of it";
        std::string page;
        for (const auto &[name, text] : files)
        {
            const std::string id = std::to_string(100 + pages_.size());
            page += std::string(page.empty() ? "" : ", ") + "{\"file_name\": \"" + name +
                    "\", \"file_path\": \"roms/psx/Cinder Atlas\"" +
                    (numbered ? ", \"id\": " + id : std::string()) + "}";
            pages_[at("/api/roms/51/content/" + hui::library::url_encode(name) +
                      "?file_ids=" + id)] = text;
        }
        pages_[at("/api/roms/51")] =
            "{\"id\": 51, \"fs_name\": \"Cinder Atlas\", \"files\": [" + page + "]}";
        RommGame listed_there = listed(51, "psx", "Cinder Atlas", "Cinder Atlas");
        listed_there.multi = true;
        lists({amber_, listed_there});
        return atlas;
    }
    // Two discs, each a sheet and a track.
    static std::vector<std::pair<std::string, std::string>> two_discs()
    {
        return {{"Cinder Atlas (Disc 2).bin", "the second"},
                {"Cinder Atlas (Disc 2).cue", "FILE \"Cinder Atlas (Disc 2).bin\" BINARY\n"},
                {"Cinder Atlas (Disc 1).bin", "the first"},
                {"Cinder Atlas (Disc 1).cue", "FILE \"Cinder Atlas (Disc 1).bin\" BINARY\n"}};
    }
    // Where RomM's PS1 games go, and what is there: "a folder/" and its files.
    std::string psx() const
    {
        return dir_ + "/romm/games/psx/";
    }
    std::vector<std::string> in_psx() const
    {
        std::vector<std::string> names;
        std::error_code failed;
        for (std::filesystem::recursive_directory_iterator it(psx(), failed), end;
             !failed && it != end; it.increment(failed))
            names.push_back(it->path().string().substr(psx().size()) +
                            (it->is_directory() ? "/" : ""));
        std::sort(names.begin(), names.end());
        return names;
    }
    // Their tab, behind the GBA's and the SNES's.
    void to_discs(hui::app::Concept &design)
    {
        to_emulators(design);
        next_system(design);
        next_system(design);
        ASSERT_TRUE(says(design, "Cinder Atlas")) << screen(design);
    }
    // What RetroArch's launcher is told for the start the helper was sent
    // for: "-L", the core, then the game, a line each after the comment.
    std::vector<std::string> arguments() const
    {
        return lines(read("retroarch-args.txt"));
    }

    std::string root_; // RetroArch's folder
    RommGame amber_;
    RommGame moss_;
    RommGame orbit_;
    std::map<std::string, std::string> pages_; // the server's, by address
    std::string slow_;                         // an address a Hold keeps waiting
    std::shared_ptr<std::atomic<bool>> held_ = std::make_shared<std::atomic<bool>>(false);
};

// Pairing: the code RomM shows is exchanged for a token, which is kept, and
// the server's games are read at once.
TEST_F(ConsoleRomm, ACodeIsExchangedForATokenAndTheGamesAreRead)
{
    serve();
    auto design = show();
    context_.rescan_requested = false;
    press_setting(*design, "In RomM: your profile, Client tokens");
    type(*design, "123");
    listen();
    done(*design);
    EXPECT_TRUE(heard(Cue::select));
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    EXPECT_TRUE(says(*design, "Paired with RomM")) << screen(*design);
    EXPECT_EQ(key(hui::orion::kRommToken), kToken);
    // The code went the way RomM's exchange takes it.
    int exchanges = 0;
    for (const StandInConsole::Request &asked : console_.requests())
    {
        if (asked.url != at("/api/client-tokens/exchange"))
            continue;
        ++exchanges;
        EXPECT_EQ(asked.method, "POST");
        EXPECT_EQ(asked.body, "{\"code\": \"123\"}");
        EXPECT_EQ(asked.headers, std::vector<std::string>{"Content-Type: application/json"});
    }
    EXPECT_EQ(exchanges, 1);
    // Paired: what the server has is read without being asked for, with
    // the token, and the library is read again for it.
    ASSERT_TRUE(until(*design, [&]() { return context_.rescan_requested; })) << screen(*design);
    EXPECT_EQ(asked_with_token(at("/api/platforms")), 1);
    EXPECT_EQ(asked_with_token(at("/api/roms?")), 2);
    const std::vector<RommGame> games = hui::orion::read_romm_catalogue(read("romm-games.tsv"));
    ASSERT_EQ(games.size(), 3u);
    EXPECT_EQ(games[0].name, "Amber Vault");
    EXPECT_EQ(games[2].name, "Quiet Orbit");
    EXPECT_EQ(games[2].fs_slug, "snes");
    EXPECT_EQ(games[2].fs_name, "Quiet Orbit.sfc");
    to_sync_row(*design);
    EXPECT_TRUE(shows(*design, "Last sync: 3 games on 2 systems, 0 saves")) << screen(*design);
}

// A code the server does not take, or an answer without a token: not
// paired, and it says why.
TEST_F(ConsoleRomm, ACodeTheServerRefusesIsNotKept)
{
    pages_[at("/api/client-tokens/exchange")] = "HTTP 400";
    serve();
    auto design = show();
    press_setting(*design, "In RomM: your profile, Client tokens");
    type(*design, "999");
    listen();
    done(*design);
    ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design);
    EXPECT_TRUE(says(*design, "Could not pair with RomM: HTTP 400")) << screen(*design);
    EXPECT_EQ(key(hui::orion::kRommToken), "");

    pages_[at("/api/client-tokens/exchange")] = "{\"detail\": \"expired\"}";
    serve();
    send(*design, press(Action::confirm));
    type(*design, "999");
    listen();
    done(*design);
    ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design);
    EXPECT_TRUE(mentions(*design, "Could not pair with RomM: the server did not give a token"))
        << screen(*design);
    EXPECT_EQ(key(hui::orion::kRommToken), "");
    send(*design, idle(), 1.0f);
    EXPECT_EQ(console_.asked("/api/platforms"), 0); // nothing to sync with
}

// Why something failed is said in the language of its sentence. It was
// English in the middle of it.
TEST_F(ConsoleRomm, WhatWentWrongIsSaidInTheLanguageChosen)
{
    library_.themes_dir = std::string(HUI_SOURCE_DIR) + "/assets/themes"; // languages beside them
    pages_[at("/api/client-tokens/exchange")] = "{\"detail\": \"expired\"}";
    serve();
    hui::orion::LibraryPrefs prefs;
    prefs.language = "de";
    auto design = show(prefs);
    press_setting(*design, "In RomM: dein Profil");
    type(*design, "999");
    listen();
    done(*design);
    ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design);
    EXPECT_TRUE(mentions(*design, "Kopplung mit RomM fehlgeschlagen: der Server hat kein Token "
                                  "vergeben"))
        << screen(*design);
}

// One exchange at a time: a second code waits for the first one's answer.
TEST_F(ConsoleRomm, ASecondCodeWaitsForTheFirst)
{
    slow_ = at("/api/client-tokens/exchange");
    serve();
    auto design = show();
    Hold hold(held_);
    press_setting(*design, "In RomM: your profile, Client tokens");
    type(*design, "123");
    done(*design);
    EXPECT_TRUE(says(*design, "Pairing with RomM…")) << screen(*design);
    send(*design, press(Action::confirm));
    type(*design, "456");
    done(*design);
    EXPECT_TRUE(played(Cue::error));
    EXPECT_TRUE(says(*design, "Still pairing: a moment")) << screen(*design);
    listen();
    hold.release();
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    EXPECT_EQ(console_.asked("/api/client-tokens/exchange"), 1);
}

// The address and the code typed on a phone, on ORION's own page: ORION
// exchanges the code as it does one from its keyboard, once.
TEST_F(ConsoleRomm, ACodeFromThePhonePageIsExchangedToo)
{
    ASSERT_TRUE(hui::orion::write_service_key(dir_, hui::orion::kRommUrl, "").empty());
    serve();
    auto design = show();
    send(*design, idle(), 0.5f);
    listen();
    const std::string page = post("/romm", "romm_url=nas%3A8080&romm_code=AB12CD");
    EXPECT_NE(page.find("ORION is pairing now"), std::string::npos) << page;
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    EXPECT_TRUE(says(*design, "Paired with RomM")) << screen(*design);
    EXPECT_EQ(key(hui::orion::kRommUrl), kServer);
    EXPECT_EQ(key(hui::orion::kRommToken), kToken);
    EXPECT_EQ(key(hui::orion::kRommPairCode), ""); // exchanged: it does not wait any more
    bool exchanged = false;
    for (const StandInConsole::Request &asked : console_.requests())
        exchanged = exchanged || asked.body == "{\"code\": \"AB12CD\"}";
    EXPECT_TRUE(exchanged);
}

// The address alone, typed there: kept, the token of the server before it
// forgotten, and what is left to do is said.
TEST_F(ConsoleRomm, AnAddressAloneFromThePhonePageSaysToPair)
{
    paired();
    serve();
    auto design = show();
    send(*design, idle(), 0.5f);
    listen();
    const std::string page = post("/romm", "romm_url=attic%3A9000");
    EXPECT_NE(page.find("Saved."), std::string::npos) << page;
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    EXPECT_TRUE(says(*design, "RomM server: http://attic:9000. Now pair with it"))
        << screen(*design);
    EXPECT_EQ(key(hui::orion::kRommUrl), "http://attic:9000");
    EXPECT_EQ(key(hui::orion::kRommToken), "");
    EXPECT_EQ(console_.asked("/api/client-tokens/exchange"), 0);
}

// Refresh RomM's game list: every system's games, then the saves, and the
// library read again. At start only the saves are read, when the list of
// games is not a day old yet.
TEST_F(ConsoleRomm, ASyncReadsEverySystemsGamesAndTheSaves)
{
    paired();
    lists({amber_});
    keeps({kept(31, false, "mgba", kLater)});
    slow_ = at("/api/roms?platform_ids=2&");
    serve();
    auto design = show();
    Hold hold(held_);
    to_sync_row(*design);
    ASSERT_TRUE(wait_for(*design, "1 save on RomM")) << screen(*design);
    EXPECT_EQ(console_.asked("/api/platforms"), 0);
    EXPECT_EQ(asked_with_token(at("/api/saves")), 1);
    EXPECT_EQ(asked_with_token(at("/api/states")), 1);

    context_.rescan_requested = false;
    send(*design, press(Action::confirm));
    EXPECT_TRUE(played(Cue::select));
    EXPECT_TRUE(says(*design, "Syncing RomM games…")) << screen(*design);
    // Part way, the row says how far it is, and a second sync is not started.
    ASSERT_TRUE(wait_for(*design, "2 games on 2 systems so far…")) << screen(*design);
    send(*design, press(Action::confirm));
    EXPECT_TRUE(played(Cue::error));
    EXPECT_TRUE(says(*design, "Already syncing RomM")) << screen(*design);
    EXPECT_FALSE(context_.rescan_requested);
    hold.release();
    ASSERT_TRUE(until(*design, [&]() { return context_.rescan_requested; })) << screen(*design);
    EXPECT_TRUE(shows(*design, "Last sync: 3 games on 2 systems, 1 save")) << screen(*design);
    EXPECT_EQ(hui::orion::read_romm_catalogue(read("romm-games.tsv")).size(), 3u);
    EXPECT_EQ(hui::orion::read_romm_saves(read("romm-saves.tsv")).size(), 1u);
    EXPECT_EQ(asked_with_token(at("/api/platforms")), 1);
    EXPECT_EQ(asked_with_token(at("/api/roms?platform_ids=1&")), 1);
    EXPECT_EQ(asked_with_token(at("/api/roms?platform_ids=2&")), 1);
    EXPECT_EQ(asked_with_token(at("/api/saves")), 2);
}

// A sync ORION closed in the middle of goes on at the next start, from the
// systems it had read: a large library is not read again from its first.
TEST_F(ConsoleRomm, ASyncLeftUnfinishedGoesOnAtTheNextStart)
{
    paired();
    lists({amber_});
    write(dir_ + "/romm-sync-done.txt", std::string(kServer) + "\n1\n");
    write(dir_ + "/romm-sync-games.tsv", hui::orion::romm_catalogue_text({amber_, moss_}));
    slow_ = at("/api/roms?platform_ids=2&");
    serve();
    auto design = show();
    Hold hold(held_);
    context_.rescan_requested = false;
    to_sync_row(*design);
    ASSERT_TRUE(wait_for(*design, "2 games on 2 systems so far, going on from 1 read before…"))
        << screen(*design);
    hold.release();
    ASSERT_TRUE(until(*design, [&]() { return context_.rescan_requested; })) << screen(*design);
    EXPECT_EQ(console_.asked("/api/roms?platform_ids=1&"), 0); // read before
    EXPECT_EQ(console_.asked("/api/roms?platform_ids=2&"), 1);
    EXPECT_EQ(hui::orion::read_romm_catalogue(read("romm-games.tsv")).size(), 3u);
    EXPECT_FALSE(std::filesystem::exists(dir_ + "/romm-sync-done.txt"));
    EXPECT_FALSE(std::filesystem::exists(dir_ + "/romm-sync-games.tsv"));
}

// A list no sync has made yet (or one a day old) is read at start, without
// a word: the library is read again when it is there.
TEST_F(ConsoleRomm, AListNeverReadIsReadAtStart)
{
    paired();
    serve();
    auto design = show();
    context_.rescan_requested = false;
    send(*design, idle(), 11.0f);
    EXPECT_EQ(console_.asked("/api/platforms"), 0); // a little after the rest
    send(*design, idle(), 1.5f);
    ASSERT_TRUE(until(*design, [&]() { return context_.rescan_requested; })) << screen(*design);
    EXPECT_EQ(hui::orion::read_romm_catalogue(read("romm-games.tsv")).size(), 3u);
    send(*design, idle()); // the line that says what is going on is a frame behind
    EXPECT_FALSE(mentions(*design, "RomM")) << screen(*design);
}

// One read a moment ago is not read again, only the saves are. One dated ahead
// is from before the console's clock was put right: how old it is, nobody knows.
TEST_F(ConsoleRomm, AListDatedAheadIsReadAgain)
{
    paired();
    serve();
    for (const bool ahead : {false, true})
    {
        lists({amber_});
        if (ahead)
            std::filesystem::last_write_time(dir_ + "/romm-games.tsv",
                                             std::filesystem::file_time_type::clock::now() +
                                                 std::chrono::hours(24 * 400));
        const int before = console_.asked("/api/saves");
        auto design = show();
        send(*design, idle(), 12.5f);
        ASSERT_TRUE(until(*design, [&]() { return console_.asked("/api/saves") > before; }));
        EXPECT_EQ(console_.asked("/api/platforms"), ahead ? 1 : 0);
    }
}

// A sync that fails says why, in Settings and in a note; saves the token
// may not read say how to pair again.
TEST_F(ConsoleRomm, ASyncThatFailsSaysWhy)
{
    paired();
    lists({amber_});
    pages_[at("/api/platforms")] = "HTTP 500";
    pages_[at("/api/saves")] = "HTTP 403";
    serve();
    auto design = show();
    // A little after the start the saves are asked for. The note has the
    // reason once: "saves: HTTP 403" said it a second time.
    ASSERT_TRUE(
        until(*design, [&]() { return says(*design, "RomM saves could not be read: HTTP 403"); }))
        << screen(*design);
    to_sync_row(*design);
    ASSERT_TRUE(wait_for(*design, "RomM saves could not be read: HTTP 403")) << screen(*design);
    EXPECT_FALSE(mentions(*design, "saves: ")) << screen(*design);
    EXPECT_TRUE(mentions(*design, "Pair again with a token that may read saves"))
        << screen(*design);

    send(*design, idle(), 5.5f);
    send(*design, press(Action::confirm));
    EXPECT_TRUE(played(Cue::select));
    ASSERT_TRUE(wait_for(*design, "Last sync failed: HTTP 500")) << screen(*design);
    EXPECT_TRUE(says(*design, "RomM: HTTP 500")) << screen(*design);
    // What the last sync listed stays as it was.
    EXPECT_EQ(hui::orion::read_romm_catalogue(read("romm-games.tsv")).size(), 1u);
}

// Saves the token may not read do not hold the games back: the list is
// written and the library reads it at once (it waited for the next start),
// and the row says what was read before what was not.
TEST_F(ConsoleRomm, ASyncWithoutTheSavesListsTheGamesAllTheSame)
{
    paired();
    lists({amber_});
    pages_[at("/api/saves")] = "HTTP 403";
    serve();
    auto design = show();
    to_sync_row(*design);
    ASSERT_TRUE(wait_for(*design, "RomM saves could not be read: HTTP 403")) << screen(*design);
    send(*design, idle(), 5.5f);
    context_.rescan_requested = false;
    send(*design, press(Action::confirm));
    EXPECT_TRUE(played(Cue::select));
    ASSERT_TRUE(until(*design, [&]() { return context_.rescan_requested; })) << screen(*design);
    EXPECT_EQ(hui::orion::read_romm_catalogue(read("romm-games.tsv")).size(), 3u);
    // The row, as it is written out over its lines, and the note.
    std::string row;
    for (const std::string &one : said(*design))
        row += one + " ";
    EXPECT_NE(row.find("Last sync: 3 games on 2 systems"), std::string::npos) << row;
    EXPECT_EQ(row.find("Last sync failed"), std::string::npos) << row;
    // The row says what to do about the saves, and the note what the server
    // answered.
    EXPECT_NE(row.find("Last sync: 3 games on 2 systems · Pair again with a token that may "
                       "read saves (RomM: Client tokens, the assets.read permission)"),
              std::string::npos)
        << row;
    EXPECT_TRUE(says(*design, "RomM saves could not be read: HTTP 403")) << screen(*design);
}

// One system of several that cannot be read keeps the games the last sync
// had of it; the others' new games are the library's at once.
TEST_F(ConsoleRomm, ASyncWithoutOneSystemListsTheOthers)
{
    paired();
    lists({amber_});
    pages_[at("/api/roms?platform_ids=1&")] = "HTTP 500";
    serve();
    auto design = show();
    to_sync_row(*design);
    ASSERT_TRUE(wait_for(*design, "0 saves on RomM")) << screen(*design);
    context_.rescan_requested = false;
    send(*design, press(Action::confirm));
    EXPECT_TRUE(played(Cue::select));
    ASSERT_TRUE(until(*design, [&]() { return context_.rescan_requested; })) << screen(*design);
    // Amber Vault from the last list, Quiet Orbit new from the other system.
    const std::vector<RommGame> games = hui::orion::read_romm_catalogue(read("romm-games.tsv"));
    ASSERT_EQ(games.size(), 2u);
    std::string row;
    for (const std::string &one : said(*design))
        row += one + " ";
    EXPECT_NE(row.find("Last sync: 2 games on 2 systems, 0 saves"), std::string::npos) << row;
    EXPECT_NE(row.find("gba: HTTP 500"), std::string::npos) << row;
    EXPECT_TRUE(says(*design, "RomM: gba: HTTP 500")) << screen(*design);
}

// A game the library lists from the server is fetched the first time it is
// played, then started in the emulator that plays it.
TEST_F(ConsoleRomm, AGameStillOnTheServerIsFetchedThenStarted)
{
    paired();
    lists({amber_, moss_, orbit_});
    hui::library::Title &amber = game("Amber Vault");
    amber.remote = at("/api/roms/7/content/Amber%20Vault.bin");
    const std::string file = amber.path;
    std::filesystem::remove(file);
    pages_[amber.remote] = "the game, from the server";
    slow_ = amber.remote;
    serve();
    auto design = show();
    Hold hold(held_);
    started(*design);
    to_emulators(*design);
    send(*design, press(Action::confirm), 0.0f);
    EXPECT_TRUE(played(Cue::select));
    EXPECT_TRUE(shows(*design, "Downloading Amber Vault from RomM")) << screen(*design);
    // While it comes the note counts what has come, and it is not asked
    // for a second time.
    EXPECT_TRUE(wait_for(*design, "Downloading Amber Vault from RomM  ·  ")) << screen(*design);
    send(*design, press(Action::confirm), 0.0f);
    EXPECT_TRUE(played(Cue::error));
    EXPECT_TRUE(says(*design, "Still downloading Amber Vault")) << screen(*design);
    EXPECT_EQ(starts(), 0);
    listen();
    hold.release();
    ASSERT_TRUE(hears(*design, Cue::launch)) << screen(*design);
    EXPECT_EQ(contents(file), "the game, from the server");
    EXPECT_EQ(asked_with_token(amber.remote), 1);
    EXPECT_EQ(starts(), 1);
    // RetroArch is what the helper starts, told which core and which game
    // in files the helper puts where RetroArch's launcher reads them.
    const std::vector<std::string> request = lines(read("launch-request.txt"));
    ASSERT_GE(request.size(), 3u);
    EXPECT_EQ(request[0], kRetroArch);
    EXPECT_EQ(request[1], "@install " + dir_ + "/retroarch-args.txt\t" + root_ + "/args.txt");
    EXPECT_EQ(request[2],
              "@install " + dir_ + "/retroarch-test-run.txt\t" + root_ + "/test-run.txt");
    const std::vector<std::string> told = arguments();
    ASSERT_EQ(told.size(), 4u);
    EXPECT_EQ(told[1], "-L");
    EXPECT_EQ(told[2], "/app0/cores/mgba_libretro.so");
    EXPECT_EQ(told[3], file);
    EXPECT_EQ(read("retroarch-test-run.txt").rfind("ORION ", 0), 0u);
}

// ORION had asked for its size before there was a file, and went on saying
// that there is none until its next start.
TEST_F(ConsoleRomm, AGameJustFetchedHasItsSize)
{
    paired();
    lists({amber_, moss_, orbit_});
    hui::library::Title &amber = game("Amber Vault");
    amber.remote = at("/api/roms/7/content/Amber%20Vault.bin");
    std::filesystem::remove(amber.path);
    pages_[amber.remote] = std::string(5000, 'x');
    serve();
    auto design = show();
    started(*design);
    to_emulators(*design);
    EXPECT_FALSE(mentions(*design, " KB")) << screen(*design);
    listen();
    send(*design, press(Action::confirm), 0.0f);
    ASSERT_TRUE(hears(*design, Cue::launch)) << screen(*design);
    EXPECT_TRUE(until(*design, [&]() { return mentions(*design, "   5 KB"); })) << screen(*design);
}

// A game that does not come is not started, and nothing of it is left.
TEST_F(ConsoleRomm, AGameThatDoesNotComeIsNotStarted)
{
    paired();
    lists({amber_, moss_, orbit_});
    hui::library::Title &amber = game("Amber Vault");
    amber.remote = at("/api/roms/7/content/Amber%20Vault.bin"); // the server has no such page
    const std::string file = amber.path;
    std::filesystem::remove(file);
    serve();
    auto design = show();
    started(*design);
    to_emulators(*design);
    listen();
    send(*design, press(Action::confirm));
    ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design);
    EXPECT_TRUE(says(*design, "Could not download Amber Vault: HTTP 404")) << screen(*design);
    send(*design, idle(), 1.0f);
    EXPECT_FALSE(std::filesystem::exists(file));
    EXPECT_FALSE(std::filesystem::exists(file + ".part"));
    EXPECT_FALSE(heard(Cue::launch));
    EXPECT_EQ(starts(), 0);
}

// A game that is a folder there comes as the files in it, and starts from the
// list ORION makes of its discs. It came as one ZIP, of which RetroArch unpacks
// one file for a core: a disc without its tracks, and no second disc.
TEST_F(ConsoleRomm, AGameThatIsAFolderComesFileByFile)
{
    paired();
    const std::string list = folder_game(two_discs()).path;
    slow_ = at("/api/roms/51/content/Cinder%20Atlas%20%28Disc%202%29.bin");
    serve();
    auto design = show();
    Hold hold(held_);
    started(*design);
    to_discs(*design);
    // What kind of file it is cannot be told before it is here.
    EXPECT_TRUE(mentions(*design, "PS1   RetroArch")) << screen(*design);
    EXPECT_FALSE(mentions(*design, "M3U")) << screen(*design);
    send(*design, press(Action::confirm), 0.0f);
    EXPECT_TRUE(shows(*design, "Downloading Cinder Atlas from RomM")) << screen(*design);
    ASSERT_TRUE(until(*design, [&]() { return console_.asked(slow_) == 1; })) << screen(*design);
    // Nothing that looks like a game until all of it is here.
    for (const std::string &name : in_psx())
        EXPECT_TRUE(name.ends_with(".part") || name.ends_with("/")) << name;
    EXPECT_EQ(starts(), 0);
    listen();
    hold.release();
    ASSERT_TRUE(hears(*design, Cue::launch)) << screen(*design);
    EXPECT_EQ(in_psx(), (std::vector<std::string>{"Cinder Atlas.m3u", "Cinder Atlas/",
                                                  "Cinder Atlas/Cinder Atlas (Disc 1).bin",
                                                  "Cinder Atlas/Cinder Atlas (Disc 1).cue",
                                                  "Cinder Atlas/Cinder Atlas (Disc 2).bin",
                                                  "Cinder Atlas/Cinder Atlas (Disc 2).cue"}));
    EXPECT_EQ(contents(psx() + "Cinder Atlas/Cinder Atlas (Disc 2).bin"), "the second");
    ASSERT_EQ(arguments().size(), 4u);
    EXPECT_EQ(arguments()[3], list);
    EXPECT_EQ(console_.asked("Cinder%20Atlas.zip"), 0);
    EXPECT_EQ(asked_with_token(at("/api/roms/51")), 5); // its page, and a file each
    EXPECT_EQ(starts(), 1);
}

// The emulators that read no lists are given its first disc.
TEST_F(ConsoleRomm, AnEmulatorWithoutListsGetsTheFirstDisc)
{
    paired();
    hui::library::Title &atlas = folder_game(two_discs());
    library_.emulator.cores.pop_back(); // RetroArch has no core for it
    library_.emulator.systems[2].cores.clear();
    hui::library::EmulatorApp swan;
    swan.key = "psswanstation";
    swan.name = "PSwanStation";
    swan.title_id = "PPSA90140";
    swan.root = dir_ + "/swan";
    swan.starts_games = true;
    library_.emulator.apps.push_back(swan);
    const std::string first = psx() + "Cinder Atlas/Cinder Atlas (Disc 1).cue";
    serve();
    {
        auto design = show();
        started(*design);
        to_discs(*design);
        EXPECT_TRUE(mentions(*design, "PS1   PSwanStation")) << screen(*design);
        listen();
        send(*design, press(Action::confirm));
        ASSERT_TRUE(hears(*design, Cue::launch)) << screen(*design);
        EXPECT_EQ(lines(read("launch-request.txt")).front(), swan.title_id);
        EXPECT_NE(read("launch-request.txt").find(first), std::string::npos)
            << read("launch-request.txt");
    }
    // The next time ORION is open, with its files here since the library was
    // read.
    atlas.set = hui::library::read_set(atlas.path);
    atlas.remote.clear();
    ASSERT_NE(atlas.set, nullptr);
    std::filesystem::remove(dir_ + "/launch-request.txt");
    auto design = show();
    started(*design);
    to_discs(*design);
    EXPECT_TRUE(mentions(*design, "CUE")) << screen(*design);
    listen();
    send(*design, press(Action::confirm));
    ASSERT_TRUE(hears(*design, Cue::launch)) << screen(*design);
    EXPECT_NE(read("launch-request.txt").find(first), std::string::npos)
        << read("launch-request.txt");
}

// What a server has was RetroArch's to play, whatever its system: a PS2 game
// was "no core plays PS2" though PS5SX2 was there for it.
TEST_F(ConsoleRomm, AGameRetroArchHasNoCoreForStartsInItsEmulator)
{
    paired();
    hui::library::Title &atlas = folder_game({});
    library_.emulator.cores.pop_back();
    library_.emulator.systems[2].cores.clear();
    library_.emulator.systems[2].name = atlas.system = "Sony - PlayStation 2";
    library_.emulator.systems[2].short_name = "PS2";
    atlas.path = atlas.rom = dir_ + "/romm/games/ps2/Cinder Atlas.iso";
    atlas.remote = at("/api/roms/52/content/Cinder%20Atlas.iso");
    pages_[atlas.remote] = "a disc";
    hui::library::EmulatorApp sx2;
    sx2.key = "ps5sx2";
    sx2.name = "PS5SX2";
    sx2.title_id = "PPSA90131";
    sx2.root = dir_ + "/sx2";
    sx2.starts_games = true;
    library_.emulator.apps.push_back(sx2);
    serve();
    auto design = show();
    started(*design);
    to_discs(*design);
    EXPECT_TRUE(mentions(*design, "PS2   ISO   PS5SX2")) << screen(*design);
    listen();
    send(*design, press(Action::confirm));
    ASSERT_TRUE(hears(*design, Cue::launch)) << screen(*design);
    EXPECT_EQ(contents(atlas.path), "a disc");
    EXPECT_EQ(lines(read("launch-request.txt")).front(), sx2.title_id);
    EXPECT_EQ(contents(hui::orion::staged_note(dir_, sx2)), atlas.path + "\n");
}

// A server that does not number its files gives them only packed.
TEST_F(ConsoleRomm, AFolderOfAnOlderServerComesPacked)
{
    paired();
    folder_game(two_discs(), false);
    serve();
    auto design = show();
    started(*design);
    to_discs(*design);
    listen();
    send(*design, press(Action::confirm));
    ASSERT_TRUE(hears(*design, Cue::launch)) << screen(*design);
    EXPECT_EQ(in_psx(), (std::vector<std::string>{"Cinder Atlas.m3u", "Cinder Atlas/",
                                                  "Cinder Atlas/Cinder Atlas.zip"}));
    EXPECT_EQ(contents(psx() + "Cinder Atlas/Cinder Atlas.zip"), "a zip of all of it");
    ASSERT_EQ(arguments().size(), 4u);
    EXPECT_EQ(arguments()[3], psx() + "Cinder Atlas/Cinder Atlas.zip");
}

// All of it or nothing: a file that does not come is said, and those before it
// do not stay.
TEST_F(ConsoleRomm, AFolderThatDoesNotComeWholeLeavesNothing)
{
    paired();
    folder_game(two_discs());
    for (auto &[address, page] : pages_)
    {
        if (page == "the second")
            page = "HTTP 500";
    }
    serve();
    auto design = show();
    started(*design);
    to_discs(*design);
    listen();
    send(*design, press(Action::confirm));
    ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design);
    EXPECT_TRUE(says(*design, "Could not download Cinder Atlas: HTTP 500")) << screen(*design);
    EXPECT_EQ(in_psx(), std::vector<std::string>());
    EXPECT_FALSE(heard(Cue::launch));
    EXPECT_EQ(starts(), 0);
}

// Ticked on RomM's screen, then deleted: every file of it goes, which the
// question says, and it is the server's again.
TEST_F(ConsoleRomm, AFolderIsDeletedWithAllItsFiles)
{
    paired();
    const std::string list = folder_game(two_discs()).path;
    serve();
    auto design = show();
    started(*design);
    press_setting(*design, "A tab per system: tick the games");
    send(*design, press(Action::jump_next)); // past Saves, GBA
    send(*design, press(Action::jump_next));
    ASSERT_TRUE(says(*design, "Cinder Atlas")) << screen(*design);
    send(*design, press(Action::confirm));
    listen();
    send(*design, press(Action::west), 0.0f);
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    EXPECT_EQ(in_psx().size(), 6u);
    EXPECT_TRUE(context_.downloaded_games.empty()); // the library lists it
    // Somebody's own file among them is none of the game's.
    write(psx() + "Cinder Atlas/map.txt", "mine");
    send(*design, press(Action::back)); // RomM's screen
    send(*design, press(Action::back)); // Settings
    to_discs(*design);
    EXPECT_TRUE(mentions(*design, "CUE")) << screen(*design);
    context_.rescan_requested = false;
    choose(*design, "Remove…");
    pick(*design, "Delete the game file…");
    EXPECT_TRUE(says(*design, "Delete Cinder Atlas?")) << screen(*design);
    EXPECT_TRUE(mentions(*design, "Cinder Atlas (Disc 1).bin")) << screen(*design);
    EXPECT_FALSE(mentions(*design, "map.txt")) << screen(*design);
    hold_delete(*design);
    EXPECT_TRUE(heard(Cue::erase));
    EXPECT_EQ(in_psx(), (std::vector<std::string>{"Cinder Atlas/", "Cinder Atlas/map.txt"}));
    EXPECT_FALSE(context_.rescan_requested); // the library has it from the server
    // Fetched again when it is started.
    ASSERT_TRUE(says(*design, "Cinder Atlas")) << screen(*design);
    EXPECT_FALSE(mentions(*design, "CUE")) << screen(*design);
    listen();
    send(*design, press(Action::confirm));
    ASSERT_TRUE(hears(*design, Cue::launch)) << screen(*design);
    EXPECT_EQ(arguments()[3], list);
    EXPECT_EQ(in_psx().size(), 7u);
}

// What ORION 1.3 fetched, the server's archive of the folder, goes on working.
// The one file of a folder it kept under the folder's name: once that is
// deleted the game comes as the others do, for which the library is read again.
TEST_F(ConsoleRomm, AnOlderCopyOfAFolderStarts)
{
    paired();
    hui::library::Title &atlas = folder_game(two_discs());
    serve();
    for (const std::string file : {"Cinder Atlas.zip", "Cinder Atlas"})
    {
        SCOPED_TRACE(file);
        atlas.path = atlas.rom = psx() + file;
        write(atlas.path, "as it came");
        auto design = show();
        started(*design);
        to_discs(*design);
        context_.rescan_requested = false;
        listen();
        send(*design, press(Action::confirm));
        ASSERT_TRUE(hears(*design, Cue::launch)) << screen(*design);
        EXPECT_EQ(arguments()[3], atlas.path);
        EXPECT_EQ(contents(atlas.path), "as it came");
    }
    EXPECT_EQ(console_.asked("/api/roms/51"), 0);
    auto design = show();
    started(*design);
    to_discs(*design);
    context_.rescan_requested = false;
    choose(*design, "Remove…");
    pick(*design, "Delete the game file…");
    hold_delete(*design);
    EXPECT_FALSE(std::filesystem::exists(psx() + "Cinder Atlas"));
    EXPECT_TRUE(context_.rescan_requested);
}

// One whose folder cannot be made says so at once.
TEST_F(ConsoleRomm, AGameWithNowhereToGoSaysWhy)
{
    paired();
    lists({amber_, moss_, orbit_});
    hui::library::Title &amber = game("Amber Vault");
    amber.remote = at("/api/roms/7/content/Amber%20Vault.bin");
    amber.path = dir_ + "/in the way/Amber Vault.bin";
    write(dir_ + "/in the way", "a file in the folder's place");
    serve();
    auto design = show();
    started(*design);
    to_emulators(*design);
    listen();
    send(*design, press(Action::confirm));
    EXPECT_TRUE(heard(Cue::error));
    EXPECT_TRUE(shows_path(*design, "Could not download Amber Vault: cannot make the folder for ",
                           amber.path))
        << screen(*design);
    EXPECT_EQ(console_.asked(amber.remote), 0);
    EXPECT_EQ(starts(), 0);
}

// A game still on the server has no picture on the console, and the run
// for box art at the start leaves it alone: the server's own cover of it is
// fetched once the game comes into view, with the token, and kept as its
// box art.
TEST_F(ConsoleRomm, AServerGamesCoverComesFromTheServer)
{
    paired();
    lists({amber_, moss_, orbit_});
    hui::library::Title &amber = game("Amber Vault");
    amber.remote = at("/api/roms/7/content/Amber%20Vault.bin");
    amber.remote_cover = at("/assets/romm/resources/roms/1/7/cover/big.png");
    std::filesystem::remove(amber.path);
    const std::string picture = std::string("\x89PNG\r\n\x1a\n", 8) + "the server's cover";
    pages_[amber.remote_cover] = picture;
    serve();
    auto design = show();
    const std::string kept = dir_ + "/art/Nintendo - Game Boy Advance/Amber Vault.png";
    const auto shown = [&]()
    {
        for (const hui::library::NewIcon &icon : context_.new_icons)
        {
            if (icon.id == amber.id && icon.path == kept)
                return true;
        }
        return false;
    };
    // The run of the start has asked about the four games on the console.
    ASSERT_TRUE(until(*design, [&]() { return lines(read("art/tried.txt")).size() == 4; }))
        << read("art.txt");
    EXPECT_EQ(console_.asked(amber.remote_cover), 0);
    to_emulators(*design);
    ASSERT_TRUE(until(*design, shown)) << read("art.txt");
    EXPECT_EQ(contents(kept), picture);
    EXPECT_EQ(asked_with_token(amber.remote_cover), 1);
}

// Of the games that came into view every cover is fetched first; the backs
// of their cases come after. Taken game by game, the last cover in view
// waited for the backs of all before it. A game with neither is not asked
// for again at the next start.
TEST_F(ConsoleRomm, EveryCoverComesBeforeTheBacksOfTheCases)
{
    paired();
    lists({amber_, moss_, orbit_});
    const std::string psp = "Sony - PlayStation Portable";
    const std::string picture = std::string("\x89PNG\r\n\x1a\n", 8) + "the server's cover";
    const std::vector<std::string> names = {"Dusk Harbour", "Cinder Atlas", "Brass Meridian"};
    for (const std::string &name : names)
    {
        hui::library::Title &title = game(name.c_str());
        title.system = psp;
        title.remote = at("/api/roms/21/content/" + name + ".bin");
        title.remote_cover = at("/covers/" + name + ".png");
        std::filesystem::remove(title.path);
        if (name != names.back())
            pages_[title.remote_cover] = picture;
    }
    serve();
    auto design = show();
    ASSERT_TRUE(until(*design, [&]() { return !read("art/tried.txt").empty(); }));
    const auto to_the_three = [&]()
    {
        to_emulators(*design);
        for (int i = 0; i < 3; ++i) // GBA, SNES, PS1, PSP
            next_system(*design);
        EXPECT_TRUE(says(*design, "Dusk Harbour")) << screen(*design);
    };
    to_the_three();
    const auto asked_for_backs = [&]()
    {
        const std::string tried = read("art/tried-full.txt");
        return tried.find(game("Dusk Harbour").id) != std::string::npos &&
               tried.find(game("Cinder Atlas").id) != std::string::npos;
    };
    ASSERT_TRUE(until(*design, asked_for_backs)) << read("art.txt");
    std::size_t last_cover = 0;
    std::size_t first_back = 0;
    const std::vector<StandInConsole::Request> asked = console_.requests();
    for (std::size_t i = 0; i < asked.size(); ++i)
    {
        if (asked[i].url.find("/covers/") != std::string::npos)
            last_cover = i;
        if (first_back == 0 && asked[i].url.find("system=Sony") != std::string::npos &&
            asked[i].url.find("kind=back") != std::string::npos)
            first_back = i;
    }
    EXPECT_GT(last_cover, 0u);
    EXPECT_GT(first_back, last_cover);
    EXPECT_EQ(contents(dir_ + "/art/" + psp + "/Cinder Atlas.png"), picture);

    // The next start: the two with a cover have it, the third is left alone.
    const std::string third = game("Brass Meridian").remote_cover;
    EXPECT_EQ(console_.asked(third), 1);
    design = show();
    to_the_three();
    send(*design, idle(), 3.0f);
    EXPECT_EQ(console_.asked(third), 1);
}

// A search for box art over the whole library gives way to a game from RomM
// and goes on once that is here, with the backs of the cases too: they were
// not asked for again until ORION's next start.
TEST_F(ConsoleRomm, ASearchForBoxArtGivesWayToAGameAndGoesOn)
{
    paired();
    lists({amber_, moss_, orbit_});
    pages_[at("/api/roms/8/content/")] = "the game, from the server";
    slow_ = std::string(hui::orion::ArtFetcher::kBase); // the first place it asks
    serve();
    held_->store(true); // the search starts with ORION
    auto design = show();
    Hold hold(held_);
    ASSERT_TRUE(until(*design, [&]() { return console_.asked(slow_) > 0; }));
    download_ticked(*design, 1); // Moss Engine: the other one is on the console
    ASSERT_TRUE(until(*design, [&]() { return console_.asked("/api/roms/8/content/") > 0; }))
        << screen(*design);
    hold.release();
    // The five games for an emulator have no box art, and three of the
    // console's own come in a case.
    const auto asked_for_all = [&]()
    {
        return lines(read("art/tried.txt")).size() == std::size(hui::testing::kSceneGames) &&
               lines(read("art/tried-full.txt")).size() == 3;
    };
    EXPECT_TRUE(until(*design, asked_for_all)) << read("art/tried.txt") << "backs:\n"
                                               << read("art/tried-full.txt");
}

// The covers of the games in view are few, and are not asked for again: they
// come to their end beside a game. A download cut them off for good.
TEST_F(ConsoleRomm, TheCoversInViewComeBesideAGame)
{
    paired();
    lists({amber_, moss_, orbit_});
    const std::string psp = "Sony - PlayStation Portable";
    const std::vector<std::string> names = {"Dusk Harbour", "Cinder Atlas", "Brass Meridian"};
    for (const std::string &name : names)
    {
        hui::library::Title &title = game(name.c_str());
        title.system = psp;
        title.remote = at("/api/roms/21/content/" + name + ".bin");
        title.remote_cover = at("/covers/" + name + ".png");
        std::filesystem::remove(title.path);
        pages_[title.remote_cover] = std::string("\x89PNG\r\n\x1a\n", 8) + name;
    }
    pages_[at("/api/roms/8/content/")] = "the game, from the server";
    slow_ = at("/covers/");
    serve();
    auto design = show();
    Hold hold(held_);
    // The search of the start is over: it asks about the games here.
    ASSERT_TRUE(until(*design, [&]() { return !read("art/tried-full.txt").empty(); }));
    to_emulators(*design);
    for (int i = 0; i < 3; ++i) // GBA, SNES, PS1, PSP
        next_system(*design);
    ASSERT_TRUE(until(*design, [&]() { return console_.asked("/covers/") > 0; }))
        << screen(*design);
    download_ticked(*design, 1);
    ASSERT_TRUE(until(*design, [&]() { return console_.asked("/api/roms/8/content/") > 0; }))
        << screen(*design);
    hold.release();
    const auto all_here = [&]()
    {
        return std::all_of(
            names.begin(), names.end(), [&](const std::string &name)
            { return std::filesystem::exists(dir_ + "/art/" + psp + "/" + name + ".png"); });
    };
    EXPECT_TRUE(until(*design, all_here)) << read("art.txt");
}

// The drive they are kept on is pulled out as they come, and is plugged in again:
// they are still in view, and are asked for once more.
TEST_F(ConsoleRomm, TheCoversInViewComeOnceTheirDriveIsBack)
{
    paired();
    lists({amber_, moss_, orbit_});
    library_.drives_root = dir_ + "/console";
    const std::string slot = library_.drives_root + "/mnt/usb0";
    write(slot + "/ORION/art/readme.txt", "box art");
    hui::library::Title &dusk = game("Dusk Harbour");
    dusk.remote = at("/api/roms/21/content/Dusk Harbour.bin");
    dusk.remote_cover = at("/covers/Dusk Harbour.png");
    std::filesystem::remove(dusk.path);
    const std::string cover = dusk.remote_cover;
    const std::string picture = std::string("\x89PNG\r\n\x1a\n", 8) + "the server's cover";
    pages_[cover] = picture;
    slow_ = cover;
    serve();
    hui::orion::LibraryPrefs prefs;
    prefs.art_dir = slot + "/ORION/art";
    auto design = show(prefs);
    Hold hold(held_);
    started(*design);
    write(dir_ + "/drives-space.txt", "/mnt/usb0\t64000000000\t60000000000\n");
    send(*design, idle(), 1.0f); // it is read
    // The search of the start is over: it asks about the games here.
    ASSERT_TRUE(until(*design, [&]() { return !read("art/tried-full.txt").empty(); }));
    to_emulators(*design);
    for (int i = 0; i < 3; ++i) // GBA, SNES, PS1, PSP
        next_system(*design);
    ASSERT_TRUE(until(*design, [&]() { return console_.asked(cover) == 1; })) << screen(*design);
    std::filesystem::rename(slot, dir_ + "/pulled out");
    std::filesystem::create_directory(slot);
    listen();
    hold.release();
    ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design);
    wait_a_while(*design);
    EXPECT_EQ(console_.asked(cover), 1);
    context_.rescan_requested = false;
    std::filesystem::remove(slot);
    std::filesystem::rename(dir_ + "/pulled out", slot);
    ASSERT_TRUE(until(*design, [&]() { return context_.rescan_requested; })) << screen(*design);
    wait_a_while(*design);
    EXPECT_EQ(console_.asked(cover), 1); // it may be on the drive
    context_.rescan_requested = false;
    const std::string kept = slot + "/ORION/art/Sony - PlayStation Portable/Dusk Harbour.png";
    ASSERT_TRUE(until(*design, [&]() { return std::filesystem::exists(kept); })) << screen(*design);
    EXPECT_EQ(contents(kept), picture);
}

// A test program's shortcut to Browse RomM games ends where the buttons do.
TEST_F(ConsoleRomm, AShortcutOpensTheListOfGames)
{
    paired();
    lists({moss_});
    serve();
    const auto shown = [&](hui::app::Concept &design)
    {
        send(design, idle(), 2.0f);
        send(design, press(Action::jump_next), 1.0f); // past Saves, to GBA
        // RomM's screen alone: the library behind it may be copying pictures.
        const std::string all = screen(design);
        return all.substr(std::min(all.rfind(" | RomM | "), all.size()));
    };
    auto design = show();
    started(*design);
    press_setting(*design, "A tab per system: tick the games");
    const std::string asked = shown(*design);
    EXPECT_NE(asked.find("Moss Engine"), std::string::npos) << asked;
    auto other = show();
    started(*other);
    context_.go_to = "romm-games";
    EXPECT_EQ(shown(*other), asked);
}

// The games ticked in Browse RomM games come one after another, into
// ORION's folder for them, and the app is told which the library does not
// list yet.
TEST_F(ConsoleRomm, TickedGamesComeOneAfterAnother)
{
    paired();
    const RommGame pale = listed(10, "gba", "Pale Signal", "Pale Signal.gba");
    lists({moss_, pale});
    pages_[at("/api/roms/8/content/")] = "moss engine";
    pages_[at("/api/roms/10/content/")] = "pale signal";
    serve();
    auto design = show();
    started(*design);
    download_ticked(*design, 2);
    EXPECT_TRUE(says(*design, "Downloading 2 games from RomM")) << screen(*design);
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    EXPECT_TRUE(says(*design, "2 games downloaded from RomM")) << screen(*design);
    // How much room is left is asked once more (Settings, on the way to
    // RomM's screen, did too): after the last of them, not after each.
    EXPECT_TRUE(until(*design, [&]() { return starts() == 2; }));
    send(*design, idle(), 1.0f);
    EXPECT_EQ(starts(), 2);
    EXPECT_EQ(read("launch-request.txt"), "@space\n");
    const std::string folder = dir_ + "/romm/games/gba/";
    EXPECT_EQ(contents(folder + "Moss Engine.gba"), "moss engine");
    EXPECT_EQ(contents(folder + "Pale Signal.gba"), "pale signal");
    EXPECT_EQ(asked_with_token(at("/api/roms/8/content/Moss%20Engine.gba")), 1);
    EXPECT_EQ(asked_with_token(at("/api/roms/10/content/Pale%20Signal.gba")), 1);
    ASSERT_EQ(context_.downloaded_games.size(), 2u);
    EXPECT_EQ(context_.downloaded_games[0].first, folder + "Moss Engine.gba");
    EXPECT_EQ(context_.downloaded_games[0].second, "Moss Engine");
    EXPECT_EQ(context_.downloaded_games[1].second, "Pale Signal");
    // The next ones are counted for themselves.
    std::filesystem::remove_all(dir_ + "/romm/games");
    send(*design, press(Action::back)); // out of RomM's screen
    download_ticked(*design, 1);
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    EXPECT_TRUE(says(*design, "1 game downloaded from RomM")) << screen(*design);
}

// Ticked games that did not come are told of once the last one is done. The
// note said that every one was downloaded, in place of the one with the
// reason. Activity has it.
TEST_F(ConsoleRomm, TickedGamesThatDoNotComeAreNotCounted)
{
    paired();
    lists({moss_, listed(10, "gba", "Pale Signal", "Pale Signal.gba")});
    const std::string moss = at("/api/roms/8/content/");
    const std::string pale = at("/api/roms/10/content/");
    for (const bool first : {false, true})
    {
        context_.downloaded_games.clear();
        pages_[moss] = first ? "moss engine" : "HTTP 500";
        pages_[pale] = first ? "HTTP 503" : "pale signal";
        serve();
        auto design = show();
        download_ticked(*design, 2);
        ASSERT_TRUE(wait_for(*design, "1 of 2 games downloaded from RomM: Activity (L3) shows"))
            << screen(*design);
        // The one that failed is heard, and the end where it comes later.
        EXPECT_EQ(times(Cue::error), first ? 1 : 2);
        EXPECT_FALSE(heard(Cue::saved)); // nothing that says all is well
        ASSERT_EQ(context_.downloaded_games.size(), 1u);
        EXPECT_EQ(context_.downloaded_games[0].second, first ? "Moss Engine" : "Pale Signal");
        send(*design, press(Action::l3));
        EXPECT_TRUE(says(*design, first ? "Could not download Pale Signal: HTTP 503"
                                        : "Could not download Moss Engine: HTTP 500"))
            << screen(*design);
        EXPECT_TRUE(says(*design, first ? "Downloaded Moss Engine from RomM"
                                        : "Downloaded Pale Signal from RomM"))
            << screen(*design);
        std::filesystem::remove_all(dir_ + "/romm/games");
    }
    // None of them.
    pages_[moss] = pages_[pale] = "HTTP 500";
    context_.downloaded_games.clear();
    serve();
    auto design = show();
    download_ticked(*design, 2);
    ASSERT_TRUE(wait_for(*design, "0 of 2 games downloaded from RomM: Activity (L3) shows"))
        << screen(*design);
    EXPECT_FALSE(heard(Cue::saved));
    EXPECT_TRUE(context_.downloaded_games.empty());
    // And one alone says why itself. The count starts anew.
    send(*design, press(Action::back)); // out of RomM's screen
    download_ticked(*design, 1);
    ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design);
    send(*design, idle(), 1.0f);
    EXPECT_TRUE(says(*design, "Could not download Moss Engine: HTTP 500")) << screen(*design);
    EXPECT_FALSE(heard(Cue::saved));
}

// Notes are read over RomM's screen, each to its end: the count of the next
// game's bytes, which comes twice a second, took the place of all of them. The
// count stays under the screen, whose rows say what is coming.
TEST_F(ConsoleRomm, ANoteIsReadBeforeTheCountGoesOn)
{
    paired();
    lists({moss_, listed(10, "gba", "Pale Signal", "Pale Signal.gba")});
    pages_[at("/api/roms/8/content/")] = "HTTP 500";
    pages_[at("/api/roms/10/content/")] = "pale signal";
    slow_ = at("/api/roms/10/content/");
    serve();
    auto design = show();
    Hold hold(held_);
    download_ticked(*design, 2);
    EXPECT_EQ(said(*design).back(), "Downloading 2 games from RomM") << screen(*design);
    const std::string failed = "Could not download Moss Engine: HTTP 500";
    ASSERT_TRUE(wait_for(*design, failed)) << screen(*design);
    ASSERT_TRUE(
        until(*design, [&]() { return row_of(*design, "Pale Signal") == "Downloading, 1 KB"; }))
        << screen(*design);
    send(*design, idle(), 3.5f);
    EXPECT_EQ(said(*design).back(), failed) << screen(*design);
    // Read: the count is there again, under RomM's screen and then without it.
    send(*design, idle(), 3.0f);
    const std::string count = "Downloading Pale Signal from RomM";
    EXPECT_FALSE(says(*design, failed)) << screen(*design);
    EXPECT_TRUE(shows(*design, count)) << screen(*design);
    EXPECT_FALSE(said(*design).back().starts_with(count)) << screen(*design);
    send(*design, press(Action::back));
    send(*design, idle(), 1.0f);
    EXPECT_TRUE(said(*design).back().starts_with(count)) << screen(*design);
    // And news takes its place at once, over what is open by then.
    send(*design, press(Action::r3));
    hold.release();
    const std::string news = "1 of 2 games downloaded from RomM: Activity (L3) shows";
    ASSERT_TRUE(wait_for(*design, news)) << screen(*design);
    EXPECT_TRUE(said(*design).back().starts_with(news)) << screen(*design);
}

// A note over RomM's screen lay on its heading and left the rest of a word
// beside it. It stands next to the heading and the line that counts the
// games, whole: a long one in more lines.
TEST_F(ConsoleRomm, ANoteStandsBesideRommsHeading)
{
    const std::string name = "Moss Engine and the Thousand Lanterns of the Northern Shore";
    paired();
    lists({listed(8, "gba", name, "Moss Engine.gba"),
           listed(10, "gba", "Pale Signal", "Pale Signal.gba")});
    pages_[at("/api/roms/8/content/")] = "HTTP 500";
    pages_[at("/api/roms/10/content/")] = "pale signal";
    slow_ = at("/api/roms/10/content/");
    serve();
    auto design = show();
    Hold hold(held_);
    // Where the text that begins like this starts and ends; it is drawn last.
    const auto spans = [&](std::string_view start, const hui::ui::FontRef &face, float size)
    {
        std::pair<float, float> found{0.0f, 0.0f};
        for (const Placed &one : placed(*design))
        {
            if (one.text.starts_with(start))
                found = {one.x, one.x + face.measure(one.text, size)};
        }
        return found;
    };
    const auto heading_end = [&]()
    {
        return std::max(spans("RomM", fonts_.display, 34.0f).second,
                        spans("Not on the console", fonts_.regular, 22.0f).second);
    };
    download_ticked(*design, 2);
    send(*design, idle(), 0.5f);
    const auto [from, to] = spans("Downloading 2 games from RomM", fonts_.semibold, 24.0f);
    ASSERT_GT(from, 0.0f) << screen(*design);
    ASSERT_GT(heading_end(), 700.0f);
    EXPECT_GT(from - 60.0f, heading_end() + 20.0f);
    EXPECT_LT(to, 1884.0f);
    ASSERT_TRUE(wait_for(*design, "Could not download Moss Engine")) << screen(*design);
    const std::vector<std::string> all = said(*design);
    ASSERT_GT(all.size(), 2u);
    EXPECT_EQ(all[all.size() - 2] + " " + all.back(), "Could not download " + name + ": HTTP 500");
    for (const std::string &line : {all[all.size() - 2], all.back()})
    {
        const auto [left, right] = spans(line, fonts_.semibold, 24.0f);
        EXPECT_GT(left - 60.0f, heading_end() + 20.0f) << line;
        EXPECT_LT(right, 1884.0f) << line;
    }
}

// How far a download is shows at the corner of Settings too. A note that
// reaches so far has the place for as long as it is up.
TEST_F(ConsoleRomm, ADownloadsBadgeGivesWayToALongNote)
{
    const std::string name = "Moss Engine and the Thousand Lanterns of the Northern Shore";
    const std::string other = "Pale Signal, or How the Lighthouse Keeper Lost His Way Home";
    paired();
    lists({listed(8, "gba", name, "Moss Engine.gba"), listed(10, "gba", other, "Pale Signal.gba")});
    pages_[at("/api/roms/8/content/")] = "HTTP 500";
    pages_[at("/api/roms/10/content/")] = "pale signal";
    slow_ = at("/api/roms/10/content/");
    serve();
    auto design = show();
    Hold hold(held_);
    // Where it is said: on the card in the middle, in the library's line at
    // the right, on Settings' badge at the right.
    const auto places = [&]()
    {
        std::string all;
        for (const Placed &one : placed(*design))
        {
            if (one.text.starts_with("Downloading Pale Signal"))
                all += one.x < 960.0f ? "card " : one.y > 100.0f ? "line " : "badge ";
        }
        return all;
    };
    download_ticked(*design, 2);
    const std::string failed = "Could not download " + name + ": HTTP 500";
    // (On RomM's screen it stands beside the heading, in two lines.)
    ASSERT_TRUE(wait_for(*design, "Could not download Moss Engine")) << screen(*design);
    send(*design, press(Action::back));
    send(*design, idle(), 1.0f);
    ASSERT_TRUE(says(*design, failed)) << screen(*design);
    EXPECT_EQ(places(), "") << screen(*design);
    send(*design, press(Action::r3));
    send(*design, idle(), 1.0f);
    ASSERT_TRUE(says(*design, "Sections")) << screen(*design);
    ASSERT_TRUE(says(*design, failed)) << screen(*design);
    EXPECT_EQ(places(), "") << screen(*design);
    // Once it is read the badge is there, and alone: the card that counts in
    // the library looked out over the top edge of Settings.
    // (The library's line at the right is under the sheet.)
    ASSERT_TRUE(until(*design, [&]() { return places().ends_with("badge "); })) << screen(*design);
    send(*design, idle(), 1.5f);
    EXPECT_EQ(places(), "line badge ") << screen(*design);
    send(*design, press(Action::back));
    send(*design, idle(), 1.0f);
    EXPECT_EQ(places(), "card ") << screen(*design);
    // RomM's screen has it at the game's row.
    press_setting(*design, "A tab per system: tick the games");
    send(*design, idle(), 1.0f);
    ASSERT_TRUE(says(*design, "RomM")) << screen(*design);
    EXPECT_EQ(places().find("card"), std::string::npos) << screen(*design);
    // A title's details leave it room, and it stands there.
    send(*design, press(Action::back));
    send(*design, press(Action::back));
    choose(*design, "Details…");
    send(*design, idle(), 1.0f);
    ASSERT_TRUE(says(*design, "Play history")) << screen(*design);
    EXPECT_EQ(places(), "card ") << screen(*design);
    for (const Placed &one : placed(*design))
    {
        if (one.text.starts_with("Downloading Pale Signal"))
            EXPECT_LT(one.x + fonts_.semibold.measure(one.text, 24.0f), 1240.0f - 28.0f);
    }
}

// How much of a game has come is what changes: Settings' badge leaves out
// the end of a long name, and not that.
TEST_F(ConsoleRomm, HowMuchHasComeIsReadPastALongName)
{
    std::string name = "Moss Engine";
    for (int more = 0; more < 12; ++more)
        name += " and the Lanterns";
    paired();
    lists({listed(8, "gba", name, "Moss Engine.gba")});
    pages_[at("/api/roms/8/content/")] = "moss engine";
    slow_ = at("/api/roms/8/content/");
    serve();
    auto design = show();
    Hold hold(held_);
    download_ticked(*design, 1);
    send(*design, press(Action::back));
    send(*design, press(Action::r3));
    send(*design, idle(), 8.0f); // the note that it began has been read
    ASSERT_TRUE(says(*design, "Sections")) << screen(*design);
    int badges = 0;
    for (const Placed &one : placed(*design))
    {
        if (!one.text.starts_with("Downloading Moss Engine") || one.x < 960.0f || one.y > 100.0f)
            continue;
        ++badges;
        EXPECT_TRUE(one.text.ends_with("... from RomM  ·  0 MB")) << one.text;
        EXPECT_LT(one.x + fonts_.regular.measure(one.text, 18.0f), 1856.5f);
    }
    EXPECT_EQ(badges, 1) << screen(*design);
}

// The badge is as wide as its words where there is room for them.
TEST_F(ConsoleRomm, TheBadgeOverSettingsGrowsWithItsWords)
{
    const std::string name = "Moss Engine and the Lanterns of Harbour Street";
    paired();
    lists({listed(8, "gba", name, "Moss Engine.gba")});
    pages_[at("/api/roms/8/content/")] = "moss engine";
    slow_ = at("/api/roms/8/content/");
    serve();
    auto design = show();
    Hold hold(held_);
    download_ticked(*design, 1);
    send(*design, press(Action::back));
    send(*design, press(Action::r3));
    send(*design, idle(), 8.0f); // the note that it began has been read
    ASSERT_TRUE(says(*design, "Sections")) << screen(*design);
    // At the top right of Settings, over the library's own line.
    std::vector<std::string> badges;
    for (const Placed &one : placed(*design))
    {
        if (one.text.starts_with("Downloading Moss Engine") && one.x > 960.0f && one.y < 100.0f)
            badges.push_back(one.text);
    }
    EXPECT_EQ(badges, std::vector<std::string>{"Downloading " + name + " from RomM  ·  0 MB"});
}

// In the library a card counts what comes from a server. The line at the
// right says what goes on, and not the same once more beside it.
TEST_F(ConsoleRomm, ADownloadIsCountedInOnePlace)
{
    paired();
    lists({moss_});
    pages_[at("/api/roms/8/content/")] = "moss engine";
    slow_ = at("/api/roms/8/content/");
    serve();
    auto design = show();
    Hold hold(held_);
    const auto heights = [&]()
    {
        std::vector<long> all;
        for (const Placed &one : placed(*design))
        {
            if (one.text.starts_with("Downloading Moss Engine from RomM"))
                all.push_back(std::lround(one.y));
        }
        return all;
    };
    download_ticked(*design, 1);
    send(*design, press(Action::back));
    ASSERT_TRUE(until(*design, [&]() { return shows(*design, "Downloading Moss Engine"); }))
        << screen(*design);
    send(*design, idle(), 7.0f); // the note that it began has been read
    EXPECT_EQ(heights(), (std::vector<long>{71})) << screen(*design);
    // A note has the card for a while: the line says it.
    choose(*design, "Hide this title");
    ASSERT_TRUE(mentions(*design, "Ciel Ouvert")) << screen(*design);
    EXPECT_EQ(heights(), (std::vector<long>{105})) << screen(*design);
}

// Circle held shuts RomM's screen and no more (it closed ORION too), and
// Activity (L3) opens over it: under it, only its buttons were there.
TEST_F(ConsoleRomm, ItsScreenIsShutByItselfAndActivityLiesOverIt)
{
    paired();
    lists({moss_});
    serve();
    auto design = show();
    press_setting(*design, "A tab per system: tick the games");
    send(*design, press(Action::jump_next)); // past Saves, to GBA
    ASSERT_TRUE(says(*design, "Moss Engine")) << screen(*design);
    send(*design, press(Action::l3));
    EXPECT_GT(height(*design, "Clear finished"), height(*design, "Moss Engine")) << screen(*design);
    hold_circle(*design);
    EXPECT_FALSE(says(*design, "Clear finished")) << screen(*design);
    EXPECT_TRUE(says(*design, "Moss Engine")) << screen(*design);
    hold_circle(*design);
    EXPECT_FALSE(says(*design, "Moss Engine")) << screen(*design);
    EXPECT_FALSE(context_.exit_requested);
}

// A ticked game with nowhere to go (its folder cannot be made) is one that did
// not come, the last one too: nothing said so, and the note at the end did not
// come either.
TEST_F(ConsoleRomm, ATickedGameWithNowhereToGoIsToldOf)
{
    paired();
    lists({moss_, orbit_});
    pages_[at("/api/roms/8/content/")] = "moss engine";
    pages_[at("/api/roms/9/content/")] = "quiet orbit";
    serve();
    for (const bool last : {false, true})
    {
        std::filesystem::remove_all(dir_ + "/romm/games");
        write(dir_ + "/romm/games/" + (last ? "snes" : "gba"), "a file in the folder's place");
        context_.downloaded_games.clear();
        auto design = show();
        press_setting(*design, "A tab per system: tick the games");
        for (int i = 0; i < 2; ++i) // GBA, then SNES
        {
            send(*design, press(Action::jump_next));
            send(*design, press(Action::confirm));
        }
        listen();
        send(*design, press(Action::west), 0.0f);
        ASSERT_TRUE(wait_for(*design, "1 of 2 games downloaded from RomM: Activity (L3) shows"))
            << screen(*design);
        EXPECT_TRUE(heard(Cue::error));
        EXPECT_FALSE(heard(Cue::saved));
        ASSERT_EQ(context_.downloaded_games.size(), 1u);
        EXPECT_EQ(context_.downloaded_games[0].second, last ? "Moss Engine" : "Quiet Orbit");
        send(*design, press(Action::l3));
        // With the reason: there was only that it had not come.
        EXPECT_TRUE(shows_path(
            *design, std::string("Could not download ") + (last ? "Quiet Orbit" : "Moss Engine"),
            std::string(": cannot make the folder for ") + dir_ + "/romm/games/" +
                (last ? "snes/Quiet Orbit.sfc" : "gba/Moss Engine.gba")))
            << screen(*design);
    }
    // One alone says so itself.
    std::filesystem::remove_all(dir_ + "/romm/games");
    write(dir_ + "/romm/games/gba", "a file in the folder's place");
    auto design = show();
    download_ticked(*design, 1);
    ASSERT_TRUE(wait_for(*design, "Could not download Moss Engine: cannot make the folder for "))
        << screen(*design);
    EXPECT_EQ(times(Cue::error), 1);
    EXPECT_EQ(row_of(*design, "Moss Engine"), "1 KB"); // on its way no more
}

// How much room is left is asked for once they have all ended, also where one
// between two others could not even begin.
TEST_F(ConsoleRomm, TheSpaceIsAskedForAfterTheLastOfThem)
{
    paired();
    lists({moss_, orbit_, listed(10, "gba", "Pale Signal", "Pale Signal.gba")});
    pages_[at("/api/roms/8/content/")] = "moss engine";
    pages_[at("/api/roms/10/content/")] = "pale signal";
    serve();
    write(dir_ + "/romm/games/snes", "a file in the folder's place");
    auto design = show();
    started(*design);
    press_setting(*design, "A tab per system: tick the games");
    ASSERT_TRUE(until(*design, [&]() { return starts() == 1; })); // Settings, on the way here
    send(*design, press(Action::jump_next));                      // GBA: both of them
    send(*design, press(Action::confirm));
    send(*design, nav(Direction::down));
    send(*design, press(Action::confirm));
    send(*design, press(Action::jump_next)); // SNES
    send(*design, press(Action::confirm));
    send(*design, press(Action::west), 0.0f);
    ASSERT_TRUE(wait_for(*design, "2 of 3 games downloaded from RomM")) << screen(*design);
    wait_a_while(*design);
    EXPECT_EQ(starts(), 2);
}

// A game on its way, or behind one that is, cannot be ticked again, nor when
// RomM's screen was left and is back. It came twice, and was counted twice.
TEST_F(ConsoleRomm, AGameOnItsWayIsNotTickedAgain)
{
    paired();
    lists({moss_, listed(10, "gba", "Pale Signal", "Pale Signal.gba")});
    const std::string moss = at("/api/roms/8/content/Moss%20Engine.gba");
    const std::string pale = at("/api/roms/10/content/Pale%20Signal.gba");
    pages_[moss] = "moss engine";
    pages_[pale] = "pale signal";
    slow_ = moss;
    serve();
    auto design = show();
    Hold hold(held_);
    download_ticked(*design, 2);
    for (const bool back : {false, true})
    {
        if (back)
        {
            send(*design, press(Action::back)); // out of RomM's screen
            press_setting(*design, "A tab per system: tick the games");
            send(*design, press(Action::jump_next));
            send(*design, nav(Direction::down));
        }
        EXPECT_EQ(row_of(*design, "Moss Engine"), "Downloading, 1 KB") << back;
        EXPECT_EQ(row_of(*design, "Pale Signal"), "Waiting, 1 KB") << back;
        expect_not_taken(*design); // Pale Signal
        send(*design, nav(Direction::up));
        expect_not_taken(*design); // Moss Engine
        send(*design, nav(Direction::down));
    }
    listen();
    hold.release();
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    EXPECT_TRUE(says(*design, "2 games downloaded from RomM")) << screen(*design);
    EXPECT_EQ(asked_with_token(moss), 1);
    EXPECT_EQ(asked_with_token(pale), 1);
    EXPECT_EQ(context_.downloaded_games.size(), 2u);
    EXPECT_EQ(row_of(*design, "Moss Engine"), "Downloaded, 1 KB");
    EXPECT_EQ(row_of(*design, "Pale Signal"), "Downloaded, 1 KB");
    expect_not_taken(*design);
}

// One that did not come can be ticked again where it is, while the others are
// still on their way.
TEST_F(ConsoleRomm, AGameThatDidNotComeIsTickedAgain)
{
    paired();
    lists({moss_, listed(10, "gba", "Pale Signal", "Pale Signal.gba")});
    const std::string moss = at("/api/roms/8/content/Moss%20Engine.gba");
    const std::string pale = at("/api/roms/10/content/Pale%20Signal.gba");
    pages_[moss] = "HTTP 500";
    pages_[pale] = "pale signal";
    slow_ = pale;
    serve();
    auto design = show();
    Hold hold(held_);
    download_ticked(*design, 2);
    ASSERT_TRUE(until(*design, [&]() { return row_of(*design, "Moss Engine") == "1 KB"; }))
        << screen(*design);
    EXPECT_EQ(row_of(*design, "Pale Signal"), "Downloading, 1 KB");
    send(*design, nav(Direction::up));
    send(*design, press(Action::confirm));
    send(*design, press(Action::west), 0.0f);
    EXPECT_TRUE(played(Cue::select));
    EXPECT_TRUE(says(*design, "Downloading 1 game from RomM")) << screen(*design);
    EXPECT_EQ(row_of(*design, "Moss Engine"), "Waiting, 1 KB");
    listen();
    hold.release();
    ASSERT_TRUE(wait_for(*design, "1 of 3 games downloaded from RomM: Activity (L3) shows"))
        << screen(*design);
    EXPECT_EQ(asked_with_token(moss), 2);
    EXPECT_EQ(asked_with_token(pale), 1);
}

// The game that is on its way to be started is not one of the ticked ones,
// which wait for it.
TEST_F(ConsoleRomm, AGameFetchedToStartIsNotCountedWithTheTicked)
{
    paired();
    lists({amber_, moss_});
    hui::library::Title &amber = game("Amber Vault");
    amber.remote = at("/api/roms/7/content/Amber%20Vault.bin");
    std::filesystem::remove(amber.path);
    pages_[amber.remote] = "HTTP 500";
    pages_[at("/api/roms/8/content/")] = "moss engine";
    slow_ = amber.remote;
    serve();
    auto design = show();
    Hold hold(held_);
    started(*design);
    to_emulators(*design);
    send(*design, press(Action::confirm));
    ASSERT_TRUE(wait_for(*design, "Downloading Amber Vault from RomM")) << screen(*design);
    send(*design, idle(), 1.0f); // on the card, its count takes the note's place at once
    EXPECT_TRUE(said(*design).back().starts_with("Downloading Amber Vault from RomM  ·  "))
        << screen(*design);
    press_setting(*design, "A tab per system: tick the games");
    send(*design, press(Action::jump_next)); // past Saves, to GBA
    send(*design, nav(Direction::down));     // past Amber Vault
    send(*design, press(Action::confirm));
    listen();
    send(*design, press(Action::west), 0.0f);
    hold.release();
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    EXPECT_TRUE(says(*design, "1 game downloaded from RomM")) << screen(*design);
    EXPECT_TRUE(heard(Cue::error)); // Amber Vault's
    EXPECT_FALSE(heard(Cue::launch));
}

// It is on its way all the same, and cannot be ticked meanwhile.
TEST_F(ConsoleRomm, AGameFetchedToStartIsNotTicked)
{
    paired();
    lists({amber_, moss_});
    hui::library::Title &amber = game("Amber Vault");
    amber.remote = at("/api/roms/7/content/Amber%20Vault.bin");
    amber.path = amber.rom = dir_ + "/romm/games/gba/Amber Vault.bin";
    pages_[amber.remote] = "the game, from the server";
    slow_ = amber.remote;
    serve();
    auto design = show();
    Hold hold(held_);
    started(*design);
    to_emulators(*design);
    send(*design, press(Action::confirm));
    ASSERT_TRUE(wait_for(*design, "Downloading Amber Vault from RomM")) << screen(*design);
    press_setting(*design, "A tab per system: tick the games");
    send(*design, press(Action::jump_next)); // past Saves, to GBA
    EXPECT_EQ(row_of(*design, "Amber Vault"), "Downloading, 1 KB");
    EXPECT_EQ(row_of(*design, "Moss Engine"), "1 KB");
    expect_not_taken(*design);
    listen();
    hold.release();
    ASSERT_TRUE(hears(*design, Cue::launch)) << screen(*design);
    EXPECT_EQ(asked_with_token(amber.remote), 1);
    EXPECT_EQ(contents(amber.path), "the game, from the server");
}

// A game fetched from the server and deleted since is offered there again
// at once, with no scan in between, and is on its tabs again when it has
// come. It was said to be on the console, and stayed away once fetched.
TEST_F(ConsoleRomm, ADeletedGameIsFetchedAgainAtOnce)
{
    paired();
    lists({moss_});
    pages_[at("/api/roms/8/content/")] = "moss engine, again";
    serve();
    hui::library::Title moss = game("Amber Vault"); // beside it, on the same shelf
    moss.name = "Moss Engine";
    moss.path = moss.rom = dir_ + "/romm/games/gba/Moss Engine.gba";
    moss.id = hui::library::rom_id(moss.path);
    write(moss.path, "moss engine");
    library_.titles.push_back(moss);
    library_.emulator.systems.front().games = 2;
    auto design = show();
    started(*design);
    to_emulators(*design);
    EXPECT_EQ(on_row(*design, "GBA"), 2);
    send(*design, nav(Direction::right));
    choose(*design, "Remove…");
    pick(*design, "Delete the game file…");
    EXPECT_TRUE(says(*design, "Delete Moss Engine?")) << screen(*design);
    hold_delete(*design);
    EXPECT_TRUE(heard(Cue::erase));
    EXPECT_FALSE(std::filesystem::exists(moss.path));
    EXPECT_EQ(on_row(*design, "GBA"), 1);
    EXPECT_TRUE(context_.rescan_requested); // for the server's copy: this app does not scan
    // There is more room now, and the helper is sent to say how much.
    ASSERT_TRUE(until(*design, [&]() { return starts() == 1; }));
    EXPECT_EQ(read("launch-request.txt"), "@space\n");

    press_setting(*design, "A tab per system: tick the games");
    send(*design, press(Action::jump_next)); // past Saves, to GBA
    EXPECT_TRUE(says(*design, "Moss Engine")) << screen(*design);
    send(*design, press(Action::confirm));
    listen();
    send(*design, press(Action::west), 0.0f);
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    EXPECT_TRUE(says(*design, "1 game downloaded from RomM")) << screen(*design);
    EXPECT_EQ(contents(moss.path), "moss engine, again");
    EXPECT_TRUE(context_.downloaded_games.empty()); // the library lists it already
    send(*design, idle(), 1.0f);
    EXPECT_EQ(on_row(*design, "GBA"), 2) << screen(*design);
}

// The console's copy of a game is deleted and RomM has the game too: it is
// listed again, as RomM's, once the library has been read, under an ID of
// its own. The focus had gone to the game after it, and stayed there.
TEST_F(ConsoleRomm, TheFocusStaysOnADeletedGameThatTheServerHas)
{
    const hui::library::Title amber = game("Amber Vault");
    const auto beside = [&](const std::string &name, const std::string &path)
    {
        hui::library::Title title = amber;
        title.name = name;
        title.path = title.rom = path;
        title.id = hui::library::rom_id(path);
        return title;
    };
    const hui::library::Title pale = beside("Pale Signal", dir_ + "/games/Pale Signal.gba");
    const hui::library::Title moss = beside("Moss Engine", dir_ + "/games/Moss Engine.gba");
    hui::library::Title again = beside("Moss Engine", dir_ + "/romm/games/gba/Moss Engine.gba");
    again.remote = at("/api/roms/8/content/Moss%20Engine.gba");
    paired();
    lists({moss_});
    serve();
    const std::vector<hui::library::Title> before = library_.titles;
    for (const bool moves_on : {false, true})
    {
        SCOPED_TRACE(moves_on);
        write(moss.path, "moss engine");
        write(pale.path, "pale signal");
        library_.titles = before;
        library_.titles.push_back(moss);
        library_.titles.push_back(pale);
        library_.emulator.systems.front().games = 3;
        ++library_.generation;
        auto design = show();
        started(*design);
        to_emulators(*design);
        send(*design, nav(Direction::right));
        ASSERT_EQ(in_focus(*design), moss.id) << screen(*design);
        choose(*design, "Remove…");
        pick(*design, "Delete the game file…");
        hold_delete(*design);
        ASSERT_FALSE(std::filesystem::exists(moss.path));
        EXPECT_EQ(in_focus(*design), pale.id) << screen(*design);
        if (moves_on)
            send(*design, nav(Direction::left));
        // The app has read the library again.
        std::erase_if(library_.titles,
                      [&](const hui::library::Title &title) { return title.id == moss.id; });
        library_.titles.push_back(again);
        ++library_.generation;
        send(*design, idle());
        ASSERT_TRUE(says(*design, "Moss Engine")) << screen(*design);
        EXPECT_EQ(in_focus(*design), moves_on ? amber.id : again.id) << screen(*design);
        // Once: the next time the library is read the focus stays, on the
        // game after it too.
        for (int moves = moves_on ? 2 : 1; moves > 0; --moves)
            send(*design, nav(Direction::right));
        ASSERT_EQ(in_focus(*design), pale.id) << screen(*design);
        ++library_.generation;
        send(*design, idle());
        EXPECT_EQ(in_focus(*design), pale.id) << screen(*design);
    }
}

// RomM keeps a newer save than the console (the game was played on another
// device): it comes first, the console's own is kept beside it, and the game
// starts after. Until it is here whole the console's own stays where it is:
// it was put aside first, and ORION closed in the middle left none.
TEST_F(ConsoleRomm, ANewerSaveOnTheServerComesBeforeTheGameStarts)
{
    paired();
    lists({amber_, moss_, orbit_});
    keeps({kept(30, false, "mgba", kLongAgo), kept(31, false, "mgba", kLater)});
    write(save_file(), "the console's own");
    pages_[at("/api/saves/31/content")] = "played on another device";
    slow_ = at("/api/saves/31/content");
    serve();
    auto design = show();
    Hold hold(held_);
    started(*design);
    to_emulators(*design);
    listen();
    send(*design, press(Action::confirm), 0.0f);
    EXPECT_TRUE(heard(Cue::select));
    EXPECT_TRUE(says(*design, "Bringing Amber Vault's save from RomM…")) << screen(*design);
    send(*design, idle(), 0.5f);
    // Still the save, not the game "downloaded" with its count.
    EXPECT_TRUE(says(*design, "Bringing Amber Vault's save from RomM…")) << screen(*design);
    EXPECT_FALSE(mentions(*design, "Downloading")) << screen(*design);
    EXPECT_EQ(starts(), 0); // not before the save is here
    EXPECT_EQ(contents(save_file()), "the console's own");
    EXPECT_FALSE(std::filesystem::exists(save_file() + ".orion-backup"));
    hold.release();
    ASSERT_TRUE(hears(*design, Cue::launch)) << screen(*design);
    EXPECT_EQ(contents(save_file()), "played on another device");
    EXPECT_EQ(contents(save_file() + ".orion-backup"), "the console's own");
    EXPECT_EQ(names_in(root_ + "/savefiles/mGBA").size(), 2u); // and nothing else
    EXPECT_EQ(asked_with_token(at("/api/saves/31/content")), 1);
    EXPECT_EQ(console_.asked("/api/saves/30/content"), 0);
    EXPECT_EQ(starts(), 1);
    ASSERT_FALSE(lines(read("launch-request.txt")).empty());
    EXPECT_EQ(lines(read("launch-request.txt"))[0], kRetroArch);
    // What Activity keeps of it: the save, not the game.
    closes(*design);
    send(*design, press(Action::l3));
    EXPECT_TRUE(says(*design, "Brought Amber Vault's save from RomM")) << screen(*design);
}

// The console's save is as new as the server's: nothing is brought.
TEST_F(ConsoleRomm, ASaveAsNewAsTheServersStays)
{
    paired();
    lists({amber_, moss_, orbit_});
    keeps({kept(31, false, "mgba", kLongAgo), kept(41, true, "mgba", kLater)});
    write(save_file(), "the console's own");
    serve();
    auto design = show();
    started(*design);
    to_emulators(*design);
    send(*design, press(Action::confirm));
    EXPECT_TRUE(played(Cue::launch));
    EXPECT_EQ(contents(save_file()), "the console's own");
    EXPECT_FALSE(std::filesystem::exists(save_file() + ".orion-backup"));
    EXPECT_EQ(console_.asked("/content"), 0);
    EXPECT_EQ(starts(), 1);
}

// The console's clock is years behind: all it saves is older than the save it
// once took from RomM. That one came again at every start, over what was played
// since, and the second time over what had been kept of it too.
TEST_F(ConsoleRomm, ASaveComesOnceWhateverTheClockSays)
{
    paired();
    lists({amber_, moss_, orbit_});
    keeps({kept(31, false, "mgba", kLater)});
    write(save_file(), "the console's own");
    long_ago(save_file());
    pages_[at("/api/saves/31/content")] = "played on another device";
    serve();
    const auto start = [this]()
    {
        context_.exit_requested = false;
        auto design = show();
        started(*design);
        to_emulators(*design);
        listen();
        send(*design, press(Action::confirm));
        EXPECT_TRUE(hears(*design, Cue::launch)) << screen(*design);
    };
    start();
    EXPECT_EQ(contents(save_file()), "played on another device");
    EXPECT_EQ(contents(save_file() + ".orion-backup"), "the console's own");
    for (const char *played : {"played after that", "and on"})
    {
        write(save_file(), played);
        long_ago(save_file());
        start();
        EXPECT_EQ(contents(save_file()), played);
        EXPECT_EQ(contents(save_file() + ".orion-backup"), "the console's own");
    }
    EXPECT_EQ(asked_with_token(at("/api/saves/31/content")), 1);
    // A newer one, played there since, does come.
    keeps({kept(32, false, "mgba", "2099-01-02T00:00:00")});
    pages_[at("/api/saves/32/content")] = "played there again";
    serve();
    start();
    EXPECT_EQ(contents(save_file()), "played there again");
    EXPECT_EQ(contents(save_file() + ".orion-backup"), "and on");
}

// Cores that call their saves otherwise than most, and a clock file beside the
// save on the server: the save comes, under the name the core reads. (DeSmuME
// takes a save without its mark by another name than its own.)
TEST_F(ConsoleRomm, ASaveComesUnderTheNameItsCoreReads)
{
    struct Case
    {
        const char *name;
        const char *file;
        const char *system;
        const char *own;
        const char *comes_as;
    };
    paired();
    lists({amber_, moss_, orbit_});
    pages_[at("/api/saves/31/content")] = "played on another device";
    for (const Case &one :
         {Case{"DeSmuME", "desmume_libretro.so", "Nintendo - Nintendo DS", ".dsv", ".sav"},
          Case{"Genesis Plus GX", "genesis_plus_gx_libretro.so", "Sega - Mega-CD - Sega CD", ".brm",
               ".brm"}})
    {
        SCOPED_TRACE(one.name);
        hui::library::Core &core = library_.emulator.cores.back();
        core.name = one.name;
        core.file = one.file;
        core.databases = {one.system};
        library_.emulator.systems[0].name = one.system;
        library_.emulator.systems[0].cores = {core.file};
        game("Amber Vault").system = one.system;
        RommSave save = kept(31, false, one.name, kLater);
        save.file_name = std::string("Amber Vault") + one.own;
        RommSave clock = kept(32, false, one.name, "2099-01-02T00:00:00");
        clock.file_name = "Amber Vault.rtc";
        keeps({save, clock});
        const std::string folder = root_ + "/savefiles/" + one.name + "/";
        write(folder + "Amber Vault" + one.own, "the console's own");
        serve();
        context_.exit_requested = false;
        auto design = show();
        started(*design);
        to_emulators(*design);
        listen();
        send(*design, press(Action::confirm));
        ASSERT_TRUE(hears(*design, Cue::launch)) << screen(*design);
        std::vector<std::string> there = {std::string("Amber Vault") + one.own + ".orion-backup",
                                          std::string("Amber Vault") + one.comes_as};
        std::sort(there.begin(), there.end());
        EXPECT_EQ(names_in(folder), there);
        EXPECT_EQ(contents(folder + "Amber Vault" + one.comes_as), "played on another device");
        EXPECT_EQ(console_.asked("/api/saves/32/content"), 0);
    }
}

// A save that does not come: the console's own is put back, and the game
// starts with it. The card of the start says so until ORION closes, with
// the time to read it: nothing is left to tell the player afterwards.
TEST_F(ConsoleRomm, ASaveThatDoesNotComeLeavesTheConsolesOwn)
{
    const std::string card = "Starting Amber Vault without its save from RomM: HTTP 500";
    paired();
    lists({amber_, moss_, orbit_});
    keeps({kept(31, false, "mgba", kLater)});
    pages_[at("/api/saves/31/content")] = "HTTP 500";
    serve();
    // With the launch animation and without it, which closes sooner; with a
    // save of the console's own, and with none (it was never played here).
    for (const bool still : {false, true})
    {
        const std::string where = still ? "reduced motion" : "animated";
        context_.settings.reduced_motion = still;
        context_.exit_requested = false;
        if (still)
            std::filesystem::remove(save_file());
        else
            write(save_file(), "the console's own");
        const int sent = console_.sent("orion-launcher");
        const int asked = asked_with_token(at("/api/saves/31/content"));
        auto design = show();
        send(*design, idle(), 0.0f);
        ASSERT_TRUE(until(*design, [&]() { return console_.sent("orion-launcher") == sent + 1; }));
        to_emulators(*design);
        listen();
        send(*design, press(Action::confirm), 0.0f); // no frames after it: they are counted below
        ASSERT_TRUE(hears(*design, Cue::error)) << where << ": " << screen(*design);
        ASSERT_TRUE(hears(*design, Cue::launch)) << where << ": " << screen(*design);
        int tenths = 0;
        for (; tenths < 100 && !context_.exit_requested; ++tenths)
        {
            EXPECT_TRUE(says(*design, card)) << where << ", " << tenths << ": " << screen(*design);
            send(*design, idle(), 0.1f);
        }
        EXPECT_TRUE(context_.exit_requested) << where;
        // There all along, and well over the second an ordinary start takes.
        EXPECT_GT(tenths, 20) << where;
        EXPECT_FALSE(says(*design, "Starting Amber Vault…")) << where;
        EXPECT_EQ(contents(save_file()), still ? "" : "the console's own") << where;
        EXPECT_FALSE(std::filesystem::exists(save_file() + ".orion-backup")) << where;
        EXPECT_EQ(asked_with_token(at("/api/saves/31/content")), asked + 1) << where;
        EXPECT_EQ(console_.sent("orion-launcher"), sent + 2) << where;
        // And Activity: which part of the game did not come.
        closes(*design);
        send(*design, press(Action::l3));
        EXPECT_TRUE(says(*design, "Could not bring Amber Vault's save from RomM: HTTP 500"))
            << where << ": " << screen(*design);
    }
}

// The save on the server is an empty file (an upload that was cut off): it took
// the place of the console's own, and the game began anew.
TEST_F(ConsoleRomm, ASaveThatComesEmptyLeavesTheConsolesOwn)
{
    paired();
    lists({amber_, moss_, orbit_});
    keeps({kept(31, false, "mgba", kLater), kept(41, true, "mgba", kLater)});
    write(save_file(), "the console's own");
    pages_[at("/api/saves/31/content")] = "";
    pages_[at("/api/states/41/content")] = "";
    serve();
    auto design = show();
    started(*design);
    to_emulators(*design);
    listen();
    choose(*design, "Continue from the last save state");
    ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design);
    EXPECT_TRUE(says(*design, "Could not bring Amber Vault's save state from RomM: the file on the "
                              "server is empty"))
        << screen(*design);
    EXPECT_TRUE(names_in(states()).empty());
    listen();
    send(*design, press(Action::confirm), 0.0f);
    ASSERT_TRUE(hears(*design, Cue::launch)) << screen(*design);
    EXPECT_TRUE(says(*design, "Starting Amber Vault without its save from RomM: the file on the "
                              "server is empty"))
        << screen(*design);
    EXPECT_EQ(contents(save_file()), "the console's own");
    EXPECT_EQ(names_in(root_ + "/savefiles/mGBA").size(), 1u);
    EXPECT_FALSE(std::filesystem::exists(dir_ + "/romm-brought.tsv"));
}

// Neither the save nor the start: what the card says is why nothing
// starts, which matters more, and ORION stays open.
TEST_F(ConsoleRomm, AStartThatFailsIsSaidBeforeTheSave)
{
    paired();
    lists({amber_, moss_, orbit_});
    keeps({kept(31, false, "mgba", kLater)});
    write(save_file(), "the console's own");
    pages_[at("/api/saves/31/content")] = "HTTP 500";
    serve();
    auto design = show();
    started(*design);
    to_emulators(*design);
    console_.set_loader([](const std::string &, int) { return ECONNREFUSED; });
    listen();
    send(*design, press(Action::confirm));
    ASSERT_TRUE(wait_for(*design, "Could not start Amber Vault: the ELF loader did not answer"))
        << screen(*design);
    EXPECT_FALSE(mentions(*design, "without its save")) << screen(*design);
    EXPECT_TRUE(heard(Cue::error));
    send(*design, idle(), 4.0f);
    EXPECT_FALSE(context_.exit_requested);
    EXPECT_EQ(contents(save_file()), "the console's own");
}

// The save has come and cannot take its place: the console's own stays, the
// game starts with it, and why is on the card of the start and in Activity.
TEST_F(ConsoleRomm, ASaveThatCannotTakeItsPlaceLeavesTheConsolesOwn)
{
    paired();
    lists({amber_, moss_, orbit_});
    keeps({kept(31, false, "mgba", kLater)});
    write(save_file(), "the console's own");
    write(save_file() + ".orion-backup/in the way", "a folder");
    pages_[at("/api/saves/31/content")] = "played on another device";
    serve();
    auto design = show();
    started(*design);
    to_emulators(*design);
    listen();
    send(*design, press(Action::confirm), 0.0f);
    ASSERT_TRUE(hears(*design, Cue::launch)) << screen(*design);
    EXPECT_TRUE(shows_path(*design,
                           "Starting Amber Vault without its save from RomM: cannot write ",
                           save_file() + ".orion-backup"))
        << screen(*design);
    EXPECT_EQ(contents(save_file()), "the console's own");
    EXPECT_EQ(names_in(root_ + "/savefiles/mGBA").size(), 2u) << "the one that came stayed there";
    closes(*design);
    send(*design, press(Action::l3));
    EXPECT_TRUE(shows_path(*design, "Could not bring Amber Vault's save from RomM: cannot write ",
                           save_file() + ".orion-backup"))
        << screen(*design);
}

// The newer save has nowhere to go: the game starts all the same, and the card
// says what it lacks and why. RomM is asked once in a run of ORION; a start
// that asks about something else first (an app waits to be uninstalled) still
// knows the reason once that is answered.
TEST_F(ConsoleRomm, ASaveWithNowhereToGoIsSaidAtTheStart)
{
    paired();
    lists({amber_, moss_, orbit_});
    keeps({kept(31, false, "mgba", kLater)});
    write(root_ + "/savefiles", "a file in the folder's place");
    for (const char *app : {"Ciel Ouvert", "Glyph Garden"})
        game(app).source = hui::library::Source::installed;
    serve();
    for (const bool asks : {false, true})
    {
        SCOPED_TRACE(asks ? "after a question" : "at once");
        auto design = show();
        started(*design);
        if (asks)
        {
            for (int app = 0; app < 2; ++app)
            {
                if (app > 0)
                    send(*design, nav(Direction::right));
                choose(*design, "Remove…");
                pick(*design, "Delete from the console…");
                hold_delete(*design);
            }
        }
        to_emulators(*design);
        listen();
        send(*design, press(Action::confirm), 0.0f);
        if (asks)
        {
            ASSERT_TRUE(says(*design, "Still uninstalling Glyph Garden")) << screen(*design);
            EXPECT_FALSE(heard(Cue::launch));
            send(*design, nav(Direction::right));
            send(*design, press(Action::confirm), 0.0f); // Start anyway
        }
        EXPECT_TRUE(heard(Cue::launch));
        EXPECT_TRUE(shows_path(*design,
                               "Starting Amber Vault without its save from RomM: cannot make the "
                               "folder for ",
                               save_file()))
            << screen(*design);
        EXPECT_EQ(console_.asked("/api/saves/31/content"), 0);
    }
}

// Another game is on its way from RomM. ORION's end would cut that short: the
// start asks first. And the newer save RomM has of this one has to wait for
// the same download: started all the same, the game goes without it, and the
// card says why. It started with the old save and without a word.
TEST_F(ConsoleRomm, AStartOverADownloadAsksAndSaysWhatItLacks)
{
    paired();
    lists({amber_, moss_, orbit_});
    write(states() + "Amber Vault.state1", "a state of the console's own");
    write(save_file(), "the console's own");
    pages_[at("/api/roms/8/content/")] = "moss engine";
    slow_ = at("/api/roms/8/content/");
    for (const bool continues : {false, true})
    {
        SCOPED_TRACE(continues ? "Continue" : "from the beginning");
        // It is the save that RomM has a newer one of, or the state.
        keeps({continues ? kept(41, true, "mgba", kLater) : kept(31, false, "mgba", kLater)});
        serve();
        context_.exit_requested = false;
        std::filesystem::remove(dir_ + "/romm/games/gba/Moss Engine.gba");
        std::filesystem::remove(dir_ + "/retroarch-args.txt");
        auto design = show();
        Hold hold(held_);
        send(*design, idle(), 0.1f);
        press_setting(*design, "A tab per system: tick the games");
        send(*design, press(Action::jump_next)); // past Saves, to GBA
        send(*design, nav(Direction::down));     // past Amber Vault
        send(*design, press(Action::confirm));
        send(*design, press(Action::west), 0.0f);
        ASSERT_TRUE(wait_for(*design, "Downloading Moss Engine from RomM  ·  ")) << screen(*design);
        send(*design, press(Action::back));
        to_emulators(*design);
        const auto start = [&]()
        {
            listen();
            if (continues)
                choose(*design, "Continue from the last save state");
            else
                send(*design, press(Action::confirm), 0.0f);
        };
        start();
        ASSERT_TRUE(says(*design, "Still downloading Moss Engine")) << screen(*design);
        EXPECT_FALSE(std::filesystem::exists(dir_ + "/retroarch-args.txt")); // nothing written yet
        send(*design, press(Action::confirm));                               // Keep ORION open
        send(*design, idle(), 3.0f);
        EXPECT_FALSE(heard(Cue::launch));
        EXPECT_FALSE(context_.exit_requested);

        start();
        send(*design, nav(Direction::right));
        send(*design, press(Action::confirm), 0.0f);
        EXPECT_TRUE(heard(Cue::launch)) << screen(*design);
        EXPECT_TRUE(shows_path(*design,
                               "Starting Amber Vault without its save from RomM: another game is "
                               "still downloading",
                               ""))
            << screen(*design);
        EXPECT_EQ(contents(save_file()), "the console's own");
        EXPECT_EQ(arguments().size(), continues ? 6u : 4u); // with the config, or without
        EXPECT_EQ(console_.asked("/api/saves/31/content"), 0);
        EXPECT_EQ(console_.asked("/api/states/41/content"), 0);
    }
}

// Kept open, ORION brings the save once the way is free.
TEST_F(ConsoleRomm, ASaveComesOnceTheDownloadIsOver)
{
    paired();
    lists({amber_, moss_, orbit_});
    keeps({kept(31, false, "mgba", kLater)});
    write(save_file(), "the console's own");
    pages_[at("/api/saves/31/content")] = "played on another device";
    pages_[at("/api/roms/8/content/")] = "moss engine";
    slow_ = at("/api/roms/8/content/");
    serve();
    auto design = show();
    Hold hold(held_);
    send(*design, idle(), 0.1f);
    press_setting(*design, "A tab per system: tick the games");
    send(*design, press(Action::jump_next));
    send(*design, nav(Direction::down));
    send(*design, press(Action::confirm));
    listen();
    send(*design, press(Action::west), 0.0f);
    ASSERT_TRUE(wait_for(*design, "Downloading Moss Engine from RomM  ·  ")) << screen(*design);
    send(*design, press(Action::back));
    to_emulators(*design);
    send(*design, press(Action::confirm));
    ASSERT_TRUE(says(*design, "Still downloading Moss Engine")) << screen(*design);
    send(*design, press(Action::confirm)); // Keep ORION open
    hold.release();
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    listen();
    send(*design, press(Action::confirm), 0.0f);
    ASSERT_TRUE(hears(*design, Cue::launch)) << screen(*design);
    EXPECT_EQ(contents(save_file()), "played on another device");
    EXPECT_FALSE(mentions(*design, "without its save")) << screen(*design);
}

// Continue from a state that only RomM has, with the way there taken: that is
// said. ORION said that the last save state could not be made ready.
TEST_F(ConsoleRomm, AStateThatCannotComeNowSaysWhy)
{
    paired();
    lists({amber_, moss_, orbit_});
    keeps({kept(41, true, "mgba", kLater)});
    pages_[at("/api/states/41/content")] = "a state from another device";
    pages_[at("/api/roms/8/content/")] = "moss engine";
    slow_ = at("/api/roms/8/content/");
    serve();
    auto design = show();
    Hold hold(held_);
    send(*design, idle(), 0.1f);
    press_setting(*design, "A tab per system: tick the games");
    send(*design, press(Action::jump_next));
    send(*design, nav(Direction::down));
    send(*design, press(Action::confirm));
    send(*design, press(Action::west), 0.0f);
    ASSERT_TRUE(wait_for(*design, "Downloading Moss Engine from RomM  ·  ")) << screen(*design);
    send(*design, press(Action::back));
    to_emulators(*design);
    listen();
    choose(*design, "Continue from the last save state");
    EXPECT_TRUE(heard(Cue::error));
    EXPECT_TRUE(shows_path(*design,
                           "Could not bring Amber Vault's save state from RomM: another game is "
                           "still downloading",
                           ""))
        << screen(*design);
    EXPECT_FALSE(says(*design, "Still downloading Moss Engine")) << screen(*design);
    hold.release();
    ASSERT_TRUE(until(*design, [&]() { return context_.downloaded_games.size() == 1; }));
    // And with a file where its folder would be.
    write(root_ + "/savestates", "a file in the folder's place");
    listen();
    choose(*design, "Continue from the last save state");
    EXPECT_TRUE(heard(Cue::error));
    EXPECT_TRUE(shows_path(*design,
                           "Could not bring Amber Vault's save state from RomM: cannot make the "
                           "folder for ",
                           states() + "Amber Vault.state.auto"))
        << screen(*design);
}

// A game half fetched when ORION closed: what had come of it is cleared away,
// and the next start says that it did not come. A game that is there whole
// stays.
TEST_F(ConsoleRomm, AGameHalfFetchedIsToldOfAndCleared)
{
    paired();
    lists({amber_, moss_, orbit_});
    const std::string folder = dir_ + "/romm/games/gba/";
    write(folder + "Moss Engine.gba.part", "half of it");
    write(folder + "Brass Meridian.gba", "all of it");
    write(dir_ + "/unfinished.txt", "romm\tMoss Engine\n");
    serve();
    auto design = show();
    send(*design, idle());
    const std::string told = "Could not download Moss Engine: ORION was closed before it was done";
    EXPECT_TRUE(shows_path(*design, told, "")) << screen(*design);
    EXPECT_EQ(names_in(folder), std::vector<std::string>{"Brass Meridian.gba"});
    send(*design, press(Action::l3));
    EXPECT_TRUE(shows_path(*design, told, "")) << screen(*design);
}

// An ORION before 01.301 put the console's own aside before the other came,
// and may have been closed in between. It comes back before the game starts.
TEST_F(ConsoleRomm, ASavePutAsideComesBack)
{
    paired();
    lists({amber_, moss_, orbit_});
    keeps({kept(31, false, "mgba", kLongAgo)});
    write(save_file() + ".orion-backup", "put aside");
    serve();
    auto design = show();
    to_emulators(*design);
    send(*design, press(Action::confirm));
    EXPECT_TRUE(played(Cue::launch));
    EXPECT_EQ(contents(save_file()), "put aside");
    EXPECT_FALSE(std::filesystem::exists(save_file() + ".orion-backup"));
}

// Continue: the newest state becomes the one RetroArch loads by itself,
// and a config for this start only turns that loading on.
TEST_F(ConsoleRomm, ContinueStartsFromTheNewestState)
{
    write(states() + "Amber Vault.state1", "an older state");
    write(states() + "Amber Vault.state2", "the newest state");
    std::filesystem::last_write_time(states() + "Amber Vault.state1",
                                     std::filesystem::file_time_type::clock::now() -
                                         std::chrono::hours(2));
    auto design = show();
    to_emulators(*design);
    listen();
    choose(*design, "Continue from the last save state");
    ASSERT_TRUE(heard(Cue::launch)) << screen(*design);
    EXPECT_EQ(contents(states() + "Amber Vault.state.auto"), "the newest state");
    const std::vector<std::string> told = arguments();
    ASSERT_EQ(told.size(), 6u);
    EXPECT_EQ(told[3], "--appendconfig");
    EXPECT_EQ(told[4], "/app0/orion-continue.cfg");
    EXPECT_EQ(told[5], game("Amber Vault").rom);
    EXPECT_EQ(read("retroarch-continue.cfg"), "savestate_auto_load = \"true\"\n");
    EXPECT_NE(read("launch-request.txt")
                  .find("@install " + dir_ + "/retroarch-continue.cfg\t" + root_ +
                        "/orion-continue.cfg\n"),
              std::string::npos)
        << read("launch-request.txt");
}

// With RetroArch's pictures of its states on, the picture of the newest one
// is newer than it: Continue starts from the state all the same. What an
// earlier Continue did there, the picture kept as the state RetroArch loads
// by itself, is put right.
TEST_F(ConsoleRomm, ContinueIsNotTakenInByThePictureOfAState)
{
    const std::string picture = "\x89PNG\r\n\x1a\n and the rest of a picture";
    const std::string automatic = states() + "Amber Vault.state.auto";
    write(states() + "Amber Vault.state1", "the state");
    write(states() + "Amber Vault.state1.png", picture);
    std::filesystem::last_write_time(states() + "Amber Vault.state1",
                                     std::filesystem::file_time_type::clock::now() -
                                         std::chrono::hours(2));
    for (const bool mistaken_before : {false, true})
    {
        if (mistaken_before)
            write(automatic, picture);
        context_.exit_requested = false;
        auto design = show();
        to_emulators(*design);
        listen();
        choose(*design, "Continue from the last save state");
        ASSERT_TRUE(heard(Cue::launch)) << screen(*design);
        EXPECT_EQ(contents(automatic), "the state") << mistaken_before;
    }
}

// A game inside an archive: on the server it is the archive, but RetroArch
// names its save and its states after the file in it, and so do the save
// that comes from RomM and Continue.
TEST_F(ConsoleRomm, AGameInAnArchiveKeepsTheSavesOfTheFileInIt)
{
    hui::library::Title &amber = game("Amber Vault");
    amber.path = "/mnt/usb0/gba/Set #1.zip";
    amber.rom = amber.path + "#Vault #2.bin";
    amber_.fs_name = "Set #1.zip";
    paired();
    lists({amber_, moss_, orbit_});
    keeps({kept(31, false, "mgba", kLater)});
    pages_[at("/api/saves/31/content")] = "played on another device";
    write(states() + "Vault #2.state1", "the state");
    serve();
    auto design = show();
    started(*design);
    to_emulators(*design);
    listen();
    choose(*design, "Continue from the last save state");
    ASSERT_TRUE(hears(*design, Cue::launch)) << screen(*design);
    EXPECT_EQ(contents(root_ + "/savefiles/mGBA/Vault #2.srm"), "played on another device");
    EXPECT_EQ(contents(states() + "Vault #2.state.auto"), "the state");
    ASSERT_FALSE(arguments().empty());
    EXPECT_EQ(arguments().back(), "/mnt/usb0/gba/Set #1.zip#Vault #2.bin");
}

// "Continue from the last save state" did not fit the width of a title's
// menu and was cut short, and more was in other languages and in a look with
// a wide face: the menu is as wide as its longest entry.
TEST_F(ConsoleRomm, AGamesMenuIsWholeInEveryLookAndLanguage)
{
    library_.themes_dir = std::string(HUI_SOURCE_DIR) + "/assets/themes";
    write(states() + "Amber Vault.state1", "a state");
    for (const char *look : {"orion", "pixel"})
    {
        write(dir_ + "/theme.json", std::string("{\"base\": \"") + look + "\"}");
        for (const char *language : {"", "de", "es", "hu", "pt-BR", "sv", "ja", "zh-Hans"})
        {
            const std::string where = std::string(look) + ", " + language;
            hui::orion::LibraryPrefs prefs;
            prefs.language = language;
            auto design = show(prefs);
            ASSERT_EQ(hui::i18n::current() != nullptr, std::string(language) != "") << where;
            to_emulators(*design);
            send(*design, press(Action::menu));
            const std::string wanted = hui::i18n::tr("Continue from the last save state");
            bool offered = false;
            for (const MenuRow &row : menu_rows(*design))
            {
                offered = offered || row.label == wanted;
                EXPECT_FALSE(row.label.ends_with("...")) << where << ": " << row.label;
            }
            EXPECT_TRUE(offered) << where << ": " << menu_text(*design);
            design.reset();
            hui::i18n::use(nullptr);
        }
    }
}

// Everything the menu of a game can offer at once: it was longer than the
// screen is tall, and Remove…, its last entry, was below the edge.
TEST_F(ConsoleRomm, TheLongestMenuOfAGameFitsTheScreen)
{
    write(states() + "Amber Vault.state1", "a state"); // Continue
    hui::library::Core other = library_.emulator.cores.front();
    other.name = "VBA-M";
    other.file = "vbam_libretro.so";
    library_.emulator.cores.push_back(other); // Play with…
    hui::library::Title &amber = game("Amber Vault");
    amber.own_icon = "-";                                       // Use its own picture
    write(dir_ + "/hover-music/" + amber.id + ".ogg", "music"); // Use its own music
    hui::orion::LibraryPrefs prefs;
    const std::string tab = prefs.add_tab("Racing").id;
    ASSERT_TRUE(prefs.place(amber.id, tab)); // Remove from Racing
    prefs.last_tab = "tab:" + tab;
    auto design = show(prefs);
    send(*design, press(Action::menu));
    const std::vector<MenuRow> rows = menu_rows(*design);
    ASSERT_EQ(rows.size(), 22u) << menu_text(*design);
    EXPECT_EQ(rows.front().label, "Launch");
    EXPECT_EQ(rows.back().label, "Remove…");
    // Above the last twentieth of the screen, which some TVs do not show,
    // with room between the rows.
    EXPECT_LT(rows.back().y, 1026.0f);
    for (std::size_t i = 1; i < rows.size(); ++i)
        EXPECT_GE(rows[i].y - rows[i - 1].y, 38.0f) << rows[i].label;
    pick(*design, "Remove…");
    EXPECT_EQ(menu_text(*design), "Delete the game file…");
}

// A plain start loads no state, and a game with no state is not offered
// Continue.
TEST_F(ConsoleRomm, AStartWithoutContinueLoadsNoState)
{
    auto design = show();
    to_emulators(*design);
    send(*design, press(Action::menu));
    EXPECT_EQ(menu_text(*design).find("Continue"), std::string::npos) << menu_text(*design);
    send(*design, press(Action::back));
    send(*design, press(Action::confirm));
    EXPECT_TRUE(played(Cue::launch));
    EXPECT_EQ(arguments().size(), 4u);
    EXPECT_EQ(read("launch-request.txt").find("orion-continue.cfg"), std::string::npos);
}

// Continue, when RomM keeps a newer state than the console's: that one
// comes in as the state RetroArch loads by itself, then the game starts.
TEST_F(ConsoleRomm, ContinueBringsANewerStateFromTheServer)
{
    paired();
    lists({amber_, moss_, orbit_});
    keeps({kept(41, true, "mgba", kLater)});
    // RetroArch makes its folder of states at the first one saved: the game
    // was only ever played on the other device, so there is none here yet.
    ASSERT_FALSE(std::filesystem::exists(root_ + "/savestates"));
    pages_[at("/api/states/41/content")] = "a state from another device";
    slow_ = at("/api/states/41/content");
    serve();
    auto design = show();
    Hold hold(held_);
    started(*design);
    to_emulators(*design);
    listen();
    choose(*design, "Continue from the last save state");
    EXPECT_TRUE(heard(Cue::select));
    EXPECT_EQ(starts(), 0);
    EXPECT_FALSE(std::filesystem::exists(states() + "Amber Vault.state.auto"));
    hold.release();
    ASSERT_TRUE(hears(*design, Cue::launch)) << screen(*design);
    EXPECT_EQ(contents(states() + "Amber Vault.state.auto"), "a state from another device");
    // Under that name only: a slot the player saved in is not written over.
    EXPECT_EQ(names_in(states()), std::vector<std::string>{"Amber Vault.state.auto"});
    EXPECT_EQ(asked_with_token(at("/api/states/41/content")), 1);
    const std::vector<std::string> told = arguments();
    ASSERT_EQ(told.size(), 6u);
    EXPECT_EQ(told[3], "--appendconfig");
}

// The state RetroArch wrote by itself as it closed is where the player left off
// here: it is kept, as a save is. And once the server's has come, Continue goes
// on from what was made here after it, whatever the console's clock says.
TEST_F(ConsoleRomm, AStateComesOnceWhateverTheClockSays)
{
    const std::string automatic = states() + "Amber Vault.state.auto";
    paired();
    lists({amber_, moss_, orbit_});
    keeps({kept(41, true, "mgba", kLater)});
    write(automatic, "left off here");
    long_ago(automatic);
    pages_[at("/api/states/41/content")] = "a state from another device";
    serve();
    const auto go_on = [this]()
    {
        context_.exit_requested = false;
        auto design = show();
        started(*design);
        to_emulators(*design);
        listen();
        choose(*design, "Continue from the last save state");
        EXPECT_TRUE(hears(*design, Cue::launch)) << screen(*design);
    };
    go_on();
    EXPECT_EQ(contents(automatic), "a state from another device");
    EXPECT_EQ(contents(automatic + ".orion-backup"), "left off here");
    EXPECT_EQ(names_in(states()).size(), 2u);
    long_ago(automatic);
    write(states() + "Amber Vault.state1", "made here after it");
    std::filesystem::last_write_time(states() + "Amber Vault.state1",
                                     std::filesystem::last_write_time(automatic) +
                                         std::chrono::hours(1));
    go_on();
    EXPECT_EQ(contents(automatic), "made here after it");
    EXPECT_EQ(contents(automatic + ".orion-backup"), "left off here");
    EXPECT_EQ(asked_with_token(at("/api/states/41/content")), 1);
}

// Continue, with the game's drive out: that is said before its state is
// fetched for nothing. Started all the same, it still goes on from it.
TEST_F(ConsoleRomm, ContinueAsksAboutAMissingFileFirst)
{
    paired();
    lists({amber_, moss_, orbit_});
    keeps({kept(41, true, "mgba", kLater)});
    pages_[at("/api/states/41/content")] = "a state from another device";
    serve();
    on_a_drive(false);
    auto design = show();
    started(*design);
    to_emulators(*design);
    choose(*design, "Continue from the last save state");
    send(*design, idle(), 1.0f);
    ASSERT_TRUE(says(*design, "The file of Amber Vault is not there")) << screen(*design);
    EXPECT_EQ(asked_with_token(at("/api/states/41/content")), 0);
    send(*design, nav(Direction::right));
    listen();
    send(*design, press(Action::confirm));
    ASSERT_TRUE(hears(*design, Cue::launch)) << screen(*design);
    EXPECT_EQ(contents(states() + "Amber Vault.state.auto"), "a state from another device");
    EXPECT_EQ(asked_with_token(at("/api/states/41/content")), 1);
    const std::vector<std::string> told = arguments();
    ASSERT_EQ(told.size(), 6u);
    EXPECT_EQ(told[3], "--appendconfig");
}

// The drive is pulled out while the game's save is on its way, and the save
// does not come either: the game is asked about as at any start, and ORION
// does not close for one that did not begin.
TEST_F(ConsoleRomm, AGameGoneWhileItsSaveWasOnItsWayIsAskedAbout)
{
    paired();
    lists({amber_, moss_, orbit_});
    keeps({kept(31, false, "mgba", kLater)});
    write(save_file(), "the console's own");
    pages_[at("/api/saves/31/content")] = "HTTP 500";
    slow_ = at("/api/saves/31/content");
    serve();
    const std::string file = on_a_drive(true);
    auto design = show();
    Hold hold(held_);
    started(*design);
    to_emulators(*design);
    listen();
    send(*design, press(Action::confirm));
    EXPECT_FALSE(says(*design, "The file of Amber Vault is not there")) << screen(*design);
    std::filesystem::remove(file);
    hold.release();
    ASSERT_TRUE(wait_for(*design, "The file of Amber Vault is not there")) << screen(*design);
    send(*design, idle(), 6.0f);
    EXPECT_FALSE(heard(Cue::launch));
    EXPECT_EQ(starts(), 0);
    EXPECT_FALSE(context_.exit_requested);
    EXPECT_EQ(contents(save_file()), "the console's own");
}

// The same with a game the server has: it is fetched again, and ORION stays
// for that. It would close behind the download, for a start that never began.
TEST_F(ConsoleRomm, AServersGameGoneWhileItsSaveWasOnItsWayIsFetchedAgain)
{
    paired();
    lists({amber_, moss_, orbit_});
    keeps({kept(31, false, "mgba", kLater)});
    write(save_file(), "the console's own");
    pages_[at("/api/saves/31/content")] = "HTTP 500";
    pages_[at("/api/roms/7/content/")] = "HTTP 500";
    slow_ = at("/api/saves/31/content");
    serve();
    const std::string file = on_a_drive(true);
    game("Amber Vault").remote = at("/api/roms/7/content/Amber%20Vault.bin");
    auto design = show();
    Hold hold(held_);
    started(*design);
    to_emulators(*design);
    send(*design, press(Action::confirm));
    std::filesystem::remove(file);
    hold.release();
    ASSERT_TRUE(wait_for(*design, "Could not download Amber Vault")) << screen(*design);
    EXPECT_EQ(asked_with_token(at("/api/roms/7/content/Amber%20Vault.bin")), 1);
    send(*design, idle(), 6.0f);
    EXPECT_EQ(starts(), 0);
    EXPECT_FALSE(context_.exit_requested);
}

// A message of ORION's own came up while the save was on its way. The question
// takes its place, and what is answered then is the question.
TEST_F(ConsoleRomm, TheQuestionAboutTheFileTakesAMessagesPlace)
{
    paired();
    lists({amber_, moss_, orbit_});
    keeps({kept(31, false, "mgba", kLater)});
    write(save_file(), "the console's own");
    pages_[at("/api/saves/31/content")] = "HTTP 500";
    slow_ = at("/api/saves/31/content");
    serve();
    const std::string file = on_a_drive(true);
    write(dir_ + "/move-pending.txt",
          std::string(kOwnId) + "\tPPSA99061\t" + dir_ + "/homebrew/PPSA99061\n");
    auto design = show();
    Hold hold(held_);
    for (int i = 0; i < 5; ++i) // to Emulators, before the message comes up
        send(*design, press(Action::page_next), 0.1f);
    send(*design, press(Action::confirm), 0.0f);
    ASSERT_TRUE(wait_for(*design, "This is the new ORION")) << screen(*design);
    std::filesystem::remove(file);
    hold.release();
    ASSERT_TRUE(wait_for(*design, "The file of Amber Vault is not there")) << screen(*design);
    EXPECT_FALSE(says(*design, "This is the new ORION"));
    send(*design, nav(Direction::right));
    listen();
    send(*design, press(Action::confirm));
    EXPECT_TRUE(hears(*design, Cue::launch)) << screen(*design);
}

// A state that does not come: the game is not started from another place
// than the one asked for, and the note says what is missing.
TEST_F(ConsoleRomm, AStateThatDoesNotComeStartsNothing)
{
    paired();
    lists({amber_, moss_, orbit_});
    keeps({kept(41, true, "mgba", kLater)});
    pages_[at("/api/states/41/content")] = "HTTP 500";
    serve();
    auto design = show();
    started(*design);
    to_emulators(*design);
    listen();
    choose(*design, "Continue from the last save state");
    ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design);
    send(*design, idle(), 0.5f);
    EXPECT_TRUE(says(*design, "Could not bring Amber Vault's save state from RomM: HTTP 500"))
        << screen(*design);
    EXPECT_FALSE(heard(Cue::launch));
    EXPECT_EQ(starts(), 0);
    EXPECT_TRUE(names_in(states()).empty());
}

// The server is off, or has lost the state it lists: Continue goes on from the
// console's own, and the card of the start says what it lacks. It said so and
// started nothing, however often it was pressed.
TEST_F(ConsoleRomm, AStateThatDoesNotComeLeavesTheConsolesOwn)
{
    paired();
    lists({amber_, moss_, orbit_});
    keeps({kept(41, true, "mgba", kLater)});
    write(states() + "Amber Vault.state1", "a state of the console's own");
    pages_[at("/api/states/41/content")] = "HTTP 500";
    serve();
    auto design = show();
    started(*design);
    to_emulators(*design);
    listen();
    choose(*design, "Continue from the last save state");
    ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design);
    ASSERT_TRUE(hears(*design, Cue::launch)) << screen(*design);
    EXPECT_TRUE(says(*design, "Starting Amber Vault without its save from RomM: HTTP 500"))
        << screen(*design);
    EXPECT_EQ(starts(), 1);
    const std::vector<std::string> told = arguments();
    ASSERT_EQ(told.size(), 6u);
    EXPECT_EQ(told[3], "--appendconfig");
    EXPECT_EQ(contents(states() + "Amber Vault.state.auto"), "a state of the console's own");
    EXPECT_EQ(names_in(states()).size(), 2u);
    EXPECT_EQ(asked_with_token(at("/api/states/41/content")), 1);
}

// One download serves games, saves and states: a game picked after a state
// is a game again in the note, and nothing starts once it is here.
TEST_F(ConsoleRomm, AGamePickedAfterAStateIsAGameAgain)
{
    paired();
    lists({amber_, moss_, orbit_});
    keeps({kept(41, true, "mgba", kLater)});
    pages_[at("/api/states/41/content")] = "HTTP 500";
    pages_[at("/api/roms/8/content/")] = "moss engine";
    slow_ = at("/api/roms/8/content/");
    serve();
    auto design = show();
    Hold hold(held_);
    started(*design);
    to_emulators(*design);
    listen();
    choose(*design, "Continue from the last save state");
    ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design);
    press_setting(*design, "A tab per system: tick the games");
    send(*design, press(Action::jump_next)); // past Saves, to GBA
    send(*design, nav(Direction::down));     // past Amber Vault
    send(*design, press(Action::confirm));
    listen();
    send(*design, press(Action::west), 0.0f);
    EXPECT_TRUE(played(Cue::select)) << screen(*design);
    ASSERT_TRUE(wait_for(*design, "Downloading Moss Engine from RomM  ·  ")) << screen(*design);
    hold.release();
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    EXPECT_TRUE(says(*design, "1 game downloaded from RomM")) << screen(*design);
    EXPECT_FALSE(heard(Cue::launch));
    // The last request is Settings' own, for the space on the drives.
    EXPECT_EQ(read("launch-request.txt"), "@space\n");
}

// What RetroArch brought there by itself is told by the core's name in it, not
// by its file's as RomM's own player does.
TEST_F(ConsoleRomm, AStateIsKnownByTheNameOfItsCoreToo)
{
    library_.emulator.cores.back().name = "Meadow Advance";
    paired();
    lists({amber_, moss_, orbit_});
    keeps({kept(41, true, "Meadow Advance", kLater)});
    serve();
    auto design = show();
    to_emulators(*design);
    send(*design, press(Action::menu));
    EXPECT_NE(menu_text(*design).find("Continue"), std::string::npos) << menu_text(*design);
}

// A state another core made does not load in this one: it is not offered.
TEST_F(ConsoleRomm, AStateOfAnotherCoreIsNotOffered)
{
    paired();
    lists({amber_, moss_, orbit_});
    keeps({kept(41, true, "another_core", kLater)});
    serve();
    auto design = show();
    to_emulators(*design);
    send(*design, press(Action::menu));
    EXPECT_EQ(menu_text(*design).find("Continue"), std::string::npos) << menu_text(*design);
}

} // namespace
