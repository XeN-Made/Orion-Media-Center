// ORION Media Center - Theme browser: the themes players shared, listed and fetched from GitHub.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "orion/art_fetcher.hpp" // HttpGet

#include <atomic>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace hui::orion
{

// The repository's themes/ folder holds one .theme file per shared theme and
// index.tsv, which lists them (tools/gen-theme-index.py writes it); a theme
// arrives there by pull request (themes/README.md). Only that folder is ever
// asked, and only for a file its index names.
inline constexpr const char *kThemeFeed =
    "https://raw.githubusercontent.com/XeN-Made/Orion-Media-Center/main/themes/";
inline constexpr const char *kThemesPage =
    "github.com/XeN-Made/Orion-Media-Center/tree/main/themes";

// One line of the index.
struct SharedTheme
{
    std::string file; // "deep-tide.theme": its name in the folder, and its id with ".theme"
    std::string name;
    std::string author;
    std::string description;
};

// Reads index.tsv: "file<TAB>name<TAB>author<TAB>description" a line, "#"
// lines and blank ones skipped. A line whose file is not a theme's
// (theme_file_name_ok) or that has no name is left out, as is a file named
// twice; at most 200 are kept.
std::vector<SharedTheme> parse_theme_index(std::string_view text);

// Asks GitHub on a thread of its own, one request at a time: the list, then
// each theme the player picks. The library reads the answer when it is there.
//
//   ThemeCatalogue catalogue(http_get);
//   catalogue.list();
//   ...every frame:
//   if (catalogue.take_finished())
//   {
//       if (catalogue.state() == ThemeCatalogue::State::listed) show(catalogue.themes());
//       if (catalogue.state() == ThemeCatalogue::State::fetched)
//           themes.install_user_theme(catalogue.file(), catalogue.text(), &id, &error);
//   }
class ThemeCatalogue
{
  public:
    enum class State
    {
        idle,
        listing,
        listed,   // themes() is the list
        fetching, // file() is on its way
        fetched,  // text() is file()'s content
        failed,   // error() says why; themes() keeps the last list
    };

    explicit ThemeCatalogue(HttpGet get);
    ~ThemeCatalogue();
    ThemeCatalogue(const ThemeCatalogue &) = delete;
    ThemeCatalogue &operator=(const ThemeCatalogue &) = delete;

    // Where the folder is: kThemeFeed unless set (a folder on a PC, for the
    // preview and the tests). Ends in "/".
    void set_source(std::string base)
    {
        source_ = std::move(base);
    }
    // Both are false while a request is running; fetch() also for a file
    // the list does not name.
    bool list();
    bool fetch(const std::string &file);
    bool busy() const
    {
        return running_.load();
    }
    State state() const;
    std::vector<SharedTheme> themes() const;
    std::string file() const;
    std::string text() const;
    std::string error() const;
    // True once after a request ended.
    bool take_finished();

  private:
    void run(std::string file);

    HttpGet get_;
    std::thread worker_;
    std::atomic<bool> running_{false};
    std::atomic<bool> finished_{false};
    mutable std::mutex mutex_;
    State state_ = State::idle;
    std::vector<SharedTheme> themes_;
    std::string file_;
    std::string text_;
    std::string error_;
    std::string source_ = kThemeFeed;
};

} // namespace hui::orion
