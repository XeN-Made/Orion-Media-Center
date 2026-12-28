// ORION Media Center - Tests: a RomM server's game comes with all the files it is kept as.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/romm_copy.hpp"

#include "core/save_file.hpp"
#include "library/art_match.hpp"
#include "library/file_names.hpp"
#include "library/json.hpp"
#include "orion/romm.hpp"
#include "stand_in_console.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include <unistd.h>

namespace hui
{
namespace
{

namespace fs = std::filesystem;
using Names = std::vector<std::string>;
using Texts = std::map<std::string, std::string>;

std::vector<orion::RommFile> files_of(const Names &names)
{
    std::vector<orion::RommFile> files;
    for (const std::string &name : names)
    {
        orion::RommFile file;
        file.id = static_cast<long long>(files.size()) + 1;
        file.name = name;
        file.size = 100;
        files.push_back(std::move(file));
    }
    return files;
}

// What a game of these files starts from; texts are its sheets'.
Names starts(const Names &names, const Texts &texts = {}, const std::string &system = "psx",
             const std::string &game = "Vale")
{
    return orion::romm_set(files_of(names), game, system,
                           [&texts](const std::string &name)
                           {
                               const auto at = texts.find(name);
                               return at == texts.end() ? std::string() : at->second;
                           })
        .starts;
}

std::string cue_of(const Names &tracks)
{
    std::string text;
    for (const std::string &track : tracks)
        text += "FILE \"" + track + "\" BINARY\n  TRACK 01 MODE2/2352\n";
    return text;
}

TEST(RommSet, StartsADiscFromItsSheet)
{
    const Names tracks = {"Vale (Track 1).bin", "Vale (Track 2).bin"};
    const Texts cue = {{"Vale.cue", cue_of(tracks)}};
    EXPECT_EQ(starts({"Vale (Track 1).bin", "Vale (Track 2).bin", "Vale.cue"}, cue),
              Names{"Vale.cue"});
    const std::string gdi = "3\n1 0 4 2352 track01.bin 0\n2 600 0 2352 track02.raw 0\n"
                            "3 45000 4 2352 track03.bin 0\n";
    EXPECT_EQ(starts({"disc.gdi", "track01.bin", "track02.raw", "track03.bin"}, {{"disc.gdi", gdi}},
                     "dc"),
              Names{"disc.gdi"});
    EXPECT_EQ(starts({"Vale.ccd", "Vale.img", "Vale.sub"}), Names{"Vale.ccd"});
    EXPECT_EQ(starts({"Vale.mdf", "Vale.mds"}), Names{"Vale.mds"});
    // Two sheets of one disc: every emulator reads the .cue.
    EXPECT_EQ(starts({"Vale.ccd", "Vale.cue", "Vale.img"}, {{"Vale.cue", cue_of({"Vale.img"})}}),
              Names{"Vale.cue"});
}

TEST(RommSet, PutsTheDiscsInOrder)
{
    EXPECT_EQ(starts({"Vale (Disc 10).chd", "Vale (Disc 2).chd", "Vale (Disc 1).chd"}),
              (Names{"Vale (Disc 1).chd", "Vale (Disc 2).chd", "Vale (Disc 10).chd"}));
    // Each in a folder of its own, called the same.
    const Texts sheets = {{"Disc 1/Vale.cue", cue_of({"Vale.bin"})},
                          {"Disc 2/Vale.cue", cue_of({"Vale.bin"})}};
    EXPECT_EQ(starts({"Disc 2/Vale.bin", "Disc 2/Vale.cue", "Disc 1/Vale.bin", "Disc 1/Vale.cue"},
                     sheets),
              (Names{"Disc 1/Vale.cue", "Disc 2/Vale.cue"}));
    // Of two versions in one folder the one ORION would list.
    EXPECT_EQ(starts({"Vale (Japan).chd", "Vale (USA).chd"}),
              (Names{"Vale (USA).chd", "Vale (Japan).chd"}));
    // Four floppies.
    EXPECT_EQ(starts({"Vale (Disk 2).adf", "Vale (Disk 1).adf"}, {}, "amiga"),
              (Names{"Vale (Disk 1).adf", "Vale (Disk 2).adf"}));
}

// The player's own list says which disc is which, and leaves some out.
TEST(RommSet, FollowsTheGamesOwnList)
{
    const Names files = {"Vale.m3u", "Vale B.chd", "Vale A.chd", "Vale demo.chd"};
    EXPECT_EQ(starts(files, {{"Vale.m3u", "vale b.CHD\nVale A.chd\n"}}),
              (Names{"Vale B.chd", "Vale A.chd"}));
    // One that names nothing there is no help.
    EXPECT_EQ(starts(files, {{"Vale.m3u", "Moor.chd\n"}}),
              (Names{"Vale A.chd", "Vale B.chd", "Vale demo.chd"}));
}

TEST(RommSet, KnowsAnImageItsSheetDoesNotName)
{
    // The image was given another name, and its sheet still says the old one.
    EXPECT_EQ(starts({"Vale.bin", "Vale.cue"}, {{"Vale.cue", cue_of({"Old.bin"})}}),
              Names{"Vale.bin"});
    // The sheet of a disc that is not there starts nothing.
    EXPECT_EQ(starts({"Moor.cue", "Vale.chd"}, {{"Moor.cue", cue_of({"Moor.bin"})}}),
              Names{"Vale.chd"});
}

TEST(RommSet, StartsACartridgeWithWhatLiesBesideIt)
{
    EXPECT_EQ(starts({"Vale.sfc", "Vale.srm"}, {}, "snes"), Names{"Vale.sfc"});
    EXPECT_EQ(starts({"Vale-1.pcm", "Vale.msu", "Vale.sfc"}, {}, "snes"), Names{"Vale.sfc"});
    EXPECT_EQ(starts({"Vale.bin"}, {}, "genesis"), Names{"Vale.bin"});
    // Of several kinds the one that has the game's name, else the largest.
    EXPECT_EQ(starts({"Bonus.gbc", "Vale.gba"}, {}, "gba"), Names{"Vale.gba"});
    std::vector<orion::RommFile> files = files_of({"a.gba", "b.gbc"});
    files[1].size = 200;
    EXPECT_EQ(orion::romm_set(files, "Vale", "gba", [](const std::string &) { return ""; }).starts,
              Names{"b.gbc"});
}

// A folder of hundreds of games is no game on discs: a list of so many would
// be read in part, and the rest of them stay when it is deleted.
TEST(RommSet, StartsFromNoMoreThanAListHolds)
{
    Names files;
    for (int i = 0; i < 1200; ++i)
        files.push_back("Game " + std::to_string(i) + ".gba");
    const library::GameSet set =
        orion::romm_set(files_of(files), "Vale", "gba", [](const std::string &) { return ""; });
    EXPECT_EQ(set.starts.size(), 99u);
    EXPECT_EQ(set.starts.front(), "Game 0.gba");
    EXPECT_EQ(set.starts.size() + set.others.size(), files.size());
}

// A cabinet's hard disk lies beside the archive of its chips.
TEST(RommSet, StartsACabinetFromItsArchive)
{
    const Names files = {"vale.chd", "vale.zip"};
    EXPECT_EQ(starts(files, {}, "arcade", "vale"), Names{"vale.zip"});
    EXPECT_EQ(starts(files, {}, "neogeomvs", "vale"), Names{"vale.zip"});
    EXPECT_EQ(starts(files, {}, "psx", "vale"), Names{"vale.chd"});
    EXPECT_EQ(starts(files, {}, "neo-geo-cd", "vale"), Names{"vale.chd"});
    EXPECT_EQ(starts({"board.zip", "vale.zip"}, {}, "arcade", "vale"),
              (Names{"vale.zip", "board.zip"}));
}

TEST(RommSet, StartsAnUnpackedGameFromItsProgram)
{
    EXPECT_EQ(starts({"code/vale.rpx", "content/a.bin", "meta/meta.xml"}, {}, "wiiu"),
              Names{"code/vale.rpx"});
    EXPECT_EQ(starts({"00000000.app", "00000001.app", "title.tik", "title.tmd"}, {}, "wiiu"),
              Names{"title.tmd"});
    EXPECT_EQ(
        starts({"PS3_DISC.SFB", "PS3_GAME/PARAM.SFO", "PS3_GAME/USRDIR/EBOOT.BIN"}, {}, "ps3"),
        Names{"PS3_GAME/PARAM.SFO"});
    EXPECT_EQ(starts({"data/default.xex", "default.xex", "media/a.iso"}, {}, "xbox360"),
              Names{"default.xex"});
    EXPECT_EQ(starts({"4D53/00007000/AB12", "4D53/00007000/AB12.data/Data0000",
                      "4D53/00007000/AB12.data/Data0001"},
                     {}, "xbox360"),
              Names{"4D53/00007000/AB12"});
    EXPECT_EQ(starts({"data.000", "vale.scummvm"}, {}, "scummvm"), Names{"vale.scummvm"});
}

// Its core takes the whole of one packed; and what cannot be told is left to
// the server's archive too.
TEST(RommSet, LeavesAPcsGameToTheArchive)
{
    EXPECT_EQ(starts({"VALE.DAT", "VALE.EXE"}, {}, "dos"), Names{});
    EXPECT_EQ(starts({"VALE.CUE", "VALE.EXE"}, {}, "dos"), Names{});
    EXPECT_EQ(starts({"SETUP.EXE", "Vale.chd"}, {}, "psx"), Names{"Vale.chd"});
    EXPECT_EQ(starts({"Vale.sub"}), Names{});
    EXPECT_EQ(starts({}), Names{});
}

TEST(RommSet, NamesTheRestAsWell)
{
    const library::GameSet set =
        orion::romm_set(files_of({"Vale.bin", "Vale.cue", "Vale.sbi"}), "Vale", "psx",
                        [](const std::string &) { return cue_of({"Vale.bin"}); });
    EXPECT_EQ(set.starts, Names{"Vale.cue"});
    EXPECT_EQ(set.others, (Names{"Vale.bin", "Vale.sbi"}));
}

TEST(RommFiles, AreReadFromTheGamesPage)
{
    std::vector<orion::RommFile> files;
    ASSERT_TRUE(orion::parse_romm_files(
        R"({"id": 51, "fs_name": "Vale", "fs_path": "roms/psx", "files": [
            {"id": 7, "file_name": "Vale.cue", "file_path": "roms/psx/Vale",
             "full_path": "roms/psx/Vale/Vale.cue", "file_size_bytes": 90, "category": null},
            {"id": 8, "file_name": "More.bin", "file_path": "roms/psx/Vale/dlc",
             "full_path": "roms/psx/Vale/dlc/More.bin", "file_size_bytes": 5e9, "category": "DLC"},
            {"id": 9, "file_name": "Old.bin", "file_path": "roms/psx/Vale", "file_size_bytes": 3},
            {"id": 10, "file_name": "Gone.bin", "file_path": "roms/psx/Vale",
             "missing_from_fs": true},
            {"id": 11, "file_name": "../../keys.txt"},
            {"id": 12, "full_path": "roms/psx/Vale/../../../keys.txt"},
            {"id": 13, "file_name": "Vale.cue"},
            {"id": 14}
        ]})",
        &files));
    ASSERT_EQ(files.size(), 3u);
    EXPECT_EQ(files[0].id, 7);
    EXPECT_EQ(files[0].name, "Vale.cue");
    EXPECT_EQ(files[0].size, 90u);
    EXPECT_EQ(files[0].category, "");
    EXPECT_EQ(files[1].name, "dlc/More.bin");
    EXPECT_EQ(files[1].size, 5000000000u);
    EXPECT_EQ(files[1].category, "dlc");
    EXPECT_EQ(files[2].name, "Old.bin");

    // Older servers name them alone.
    ASSERT_TRUE(orion::parse_romm_files(
        R"({"fs_name": "Vale", "files": ["Vale.cue", {"filename": "Vale.bin", "size": 3}]})",
        &files));
    ASSERT_EQ(files.size(), 2u);
    EXPECT_EQ(files[0].id, 0);
    EXPECT_EQ(files[0].name, "Vale.cue");
    EXPECT_EQ(files[1].name, "Vale.bin");

    // No list of discs can hold a bar: these two would be one file here.
    ASSERT_TRUE(orion::parse_romm_files(
        R"({"fs_name": "Vale", "files": ["A|B.bin", "A_B.bin", "C.bin"]})", &files));
    ASSERT_EQ(files.size(), 2u);
    EXPECT_EQ(files[0].name, "A|B.bin");
    EXPECT_EQ(files[1].name, "C.bin");

    EXPECT_FALSE(orion::parse_romm_files("not a page", &files));
    EXPECT_FALSE(orion::parse_romm_files(R"({"files": []})", &files));
    EXPECT_FALSE(orion::parse_romm_files(R"({"fs_name": "Vale"})", &files));
}

