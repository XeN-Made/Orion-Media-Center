// ORION Media Center - Tests: questions for a slow network, of which the last one's answer counts.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/last_question.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <string>
#include <thread>

namespace
{

using hui::orion::LastQuestion;

// A network that keeps whoever asks it waiting until it is let go.
class SlowNetwork
{
  public:
    std::string answer(const std::string &text)
    {
        ++asked_;
        while (!open_.load())
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        return text;
    }
    void open()
    {
        open_ = true;
    }
    // Until this many have been asked: the question is on the network, not
    // waiting its turn any more.
    void wait_for(int count) const
    {
        while (asked_.load() < count)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    int asked() const
    {
        return asked_.load();
    }

  private:
    std::atomic<bool> open_{false};
    std::atomic<int> asked_{0};
};

TEST(LastQuestion, AnAnswerIsTakenOnce)
{
    LastQuestion<std::string> question;
    std::string answer = "none";
    EXPECT_FALSE(question.take(&answer));
    question.ask([]() { return std::string("two drives"); });
    question.wait();
    ASSERT_TRUE(question.take(&answer));
    EXPECT_EQ(answer, "two drives");
    EXPECT_FALSE(question.take(&answer));
    // And another after it.
    question.ask([]() { return std::string("one drive"); });
    question.wait();
    ASSERT_TRUE(question.take(&answer));
    EXPECT_EQ(answer, "one drive");
}

// Asked again while the first is still open: the answer that comes is the
// second one's, and a question in between is never put to the network.
TEST(LastQuestion, TheLastOneAskedIsTheOneAnswered)
{
    SlowNetwork network;
    LastQuestion<std::string> question;
    question.ask([&network]() { return network.answer("the attic's"); });
    network.wait_for(1);
    question.ask([&network]() { return network.answer("the hall's"); });
    question.ask([&network]() { return network.answer("the cellar's"); });
    network.open();
    question.wait();
    std::string answer;
    ASSERT_TRUE(question.take(&answer));
    EXPECT_EQ(answer, "the cellar's");
    EXPECT_FALSE(question.take(&answer));
    EXPECT_EQ(network.asked(), 2);
}

// An answer that was there and not taken yet is not the next question's.
TEST(LastQuestion, AnOlderAnswerIsNotTakenForTheNextOnes)
{
    SlowNetwork network;
    LastQuestion<std::string> question;
    question.ask([]() { return std::string("the attic's"); });
    question.wait();
    question.ask([&network]() { return network.answer("the cellar's"); });
    std::string answer;
    EXPECT_FALSE(question.take(&answer));
    network.open();
    question.wait();
    ASSERT_TRUE(question.take(&answer));
    EXPECT_EQ(answer, "the cellar's");
}

// The first has answered while the second is still on the network: that is
// not the answer waited for, even if it is the only one there is.
TEST(LastQuestion, TheFirstOnesAnswerIsNotTheSeconds)
{
    SlowNetwork attic;
    SlowNetwork cellar;
    LastQuestion<std::string> question;
    question.ask([&attic]() { return attic.answer("the attic's"); });
    attic.wait_for(1);
    question.ask([&cellar]() { return cellar.answer("the cellar's"); });
    attic.open();
    cellar.wait_for(1);
    std::string answer;
    EXPECT_FALSE(question.take(&answer)) << answer;
    cellar.open();
    question.wait();
    ASSERT_TRUE(question.take(&answer));
    EXPECT_EQ(answer, "the cellar's");
}

// Gone back from: what comes is nobody's, whether it was on the network, was
// waiting its turn or had been answered. The next question is as good as any.
TEST(LastQuestion, NobodyGetsTheAnswerToAForgottenQuestion)
{
    std::string answer;
    {
        SlowNetwork network;
        LastQuestion<std::string> question;
        question.ask([&network]() { return network.answer("the attic's"); });
        network.wait_for(1);
        question.ask([&network]() { return network.answer("the cellar's"); });
        question.forget();
        network.open();
        question.wait();
        EXPECT_FALSE(question.take(&answer));
        EXPECT_EQ(network.asked(), 1);
    }
    LastQuestion<std::string> question;
    question.ask([]() { return std::string("the attic's"); });
    question.wait();
    question.forget();
    EXPECT_FALSE(question.take(&answer));
    question.ask([]() { return std::string("the cellar's"); });
    question.wait();
    ASSERT_TRUE(question.take(&answer));
    EXPECT_EQ(answer, "the cellar's");
}

// It ends with a question open: the one on the network is waited for (it
// uses what its owner has), the one after it is not asked.
TEST(LastQuestion, EndsWithAQuestionOpen)
{
    SlowNetwork network;
    std::thread opens;
    {
        LastQuestion<std::string> question;
        question.ask([&network]() { return network.answer("the attic's"); });
        network.wait_for(1);
        question.ask([&network]() { return network.answer("the cellar's"); });
        opens = std::thread(
            [&network]()
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(30));
                network.open();
            });
    }
    EXPECT_EQ(network.asked(), 1);
    opens.join();
}

} // namespace
