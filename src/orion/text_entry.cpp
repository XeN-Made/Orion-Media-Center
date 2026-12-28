// ORION Media Center - What the library's keyboard types into: limits, hints, whole characters.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/text_entry.hpp"

#include "core/i18n.hpp"
#include "orion/prefs.hpp"

#include <algorithm>

namespace hui::orion
{
namespace
{

// A byte that continues a character begun before it.
bool continues(char c)
{
    return (static_cast<unsigned char>(c) & 0xc0) == 0x80;
}

} // namespace

std::size_t typing_limit(Typing typing)
{
    switch (typing)
    {
    case Typing::search:
        return kMaxQuery;
    case Typing::art_folder:
    case Typing::rom_folder:
    case Typing::grid_key:
    case Typing::romm_url:
    case Typing::romm_code:
    case Typing::share_address:
    case Typing::share_user:
    case Typing::share_password:
    case Typing::console_user:
    case Typing::console_password:
        return kMaxPath;
    case Typing::rename_title:
    case Typing::art_name:
        return kMaxTitleName;
    default:
        return kMaxName;
    }
}

bool typing_secret(Typing typing)
{
    return typing == Typing::share_password || typing == Typing::console_password;
}

std::string typing_result(Typing typing, std::string_view text)
{
    if (typing_secret(typing))
        return std::string(text);
    while (!text.empty() && text.front() == ' ')
        text.remove_prefix(1);
    const bool folder = typing == Typing::art_folder || typing == Typing::rom_folder;
    while (!text.empty() &&
           (text.back() == ' ' || (folder && text.size() > 1 && text.back() == '/')))
        text.remove_suffix(1);
    return std::string(text);
}

std::string typing_hint(Typing typing)
{
    using i18n::tr;
    switch (typing)
    {
    case Typing::none:
    case Typing::search:
        return tr("Search titles or IDs");
    case Typing::rename_tab:
        return tr("Rename the tab");
    case Typing::rename_title:
        return tr("A new name; empty gives it its own back");
    case Typing::theme_name:
        return tr("Name the new theme");
    case Typing::art_folder:
        return tr("A folder under /data or /mnt");
    case Typing::rom_folder:
        return tr("A folder of games, like /mnt/usb0/roms");
    case Typing::grid_key:
        return tr("Your SteamGridDB API key; empty removes it");
    case Typing::art_name:
        return tr("The name to look for on SteamGridDB");
    case Typing::romm_url:
        return tr("Its address with the port, like 192.168.1.20:8080");
    case Typing::romm_code:
        return tr("The pairing code RomM shows");
    case Typing::romm_search:
        return tr("A game's name, or part of it");
    case Typing::rename_label:
        return tr("The label's text; empty gives it ORION's back");
    case Typing::share_address:
        return tr("The share's address, like \\\\192.168.1.20\\games\\roms");
    case Typing::share_user:
        return tr("Its user name; empty signs in as a guest");
    case Typing::share_password:
        return tr("Its password");
    case Typing::console_user:
        return tr("The user name Windows will ask for");
    case Typing::console_password:
        return tr("A password Windows will ask for");
    case Typing::new_label:
    case Typing::new_label_for_title:
        return tr("Name the new label");
    default:
        return tr("Name the new tab");
    }
}

std::string typing_shown(Typing typing, std::string_view text)
{
    if (!typing_secret(typing))
        return std::string(text);
    // A star for each character, not for each byte of one.
    const auto characters =
        std::count_if(text.begin(), text.end(), [](char c) { return !continues(c); });
    return std::string(static_cast<std::size_t>(characters), '*');
}

std::string typing_end(std::string_view text, float room,
                       const std::function<float(std::string_view)> &measure)
{
    while (!text.empty() && measure(text) > room)
    {
        // A whole character: its lead, then the bytes that continue it.
        text.remove_prefix(1);
        while (!text.empty() && continues(text.front()))
            text.remove_prefix(1);
    }
    return std::string(text);
}

bool type_text(std::string *text, std::string_view utf8, std::size_t limit)
{
    if (text->size() + utf8.size() > limit)
        return false;
    *text += utf8;
    return true;
}

void erase_last(std::string *text)
{
    while (!text->empty() && continues(text->back()))
        text->pop_back();
    if (!text->empty())
        text->pop_back();
}

} // namespace hui::orion
