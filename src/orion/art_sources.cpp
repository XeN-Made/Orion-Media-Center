// ORION Media Center - Asking the places box art comes from, and what their answers are worth.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/art_sources.hpp"

#include <utility>

namespace hui::orion
{

namespace
{

bool begins(const std::string &text, std::string_view with)
{
    return text.rfind(with, 0) == 0;
}

// Answers that will be the same tomorrow. A refusal (403) or "too many"
// (429) is not one of them, nor is a server's own trouble (5xx).
bool has_none(const std::string &error)
{
    return begins(error, "HTTP 404") || begins(error, "HTTP 410") || begins(error, "HTTP 400") ||
           error == "too large";
}

} // namespace

bool is_picture(const std::string &bytes)
{
    return (bytes.size() > 8 && bytes.compare(0, 8, "\x89PNG\r\n\x1a\n", 8) == 0) ||
           (bytes.size() > 3 && bytes.compare(0, 3, "\xff\xd8\xff", 3) == 0);
}

bool is_anything(const std::string &)
{
    return true;
}

ArtSources::ArtSources(HttpGet get, HttpGetWith get_with, const std::atomic<bool> &stop)
    : get_(std::move(get)), get_with_(std::move(get_with)), stop_(stop)
{
}

Said ArtSources::ask(const Question &question, std::string *body)
{
    body->clear();
    if (stop_.load())
    {
        why_ = "stopped";
        return Said::unsure;
    }
    auto known = places_.find(question.place);
    if (known == places_.end())
        known = places_.emplace(std::string(question.place), Place()).first;
    Place &place = known->second;
    if (offline() || place.failures >= kGiveUpAfter)
    {
        // The reason it was left alone; without one of its own, the network's.
        if (!place.why.empty())
            why_ = place.why;
        return Said::unsure;
    }

    std::string error;
    bool came = false;
    if (question.headers == nullptr)
        came = get_ && get_(question.url, question.limit, body, &error);
    else
        came =
            get_with_ && get_with_(question.url, *question.headers, question.limit, body, &error);
    if (came && question.fits(*body))
    {
        place.failures = 0;
        unreached_.clear();
        why_.clear();
        return Said::here;
    }
    body->clear();
    if (came)
        error = question.unfit;
    else if (error.empty())
        error = "no answer";
    why_ = error;
    // Whatever it answered, the network is there.
    if (came || begins(error, "HTTP ") || error == "too large")
        unreached_.clear();
    if (came ? question.unfit_means == Said::none : has_none(error))
    {
        place.failures = 0;
        return Said::none;
    }
    // ORION's art server says so (424) when a source of its own cannot
    // answer just now.
    if (begins(error, "HTTP 424"))
    {
        place.failures = 0;
        return Said::later;
    }
    ++place.failures;
    place.why = error;
    if (!came && !begins(error, "HTTP "))
        unreached_.insert(std::string(question.place));
    if (on_failure)
        on_failure(question.place, error);
    return Said::unsure;
}

} // namespace hui::orion
