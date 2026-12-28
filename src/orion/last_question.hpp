// ORION Media Center - Questions for a slow network: only the last one's answer counts.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The network answers when it will: a PC that is off takes many seconds to
// say nothing. The player does not wait for that. They go back, choose
// another drive and ask again while the first question is still open, and a
// call on the network cannot be cut short. So a question asked meanwhile
// waits for the thread to be free, and the answer to the older one is
// nobody's: it was shown as the newer one's, under that drive's name.
//
//   orion::LastQuestion<Answer> question;
//   question.ask([login]() { return ask_the_network(login); });
//   ...every frame: if (question.take(&answer)) show(answer);
//   ...the player went back: question.forget();
#pragma once

#include <functional>
#include <mutex>
#include <thread>
#include <utility>

namespace hui::orion
{

template <typename Answer> class LastQuestion
{
  public:
    using Question = std::function<Answer()>;

    LastQuestion() = default;
    ~LastQuestion()
    {
        forget();
        wait();
    }
    LastQuestion(const LastQuestion &) = delete;
    LastQuestion &operator=(const LastQuestion &) = delete;

    // The question runs on a thread of its own, after the one that is
    // running; one that was still waiting its turn is not asked any more.
    void ask(Question question)
    {
        {
            const std::lock_guard<std::mutex> lock(mutex_);
            next_ = std::move(question);
            answered_ = false;
            if (busy_)
                return;
            busy_ = true;
        }
        wait(); // the last thread has nothing left to do but end
        thread_ = std::thread([this]() { answer_them(); });
    }

    // Nobody waits for an answer any more.
    void forget()
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        next_ = nullptr;
        wanted_ = false;
        answered_ = false;
    }

    // The answer to the last question, once.
    bool take(Answer *answer)
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        if (!answered_)
            return false;
        answered_ = false;
        *answer = std::move(answer_);
        return true;
    }

    // Until nothing is being asked.
    void wait()
    {
        if (thread_.joinable())
            thread_.join();
    }

  private:
    void answer_them()
    {
        std::unique_lock<std::mutex> lock(mutex_);
        while (next_)
        {
            const Question question = std::exchange(next_, nullptr);
            wanted_ = true;
            lock.unlock();
            Answer answer = question();
            lock.lock();
            if (next_ || !wanted_)
                continue;
            answer_ = std::move(answer);
            answered_ = true;
        }
        busy_ = false;
    }

    std::thread thread_;
    std::mutex mutex_;
    Question next_;         // asked, and not begun yet
    bool busy_ = false;     // the thread has something to ask
    bool wanted_ = false;   // someone waits for what it is asking
    bool answered_ = false; // answer_ is the last question's, not taken yet
    Answer answer_{};
};

} // namespace hui::orion
