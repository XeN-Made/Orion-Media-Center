// ORION Media Center - Tests: matching RomM's saves to RetroArch's.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/romm_saves.hpp"

#include "core/save_file.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

namespace hui
{
namespace
{

// A save of the server's game 9.
orion::RommSave kept(long long id, const char *file, const char *emulator, const char *updated)
{
    orion::RommSave save;
    save.id = id;
    save.rom_id = 9;
    save.file_name = file;
    save.emulator = emulator;
    save.updated = updated;
    save.state = save.file_name.find(".state") != std::string::npos;
    return save;
}

// A folder of saves of a test's own, and ORION's records beside it.
class RommSavePlaces : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        std::filesystem::remove_all(root_);
        std::filesystem::create_directories(root_ + "/saves");
    }
    void TearDown() override
    {
        std::filesystem::remove_all(root_);
    }
    std::string at(const std::string &name) const
    {
        return root_ + "/saves/" + name;
    }
    void put(const std::string &name, const std::string &bytes) const
    {
        std::ofstream(at(name), std::ios::binary) << bytes;
    }
    // What a file holds, "-" where there is none.
    std::string text(const std::string &name) const
    {
        std::string bytes;
        return save::read_file(at(name), &bytes) ? bytes : "-";
    }
    std::size_t files() const
    {
        return save::list_directory(root_ + "/saves").size();
    }
    // A save of the server's comes to a place, dated so.
    orion::PlacedSave comes(const std::string &name, const std::string &bytes, const char *updated)
    {
        put(name + ".orion-new", bytes);
        return orion::put_save_in_place(root_, at(name), kept(1, "Reef.srm", "", updated));
    }

    std::string root_ = ::testing::TempDir() + "orion-save-places";
};

const std::string kDsMark =
    std::string("|<--Snip above here to create a raw sav by excluding this DeSmuME savedata "
                "footer:") +
    "a few numbers" + "|-DESMUME SAVE-|";

TEST(RommSaves, NamesAsRetroArchDoes)
{
    EXPECT_EQ(orion::retroarch_stem("/mnt/usb0/gba/Moon Garden (USA).gba"), "Moon Garden (USA)");
    EXPECT_EQ(orion::retroarch_stem("/mnt/usb0/psp/Game [X].zip"), "Game [X]");
    EXPECT_EQ(orion::retroarch_stem("NoExtension"), "NoExtension");
    // Of a game inside an archive the file in it, not the archive; any other
    // '#' is part of a name.
    EXPECT_EQ(orion::retroarch_stem("/mnt/usb0/psp/Game [X].zip#inner.iso"), "inner");
    EXPECT_EQ(orion::retroarch_stem("/mnt/usb0/psx/Set #1.7z#discs/Moss #3.cue"), "Moss #3");
    EXPECT_EQ(orion::retroarch_stem("/mnt/usb0/gba/Paper Kite #2.gba"), "Paper Kite #2");
    EXPECT_EQ(orion::retroarch_stem("/mnt/usb0/gba/#/10 Lanterns.gba"), "10 Lanterns");
    EXPECT_EQ(orion::retroarch_core_key("mgba_libretro.so"), "mgba");
    EXPECT_EQ(orion::retroarch_core_key("/app0/cores/mupen64plus_next_libretro.so"),
              "mupen64plus_next");
    EXPECT_EQ(orion::romm_id_from_url("http://nas:3000/api/roms/10502/content/a.nds"), 10502);
    EXPECT_EQ(orion::romm_id_from_url("http://nas:3000/other"), 0);
}