Names own(const std::vector<std::pair<std::string, std::string>> &files)
{
    std::vector<orion::RommFile> listed;
    for (const auto &[name, category] : files)
    {
        orion::RommFile file;
        file.name = name;
        file.category = category;
        listed.push_back(std::move(file));
    }
    Names names;
    for (const orion::RommFile &file : orion::romm_own_files(listed))
        names.push_back(file.name);
    return names;
}

TEST(RommFiles, AreTheGamesAlone)
{
    // Its updates and add-ons are gigabytes that no emulator here installs.
    EXPECT_EQ(own({{"Vale.nsp", "game"},
                   {"update/Vale v2.nsp", "update"},
                   {"dlc/More.nsp", "dlc"},
                   {"manual/Vale.pdf", "manual"},
                   {"cover.jpg", ""},
                   {"readme.txt", ""}}),
              Names{"Vale.nsp"});
    // A folder of hacks is a game all the same.
    EXPECT_EQ(own({{"hack/Vale.sfc", "hack"}, {"manual/Vale.pdf", "manual"}, {"notes.txt", ""}}),
              Names{"hack/Vale.sfc"});
    // Its music and patches are none of that, nor is the rest of a download.
    EXPECT_EQ(own({{"hack/Vale.sfc", "hack"},
                   {"soundtrack/One.flac", "soundtrack"},
                   {"patch/Vale.ips", "patch"},
                   {"hack/Vale.sfc.part", "hack"}}),
              Names{"hack/Vale.sfc"});
    // Of a game kept unpacked, every file.
    EXPECT_EQ(own({{"code/vale.rpx", ""}, {"content/title.png", ""}, {"content/log.txt", ""}}),
              (Names{"code/vale.rpx", "content/title.png", "content/log.txt"}));
}

