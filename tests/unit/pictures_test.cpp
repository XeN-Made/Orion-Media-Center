// ORION Media Center - Tests: the titles' pictures kept as textures, and let go again.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/pictures.hpp"

#include "fake_textures.hpp"
#include "picture_files.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <unistd.h>

namespace hui
{
namespace
{

namespace fs = std::filesystem;
using library::Pictures;
using library::Title;
using testing::write_picture;
using testing::write_rubbish;

constexpr std::uint32_t kRed = 0xc02020;
constexpr std::uint32_t kGreen = 0x20c040;
constexpr std::uint32_t kBlue = 0x2040c0;
constexpr std::uint32_t kAmber = 0xffc45c;
constexpr std::uint32_t kWhite = 0xf0f0f0;
constexpr std::uint32_t kColours[] = {kRed, kGreen, kBlue, kAmber, kWhite};

// A library in a folder of its own, textures that are only counted, and the
// frames of an app: update() until something has come.
class PicturesFixture : public ::testing::Test
{
  protected:
    explicit PicturesFixture(bool threaded) : threaded_(threaded)
    {
    }

    void SetUp() override
    {
        static int made = 0;
        root_ = fs::path(::testing::TempDir()) /
                ("hui-pictures-" + std::to_string(::getpid()) + "-" + std::to_string(++made));
        fs::remove_all(root_);
        fs::create_directories(root_);
        library_.state_dir = root_.string();
        library_.scanned = true;
    }
    void TearDown() override
    {
        fs::remove_all(root_);
    }

    Pictures::Options options(int uploads = 3, std::size_t max_covers = library::kMaxCovers) const
    {
        Pictures::Options options;
        options.threaded = threaded_;
        options.uploads = uploads;
        options.max_covers = max_covers;
        return options;
    }

    std::string icon_file(const std::string &id) const
    {
        return (root_ / "icons" / (id + ".tga")).string();
    }
    // A title's record as a scan makes it: no texture yet.
    Title record(const std::string &id, bool game) const
    {
        Title title;
        title.id = id;
        title.name = id;
        if (game)
        {
            title.system = "Console";
            title.rom = (root_ / "roms" / (id + ".bin")).string();
        }
        title.icon = icon_file(id);
        return title;
    }
    // A title that is not a game for an emulator, and one that is; its icon
    // is a picture of one colour, 2 x 2 unless said.
    void app(const std::string &id, std::uint32_t colour, int width = 2, int height = 2)
    {
        write_picture(icon_file(id), width, height, colour);
        library_.titles.push_back(record(id, false));
    }
    void game(const std::string &id, std::uint32_t colour, int width = 2, int height = 2)
    {
        write_picture(icon_file(id), width, height, colour);
        library_.titles.push_back(record(id, true));
    }
    Title &title(const std::string &id)
    {
        for (Title &each : library_.titles)
        {
            if (each.id == id)
                return each;
        }
        ADD_FAILURE() << "no title " << id;
        static Title none;
        return none;
    }
    // The first colour of a title's icon as its texture has it; 0 for none.
    std::uint32_t colour(const std::string &id)
    {
        return textures_.made(title(id).texture).colour;
    }

    // Every texture the library shows.
    std::vector<std::uint32_t> held() const
    {
        std::vector<std::uint32_t> all;
        for (const Title &each : library_.titles)
        {
            for (const std::uint32_t texture :
                 {each.texture, each.sharp_texture, each.wide_texture, each.full_texture})
            {
                if (texture != 0)
                    all.push_back(texture);
            }
        }
        for (const library::CaseTemplate &shell : library_.cases)
        {
            if (shell.texture != 0)
                all.push_back(shell.texture);
        }
        if (library_.disc_texture != 0)
            all.push_back(library_.disc_texture);
        return all;
    }
    // How many games hold a cover.
    std::size_t covers() const
    {
        return static_cast<std::size_t>(
            std::count_if(library_.titles.begin(), library_.titles.end(),
                          [](const Title &each) { return each.is_rom() && each.texture != 0; }));
    }
    // What must hold after every update: a texture the library shows is
    // there, is shown by one thing only, and nothing was freed twice.
    void check() const
    {
        std::set<std::uint32_t> seen;
        for (const std::uint32_t texture : held())
        {
            EXPECT_TRUE(textures_.live(texture)) << "texture " << texture << " is shown, and gone";
            EXPECT_TRUE(seen.insert(texture).second) << "texture " << texture << " is shown twice";
        }
        EXPECT_EQ(textures_.bad_frees, 0);
    }

