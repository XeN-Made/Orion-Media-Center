// ORION Media Center - What the library's keyboard types into: limits, hints, whole characters.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

namespace hui::orion
{

// What the on-screen keyboard is typing into.
enum class Typing : std::uint8_t
{
    none,
    search,
    new_tab,           // from Settings > Tabs > New tab
    new_tab_for_title, // from a title's menu: the title moves into it
    rename_tab,
    rename_title,        // from a title's menu
    theme_name,          // from Settings > Save as new theme
    art_folder,          // from Settings > Box art > Your own folder
    rom_folder,          // from Settings > Storage > Add a ROM folder
    grid_key,            // from Settings > Box art > SteamGridDB key
    art_name,            // from a title's menu: the name SteamGridDB is asked for
    romm_url,            // from Settings > Emulators > RomM server
    romm_code,           // from Settings > Emulators > Pair with RomM
    romm_search,         // from the RomM Games screen: words to look for
    new_label,           // from Settings > Labels > New label
    new_label_for_title, // from a title's menu: the title wears it
    rename_label,        // from a label's page in Settings
    share_address,       // from Settings > Network drives > Add: its address,
    share_user,          // then the user (empty: a guest),
    share_password,      // then the password (shown as stars)
    console_user,        // from Settings > Network drives > This console: its user name
    console_password,    // and its password (shown as stars)
};

// The most bytes of what is typed.
inline constexpr std::size_t kMaxQuery = 40; // a search
inline constexpr std::size_t kMaxName = 24;  // a tab's or label's name, as LibraryPrefs keeps them
inline constexpr std::size_t kMaxPath = 160; // a folder, as orion::valid_art_dir takes them
std::size_t typing_limit(Typing typing);

// A password: the field shows a star for each character of it.
bool typing_secret(Typing typing);

// What was typed, as it is kept: without the blanks at its ends, which nobody
// sees, and a folder without a slash at its end. A password is kept as it is.
std::string typing_result(Typing typing, std::string_view text);

// What the field says while it is empty. With nothing being typed (the
// keyboard is closing) it is the search's.
std::string typing_hint(Typing typing);

// What the field shows of the text typed.
std::string typing_shown(Typing typing, std::string_view text);

// The part of a long text its field has room for: its end, where the typing
// goes on. measure() says how wide a text is drawn.
std::string typing_end(std::string_view text, float room,
                       const std::function<float(std::string_view)> &measure);

// Adds what a key typed, whole or not at all: past `limit` bytes nothing is
// added, so a character of several bytes is never cut. False when it did
// not fit.
bool type_text(std::string *text, std::string_view utf8, std::size_t limit);

// Takes the last character away whole: its continuation bytes, then its lead.
void erase_last(std::string *text);

} // namespace hui::orion