// A RomM server with a game that is a folder ("Vale", 51), and others that
// are a file each.
class RommCopy : public ::testing::Test
{
  protected:
    static constexpr const char *kBase = "http://nas:8080";

    void SetUp() override
    {
        const auto *test = ::testing::UnitTest::GetInstance()->current_test_info();
        root_ = fs::temp_directory_path() /
                ("orion-romm-" + std::string(test->name()) + "-" + std::to_string(::getpid()));
        fs::remove_all(root_);
        fs::create_directories(root_ / "romm/games/psx");
        console_.set_web([this](const testing::StandInConsole::Request &asked)
                         { return answer(asked); });
    }
    void TearDown() override
    {
        fs::remove_all(root_);
    }

    // A file of the game that is a folder.
    void put(const std::string &name, const std::string &text, const std::string &category = "")
    {
        names_.push_back(name);
        texts_[name] = text;
        kinds_[name] = category;
    }
    // A game that is a file.
    void put_game(long long id, const std::string &file, const std::string &text)
    {
        orion::RommGame game;
        game.id = id;
        game.platform_id = 1;
        game.fs_slug = "psx";
        game.name = file;
        game.fs_name = file;
        games_.push_back(game);
        flat_[orion::romm_content_url(kBase, game)] = text;
        ASSERT_EQ(save::write_atomic((root_ / "romm-games.tsv").string(),
                                     orion::romm_catalogue_text(games_)),
                  "");
    }