    // One frame.
    void frame(Pictures &pictures, const Pictures::Wishes &wishes)
    {
        pictures.update(wishes);
        check();
    }
    // Frames until done() holds; the covers newly wanted are handed over with
    // the first only, as an app hands them over. False when it never held.
    bool until(Pictures &pictures, Pictures::Wishes wishes, const std::function<bool()> &done)
    {
        for (int i = 0; i < (threaded_ ? 5000 : 400); ++i)
        {
            frame(pictures, wishes);
            wishes.icons.clear();
            if (done())
                return true;
            if (threaded_)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    }
    // Frames until nothing asked for is on its way and nothing let go waits
    // to be freed.
    bool settle(Pictures &pictures, const Pictures::Wishes &wishes)
    {
        return until(pictures, wishes, [&] { return pictures.idle() && pictures.leaving() == 0; });
    }
    // Settled, there is no texture that nothing shows.
    void expect_nothing_left_behind(Pictures &pictures, const Pictures::Wishes &wishes)
    {
        ASSERT_TRUE(settle(pictures, wishes));
        EXPECT_EQ(textures_.count(), held().size());
        EXPECT_EQ(textures_.created - textures_.freed, static_cast<int>(held().size()));
    }

    bool threaded_ = false;
    fs::path root_;
    library::Library library_;
    testing::FakeTextures textures_;
};

// With the decoder on a thread of its own, as on the console, and without, as
// in the PC preview: what comes of it is the same.
class PicturesTest : public PicturesFixture, public ::testing::WithParamInterface<bool>
{
  protected:
    PicturesTest() : PicturesFixture(GetParam())
    {
    }
};

// Decoded as it is asked for: each frame's outcome is known.
class PicturesInOrder : public PicturesFixture
{
  protected:
    PicturesInOrder() : PicturesFixture(false)
    {
    }
};

TEST_P(PicturesTest, TitlesThatJoinGetTheirIconsAndGamesWait)
{
    app("app-a", kRed);
    app("app-b", kGreen, 6, 4);
    game("game-a", kBlue);
    library_.titles.push_back(record("app-none", false));
    library_.titles.back().icon.clear();
    library_.titles.push_back(record("app-broken", false));
    write_rubbish(icon_file("app-broken"));
    Pictures pictures(library_, textures_, options());
    pictures.titles_joined();
    // Asked, not loaded: nothing is read on the frame that says so.
    EXPECT_EQ(textures_.created, 0);
    ASSERT_TRUE(settle(pictures, {}));
    EXPECT_EQ(colour("app-a"), kRed);
    EXPECT_EQ(title("app-a").icon_width, 2);
    EXPECT_EQ(title("app-a").icon_height, 2);
    EXPECT_TRUE(title("app-a").edge_known);
    EXPECT_EQ(title("app-a").edge_colour, kRed);
    EXPECT_EQ(colour("app-b"), kGreen);
    EXPECT_EQ(title("app-b").icon_width, 6);
    EXPECT_EQ(title("app-b").icon_height, 4);
    // A game's cover waits until it is in view; no icon and a broken one
    // leave their titles without.
    EXPECT_EQ(title("game-a").texture, 0u);
    EXPECT_EQ(title("app-none").texture, 0u);
    EXPECT_EQ(title("app-broken").texture, 0u);
    EXPECT_FALSE(title("app-broken").edge_known);
    EXPECT_EQ(textures_.created, 2);
    // Joining again loads nothing a second time.
    pictures.titles_joined();
    ASSERT_TRUE(settle(pictures, {}));
    EXPECT_EQ(textures_.created, 2);
    EXPECT_EQ(textures_.freed, 0);
}

TEST_P(PicturesTest, AGamesCoverComesWhenItIsInViewAndOnce)
{
    game("game-a", kBlue);
    game("game-b", kGreen);
    Pictures pictures(library_, textures_, options());
    Pictures::Wishes wishes;
    wishes.icons = {"game-a", "nobody"};
    ASSERT_TRUE(settle(pictures, wishes));
    EXPECT_EQ(colour("game-a"), kBlue);
    EXPECT_EQ(title("game-b").texture, 0u);
    const std::uint32_t first = title("game-a").texture;
    // Wanted again while it is shown, and twice in one frame: the same one.
    wishes.icons = {"game-a", "game-a"};
    ASSERT_TRUE(settle(pictures, wishes));
    EXPECT_EQ(title("game-a").texture, first);
    wishes.icons = {"game-b", "game-b", "game-a"};
    ASSERT_TRUE(settle(pictures, wishes));
    EXPECT_EQ(colour("game-b"), kGreen);
    EXPECT_EQ(textures_.created, 2);
    EXPECT_EQ(textures_.freed, 0);
}

TEST_F(PicturesInOrder, MakesAFewTexturesAFrameAndWhatCannotBeReadCostsNone)
{
    for (const char *id : {"a", "b", "c", "d", "e"})
        app(id, kRed);
    Pictures pictures(library_, textures_, options(2));
    pictures.titles_joined();
    frame(pictures, {});
    EXPECT_EQ(textures_.created, 2);
    frame(pictures, {});
    EXPECT_EQ(textures_.created, 4);
    frame(pictures, {});
    EXPECT_EQ(textures_.created, 5);
    // Three that are no pictures before two that are, one texture a frame:
    // the first good one comes with the first frame all the same.
    library::Library other;
    other.state_dir = root_.string();
    std::swap(library_, other);
    for (const char *id : {"x", "y", "z"})
    {
        library_.titles.push_back(record(id, false));
        write_rubbish(icon_file(id));
    }
    app("good", kGreen);
    app("better", kBlue);
    testing::FakeTextures counted;
    Pictures second(library_, counted, options(1));
    second.titles_joined();
    second.update({});
    EXPECT_EQ(counted.created, 1);
    EXPECT_EQ(counted.made(title("good").texture).colour, kGreen);
    second.update({});
    EXPECT_EQ(counted.made(title("better").texture).colour, kBlue);
}

// The cover that came into view comes first, then the picture the player
// chose just now, then the icons that only joined.
TEST_F(PicturesInOrder, WhatIsLookedAtComesBeforeWhatOnlyJoined)
{
    app("a", kRed);
    app("b", kGreen);
    app("c", kBlue);
    game("g", kAmber);
    Pictures pictures(library_, textures_, options(1));
    pictures.titles_joined();
    pictures.icons_changed({"c"});
    Pictures::Wishes wishes;
    wishes.icons = {"g"};
    const auto shown = [&]
    {
        std::string ids;
        for (const Title &each : library_.titles)
            ids += each.texture != 0 ? each.id : "";
        return ids;
    };
    frame(pictures, wishes);
    EXPECT_EQ(shown(), "g");
    frame(pictures, {});
    EXPECT_EQ(shown(), "cg");
    frame(pictures, {});
    EXPECT_EQ(shown(), "acg");
    frame(pictures, {});
    EXPECT_EQ(shown(), "abcg");
    EXPECT_EQ(textures_.created, 4);
}

// Hundreds that cannot be read are not all looked at in one frame.
TEST_F(PicturesInOrder, TakesOnlySoManyDecodedPicturesAFrame)
{
    for (int i = 0; i < 100; ++i)
    {
        library_.titles.push_back(record("broken-" + std::to_string(i), false));
        write_rubbish(icon_file(library_.titles.back().id));
    }
    app("good", kGreen);
    Pictures pictures(library_, textures_, options(1));
    pictures.titles_joined();
    frame(pictures, {});
    EXPECT_EQ(title("good").texture, 0u);
    EXPECT_FALSE(pictures.idle());
    ASSERT_TRUE(settle(pictures, {}));
    EXPECT_EQ(colour("good"), kGreen);
    EXPECT_EQ(textures_.created, 1);
}

TEST_P(PicturesTest, AnotherPictureForATitleReplacesTheOldOneAFrameLater)
{
    app("a", kRed);
    game("g", kGreen);
    const std::string custom = write_picture(root_ / "custom" / "a.tga", 3, 2, kBlue);
    const std::vector<std::string> large = {"a", "g"};
    Pictures pictures(library_, textures_, options());
    pictures.titles_joined();
    Pictures::Wishes wishes;
    wishes.icons = {"g"};
    wishes.sharp = large;
    ASSERT_TRUE(settle(pictures, wishes));
    wishes.icons.clear();
    ASSERT_EQ(colour("a"), kRed);
    const std::uint32_t old = title("a").texture;
    const std::uint32_t old_sharp = title("a").sharp_texture;
    const std::uint32_t other = title("g").texture;
    const std::uint32_t other_sharp = title("g").sharp_texture;
    ASSERT_NE(old_sharp, 0u);
    ASSERT_NE(other_sharp, 0u);

    title("a").icon = custom; // as library::apply_custom_art leaves it
    pictures.icons_changed({"a"});
    // Off the title at once, but there still: a design that copied the
    // texture's name into a card draws this frame with it, and learns of the
    // change on its next update.
    EXPECT_EQ(title("a").texture, 0u);
    EXPECT_EQ(title("a").sharp_texture, 0u);
    EXPECT_TRUE(textures_.live(old));
    EXPECT_TRUE(textures_.live(old_sharp));
    frame(pictures, wishes);
    EXPECT_TRUE(textures_.live(old));
    EXPECT_TRUE(textures_.live(old_sharp));
    frame(pictures, wishes);
    EXPECT_FALSE(textures_.live(old));
    EXPECT_FALSE(textures_.live(old_sharp));

    ASSERT_TRUE(settle(pictures, wishes));
    EXPECT_EQ(colour("a"), kBlue);
    EXPECT_EQ(title("a").icon_width, 3);
    EXPECT_EQ(textures_.made(title("a").sharp_texture).colour, kBlue);
    // The other title's are the ones it had.
    EXPECT_EQ(title("g").texture, other);
    EXPECT_EQ(title("g").sharp_texture, other_sharp);
    expect_nothing_left_behind(pictures, wishes);
}

TEST_P(PicturesTest, ADownloadedPictureReplacesOneShownAndAGamesFirstWaits)
{
    game("shown", kGreen);
    library_.titles.push_back(record("unseen", true));
    library_.titles.back().icon.clear();
    library_.titles.push_back(record("app", false));
    library_.titles.back().icon.clear();
    const std::string sharper = write_picture(root_ / "art" / "shown.tga", 4, 4, kWhite);
    const std::string first = write_picture(root_ / "art" / "unseen.tga", 2, 2, kAmber);
    const std::string icon = write_picture(root_ / "art" / "app.tga", 2, 2, kRed);
    Pictures pictures(library_, textures_, options());
    pictures.titles_joined();
    Pictures::Wishes wishes;
    wishes.icons = {"shown", "unseen"};
    ASSERT_TRUE(settle(pictures, wishes));
    ASSERT_EQ(colour("shown"), kGreen);
    ASSERT_EQ(title("unseen").texture, 0u);

    pictures.icons_downloaded(
        {{"shown", sharper}, {"unseen", first}, {"app", icon}, {"nobody", icon}});
    EXPECT_EQ(title("shown").icon, sharper);
    EXPECT_EQ(title("unseen").icon, first);
    EXPECT_EQ(title("app").icon, icon);
    ASSERT_TRUE(settle(pictures, {}));
    // The one shown is replaced unasked, a title that is no game gets its
    // icon unasked; a game's first cover waits until it is in view.
    EXPECT_EQ(colour("shown"), kWhite);
    EXPECT_EQ(title("shown").icon_width, 4);
    EXPECT_EQ(colour("app"), kRed);
    EXPECT_EQ(title("unseen").texture, 0u);
    wishes.icons = {"unseen"};
    ASSERT_TRUE(settle(pictures, wishes));
    EXPECT_EQ(colour("unseen"), kAmber);
    expect_nothing_left_behind(pictures, {});
}

TEST_P(PicturesTest, APictureThatCouldNotBeReadIsTriedAgainOnceItsTitleNamesAnother)
{
    for (const char *id : {"chosen", "downloaded"})
    {
        library_.titles.push_back(record(id, false));
        write_rubbish(icon_file(id));
    }
    const std::string good = write_picture(root_ / "art" / "good.tga", 2, 2, kGreen);
    const std::vector<std::string> large = {"chosen", "downloaded"};
    Pictures pictures(library_, textures_, options());
    pictures.titles_joined();
    Pictures::Wishes wishes;
    wishes.sharp = large;
    ASSERT_TRUE(settle(pictures, wishes));
    for (const char *id : {"chosen", "downloaded"})
    {
        EXPECT_EQ(title(id).texture, 0u) << id;
        EXPECT_EQ(title(id).sharp_width, -1) << id;
    }
    title("chosen").icon = good; // as library::apply_custom_art leaves it
    pictures.icons_changed({"chosen"});
    pictures.icons_downloaded({{"downloaded", good}});
    ASSERT_TRUE(settle(pictures, wishes));
    for (const char *id : {"chosen", "downloaded"})
    {
        EXPECT_EQ(colour(id), kGreen) << id;
        EXPECT_EQ(textures_.made(title(id).sharp_texture).colour, kGreen) << id;
    }
    expect_nothing_left_behind(pictures, wishes);
}

// With one texture a frame a decoded picture waits a frame or more to be
// taken, and what its title shows may be another file by then.
TEST_F(PicturesInOrder, ACopyDecodedForAnOlderFileIsDropped)
{
    app("a", kRed);
    title("a").full_cover = write_picture(root_ / "full" / "a.tga", 16, 8, kWhite);
    const std::vector<std::string> shown = {"a"};
    Pictures pictures(library_, textures_, options(1));
    pictures.titles_joined();
    Pictures::Wishes wishes;
    wishes.sharp = shown;
    wishes.full = shown;
    frame(pictures, wishes); // the icon is made; the sharp copy and the full cover wait
    ASSERT_EQ(colour("a"), kRed);
    ASSERT_EQ(title("a").sharp_texture, 0u);
    ASSERT_EQ(title("a").full_texture, 0u);
    title("a").icon = write_picture(root_ / "custom" / "a.tga", 2, 2, kBlue);
    pictures.icons_changed({"a"});
    title("a").full_cover = write_picture(root_ / "scans" / "a.tga", 12, 6, kAmber);
    pictures.full_covers_changed({"a"});
    ASSERT_TRUE(settle(pictures, wishes));
    EXPECT_EQ(colour("a"), kBlue);
    EXPECT_EQ(textures_.made(title("a").sharp_texture).colour, kBlue);
    EXPECT_EQ(textures_.made(title("a").full_texture).colour, kAmber);
    EXPECT_EQ(textures_.made_of(kRed), 1); // the first icon, and no copy of it
    EXPECT_EQ(textures_.made_of(kWhite), 0);
    expect_nothing_left_behind(pictures, wishes);
}

// Nor is a texture made of a copy that nothing shows any more.
TEST_F(PicturesInOrder, ACopyNothingShowsAnyMoreIsNotMade)
{
    app("a", kRed);
    title("a").full_cover = write_picture(root_ / "full" / "a.tga", 16, 8, kWhite);
    write_picture(root_ / "wide" / "a.tga", 8, 4, kBlue);
    const std::vector<std::string> shown = {"a"};
    Pictures pictures(library_, textures_, options(1));
    pictures.titles_joined();
    Pictures::Wishes wishes;
    wishes.sharp = shown;
    wishes.wide = shown;
    wishes.full = shown;
    frame(pictures, wishes); // the icon is made; the three copies wait
    ASSERT_EQ(textures_.created, 1);
    ASSERT_FALSE(pictures.idle());
    ASSERT_TRUE(settle(pictures, {}));
    EXPECT_EQ(textures_.created, 1);
    EXPECT_EQ(title("a").sharp_texture, 0u);
    EXPECT_EQ(title("a").wide_texture, 0u);
    EXPECT_EQ(title("a").full_texture, 0u);
    // Shown again, they come.
    ASSERT_TRUE(settle(pictures, wishes));
    EXPECT_EQ(textures_.made(title("a").sharp_texture).colour, kRed);
    EXPECT_EQ(textures_.made(title("a").wide_texture).colour, kBlue);
    EXPECT_EQ(textures_.made(title("a").full_texture).colour, kWhite);
}

TEST_F(PicturesInOrder, ADiscDecodedForAnotherGameIsDropped)
{
    app("a", kRed);
    const std::string one = write_picture(root_ / "discs" / "one.tga", 4, 4, kBlue);
    const std::string two = write_picture(root_ / "discs" / "two.tga", 6, 6, kGreen);
    Pictures pictures(library_, textures_, options(1));
    pictures.titles_joined();
    Pictures::Wishes wishes;
    wishes.disc = one;
    frame(pictures, wishes); // the icon is made; the disc waits
    ASSERT_EQ(library_.disc_texture, 0u);
    wishes.disc = two;
    frame(pictures, wishes);
    EXPECT_EQ(textures_.made(library_.disc_texture).colour, kGreen);
    ASSERT_TRUE(settle(pictures, wishes));
    EXPECT_EQ(textures_.made(library_.disc_texture).colour, kGreen);
    EXPECT_EQ(textures_.made_of(kBlue), 0);
}

// A cover decoded for the file a title showed before is not put on it.
TEST_F(PicturesInOrder, ACoverDecodedForAnOlderFileIsDropped)
{
    game("a", kRed);
    game("b", kGreen);
    const std::string newer = write_picture(root_ / "art" / "b.tga", 2, 2, kBlue);
    Pictures pictures(library_, textures_, options(1)); // b's waits decoded, a's goes first
    Pictures::Wishes wishes;
    wishes.icons = {"a", "b"};
    frame(pictures, wishes);
    ASSERT_NE(title("a").texture, 0u);
    ASSERT_EQ(title("b").texture, 0u);
    pictures.icons_downloaded({{"b", newer}});
    wishes.icons = {"b"}; // in view still
    frame(pictures, wishes);
    EXPECT_EQ(title("b").texture, 0u); // the green one came out, and went
    wishes.icons.clear();
    ASSERT_TRUE(settle(pictures, wishes));
    EXPECT_EQ(colour("b"), kBlue);
    EXPECT_EQ(textures_.made_of(kGreen), 0);
    EXPECT_EQ(textures_.created, 2);
}

TEST_P(PicturesTest, ASharpCopyIsKeptForWhatIsShownLargeAndNoLonger)
{
    app("a", kRed, 600, 4); // wider than an icon is kept: its sharp copy is the sharper
    game("g", kGreen);
    library_.titles.push_back(record("broken", false));
    write_rubbish(icon_file("broken"));
    library_.titles.push_back(record("none", false));
    library_.titles.back().icon.clear();
    const std::vector<std::string> large = {"a", "g", "broken", "none", "nobody"};
    Pictures pictures(library_, textures_, options());
    pictures.titles_joined();
    Pictures::Wishes wishes;
    wishes.sharp = large;
    ASSERT_TRUE(settle(pictures, wishes));
    EXPECT_EQ(title("a").icon_width, 200);
    EXPECT_EQ(title("a").sharp_width, 600);
    EXPECT_EQ(title("a").sharp_height, 4);
    EXPECT_EQ(textures_.made(title("a").sharp_texture).width, 600);
    // A game shown large needs no small cover first.
    EXPECT_EQ(textures_.made(title("g").sharp_texture).colour, kGreen);
    EXPECT_EQ(title("g").texture, 0u);
    EXPECT_EQ(title("broken").sharp_texture, 0u);
    EXPECT_EQ(title("broken").sharp_width, -1);
    EXPECT_EQ(title("none").sharp_texture, 0u);
    const int made = textures_.created;
    const std::uint32_t kept = title("g").sharp_texture;
    const std::uint32_t gone = title("a").sharp_texture;

    // The one that could not be read is not tried again while it is shown,
    // even once its file is a picture.
    write_picture(icon_file("broken"), 2, 2, kAmber);
    for (int i = 0; i < 5; ++i)
        frame(pictures, wishes);
    ASSERT_TRUE(settle(pictures, wishes));
    EXPECT_EQ(title("broken").sharp_texture, 0u);
    EXPECT_EQ(textures_.created, made);

    // Only the game is shown large now.
    const std::vector<std::string> one = {"g"};
    wishes.sharp = one;
    frame(pictures, wishes);
    EXPECT_EQ(title("a").sharp_texture, 0u);
    EXPECT_EQ(title("a").sharp_width, 0);
    EXPECT_EQ(title("broken").sharp_width, 0);
    EXPECT_EQ(title("g").sharp_texture, kept);
    EXPECT_TRUE(textures_.live(gone));
    frame(pictures, wishes);
    frame(pictures, wishes);
    EXPECT_FALSE(textures_.live(gone));
    EXPECT_NE(title("a").texture, 0u); // its icon stays
    // Shown large again, the one that was broken is tried again.
    wishes.sharp = large;
    ASSERT_TRUE(settle(pictures, wishes));
    EXPECT_EQ(textures_.made(title("broken").sharp_texture).colour, kAmber);
    EXPECT_EQ(textures_.made(title("a").sharp_texture).width, 600);
    wishes.sharp = {};
    expect_nothing_left_behind(pictures, wishes);
    EXPECT_EQ(title("g").sharp_texture, 0u);
}

TEST_P(PicturesTest, AWideCopyComesOnceItsFileIsMade)
{
    app("a", kRed);
    app("b", kGreen);
    const std::vector<std::string> tab = {"a"};
    Pictures pictures(library_, textures_, options());
    pictures.titles_joined();
    Pictures::Wishes wishes;
    wishes.wide = tab;
    ASSERT_TRUE(until(pictures, wishes, [&] { return title("a").texture != 0; }));
    for (int i = 0; i < 6; ++i)
        frame(pictures, wishes);
    // Not made yet: no texture, and it is asked for again.
    EXPECT_EQ(title("a").wide_texture, 0u);
    EXPECT_EQ(title("a").wide_width, 0);
    write_picture(root_ / "wide" / "a.tga", 8, 4, kBlue);
    write_picture(root_ / "wide" / "b.tga", 8, 4, kAmber);
    ASSERT_TRUE(until(pictures, wishes, [&] { return title("a").wide_texture != 0; }));
    EXPECT_EQ(textures_.made(title("a").wide_texture).colour, kBlue);
    EXPECT_EQ(title("a").wide_width, 8);
    EXPECT_EQ(title("a").wide_height, 4);
    EXPECT_EQ(title("b").wide_texture, 0u); // not on the tab
    const std::uint32_t wide = title("a").wide_texture;
    ASSERT_TRUE(settle(pictures, wishes));
    EXPECT_EQ(title("a").wide_texture, wide); // loaded once

    // Another tab: let go, a frame later freed.
    wishes.wide = {};
    frame(pictures, wishes);
    EXPECT_EQ(title("a").wide_texture, 0u);
    EXPECT_EQ(title("a").wide_width, 0);
    EXPECT_TRUE(textures_.live(wide));
    expect_nothing_left_behind(pictures, wishes);
    EXPECT_FALSE(textures_.live(wide));
    EXPECT_EQ(colour("a"), kRed);
}

TEST_P(PicturesTest, FullCoversFollowTheCasesShownAndTheirFiles)
{
    app("a", kRed);
    app("b", kGreen);
    app("c", kBlue);
    title("a").full_cover = write_picture(root_ / "full" / "a.tga", 16, 8, kWhite);
    title("c").full_cover = write_rubbish(root_ / "full" / "c.tga");
    const std::vector<std::string> shelf = {"a", "b", "c"};
    Pictures pictures(library_, textures_, options());
    pictures.titles_joined();
    Pictures::Wishes wishes;
    wishes.full = shelf;
    ASSERT_TRUE(settle(pictures, wishes));
    EXPECT_EQ(textures_.made(title("a").full_texture).colour, kWhite);
    EXPECT_EQ(title("a").full_width, 16);
    EXPECT_EQ(title("a").full_height, 8);
    EXPECT_EQ(title("b").full_texture, 0u);
    EXPECT_EQ(title("b").full_width, 0);
    EXPECT_EQ(title("c").full_texture, 0u);
    EXPECT_EQ(title("c").full_width, -1); // could not be read: not tried again

    // The player's own scan takes its place (library::attach_full_covers
    // says whose changed), and the one that could not be read is a picture now.
    const std::uint32_t old = title("a").full_texture;
    title("a").full_cover = write_picture(root_ / "scans" / "a.tga", 12, 6, kAmber);
    write_picture(root_ / "full" / "c.tga", 10, 4, kRed);
    pictures.full_covers_changed({"a", "c", "nobody"});
    EXPECT_EQ(title("a").full_texture, 0u);
    EXPECT_EQ(title("c").full_width, 0);
    EXPECT_TRUE(textures_.live(old));
    ASSERT_TRUE(settle(pictures, wishes));
    EXPECT_FALSE(textures_.live(old));
    EXPECT_EQ(textures_.made(title("a").full_texture).colour, kAmber);
    EXPECT_EQ(title("a").full_width, 12);
    EXPECT_EQ(textures_.made(title("c").full_texture).colour, kRed);

    // One that was downloaded goes to the title that has none, and to no other.
    const std::string downloaded = write_picture(root_ / "art" / "full.tga", 10, 5, kBlue);
    const std::string before = title("a").full_cover;
    const std::uint32_t kept = title("a").full_texture;
    pictures.full_covers_downloaded({{"b", downloaded}, {"a", downloaded}});
    ASSERT_TRUE(settle(pictures, wishes));
    EXPECT_EQ(title("b").full_cover, downloaded);
    EXPECT_EQ(textures_.made(title("b").full_texture).colour, kBlue);
    EXPECT_EQ(title("a").full_cover, before);
    EXPECT_EQ(title("a").full_texture, kept);

    // No case on screen: all let go; the files stay known.
    wishes.full = {};
    expect_nothing_left_behind(pictures, wishes);
    for (const char *id : {"a", "b", "c"})
    {
        EXPECT_EQ(title(id).full_texture, 0u);
        EXPECT_EQ(title(id).full_width, 0);
        EXPECT_FALSE(title(id).full_cover.empty());
        EXPECT_NE(title(id).texture, 0u);
    }
}

TEST_P(PicturesTest, KeepsTheDiscOfTheGameBeingStartedAndOnlyThat)
{
    const std::string one = write_picture(root_ / "discs" / "one.tga", 4, 4, kBlue);
    const std::string two = write_picture(root_ / "discs" / "two.tga", 6, 6, kGreen);
    const std::string broken = write_rubbish(root_ / "discs" / "broken.tga");
    const std::string missing = (root_ / "discs" / "missing.tga").string();
    Pictures pictures(library_, textures_, options());
    Pictures::Wishes wishes;
    wishes.disc = one;
    ASSERT_TRUE(until(pictures, wishes, [&] { return library_.disc_texture != 0; }));
    EXPECT_EQ(library_.disc_file, one);
    EXPECT_EQ(textures_.made(library_.disc_texture).colour, kBlue);
    const std::uint32_t first = library_.disc_texture;
    ASSERT_TRUE(settle(pictures, wishes));
    EXPECT_EQ(library_.disc_texture, first); // read once
    EXPECT_EQ(textures_.created, 1);

    // Another game's, and another before the first of them has come: the
    // one wanted last is the one shown.
    wishes.disc = two;
    frame(pictures, wishes);
    EXPECT_EQ(library_.disc_file, two);
    wishes.disc = one;
    frame(pictures, wishes);
    wishes.disc = two;
    ASSERT_TRUE(until(pictures, wishes, [&] { return library_.disc_texture != 0; }));
    ASSERT_TRUE(settle(pictures, wishes));
    EXPECT_EQ(textures_.made(library_.disc_texture).colour, kGreen);
    EXPECT_FALSE(textures_.live(first));

    // A file that is no picture, and one that is not there, leave none.
    for (const std::string &bad : {broken, missing})
    {
        wishes.disc = bad;
        ASSERT_TRUE(settle(pictures, wishes));
        EXPECT_EQ(library_.disc_file, bad);
        EXPECT_EQ(library_.disc_texture, 0u);
    }
    wishes.disc = one;
    ASSERT_TRUE(until(pictures, wishes, [&] { return library_.disc_texture != 0; }));
    wishes.disc = {};
    frame(pictures, wishes);
    EXPECT_TRUE(library_.disc_file.empty());
    EXPECT_EQ(library_.disc_texture, 0u);
    expect_nothing_left_behind(pictures, wishes);
    EXPECT_EQ(textures_.count(), 0u);
}

TEST_P(PicturesTest, AScanKeepsThePicturesOfTheGamesStillThere)
{
    app("app", kRed);
    game("stays", kGreen);
    game("goes", kBlue);
    const std::vector<std::string> large = {"stays", "goes"};
    Pictures pictures(library_, textures_, options());
    pictures.titles_joined();
    Pictures::Wishes wishes;
    wishes.icons = {"stays", "goes"};
    wishes.sharp = large;
    ASSERT_TRUE(settle(pictures, wishes));
    wishes.icons.clear();
    const std::uint32_t kept = title("stays").texture;
    const std::uint32_t kept_sharp = title("stays").sharp_texture;
    const std::uint32_t gone = title("goes").texture;
    const std::uint32_t gone_sharp = title("goes").sharp_texture;
    const std::uint32_t icon = title("app").texture;
    const std::uint64_t seen = title("stays").cover_seen;
    ASSERT_NE(kept, 0u);
    ASSERT_NE(gone_sharp, 0u);
    ASSERT_NE(seen, 0u);

    // The games are listed afresh, as the app does it: one is gone, one is new.
    std::vector<Title> were = library::take_rom_pictures(library_);
    library_.titles.erase(std::remove_if(library_.titles.begin(), library_.titles.end(),
                                         [](const Title &each) { return each.is_rom(); }),
                          library_.titles.end());
    library_.titles.push_back(record("new", true));
    write_picture(icon_file("new"), 2, 2, kAmber);
    library_.titles.push_back(record("stays", true));
    pictures.let_go(library::return_rom_pictures(library_, were));
    pictures.titles_joined();
    ++library_.generation;

    EXPECT_EQ(title("stays").texture, kept);
    EXPECT_EQ(title("stays").sharp_texture, kept_sharp);
    // And with it when it was last seen: which covers go first is not
    // forgotten with every scan.
    EXPECT_EQ(title("stays").cover_seen, seen);
    EXPECT_TRUE(textures_.live(gone)); // for the frame being drawn
    ASSERT_TRUE(settle(pictures, wishes));
    EXPECT_FALSE(textures_.live(gone));
    EXPECT_FALSE(textures_.live(gone_sharp));
    EXPECT_EQ(title("stays").texture, kept);
    EXPECT_EQ(title("stays").sharp_texture, kept_sharp);
    EXPECT_EQ(title("app").texture, icon);
    EXPECT_EQ(title("new").texture, 0u); // a game: when it is in view
    expect_nothing_left_behind(pictures, wishes);
}

TEST_F(PicturesInOrder, TexturesNoTitleHasAnyMoreAreFreedAFrameLater)
{
    const std::uint8_t pixel[4] = {1, 2, 3, 255};
    const std::uint32_t one = textures_.create_texture(1, 1, pixel);
    const std::uint32_t two = textures_.create_texture(1, 1, pixel);
    Pictures pictures(library_, textures_, options());
    pictures.let_go({one, 0, two});
    EXPECT_EQ(pictures.leaving(), 2u);
    pictures.update({});
    EXPECT_TRUE(textures_.live(one));
    EXPECT_TRUE(textures_.live(two));
    pictures.update({});
    EXPECT_FALSE(textures_.live(one));
    EXPECT_FALSE(textures_.live(two));
    EXPECT_EQ(pictures.leaving(), 0u);
    EXPECT_EQ(textures_.bad_frees, 0);
}

TEST_F(PicturesInOrder, KeepsNoMoreCoversThanItsLimitAndLetsTheLongestUnseenGo)
{
    for (int i = 0; i < 20; ++i)
        game("game-" + std::to_string(100 + i), kColours[i % 5]);
    Pictures pictures(library_, textures_, options(3, 8));
    // A screen of four covers, as a design shows it: wanted once, in view on
    // every frame.
    const auto show = [&](int first)
    {
        const std::vector<int> in_view = {first, first + 1, first + 2, first + 3};
        Pictures::Wishes wishes;
        wishes.in_view = in_view;
        for (const int index : in_view)
            wishes.icons.push_back(library_.titles[static_cast<std::size_t>(index)].id);
        return until(
            pictures, wishes,
            [&]
            {
                return pictures.idle() &&
                       std::all_of(
                           in_view.begin(), in_view.end(),
                           [&](int index) {
                               return library_.titles[static_cast<std::size_t>(index)].texture != 0;
                           });
            });
    };
    const auto has = [&](int index)
    { return library_.titles[static_cast<std::size_t>(index)].texture != 0; };
    ASSERT_TRUE(show(0));
    ASSERT_TRUE(show(4));
    EXPECT_EQ(covers(), 8u);
    EXPECT_EQ(library_.covers_let_go, 0);

    // Three of the third screen make eleven: down to seven, and the four
    // seen longest ago are the ones to go; then the fourth comes.
    ASSERT_TRUE(show(8));
    EXPECT_EQ(library_.covers_let_go, 1);
    EXPECT_EQ(covers(), 8u);
    for (int i = 0; i < 4; ++i)
        EXPECT_FALSE(has(i)) << i;
    for (int i = 4; i < 12; ++i)
        EXPECT_TRUE(has(i)) << i;
    // What the cover was like is remembered, so the shelf keeps its shape.
    EXPECT_EQ(library_.titles[0].icon_width, 2);
    EXPECT_TRUE(library_.titles[0].edge_known);
    EXPECT_EQ(library_.titles[0].edge_colour, kColours[0]);

    // Back on the first screen its covers are asked for again (a design does
    // when covers_let_go grows) and come back; the second screen's, now the
    // longest unseen, go.
    ASSERT_TRUE(show(0));
    EXPECT_EQ(library_.covers_let_go, 2);
    for (int i = 0; i < 4; ++i)
        EXPECT_TRUE(has(i)) << i;
    for (int i = 4; i < 8; ++i)
        EXPECT_FALSE(has(i)) << i;
    for (int i = 8; i < 12; ++i)
        EXPECT_TRUE(has(i)) << i;
    expect_nothing_left_behind(pictures, {});
    EXPECT_EQ(textures_.count(), 8u);
}

TEST_P(PicturesTest, ACoverInViewIsNeverLetGoHoweverSmallTheLimit)
{
    for (int i = 0; i < 9; ++i)
        game("game-" + std::to_string(i), kColours[i % 5]);
    app("app", kWhite);
    Pictures pictures(library_, textures_, options(3, 2));
    pictures.titles_joined();
    // Six in view with room for two: all six come, and stay. A place that
    // is no title's is passed over.
    const std::vector<int> six = {0, 1, 2, 3, 4, 5, -1, 1000};
    Pictures::Wishes wishes;
    wishes.in_view = six;
    for (int index = 0; index < 6; ++index)
        wishes.icons.push_back(library_.titles[static_cast<std::size_t>(index)].id);
    ASSERT_TRUE(settle(pictures, wishes));
    wishes.icons.clear();
    EXPECT_EQ(covers(), 6u);
    for (int i = 0; i < 12; ++i)
        frame(pictures, wishes);
    EXPECT_EQ(covers(), 6u);
    EXPECT_EQ(library_.covers_let_go, 0);
    // One made just now stays as well, before its design has said that it
    // is in view: let go at once, it would be asked for and made for ever.
    wishes.icons = {library_.titles[8].id};
    ASSERT_TRUE(settle(pictures, wishes));
    wishes.icons.clear();
    EXPECT_NE(library_.titles[8].texture, 0u);
    EXPECT_EQ(covers(), 7u);
    EXPECT_EQ(library_.covers_let_go, 0);
    // Two of them in view and another wanted: the five out of view go.
    const std::vector<int> three = {4, 5, 6};
    wishes.in_view = three;
    wishes.icons = {library_.titles[6].id};
    ASSERT_TRUE(settle(pictures, wishes));
    for (const int index : three)
        EXPECT_NE(library_.titles[static_cast<std::size_t>(index)].texture, 0u) << index;
    for (const int index : {0, 1, 2, 3, 8})
        EXPECT_EQ(library_.titles[static_cast<std::size_t>(index)].texture, 0u) << index;
    EXPECT_EQ(library_.covers_let_go, 1);
    // An icon of a title that is no game is not one of the covers counted.
    EXPECT_EQ(colour("app"), kWhite);
    expect_nothing_left_behind(pictures, wishes);
}

TEST_P(PicturesTest, WhenATextureCannotBeMadeNothingIsShownOrFreed)
{
    app("a", kRed);
    title("a").full_cover = write_picture(root_ / "full" / "a.tga", 16, 8, kWhite);
    write_picture(root_ / "wide" / "a.tga", 8, 4, kBlue);
    const std::string disc = write_picture(root_ / "discs" / "one.tga", 4, 4, kBlue);
    const std::vector<std::string> shown = {"a"};
    Pictures pictures(library_, textures_, options());
    textures_.refuse = true;
    pictures.titles_joined();
    Pictures::Wishes wishes;
    wishes.sharp = shown;
    wishes.wide = shown;
    wishes.full = shown;
    wishes.disc = disc;
    ASSERT_TRUE(settle(pictures, wishes));
    EXPECT_EQ(title("a").texture, 0u);
    EXPECT_EQ(title("a").sharp_width, -1);
    EXPECT_EQ(title("a").wide_width, -1);
    EXPECT_EQ(title("a").full_width, -1);
    EXPECT_EQ(library_.disc_texture, 0u);
    EXPECT_TRUE(held().empty());
    wishes = {};
    expect_nothing_left_behind(pictures, wishes);
    EXPECT_EQ(textures_.created, 0);
    EXPECT_EQ(textures_.freed, 0);
}

// Changes of every kind in any order: after each frame every texture shown
// is there, a cover in view stays, the games' covers keep to their limit, and
// in the end no texture is left that nothing shows.
TEST_P(PicturesTest, AfterAnyRunOfChangesNothingShownIsGoneAndNothingGoneIsKept)
{
    constexpr int kApps = 4;
    constexpr int kGames = 12;
    constexpr std::size_t kLimit = 6;
    std::mt19937 random(20261222);
    const auto below = [&](int count) { return static_cast<int>(random() % count); };
    // Which colour each file is: a texture must be of the file its title
    // names now, whatever it named before.
    std::map<std::string, std::uint32_t> colour_of;
    std::vector<std::string> files;
    for (int i = 0; i < 6; ++i)
    {
        files.push_back(write_picture(root_ / "other" / (std::to_string(i) + ".tga"), 2 + i, 2,
                                      kColours[i % 5]));
        colour_of[files.back()] = kColours[i % 5];
    }
    const std::string rubbish = write_rubbish(root_ / "other" / "rubbish.tga");
    std::vector<std::string> ids;
    for (int i = 0; i < kApps; ++i)
    {
        ids.push_back("app-" + std::to_string(i));
        app(ids.back(), kColours[i % 5]);
        colour_of[icon_file(ids.back())] = kColours[i % 5];
        colour_of[write_picture(root_ / "wide" / (ids.back() + ".tga"), 8, 4,
                                kColours[(i + 1) % 5])] = kColours[(i + 1) % 5];
    }
    std::vector<std::string> games;
    for (int i = 0; i < kGames; ++i)
    {
        games.push_back("game-" + std::to_string(i));
        ids.push_back(games.back());
        game(games.back(), kColours[i % 5]);
        colour_of[icon_file(games.back())] = kColours[i % 5];
    }
    const auto shows =
        [&](std::uint32_t texture, const std::string &file, const char *what, const Title &of)
    {
        if (texture != 0)
            EXPECT_EQ(textures_.made(texture).colour, colour_of[file])
                << of.id << " shows as its " << what << " a picture that is not " << file;
    };
    const auto each_shows_its_own = [&]
    {
        for (const Title &each : library_.titles)
        {
            shows(each.texture, each.icon, "icon", each);
            shows(each.sharp_texture, each.icon, "sharp copy", each);
            shows(each.full_texture, each.full_cover, "full cover", each);
            shows(each.wide_texture, (root_ / "wide" / (each.id + ".tga")).string(), "wide copy",
                  each);
        }
        if (library_.disc_texture != 0)
            EXPECT_EQ(textures_.made(library_.disc_texture).colour, colour_of[library_.disc_file]);
    };
    const auto some = [&](const std::vector<std::string> &from, int most)
    {
        std::vector<std::string> picked;
        for (int i = below(most + 1); i > 0; --i)
            picked.push_back(from[static_cast<std::size_t>(below(static_cast<int>(from.size())))]);
        return picked;
    };
    const std::vector<std::string> apps(ids.begin(), ids.begin() + kApps);

    Pictures pictures(library_, textures_, options(3, kLimit));
    pictures.titles_joined();
    std::vector<std::string> sharp;
    std::vector<std::string> wide;
    std::vector<std::string> full;
    std::vector<int> in_view;
    std::string disc;
    int absent = -1; // the game the last scan did not find
    for (int step = 0; step < 400; ++step)
    {
        const std::string &id = ids[static_cast<std::size_t>(below(static_cast<int>(ids.size())))];
        const std::string &file = files[static_cast<std::size_t>(below(6))];
        const bool there = std::any_of(library_.titles.begin(), library_.titles.end(),
                                       [&](const Title &each) { return each.id == id; });
        switch (below(12))
        {
        case 0: // the player chose a picture for a title
            if (there)
            {
                title(id).icon = file;
                pictures.icons_changed({id});
            }
            break;
        case 1: // a picture was downloaded
            pictures.icons_downloaded({{id, below(8) == 0 ? rubbish : file}});
            break;
        case 2: // a full cover was scanned, or taken away
            if (there)
            {
                title(id).full_cover = below(4) == 0 ? std::string() : file;
                pictures.full_covers_changed({id});
            }
            break;
        case 3: // a full cover was downloaded
            pictures.full_covers_downloaded({{id, below(8) == 0 ? rubbish : file}});
            break;
        case 4: // the games were scanned again: one is not found, the rest are new records
        {
            std::vector<Title> were = library::take_rom_pictures(library_);
            library_.titles.erase(std::remove_if(library_.titles.begin(), library_.titles.end(),
                                                 [](const Title &each) { return each.is_rom(); }),
                                  library_.titles.end());
            absent = below(kGames);
            for (int i = 0; i < kGames; ++i)
            {
                if (i != absent)
                    library_.titles.push_back(record(games[static_cast<std::size_t>(i)], true));
            }
            pictures.let_go(library::return_rom_pictures(library_, were));
            pictures.titles_joined();
            ++library_.generation;
            break;
        }
        case 5:
            sharp = some(ids, 4);
            break;
        case 6:
            wide = some(apps, 3);
            break;
        case 7:
            full = some(ids, 4);
            break;
        case 8:
            disc = below(3) == 0 ? std::string() : below(6) == 0 ? rubbish : file;
            break;
        default:
            break;
        }
        // Up to three games in view, by their places as they are now.
        in_view.clear();
        std::vector<std::pair<std::string, std::uint32_t>> seen;
        for (int i = below(4); i > 0; --i)
        {
            const int index = below(static_cast<int>(library_.titles.size()));
            const Title &each = library_.titles[static_cast<std::size_t>(index)];
            if (!each.is_rom())
                continue;
            in_view.push_back(index);
            seen.emplace_back(each.id, each.texture);
        }
        Pictures::Wishes wishes;
        wishes.icons = some(games, 3);
        wishes.in_view = in_view;
        wishes.sharp = sharp;
        wishes.wide = wide;
        wishes.full = full;
        wishes.disc = disc;
        frame(pictures, wishes);
        each_shows_its_own();
        for (const auto &[game_id, texture] : seen)
        {
            if (texture != 0)
                EXPECT_EQ(title(game_id).texture, texture) << "a cover in view was let go";
        }
        EXPECT_LE(covers(), kLimit);
        if (threaded_ && step % 8 == 0)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        if (::testing::Test::HasFailure())
            FAIL() << "at step " << step;
    }
    Pictures::Wishes wishes;
    wishes.sharp = sharp;
    wishes.wide = wide;
    wishes.full = full;
    wishes.disc = disc;
    expect_nothing_left_behind(pictures, wishes);
    each_shows_its_own();
    // Whatever happened to them, the titles that are no games show the icon
    // their file holds, unasked.
    std::size_t icons = 0;
    for (const std::string &id : apps)
    {
        EXPECT_EQ(title(id).texture != 0, title(id).icon != rubbish) << id;
        icons += title(id).texture != 0 ? 1 : 0;
    }
    wishes = {};
    expect_nothing_left_behind(pictures, wishes);
    EXPECT_EQ(textures_.count(), icons + covers());
}

INSTANTIATE_TEST_SUITE_P(Decoder, PicturesTest, ::testing::Bool(),
                         [](const ::testing::TestParamInfo<bool> &info)
                         { return info.param ? "OnItsThread" : "InTheCall"; });

// What a start loads before anything moves (library/icon.hpp).
class PictureLoaders : public PicturesFixture
{
  protected:
    PictureLoaders() : PicturesFixture(false)
    {
    }
    const library::CaseTemplate *shell(const std::string &key) const
    {
        for (const library::CaseTemplate &each : library_.cases)
        {
            if (each.key == key)
                return &each;
        }
        return nullptr;
    }
};

TEST_F(PictureLoaders, AStartLoadsTheIconsOfEverythingButGames)
{
    app("a", kRed);
    app("b", kGreen, 600, 300);
    game("g", kBlue);
    library_.titles.push_back(record("broken", false));
    write_rubbish(icon_file("broken"));
    EXPECT_EQ(library::load_icons(library_, textures_), 2);
    EXPECT_EQ(colour("a"), kRed);
    EXPECT_TRUE(title("a").edge_known);
    // Kept no larger than an icon is drawn.
    EXPECT_EQ(title("b").icon_width, 200);
    EXPECT_EQ(title("b").icon_height, 100);
    EXPECT_EQ(textures_.made(title("b").texture).width, 200);
    EXPECT_EQ(title("g").texture, 0u);
    EXPECT_EQ(title("broken").texture, 0u);
    // The ones loaded are not loaded again.
    EXPECT_EQ(library::load_icons(library_, textures_), 0);
    EXPECT_EQ(textures_.created, 2);
    check();
}

TEST_F(PictureLoaders, AStartsPicturesAreDecodedApartAndUploadedAFewAFrame)
{
    app("a", kRed);
    app("b", kGreen);
    game("g", kBlue);
    app("c", kAmber);
    library_.titles.push_back(record("broken", false));
    write_rubbish(icon_file("broken"));
    const fs::path cases = root_ / "cases";
    write_picture(cases / "ps5.png", 60, 90, kWhite);
    library::DecodedPictures decoded;
    library::decode_pictures(library_, {cases.string()}, &decoded);
    // A worker's part: nothing is a texture yet.
    EXPECT_EQ(textures_.created, 0);
    EXPECT_EQ(decoded.icons.size(), 3u);
    EXPECT_EQ(decoded.cases.size(), 1u);
    // Two a frame, the first found first; then the rest.
    EXPECT_EQ(library::upload_decoded(library_, &decoded, textures_, 2), 2u);
    EXPECT_EQ(colour("a"), kRed);
    EXPECT_EQ(colour("b"), kGreen);
    EXPECT_EQ(title("c").texture, 0u);
    EXPECT_TRUE(library_.cases.empty());
    // A title that got its icon meanwhile keeps the one it has.
    title("c").texture = textures_.create_texture(1, 1, nullptr);
    const std::uint32_t own = title("c").texture;
    EXPECT_EQ(library::upload_decoded(library_, &decoded, textures_, 2), 0u);
    EXPECT_EQ(title("c").texture, own);
    ASSERT_EQ(library_.cases.size(), 1u);
    EXPECT_EQ(library_.cases[0].key, "ps5");
    EXPECT_EQ(library_.cases[0].width, 60);
    EXPECT_EQ(title("g").texture, 0u);
    EXPECT_EQ(library::upload_decoded(library_, &decoded, textures_, 2), 0u);
    check();
    EXPECT_EQ(textures_.count(), held().size());
}

TEST_F(PictureLoaders, CasePicturesAreTakenFromTheirFoldersThePlayersOverOrionsOwn)
{
    const fs::path own = root_ / "own";
    const fs::path players = root_ / "players";
    write_picture(own / "ps5.png", 60, 90, kWhite);
    write_picture(own / "PS4.PNG", 60, 90, kBlue);
    write_picture(players / "ps5.png", 40, 60, kAmber);
    write_rubbish(players / "gba.png");
    write_picture(players / "notes.txt", 40, 60, kRed);
    fs::create_directories(players / "folder.png");
    EXPECT_EQ(library::load_case_templates(library_, {own.string(), players.string()}, textures_),
              2);
    ASSERT_NE(shell("ps5"), nullptr);
    ASSERT_NE(shell("ps4"), nullptr);
    // The player's picture of the same name took the place of ORION's own,
    // which is a printed sleeve; the player's may be of a whole case.
    EXPECT_EQ(shell("ps5")->width, 40);
    EXPECT_EQ(textures_.made(shell("ps5")->texture).colour, kAmber);
    EXPECT_FALSE(shell("ps5")->sleeve);
    EXPECT_TRUE(shell("ps4")->sleeve);
    EXPECT_TRUE(shell("ps4")->window_solid);
    EXPECT_EQ(textures_.created, 3);
    EXPECT_EQ(textures_.count(), 2u);
    check();
    // Loaded again, the ones from before are released.
    EXPECT_EQ(library::load_case_templates(library_, {players.string()}, textures_), 1);
    ASSERT_NE(shell("ps5"), nullptr);
    EXPECT_FALSE(shell("ps5")->sleeve);
    EXPECT_EQ(textures_.count(), 1u);
    check();
}

} // namespace
} // namespace hui