TEST(RommSaves, PicksTheNewestSaveOfTheGamesEmulator)
{
    const orion::SaveCore mgba{"mgba_libretro.so", "mGBA", ""};
    std::vector<orion::RommSave> saves = {
        kept(1, "Reef.srm", "mgba", "2026-09-26T00:09:14+00:00"),
        kept(1, "Reef.srm", "mgba", "2026-09-26T00:51:48+00:00"),
        kept(1, "Reef.srm", "vba_next", "2026-10-01T00:00:00+00:00"), // newer, but another core's
        kept(1, "Reef.state", "mgba", "2026-10-02T00:00:00+00:00")};
    const orion::RommSave *save = orion::latest_romm_save(saves, 9, mgba);
    ASSERT_NE(save, nullptr);
    EXPECT_EQ(save, &saves[1]);
    EXPECT_EQ(orion::latest_romm_save(saves, 9, {"snes9x_libretro.so", "Snes9x", ""}),
              &saves[2]); // none of its own
    EXPECT_EQ(orion::latest_romm_state(saves, 9, mgba), &saves[3]);
    EXPECT_EQ(orion::latest_romm_save(saves, 10, mgba), nullptr);
    EXPECT_EQ(orion::latest_romm_state(saves, 10, mgba), nullptr);
    // Whatever the order of the server's list.
    const std::vector<orion::RommSave> shuffled = {
        kept(1, "Reef.srm", "vba_next", "2026-10-01"), kept(2, "Reef.srm", "mgba", "2026-09-01"),
        kept(3, "Reef.state1", "mgba", "2026-09-02"), kept(4, "Reef.state", "mgba", "2026-09-01")};
    EXPECT_EQ(orion::latest_romm_save(shuffled, 9, mgba), &shuffled[1]);
    EXPECT_EQ(orion::latest_romm_state(shuffled, 9, mgba), &shuffled[2]);
    saves[1].id = 2;
    EXPECT_EQ(orion::romm_save_content_url("http://nas:3000", saves[1]),
              "http://nas:3000/api/saves/2/content");
    saves[3].id = 7;
    EXPECT_EQ(orion::romm_save_content_url("http://nas:3000", saves[3]),
              "http://nas:3000/api/states/7/content");

    std::vector<orion::RommGame> games(1);
    games[0].id = 9;
    games[0].fs_name = "Pokemon - FireRed Version (USA).gba";
    EXPECT_EQ(orion::romm_ids_by_file(games).at("pokemon - firered version (usa).gba"), 9);
    // One that is a folder there is ORION's list of its files here, or the
    // archive it came as once; a file of that very name is its own game.
    games.resize(3);
    games[1].id = 10;
    games[1].fs_name = "Vale";
    games[1].multi = true;
    games[2].id = 11;
    games[2].fs_name = "Vale.zip";
    const auto ids = orion::romm_ids_by_file(games);
    EXPECT_EQ(ids.at("vale.m3u"), 10);
    EXPECT_EQ(ids.at("vale"), 10);
    EXPECT_EQ(ids.at("vale.zip"), 11);
    EXPECT_EQ(ids.count("pokemon - firered version (usa).gba.m3u"), 0u);
}

// Not every core calls a game's save "<game>.srm": what came from RomM under
// that name the others never read.
TEST(RommSaves, KnowsWhatEachCoreCallsItsSave)
{
    const auto ending = [](const char *core, const char *system = "Nintendo - Nintendo DS")
    {
        return std::string(orion::core_save_ending(
            {std::string("/app0/cores/") + core + "_libretro.so", "", system}));
    };
    EXPECT_EQ(ending("mgba"), ".srm");
    EXPECT_EQ(ending("melondsds"), ".srm");
    EXPECT_EQ(ending("melonds"), ".sav");
    EXPECT_EQ(ending("desmume"), ".dsv");
    EXPECT_EQ(ending("desmume2015"), ".dsv");
    EXPECT_EQ(ending("mednafen_saturn", "Sega - Saturn"), ".bkr");
    EXPECT_EQ(ending("yabause", "Sega - Saturn"), ".srm");
    EXPECT_EQ(ending("mednafen_ngp"), ".flash");
    EXPECT_EQ(ending("race"), ".ngf");
    EXPECT_EQ(ending("pokemini"), ".eep");
    // Of a cartridge and of a disc.
    EXPECT_EQ(ending("genesis_plus_gx", "Sega - Mega Drive - Genesis"), ".srm");
    EXPECT_EQ(ending("genesis_plus_gx", "Sega - Mega-CD - Sega CD"), ".brm");
    EXPECT_EQ(ending("genesis_plus_gx_wide", "Sega - Mega-CD - Sega CD"), ".brm");
    EXPECT_EQ(ending("picodrive", "Sega - Mega-CD - Sega CD"), ".srm");
    // None under the game's name alone.
    EXPECT_EQ(ending("kronos", "Sega - Saturn"), "");
    EXPECT_EQ(ending("mednafen_gba"), "");
}