    std::string page() const
    {
        std::string text = R"({"id": 51, "fs_name": "Vale", "fs_path": "roms/psx", "files": [)";
        for (std::size_t i = 0; i < names_.size(); ++i)
        {
            const std::string &name = names_[i];
            text += i == 0 ? "" : ", ";
            text += "{" + (ids_ ? "\"id\": " + std::to_string(700 + i) + ", " : std::string()) +
                    "\"file_name\": " + json::quote(library::file_of(name)) +
                    ", \"full_path\": " + json::quote("roms/psx/Vale/" + name) +
                    ", \"file_size_bytes\": " + std::to_string(texts_.at(name).size()) +
                    ", \"category\": " + json::quote(kinds_.at(name)) + "}";
        }
        return text + "]}";
    }

    testing::StandInConsole::Answer answer(const testing::StandInConsole::Request &asked)
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        asked_.push_back(asked.url.substr(std::string(kBase).size()));
        if (asked.headers != Names{"Authorization: Bearer tok-51"})
            return {false, "", "HTTP 401"};
        if (asked_.size() == dies_at_)
            return {false, "", "the server did not answer"};
        const std::string game = std::string(kBase) + "/api/roms/51";
        if (asked.url == game)
            return {true, page_.empty() ? page() : page_, ""};
        const std::size_t id = asked.url.find("?file_ids=");
        if (asked.url.rfind(game + "/content/", 0) == 0 && id != std::string::npos)
        {
            const std::string &name = names_.at(std::stoul(asked.url.substr(id + 10)) - 700);
            const std::string file(library::file_of(name));
            if (asked.url.substr(0, id) != game + "/content/" + library::url_encode(file) ||
                name == gone_)
                return {false, "", "HTTP 404"};
            return {true, texts_.at(name), ""};
        }
        if (asked.url == game + "/content/Vale.zip")
            return {true, names_.size() == 1 ? texts_.at(names_.front()) : "all of it, packed", ""};
        const auto flat = flat_.find(asked.url);
        return flat == flat_.end() ? testing::StandInConsole::Answer{false, "", "HTTP 404"}
                                   : testing::StandInConsole::Answer{true, flat->second, ""};
    }

    // Fetches the folder's game, or one of the others by its file. What went
    // wrong, or nothing.
    std::string fetch(const std::string &file = "Vale.m3u", std::size_t limit = 1u << 20)
    {
        orion::RommGame game;
        game.id = 51;
        game.fs_slug = "psx";
        game.fs_name = "Vale";
        game.multi = true;
        for (const orion::RommGame &other : games_)
        {
            if (other.fs_name == file)
                game = other;
        }
        along_.whole = 0;
        std::string error;
        const bool came = orion::download_romm_file(
            root_.string(), orion::romm_content_url(kBase, game), {"Authorization: Bearer tok-51"},
            here(file), limit, &along_, &error);
        EXPECT_EQ(came, error.empty()) << error;
        EXPECT_EQ(along_.running, 0u);
        return error;
    }
    std::string here(const std::string &file) const
    {
        return (root_ / "romm/games/psx" / file).string();
    }
    // Every file that has come, in order of their names.
    Names files() const
    {
        Names found;
        const fs::path folder = root_ / "romm/games/psx";
        for (const auto &entry : fs::recursive_directory_iterator(folder))
        {
            if (entry.is_regular_file())
                found.push_back(fs::relative(entry.path(), folder).string());
            else if (fs::is_empty(entry.path()))
                found.push_back(fs::relative(entry.path(), folder).string() + "/");
        }
        std::sort(found.begin(), found.end());
        return found;
    }
    std::string text_of(const std::string &file) const
    {
        std::string text;
        save::read_file(here(file), &text);
        return text;
    }
    // What the list says the game starts from.
    Names starts_from() const
    {
        const auto set = library::read_set(here("Vale.m3u"));
        return set == nullptr ? Names{} : set->starts;
    }

    fs::path root_;
    std::mutex mutex_;
    Names names_; // of the folder's files
    Texts texts_;
    Texts kinds_;
    bool ids_ = true;         // the server gives a file by itself
    std::string page_;        // in place of the page made from the above
    std::string gone_;        // one that is not on the server's drive any more
    std::size_t dies_at_ = 0; // the question that has no answer
    std::vector<orion::RommGame> games_;
    Texts flat_; // the others' files by their addresses
    Names asked_;
    orion::CameAlong along_;
    testing::StandInConsole console_; // last: its web looks at all of these
};

