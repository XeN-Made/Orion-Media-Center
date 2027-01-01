// ORION Media Center - Tests: what a console fetches: the system's pictures and music, box art.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "console_scenes.hpp"
#include "picture_files.hpp"

#include "library/art_match.hpp"
#include "library/favourites.hpp"
#include "orion/art_fetcher.hpp"
#include "orion/local_ftp.hpp"
#include "orion/steamgriddb.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace
{

using hui::Action;
using hui::Direction;
using hui::audio::Cue;
using hui::testing::Hold;
using hui::testing::StandInConsole;

// Tidal Echo: a game mounted from an image, shown from the small copy of
// its icon ShadowMountPlus keeps. The home screen has a sharper one.
constexpr const char *kTidal = "PPSA90104";
// A title shown from such a copy too, which the home screen has no picture of.
constexpr const char *kBare = "PPSA90103";
constexpr const char *kKey = "grid-key-7";
constexpr const char *kThumbs = "https://covers.invalid/thumb/";
constexpr const char *kCovers = "https://covers.invalid/full/";

class ConsolePictures : public hui::testing::ConsoleScenes
{
  protected:
    // As much of a picture as its first bytes, then something to tell it by.
    static std::string png(const std::string &what)
    {
        return std::string("\x89PNG\r\n\x1a\n", 8) + what;
    }
    // The network from here on: these pages by their whole address, and
    // nothing anywhere else. Whoever asks for slow_ is kept waiting while
    // held_ is set (a Hold); unsure_ is answered with a 424: not for now.
    void serve()
    {
        console_.set_web(
            [pages = pages_, slow = slow_, unsure = unsure_,
             held = held_](const StandInConsole::Request &asked)
            {
                while (asked.url == slow && held->load())
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                StandInConsole::Answer answer;
                const auto page = pages.find(asked.url);
                if (page == pages.end())
                    answer.error = asked.url == unsure ? "HTTP 424" : "HTTP 404";
                else
                {
                    answer.ok = true;
                    answer.body = page->second;
                }
                return answer;
            });
    }
    // libretro's thumbnails have a cover for Amber Vault, and none for the
    // other systems' games.
    void thumbnails()
    {
        const std::string base = std::string(hui::orion::ArtFetcher::kBase) + "/";
        for (const hui::testing::SceneGame &game : hui::testing::kSceneGames)
            pages_[base + hui::library::url_encode(game.system) + "/Named_Boxarts/"] = "";
        const std::string gba = base + "Nintendo%20-%20Game%20Boy%20Advance/Named_Boxarts/";
        pages_[gba] = R"(<a href="Amber%20Vault.png">)";
        pages_[gba + "Amber%20Vault.png"] = png("box art");
    }
    // SteamGridDB knows Amber Vault, and has these covers of it.
    void covers(int count)
    {
        ASSERT_TRUE(hui::orion::write_service_key(dir_, hui::orion::kSteamGridDb, kKey).empty());
        pages_[hui::orion::grid_search_url("Amber Vault")] =
            R"({"success": true, "data": [{"id": 77}]})";
        std::string list;
        for (int i = 0; i < count; ++i)
        {
            const std::string name = std::to_string(i) + ".png";
            list += std::string(i > 0 ? ", " : "") + "{\"mime\": \"image/png\", \"url\": \"" +
                    kCovers + name + "\", \"thumb\": \"" + kThumbs + name + "\"}";
            pages_[kThumbs + name] = png("small " + std::to_string(i));
            pages_[kCovers + name] = png("whole " + std::to_string(i));
        }
        pages_[hui::orion::grid_covers_url(77)] = "{\"success\": true, \"data\": [" + list + "]}";
    }
    // An art server of the test's own, up to the system's name in a question.
    std::string art_server()
    {
        write(dir_ + "/art-server.txt", "https://art.example.org\n");
        return "https://art.example.org/v1/cover?system=";
    }
    // What it sends for a picture it has.
    static std::string scan()
    {
        return hui::testing::small_png();
    }
    // A line of the art trace holds this (and that, when given).
    bool traced(std::string_view text, std::string_view more = {}) const
    {
        for (const std::string &line : console_.trace())
        {
            if (line.find(text) != std::string::npos && line.find(more) != std::string::npos)
                return true;
        }
        return false;
    }
    int times_traced(std::string_view text) const
    {
        const std::vector<std::string> trace = console_.trace();
        return static_cast<int>(std::count_if(trace.begin(), trace.end(),
                                              [&](const std::string &line)
                                              { return line.find(text) != std::string::npos; }));
    }
    // The copies ORION makes as it opens are done: the backgrounds, then
    // the sharper icons (they keep the FTP server, which takes one at a time).
    bool copies_done() const
    {
        return traced("HD picture copies: ", " copied, ");
    }
    // The picture ORION last asked the app to load for a title; empty when
    // it asked for none.
    // A drive was plugged in, and ORION has seen it: the app goes over the
    // library for what is on it, and is done.
    bool looks_on_the_drive(hui::app::Concept &design)
    {
        if (!until(design, [&]() { return context_.rescan_requested; }))
            return false;
        context_.rescan_requested = false;
        ++library_.generation;
        return true;
    }
    std::string loaded(const std::string &id) const
    {
        for (auto one = context_.new_icons.rbegin(); one != context_.new_icons.rend(); ++one)
        {
            if (one->id == id)
                return one->path;
        }
        return {};
    }
    static std::string contents(const std::string &path)
    {
        std::string bytes;
        hui::save::read_file(path, &bytes, 1u << 20);
        return bytes;
    }
    const hui::library::Title &titled(const std::string &id) const
    {
        for (const hui::library::Title &title : library_.titles)
        {
            if (title.id == id)
                return title;
        }
        ADD_FAILURE() << "no title " << id;
        return library_.titles.front();
    }
    // The library on Favourites, which holds this title alone (or with
    // another after it): it has the focus there. The copies of the start are
    // done.
    std::unique_ptr<hui::app::Concept> show_on(const std::string &id, const std::string &next = {},
                                               const hui::orion::LibraryPrefs &prefs = {})
    {
        std::vector<std::string> starred{id};
        if (!next.empty())
            starred.push_back(next);
        EXPECT_TRUE(hui::library::save_favourites(dir_, starred));
        auto design = show(prefs);
        for (int i = 0; i < 4; ++i) // All, Games, Homebrew, Media, Favourites
            send(*design, press(Action::page_next));
        // Next to none of the design's time: a minute that begins meanwhile
        // (MusicNobodyAnswersAboutIsAskedForOnceAMinute) is not to end here.
        for (int tries = 0; tries < 2000 && !copies_done(); ++tries)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            send(*design, idle(), 0.0f);
        }
        EXPECT_TRUE(copies_done());
        return design;
    }
    // The system was asked for the tune of the title in focus, and gave no
    // answer. The minute until it is asked again has begun.
    bool unanswered(hui::app::Concept &design, const std::string &id)
    {
        return until(design,
                     [&]()
                     {
                         const std::string log = read("title-music.txt");
                         return log.find(id + "'s music: asked for again") != std::string::npos;
                     });
    }
    // Tidal Echo in focus, and the FTP server standing still over the question
    // for its tune, for as long as a Hold on held_ lives.
    void asks_a_slow_server(hui::app::Concept &design)
    {
        send(design, nav(Direction::right));
        ASSERT_TRUE(until(design, [&]() { return ftp_.standing.load(); }));
        rest(design);
        EXPECT_EQ(context_.title_music, "");
        EXPECT_EQ(asked_for_music(kTidal), 1);
    }
    // Amber Vault in focus (the Emulators tab's first game), then Find
    // other art from its menu.
    void find_art(hui::app::Concept &design)
    {
        to_emulators(design);
        listen();
        choose(design, "Find other art…");
    }
    // How often the system was asked for a title's music (title-music.txt).
    int asked_for_music(const std::string &id) const
    {
        int count = 0;
        for (const std::string &line : lines(read("title-music.txt")))
        {
            if (line.find("asking the system for " + id + "'s music") != std::string::npos)
                ++count;
        }
        return count;
    }
    // The focus stays where it is for two seconds: time for many questions,
    // were there another one as soon as the last is over.
    void rest(hui::app::Concept &design)
    {
        for (int tries = 0; tries < 40; ++tries)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            send(design, idle(), 0.05f);
        }
    }
    std::string amber() const
    {
        for (const hui::library::Title &title : library_.titles)
        {
            if (title.name == "Amber Vault")
                return title.id;
        }
        return {};
    }

    std::map<std::string, std::string> pages_; // the network, by address
    std::string slow_;                         // the address that waits, if any
    std::string unsure_;                       // the one that cannot say now, if any
    std::shared_ptr<std::atomic<bool>> held_ = std::make_shared<std::atomic<bool>>(false);
};

// As ORION opens it copies the home screen's pictures of the games that
// ship none, through the console's FTP server: the backgrounds, then the
// sharper icons. What the system has none of is written down as such.
TEST_F(ConsolePictures, TheHomeScreensPicturesAreCopiedAsOrionOpens)
{
    ftp_.files[std::string("/user/appmeta/") + kTidal + "/pic0.png"] = "a background";
    ftp_.files[std::string("/user/appmeta/") + kTidal + "/icon0.png"] = "a sharper icon";
    ftp_.files["/user/appmeta/PPSA90101/pic1.png"] = "the other kind"; // it has no pic0
    auto design = show();
    // The helper outside the sandbox is told what is wanted too: a picture
    // and a tune for each.
    const std::vector<std::string> wanted = lines(read("system-want.txt"));
    EXPECT_EQ(wanted.size(), 14u);
    EXPECT_NE(std::find(wanted.begin(), wanted.end(), std::string("pic0 ") + kTidal), wanted.end());
    ASSERT_TRUE(until(*design, [&]() { return traced("HD picture copies: 1 copied"); }))
        << ::testing::PrintToString(console_.trace());
    EXPECT_TRUE(traced("background copies: asking about 7"));
    EXPECT_TRUE(traced("background copies: 2 copied, 5 none, 0 unanswered"));
    EXPECT_EQ(contents(dir_ + "/backdrops/" + kTidal + ".png"), "a background");
    EXPECT_EQ(contents(dir_ + "/backdrops/PPSA90101.png"), "the other kind");
    EXPECT_TRUE(std::filesystem::exists(dir_ + "/backdrops/" + kBare + ".none"));
    EXPECT_FALSE(std::filesystem::exists(dir_ + "/backdrops/.fetching")); // the run ended
    EXPECT_TRUE(traced("HD picture copies: asking about 2"));
    EXPECT_TRUE(traced("HD picture copies: 1 copied, 1 none, 0 unanswered"));
    EXPECT_EQ(contents(dir_ + "/icons/" + kTidal + ".png"), "a sharper icon");
    EXPECT_TRUE(std::filesystem::exists(dir_ + "/icons/" + kBare + ".none"));
    // The cover is shown from the copy at once.
    EXPECT_EQ(loaded(kTidal), dir_ + "/icons/" + kTidal + ".png");
    EXPECT_EQ(loaded(kBare), "");
}

// The picture copied for the game in focus becomes the library's
// background: asked of the app once the focus has rested on the game, and
// drawn once the app has it.
TEST_F(ConsolePictures, TheCopiedPictureIsTheBackgroundOfItsGame)
{
    ftp_.files[std::string("/user/appmeta/") + kTidal + "/pic0.png"] = "a background";
    auto design = show_on(kTidal);
    const std::string picture = dir_ + "/backdrops/" + kTidal + ".png";
    send(*design, idle(), 1.0f);
    EXPECT_EQ(context_.backdrop_path, picture);
    EXPECT_FALSE(draws(*design, 91));
    // The app has read it.
    context_.backdrop_shown = picture;
    context_.backdrop_texture = 91;
    send(*design, idle(), 1.0f);
    EXPECT_TRUE(draws(*design, 91));
}

