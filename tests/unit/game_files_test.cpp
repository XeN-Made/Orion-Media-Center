// ORION Media Center - Tests: a game's files (sheets and their tracks, lists of discs, folders).
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/game_files.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <unistd.h>

namespace hui
{
namespace
{

void write_file(const std::filesystem::path &path, const std::string &bytes)
{
    std::filesystem::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << bytes;
}

// What a sheet names, a comma between two; "?" after one the disc plays
// without.
std::string named_in(const char *file, std::string_view text)
{
    std::string names;
    for (const library::NamedFile &one : library::files_named(file, text))
        names += (names.empty() ? "" : ", ") + one.name + (one.needed ? "" : "?");
    return names;
}

TEST(GameFiles, ASheetNamesItsFiles)
{
    // In quotes and bare, by a PC's own folders (its name is what counts),
    // in a folder below, twice.
    EXPECT_EQ(named_in("Fen.cue", "FILE \"Fen (1).bin\" BINARY\r\n  TRACK 01 MODE2/2352\r\n"
                                  "file fen2.wav WAVE\nREM FILE \"no.bin\" BINARY\n"
                                  "FILE \"C:\\dumps\\Fen 3.bin\" BINARY\n"
                                  "FILE \"\\\\nas\\old\\Fen 4.bin\" BINARY\n"
                                  "FILE \"cd\\Fen 5.bin\" BINARY\nFILE \"./Fen 6.bin\" BINARY\n"
                                  "FILE \"Fen (1).bin\" BINARY\nFILE\nFILE \"open.bin BINARY\n"),
              "Fen (1).bin, fen2.wav, Fen 3.bin, Fen 4.bin, cd/Fen 5.bin, Fen 6.bin");
    EXPECT_EQ(named_in("Glass.GDI", "2\n1 0 4 2352 track01.bin 0\n2 756 0 2352 \"track 02.raw\" 0"),
              "track01.bin, track 02.raw");
    // By their own names, in the letters of their sheet's ending.
    EXPECT_EQ(named_in("Fen.ccd", ""), "Fen.img, Fen.sub?");
    EXPECT_EQ(named_in("FEN.CCD", ""), "FEN.IMG, FEN.SUB?");
    EXPECT_EQ(named_in("/mnt/usb0/psx/Mr. Fen.mds", "not text"), "Mr. Fen.mdf");
    // A list's discs, with RetroArch's names for them, and remarks.
    EXPECT_EQ(named_in("Fen.m3u", "\xEF\xBB\xBF"
                                  "Fen (Disc 1).cue\r\n\r\n# the rest\r\n"
                                  " ./Fen (Disc 2).cue | Second disc\r\n|A name alone\n"
                                  "more\\Fen (Disc 3).chd\n/mnt/usb0/Fen (Disc 4).chd"),
              "Fen (Disc 1).cue, Fen (Disc 2).cue, more/Fen (Disc 3).chd, "
              "/mnt/usb0/Fen (Disc 4).chd");
    EXPECT_EQ(named_in("Fen.bin", "FILE \"Fen.bin\" BINARY"), "");
    EXPECT_EQ(named_in("cue", "FILE \"Fen.bin\" BINARY"), "");
    // A text of nothing but names is a mistake, and not read for ever.
    std::string many;
    for (int i = 0; i < 5000; ++i)
        many += std::to_string(i) + ".chd\n";
    EXPECT_EQ(library::files_named("Fen.m3u", many).size(), 1000u);
}

TEST(GameFiles, TellsWhichNamesStayBelowTheirFolder)
{
    for (const char *name : {"Fen.bin", "cd/Fen.bin", "Wait... What.bin", "..Fen", "a/b/c"})
        EXPECT_TRUE(library::stays_below(name)) << name;
    for (const char *name :
         {"", "..", "/mnt/usb0/Fen.bin", "../Fen.bin", "cd/../../Fen.bin", "a/.."})
        EXPECT_FALSE(library::stays_below(name)) << name;
}

// Which files of a folder go with a sheet that is there: "Fen.bin > Fen.cue",
// a line each. texts is what the sheets say, for a folder that can be read.
struct Tracks
{
    std::map<std::string, std::string> texts{};
    std::vector<std::string> asked{}; // the sheets that were read
    std::string refused{};            // the ending of a sheet the emulator does not take