// RomM lists every file of a game as a save by itself: its clock, a second
// memory card, a folder in a ZIP. The newest of them took the save's place.
TEST(RommSaves, TakesOnlyAFileTheCoreReads)
{
    const std::vector<orion::RommSave> saves = {
        kept(1, "Reef.srm", "", "2026-01-01"),   kept(2, "Reef.SAV", "", "2026-01-02"),
        kept(3, "Reef.dsv", "", "2026-01-03"),   kept(4, "Reef.mcr", "", "2026-01-04"),
        kept(5, "Reef.bkr", "", "2026-01-05"),   kept(6, "Reef.brm", "", "2026-01-06"),
        kept(7, "Reef.rtc", "", "2026-02-01"),   kept(8, "Reef.srm2", "", "2026-02-02"),
        kept(9, "Reef.1.mcr", "", "2026-02-03"), kept(10, "Reef.zip", "", "2026-02-04"),
        kept(11, "Reef.smpc", "", "2026-02-05"), kept(12, "Reef", "", "2026-02-06")};
    const auto taken = [&saves](const char *core, const char *system = "")
    {
        const orion::RommSave *save =
            orion::latest_romm_save(saves, 9, {std::string(core) + "_libretro.so", "", system});
        return save == nullptr ? 0 : save->id;
    };
    EXPECT_EQ(taken("pcsx_rearmed"), 4);
    EXPECT_EQ(taken("desmume"), 4);
    EXPECT_EQ(taken("mednafen_saturn"), 5);
    EXPECT_EQ(taken("genesis_plus_gx", "Sega - Mega-CD - Sega CD"), 6);
    EXPECT_EQ(taken("mednafen_ngp"), 0);
    EXPECT_EQ(taken("kronos"), 0);
    const std::vector<orion::RommSave> clock = {kept(1, "Reef.srm", "", "2026-01-01"),
                                                kept(2, "Reef.rtc", "", "2026-02-01")};
    EXPECT_EQ(orion::latest_romm_save(clock, 9, {"gambatte_libretro.so", "", ""}), &clock[0]);
    // What another core or an emulator called it, in capitals too; nothing to
    // a core whose saves hold more than the cartridge's.
    const std::vector<orion::RommSave> plain = {kept(1, "Reef.SAV", "", "2026-01-01")};
    EXPECT_EQ(orion::latest_romm_save(plain, 9, {"gambatte_libretro.so", "", ""}), plain.data());
    EXPECT_EQ(orion::latest_romm_save(plain, 9, {"mednafen_saturn_libretro.so", "", ""}), nullptr);
}

// RomM's web player calls a core by its file, RetroArch's Cloud Sync by its
// name, and RomM's own list of cores by yet another.
TEST(RommSaves, KnowsACoreByEitherOfItsNames)
{
    const orion::SaveCore core{"mednafen_psx_hw_libretro.so", "Beetle PSX HW", ""};
    for (const char *name : {"mednafen_psx_hw", "beetle_psx_hw", "Beetle PSX HW", "BEETLE PSX HW"})
    {
        const std::vector<orion::RommSave> saves = {
            kept(1, "Reef.srm", name, "2026-01-01"),
            kept(2, "Reef.srm", "pcsx_rearmed", "2026-02-01"),
            kept(3, "Reef.state", name, "2026-01-01"),
            kept(4, "Reef.state", "mednafen_psx", "2026-02-01"),
            kept(5, "Reef.state", "", "2026-03-01")};
        EXPECT_EQ(orion::latest_romm_save(saves, 9, core), saves.data()) << name;
        EXPECT_EQ(orion::latest_romm_state(saves, 9, core), &saves[2]) << name;
    }
    // Neither has a name.
    const std::vector<orion::RommSave> nameless = {kept(1, "Reef.state", "", "2026-01-01")};
    EXPECT_EQ(orion::latest_romm_state(nameless, 9, {"", "", ""}), nullptr);
}