// A run of copies that never ended (ORION was closed during it, or worse)
// leaves its marker: the next start does without, once.
TEST_F(ConsolePictures, ACopyRunThatNeverEndedIsSkippedOnce)
{
    ftp_.files[std::string("/user/appmeta/") + kTidal + "/pic0.png"] = "a background";
    write(dir_ + "/backdrops/.fetching", "");
    {
        auto design = show();
        ASSERT_TRUE(until(*design, [&]() { return copies_done(); }));
        EXPECT_TRUE(traced("background copies skipped: the last run did not finish"));
        EXPECT_FALSE(traced("background copies: asking about"));
        EXPECT_FALSE(std::filesystem::exists(dir_ + "/backdrops/.fetching"));
        EXPECT_FALSE(std::filesystem::exists(dir_ + "/backdrops/" + std::string(kTidal) + ".png"));
    }
    auto again = show();
    ASSERT_TRUE(until(*again, [&]() { return traced("background copies: 1 copied"); }));
    EXPECT_EQ(contents(dir_ + "/backdrops/" + kTidal + ".png"), "a background");
}

// Download HD picture, on a title shown from a small copy of its icon: the
// home screen's is fetched, and how that went is said.
TEST_F(ConsolePictures, AnHdPictureAskedForSaysHowItWent)
{
    // The home screen had no picture of it when ORION asked, not long ago,
    // and has one now: by itself ORION does not ask again so soon.
    write(dir_ + "/icons/" + kTidal + ".none", "");
    ftp_.files[std::string("/user/appmeta/") + kTidal + "/icon0.png"] = "a sharper icon";
    auto design = show_on(kTidal);
    EXPECT_TRUE(std::filesystem::exists(dir_ + "/icons/" + kTidal + ".none"));
    EXPECT_EQ(loaded(kTidal), "");
    listen();
    choose(*design, "Download HD picture");
    EXPECT_TRUE(heard(Cue::select));
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    EXPECT_TRUE(says(*design, "Copied the home screen's picture of Tidal Echo")) << screen(*design);
    EXPECT_EQ(contents(dir_ + "/icons/" + kTidal + ".png"), "a sharper icon");
    EXPECT_FALSE(std::filesystem::exists(dir_ + "/icons/" + std::string(kTidal) + ".none"));
    EXPECT_EQ(loaded(kTidal), dir_ + "/icons/" + kTidal + ".png");
}

// Asked for, a picture is fetched whatever copy was made before, even one
// of the size the home screen's has: a start leaves those alone.
TEST_F(ConsolePictures, AnHdPictureAskedForIsFetchedAgain)
{
    const std::string sharper = "a sharper icon";
    const std::string copy = dir_ + "/icons/" + kTidal + ".png";
    ftp_.files[std::string("/user/appmeta/") + kTidal + "/icon0.png"] = sharper;
    write(copy, std::string(sharper.size(), '?'));
    auto design = show_on(kTidal);
    EXPECT_EQ(contents(copy), std::string(sharper.size(), '?'));
    listen();
    choose(*design, "Download HD picture");
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    EXPECT_EQ(contents(copy), sharper);
}

// One the home screen has no picture of, and a console with no FTP server:
// each says which it was.
TEST_F(ConsolePictures, AnHdPictureThatDoesNotComeSaysWhy)
{
    auto design = show_on(kBare);
    const std::string name = titled(kBare).name;
    listen();
    choose(*design, "Download HD picture");
    ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design);
    EXPECT_TRUE(says(*design, "The home screen has no picture of " + name)) << screen(*design);

    // The FTP server went away.
    const int port = ftp_.port();
    ftp_.stop();
    send(*design, idle(), 5.5f);
    listen();
    choose(*design, "Download HD picture");
    ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design);
    EXPECT_TRUE(says(*design, "The FTP server on port " + std::to_string(port) +
                                  " did not answer: is one running?"))
        << screen(*design);
    // Nothing is asked again by itself: the start's pictures once, and what
    // the player asked for once each time.
    rest(*design);
    EXPECT_EQ(times_traced("background copies: asking about"), 1);
    EXPECT_EQ(times_traced("HD picture copies: asking about"), 3);
}

// A console with no FTP server, as most are. The games mounted from images
// kept ShadowMountPlus's small icon there; ORION's payload copies the home
// screen's sharp one a few seconds after ORION has opened, and it is shown.
TEST_F(ConsolePictures, WithNoFtpServerTheSharpIconsAreThePayloads)
{
    without_ftp();
    auto design = show();
    ASSERT_TRUE(until(*design, [&]() { return console_.sent("orion-playtime") == 1; }));
    EXPECT_TRUE(
        traced("HD picture copies: 0 copied, 0 none, 2 unanswered", "no FTP server answered"));
    EXPECT_EQ(loaded(kTidal), "");
    write(dir_ + "/system-apps/" + kTidal + "/icon0.png", "a sharper icon");
    helper_lists({{kTidal, "Tidal Echo"}});
    ASSERT_TRUE(until(*design, [&]() { return !loaded(kTidal).empty(); }));
    EXPECT_EQ(loaded(kTidal), dir_ + "/icons/" + kTidal + ".png");
    EXPECT_EQ(contents(loaded(kTidal)), "a sharper icon");
    // The look for the system's titles may have copied it a moment before.
    EXPECT_TRUE(traced("HD picture copies: 1 copied", "1 were the payload's") ||
                traced("HD picture copies: 0 copied, 0 none, 1 unanswered", "no FTP server"));
    EXPECT_EQ(times_traced("HD picture copies: asking about"), 2);
}

// Nor does the one the player asks for need a server.
TEST_F(ConsolePictures, AnHdPictureAskedForNeedsNoFtpServer)
{
    without_ftp();
    write(dir_ + "/system-apps/" + kTidal + "/icon0.png", "a sharper icon");
    auto design = show_on(kTidal);
    const std::string copy = dir_ + "/icons/" + kTidal + ".png";
    EXPECT_EQ(contents(copy), "a sharper icon"); // the last start's payload copied it
    write(copy, "another as big");
    listen();
    choose(*design, "Download HD picture");
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    EXPECT_TRUE(says(*design, "Copied the home screen's picture of Tidal Echo")) << screen(*design);
    EXPECT_EQ(contents(copy), "a sharper icon");
}

// Settings, Storage, Copy them again: with no FTP server the copies went, and
// came back the next time ORION was opened. The payload brings them now.
TEST_F(ConsolePictures, BackgroundsAreCopiedAgainWithNoFtpServer)
{
    without_ftp();
    const std::string copy = dir_ + "/backdrops/" + kTidal + ".png";
    write(copy, "a background");
    auto design = show();
    ASSERT_TRUE(until(*design, [&]() { return console_.sent("orion-playtime") == 1; }));
    std::remove((dir_ + "/system-want.txt").c_str()); // the payload has read it
    press_setting(*design, "Asks the console for every missing picture once more");
    EXPECT_FALSE(std::filesystem::exists(copy));
    ASSERT_TRUE(until(*design, [&]() { return console_.sent("orion-playtime") == 2; }));
    const std::vector<std::string> wanted = lines(read("system-want.txt"));
    EXPECT_EQ(wanted.size(), 7u); // each background, and none of the songs asked for before
    EXPECT_EQ(std::count(wanted.begin(), wanted.end(), std::string("pic0 ") + kTidal), 1);
}

// The backgrounds and the games' music were off as ORION opened. Turned on,
// they are asked for then, once, and not the next time ORION is opened.
TEST_F(ConsolePictures, ASettingTurnedOnFetchesWhatItIsFor)
{
    ftp_.files[std::string("/user/appmeta/") + kTidal + "/pic0.png"] = "a background";
    hui::orion::LibraryPrefs prefs;
    prefs.game_backgrounds = false;
    prefs.title_music = false;
    auto design = show(prefs);
    ASSERT_TRUE(
        until(*design, [&]() { return copies_done() && console_.sent("orion-playtime") == 1; }));
    EXPECT_EQ(read("system-want.txt"), "");
    EXPECT_FALSE(traced("background copies"));

    const std::string backgrounds = "The focused game's home-screen picture fades in behind";
    press_setting(*design, backgrounds);
    ASSERT_TRUE(until(*design, [&]() { return traced("background copies: 1 copied"); }));
    EXPECT_EQ(contents(dir_ + "/backdrops/" + kTidal + ".png"), "a background");
    std::vector<std::string> wanted = lines(read("system-want.txt"));
    EXPECT_EQ(std::count(wanted.begin(), wanted.end(), std::string("pic0 ") + kTidal), 1);
    EXPECT_EQ(std::count(wanted.begin(), wanted.end(), std::string("snd0 ") + kTidal), 0);
    ASSERT_TRUE(until(*design, [&]() { return console_.sent("orion-playtime") == 2; }));

    press_setting(*design, "A focused game plays its own music, as on the home screen");
    wanted = lines(read("system-want.txt"));
    EXPECT_EQ(std::count(wanted.begin(), wanted.end(), std::string("snd0 ") + kTidal), 1);
    ASSERT_TRUE(until(*design, [&]() { return console_.sent("orion-playtime") == 3; }));
    // Off and on again: they are here.
    press_setting(*design, backgrounds);
    press_setting(*design, backgrounds);
    wait_a_while(*design);
    EXPECT_EQ(times_traced("background copies: asking about"), 1);
    EXPECT_EQ(console_.sent("orion-playtime"), 3);
}

// The tune the home screen plays for a title comes the same way, once the
// focus has rested on the title: copied from the system, then played.
TEST_F(ConsolePictures, ATitlesOwnMusicIsCopiedFromTheSystem)
{
    ftp_.files[std::string("/user/appmeta/") + kTidal + "/snd0.at9"] = "a tune";
    auto design = show_on(kTidal);
    const std::string tune = dir_ + "/sounds/" + kTidal + ".at9";
    ASSERT_TRUE(until(*design, [&]() { return context_.title_music == tune; }))
        << context_.title_music << read("title-music.txt");
    EXPECT_EQ(contents(tune), "a tune");
    EXPECT_GE(asked_for_music(kTidal), 1);
}

// It needs no FTP server either: ORION's payload is asked for the games' own
// tunes as ORION opens. The title in focus plays its own when that has ended,
// not at the next question, a minute on.
TEST_F(ConsolePictures, ATitlesOwnMusicNeedsNoFtpServer)
{
    without_ftp();
    auto design = show_on(kTidal);
    const std::vector<std::string> wanted = lines(read("system-want.txt"));
    EXPECT_EQ(std::count(wanted.begin(), wanted.end(), std::string("snd0 ") + kTidal), 1);
    ASSERT_TRUE(until(*design, [&]() { return console_.sent("orion-playtime") == 1; }));
    ASSERT_EQ(asked_for_music(kTidal), 1) << read("title-music.txt");
    const std::string tune = dir_ + "/sounds/" + kTidal + ".at9";
    write(tune, "a tune");
    rest(*design);
    EXPECT_EQ(context_.title_music, "");
    write(dir_ + "/system-playtime.txt", "PPSA90102\t60\t\n"); // it has ended
    rest(*design);
    EXPECT_EQ(context_.title_music, tune) << read("title-music.txt");
    EXPECT_EQ(asked_for_music(kTidal), 1);
}

