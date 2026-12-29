// ORION Media Center - Tests: a start's files and the launch helper, handed over behind the frame.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/hand_over.hpp"

#include "core/save_file.hpp"
#include "core/saver.hpp"
#include "stand_in_console.hpp"

#include <gtest/gtest.h>

#include <cerrno>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <future>
#include <iterator>
#include <mutex>
#include <optional>
#include <string>
#include <sys/stat.h>
#include <vector>

namespace
{

using hui::orion::HandOver;
using hui::orion::HelperWatch;
using Is = HandOver::Is;
namespace save = hui::save;

class HandOverTest : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        std::string name = (std::filesystem::temp_directory_path() / "orion-hand-XXXXXX").string();
        ASSERT_NE(::mkdtemp(name.data()), nullptr);
        dir_ = name;
        std::filesystem::create_directories(dir_ + "/state");
        std::filesystem::create_directories(dir_ + "/app");
        write("app/helper.elf", "the helper");
    }
    void TearDown() override
    {
        std::filesystem::remove_all(dir_);
    }
    void write(const std::string &name, const std::string &text) const
    {
        std::ofstream(dir_ + "/" + name, std::ios::app | std::ios::binary) << text;
    }
    // What is on the drive.
    std::string at(const std::string &name) const
    {
        std::ifstream in(dir_ + "/" + name, std::ios::binary);
        return in ? std::string(std::istreambuf_iterator<char>(in), {}) : "(not there)";
    }
    HandOver::Load load(const std::string &request) const
    {
        HandOver::Load load;
        load.request = request;
        load.state_dir = dir_ + "/state";
        load.app_dir = dir_ + "/app";
        load.helper = dir_ + "/app/helper.elf";
        return load;
    }
    // Handed over, and how it went.
    HandOver::Outcome told_of(HandOver::Load load)
    {
        hand_over_.begin(std::move(load));
        save::finish();
        const std::optional<HandOver::Outcome> done = hand_over_.take();
        EXPECT_TRUE(done.has_value());
        return done.value_or(HandOver::Outcome());
    }

    std::string dir_;
    hui::testing::StandInConsole console_;
    HandOver hand_over_;
};

// On the spot, and behind the frame.
class HandOverEitherWay : public HandOverTest, public ::testing::WithParamInterface<bool>
{
  protected:
    void SetUp() override
    {
        HandOverTest::SetUp();
        if (GetParam())
            saver_.emplace();
    }

    std::optional<save::Saver> saver_;
};

INSTANTIATE_TEST_SUITE_P(Saver, HandOverEitherWay, ::testing::Bool(),
                         [](const auto &one) { return one.param ? "Behind" : "OnTheSpot"; });

// The helper reads all of it as soon as it is up, so it is on the drive by then.
TEST_P(HandOverEitherWay, AllIsThereWhenTheHelperIsSent)
{
    write("state/game.state", "where the player was");
    HandOver::Load start = load("PPSA90108\n");
    start.state = dir_ + "/state/game.state";
    start.state_to = dir_ + "/state/game.state.auto";
    start.files = {{dir_ + "/state/args.txt", "-L core game"},
                   {dir_ + "/state/note.txt", "a note"}};
    std::string seen;
    console_.set_loader(
        [&](const std::string &program, int port)
        {
            seen = program + "|" + std::to_string(port) + "|" + at("state/game.state.auto") + "|" +
                   at("state/args.txt") + "|" + at("state/note.txt") + "|" +
                   at("state/launch-request.txt");
            return 0;
        });
    const HandOver::Outcome done = told_of(start);
    EXPECT_EQ(done.is, Is::sent);
    EXPECT_EQ(seen, "the helper|9021|where the player was|-L core game|a note|PPSA90108\n");
    EXPECT_EQ(at("state/launch-request.txt"), "PPSA90108\n"); // the helper takes it away
    EXPECT_FALSE(hand_over_.take().has_value());
    EXPECT_FALSE(hand_over_.under_way());
}

// The state RetroArch loads by itself was the newest: it is not written again.
TEST_P(HandOverEitherWay, TheStateThatIsThereStaysAsItIs)
{
    const auto number = [this]()
    {
        struct stat info = {};
        ::stat((dir_ + "/state/game.state.auto").c_str(), &info);
        return info.st_ino;
    };
    write("state/game.state.auto", "where the player was");
    const auto before = number();
    HandOver::Load start = load("PPSA90108\n");
    start.state = start.state_to = dir_ + "/state/game.state.auto";
    EXPECT_EQ(told_of(start).is, Is::sent);
    EXPECT_EQ(number(), before);
}