    std::string in(const std::vector<std::string> &names, bool can_read = true)
    {
        asked.clear();
        const std::vector<int> sheets = library::sheets_of_tracks(
            names, [&](std::size_t, std::size_t sheet)
            { return refused.empty() || !names[sheet].ends_with(refused); },
            can_read ? [this](const std::string &sheet)
                     {
                         asked.push_back(sheet);
                         return texts[sheet];
                     }
                     : std::function<std::string(const std::string &)>());
        EXPECT_EQ(sheets.size(), names.size());
        std::string lines;
        for (std::size_t i = 0; i < sheets.size(); ++i)
        {
            if (sheets[i] >= 0)
                lines += names[i] + " > " + names[static_cast<std::size_t>(sheets[i])] + "\n";
        }
        return lines;
    }
};

TEST(GameFiles, ATrackGoesWithTheSheetOfItsName)
{
    Tracks tracks;
    EXPECT_EQ(tracks.in({"Fen.bin", "Fen.cue"}), "Fen.bin > Fen.cue\n");
    EXPECT_EQ(
        tracks.in({"Moor (USA) (Track 1).bin", "Moor (USA) (Track 02).bin", "Moor (USA).cue"}),
        "Moor (USA) (Track 1).bin > Moor (USA).cue\n"
        "Moor (USA) (Track 02).bin > Moor (USA).cue\n");
    // Each disc's to its own.
    EXPECT_EQ(tracks.in({"Moor (Disc 1) (Track 1).bin", "Moor (Disc 1).cue",
                         "Moor (Disc 2) (Track 1).bin", "Moor (Disc 2).cue"}),
              "Moor (Disc 1) (Track 1).bin > Moor (Disc 1).cue\n"
              "Moor (Disc 2) (Track 1).bin > Moor (Disc 2).cue\n");
    // As other programs number them, in any letters.
    EXPECT_EQ(tracks.in({"VALE.CUE", "vale - track 2.WAV", "vale_track03.ogg", "Vale [Track 4].bin",
                         "Vale.Track 5.iso"}),
              "vale - track 2.WAV > VALE.CUE\nvale_track03.ogg > VALE.CUE\n"
              "Vale [Track 4].bin > VALE.CUE\nVale.Track 5.iso > VALE.CUE\n");
    EXPECT_TRUE(tracks.asked.empty()); // their names said it all
    // Whole discs, other games, and tracks with no sheet: games.
    EXPECT_EQ(tracks.in({"Fen.cue", "Fen.chd", "Fen.pbp"}), "");
    EXPECT_EQ(tracks.in({"Sound.cue", "Soundtrack 2.bin", "Sound 2.bin", "Sound (Disc 2).bin",
                         "Sound (Track 1.bin", "Sound Track.bin"}),
              "");
    EXPECT_EQ(tracks.in({"Moor (Track 1).bin", "Moor (Track 2).bin"}), "");
    EXPECT_EQ(tracks.in({}), "");
}

TEST(GameFiles, ASheetIsReadOnlyForWhatNoNameExplains)
{
    Tracks tracks;
    tracks.texts["Glass.gdi"] = "2\n1 0 4 2352 track01.bin 0\n2 756 0 2352 TRACK02.RAW 0\n";
    tracks.texts["Odd (Europe).cue"] = "FILE \"ODD.BIN\" BINARY\n";
    EXPECT_EQ(tracks.in({"Fen.bin", "Fen.cue", "Glass.gdi", "Odd (Europe).cue", "odd.bin",
                         "other.bin", "track01.bin", "track02.raw"}),
              "Fen.bin > Fen.cue\nodd.bin > Odd (Europe).cue\ntrack01.bin > Glass.gdi\n"
              "track02.raw > Glass.gdi\n");
    EXPECT_EQ(tracks.asked, (std::vector<std::string>{"Glass.gdi", "Odd (Europe).cue"}));
    // Once all is explained the rest is left alone.
    EXPECT_EQ(tracks.in({"Glass.gdi", "Odd (Europe).cue", "track01.bin"}),
              "track01.bin > Glass.gdi\n");
    EXPECT_EQ(tracks.asked, std::vector<std::string>{"Glass.gdi"});
    // A folder of sheets that have lost their discs is not read whole.
    std::vector<std::string> many = {"other.bin"};
    for (int i = 0; i < 1000; ++i)
        many.push_back("Lost " + std::to_string(i) + ".cue");
    EXPECT_EQ(tracks.in(many), "");
    EXPECT_EQ(tracks.asked.size(), 200u);
}

// A network drive's files are known by their names alone.
TEST(GameFiles, ANameSaysItsTrackWhereNoSheetCanBeRead)
{
    Tracks tracks;
    EXPECT_EQ(tracks.in({"Glass.gdi", "other.bin", "track01.bin", "track02.raw"}, false),
              "track01.bin > Glass.gdi\ntrack02.raw > Glass.gdi\n");
    EXPECT_EQ(
        tracks.in({"Moor (USA).cue", "Moor (U) (Track 1).bin", "Reed (Track 1).bin", "MOOR.BIN"},
                  false),
        "Moor (U) (Track 1).bin > Moor (USA).cue\n");
    // A sheet whose files are there needs none of another's.
    EXPECT_EQ(tracks.in({"Fen.bin", "Fen.cue", "track01.bin"}, false), "Fen.bin > Fen.cue\n");
    EXPECT_TRUE(tracks.asked.empty());
}

TEST(GameFiles, OfTwoSheetsTheOneTheEmulatorTakes)
{
    Tracks tracks;
    const std::vector<std::string> names = {"Fen.cue", "Fen.img", "Fen.ccd"};
    EXPECT_EQ(tracks.in(names), "Fen.img > Fen.ccd\n"); // as where a game is listed once
    tracks.refused = ".ccd";
    EXPECT_EQ(tracks.in(names), "Fen.img > Fen.cue\n");
    tracks.refused = ".cue";
    EXPECT_EQ(tracks.in({"Fen.cue", "Fen.iso"}), ""); // it takes the image alone
    tracks.texts["Odd.cue"] = "FILE \"o.bin\" BINARY\n";
    EXPECT_EQ(tracks.in({"Odd.cue", "o.bin"}), "");
    EXPECT_EQ(tracks.in({"Odd.cue", "track01.bin"}, false), "");
}

// An image that was given another name, its sheet not told: no emulator
// finds it by the sheet. It is the game's all the same.
TEST(GameFiles, AStaleSheetsImageIsTheOneOfItsName)
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "hui-stale-sheets";
    fs::remove_all(root);
    const auto beside = [&](const char *sheet)
    {
        const std::string image = library::image_beside((root / sheet).string());
        return image.empty() ? image : fs::path(image).lexically_relative(root).string();
    };
    const auto with = [&](const char *sheet)
    {
        std::string names;
        for (const std::string &file : library::companion_files((root / sheet).string()))
            names += (names.empty() ? "" : ", ") + fs::path(file).filename().string();
        return names;
    };
    const std::string old = "FILE \"as dumped.bin\" BINARY\n";
    write_file(root / "Fen.cue", old);
    write_file(root / "Fen.bin", std::string(3000, 'x'));
    write_file(root / "Fen.txt", "notes");
    EXPECT_EQ(beside("Fen.cue"), "Fen.bin");
    EXPECT_EQ(with("Fen.cue"), "Fen.bin"); // removed with it, and counted
    EXPECT_EQ(library::game_bytes((root / "Fen.cue").string()), old.size() + 3000);
    // Whole again: the sheet it is.
    write_file(root / "as dumped.bin", std::string(200, 'x'));
    EXPECT_EQ(beside("Fen.cue"), "");
    EXPECT_EQ(with("Fen.cue"), "as dumped.bin");
    EXPECT_EQ(library::game_bytes((root / "Fen.cue").string()), old.size() + 200);
    // One of its tracks is not there.
    write_file(root / "Moor.cue", "FILE \"as dumped.bin\" BINARY\nFILE \"gone.wav\" WAVE\n");
    write_file(root / "Moor.IMG", "image");
    EXPECT_EQ(beside("Moor.cue"), "Moor.IMG");
    // An image another sheet names is that one's.
    write_file(root / "Reed.cue", "FILE \"lost.bin\" BINARY\n");
    write_file(root / "Reed.iso", "image");
    write_file(root / "Reed (backup).cue", "FILE \"Reed.iso\" BINARY\n");
    EXPECT_EQ(beside("Reed.cue"), "Reed.iso");
    EXPECT_EQ(with("Reed.cue"), "");
    // A sheet with nothing in it tells an emulator nothing.
    write_file(root / "Kiln.cue", "");
    write_file(root / "Kiln.bin", "image");
    EXPECT_EQ(beside("Kiln.cue"), "Kiln.bin");
    // No image of its name, no such sheet, and sheets of other kinds.
    write_file(root / "Vale.cue", old + "FILE \"gone.wav\" WAVE\n");
    write_file(root / "Glass.gdi", "1\n1 0 4 2352 gone.bin 0\n");
    write_file(root / "Glass.bin", "image");
    write_file(root / "Lone.bin", "image");
    for (const char *sheet : {"Vale.cue", "Glass.gdi", "Lone.cue", "Lone.bin"})
        EXPECT_EQ(beside(sheet), "") << sheet;
    fs::remove_all(root);
}

// A disc kept as a sheet and its tracks is one game. Remove erased the
// sheet, a few hundred bytes, and left the tracks, the whole disc, on the
// drive with nothing listing them.
TEST(GameFiles, ADiscsTracksGoWithItsSheet)
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "hui-disc-tracks";
    fs::remove_all(root);
    fs::create_directories(root / "elsewhere");
    const auto companions = [&](const char *sheet)
    {
        std::vector<std::string> names;
        for (const std::string &file : library::companion_files((root / sheet).string()))
        {
            EXPECT_EQ(fs::path(file).parent_path(), root) << file;
            names.push_back(fs::path(file).filename().string());
        }
        std::sort(names.begin(), names.end());
        return names;
    };
    const auto track = [&](const char *name) { write_file(root / name, "track"); };

