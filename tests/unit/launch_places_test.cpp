// ORION Media Center - Tests: which files the launch helper changes, against what ORION asks for.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../payload/launcher/places.h"

#include "library/library.hpp"
#include "orion/launch_request.hpp"
#include "orion/removal.hpp"

#include <gtest/gtest.h>

#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace
{

// The two halves of a request's lines of one kind: "@install <a>\t<b>".
struct Asked
{
    std::string first;
    std::string second;
};

std::vector<Asked> asked(const std::string &request, const std::string &word)
{
    std::vector<Asked> found;
    std::istringstream lines(request);
    for (std::string line; std::getline(lines, line);)
    {
        if (line.rfind(word + " ", 0) != 0)
            continue;
        const std::size_t tab = line.find('\t');
        Asked one;
        one.first = line.substr(word.size() + 1, tab - word.size() - 1);
        one.second = tab == std::string::npos ? std::string() : line.substr(tab + 1);
        found.push_back(one);
    }
    return found;
}

// Everywhere ORION finds titles, and a folder a player might have added.
std::vector<std::string> homes()
{
    std::vector<std::string> roots = hui::library::console_defaults().roots;
    roots.emplace_back("/mnt/ext1/My games/Apps...");
    return roots;
}

// RetroArch on a USB drive or the M.2 is told what to play as the one on the
// console is. The helper took only files under /data/homebrew, and no game
// of a RetroArch anywhere else started.
TEST(LaunchPlaces, AreWhereverRetroArchIs)
{
    ASSERT_GT(homes().size(), 20u);
    for (const std::string &home : homes())
    {
        hui::library::EmulatorApp app;
        app.key = "retroarch";
        app.title_id = "PPSA91001";
        app.root = home + "/PPSA91001";
        hui::orion::LaunchWish wish;
        wish.title_id = "rom-0123456789ab";
        wish.app = &app;
        wish.rom = "/data/roms/gba/Amber Vault.gba";
        wish.state_dir = "/data/orion";
        const std::vector<Asked> files = asked(hui::orion::launch_request(wish), "@install");
        ASSERT_EQ(files.size(), 2u);
        for (const Asked &file : files)
        {
            EXPECT_TRUE(place_is_staged(file.first.c_str())) << file.first;
            EXPECT_TRUE(place_is_start_file(file.second.c_str())) << file.second;
        }
        EXPECT_TRUE(place_is_start_file((app.root + "/orion-continue.cfg").c_str())) << home;
        EXPECT_TRUE(place_is_start_file((app.root + "/config/frontend.cfg").c_str())) << home;
    }
}

// So are the play times and how a removal went, for an ORION on a drive.
TEST(LaunchPlaces, AreWhereverOrionIs)
{
    for (const std::string &home : homes())
    {
        const std::string self = home + "/PPSA99062";
        hui::orion::LaunchWish wish;
        wish.title_id = "PPSA90108";
        wish.state_dir = "/data/orion";
        wish.self_path = self;
        const std::vector<Asked> record = asked(hui::orion::launch_request(wish), "@record");
        ASSERT_EQ(record.size(), 1u);
        EXPECT_TRUE(place_is_file(record[0].second.c_str(), "play-log.txt")) << home;
        hui::library::Title title;
        title.id = "PPSA90108";
        title.name = "Ciel Ouvert";
        const std::vector<Asked> result =
            asked(hui::orion::removal_request("PPSA99062", self, hui::orion::Removal::home, title),
                  "@remove-result");
        ASSERT_EQ(result.size(), 1u);
        EXPECT_TRUE(place_is_file(result[0].first.c_str(), "remove-result.txt")) << home;
        EXPECT_TRUE(place_is_in_reach(self.c_str())) << home;
    }
}

// The notes three emulators take a game by, wherever the last one's data is.
// They are put back only when the title closes: all the others after a moment.
TEST(LaunchPlaces, HoldTheEmulatorsNotes)
{
    for (const auto &[key, data] :
         std::vector<std::pair<std::string, std::string>>{{"ps5sx2", ""},
                                                          {"mariachii", ""},
                                                          {"ps5sx3", "/mnt/usb5/PS5SX3/rpcs3"},
                                                          {"ps5sx3", "/data/rpcs3"},
                                                          {"ps5sx3", "/data/my ps3"}})
    {
        hui::library::EmulatorApp app;
        app.key = key;
        app.title_id = "PPSA91002";
        app.root = "/mnt/usb0/homebrew/PPSA91002";
        app.data = data;
        hui::orion::LaunchWish wish;
        wish.title_id = "rom-0123456789ab";
        wish.app = &app;
        wish.rom = "/data/roms/ps2/Dusk Harbour.iso";
        wish.note = wish.rom + "\n";
        wish.state_dir = "/data/orion";
        const std::vector<Asked> files = asked(hui::orion::launch_request(wish), "@install");
        ASSERT_EQ(files.size(), 1u) << key;
        EXPECT_TRUE(place_is_staged(files[0].first.c_str())) << key;
        EXPECT_TRUE(place_is_note(files[0].second.c_str())) << files[0].second;
        EXPECT_TRUE(place_is_start_file(files[0].second.c_str())) << files[0].second;
    }
    for (const char *path :
         {"/data/homebrew/PPSA91001/args.txt", "/data/homebrew/PPSA91001/test-run.txt",
          "/data/homebrew/PPSA91001/launch.txt", "/mnt/usb0/mariachii/launch.txt",
          "/data/mariachii/launch.txt.bak", "/system/logs/disc-launch.txt",
          "/data/PCSX2/disc-launch.txt", "/data/../system/logs/disc-launch.txt"})
        EXPECT_FALSE(place_is_note(path)) << path;
}

// Dots are letters of a name: "..More games" is a folder like any other.
TEST(LaunchPlaces, MayHaveDotsInTheirNames)
{
    EXPECT_TRUE(place_is_start_file("/mnt/usb0/..More games/PPSA91001/args.txt"));
    EXPECT_TRUE(place_is_in_reach("/data/homebrew/...and more"));
}

// The helper may write anywhere on the console, so it is asked for no more
// than these.
TEST(LaunchPlaces, AreNoOthers)
{
    for (const char *path :
         {"/data/homebrew/PPSA91001/eboot.bin", "/data/homebrew/PPSA91001/my-args.txt",
          "/data/homebrew/PPSA91001/frontend.cfg", "/system/args.txt", "/user/app/args.txt",
          "/data/homebrew/../../system/args.txt", "/mnt/../system/args.txt", "/data/args.txt/..",
          "/database/args.txt", "data/homebrew/PPSA91001/args.txt", "args.txt", "/args.txt", "/",
          ""})
        EXPECT_FALSE(place_is_start_file(path)) << path;
    const std::string deep = "/data/" + std::string(390, 'n');
    EXPECT_FALSE(place_is_start_file((deep + "/args.txt").c_str()));
    EXPECT_TRUE(place_is_start_file(("/data/" + std::string(380, 'n') + "/args.txt").c_str()));
    for (const char *path : {"/data/homebrew/PPSA99062/other-log.txt", "/system/play-log.txt",
                             "/data/homebrew/PPSA99062/play-log.txt.bak", "play-log.txt"})
        EXPECT_FALSE(place_is_file(path, "play-log.txt")) << path;
    for (const char *path : {"/data/homebrew/PPSA99062/args.txt", "/data/orion/../homebrew/x",
                             "/mnt/usb0/orion/args.txt", "/data/orion"})
        EXPECT_FALSE(place_is_staged(path)) << path;
    for (const char *path : {"/system/app/PPSA99062", "/mnt/usb0/..", "/data/../system", "/mnt"})
        EXPECT_FALSE(place_is_in_reach(path)) << path;
}

} // namespace