TEST_F(RommCopy, ADiscComesWithItsTracks)
{
    put("Vale (Track 1).bin", "one");
    put("Vale (Track 2).bin", "music");
    put("Vale.cue", cue_of({"Vale (Track 1).bin", "Vale (Track 2).bin"}));
    ASSERT_EQ(fetch(), "");
    EXPECT_EQ(files(), (Names{"Vale.m3u", "Vale/Vale (Track 1).bin", "Vale/Vale (Track 2).bin",
                              "Vale/Vale.cue"}));
    EXPECT_EQ(text_of("Vale/Vale (Track 2).bin"), "music");
    EXPECT_EQ(starts_from(), Names{"Vale/Vale.cue"});
    // Its page, then a question a file, the sheet first.
    EXPECT_EQ(asked_, (Names{"/api/roms/51", "/api/roms/51/content/Vale.cue?file_ids=702",
                             "/api/roms/51/content/Vale%20%28Track%201%29.bin?file_ids=700",
                             "/api/roms/51/content/Vale%20%28Track%202%29.bin?file_ids=701"}));
    // What Activity counts: all of it.
    EXPECT_EQ(along_.whole, 8 + texts_.at("Vale.cue").size());
}

TEST_F(RommCopy, AGameOnSeveralDiscsIsAListOfThem)
{
    for (const char *disc : {"Vale (Disc 1)", "Vale (Disc 2)"})
    {
        put(std::string(disc) + ".bin", disc);
        put(std::string(disc) + ".cue", cue_of({std::string(disc) + ".bin"}));
    }
    ASSERT_EQ(fetch(), "");
    EXPECT_EQ(starts_from(), (Names{"Vale/Vale (Disc 1).cue", "Vale/Vale (Disc 2).cue"}));
    EXPECT_EQ(text_of("Vale/Vale (Disc 2).bin"), "Vale (Disc 2)");
}

