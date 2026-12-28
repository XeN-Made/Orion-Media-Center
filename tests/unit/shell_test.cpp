// ORION Media Center - Tests: what the shell keeps for itself, and the backgrounds it reads.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/shell.hpp"
#include "concept_fixture.hpp"
#include "fake_textures.hpp"
#include "picture_files.hpp"
#include "stand_in_console.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include <unistd.h>

namespace
{

namespace fs = std::filesystem;
using hui::Action;

// What the designs below were last given, and the context they were made with.
hui::InputFrame last_input;
hui::app::Context *given = nullptr;

// A design that only listens.
class Listener : public hui::app::Concept
{
  public:
    const hui::app::ConceptInfo &info() const override
    {
        static constexpr hui::app::ConceptInfo kInfo{"listener",
                                                     "Listener",
                                                     "Listens",
                                                     "tests/unit/shell_test.cpp",
                                                     hui::audio::SoundSet::glass,
                                                     hui::gfx::Color{1.0f, 1.0f, 1.0f, 1.0f},
                                                     {}};
        return kInfo;
    }
    void update(const hui::InputFrame &input, float, hui::app::Feedback &) override
    {
        last_input = input;
    }
    void draw(hui::app::Frame &) const override
    {
    }
};

std::unique_ptr<hui::app::Concept> make_listener(hui::app::Context &context)
{
    given = &context;
    return std::make_unique<Listener>();
}

class ShellTest : public hui::testing::ConceptFixture
{
  protected:
    void SetUp() override
    {
        root_ = fs::path(::testing::TempDir()) / ("hui-shell-" + std::to_string(::getpid()));
        fs::remove_all(root_);
        fs::create_directories(root_);
    }
    void TearDown() override
    {
        given = nullptr;
        fs::remove_all(root_);
    }

    std::unique_ptr<hui::app::Shell> shell(std::size_t designs)
    {
        makers_.assign(designs, make_listener);
        return std::make_unique<hui::app::Shell>(fonts_, catalog_, library_, root_.string(), 0,
                                                 makers_);
    }
    // One frame of the app: the design's update, and then the frame's part of
    // the pictures it asked for.
    void frame(hui::app::Shell &shell)
    {
        textures_.uploads.next_frame();
        shell.update(idle(), 1.0f / 60.0f);
        shell.upload_backdrop(textures_);
        for (const std::uint32_t shown : {given->backdrop_texture, given->wallpaper_texture})
        {
            if (shown == 0)
                continue;
            EXPECT_TRUE(textures_.live(shown));
            EXPECT_EQ(textures_.made(shown).rows, textures_.made(shown).height) << "not all there";
        }
        EXPECT_EQ(textures_.bad_rows, 0);
        EXPECT_EQ(textures_.bad_frees, 0);
    }
    std::uint32_t colour(std::uint32_t texture) const
    {
        return textures_.made(texture).colour;
    }
    // One press, and whether the design heard it.
    bool hears(hui::app::Shell &shell, Action action)
    {
        shell.update(press(action), 1.0f / 60.0f);
        const bool pressed = last_input.is_pressed(action);
        shell.update(idle(), 1.0f / 60.0f);
        return pressed;
    }