TEST_F(RommSavePlaces, TheConsolesOwnIsKeptBesideTheOneThatCame)
{
    EXPECT_EQ(orion::own_save_written(at("Reef.srm")), 0);
    EXPECT_EQ(comes("Reef.srm", "one", "2026-01-01").error, "");
    EXPECT_EQ(text("Reef.srm"), "one");
    EXPECT_EQ(files(), 1u);
    put("Reef.srm", "played here");
    EXPECT_GT(orion::own_save_written(at("Reef.srm")), 0);
    const orion::PlacedSave placed = comes("Reef.srm", "two", "2026-01-02");
    EXPECT_EQ(placed.error, "");
    EXPECT_FALSE(placed.same);
    EXPECT_EQ(text("Reef.srm"), "two");
    EXPECT_EQ(text("Reef.srm.orion-backup"), "played here");
    EXPECT_EQ(files(), 2u);
}

// A second save from the server does not push out what the first one took the
// place of, unless something was played in between.
TEST_F(RommSavePlaces, WhatWasPutAsideIsNotLostToTheServersOwn)
{
    put("Reef.srm", "played here");
    comes("Reef.srm", "one", "2026-01-01");
    comes("Reef.srm", "two", "2026-01-02");
    EXPECT_EQ(text("Reef.srm"), "two");
    EXPECT_EQ(text("Reef.srm.orion-backup"), "played here");
    put("Reef.srm", "played on");
    comes("Reef.srm", "three", "2026-01-03");
    EXPECT_EQ(text("Reef.srm"), "three");
    EXPECT_EQ(text("Reef.srm.orion-backup"), "played on");
    // Nothing aside yet: even the server's is kept.
    comes("Moss.srm", "one", "2026-01-01");
    comes("Moss.srm", "two", "2026-01-02");
    EXPECT_EQ(text("Moss.srm.orion-backup"), "one");
}

// Which of the server's came last is told by the server's dates, not by the
// console's: its clock may be years behind.
TEST_F(RommSavePlaces, RemembersWhatCameLast)
{
    const auto before = [this](const char *name, const char *updated)
    { return orion::came_before(root_, at(name), kept(2, "Reef.srm", "", updated)); };
    EXPECT_FALSE(before("Reef.srm", "2026-01-02"));
    comes("Reef.srm", "one", "2026-01-02");
    comes("Moss.srm", "one", "2026-01-05");
    EXPECT_TRUE(before("Reef.srm", "2026-01-02"));
    EXPECT_TRUE(before("Reef.srm", "2026-01-01")); // an older one: the newer was deleted there
    EXPECT_FALSE(before("Reef.srm", "2026-01-03"));
    EXPECT_FALSE(before("Reef", "2026-01-02"));
    EXPECT_TRUE(before("Moss.srm", "2026-01-05"));
    comes("Reef.srm", "two", "2026-01-03");
    EXPECT_TRUE(before("Reef.srm", "2026-01-03"));
    // One that could not take its place did not come.
    std::filesystem::create_directories(at("Fern.srm.orion-backup/in the way"));
    put("Fern.srm", "played here");
    EXPECT_NE(comes("Fern.srm", "one", "2026-01-02").error.find("cannot write"), std::string::npos);
    EXPECT_FALSE(before("Fern.srm", "2026-01-02"));
    EXPECT_EQ(text("Fern.srm"), "played here");
    EXPECT_EQ(text("Fern.srm.orion-new"), "-");
}