TEST_F(RommCopy, UpdatesStayOnTheServer)
{
    put("Vale.chd", "the game");
    put("update/Vale v2.chd", "more", "update");
    put("manual/Vale.pdf", "a book", "manual");
    ASSERT_EQ(fetch(), "");
    EXPECT_EQ(files(), (Names{"Vale.m3u", "Vale/Vale.chd"}));
}

// The names in a sheet made on a PC, which knows no difference.
TEST_F(RommCopy, FilesAreCalledAsTheSheetHasThem)
{
    put("vale.BIN", "one");
    put("Vale.cue", cue_of({"Vale.bin"}));
    ASSERT_EQ(fetch(), "");
    EXPECT_EQ(files(), (Names{"Vale.m3u", "Vale/Vale.bin", "Vale/Vale.cue"}));
}

// Two sheets, one of which has the file's name as it is.
TEST_F(RommCopy, AFileKeepsANameThatOneSheetHas)
{
    put("track01.bin", "one");
    put("Vale.cue", cue_of({"TRACK01.BIN"}));
    put("Vale.gdi", "1\n1 0 4 2352 track01.bin 0\n");
    ASSERT_EQ(fetch(), "");
    EXPECT_EQ(text_of("Vale/track01.bin"), "one");
}

// Two dumps in one folder of a server that tells "A.bin" from "a.bin".
TEST_F(RommCopy, NoFileTakesTheNameOfAnother)
{
    put("TRACK01.BIN", "other");
    put("track01.bin", "one");
    put("Vale.cue", cue_of({"track01.bin"}));
    ASSERT_EQ(fetch(), "");
    EXPECT_EQ(text_of("Vale/track01.bin"), "one");
    EXPECT_EQ(text_of("Vale/TRACK01.BIN"), "other");
}

// Nor do two take the one name that the sheet has.
TEST_F(RommCopy, OneOfTwoIsCalledAsTheSheetHasIt)
{
    put("TRACK01.BIN", "one");
    put("Track01.bin", "other");
    put("Vale.cue", cue_of({"track01.bin"}));
    ASSERT_EQ(fetch(), "");
    EXPECT_EQ(text_of("Vale/track01.bin"), "one");
    EXPECT_EQ(text_of("Vale/Track01.bin"), "other");
}

// A bar cannot be in a list of discs, but in a sheet it can.
TEST_F(RommCopy, ATrackKeepsANameThatNoListHolds)
{
    put("A|B.bin", "one");
    put("A|B.cue", cue_of({"A|B.bin"}));
    ASSERT_EQ(fetch(), "");
    EXPECT_EQ(files(), (Names{"Vale.m3u", "Vale/A_B.cue", "Vale/A|B.bin"}));
    EXPECT_EQ(starts_from(), Names{"Vale/A_B.cue"});
}