    // A sheet as a Windows tool saves it: its mark first, names in quotes
    // and bare, one with that PC's folders.
    write_file(root / "Quiet Bay.cue",
               std::string("\xEF\xBB\xBF") +
                   "FILE \"Quiet Bay (Track 1).bin\" BINARY\r\n  TRACK 01 MODE2/2352\r\n"
                   "    INDEX 01 00:00:00\r\n"
                   "file \"C:\\dumps\\Quiet Bay (Track 2).bin\" BINARY\r\n  TRACK 02 AUDIO\r\n"
                   "FILE bare.bin BINARY\r\n  TRACK 03 AUDIO\r\n"
                   "FILE \"Quiet Bay (Track 1).bin\" BINARY\r\n" // named twice
                   "FILE \"missing.bin\" BINARY\r\n"
                   "FILE \"../elsewhere/far.bin\" BINARY\r\n" // another folder's
                   "FILE \"elsewhere\" BINARY\r\n"            // a folder
                   "FILE \"linked.bin\" BINARY\r\n"           // a link
                   "FILE \"Quiet Bay.cue\" BINARY\r\n"        // itself
                   "FILE \"shared.bin\" BINARY\r\n"
                   "REM FILE \"remark.bin\" BINARY\r\n");
    track("Quiet Bay (Track 1).bin");
    track("Quiet Bay (Track 2).bin");
    track("bare.bin");
    track("far.bin"); // here too, but the sheet means the one elsewhere
    track("elsewhere/far.bin");
    track("elsewhere/target.bin");
    fs::create_symlink(root / "elsewhere" / "target.bin", root / "linked.bin");
    track("shared.bin");
    track("remark.bin");
    track("Unrelated.bin");
    track("BARE.BIN"); // differs in case alone: the sheet spells the other one
    // Another game's sheet names one of the tracks too.
    write_file(root / "Other Game.cue", "FILE \"SHARED.BIN\" BINARY\n  TRACK 01 AUDIO\n");
    EXPECT_EQ(companions("Quiet Bay.cue"),
              (std::vector<std::string>{"Quiet Bay (Track 1).bin", "Quiet Bay (Track 2).bin",
                                        "bare.bin"}));