// The tune in a title's own folder goes with it: a drive put into another
// port is found there, and its games' music with it, while ORION is open.
TEST_F(ConsolePictures, ATitlesMusicFollowsItsDrive)
{
    const std::string song = "/sce_sys/snd0.at9";
    const std::string first = dir_ + "/usb0/homebrew/tidal";
    const std::string second = dir_ + "/usb1/homebrew/tidal";
    write(first + song, "a tune");
    auto design = show_on(kTidal);
    const auto here = [&]() -> hui::library::Title &
    {
        return *std::find_if(library_.titles.begin(), library_.titles.end(),
                             [](const hui::library::Title &title) { return title.id == kTidal; });
    };
    here().path = first;
    ++library_.generation;
    ASSERT_TRUE(until(*design, [&]() { return context_.title_music == first + song; }))
        << context_.title_music << read("title-music.txt");

    std::filesystem::create_directories(dir_ + "/usb1");
    std::filesystem::rename(dir_ + "/usb0/homebrew", dir_ + "/usb1/homebrew");
    here().path = second;
    ++library_.generation; // the drives were looked through again
    ASSERT_TRUE(until(*design, [&]() { return context_.title_music == second + song; }))
        << context_.title_music << read("title-music.txt");
}

// A title the system has no tune for plays none, and is not asked about
// again and again.
TEST_F(ConsolePictures, ATitleWithNoMusicIsNotAskedAboutAgain)
{
    auto design = show_on(kBare);
    ASSERT_TRUE(until(
        *design, [&]()
        { return std::filesystem::exists(dir_ + "/sounds/" + std::string(kBare) + ".none"); }))
        << read("title-music.txt");
    const int asked = asked_for_music(kBare);
    EXPECT_GE(asked, 1);
    rest(*design);
    EXPECT_EQ(asked_for_music(kBare), asked);
    EXPECT_EQ(context_.title_music, "");
}

// A server that is busy, or gone, has said nothing about a title's music. ORION
// asked again in the next frame, and in each one after it, every time on a
// thread of its own and with a line in the log: once a minute is enough.
TEST_F(ConsolePictures, MusicNobodyAnswersAboutIsAskedForOnceAMinute)
{
    const std::string song = std::string("/user/appmeta/") + kTidal + "/snd0.at9";
    ftp_.files[song] = "a tune";
    ftp_.busy = {song};
    auto design = show_on(kTidal);
    ASSERT_TRUE(unanswered(*design, kTidal)) << read("title-music.txt");
    rest(*design);
    EXPECT_EQ(asked_for_music(kTidal), 1);
    ftp_.stop();
    EXPECT_EQ(std::count(ftp_.asked.begin(), ftp_.asked.end(), song), 1);
    // A minute later there is no server at all. (Some of it is over by now: the
    // answer may have come before the copies of the start were done.)
    const hui::testing::HeldPort nobody;
    write(dir_ + "/ftp-port.txt", std::to_string(nobody.port()) + "\n");
    send(*design, idle(), 30.0f);
    EXPECT_EQ(asked_for_music(kTidal), 1);
    ASSERT_TRUE(until(*design, [&]() { return asked_for_music(kTidal) > 1; }));
    rest(*design);
    EXPECT_EQ(asked_for_music(kTidal), 2);
    EXPECT_EQ(context_.title_music, "");
    // Then there is one, and it has the tune.
    ftp_.busy.clear();
    ftp_.start();
    write(dir_ + "/ftp-port.txt", std::to_string(ftp_.port()) + "\n");
    const std::string tune = dir_ + "/sounds/" + kTidal + ".at9";
    send(*design, idle(), 50.0f);
    EXPECT_EQ(asked_for_music(kTidal), 2);
    ASSERT_TRUE(until(*design, [&]() { return context_.title_music == tune; }))
        << context_.title_music << read("title-music.txt");
    EXPECT_EQ(asked_for_music(kTidal), 3);
    // The log says once why it is asked again.
    int why = 0;
    for (const std::string &line : lines(read("title-music.txt")))
        why += line.find("asked for again") != std::string::npos ? 1 : 0;
    EXPECT_EQ(why, 1) << read("title-music.txt");
}

// The focus moved on before the server answered: what it says is about the
// title it was asked for, and the one in focus now does not wait a minute.
TEST_F(ConsolePictures, MusicOfOneTitleDoesNotWaitForAnothers)
{
    const std::string song = std::string("/user/appmeta/") + kBare + "/snd0.at9";
    ftp_.files[song] = "a tune";
    ftp_.files[std::string("/user/appmeta/") + kTidal + "/snd0.at9"] = "another";
    ftp_.busy = {song};
    auto design = show_on(kBare, kTidal);
    ASSERT_TRUE(unanswered(*design, kBare)) << read("title-music.txt");
    rest(*design);
    // The server takes one client at a time, and has one as the first title
    // is asked about again.
    hui::orion::LocalFtp first;
    ASSERT_TRUE(first.open(ftp_.port()));
    send(*design, idle(), 50.0f);
    ASSERT_TRUE(until(*design, [&]() { return asked_for_music(kBare) > 1; }));
    send(*design, nav(Direction::right));
    rest(*design);
    EXPECT_EQ(asked_for_music(kTidal), 0);
    first.close();
    const std::string tune = dir_ + "/sounds/" + kTidal + ".at9";
    ASSERT_TRUE(until(*design, [&]() { return context_.title_music == tune; }))
        << context_.title_music << read("title-music.txt");
    EXPECT_EQ(asked_for_music(kTidal), 1);
    // Back on the first, its minute is not over.
    send(*design, nav(Direction::left));
    rest(*design);
    EXPECT_EQ(asked_for_music(kBare), 2);
    EXPECT_EQ(context_.title_music, "");
}

// Music of the player's own for such a title plays at once.
TEST_F(ConsolePictures, MusicOfThePlayersDoesNotWaitForTheSystem)
{
    const std::string song = std::string("/user/appmeta/") + kTidal + "/snd0.at9";
    ftp_.files[song] = "a tune";
    ftp_.busy = {song};
    write(dir_ + "/hover-music/tunes/calm.ogg",
          contents(HUI_SOURCE_DIR "/tests/fixtures/music/menu_main.ogg"));
    auto design = show_on(kTidal);
    ASSERT_TRUE(unanswered(*design, kTidal)) << read("title-music.txt");
    rest(*design);
    EXPECT_EQ(context_.title_music, "");
    choose(*design, "Choose music…");
    pick(*design, "Your music");
    pick(*design, "tunes/");
    pick(*design, "calm.ogg");
    send(*design, idle(), 1.0f);
    EXPECT_EQ(context_.title_music, dir_ + "/hover-music/" + kTidal + ".ogg");
    EXPECT_EQ(asked_for_music(kTidal), 1);
}

// Nor while the system is being asked, which takes as long as its FTP server
// likes: the player's own waited for that answer.
TEST_F(ConsolePictures, MusicOfThePlayersPlaysWhileTheSystemIsAsked)
{
    ftp_.stands_at = std::string("/user/appmeta/") + kTidal + "/snd0.at9";
    ftp_.files[ftp_.stands_at] = "a tune";
    ftp_.held = held_;
    write(dir_ + "/hover-music/tunes/calm.ogg",
          contents(HUI_SOURCE_DIR "/tests/fixtures/music/menu_main.ogg"));
    auto design = show_on(kBare, kTidal);
    Hold hold(held_);
    asks_a_slow_server(*design);
    choose(*design, "Choose music…");
    pick(*design, "Your music");
    pick(*design, "tunes/");
    pick(*design, "calm.ogg");
    send(*design, idle(), 1.0f);
    EXPECT_EQ(context_.title_music, dir_ + "/hover-music/" + kTidal + ".ogg");
    EXPECT_EQ(asked_for_music(kTidal), 1);
}

// And the tune ORION's own payload brings plays when that has ended, whatever
// the server is doing.
TEST_F(ConsolePictures, ThePayloadsTunePlaysWhileTheServerIsAsked)
{
    ftp_.stands_at = std::string("/user/appmeta/") + kTidal + "/snd0.at9";
    ftp_.files[ftp_.stands_at] = "a tune";
    ftp_.held = held_;
    auto design = show_on(kBare, kTidal);
    ASSERT_TRUE(until(*design, [&]() { return console_.sent("orion-playtime") == 1; }));
    Hold hold(held_);
    asks_a_slow_server(*design);
    const std::string tune = dir_ + "/sounds/" + kTidal + ".at9";
    write(tune, "a tune");
    rest(*design);
    EXPECT_EQ(context_.title_music, "");
    write(dir_ + "/system-playtime.txt", "PPSA90102\t60\t\n"); // it has ended
    rest(*design);
    EXPECT_EQ(context_.title_music, tune) << read("title-music.txt");
    EXPECT_EQ(asked_for_music(kTidal), 1);
}

// Games for an emulator that have no picture get their box art as ORION
// opens: found on libretro's thumbnails, it is kept in the box art folder
// and shown; what has none there is remembered, and not asked again.
TEST_F(ConsolePictures, BoxArtIsLookedForAsOrionOpens)
{
    thumbnails();
    serve();
    const std::string cover = dir_ + "/art/Nintendo - Game Boy Advance/Amber Vault.png";
    {
        auto design = show();
        ASSERT_TRUE(until(*design, [&]() { return !loaded(amber()).empty(); }))
            << ::testing::PrintToString(console_.trace());
        EXPECT_EQ(loaded(amber()), cover);
        EXPECT_EQ(contents(cover), png("box art"));
        EXPECT_TRUE(traced("ORION started; looking for box art"));
        EXPECT_TRUE(traced("art thread started"));
        // Settings, Box art says how the run went.
        ASSERT_TRUE(until(*design, [&]() { return lines(read("art/tried.txt")).size() == 4; }))
            << read("art/tried.txt");
        to_setting(*design, "Last run: Found 1 of 5, none for 4");
        EXPECT_FALSE(shows(*design, "Could not get box art")) << screen(*design);
    }
    // The next start asks about the one game again (this library was not
    // read anew, so it still shows no cover), and about none of the four.
    auto again = show();
    // It is over once it says what it found.
    ASSERT_TRUE(wait_for(*again, "Found box art for 1 game")) << screen(*again);
    const std::string base = std::string(hui::orion::ArtFetcher::kBase) + "/";
    for (const hui::testing::SceneGame &game : hui::testing::kSceneGames)
    {
        const std::string index = base + hui::library::url_encode(game.system) + "/Named_Boxarts/";
        if (std::string(game.name) != "Amber Vault")
            EXPECT_EQ(console_.asked(index), 1) << game.system;
    }
}

// Box art is on a drive that is at another port than when its folder was
// chosen: what is downloaded goes in with the rest of it. It went to the port
// the setting names, with no drive at it. When the folder changes, what the
// drive holds comes along; there was nothing to bring.
TEST_F(ConsolePictures, BoxArtGoesWithItsDrive)
{
    thumbnails();
    serve();
    library_.drives_root = dir_ + "/console";
    const std::string drives = library_.drives_root + "/mnt";
    const std::string kept = "/ORION/art/Nintendo - Super Nintendo Entertainment System/";
    write(drives + "/usb1" + kept + "Brass Meridian.png", png("kept from before"));
    std::filesystem::create_directories(drives + "/usb0");
    hui::orion::LibraryPrefs prefs;
    prefs.art_dir = drives + "/usb0/ORION/art";
    const std::string cover = "/Nintendo - Game Boy Advance/Amber Vault.png";
    auto design = show(prefs);
    ASSERT_TRUE(until(*design, [&]() { return !loaded(amber()).empty(); }))
        << ::testing::PrintToString(console_.trace());
    EXPECT_EQ(loaded(amber()), drives + "/usb1/ORION/art" + cover);
    EXPECT_EQ(contents(drives + "/usb1/ORION/art" + cover), png("box art"));
    // The search is over once it says so; then the drive changes ports.
    ASSERT_TRUE(wait_for(*design, "Found box art for 1 game")) << screen(*design);
    std::filesystem::rename(drives + "/usb1", drives + "/usb3");
    ++library_.generation; // the games were looked for again
    send(*design, idle(), 5.5f);
    std::filesystem::remove(drives + "/usb3/ORION/art" + cover);
    to_emulators(*design);
    listen();
    choose(*design, "Download box art again");
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    EXPECT_EQ(contents(drives + "/usb3/ORION/art" + cover), png("box art"));
    EXPECT_TRUE(std::filesystem::is_empty(drives + "/usb0"));
    EXPECT_FALSE(std::filesystem::exists(drives + "/usb1"));
    // On to the extended storage, then to ORION's own folder: what the drive
    // holds stays in use until it is there.
    for (const std::string &folder : {drives + "/ext0/ORION/art", dir_ + "/art"})
    {
        if (folder.starts_with(drives))
            next_setting(*design, "Looked in first, and where downloads go");
        else
            for (int i = 0; i < 2; ++i)
                send(*design, nav(Direction::left));
        EXPECT_TRUE(shows_path(*design, "Box art folder: ", folder)) << screen(*design);
        EXPECT_FALSE(std::filesystem::exists(folder + cover));
        context_.rescan_requested = false;
        ASSERT_TRUE(until(*design, [&]() { return context_.rescan_requested; })) << screen(*design);
        EXPECT_EQ(contents(folder + cover), png("box art"));
        EXPECT_EQ(contents(folder + kept.substr(10) + "Brass Meridian.png"),
                  png("kept from before"));
    }
}