// It may name them in other capitals. ORION writes a list of its own.
TEST_F(RommCopy, AListInTheFolderRenamesNoDisc)
{
    put("Vale (Disc 1).chd", "one");
    put("Vale (Disc 2).chd", "two");
    put("Vale.m3u", "vale (disc 1).CHD\nvale (disc 2).CHD\n");
    ASSERT_EQ(fetch(), "");
    EXPECT_EQ(files(), (Names{"Vale.m3u", "Vale/Vale (Disc 1).chd", "Vale/Vale (Disc 2).chd",
                              "Vale/Vale.m3u"}));
    EXPECT_EQ(starts_from(), (Names{"Vale/Vale (Disc 1).chd", "Vale/Vale (Disc 2).chd"}));
}

// ORION was closed as the files were being given their names.
TEST_F(RommCopy, WhatIsHereWholeIsNotAskedForAgain)
{
    put("Vale (Disc 1).chd", "one");
    put("Vale (Disc 2).chd", "two");
    put("Vale (Disc 3).chd", "three");
    fs::create_directories(root_ / "romm/games/psx/Vale");
    ASSERT_EQ(save::write_atomic(here("Vale/Vale (Disc 2).chd"), "TWO"), "");
    ASSERT_EQ(save::write_atomic(here("Vale/Vale (Disc 3).chd"), "thr"), ""); // not all of it
    ASSERT_EQ(fetch(), "");
    EXPECT_EQ(asked_,
              (Names{"/api/roms/51", "/api/roms/51/content/Vale%20%28Disc%201%29.chd?file_ids=700",
                     "/api/roms/51/content/Vale%20%28Disc%203%29.chd?file_ids=702"}));
    EXPECT_EQ(text_of("Vale/Vale (Disc 2).chd"), "TWO");
    EXPECT_EQ(text_of("Vale/Vale (Disc 3).chd"), "three");
    EXPECT_EQ(starts_from().size(), 3u);
}

TEST_F(RommCopy, NothingStaysOfAGameThatDidNotComeWhole)
{
    put("Vale (Disc 1).chd", "one");
    put("extra/Vale (Disc 2).chd", "two");
    put("Vale (Disc 3).chd", "three");
    dies_at_ = 4; // its page, two discs, and then
    EXPECT_EQ(fetch(), "the server did not answer");
    EXPECT_EQ(files(), Names{});
    dies_at_ = 0;
    EXPECT_EQ(fetch(), "");
    EXPECT_EQ(files().size(), 4u);
}

// The server lists a file that its drive has not got any more.
TEST_F(RommCopy, AFileThatIsGoneIsLeftOut)
{
    put("Vale (Disc 1).chd", "one");
    put("Vale (Disc 2).chd", "two");
    gone_ = "Vale (Disc 2).chd";
    ASSERT_EQ(fetch(), "");
    EXPECT_EQ(starts_from(), Names{"Vale/Vale (Disc 1).chd"});
    EXPECT_EQ(files(), (Names{"Vale.m3u", "Vale/Vale (Disc 1).chd"}));
}

TEST_F(RommCopy, AGameWithNothingToStartSaysWhatIsMissing)
{
    put("Vale.chd", "one");
    gone_ = "Vale.chd";
    EXPECT_EQ(fetch(), "Vale.chd: No such file or directory");
    EXPECT_EQ(files(), Names{});
}

// All of its files together have the room one has.
TEST_F(RommCopy, StopsAtTheLimitForAllOfThem)
{
    put("Vale (Disc 1).chd", std::string(600, 'a'));
    put("Vale (Disc 2).chd", std::string(600, 'b'));
    EXPECT_EQ(fetch("Vale.m3u", 1000), "too large");
    EXPECT_EQ(files(), Names{});
    EXPECT_EQ(fetch("Vale.m3u", 1200), "");
}

TEST_F(RommCopy, APcsGameComesPacked)
{
    put("VALE.EXE", "run");
    put("VALE.DAT", "all else");
    ASSERT_EQ(fetch(), "");
    EXPECT_EQ(files(), (Names{"Vale.m3u", "Vale/Vale.zip"}));
    EXPECT_EQ(text_of("Vale/Vale.zip"), "all of it, packed");
    EXPECT_EQ(starts_from(), Names{"Vale/Vale.zip"});
    EXPECT_EQ(asked_.back(), "/api/roms/51/content/Vale.zip");
}