    // A Dreamcast disc: the track count, then a track a line.
    write_file(root / "Glass Run.gdi", "3\n1 0 4 2352 track01.bin 0\n2 756 0 2352 track02.raw 0\n"
                                       "3 45000 4 2352 \"track 03.bin\" 0\n");
    track("track01.bin");
    track("track02.raw");
    track("track 03.bin");
    EXPECT_EQ(companions("Glass Run.gdi"),
              (std::vector<std::string>{"track 03.bin", "track01.bin", "track02.raw"}));

    // Images that go by the sheet's name, whatever case their ending is in.
    write_file(root / "Night Drive.ccd", "[CloneCD]\n");
    track("Night Drive.IMG");
    track("Night Drive.sub");
    track("Night Drive 2.img"); // another disc's
    write_file(root / "Paper Kite.MDS", "MEDIA DESCRIPTOR");
    track("Paper Kite.mdf");
    EXPECT_EQ(companions("Night Drive.ccd"),
              (std::vector<std::string>{"Night Drive.IMG", "Night Drive.sub"}));
    EXPECT_EQ(companions("Paper Kite.MDS"), (std::vector<std::string>{"Paper Kite.mdf"}));
    // A disc dumped with two sheets has one image for both: it stays while
    // either sheet is there, and goes with the last.
    write_file(root / "Night Drive.cue", "FILE \"Night Drive.img\" BINARY\n");
    EXPECT_EQ(companions("Night Drive.ccd"), (std::vector<std::string>{"Night Drive.sub"}));
    EXPECT_TRUE(companions("Night Drive.cue").empty());

