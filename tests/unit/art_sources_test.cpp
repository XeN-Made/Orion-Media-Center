// ORION Media Center - Tests: what the answer of a place that keeps box art is worth.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/art_sources.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace hui
{
namespace
{

using orion::ArtSources;
using orion::Said;

const std::string kPng = std::string("\x89PNG\r\n\x1a\n", 8) + "picture";

ArtSources::Question about(std::string_view place)
{
    ArtSources::Question question;
    question.place = place;
    question.url = "https://" + std::string(place) + ".example/moon.png";
    return question;
}

class ArtSourcesTest : public ::testing::Test
{
  protected:
    // The next answers: a body, or why there is none.
    std::string body_ = kPng;
    std::string error_;
    int asked_ = 0;
    std::vector<std::string> keys_;
    std::atomic<bool> stop_{false};
    ArtSources sources_{[this](const std::string &, std::size_t, std::string *body,
                               std::string *error) { return answer(body, error); },
                        [this](const std::string &, const std::vector<std::string> &headers,
                               std::size_t, std::string *body, std::string *error)
                        {
                            keys_ = headers;
                            return answer(body, error);
                        },
                        stop_};

    bool answer(std::string *body, std::string *error)
    {
        ++asked_;
        *body = body_;
        *error = error_;
        return !body_.empty();
    }
    // One question to a place that answers like this.
    Said ask(std::string_view place, const std::string &error)
    {
        body_ = error.empty() ? kPng : "";
        error_ = error;
        std::string body;
        return sources_.ask(about(place), &body);
    }
};

// "There is none" is remembered for a month, so it is believed only of an
// answer that says so. A place that is busy, refuses or is out of reach has
// not said anything about the game.
TEST_F(ArtSourcesTest, TellsNoneFromCouldNotSay)
{
    struct Case
    {
        const char *error;
        Said said;
    };
    for (const Case &each :
         {Case{"HTTP 404", Said::none}, Case{"HTTP 410", Said::none}, Case{"HTTP 400", Said::none},
          Case{"too large", Said::none}, Case{"HTTP 403", Said::unsure},
          Case{"HTTP 424", Said::later}, Case{"HTTP 429", Said::unsure},
          Case{"HTTP 500", Said::unsure}, Case{"HTTP 503", Said::unsure},
          Case{"Timeout was reached", Said::unsure}})
    {
        EXPECT_EQ(ask(each.error, each.error), each.said) << each.error;
        EXPECT_EQ(sources_.why(), each.error);
        ask("a place that is well", "");
    }
    EXPECT_EQ(sources_.why(), "");
    // What was in the caller's hands before is not taken for the answer.
    std::string body = kPng;
    body_.clear();
    error_.clear();
    EXPECT_EQ(sources_.ask(about("mute"), &body), Said::unsure);
    EXPECT_EQ(body, "");
    EXPECT_EQ(sources_.why(), "no answer");
}

TEST_F(ArtSourcesTest, LeavesAPlaceAloneAfterThreeFailuresInARow)
{
    std::vector<std::string> told;
    sources_.on_failure = [&](std::string_view place, const std::string &why)
    { told.push_back(std::string(place) + ": " + why); };
    // An answer in between begins the count anew: also one that says none,
    // and the art server's word that a source of its own cannot say.
    for (const char *between : {"", "HTTP 404", "HTTP 424"})
    {
        ask("GameTDB", "HTTP 503");
        ask("GameTDB", "HTTP 503");
        ask("GameTDB", between);
    }
    EXPECT_EQ(asked_, 9);
    EXPECT_EQ(told.size(), 6u);
    for (int i = 0; i < 3; ++i)
        EXPECT_EQ(ask("GameTDB", "HTTP 503"), Said::unsure);
    EXPECT_EQ(asked_, 12);
    EXPECT_EQ(told.back(), "GameTDB: HTTP 503");
    // Left alone now, even if it would answer; why, it still says.
    EXPECT_EQ(ask("libretro", "HTTP 404"), Said::none);
    EXPECT_EQ(ask("GameTDB", ""), Said::unsure);
    EXPECT_EQ(sources_.why(), "HTTP 503");
    EXPECT_EQ(asked_, 13);
    EXPECT_EQ(told.size(), 9u);
    EXPECT_FALSE(sources_.offline());
}

TEST_F(ArtSourcesTest, TakesTheNetworkToBeGoneAfterThreePlacesInARow)
{
    // Trouble of their own is not the network's.
    for (const char *place : {"a", "b", "c"})
        ask(place, "HTTP 500");
    EXPECT_FALSE(sources_.offline());
    // One that answers in between proves that it is there, whatever it says.
    ask("d", "Could not connect to server");
    ask("e", "Could not connect to server");
    ask("a", "HTTP 404");
    ask("f", "Could not connect to server");
    EXPECT_FALSE(sources_.offline());
    ask("d", "Timeout was reached");
    EXPECT_FALSE(sources_.offline()); // the same place twice is one
    ask("g", "Couldn't resolve host name");
    ask("h", "Couldn't resolve host name");
    EXPECT_TRUE(sources_.offline());
    const int before = asked_;
    EXPECT_EQ(ask("i", ""), Said::unsure);
    EXPECT_EQ(asked_, before);
    EXPECT_EQ(sources_.why(), "Couldn't resolve host name");
}

TEST_F(ArtSourcesTest, AsksNothingOnceStopped)
{
    stop_ = true;
    EXPECT_EQ(ask("GameTDB", ""), Said::unsure);
    EXPECT_EQ(asked_, 0);
    stop_ = false;
    EXPECT_EQ(ask("GameTDB", ""), Said::here);
}

// A hotel's sign-in page is not a cover, and does not mean there is none.
TEST_F(ArtSourcesTest, TakesOnlyWhatWasAskedFor)
{
    body_ = "<html>Sign in</html>";
    std::string body;
    ArtSources::Question question = about("libretro");
    EXPECT_EQ(sources_.ask(question, &body), Said::unsure);
    EXPECT_EQ(sources_.why(), "not a picture");
    EXPECT_EQ(body, "");
    question.fits = orion::is_anything;
    EXPECT_EQ(sources_.ask(question, &body), Said::here);
    EXPECT_EQ(body, "<html>Sign in</html>");

    // A server of the player's own that keeps it in another format never
    // will have it in one that can be shown.
    question = about("nas");
    question.unfit_means = Said::none;
    for (int i = 0; i < 5; ++i)
        EXPECT_EQ(sources_.ask(question, &body), Said::none);
    EXPECT_EQ(asked_, 7);
    EXPECT_TRUE(keys_.empty());
    const std::vector<std::string> headers = {"Authorization: Bearer token"};
    question.headers = &headers;
    body_ = kPng;
    EXPECT_EQ(sources_.ask(question, &body), Said::here);
    EXPECT_EQ(body, kPng);
    EXPECT_EQ(keys_, headers);

    EXPECT_TRUE(orion::is_picture(kPng));
    EXPECT_TRUE(orion::is_picture("\xff\xd8\xff\xe0"));
    for (const char *other : {"", "\xff\xd8\xff", "GIF89a", "<html>", "\x89PNG\r\n\x1a\n"})
        EXPECT_FALSE(orion::is_picture(other)) << other;
}

} // namespace
} // namespace hui