// A game kept unpacked can be thousands of files: a question each would take
// longer than the game.
TEST_F(RommCopy, AGameOfThousandsOfFilesComesPacked)
{
    put("code/vale.rpx", "run");
    for (int i = 0; i < 3000; ++i)
        put("content/" + std::to_string(i) + ".bin", "x");
    ASSERT_EQ(fetch(), "");
    EXPECT_EQ(files(), (Names{"Vale.m3u", "Vale/Vale.zip"}));
    EXPECT_EQ(asked_, (Names{"/api/roms/51", "/api/roms/51/content/Vale.zip"}));
}

// Before RomM's files had numbers they could not be asked for one by one.
TEST_F(RommCopy, AnOlderServerSendsThemPacked)
{
    ids_ = false;
    put("Vale (Disc 1).chd", "one");
    put("Vale (Disc 2).chd", "two");
    ASSERT_EQ(fetch(), "");
    EXPECT_EQ(files(), (Names{"Vale.m3u", "Vale/Vale.zip"}));
    // Of one file it makes no archive, whatever the address says.
    fs::remove_all(root_ / "romm/games/psx/Vale");
    names_.pop_back();
    ASSERT_EQ(fetch(), "");
    EXPECT_EQ(files(), (Names{"Vale.m3u", "Vale/Vale (Disc 1).chd"}));
    EXPECT_EQ(text_of("Vale/Vale (Disc 1).chd"), "one");
}

TEST_F(RommCopy, APageThatSaysNothingLeavesTheArchive)
{
    put("Vale (Disc 1).chd", "one");
    put("Vale (Disc 2).chd", "two");
    page_ = "<html>a proxy's page</html>";
    ASSERT_EQ(fetch(), "");
    EXPECT_EQ(files(), (Names{"Vale.m3u", "Vale/Vale.zip"}));
}

TEST_F(RommCopy, AServerThatIsOffSaysSo)
{
    put("Vale.chd", "one");
    dies_at_ = 1;
    EXPECT_EQ(fetch(), "the server did not answer");
    EXPECT_EQ(asked_.size(), 1u);
    EXPECT_EQ(files(), Names{});
}

// Its files lie loose in the system's folder: each is a game on the server.
TEST_F(RommCopy, ALooseSheetBringsItsTracks)
{
    put_game(60, "Moor.cue", cue_of({"Moor (Track 1).bin", "Moor (Track 2).bin"}));
    put_game(61, "Moor (Track 1).bin", "one");
    put_game(62, "moor (track 2).BIN", "two");
    ASSERT_EQ(fetch("Moor.cue"), "");
    EXPECT_EQ(files(), (Names{"Moor (Track 1).bin", "Moor (Track 2).bin", "Moor.cue"}));
    EXPECT_EQ(text_of("Moor (Track 2).bin"), "two");
    // One that is not there at all.
    put_game(63, "Fen.cue", cue_of({"Fen.bin"}));
    EXPECT_EQ(fetch("Fen.cue"), "Fen.bin: No such file or directory");
    EXPECT_EQ(files().size(), 3u);
}

TEST_F(RommCopy, ALooseListBringsItsDiscs)
{
    put_game(60, "Moor.m3u", "Moor (Disc 1).cue\nMoor (Disc 2).chd\n");
    put_game(61, "Moor (Disc 1).cue", cue_of({"Moor (Disc 1).bin"}));
    put_game(62, "Moor (Disc 1).bin", "one");
    put_game(63, "Moor (Disc 2).chd", "two");
    ASSERT_EQ(fetch("Moor.m3u"), "");
    EXPECT_EQ(files(),
              (Names{"Moor (Disc 1).bin", "Moor (Disc 1).cue", "Moor (Disc 2).chd", "Moor.m3u"}));
    EXPECT_EQ(library::read_set(here("Moor.m3u")), nullptr); // the player's own
}

TEST_F(RommCopy, AnyOtherGameIsItsFile)
{
    put_game(60, "Moor.chd", "a disc");
    ASSERT_EQ(fetch("Moor.chd"), "");
    EXPECT_EQ(text_of("Moor.chd"), "a disc");
    EXPECT_EQ(asked_, Names{"/api/roms/60/content/Moor.chd"});
}

} // namespace
} // namespace hui