    fs::path root_;
    std::vector<hui::app::ConceptFactory> makers_;
    hui::testing::FakeTextures textures_;
};

// The library removes the files of the update it came from as it is made, and
// its first frame decides what a new player sees: told the version later, it
// did neither.
TEST_F(ShellTest, ADesignIsMadeKnowingTheVersionAndTheSeason)
{
    static hui::app::AppFacts known;
    known = {};
    makers_ = {[](hui::app::Context &context)
               {
                   known = {context.version, context.christmas};
                   return make_listener(context);
               }};
    const hui::app::Shell one(fonts_, catalog_, library_, root_.string(), 0, makers_,
                              {"01.500.000", true});
    EXPECT_EQ(known.version, "01.500.000");
    EXPECT_TRUE(known.christmas);
    EXPECT_EQ(given->version, "01.500.000"); // and it stays so
}

TEST_F(ShellTest, AnAppOfOneDesignHasEveryButton)
{
    const auto one = shell(1);
    for (const Action action : {Action::touch, Action::page_prev, Action::page_next,
                                Action::confirm, Action::back, Action::menu})
        EXPECT_TRUE(hears(*one, action)) << static_cast<int>(action);
    // The touchpad opened nothing over it: it hears what comes after.
    EXPECT_TRUE(hears(*one, Action::touch));
    EXPECT_TRUE(hears(*one, Action::confirm));
    EXPECT_EQ(one->current(), 0u);
    EXPECT_FALSE(one->transitioning());
}

TEST_F(ShellTest, AGalleryKeepsItsSwitchAndItsPanel)
{
    const auto two = shell(2);
    EXPECT_TRUE(hears(*two, Action::confirm));
    EXPECT_FALSE(hears(*two, Action::page_next));
    EXPECT_EQ(two->current(), 1u);
    EXPECT_FALSE(hears(*two, Action::page_prev));
    EXPECT_EQ(two->current(), 0u);
    // The panel covers the design, which hears nothing until it is shut.
    EXPECT_FALSE(hears(*two, Action::touch));
    EXPECT_FALSE(hears(*two, Action::confirm));
    EXPECT_FALSE(hears(*two, Action::touch));
    EXPECT_TRUE(hears(*two, Action::confirm));
}

// A background is read as large as the design will show it, and again when
// that changes.
TEST_F(ShellTest, ReadsABackgroundAsLargeAsItIsShown)
{
    const auto one = shell(1);
    const std::string picture =
        hui::testing::write_picture(root_ / "pic0.tga", 1280, 720, 0x3366cc);
    const auto width = [&]()
    {
        one->update(idle(), 1.0f / 60.0f);
        return one->backdrop_read().width;
    };
    EXPECT_EQ(width(), 0);
    given->backdrop_path = picture;
    given->backdrop_size = 640;
    EXPECT_EQ(width(), 640);
    EXPECT_EQ(one->backdrop_read().height, 360);
    given->backdrop_size = 1280;
    EXPECT_EQ(width(), 1280);
    given->backdrop_size = 640;
    EXPECT_EQ(width(), 640);
}

constexpr std::uint32_t kRed = 0xc02020;
constexpr std::uint32_t kGreen = 0x20c040;
constexpr std::uint32_t kBlue = 0x2040c0;

// A background the size of the screen takes several frames to send. The one
// before stays until all of it is there, and goes a frame later.
TEST_F(ShellTest, ABackgroundGoesUpInPartsWhileTheLastOneStays)
{
    const auto one = shell(1);
    const std::string first = hui::testing::write_picture(root_ / "first.tga", 8, 8, kRed);
    const std::string second = hui::testing::write_picture(root_ / "second.tga", 16, 4, kBlue);
    textures_.uploads.limit(100); // three rows of the first, one of the second
    given->backdrop_size = 1280;
    given->backdrop_path = first;
    for (int i = 0; i < 2; ++i)
    {
        frame(*one);
        EXPECT_EQ(given->backdrop_texture, 0u);
        EXPECT_EQ(given->backdrop_shown, "");
    }
    frame(*one);
    const std::uint32_t shown = given->backdrop_texture;
    ASSERT_NE(shown, 0u);
    EXPECT_EQ(colour(shown), kRed);
    EXPECT_EQ(given->backdrop_shown, first);
    EXPECT_FLOAT_EQ(given->backdrop_aspect, 1.0f);
    const hui::library::PictureTones reds{kRed, kRed};
    EXPECT_EQ(given->backdrop_tones, reds);
    frame(*one);
    EXPECT_EQ(given->backdrop_texture, shown);
    EXPECT_EQ(textures_.created, 1);

    given->backdrop_path = second;
    for (int i = 0; i < 3; ++i)
    {
        frame(*one);
        EXPECT_EQ(given->backdrop_texture, shown);
        EXPECT_EQ(given->backdrop_shown, first);
        EXPECT_FLOAT_EQ(given->backdrop_aspect, 1.0f);
        EXPECT_EQ(given->backdrop_tones, reds);
    }
    frame(*one);
    EXPECT_EQ(colour(given->backdrop_texture), kBlue);
    EXPECT_EQ(given->backdrop_shown, second);
    EXPECT_FLOAT_EQ(given->backdrop_aspect, 4.0f);
    EXPECT_EQ(given->backdrop_tones, (hui::library::PictureTones{kBlue, kBlue}));
    EXPECT_TRUE(textures_.live(shown)); // the frame on screen may draw it still
    frame(*one);
    EXPECT_FALSE(textures_.live(shown));
    EXPECT_EQ(textures_.count(), 1u);
}

// One that cannot be read leaves nothing, and at once: the design shows the
// look's own sky then, and does not wait for it.
TEST_F(ShellTest, ABackgroundThatCannotBeReadLeavesNothing)
{
    const auto one = shell(1);
    const std::string picture = hui::testing::write_picture(root_ / "first.tga", 8, 8, kRed);
    const std::string rubbish = hui::testing::write_rubbish(root_ / "rubbish.tga");
    given->backdrop_size = 1280;
    given->backdrop_path = picture;
    frame(*one);
    EXPECT_NE(given->backdrop_texture, 0u);
    textures_.uploads.limit(100);
    given->backdrop_path = rubbish;
    frame(*one);
    EXPECT_EQ(given->backdrop_texture, 0u);
    EXPECT_EQ(given->backdrop_shown, rubbish);
    frame(*one);
    EXPECT_EQ(textures_.count(), 0u);
    // The same while another is half way up.
    given->backdrop_path = picture;
    frame(*one);
    EXPECT_EQ(textures_.count(), 1u);
    given->backdrop_path = rubbish;
    frame(*one);
    EXPECT_EQ(given->backdrop_shown, rubbish);
    for (int i = 0; i < 5; ++i)
        frame(*one);
    EXPECT_EQ(given->backdrop_texture, 0u);
    EXPECT_EQ(textures_.count(), 0u);
}

// The focus moves on before a background is whole: it is never shown.
TEST_F(ShellTest, ANewerBackgroundTakesThePlaceOfOneHalfWayUp)
{
    const auto one = shell(1);
    const std::string first = hui::testing::write_picture(root_ / "first.tga", 8, 8, kRed);
    const std::string second = hui::testing::write_picture(root_ / "second.tga", 8, 8, kBlue);
    textures_.uploads.limit(100);
    given->backdrop_size = 1280;
    given->backdrop_path = first;
    frame(*one);
    frame(*one);
    EXPECT_EQ(textures_.count(), 1u);
    given->backdrop_path = second;
    for (int i = 0; i < 2; ++i)
    {
        frame(*one);
        EXPECT_EQ(given->backdrop_texture, 0u);
    }
    frame(*one);
    EXPECT_EQ(colour(given->backdrop_texture), kBlue);
    EXPECT_EQ(given->backdrop_shown, second);
    frame(*one);
    EXPECT_EQ(textures_.count(), 1u);
}

// The player's own background and a game's share the room of a frame. The
// player's goes when it is taken away, half way up or whole, and comes back
// when it is chosen again.
TEST_F(ShellTest, ThePlayersBackgroundGoesWhenItIsTakenAway)
{
    const auto one = shell(1);
    const std::string own = hui::testing::write_picture(root_ / "own.tga", 8, 8, kGreen);
    textures_.uploads.limit(100);
    given->backdrop_size = 1280;
    given->backdrop_path = hui::testing::write_picture(root_ / "game.tga", 8, 8, kRed);
    given->wallpaper_path = own;
    std::size_t before = 0;
    for (int i = 0; i < 6; ++i)
    {
        frame(*one);
        EXPECT_LE(textures_.sent - before, 100u);
        before = textures_.sent;
    }
    EXPECT_EQ(colour(given->backdrop_texture), kRed);
    EXPECT_EQ(colour(given->wallpaper_texture), kGreen);

    given->wallpaper_path.clear();
    frame(*one);
    EXPECT_EQ(given->wallpaper_texture, 0u);
    EXPECT_NE(given->backdrop_texture, 0u);
    frame(*one);
    EXPECT_EQ(textures_.count(), 1u);
    given->wallpaper_path = own;
    frame(*one);
    EXPECT_EQ(textures_.count(), 2u);
    EXPECT_EQ(given->wallpaper_texture, 0u); // half way
    given->wallpaper_path.clear();
    frame(*one);
    frame(*one);
    EXPECT_EQ(textures_.count(), 1u);
    given->wallpaper_path = own;
    for (int i = 0; i < 3; ++i)
        frame(*one);
    EXPECT_EQ(colour(given->wallpaper_texture), kGreen);
}

// The start screen gives way to a design that is dressed: once the player's
// own background is whole, or there is none, or none that can be read. The
// first frame does for one that moves.
TEST_F(ShellTest, TheStartWaitsForThePlayersOwnBackground)
{
    const std::string own = hui::testing::write_picture(root_ / "own.tga", 8, 8, kGreen);
    const std::string moving = (root_ / "moving.gif").string();
    std::ofstream(moving, std::ios::binary)
        << hui::testing::moving_gif(8, 8, {kRed, kGreen, kBlue});
    const std::string rubbish = (root_ / "rubbish.png").string();
    std::ofstream(rubbish, std::ios::binary) << "no picture";
    textures_.uploads.limit(100); // of 256 bytes a picture: three frames

    const auto one = shell(1);
    frame(*one);
    EXPECT_TRUE(one->wallpaper_ready()); // there is none
    for (const std::string &path : {own, moving})
    {
        given->wallpaper_path = path;
        for (int i = 0; i < 2; ++i)
        {
            frame(*one);
            EXPECT_FALSE(one->wallpaper_ready());
        }
        frame(*one);
        EXPECT_TRUE(one->wallpaper_ready());
        EXPECT_EQ(colour(given->wallpaper_texture), path == own ? kGreen : kRed);
    }
    given->wallpaper_path = rubbish;
    frame(*one);
    EXPECT_TRUE(one->wallpaper_ready());
    EXPECT_EQ(given->wallpaper_texture, 0u);
    given->wallpaper_path.clear();
    frame(*one);
    EXPECT_TRUE(one->wallpaper_ready());
}

// A background that moves shows its first frame once that is whole; the rest
// come while it does, and then it goes round.
TEST_F(ShellTest, AMovingBackgroundGoesUpInPartsAndThenGoesRound)
{
    const auto one = shell(1);
    const std::vector<std::uint32_t> colours = {kRed, kGreen, kBlue};
    const std::string moving = (root_ / "moving.gif").string();
    std::ofstream(moving, std::ios::binary) << hui::testing::moving_gif(8, 8, colours);
    const std::string still = hui::testing::write_picture(root_ / "still.tga", 8, 8, 0xf0f0f0);
    // A row a frame: each of its pictures takes eight to come and stays for
    // six, so the first two wait for the one after them.
    textures_.uploads.limit(40);
    given->wallpaper_path = moving;
    for (int i = 0; i < 7; ++i)
    {
        frame(*one);
        EXPECT_EQ(given->wallpaper_texture, 0u);
    }
    frame(*one);
    EXPECT_EQ(colour(given->wallpaper_texture), kRed);
    EXPECT_EQ(given->wallpaper_tones, (hui::library::PictureTones{kRed, kRed}));
    std::vector<std::uint32_t> seen = {kRed};
    for (int i = 0; i < 80 || seen.back() != kBlue; ++i)
    {
        ASSERT_LT(i, 200);
        frame(*one);
        if (colour(given->wallpaper_texture) != seen.back())
            seen.push_back(colour(given->wallpaper_texture));
    }
    EXPECT_EQ(textures_.count(), 3u);
    EXPECT_EQ(textures_.created, 3);
    // What is written over it is there while it is dark and while it is light.
    const hui::library::PictureTones all{kBlue, kGreen};
    EXPECT_EQ(given->wallpaper_tones, all);
    ASSERT_GE(seen.size(), 9u);
    for (std::size_t i = 0; i < seen.size(); ++i)
        EXPECT_EQ(seen[i], colours[i % 3]) << i;

    // It goes on, from its last picture to its first, until the next
    // background is whole; then all of it goes.
    given->wallpaper_path = still;
    for (int i = 0; i < 7; ++i)
        frame(*one);
    EXPECT_EQ(colour(given->wallpaper_texture), kRed);
    EXPECT_EQ(textures_.count(), 4u);
    EXPECT_EQ(given->wallpaper_tones, all);
    frame(*one);
    EXPECT_EQ(colour(given->wallpaper_texture), 0xf0f0f0u);
    EXPECT_EQ(given->wallpaper_tones, (hui::library::PictureTones{0xf0f0f0, 0xf0f0f0}));
    frame(*one);
    EXPECT_EQ(textures_.count(), 1u);

    // Taken away while it goes round, or while its second is half way up.
    for (const int frames : {60, 12})
    {
        given->wallpaper_path = moving;
        for (int i = 0; i < frames; ++i)
            frame(*one);
        EXPECT_GT(textures_.count(), 1u);
        given->wallpaper_path.clear();
        frame(*one);
        EXPECT_EQ(given->wallpaper_texture, 0u);
        frame(*one);
        EXPECT_EQ(textures_.count(), 0u);
    }
}

// On a console a moving background is read as it goes up, and stops being
// read once another choice is made. Chosen again at once, it comes whole.
TEST_F(ShellTest, AMovingBackgroundStoppedHalfWayComesWholeWhenChosenAgain)
{
    const hui::testing::StandInConsole console;
    // More than the megabytes that may wait to go up: with nobody taking
    // them, the reader waits half way.
    std::vector<std::uint32_t> colours;
    for (std::uint32_t i = 1; i <= 12; ++i)
        colours.push_back(i * 0x100804);
    const std::string moving = (root_ / "moving.gif").string();
    std::ofstream(moving, std::ios::binary) << hui::testing::moving_gif(512, 512, colours);
    const auto one = shell(1);
    given->wallpaper_path = moving;
    one->update(idle(), 1.0f / 60.0f);
    given->wallpaper_path.clear();
    one->update(idle(), 1.0f / 60.0f); // the reader is told to stop
    given->wallpaper_path = moving;
    for (int i = 0; i < 5000 && textures_.count() < colours.size(); ++i)
    {
        frame(*one);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_EQ(textures_.count(), colours.size());
    // And it goes round all of them, once the reader has said that was the last.
    std::vector<std::uint32_t> seen;
    for (int i = 0; i < 5000 && seen.size() < colours.size(); ++i)
    {
        frame(*one);
        const std::uint32_t now = colour(given->wallpaper_texture);
        if (std::find(seen.begin(), seen.end(), now) == seen.end())
            seen.push_back(now);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_EQ(seen.size(), colours.size());
}

} // namespace