// Of a save that needs two names free, the first is put back when the second
// cannot be.
TEST_F(RommSavePlaces, ASaveThatCannotGoThereLeavesAllAsItWas)
{
    put("Reef.dsv", "played here" + kDsMark);
    put("Reef.sav", "from before");
    std::filesystem::create_directories(at("Reef.sav.orion-backup/in the way"));
    EXPECT_NE(comes("Reef.dsv", "plain", "2026-01-01").error.find("cannot write"),
              std::string::npos);
    EXPECT_EQ(text("Reef.dsv"), "played here" + kDsMark);
    EXPECT_EQ(text("Reef.sav"), "from before");
    EXPECT_EQ(files(), 3u);
    // A folder of a save's name is no save.
    std::filesystem::create_directories(at("Moss.srm"));
    EXPECT_EQ(orion::own_save_written(at("Moss.srm")), 0);
}

// ORION's record of them does not grow for ever: the oldest go.
TEST_F(RommSavePlaces, ForgetsTheOldestOfManyThousand)
{
    std::string many;
    for (int i = 0; i < 2000; ++i)
        many += "2026-01-01\tsum\t/saves/" + std::to_string(i) + ".srm\n";
    ASSERT_TRUE(
        save::write_atomic(root_ + "/romm-brought.tsv", many + "not a line of it\n").empty());
    const auto known = [this](const std::string &target)
    { return orion::came_before(root_, target, kept(1, "Reef.srm", "", "2026-01-01")); };
    EXPECT_TRUE(known("/saves/0.srm"));
    comes("Reef.srm", "one", "2026-01-01");
    EXPECT_FALSE(known("/saves/0.srm"));
    EXPECT_TRUE(known("/saves/1.srm"));
    EXPECT_TRUE(known("/saves/1999.srm"));
    EXPECT_TRUE(known(at("Reef.srm")));
}

// RomM dates its saves anew when it reads its folders again. The one that came
// last does not take the place of what was played since for that.
TEST_F(RommSavePlaces, TheSameSaveDatedAnewReplacesNothing)
{
    comes("Reef.srm", "one", "2026-01-01");
    put("Reef.srm", "played here");
    const orion::PlacedSave placed = comes("Reef.srm", "one", "2026-02-01");
    EXPECT_EQ(placed.error, "");
    EXPECT_TRUE(placed.same);
    EXPECT_EQ(text("Reef.srm"), "played here");
    EXPECT_EQ(files(), 1u);
    EXPECT_TRUE(orion::came_before(root_, at("Reef.srm"), kept(1, "Reef.srm", "", "2026-02-01")));
    // With none of the console's own it is brought again.
    std::filesystem::remove(at("Reef.srm"));
    EXPECT_FALSE(comes("Reef.srm", "one", "2026-03-01").same);
    EXPECT_EQ(text("Reef.srm"), "one");
}

// DeSmuME takes a save of its own by its mark, and any other for an empty one,
// unless it has the other name and nothing has its own.
TEST_F(RommSavePlaces, DeSmumeGetsEachSaveUnderTheNameItReads)
{
    put("Reef.dsv", "played here" + kDsMark);
    EXPECT_EQ(comes("Reef.dsv", "from a phone" + kDsMark, "2026-01-01").error, "");
    EXPECT_EQ(text("Reef.dsv"), "from a phone" + kDsMark);
    EXPECT_EQ(text("Reef.dsv.orion-backup"), "played here" + kDsMark);
    EXPECT_EQ(files(), 2u);
    put("Reef.dsv", "played on" + kDsMark);
    EXPECT_EQ(comes("Reef.dsv", "plain", "2026-01-02").error, "");
    EXPECT_EQ(text("Reef.dsv"), "-");
    EXPECT_EQ(text("Reef.sav"), "plain");
    EXPECT_EQ(text("Reef.dsv.orion-backup"), "played on" + kDsMark);
    EXPECT_EQ(files(), 2u);
    // Not started since: the console's own is the one under the other name.
    EXPECT_GT(orion::own_save_written(at("Reef.dsv")), 0);
    EXPECT_EQ(text("Reef.dsv"), "-");
    EXPECT_TRUE(comes("Reef.dsv", "plain", "2026-01-03").same);
}