// The drive for box art is in another port than the first and has no folder
// for it yet: the first picture makes it there. It went to the first port, with
// no drive in it, and was lost.
TEST_F(ConsolePictures, BoxArtIsMadeOnTheDriveThatIsThere)
{
    thumbnails();
    serve();
    library_.drives_root = dir_ + "/console";
    const std::string drives = library_.drives_root + "/mnt";
    std::filesystem::create_directories(drives + "/usb0");
    write(drives + "/usb1/roms/readme.txt", "a drive");
    hui::orion::LibraryPrefs prefs;
    prefs.art_dir = drives + "/usb0/ORION/art";
    auto design = show(prefs);
    ASSERT_TRUE(until(*design, [&]() { return !loaded(amber()).empty(); }))
        << ::testing::PrintToString(console_.trace());
    const std::string cover =
        drives + "/usb1/ORION/art/Nintendo - Game Boy Advance/Amber Vault.png";
    EXPECT_EQ(loaded(amber()), cover);
    EXPECT_EQ(contents(cover), png("box art"));
    EXPECT_TRUE(std::filesystem::is_empty(drives + "/usb0"));
}

// A drive with nothing on it yet looks like an empty port to ORION. The launch
// helper, asked as ORION opens, says that one is there.
TEST_F(ConsolePictures, BoxArtIsMadeOnAnEmptyDrive)
{
    thumbnails();
    serve();
    library_.drives_root = dir_ + "/console";
    const std::string drives = library_.drives_root + "/mnt";
    for (const char *slot : {"/usb0", "/usb2"})
        std::filesystem::create_directories(drives + slot);
    hui::orion::LibraryPrefs prefs;
    prefs.art_dir = drives + "/usb0/ORION/art";
    prefs.auto_art = false;
    auto design = show(prefs);
    started(*design);
    write(dir_ + "/drives-space.txt",
          "/mnt/usb0\t2097152\t0\n/mnt/usb2\t64000000000\t64000000000\n");
    send(*design, idle(), 1.0f);
    to_emulators(*design);
    listen();
    choose(*design, "Download box art again");
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    EXPECT_EQ(contents(drives + "/usb2/ORION/art/Nintendo - Game Boy Advance/Amber Vault.png"),
              png("box art"));
    EXPECT_TRUE(std::filesystem::is_empty(drives + "/usb0"));
}

// The drive box art is on is not plugged in: every game is without its cover
// then, and all of them were downloaded at each start, with nowhere to keep
// them. Asked for, ORION says why there is none. It looks once the drive is
// there.
TEST_F(ConsolePictures, NothingIsLookedForWithoutItsDrive)
{
    thumbnails();
    serve();
    library_.drives_root = dir_ + "/console";
    const std::string slot = library_.drives_root + "/mnt/usb0";
    std::filesystem::create_directories(slot); // which the console keeps
    write(dir_ + "/drives-space.txt", "/mnt/usb0\t64000000000\t64000000000\n"); // it was, once
    hui::orion::LibraryPrefs prefs;
    prefs.art_dir = slot + "/ORION/art";
    auto design = show(prefs);
    started(*design);
    wait_a_while(*design);
    send(*design, idle(), 3.0f);
    EXPECT_EQ(console_.asked("thumbnails.libretro.com"), 0);
    write(dir_ + "/drives-space.txt", "/mnt/usb0\t2097152\t1720320\n"); // as it is now
    const std::string why = "Could not get box art: the drive is not plugged in";
    to_emulators(*design);
    listen();
    choose(*design, "Download box art again");
    EXPECT_TRUE(played(Cue::error));
    EXPECT_TRUE(says(*design, why)) << screen(*design);
    send(*design, idle(), 9.0f);
    press_setting(*design, why); // which is what Find box art now says already
    EXPECT_TRUE(played(Cue::error));
    EXPECT_TRUE(says(*design, why)) << screen(*design);
    send(*design, idle(), 9.0f);
    EXPECT_TRUE(says(*design, why)) << screen(*design); // under its row
    EXPECT_EQ(console_.asked("thumbnails.libretro.com"), 0);
    EXPECT_TRUE(std::filesystem::is_empty(slot));
    // Plugged in.
    context_.rescan_requested = false;
    write(slot + "/roms/readme.txt", "a drive");
    ASSERT_TRUE(looks_on_the_drive(*design)) << screen(*design);
    ASSERT_TRUE(until(*design, [&]() { return !loaded(amber()).empty(); })) << screen(*design);
    EXPECT_EQ(contents(slot + "/ORION/art/Nintendo - Game Boy Advance/Amber Vault.png"),
              png("box art"));
    ASSERT_TRUE(wait_for(*design, "Last run: Found 1 of 5")) << screen(*design);
}

// Looking by itself is switched off while it waits for the drive: nothing is
// looked for once that is there, and nothing says any more that it is not.
TEST_F(ConsolePictures, ASearchSwitchedOffAsItWaitsDoesNotStart)
{
    thumbnails();
    serve();
    library_.drives_root = dir_ + "/console";
    const std::string slot = library_.drives_root + "/mnt/usb0";
    std::filesystem::create_directories(slot);
    hui::orion::LibraryPrefs prefs;
    prefs.art_dir = slot + "/ORION/art";
    auto design = show(prefs);
    started(*design);
    write(dir_ + "/drives-space.txt", "/mnt/usb0\t2097152\t1720320\n");
    press_setting(*design, "When ORION starts, new games get covers from the internet");
    to_setting(*design, "Could not get box art: the drive is not plugged in");
    write(slot + "/roms/readme.txt", "a drive");
    ASSERT_TRUE(looks_on_the_drive(*design)) << screen(*design);
    ASSERT_TRUE(wait_for(*design, "Covers from the internet for games without one"))
        << screen(*design);
    send(*design, idle(), 3.0f);
    wait_a_while(*design);
    EXPECT_EQ(console_.asked("thumbnails.libretro.com"), 0);
}

// Nobody answers whether a drive with nothing on it is there: no program on the
// console runs the launch helper. It is tried then; a slot with none refuses.
TEST_F(ConsolePictures, AnEmptyDriveIsTriedWhereNobodyCanTell)
{
    thumbnails();
    serve();
    library_.drives_root = dir_ + "/console";
    const std::string slot = library_.drives_root + "/mnt/usb0";
    std::filesystem::create_directories(slot);
    hui::orion::LibraryPrefs prefs;
    prefs.art_dir = slot + "/ORION/art";
    auto design = show(prefs);
    started(*design);
    send(*design, idle(), 10.0f);
    wait_a_while(*design);
    EXPECT_EQ(console_.asked("thumbnails.libretro.com"), 0);
    ASSERT_TRUE(looks_on_the_drive(*design)) << screen(*design);
    ASSERT_TRUE(until(*design, [&]() { return !loaded(amber()).empty(); })) << screen(*design);
    EXPECT_EQ(contents(slot + "/ORION/art/Nintendo - Game Boy Advance/Amber Vault.png"),
              png("box art"));
}

// A full drive, or one that takes nothing, refuses the first picture. That ends
// the search, and nothing more is asked for by itself: not what is in the case
// of a game that is looked at either. Asked for, it is tried again.
TEST_F(ConsolePictures, AFolderThatTakesNothingIsNotTriedAgainByItself)
{
    thumbnails();
    const std::string its_own = art_server() + "Nintendo%20-%20Game%20Boy%20Advance&name=Amber%20"
                                               "Vault.bin&kind=media&sure=1";
    pages_[its_own] = scan();
    serve();
    library_.drives_root = dir_ + "/console";
    const std::string kept = library_.drives_root + "/mnt/usb0/ORION";
    write(kept, "a file where the folder goes");
    write(library_.drives_root + "/mnt/usb0/roms/readme.txt", "a drive");
    hui::orion::LibraryPrefs prefs;
    prefs.art_dir = kept + "/art";
    auto design = show(prefs);
    listen();
    ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design) << read("art.txt");
    const std::string why = "Could not get box art: could not make"; // and where, below it
    EXPECT_TRUE(shows(*design, why)) << screen(*design);
    EXPECT_EQ(console_.asked("Amber%20Vault.png"), 1);
    // Nor once the emulators have been looked for again, when box art is too:
    // the library is not even gone over for games without it.
    press_setting(*design, "Finds the emulators on this");
    context_.rescan_requested = false;
    ++library_.generation;
    ASSERT_TRUE(wait_for(*design, "Found 0 emulators")) << screen(*design);
    wait_a_while(*design);
    EXPECT_EQ(console_.asked("Amber%20Vault.png"), 1);
    EXPECT_EQ(times_traced("starting the art thread"), 1);
    while (in_settings(*design))
        send(*design, press(Action::back), 1.0f);
    to_emulators(*design);
    send(*design, idle(), 9.0f);
    wait_a_while(*design);
    EXPECT_EQ(console_.asked("kind=media"), 0);
    listen();
    choose(*design, "Download box art again");
    ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design);
    EXPECT_TRUE(shows(*design, why)) << screen(*design);
    EXPECT_EQ(console_.asked("Amber%20Vault.png"), 2);
    std::filesystem::remove(kept); // it has room now
    listen();
    choose(*design, "Download box art again");
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    const std::string game = "/Nintendo - Game Boy Advance/Amber Vault.png";
    EXPECT_EQ(contents(kept + "/art" + game), png("box art"));
    EXPECT_EQ(contents(kept + "/art/disc" + game), scan());
}

// Only the back of a case is missing, and its folder cannot be made. Such a
// search counts no games: its row says why it ended, and not that it found none
// of none.
TEST_F(ConsolePictures, ASearchForBacksAloneSaysWhyItEnded)
{
    const std::string cover = dir_ + "/cover.png";
    write(cover, scan());
    for (hui::library::Title &title : library_.titles)
    {
        if (!title.is_rom())
            continue;
        title.icon = cover;
        title.icon_width = title.icon_height = 500;
    }
    pages_[art_server() + "Sony%20-%20PlayStation&name=Cinder%20Atlas.bin&kind=back&sure=1"] =
        hui::testing::png_picture(151, 118);
    write(dir_ + "/art/full", "a file where the folder goes");
    serve();
    auto design = show();
    listen();
    ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design) << read("art.txt");
    EXPECT_EQ(console_.asked("Cinder%20Atlas.bin&kind=back"), 1);
    send(*design, idle(), 9.0f); // the note that said so has gone
    to_setting(*design, "Could not get box art: could not make");
}