    // Two files that differ in case alone, and a sheet that spells neither:
    // which one it means cannot be told, so neither goes.
    write_file(root / "Twin.cue", "FILE \"TWIN.BIN\" BINARY\n");
    track("Twin.bin");
    track("twin.bin");
    EXPECT_TRUE(companions("Twin.cue").empty());

    // Anything else is one file.
    track("Plain.iso");
    EXPECT_TRUE(companions("Plain.iso").empty());
    EXPECT_TRUE(companions("Unrelated.bin").empty());
    EXPECT_TRUE(companions("No Such.cue").empty());

    // Remove: the tracks, then the sheet; nothing else.
    const auto erase = [&root](const char *name)
    {
        const std::string file = (root / name).string();
        return library::erase_game(file, library::companion_files(file));
    };
    library::Erased gone = erase("Quiet Bay.cue");
    EXPECT_TRUE(gone.failed.empty()) << gone.failed;
    EXPECT_EQ(gone.files, 4);
    for (const char *name :
         {"Quiet Bay.cue", "Quiet Bay (Track 1).bin", "Quiet Bay (Track 2).bin", "bare.bin"})
        EXPECT_FALSE(fs::exists(root / name)) << name;
    for (const char *name :
         {"far.bin", "elsewhere/far.bin", "elsewhere/target.bin", "linked.bin", "shared.bin",
          "remark.bin", "Unrelated.bin", "Other Game.cue", "BARE.BIN"})
        EXPECT_TRUE(fs::exists(root / name)) << name;
    gone = erase("Night Drive.ccd");
    EXPECT_EQ(gone.files, 2); // its .sub; the image is the .cue's too
    EXPECT_TRUE(fs::exists(root / "Night Drive.IMG"));
    gone = erase("Night Drive.cue");
    EXPECT_EQ(gone.files, 2);
    EXPECT_FALSE(fs::exists(root / "Night Drive.IMG"));
    EXPECT_TRUE(fs::exists(root / "Night Drive 2.img"));
    gone = erase("Plain.iso");
    EXPECT_EQ(gone.files, 1);
    EXPECT_TRUE(gone.failed.empty());

    // What cannot be erased is named, with the reason.
    gone = erase("No Such.iso");
    EXPECT_EQ(gone.files, 0);
    EXPECT_EQ(gone.failed, (root / "No Such.iso").string());
    EXPECT_EQ(gone.error, ENOENT);
    gone = erase("elsewhere");
    EXPECT_EQ(gone.failed, (root / "elsewhere").string());
    EXPECT_EQ(gone.error, EISDIR);
    EXPECT_TRUE(fs::exists(root / "elsewhere" / "far.bin"));
    fs::remove_all(root);
}