// The other cores for the DS want what the cartridge holds and no more: one
// takes a save with DeSmuME's mark for none, and the game cannot save.
TEST_F(RommSavePlaces, OtherCoresGetASaveWithoutDeSmumesMark)
{
    EXPECT_EQ(orion::without_desmume_mark("held" + kDsMark), "held");
    EXPECT_EQ(orion::without_desmume_mark("held"), "held");
    EXPECT_EQ(orion::without_desmume_mark("|-DESMUME SAVE-|"), "|-DESMUME SAVE-|");
    EXPECT_EQ(orion::without_desmume_mark(""), "");
    EXPECT_EQ(comes("Reef.sav", "held" + kDsMark, "2026-01-01").error, "");
    EXPECT_EQ(text("Reef.sav"), "held");
    EXPECT_EQ(files(), 1u);
}

TEST(RommSaves, FindsTheNewestStateInAFolder)
{
    namespace fs = std::filesystem;
    const fs::path folder = fs::temp_directory_path() / "orion-states";
    fs::remove_all(folder);
    fs::create_directories(folder);
    std::ofstream(folder / "Moon Garden (USA).state1") << "one";
    std::ofstream(folder / "Other Game.state") << "other";
    EXPECT_EQ(orion::newest_state(folder.string(), "Moon Garden (USA)"),
              (folder / "Moon Garden (USA).state1").string());
    std::this_thread::sleep_for(std::chrono::milliseconds(1100));
    std::ofstream(folder / "Moon Garden (USA).state") << "newer";
    EXPECT_EQ(orion::newest_state(folder.string(), "Moon Garden (USA)"),
              (folder / "Moon Garden (USA).state").string());
    EXPECT_EQ(orion::newest_state(folder.string(), "Nothing"), "");
    fs::remove_all(folder);
}

// RetroArch can keep a picture of each state beside it, taken just after
// it: the newest file that begins like a state is then not one. Neither is
// a state still on its way from RomM.
TEST(RommSaves, OnlyRetroArchsOwnNamesAreStates)
{
    namespace fs = std::filesystem;
    const fs::path folder = fs::temp_directory_path() / "orion-state-names";
    fs::remove_all(folder);
    fs::create_directories(folder);
    const auto put = [&](const std::string &end, const std::string &bytes, int hours_ago)
    {
        const fs::path file = folder / ("Moon Garden" + end);
        std::ofstream(file, std::ios::binary) << bytes;
        fs::last_write_time(file, fs::file_time_type::clock::now() - std::chrono::hours(hours_ago));
        return file.string();
    };
    const std::string kept = put(".state3", "a state", 9);
    for (const char *other : {".state3.png", ".state.png", ".state.auto.png", ".state.auto.part",
                              ".state.auto.tmp", ".state.old", ".state 2", ".states", ".srm"})
        put(other, "not a state", 8);
    EXPECT_EQ(orion::newest_state(folder.string(), "Moon Garden"), kept);
    // All of RetroArch's own: the first slot, the others, the automatic one.
    int hours_ago = 7;
    for (const char *own : {".state", ".state1", ".state.auto", ".state999"})
    {
        const std::string newer = put(own, "a state", hours_ago--);
        EXPECT_EQ(orion::newest_state(folder.string(), "Moon Garden"), newer);
    }
    fs::remove_all(folder);
}

// Continue once took such a picture for the newest state and kept it as the
// automatic one. It would be the newest from then on, and loads nothing.
TEST(RommSaves, APictureKeptAsTheAutomaticStateIsPassedOver)
{
    namespace fs = std::filesystem;
    const fs::path folder = fs::temp_directory_path() / "orion-state-picture";
    fs::remove_all(folder);
    fs::create_directories(folder);
    const fs::path state = folder / "Moon Garden.state1";
    std::ofstream(state) << "a state";
    fs::last_write_time(state, fs::file_time_type::clock::now() - std::chrono::hours(1));
    std::ofstream(folder / "Moon Garden.state.auto", std::ios::binary)
        << "\x89PNG\r\n\x1a\n and the rest of a picture";
    EXPECT_EQ(orion::newest_state(folder.string(), "Moon Garden"), state.string());
    fs::remove_all(folder);
}

} // namespace
} // namespace hui