// The disc of the game looked at is the first that cannot be kept: no other is
// asked for, and nobody is told of what nobody asked for.
TEST_F(ConsolePictures, ADiscThatCannotBeKeptIsTheLastOne)
{
    const std::string server = art_server();
    for (const char *game : {"Nintendo%20-%20Game%20Boy%20Advance&name=Amber%20Vault.bin",
                             "Nintendo%20-%20Super%20Nintendo%20Entertainment%20System&name="
                             "Brass%20Meridian.bin"})
        pages_[server + game + "&kind=media&sure=1"] = scan();
    serve();
    auto design = show();
    ASSERT_TRUE(until(*design, [&]() { return !read("art/tried.txt").empty(); }));
    send(*design, idle(), 9.0f);
    write(dir_ + "/art/disc", "a file where the folder goes");
    listen();
    to_emulators(*design);
    send(*design, idle(), 1.5f);
    ASSERT_TRUE(until(*design, [&]() { return console_.asked("kind=media") == 1; }));
    wait_a_while(*design);
    next_system(*design);
    send(*design, idle(), 1.5f);
    wait_a_while(*design);
    EXPECT_EQ(console_.asked("kind=media"), 1);
    EXPECT_EQ(times(Cue::error), 0);
}

// Pulled out during a search: that ends, and says why. It goes on when the drive
// is back, with the games it did not come to.
TEST_F(ConsolePictures, ASearchGoesOnWithItsDrive)
{
    thumbnails();
    slow_ = std::string(hui::orion::ArtFetcher::kBase) +
            "/Nintendo%20-%20Game%20Boy%20Advance/Named_Boxarts/Amber%20Vault.png";
    held_->store(true); // the search starts with ORION
    serve();
    library_.drives_root = dir_ + "/console";
    const std::string slot = library_.drives_root + "/mnt/usb0";
    write(slot + "/ORION/art/readme.txt", "box art");
    hui::orion::LibraryPrefs prefs;
    prefs.art_dir = slot + "/ORION/art";
    auto design = show(prefs);
    hui::testing::Hold hold(held_);
    started(*design);
    write(dir_ + "/drives-space.txt", "/mnt/usb0\t64000000000\t60000000000\n");
    send(*design, idle(), 1.0f); // it is read
    ASSERT_TRUE(until(*design, [&]() { return console_.asked("Amber%20Vault") > 0; }));
    std::filesystem::rename(slot, dir_ + "/pulled out");
    std::filesystem::create_directory(slot);
    listen();
    hold.release();
    ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design);
    EXPECT_TRUE(says(*design, "Could not get box art: the drive is not plugged in"))
        << screen(*design);
    wait_a_while(*design);
    EXPECT_TRUE(std::filesystem::is_empty(slot));
    EXPECT_EQ(console_.asked("Amber%20Vault.png"), 1);
    std::filesystem::remove(slot);
    std::filesystem::rename(dir_ + "/pulled out", slot);
    ASSERT_TRUE(looks_on_the_drive(*design)) << screen(*design);
    ASSERT_TRUE(until(*design, [&]() { return !loaded(amber()).empty(); })) << screen(*design);
    EXPECT_EQ(contents(slot + "/ORION/art/Nintendo - Game Boy Advance/Amber Vault.png"),
              png("box art"));
}

// The drive that holds the box art is plugged in after ORION has opened. ORION
// notices, and looks for the covers on it before it asks for any: all of them
// were downloaded again.
TEST_F(ConsolePictures, CoversOnADrivePluggedInLateAreNotDownloaded)
{
    thumbnails();
    serve();
    library_.drives_root = dir_ + "/console";
    const std::string slot = library_.drives_root + "/mnt/usb0";
    const std::string kept = "/ORION/art/Nintendo - Game Boy Advance/Amber Vault.png";
    write(dir_ + "/drive" + kept, png("kept from before"));
    std::filesystem::create_directories(slot); // which the console keeps
    hui::orion::LibraryPrefs prefs;
    prefs.art_dir = slot + "/ORION/art";
    for (const bool asked_for : {false, true})
    {
        auto design = show(prefs);
        started(*design);
        write(dir_ + "/drives-space.txt",
              std::string("/mnt/usb0\t2097152\t") + (asked_for ? "1\n" : "0\n"));
        send(*design, idle(), 4.0f);
        if (asked_for)
            to_setting(*design, "Could not get box art: the drive is not plugged in");
        context_.rescan_requested = false;
        std::filesystem::remove(slot);
        std::filesystem::rename(dir_ + "/drive", slot);
        if (asked_for) // before ORION has seen it
        {
            send(*design, press(Action::confirm), 0.0f);
            EXPECT_TRUE(played(Cue::select));
            EXPECT_TRUE(context_.rescan_requested);
        }
        ASSERT_TRUE(until(*design, [&]() { return context_.rescan_requested; }));
        wait_a_while(*design);
        EXPECT_EQ(console_.asked("thumbnails.libretro.com"), asked_for ? 4 : 0);
        // The app has gone over the library, and found it.
        game("Amber Vault").icon = slot + kept;
        ++library_.generation;
        context_.rescan_requested = false;
        ASSERT_TRUE(until(*design, [&]() { return !read("art/tried.txt").empty(); }))
            << screen(*design);
        EXPECT_EQ(console_.asked("Amber%20Vault.png"), 0);
        EXPECT_EQ(contents(slot + kept), png("kept from before"));
        design.reset();
        game("Amber Vault").icon.clear();
        std::filesystem::remove(dir_ + "/art/tried.txt");
        std::filesystem::rename(slot, dir_ + "/drive");
        std::filesystem::create_directory(slot);
    }
}

// Chosen in Settings, and in the setup of a new console: both say where the
// covers go, and what there is of them comes along.
TEST_F(ConsolePictures, TheUsbDriveIsTheOneThatIsThere)
{
    library_.drives_root = dir_ + "/console";
    const std::string drives = library_.drives_root + "/mnt";
    std::filesystem::create_directories(drives + "/usb0");
    const std::string kept = "/Nintendo - Game Boy Advance/Amber Vault.png";
    write(dir_ + "/art" + kept, png("kept from before"));
    hui::orion::LibraryPrefs prefs;
    prefs.auto_art = false;
    for (const bool setup : {false, true})
    {
        const std::string folder = drives + (setup ? "/usb3" : "/usb1") + "/ORION/art";
        std::filesystem::remove_all(drives + "/usb1");
        write(folder.substr(0, folder.size() - 10) + "/roms/readme.txt", "a drive");
        library_.offer_setup = setup;
        auto design = show(prefs);
        const std::string row =
            setup ? "Where covers go: " : "Looked in first, and where downloads go: ";
        if (setup)
        {
            for (int i = 0; i < 6; ++i) // Welcome, Look, Emulators, Labels, Tabs, Your games
                send(*design, press(Action::page_next));
            for (int i = 0; i < 4; ++i) // to the last of the rows
                send(*design, nav(Direction::down));
        }
        else
            to_setting(*design, row);
        EXPECT_TRUE(shows_path(*design, row, dir_ + "/art")) << screen(*design);
        send(*design, nav(Direction::right));
        EXPECT_TRUE(shows_path(*design, "Box art folder: ", folder)) << screen(*design);
        context_.rescan_requested = false;
        ASSERT_TRUE(until(*design, [&]() { return context_.rescan_requested; })) << screen(*design);
        EXPECT_EQ(contents(folder + kept), png("kept from before"));
        EXPECT_EQ(hui::orion::load_prefs(dir_, library_.drives_root).art_dir,
                  drives + "/usb0/ORION/art");
        EXPECT_TRUE(std::filesystem::is_empty(drives + "/usb0"));
        EXPECT_TRUE(shows_path(*design, row, folder)) << screen(*design);
        EXPECT_TRUE(says(*design, "USB drive")) << screen(*design);
    }
}

// The disc's own picture, for the opened case, is kept with the box art. The
// app has it as long as the case is open.
TEST_F(ConsolePictures, ADiscsPictureGoesWithItsDrive)
{
    library_.drives_root = dir_ + "/console";
    const std::string drives = library_.drives_root + "/mnt";
    const std::string kept = drives + "/usb1/ORION/art/disc/Nintendo - Wii/Amber Vault.png";
    write(kept, png("its disc"));
    hui::library::Title &disc = game("Amber Vault");
    disc.system = library_.emulator.systems[0].name = "Nintendo - Wii";
    hui::orion::LibraryPrefs prefs;
    prefs.auto_art = false;
    prefs.art_dir = drives + "/usb0/ORION/art";
    auto design = show(prefs);
    to_emulators(*design);
    EXPECT_EQ(context_.disc_wanted, "");
    choose(*design, "Open case");
    EXPECT_EQ(context_.disc_wanted, kept);
    send(*design, press(Action::back), 2.0f);
    EXPECT_EQ(context_.disc_wanted, "");
}

// The machine a game goes into is wanted as it starts, for as long as the
// scene plays: its picture is a large one, and nobody sees it in a case that
// is only opened.
TEST_F(ConsolePictures, AGamesMachineIsWantedWhileItStarts)
{
    install_retroarch();
    auto design = show();
    started(*design);
    to_emulators(*design);
    EXPECT_EQ(context_.machine_wanted, "");
    choose(*design, "Open case");
    send(*design, idle(), 0.5f);
    EXPECT_EQ(context_.machine_wanted, "");
    send(*design, press(Action::back), 2.0f);
    ASSERT_EQ(starts(), 0);
    send(*design, press(Action::confirm), 0.2f);
    ASSERT_EQ(starts(), 1) << screen(*design);
    EXPECT_EQ(context_.machine_wanted, "gba");
    send(*design, idle(), 1.0f);
    EXPECT_EQ(context_.machine_wanted, "gba");
    send(*design, idle(), 3.0f);
    EXPECT_TRUE(context_.exit_requested);
    EXPECT_EQ(context_.machine_wanted, "");
}

// The picture there is of a computer's game may be of its cassette, or of the
// CD it came out on later. That is what lies in its opened case, and into the
// disk drive goes a disk: drawn, as for a game without a picture.
TEST_F(ConsolePictures, OnlyADiskGoesIntoADiskDrive)
{
    install_retroarch();
    constexpr const char *kSystem = "Commodore - 64";
    game("Amber Vault").system = library_.emulator.systems[0].name = kSystem;
    library_.emulator.cores[0].databases = {kSystem};
    const std::string kept = dir_ + "/art/disc/Commodore - 64/Amber Vault.png";
    write(kept, png("what it was on"));
    struct Edition
    {
        const char *name;
        int width;
        bool round;
        bool goes_in;
    };
    for (const Edition &edition :
         {Edition{"disk", 992, false, true}, //
          Edition{"cassette", 1613, false, false}, Edition{"CD", 1000, true, false}})
    {
        SCOPED_TRACE(edition.name);
        library_.disc_file = kept;
        library_.disc_texture = 78;
        library_.disc_width = edition.width;
        library_.disc_height = 1000;
        library_.disc_round = edition.round;
        context_.exit_requested = false;
        auto design = show();
        started(*design);
        to_emulators(*design);
        choose(*design, "Open case");
        EXPECT_EQ(context_.disc_wanted, kept);
        send(*design, idle(), 1.5f);
        EXPECT_TRUE(draws(*design, 78));
        send(*design, press(Action::back), 0.1f);
        EXPECT_TRUE(draws(*design, 78)) << "as the case shuts";
        send(*design, idle(), 2.0f);
        ASSERT_EQ(starts(), 0);
        send(*design, press(Action::confirm), 1.0f);
        ASSERT_EQ(starts(), 1) << screen(*design);
        EXPECT_EQ(context_.machine_wanted, "c64");
        EXPECT_EQ(draws(*design, 78), edition.goes_in);
        EXPECT_EQ(context_.disc_wanted, edition.goes_in ? kept : "");
        EXPECT_TRUE(says(*design, "Starting Amber Vault…")) << screen(*design);
    }
}

