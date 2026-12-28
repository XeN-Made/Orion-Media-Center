// ORION Media Center - Theme browser: the themes players shared, listed and fetched from GitHub.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/theme_browser.hpp"

#include "orion/theme_file.hpp"

#include <algorithm>
#include <utility>

namespace hui::orion
{

namespace
{

// The index is a line a theme; a theme file is a few kilobytes of text.
constexpr std::size_t kMaxIndex = 256u << 10;
constexpr std::size_t kMaxTheme = 64u << 10;
constexpr std::size_t kMaxThemes = 200;
constexpr std::size_t kMaxField = 120; // letters, as tools/gen-theme-index.py counts them

std::string field(std::string_view text)
{
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t'))
        text.remove_prefix(1);
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\r'))
        text.remove_suffix(1);
    std::size_t letters = 0;
    std::size_t end = 0;
    for (; end < text.size(); ++end)
    {
        const bool goes_on = (static_cast<unsigned char>(text[end]) & 0xc0) == 0x80;
        if (!goes_on && ++letters > kMaxField)
            break;
    }
    return std::string(text.substr(0, end));
}

} // namespace

std::vector<SharedTheme> parse_theme_index(std::string_view text)
{
    std::vector<SharedTheme> themes;
    std::size_t at = 0;
    while (at < text.size() && themes.size() < kMaxThemes)
    {
        std::size_t end = text.find('\n', at);
        if (end == std::string_view::npos)
            end = text.size();
        std::string_view line = text.substr(at, end - at);
        at = end + 1;
        if (line.empty() || line.front() == '#')
            continue;
        std::string parts[4];
        for (std::string &part : parts)
        {
            const std::size_t tab = line.find('\t');
            part = field(line.substr(0, tab));
            line = tab == std::string_view::npos ? std::string_view() : line.substr(tab + 1);
        }
        if (!theme_file_name_ok(parts[0]) || parts[1].empty())
            continue;
        const bool known = std::any_of(themes.begin(), themes.end(), [&](const SharedTheme &theme)
                                       { return theme.file == parts[0]; });
        if (known)
            continue;
        SharedTheme theme;
        theme.file = std::move(parts[0]);
        theme.name = std::move(parts[1]);
        theme.author = std::move(parts[2]);
        theme.description = std::move(parts[3]);
        themes.push_back(std::move(theme));
    }
    return themes;
}

ThemeCatalogue::ThemeCatalogue(HttpGet get) : get_(std::move(get))
{
}

ThemeCatalogue::~ThemeCatalogue()
{
    if (worker_.joinable())
        worker_.join();
}

bool ThemeCatalogue::list()
{
    if (running_.load())
        return false;
    run({});
    return true;
}

bool ThemeCatalogue::fetch(const std::string &file)
{
    if (running_.load())
        return false;
    {
        // Only what the list names is asked for: never a path of the caller's.
        std::lock_guard<std::mutex> lock(mutex_);
        const bool listed =
            std::any_of(themes_.begin(), themes_.end(),
                        [&](const SharedTheme &theme) { return theme.file == file; });
        if (!listed || !theme_file_name_ok(file))
            return false;
    }
    run(file);
    return true;
}

void ThemeCatalogue::run(std::string file)
{
    if (worker_.joinable())
        worker_.join();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        state_ = file.empty() ? State::listing : State::fetching;
        file_ = file;
        text_.clear();
        error_.clear();
    }
    running_ = true;
    worker_ = std::thread(
        [this, file = std::move(file)]
        {
            std::string body;
            std::string error;
            const bool listing = file.empty();
            const bool ok = get_ && get_(source_ + (listing ? std::string("index.tsv") : file),
                                         listing ? kMaxIndex : kMaxTheme, &body, &error);
            {
                std::lock_guard<std::mutex> lock(mutex_);
                if (!ok)
                {
                    state_ = State::failed;
                    error_ = error.empty() ? std::string("no answer") : error;
                }
                else if (listing)
                {
                    themes_ = parse_theme_index(body);
                    state_ = State::listed;
                }
                else
                {
                    text_ = std::move(body);
                    state_ = State::fetched;
                }
            }
            finished_ = true;
            running_ = false;
        });
}

ThemeCatalogue::State ThemeCatalogue::state() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return state_;
}

std::vector<SharedTheme> ThemeCatalogue::themes() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return themes_;
}

std::string ThemeCatalogue::file() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return file_;
}

std::string ThemeCatalogue::text() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return text_;
}

std::string ThemeCatalogue::error() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return error_;
}

bool ThemeCatalogue::take_finished()
{
    return finished_.exchange(false);
}

} // namespace hui::orion