// What cannot be done is named, and then nothing is sent; nor is there a request
// that a helper sent for something else would take for its own.
TEST_P(HandOverEitherWay, WhatGoesWrongIsNamed)
{
    const auto goes_wrong = [this](const HandOver::Load &load, Is is)
    {
        const std::size_t before = console_.programs().size();
        const HandOver::Outcome done = told_of(load);
        EXPECT_EQ(done.is, is);
        EXPECT_EQ(console_.programs().size(), before + (is == Is::no_loader ? 1 : 0));
        EXPECT_EQ(at("state/launch-request.txt"), "(not there)");
        return done;
    };
    write("state/game.state", "where the player was");

    HandOver::Load start = load("PPSA90108\n");
    start.helper = dir_ + "/app/none.elf";
    start.files = {{dir_ + "/state/early.txt", "too early"}};
    goes_wrong(start, Is::no_helper);
    write("app/empty.elf", "");
    start.helper = dir_ + "/app/empty.elf";
    goes_wrong(start, Is::no_helper);
    EXPECT_EQ(at("state/early.txt"), "(not there)");

    start = load("PPSA90108\n");
    start.state = dir_ + "/state/none.state";
    start.state_to = dir_ + "/state/game.state.auto";
    goes_wrong(start, Is::no_state);
    start.state = dir_ + "/state/game.state";
    start.state_to = dir_ + "/no folder/game.state.auto";
    goes_wrong(start, Is::no_state);

    start = load("PPSA90108\n");
    start.files = {{dir_ + "/state/args.txt", "-L core game"},
                   {dir_ + "/no folder/note.txt", "a note"},
                   {dir_ + "/state/after.txt", "after it"}};
    EXPECT_EQ(goes_wrong(start, Is::no_file).file, dir_ + "/no folder/note.txt");
    EXPECT_EQ(at("state/after.txt"), "(not there)");

    start = load("PPSA90108\n");
    start.state_dir = dir_ + "/no folder";
    goes_wrong(start, Is::no_request);

    console_.set_loader([](const std::string &, int) { return ECONNREFUSED; });
    EXPECT_EQ(goes_wrong(load("PPSA90108\n"), Is::no_loader).error, ECONNREFUSED);
}

// The helper is quick: what it writes while the loader still answers counts, and
// what its log held before does not.
TEST_P(HandOverEitherWay, TheWatchKnowsWhatWasThereBefore)
{
    constexpr const char *kRefusal =
        "1  start   firmware 14.60 is not known to this program: it did not run\n";
    write("state/launch-helper.txt", kRefusal); // of a start before
    HelperWatch watch;
    const auto seen = [&]()
    {
        const HandOver::Outcome done = told_of(load("PPSA90108\n"));
        EXPECT_EQ(done.is, Is::sent);
        watch.expect(done.before);
        watch.update(0.2f);
        return watch.state();
    };
    EXPECT_EQ(seen(), HelperWatch::State::waiting);
    console_.set_loader(
        [this](const std::string &, int)
        {
            write("state/launch-helper.txt", "2  helper  entry\n");
            return 0;
        });
    EXPECT_EQ(seen(), HelperWatch::State::runs);
    console_.set_loader(
        [&, this](const std::string &, int)
        {
            write("state/launch-helper.txt", kRefusal);
            return 0;
        });
    EXPECT_EQ(seen(), HelperWatch::State::refused);
    EXPECT_EQ(watch.firmware(), "14.60");
}

// A loader that is still at another program answers when it is done: whoever
// handed the helper over goes on meanwhile, and is told once.
TEST_F(HandOverTest, ABusyLoaderIsNotWaitedFor)
{
    const save::Saver saver;
    EXPECT_FALSE(hand_over_.under_way());
    EXPECT_FALSE(hand_over_.take().has_value());
    std::promise<int> answer;
    std::promise<void> asked;
    console_.set_loader(
        [&](const std::string &, int)
        {
            asked.set_value();
            return answer.get_future().get();
        });
    hand_over_.begin(load("PPSA90108\n"));
    asked.get_future().wait();
    EXPECT_TRUE(hand_over_.under_way());
    EXPECT_FALSE(hand_over_.take().has_value());
    answer.set_value(ETIMEDOUT);
    save::finish();
    EXPECT_FALSE(hand_over_.under_way());
    const std::optional<HandOver::Outcome> done = hand_over_.take();
    ASSERT_TRUE(done.has_value());
    EXPECT_EQ(done->is, Is::no_loader);
    EXPECT_EQ(done->error, ETIMEDOUT);
    EXPECT_FALSE(hand_over_.take().has_value());
}

// A start while the helper is on its way to ask about the drives: both go, in
// their order, each with its own request, and only the start is told of.
TEST_F(HandOverTest, OfTwoTheLastIsToldOf)
{
    const save::Saver saver;
    std::promise<int> answer;
    std::mutex mutex;
    std::vector<std::string> requests;
    console_.set_loader(
        [&](const std::string &, int)
        {
            bool first = false;
            {
                const std::lock_guard<std::mutex> lock(mutex);
                requests.push_back(at("state/launch-request.txt"));
                first = requests.size() == 1;
            }
            return first ? answer.get_future().get() : 0;
        });
    hand_over_.begin(load("@space\n"));
    hand_over_.begin(load("PPSA90108\n"));
    EXPECT_TRUE(hand_over_.under_way());
    answer.set_value(ECONNREFUSED);
    save::finish();
    EXPECT_EQ(requests, (std::vector<std::string>{"@space\n", "PPSA90108\n"}));
    const std::optional<HandOver::Outcome> done = hand_over_.take();
    ASSERT_TRUE(done.has_value());
    EXPECT_EQ(done->is, Is::sent);
}

} // namespace