// The console's own titles go into the console they were made for.
TEST_F(ConsolePictures, APs5TitleGoesIntoAPs5)
{
    auto design = show_on(kTidal);
    send(*design, press(Action::confirm), 0.2f);
    EXPECT_EQ(context_.machine_wanted, "ps5") << screen(*design);
    send(*design, idle(), 4.0f);
    EXPECT_EQ(context_.machine_wanted, "");
}

TEST_F(ConsolePictures, APs4TitleGoesIntoAPs4)
{
    for (hui::library::Title &title : library_.titles)
        title.platform = hui::library::Platform::ps4;
    auto design = show_on(kTidal);
    send(*design, press(Action::confirm), 0.2f);
    EXPECT_EQ(context_.machine_wanted, "ps4") << screen(*design);
}

// A game rebuilt for the PS5 goes into the console its player says it was
// made for; what is started is the title it is.
TEST_F(ConsolePictures, ARebuiltGameGoesIntoTheConsoleItWasMadeFor)
{
    game("Tidal Echo").made_for = "Nintendo - GameCube";
    auto design = show_on(kTidal);
    send(*design, press(Action::confirm), 0.2f);
    EXPECT_EQ(context_.machine_wanted, "gamecube") << screen(*design);
    EXPECT_TRUE(says(*design, "Starting Tidal Echo…")) << screen(*design);
}

// The picture of a game's own disc or cartridge is asked for when somebody
// looks at the game: as its case opens, and once the focus has rested on
// it, so that it is there by the time the game is started.
TEST_F(ConsolePictures, ACartridgesPictureIsFetchedForWhoLooksAtIt)
{
    const std::string kept = dir_ + "/art/disc/Nintendo - Game Boy Advance/Amber Vault.png";
    const std::string mine = art_server() + "Nintendo%20-%20Game%20Boy%20Advance&name=Amber%20"
                                            "Vault.bin&kind=media&sure=1";
    pages_[mine] = scan();
    serve();
    for (const bool rests : {false, true})
    {
        std::filesystem::remove_all(dir_ + "/art");
        const int before = console_.asked("kind=media");
        auto design = show();
        send(*design, idle(), 3.0f); // Ciel Ouvert is homebrew: never sold on a disc
        to_emulators(*design);
        send(*design, idle(), 0.4f);
        EXPECT_EQ(console_.asked("kind=media"), before);
        if (rests)
            send(*design, idle(), 1.0f);
        else
            choose(*design, "Open case");
        ASSERT_TRUE(until(*design, [&]() { return contents(kept) == scan(); })) << rests;
        EXPECT_EQ(console_.asked(mine), before + 1);
        if (rests)
            choose(*design, "Open case");
        // What arrives while the case is open is shown in it.
        EXPECT_TRUE(until(*design, [&]() { return context_.disc_wanted == kept; })) << rests;
        send(*design, press(Action::back), 2.0f);
        choose(*design, "Open case");
        EXPECT_EQ(context_.disc_wanted, kept);
        send(*design, idle(), 3.0f);
        EXPECT_EQ(console_.asked("kind=media"), before + 1); // it is here now
    }
}

// Without the scene a game starts at once, and nothing is fetched ahead for
// it; nothing at all where box art is not looked for by itself.
TEST_F(ConsolePictures, ACartridgesPictureIsNotFetchedForNothing)
{
    art_server();
    serve();
    // (In this order: the second one is written down as one there is none of.)
    for (const char *off : {"looking", "the scene"})
    {
        hui::orion::LibraryPrefs prefs;
        prefs.launch_animation = std::string(off) != "the scene";
        prefs.auto_art = std::string(off) != "looking";
        auto design = show(prefs);
        const int before = console_.asked("kind=media");
        to_emulators(*design);
        send(*design, idle(), 3.0f);
        EXPECT_EQ(console_.asked("kind=media"), before) << off;
        choose(*design, "Open case");
        send(*design, idle(), 1.0f);
        if (prefs.auto_art) // looked into, it is worth a question all the same
            EXPECT_TRUE(until(*design, [&]() { return console_.asked("kind=media") > before; }));
        else
        {
            wait_a_while(*design);
            EXPECT_EQ(console_.asked("kind=media"), before) << off;
        }
    }
}

// A server that cannot say for now is asked at the next start, and not again
// and again while the player looks at the game.
TEST_F(ConsolePictures, ACartridgesPictureIsAskedForOnce)
{
    unsure_ = art_server() + "Nintendo%20-%20Game%20Boy%20Advance&name=Amber%20Vault.bin&kind="
                             "media&sure=1";
    serve();
    for (int start = 1; start <= 2; ++start)
    {
        auto design = show();
        to_emulators(*design);
        send(*design, idle(), 1.5f);
        ASSERT_TRUE(until(*design, [&]() { return console_.asked(unsure_) == start; }));
        for (int times = 0; times < 3; ++times)
        {
            wait_a_while(*design);
            send(*design, idle(), 2.0f);
        }
        choose(*design, "Open case");
        wait_a_while(*design);
        EXPECT_EQ(console_.asked(unsure_), start);
        EXPECT_EQ(read("art/tried-disc.txt"), "");
    }
}

// One nobody has a picture of is not asked for again at the next start. The
// player's own word asks for everything anew: the cover, the back of the
// case and what is in it.
TEST_F(ConsolePictures, ACartridgeWithoutAPictureIsLeftAloneForAWhile)
{
    game("Amber Vault").system = library_.emulator.systems[0].name = "Sony - PlayStation 2";
    const std::string server = art_server() + "Sony%20-%20PlayStation%202&name=Amber%20Vault.bin";
    serve();
    auto design = show();
    to_emulators(*design);
    send(*design, idle(), 1.5f);
    ASSERT_TRUE(until(*design, [&]() { return !read("art/tried-disc.txt").empty(); }));
    EXPECT_EQ(lines(read("art/tried-disc.txt")).size(), 1u);
    EXPECT_EQ(read("art/tried-disc.txt").rfind(amber() + " ", 0), 0u);
    EXPECT_EQ(console_.asked(server + "&kind=media"), 1);
    design = show();
    to_emulators(*design);
    send(*design, idle(), 1.5f);
    choose(*design, "Open case");
    send(*design, idle(), 1.5f);
    send(*design, press(Action::back), 2.0f);
    EXPECT_EQ(console_.asked(server + "&kind=media"), 1);

    // There now, and a cover it shows and a back it had before are replaced.
    const std::string folder = "/Sony - PlayStation 2/Amber Vault.png";
    hui::library::Title &title = game("Amber Vault");
    title.full_cover = dir_ + "/art/full" + folder;
    write(title.full_cover, "the back of another land");
    for (const char *kind : {"front", "side", "media"})
        pages_[server + "&kind=" + kind + "&sure=1"] = scan();
    pages_[server + "&kind=back&sure=1"] = hui::testing::png_picture(27, 38);
    serve();
    context_.new_full_covers.clear();
    choose(*design, "Download box art again");
    ASSERT_TRUE(until(*design, [&]() { return contents(dir_ + "/art/disc" + folder) == scan(); }))
        << read("art.txt");
    EXPECT_EQ(contents(dir_ + "/art" + folder), scan());
    EXPECT_NE(contents(title.full_cover), "the back of another land");
    ASSERT_TRUE(until(*design, [&]() { return !context_.new_full_covers.empty(); }));
    EXPECT_EQ(context_.new_full_covers.front().second, title.full_cover);
}

// What there is of a PS1 game's back is its jewel case's: it is not asked for
// of a game in one of America's long boxes, nor of one in cardboard.
TEST_F(ConsolePictures, OnlyAJewelCaseIsAskedAPs1Back)
{
    hui::library::Title &title = game("Cinder Atlas");
    title.icon = dir_ + "/cover.png";
    title.icon_height = 500;
    write(title.icon, scan());
    art_server();
    serve();
    for (const int width : {310, 355, 500})
    {
        title.icon_width = width;
        auto design = show();
        send(*design, idle(), 1.0f);
        if (width == 500)
        {
            ASSERT_TRUE(
                until(*design, [&]() { return console_.asked("Atlas.bin&kind=back") > 0; }));
            continue;
        }
        wait_a_while(*design);
        EXPECT_EQ(console_.asked("Atlas.bin&kind=back"), 0) << width;
    }
}

// Nobody keeps the backs of cardboard boxes: only its cartridge is asked for.
TEST_F(ConsolePictures, ABoxIsAskedNoBack)
{
    hui::library::Title &title = game("Brass Meridian");
    title.icon = dir_ + "/cover.png";
    title.icon_width = 500;
    title.icon_height = 357;
    write(title.icon, scan());
    const std::string file = title.path.substr(title.path.rfind(' ') + 1);
    art_server();
    serve();
    auto design = show();
    to_emulators(*design);
    next_system(*design);
    choose(*design, "Open case");
    ASSERT_TRUE(until(*design, [&]() { return console_.asked(file + "&kind=media") > 0; }));
    wait_a_while(*design);
    EXPECT_EQ(console_.asked(file + "&kind=back"), 0);
}

// The player's own scan of the whole cover is not ORION's to replace.
TEST_F(ConsolePictures, TheirOwnFullCoverStays)
{
    hui::library::Title &title = game("Amber Vault");
    title.system = library_.emulator.systems[0].name = "Sony - PlayStation 2";
    title.full_cover = dir_ + "/scans/Amber Vault.png";
    const std::string server = art_server() + "Sony%20-%20PlayStation%202&name=Amber%20Vault.bin";
    for (const char *kind : {"front", "back", "side", "media"})
        pages_[server + "&kind=" + kind + "&sure=1"] = scan();
    serve();
    hui::orion::LibraryPrefs prefs;
    prefs.auto_art = false; // the search as ORION opens says the same
    auto design = show(prefs);
    to_emulators(*design);
    listen();
    choose(*design, "Download box art again");
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    EXPECT_EQ(contents(dir_ + "/art/Sony - PlayStation 2/Amber Vault.png"), scan());
    EXPECT_EQ(contents(dir_ + "/art/disc/Sony - PlayStation 2/Amber Vault.png"), scan());
    EXPECT_EQ(console_.asked("name=Amber%20Vault.bin&kind=back"), 0);
}

// The picture ES-DE's scraper saved of the cartridge serves as well.
TEST_F(ConsolePictures, ACartridgesPictureOfEsDesIsUsed)
{
    install_retroarch();
    const std::string kept = retroarch_ + "/es-de/ES-DE/downloaded_media/gba/physicalmedia/"
                                          "Amber Vault.png";
    write(kept, png("its cartridge"));
    art_server();
    serve();
    auto design = show();
    to_emulators(*design);
    send(*design, idle(), 3.0f);
    choose(*design, "Open case");
    EXPECT_EQ(context_.disc_wanted, kept);
    send(*design, idle(), 1.0f);
    EXPECT_EQ(console_.asked("kind=media"), 0);
}

// A console game's picture is the home screen's; its case's back and its
// disc come from the art server, and are asked for again with it.
TEST_F(ConsolePictures, AConsoleGamesDiscComesFromTheArtServer)
{
    const std::string server = art_server();
    const std::string kept = dir_ + "/art/disc/Console/";
    serve();
    auto design = show_on(kTidal);
    ASSERT_TRUE(until(*design, [&]() { return console_.asked("kind=media") > 0; }));
    ASSERT_TRUE(until(*design, [&]() { return !read("art/tried-disc.txt").empty(); }));
    EXPECT_EQ(console_.asked(server + "ps5&name=Tidal%20Echo&kind=media&sure=1") +
                  console_.asked(server + "ps4&name=Tidal%20Echo&kind=media&sure=1"),
              1);
    for (const char *system : {"ps4", "ps5"})
        pages_[server + system + "&name=Tidal%20Echo&kind=media&sure=1"] = scan();
    serve();
    choose(*design, "Download HD picture");
    ASSERT_TRUE(
        until(*design, [&]() { return contents(kept + std::string(kTidal) + ".png") == scan(); }))
        << read("art.txt");
    choose(*design, "Open case");
    EXPECT_EQ(context_.disc_wanted, kept + kTidal + ".png");
}

