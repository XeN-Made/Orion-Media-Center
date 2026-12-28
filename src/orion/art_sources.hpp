// ORION Media Center - Asking the places box art comes from, and what their answers are worth.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "orion/steamgriddb.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace hui::orion
{

// Fetches a URL into *body (at most limit bytes). False with *error set when
// it could not; a missing page is an error too.
using HttpGet = std::function<bool(const std::string &url, std::size_t limit, std::string *body,
                                   std::string *error)>;

// What a place says when it is asked for a page or a picture. A game is
// given up only when every place has said "none": one that is busy or out of
// reach today may have it tomorrow. In order: the further down, the less is
// known.
enum class Said : std::uint8_t
{
    here,   // it sent what was asked for
    none,   // it has no such thing
    later,  // it is well, and cannot say just now: nothing went wrong
    unsure, // it could not say: busy, refused, out of reach, or left alone
};

// PNG or JPEG by its first bytes, what the picture decoder reads (whatever
// the name of its file says).
bool is_picture(const std::string &bytes);
// For pages of any kind.
bool is_anything(const std::string &bytes);

// Every question a box art run asks goes through this. A place that fails
// three times in a row is left alone for the rest of the run, and when three
// places in a row cannot be reached at all, the network is taken to be gone:
// a library of a thousand games must not wait for a thousand timeouts.
class ArtSources
{
  public:
    static constexpr int kGiveUpAfter = 3;
    // A box is rarely over a megabyte.
    static constexpr std::size_t kMaxPicture = 8u << 20;

    struct Question
    {
        std::string_view place; // as the log names it: "GameTDB"
        std::string url;
        std::size_t limit = kMaxPicture;
        const std::vector<std::string> *headers = nullptr;
        // Whether what came is what was asked for, and what it means when it
        // is not (a page of the network in between, say).
        bool (*fits)(const std::string &body) = is_picture;
        const char *unfit = "not a picture";
        Said unfit_means = Said::unsure;
    };

    // stop is looked at before each question: once it is set nothing more
    // is asked, and every answer is "unsure".
    ArtSources(HttpGet get, HttpGetWith get_with, const std::atomic<bool> &stop);

    Said ask(const Question &question, std::string *body);

    // Why the last answer was not "here": "HTTP 404", "Timeout was reached".
    const std::string &why() const
    {
        return why_;
    }
    // Three places in a row could not be reached: nothing more is asked.
    bool offline() const
    {
        return unreached_.size() >= static_cast<std::size_t>(kGiveUpAfter);
    }
    // Told of each question that had no answer (not of the ones no longer
    // asked).
    std::function<void(std::string_view place, const std::string &why)> on_failure;

  private:
    struct Place
    {
        int failures = 0; // in a row
        std::string why;  // the last one's
    };

    HttpGet get_;
    HttpGetWith get_with_;
    const std::atomic<bool> &stop_;
    std::map<std::string, Place, std::less<>> places_;
    // The places that could not be reached since something last answered.
    std::set<std::string, std::less<>> unreached_;
    std::string why_;
};

} // namespace hui::orion