// What came with a game from a network drive: the discs of a list, and their
// tracks. All of it goes with the game, but what another one here has too.
TEST(GameFiles, WhatAListBroughtGoesWithIt)
{
    namespace fs = std::filesystem;
    const fs::path root =
        fs::temp_directory_path() / ("orion-copied-with-" + std::to_string(::getpid()));
    fs::remove_all(root);
    write_file(root / "psx/Vale.m3u", "Vale (Disc 1).cue\nVale (Disc 2).chd\nNo Such.chd\n"
                                      "../Outside.chd\nmore/Vale (Disc 3).chd\n");
    write_file(root / "psx/Vale (Disc 1).cue", "FILE \"Vale 1a.bin\" BINARY\n"
                                               "FILE \"Vale 1b.bin\" BINARY\n");
    for (const char *disc : {"psx/Vale 1a.bin", "psx/Vale 1b.bin", "psx/Vale (Disc 2).chd",
                             "psx/more/Vale (Disc 3).chd", "psx/Kiln.chd", "Outside.chd"})
        write_file(root / disc, "a disc");
    const auto with = [&root](const std::string &name)
    {
        std::vector<std::string> names;
        for (const std::string &file : library::copied_with((root / "psx" / name).string()))
            names.push_back(fs::relative(file, root / "psx").string());
        std::sort(names.begin(), names.end());
        return names;
    };
    using Names = std::vector<std::string>;
    EXPECT_EQ(with("Vale.m3u"), (Names{"Vale (Disc 1).cue", "Vale (Disc 2).chd", "Vale 1a.bin",
                                       "Vale 1b.bin", "more/Vale (Disc 3).chd"}));
    // One disc of it, though the list names the disc as well.
    EXPECT_EQ(with("Vale (Disc 1).cue"), (Names{"Vale 1a.bin", "Vale 1b.bin"}));
    EXPECT_EQ(with("Vale (Disc 2).chd"), Names());
    EXPECT_EQ(with("No Such.m3u"), Names());
    // The second disc is another list's too, and that list's game stays whole.
    write_file(root / "psx/Best of.m3u", "Vale (Disc 2).chd\nKiln.chd\n");
    const Names alone = {"Vale (Disc 1).cue", "Vale 1a.bin", "Vale 1b.bin",
                         "more/Vale (Disc 3).chd"};
    EXPECT_EQ(with("Vale.m3u"), alone);

    const std::string list = (root / "psx/Vale.m3u").string();
    const library::Erased gone = library::erase_game(list, library::copied_with(list));
    EXPECT_EQ(gone.failed, "");
    EXPECT_EQ(gone.files, 5);
    for (const char *file : {"psx/Vale.m3u", "psx/Vale (Disc 1).cue", "psx/Vale 1a.bin",
                             "psx/Vale 1b.bin", "psx/more/Vale (Disc 3).chd"})
        EXPECT_FALSE(fs::exists(root / file)) << file;
    for (const char *file :
         {"psx/Best of.m3u", "psx/Vale (Disc 2).chd", "psx/Kiln.chd", "Outside.chd"})
        EXPECT_TRUE(fs::exists(root / file)) << file;
    fs::remove_all(root);
}