// Until then the disc wears the picture the home screen shows behind the
// game, never the front of the case it lies in. The disc's own picture takes
// its place in the open case, and a closed case asks for neither.
TEST_F(ConsolePictures, AConsoleGamesDiscWearsItsHomeScreenUntilThen)
{
    settings_.reduced_motion = true;
    const std::string server = art_server();
    const std::string behind = dir_ + "/backdrops/" + kTidal + ".png";
    const std::string kept = dir_ + "/art/disc/Console/" + kTidal + ".png";
    write(behind, scan());
    hui::orion::LibraryPrefs prefs;
    prefs.launch_animation = false; // the disc is asked for as the case opens
    auto design = show_on(kTidal, {}, prefs);
    const auto loads = [this](const std::string &file, std::uint32_t texture, int width, int height)
    {
        library_.disc_file = file;
        library_.disc_texture = texture;
        library_.disc_width = width;
        library_.disc_height = height;
    };
    slow_ = server + "ps5&name=Tidal%20Echo&kind=media&sure=1";
    pages_[slow_] = scan();
    Hold hold(held_);
    serve();
    choose(*design, "Open case");
    ASSERT_EQ(context_.disc_wanted, behind);
    const std::size_t bare = shapes(*design);
    loads(behind, 77, 1024, 576);
    send(*design, idle(), 0.5f);
    EXPECT_TRUE(draws(*design, 77));
    const std::size_t printed = shapes(*design);
    EXPECT_LT(printed, bare); // the picture in the place of its name

    hold.release();
    ASSERT_TRUE(until(*design, [&]() { return context_.disc_wanted == kept; })) << read("art.txt");
    EXPECT_FALSE(draws(*design, 77)); // that file is not the one wanted now
    loads(kept, 78, 1000, 1000);
    send(*design, idle(), 0.5f);
    EXPECT_TRUE(draws(*design, 78));
    EXPECT_LT(shapes(*design), printed); // a picture of the whole disc: nothing is drawn on it
    send(*design, press(Action::back), 2.0f);
    EXPECT_EQ(context_.disc_wanted, "");
    EXPECT_FALSE(draws(*design, 78));
    choose(*design, "Open case");
    EXPECT_EQ(context_.disc_wanted, kept);
    send(*design, press(Action::back), 2.0f);

    // A file that turns out to be the card of a shop, or the case: the disc is
    // drawn, as it was without one.
    choose(*design, "Open case");
    ASSERT_EQ(context_.disc_wanted, kept);
    loads(kept, 79, 357, 512);
    send(*design, idle(), 0.5f);
    EXPECT_FALSE(draws(*design, 79));
    EXPECT_EQ(context_.disc_wanted, behind);
    loads(behind, 77, 1024, 576);
    send(*design, idle(), 0.5f);
    EXPECT_TRUE(draws(*design, 77));
    EXPECT_EQ(shapes(*design), printed);
    send(*design, press(Action::back), 2.0f);

    // Where things move it fades in over the drawn disc: itself, and not a
    // second time as what is printed on that.
    settings_.reduced_motion = false;
    loads("", 0, 0, 0);
    choose(*design, "Open case");
    send(*design, idle(), 2.0f);
    loads(kept, 78, 1000, 1000);
    send(*design, idle(), 0.1f);
    frame_.reset();
    design->draw(frame_);
    int drawn = 0;
    for (const hui::gfx::Run &run : frame_.overlay.runs())
    {
        for (std::uint32_t i = run.first; i < run.first + run.count; ++i)
        {
            const hui::gfx::Instance &one = frame_.overlay.instances()[i];
            const auto kind = static_cast<hui::gfx::Shape>(static_cast<int>(one.params[3]));
            drawn += run.texture == 78 && kind == hui::gfx::Shape::quad && one.params[0] > 0.5f;
        }
    }
    EXPECT_EQ(drawn, 1);
}

// Covers found while another note is being read are told of after it, and
// heard then: not at a moment when nothing on the screen speaks of them.
TEST_F(ConsolePictures, NewsSoundsAsItIsTold)
{
    thumbnails();
    serve();
    write(library_.self_path + "/remove-result.txt", "home 0 PPSA90102\tthe system is busy\n");
    auto design = show();
    send(*design, idle(), 0.0f);
    listen();
    // A frame at a time: the run is over long before the note is.
    const auto over = [&]() { return lines(read("art/tried.txt")).size() == 4; };
    for (int tries = 0; tries < 2000 && !over(); ++tries)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        send(*design, idle(), 0.0f);
    }
    ASSERT_TRUE(over()) << read("art/tried.txt");
    send(*design, idle(), 0.5f);
    EXPECT_TRUE(says(*design, "Could not remove Pocket Cinema: the system is busy"))
        << screen(*design);
    EXPECT_FALSE(heard(Cue::saved));
    ASSERT_TRUE(wait_for(*design, "Found box art for 1 game")) << screen(*design);
    EXPECT_TRUE(heard(Cue::saved));
}

// Download box art again, on a game: its cover is looked for anew whatever
// a run brought before, and how that went is said.
TEST_F(ConsolePictures, BoxArtAskedForAgainIsFetchedAnew)
{
    thumbnails();
    serve();
    const std::string cover = dir_ + "/art/Nintendo - Game Boy Advance/Amber Vault.png";
    auto design = show();
    ASSERT_TRUE(wait_for(*design, "Found box art for 1 game")) << screen(*design);
    EXPECT_EQ(contents(cover), png("box art"));
    // libretro has a better scan of it since.
    pages_[std::string(hui::orion::ArtFetcher::kBase) +
           "/Nintendo%20-%20Game%20Boy%20Advance/Named_Boxarts/Amber%20Vault.png"] =
        png("a better scan");
    serve();
    send(*design, idle(), 5.5f); // what the first run said is gone
    to_emulators(*design);
    listen();
    choose(*design, "Download box art again");
    EXPECT_TRUE(heard(Cue::select));
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    EXPECT_TRUE(says(*design, "Found box art for 1 game")) << screen(*design);
    EXPECT_EQ(contents(cover), png("a better scan"));
}

// A picture the player chose for a game stays when ORION finds box art for it.
// It went from the tile until ORION was next opened. What was found is what "Use
// its own picture" brings, and the note says so.
TEST_F(ConsolePictures, BoxArtFoundWaitsUnderAPictureOfThePlayers)
{
    thumbnails();
    covers(2);
    slow_ = std::string(hui::orion::ArtFetcher::kBase) +
            "/Nintendo%20-%20Game%20Boy%20Advance/Named_Boxarts/Amber%20Vault.png";
    serve();
    hui::orion::LibraryPrefs prefs;
    prefs.auto_art = false;
    const std::string chosen = dir_ + "/custom-art/" + amber() + ".png";
    game("Amber Vault").icon = chosen;
    game("Amber Vault").own_icon = "-"; // as library::apply_custom_art leaves it
    auto design = show(prefs);
    to_emulators(*design);
    listen();
    choose(*design, "Download box art again");
    const std::string note = "Found box art for Amber Vault; your picture stays until you choose "
                             "\xe2\x80\x9cUse its own picture\xe2\x80\x9d";
    ASSERT_TRUE(until(*design, [&]() { return mentions(*design, note); })) << screen(*design);
    EXPECT_TRUE(heard(Cue::saved));
    const std::string found = dir_ + "/art/Nintendo - Game Boy Advance/Amber Vault.png";
    EXPECT_EQ(contents(found), png("box art"));
    EXPECT_EQ(loaded(amber()), found);
    EXPECT_FALSE(context_.new_icons.back().worn);

    // Found while others are tried on, it is not what Circle puts back.
    send(*design, idle(), 6.0f);
    context_.new_icons.clear();
    held_->store(true);
    Hold hold(held_);
    choose(*design, "Download box art again");
    find_art(*design);
    ASSERT_TRUE(until(*design, [&]() { return shows(*design, "Cover 1 of 2"); }))
        << screen(*design);
    EXPECT_EQ(loaded(amber()), dir_ + "/art/picks/" + amber() + "-0.png");
    EXPECT_TRUE(context_.new_icons.back().worn);
    hold.release();
    ASSERT_TRUE(until(*design, [&]() { return loaded(amber()) == found; }));
    EXPECT_FALSE(context_.new_icons.back().worn);
    send(*design, press(Action::back));
    EXPECT_EQ(loaded(amber()), chosen);
    EXPECT_TRUE(context_.new_icons.back().worn);
}

// While a run is going no other is started: it says to try again.
TEST_F(ConsolePictures, BoxArtAskedForDuringARunSaysToWait)
{
    thumbnails();
    slow_ = std::string(hui::orion::ArtFetcher::kBase) +
            "/Nintendo%20-%20Game%20Boy%20Advance/Named_Boxarts/";
    serve();
    held_->store(true); // the run of the start waits at its first question
    auto design = show();
    Hold hold(held_);
    to_emulators(*design);
    listen();
    choose(*design, "Download box art again");
    EXPECT_TRUE(heard(Cue::error));
    EXPECT_TRUE(says(*design, "Box art is downloading; try again when it is done"))
        << screen(*design);
    hold.release();
    ASSERT_TRUE(wait_for(*design, "Found box art for 1 game")) << screen(*design);
}

// With looking by itself off, nothing is asked of anyone.
TEST_F(ConsolePictures, BoxArtIsNotLookedForWhenThatIsOff)
{
    thumbnails();
    serve();
    hui::orion::LibraryPrefs prefs;
    prefs.auto_art = false;
    auto design = show(prefs);
    send(*design, idle(), 3.0f);
    EXPECT_EQ(console_.asked("thumbnails.libretro.com"), 0);
    EXPECT_FALSE(traced("looking for box art"));
    EXPECT_TRUE(loaded(amber()).empty());
}

// Find other art: SteamGridDB's covers of the game are tried on its tile,
// one after another; Cross keeps the one shown, fetched whole.
TEST_F(ConsolePictures, CoversAreTriedOnTheTileAndOneIsKept)
{
    thumbnails();
    covers(2);
    serve();
    auto design = show();
    find_art(*design);
    EXPECT_TRUE(heard(Cue::select));
    const std::string picks = dir_ + "/art/picks/" + amber();
    ASSERT_TRUE(until(*design, [&]() { return shows(*design, "Cover 1 of 2"); }))
        << screen(*design);
    EXPECT_TRUE(says(*design, "Cover 1 of 2  \xc2\xb7  Left and Right to look, Cross keeps it, "
                              "Circle puts the old one back"))
        << screen(*design);
    // The first shows on the tile as soon as it is there.
    EXPECT_EQ(loaded(amber()), picks + "-0.png");
    EXPECT_EQ(contents(picks + "-0.png"), png("small 0"));
    // SteamGridDB was asked with the player's key; the pictures' own
    // server was not given it.
    for (const StandInConsole::Request &asked : console_.requests())
    {
        const bool keyed =
            std::find(asked.headers.begin(), asked.headers.end(),
                      std::string("Authorization: Bearer ") + kKey) != asked.headers.end();
        if (asked.url.find("steamgriddb.com") != std::string::npos)
            EXPECT_TRUE(keyed) << asked.url;
        else
            EXPECT_FALSE(keyed) << asked.url;
    }

    // The ends refuse; Right shows the second.
    send(*design, nav(Direction::left));
    EXPECT_TRUE(played(Cue::error));
    send(*design, nav(Direction::right));
    EXPECT_TRUE(played(Cue::focus));
    EXPECT_TRUE(shows(*design, "Cover 2 of 2")) << screen(*design);
    EXPECT_EQ(loaded(amber()), picks + "-1.png");
    send(*design, nav(Direction::right));
    EXPECT_TRUE(played(Cue::error));

    // Kept: the whole cover, under the game's ID among the player's own
    // pictures, and the library is told its pictures changed.
    listen();
    context_.custom_art_changed = false;
    send(*design, press(Action::confirm));
    EXPECT_TRUE(heard(Cue::select));
    ASSERT_TRUE(wait_for(*design, "New picture for Amber Vault")) << screen(*design);
    EXPECT_TRUE(heard(Cue::saved));
    EXPECT_EQ(contents(dir_ + "/custom-art/" + amber() + ".png"), png("whole 1"));
    EXPECT_TRUE(context_.custom_art_changed);
}

