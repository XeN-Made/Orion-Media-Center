// ORION Media Center - Tests: ORION closes only for a launch helper that runs, on a console.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The ELF loader takes a program and says nothing of what became of it. On a
// firmware the helper's start-up code did not know it ended before its first
// line, and ORION had closed for it: no game started, and nothing said why.

#include "console_scenes.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace
{

using hui::Action;
using hui::Direction;
using hui::audio::Cue;

constexpr const char *kFirstName = "Ciel Ouvert"; // All opens on it

class ConsoleHelper : public hui::testing::ConsoleScenes
{
  protected:
    static hui::orion::LibraryPrefs plain()
    {
        hui::orion::LibraryPrefs prefs;
        prefs.launch_animation = false;
        return prefs;
    }
    // The loader takes the helper, and nothing is seen of that.
    void never_runs()
    {
        console_.set_helper_log("");
    }
    // Its start-up code writes this instead of starting it (payload/start).
    void does_not_know(const std::string &firmware)
    {
        console_.set_helper_log("");
        console_.set_loader(
            [this, firmware](const std::string &program, int)
            {
                if (program.find("orion-launcher") != std::string::npos)
                    say_unknown(firmware);
                return 0;
            });
    }
    void say_unknown(const std::string &firmware) const
    {
        std::ofstream(dir_ + "/launch-helper.txt", std::ios::app)
            << "0  start   firmware " << firmware
            << " is not known to this program: it did not run\n";
    }
    bool asked() const
    {
        return std::filesystem::exists(dir_ + "/launch-request.txt");
    }
    // The scene of a start is at its end: nothing of the library shows through it.
    bool dark(const hui::app::Concept &design)
    {
        frame_.reset();
        design.draw(frame_);
        const auto covers = [](const hui::gfx::Instance &one)
        {
            const float light = one.color_top[0] + one.color_top[1] + one.color_top[2] +
                                one.color_bottom[0] + one.color_bottom[1] + one.color_bottom[2];
            return one.rect[2] >= hui::gfx::kVirtualWidth &&
                   one.rect[3] >= hui::gfx::kVirtualHeight && one.color_top[3] > 0.999f &&
                   one.color_bottom[3] > 0.999f && light < 0.1f;
        };
        for (const hui::gfx::DrawList *list : {&frame_.scene, &frame_.overlay})
        {
            if (std::any_of(list->instances().begin(), list->instances().end(), covers))
                return true;
        }
        return false;
    }
    // Settings send the helper to ask how full they are as they open: it does not
    // know the firmware.
    void ask_about_the_drives(hui::app::Concept &design, const std::string &firmware)
    {
        write(dir_ + "/drives-space.txt", "/data\t800000000000\t500000000000\n");
        console_.set_loader([](const std::string &, int) { return 0; });
        const int before = console_.sent("orion-launcher");
        send(design, press(Action::r3));
        ASSERT_TRUE(in_settings(design));
        ASSERT_TRUE(until(design, [&]() { return console_.sent("orion-launcher") > before; }));
        say_unknown(firmware);
        send(design, idle(), 1.0f);
    }
};

TEST_F(ConsoleHelper, OrionStaysOpenForOneThatNeverRuns)
{
    never_runs();
    auto design = show(plain());
    started(*design);
    send(*design, idle(), 11.0f); // what was asked about the drives, too
    EXPECT_FALSE(mentions(*design, "firmware")) << screen(*design);
    send(*design, press(Action::confirm));
    EXPECT_EQ(starts(), 1);
    send(*design, idle(), 9.0f);
    EXPECT_TRUE(shows(*design, std::string("Starting ") + kFirstName)) << screen(*design);
    EXPECT_TRUE(asked());
    listen();
    send(*design, idle(), 1.5f);
    EXPECT_TRUE(heard(Cue::error));
    EXPECT_TRUE(mentions(*design, std::string("Could not start ") + kFirstName +
                                      ": the launch helper did not run"))
        << screen(*design);
    EXPECT_FALSE(asked()); // should it be late, it finds nothing to do
    EXPECT_NE(read("launch.txt").find("no sign of the helper: ORION stays open"), std::string::npos)
        << read("launch.txt");
    send(*design, idle(), 30.0f);
    EXPECT_FALSE(context_.exit_requested);
    // The next try is one, and starts it where the helper runs after all.
    console_.set_helper_log(dir_ + "/launch-helper.txt");
    send(*design, press(Action::confirm));
    EXPECT_EQ(starts(), 2);
    send(*design, idle(), 1.0f);
    EXPECT_TRUE(context_.exit_requested);
}

TEST_F(ConsoleHelper, AFirmwareItDoesNotKnowIsSaidAtOnce)
{
    auto design = show(plain());
    started(*design);
    does_not_know("14.60");
    listen();
    send(*design, press(Action::confirm));
    send(*design, idle(), 0.3f);
    EXPECT_TRUE(heard(Cue::error));
    EXPECT_TRUE(
        mentions(*design, std::string("Could not start ") + kFirstName +
                              ": this version of ORION does not support firmware 14.60 yet"))
        << screen(*design);
    EXPECT_NE(read("launch.txt").find("the helper does not know firmware 14.60: ORION stays open"),
              std::string::npos)
        << read("launch.txt");
    // Whatever it is asked from now on, it says the same: the player knows.
    constexpr const char *kNews = "it cannot start anything";
    for (int second = 0; second < 30; ++second)
    {
        send(*design, idle(), 1.0f);
        ASSERT_FALSE(mentions(*design, kNews)) << second << ": " << screen(*design);
    }
    EXPECT_FALSE(context_.exit_requested);
    ask_about_the_drives(*design, "14.60");
    EXPECT_FALSE(mentions(*design, kNews)) << screen(*design);
}

// The helper is sent as ORION opens, to ask how full the drives are: what the
// player has to know is said then, once, before they choose a game.
TEST_F(ConsoleHelper, AFirmwareItDoesNotKnowIsSaidAsOrionOpens)
{
    does_not_know("09.99");
    auto design = show(plain());
    ASSERT_TRUE(wait_for(*design, "This version of ORION does not support firmware 9.99 yet"))
        << screen(*design);
    send(*design, idle(), 8.0f);
    EXPECT_FALSE(mentions(*design, "9.99")) << screen(*design);
    // Asked about the drives again: no news.
    ask_about_the_drives(*design, "09.99");
    EXPECT_FALSE(mentions(*design, "9.99")) << screen(*design);
}

// The loader is still at another program: the scene of the start stays dark at
// its end, saying what it starts, and ORION closes the moment the helper is up.
TEST_F(ConsoleHelper, ASlowOneIsWaitedFor)
{
    never_runs();
    auto design = show();
    started(*design);
    ASSERT_FALSE(dark(*design));
    send(*design, press(Action::confirm));
    ASSERT_EQ(starts(), 1);
    send(*design, idle(), 6.5f);
    EXPECT_FALSE(context_.exit_requested);
    EXPECT_TRUE(shows(*design, std::string("Starting ") + kFirstName)) << screen(*design);
    EXPECT_TRUE(dark(*design));
    std::filesystem::remove(dir_ + "/launch-request.txt"); // it has read it
    send(*design, idle(), 0.2f);
    EXPECT_TRUE(context_.exit_requested);
}

// The case goes back to where it came from. What was pressed while nothing of
// the library could be seen has opened nothing there.
TEST_F(ConsoleHelper, TheSceneOfAStartThatFailedIsPlayedBack)
{
    never_runs();
    auto design = show();
    started(*design);
    // All of it but the order of the covers, whose place in the header what ORION
    // copies meanwhile may have.
    const auto library = [&]()
    {
        std::vector<std::string> texts = said(*design);
        std::erase_if(texts,
                      [](const std::string &text) {
                          return text.starts_with("Default (Name") || text.starts_with("Copying ");
                      });
        return texts;
    };
    const std::vector<std::string> before = library();
    send(*design, press(Action::confirm));
    send(*design, idle(), 1.0f);
    send(*design, press(Action::menu));
    send(*design, nav(Direction::right));
    send(*design, idle(), 9.2f);
    EXPECT_TRUE(mentions(*design, "Could not start ")) << screen(*design);
    send(*design, idle(), 1.0f);
    EXPECT_FALSE(shows(*design, "Details…")) << screen(*design);
    send(*design, idle(), 8.0f); // the note is gone too
    EXPECT_EQ(library(), before);
    // The same title is still in focus.
    send(*design, press(Action::confirm));
    EXPECT_TRUE(shows(*design, std::string("Starting ") + kFirstName)) << screen(*design);
}

TEST_F(ConsoleHelper, ARemovalIsNotMadeWithoutIt)
{
    never_runs();
    auto design = show();
    started(*design);
    choose(*design, "Remove…");
    pick(*design, "Remove from home screen…");
    send(*design, nav(Direction::right));
    send(*design, press(Action::confirm));
    EXPECT_TRUE(shows(*design, std::string("Removing ") + kFirstName + ": ORION closes now"))
        << screen(*design);
    send(*design, idle(), 10.5f);
    EXPECT_TRUE(mentions(*design, std::string("Could not remove ") + kFirstName +
                                      ": the launch helper did not run"))
        << screen(*design);
    EXPECT_FALSE(asked());
    send(*design, idle(), 30.0f);
    EXPECT_FALSE(context_.exit_requested);
}

} // namespace
