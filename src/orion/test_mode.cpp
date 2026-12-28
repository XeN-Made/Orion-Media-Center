// ORION Media Center - What a program that tests ORION may ask of it.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/test_mode.hpp"

#include "core/save_file.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <utility>

namespace hui::orion
{

namespace
{

constexpr std::string_view kBlank = " \t\r";
// As much of a token as ORION remembers of the last one it honoured.
constexpr std::size_t kToken = 63;

std::string_view trimmed(std::string_view text)
{
    const std::size_t first = text.find_first_not_of(kBlank);
    if (first == std::string_view::npos)
        return {};
    return text.substr(first, text.find_last_not_of(kBlank) + 1 - first);
}

// The text up to the next line break, and past it.
std::string_view take_line(std::string_view *text)
{
    const std::size_t end = std::min(text->find('\n'), text->size());
    const std::string_view line = text->substr(0, end);
    text->remove_prefix(std::min(end + 1, text->size()));
    return trimmed(line);
}

} // namespace

TestMode read_test_mode(std::string_view text)
{
    constexpr std::string_view kAddress = "address ";
    TestMode mode;
    mode.on = true;
    while (!text.empty())
    {
        const std::string_view line = take_line(&text);
        if (line == "quick")
            mode.quick = true;
        else if (line.starts_with(kAddress))
            mode.address = trimmed(line.substr(kAddress.size()));
    }
    return mode;
}

TestMode load_test_mode(const std::string &state_dir)
{
    std::string text;
    return save::read_file(state_dir + "/test-mode.txt", &text, 4096) ? read_test_mode(text)
                                                                      : TestMode();
}

std::optional<DevRequest> read_dev_request(std::string_view text)
{
    DevRequest request;
    request.ended = text.find('\n') != std::string_view::npos;
    const std::string_view line = take_line(&text);
    const std::size_t verb = line.find_first_of(kBlank);
    const std::size_t token = line.find_last_of(kBlank);
    if (verb == std::string_view::npos)
        return std::nullopt;
    request.verb = line.substr(0, verb);
    request.what = trimmed(line.substr(verb, token - verb));
    request.token = line.substr(token + 1, kToken);
    if (request.what.empty())
        return std::nullopt;
    return request;
}

DevRequests::DevRequests(std::vector<Source> sources) : sources_(std::move(sources))
{
    for (const Source &source : sources_)
    {
        std::string token;
        // An ORION before 01.301.000 kept them all in the first one's place.
        if (!save::read_file(source.handled, &token, 128) && !tokens_.empty())
            token = tokens_.front();
        tokens_.push_back(std::move(token));
    }
}

std::optional<DevRequest> DevRequests::take()
{
    for (std::size_t i = 0; i < sources_.size(); ++i)
    {
        std::string text;
        if (!save::read_file(sources_[i].file, &text, 512))
            continue;
        std::optional<DevRequest> request = read_dev_request(text);
        // A shortcut names a title or a page: not while its line is still
        // being written.
        if (!request || (request->verb == "go" && !request->ended))
            continue;
        if (request->token == tokens_[i])
            continue;
        tokens_[i] = request->token;
        save::write_atomic(sources_[i].handled, request->token);
        return request;
    }
    return std::nullopt;
}

std::string wanted_place(const TestMode &mode, const DevRequest &request)
{
    return mode.on && request.ended && request.verb == "go" ? request.what : std::string();
}

TestPlace read_test_place(std::string_view text)
{
    const std::size_t slash = text.find('/');
    if (slash == std::string_view::npos)
        return {std::string(text), {}};
    return {std::string(text.substr(0, slash)), std::string(text.substr(slash + 1))};
}

bool same_name(std::string_view a, std::string_view b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(),
                      [](char x, char y)
                      {
                          return std::tolower(static_cast<unsigned char>(x)) ==
                                 std::tolower(static_cast<unsigned char>(y));
                      });
}

} // namespace hui::orion