// The search for box art that runs by itself finds the game's cover while others
// are tried on. It stood on the tile over the one being looked at, and Circle put
// back what had been there before both.
TEST_F(ConsolePictures, ACoverFoundMeanwhileIsWhatCirclePutsBack)
{
    thumbnails();
    covers(2);
    slow_ = std::string(hui::orion::ArtFetcher::kBase) +
            "/Nintendo%20-%20Game%20Boy%20Advance/Named_Boxarts/Amber%20Vault.png";
    serve();
    held_->store(true);
    auto design = show();
    Hold hold(held_);
    find_art(*design);
    ASSERT_TRUE(until(*design, [&]() { return shows(*design, "Cover 1 of 2"); }))
        << screen(*design);
    const std::string pick = dir_ + "/art/picks/" + amber() + "-0.png";
    EXPECT_EQ(loaded(amber()), pick);
    hold.release();
    const std::string found = dir_ + "/art/Nintendo - Game Boy Advance/Amber Vault.png";
    ASSERT_TRUE(until(*design, [&]() { return !read("art/tried.txt").empty(); }));
    wait_a_while(*design);
    EXPECT_EQ(contents(found), png("box art"));
    EXPECT_EQ(loaded(amber()), pick);
    EXPECT_TRUE(shows(*design, "Cover 1 of 2")) << screen(*design);
    // The app has put it on the tile by now, and another game joins the library.
    game("Amber Vault").icon = pick;
    ++library_.generation;
    send(*design, idle());
    send(*design, press(Action::back));
    EXPECT_EQ(loaded(amber()), found);

    // The library is read again while they are tried on: its drive is another
    // one, say. The tile goes on with them, and has that picture afterwards.
    find_art(*design);
    ASSERT_TRUE(until(*design, [&]() { return shows(*design, "Cover 1 of 2"); }))
        << screen(*design);
    send(*design, nav(Direction::right));
    context_.new_icons.clear();
    game("Amber Vault").icon = "/mnt/usb1/ORION/art/Amber Vault.png";
    ++library_.generation;
    send(*design, idle());
    EXPECT_EQ(loaded(amber()), dir_ + "/art/picks/" + amber() + "-1.png");
    send(*design, press(Action::back));
    EXPECT_EQ(loaded(amber()), "/mnt/usb1/ORION/art/Amber Vault.png");
    // Of no concern to it from then on.
    context_.new_icons.clear();
    ++library_.generation;
    send(*design, idle());
    EXPECT_EQ(loaded(amber()), "");
}

// Found before SteamGridDB has answered, it shows at once, and stays when there
// is nothing to try on.
TEST_F(ConsolePictures, ACoverFoundBeforeThereAreOthersShowsAtOnce)
{
    thumbnails();
    covers(0);
    slow_ = hui::orion::grid_covers_url(77);
    serve();
    hui::orion::LibraryPrefs prefs;
    prefs.auto_art = false; // it is to be found after the other question was asked
    auto design = show(prefs);
    Hold hold(held_);
    find_art(*design);
    choose(*design, "Download box art again");
    const std::string found = dir_ + "/art/Nintendo - Game Boy Advance/Amber Vault.png";
    ASSERT_TRUE(until(*design, [&]() { return loaded(amber()) == found; }))
        << ::testing::PrintToString(console_.trace());
    // The library is read again meanwhile: nothing is tried on yet.
    context_.new_icons.clear();
    ++library_.generation;
    send(*design, idle());
    EXPECT_EQ(loaded(amber()), "");
    context_.new_icons.push_back({amber(), found});
    hold.release();
    ASSERT_TRUE(wait_for(*design, "SteamGridDB has no covers for Amber Vault")) << screen(*design);
    EXPECT_EQ(loaded(amber()), found);
}

// The picture the player had chosen before goes when the new one is there.
// It went as Cross was pressed: a download that failed left the title with
// neither.
TEST_F(ConsolePictures, ACoverThatDoesNotComeLeavesTheOldOne)
{
    thumbnails();
    covers(2);
    pages_.erase(std::string(kCovers) + "0.png");
    serve();
    const std::string had = dir_ + "/custom-art/" + amber() + ".jpg";
    write(had, "the picture it had");
    game("Amber Vault").icon = had;
    auto design = show();
    find_art(*design);
    ASSERT_TRUE(until(*design, [&]()
                      { return shows(*design, "Cover 2 of 2") || shows(*design, "Cover 1 of 2"); }))
        << screen(*design);
    listen();
    send(*design, press(Action::confirm));
    ASSERT_TRUE(wait_for(*design, "Could not get box art")) << screen(*design);
    EXPECT_TRUE(heard(Cue::error));
    EXPECT_EQ(contents(had), "the picture it had");
    EXPECT_EQ(loaded(amber()), had);

    // The other one comes, and takes its place.
    send(*design, idle(), 6.0f);
    find_art(*design);
    ASSERT_TRUE(until(*design, [&]() { return shows(*design, "Cover 1 of 2"); }))
        << screen(*design);
    send(*design, nav(Direction::right));
    listen();
    send(*design, press(Action::confirm));
    ASSERT_TRUE(wait_for(*design, "New picture for Amber Vault")) << screen(*design);
    EXPECT_TRUE(heard(Cue::saved));
    EXPECT_EQ(contents(dir_ + "/custom-art/" + amber() + ".png"), png("whole 1"));
    EXPECT_FALSE(std::filesystem::exists(had));
}

// Circle puts the picture it had back, and nothing is kept.
TEST_F(ConsolePictures, CirclePutsTheOldPictureBack)
{
    thumbnails();
    covers(2);
    serve();
    const std::string was = dir_ + "/art/Nintendo - Game Boy Advance/Amber Vault.png";
    write(was, png("box art"));
    game("Amber Vault").icon = was;
    auto design = show();
    find_art(*design);
    ASSERT_TRUE(until(*design, [&]() { return shows(*design, "Cover 1 of 2"); }))
        << screen(*design);
    EXPECT_NE(loaded(amber()), was);
    // A test program's shortcut does not put it back for the player.
    context_.go_to = "library";
    send(*design, idle());
    EXPECT_TRUE(shows(*design, "Cover 1 of 2")) << screen(*design);
    EXPECT_NE(loaded(amber()), was);
    send(*design, press(Action::back));
    EXPECT_TRUE(played(Cue::back));
    EXPECT_EQ(loaded(amber()), was);
    send(*design, idle(), 2.5f);
    EXPECT_FALSE(std::filesystem::exists(dir_ + "/custom-art/" + amber() + ".png"));
    EXPECT_FALSE(shows(*design, "Cover 1 of 2")) << screen(*design);
}

// Without the player's key nothing is asked of SteamGridDB.
TEST_F(ConsolePictures, WithoutTheKeyNothingIsAsked)
{
    thumbnails();
    serve();
    auto design = show();
    find_art(*design);
    EXPECT_TRUE(heard(Cue::error));
    EXPECT_TRUE(says(*design, "Add your SteamGridDB key first: Settings, Box art"))
        << screen(*design);
    EXPECT_EQ(console_.asked("steamgriddb.com"), 0);
}

// The key typed on a phone, on ORION's own page, is used from then on; one
// taken away there is no longer.
TEST_F(ConsolePictures, AKeyTypedOnAPhoneIsUsedAtOnce)
{
    thumbnails();
    covers(1);
    ASSERT_TRUE(hui::orion::write_service_key(dir_, hui::orion::kSteamGridDb, "").empty());
    serve();
    hui::orion::LibraryPrefs prefs;
    prefs.auto_art = false; // no other download plays the same cue
    auto design = show(prefs);
    to_emulators(*design);
    listen();
    const std::string saved = post("/key", std::string("steamgriddb=") + kKey);
    EXPECT_NE(saved.find("ORION uses it from now on"), std::string::npos) << saved;
    EXPECT_EQ(saved.find(kKey), std::string::npos); // never written back into a page
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    EXPECT_TRUE(says(*design, "SteamGridDB key saved")) << screen(*design);
    send(*design, idle(), 5.5f);
    choose(*design, "Find other art…");
    ASSERT_TRUE(until(*design, [&]() { return shows(*design, "Cover 1 of 1"); }))
        << screen(*design);
    send(*design, press(Action::back));

    listen();
    const std::string removed = post("/key", "steamgriddb=");
    EXPECT_NE(removed.find("The key is removed"), std::string::npos) << removed;
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    EXPECT_TRUE(says(*design, "SteamGridDB key removed")) << screen(*design);
    send(*design, idle(), 5.5f);
    const int asked = console_.asked("steamgriddb.com");
    listen();
    choose(*design, "Find other art…");
    EXPECT_TRUE(heard(Cue::error));
    EXPECT_TRUE(says(*design, "Add your SteamGridDB key first: Settings, Box art"))
        << screen(*design);
    EXPECT_EQ(console_.asked("steamgriddb.com"), asked);
}

// A game SteamGridDB has no covers of says to try another name, and Find
// art by name does.
TEST_F(ConsolePictures, AGameWithNoCoversIsLookedForByAnotherName)
{
    thumbnails();
    covers(1);
    // It knows the game by a shorter name only.
    pages_[hui::orion::grid_search_url("Amber")] =
        pages_[hui::orion::grid_search_url("Amber Vault")];
    pages_[hui::orion::grid_search_url("Amber Vault")] = R"({"success": true, "data": []})";
    serve();
    auto design = show();
    find_art(*design);
    ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design);
    EXPECT_TRUE(says(*design, "SteamGridDB has no covers for Amber Vault: try Find art by name…"))
        << screen(*design);

    send(*design, idle(), 5.5f);
    choose(*design, "Find art by name…");
    EXPECT_TRUE(played(Cue::modal_open));
    erase(*design, 6); // " Vault"
    done(*design);
    ASSERT_TRUE(until(*design, [&]() { return shows(*design, "Cover 1 of 1"); }))
        << screen(*design);
    EXPECT_EQ(loaded(amber()), dir_ + "/art/picks/" + amber() + "-0.png");
}

// A cover that does not come whole says why, and the old picture stays.
TEST_F(ConsolePictures, ACoverThatDoesNotComeIsNotKept)
{
    thumbnails();
    covers(1);
    pages_.erase(std::string(kCovers) + "0.png");
    serve();
    auto design = show();
    find_art(*design);
    ASSERT_TRUE(until(*design, [&]() { return shows(*design, "Cover 1 of 1"); }))
        << screen(*design);
    listen();
    send(*design, press(Action::confirm));
    ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design);
    EXPECT_TRUE(says(*design, "Could not get box art: HTTP 404")) << screen(*design);
    EXPECT_FALSE(std::filesystem::exists(dir_ + "/custom-art/" + amber() + ".png"));
}

} // namespace