// A game that is a folder is kept by the file that starts it, which tells its
// folder; every other game is its file.
TEST(GameFiles, TheFileThatStartsAGameTellsItsFolder)
{
    const std::pair<const char *, const char *> kGames[] = {
        {"/mnt/usb0/PS3/Reef/PS3_GAME/PARAM.SFO", "/mnt/usb0/PS3/Reef"},
        {"/mnt/usb0/PS3/Reef/ps3_game/Param.sfo", "/mnt/usb0/PS3/Reef"},
        {"/mnt/usb0/PS3_GAME/PARAM.SFO", "/mnt/usb0"}, // the drive is the disc
        {"/data/wiiu/Vale/code/vale.rpx", "/data/wiiu/Vale"},
        {"/data/wiiu/Vale/code/title.tmd", "/data/wiiu/Vale"},
        {"/data/wiiu/Vale/title.tmd", "/data/wiiu/Vale"},
        {"/data/360/Kiln/default.xex", "/data/360/Kiln"},
        {"/data/xbox/Kiln/DEFAULT.XBE", "/data/xbox/Kiln"},
        {"/data/360/58410A1B/000D0000/9F31C0", "/data/360/58410A1B"},
        {"/data/360/58410A1B/000d0000/9F31C0", "/data/360/58410A1B"},
        {"/data/360/Dune/58410A1B/00007000/9F31C0", "/data/360/Dune/58410A1B"},
        {"/mnt/usb0/mariachii/roms/Fen/exefs/main", "/mnt/usb0/mariachii/roms/Fen"},
        {"/mnt/usb0/mariachii/roms/Fen/ExeFS/Main", "/mnt/usb0/mariachii/roms/Fen"},
        {"/data/eglantineps5/roms/Fen/base/exefs/main", "/data/eglantineps5/roms/Fen"},
        {"/data/roms/exefs/main", "/data/roms"},
        {"/PS3_GAME/PARAM.SFO", ""},
        {"/exefs/main", ""},
        // One file each.
        {"/data/wiiu/Vale.wua", ""},
        {"/data/wiiu/vale.rpx", ""},
        {"/data/360/Kiln/Kiln.iso", ""},
        {"/data/360/Kiln/updater.xex", ""},
        {"/data/psx/Fen/disc.cue", ""},
        {"/data/360/00007000/readme.txt", ""},
        {"/data/ps3/PARAM.SFO", ""},
        {"/data/switch2/main", ""},
        {"/data/switch2/Fen/exefs/main.npdm", ""},
        {"/data/switch2/Fen/exefs/rtld", ""},
        {"/PARAM.SFO", ""},
        {"default.xex", ""},
        {"", ""},
    };
    for (const auto &[file, folder] : kGames)
        EXPECT_EQ(library::game_folder(file), folder) << file;
}

// A sheet is a few hundred bytes, and its disc what the sheet names; an .m3u
// is all its discs. A folder is not walked through for its size.
TEST(GameFiles, AGameIsAsLargeAsAllItsFiles)
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "hui-game-bytes";
    fs::remove_all(root);
    const auto bytes = [&](const char *name)
    { return library::game_bytes((root / name).string()); };
    const auto put = [&](const char *name, std::size_t size)
    { write_file(root / name, std::string(size, 'x')); };
    const auto sheet = [&](const char *name, const std::string &text)
    {
        write_file(root / name, text);
        return text.size();
    };
    put("Quiet Bay (Track 1).bin", 50000);
    put("Quiet Bay (Track 2).bin", 7000);
    put("Fen.ISO", 30000);
    put("shared.bin", 900);
    const std::size_t bay = sheet("Quiet Bay.cue", "FILE \"Quiet Bay (Track 1).bin\" BINARY\n"
                                                   "FILE \"Quiet Bay (Track 2).bin\" BINARY\n");
    EXPECT_EQ(bytes("Quiet Bay.cue"), bay + 57000);
    // A track in other letters than its file's.
    const std::size_t fen = sheet("Fen.cue", "FILE \"fen.iso\" BINARY\nFILE \"gone.bin\" BINARY\n");
    EXPECT_EQ(bytes("Fen.cue"), fen + 30000);
    // Every disc of a list, sheets among them, as a Windows editor saves it.
    put("two/Vale (Disc 2).chd", 4000);
    const std::string list = "\xEF\xBB\xBFQuiet Bay.cue\r\n# the second\r\n\r\n"
                             "two/Vale (Disc 2).chd\r\n" +
                             (root / "shared.bin").string();
    sheet("Vale.m3u", list);
    EXPECT_EQ(bytes("Vale.m3u"), list.size() + bay + 57000 + 4000 + 900);
    // One file is its own size, and what is not here has none.
    EXPECT_EQ(bytes("Fen.ISO"), 30000u);
    EXPECT_EQ(bytes("gone.iso"), 0u);
    EXPECT_EQ(bytes("gone.cue"), 0u);
    EXPECT_EQ(bytes("gone.m3u"), 0u);
    EXPECT_EQ(bytes("two"), 0u);
    write_file(root / "Reef/PS3_GAME/PARAM.SFO", "info");
    write_file(root / "Kiln/default.xex", "game");
    EXPECT_EQ(bytes("Reef/PS3_GAME/PARAM.SFO"), 0u);
    EXPECT_EQ(bytes("Kiln/default.xex"), 0u);
    fs::remove_all(root);
}

} // namespace
} // namespace hui
