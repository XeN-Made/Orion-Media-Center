// ORION Media Center - A game that is a folder on its server: the list ORION keeps of its files.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/game_set.hpp"

#include "core/save_file.hpp"
#include "library/file_names.hpp"
#include "library/game_files.hpp"

#include <algorithm>
#include <iterator>
#include <utility>

namespace hui::library
{

namespace
{

// What the list begins with, by which ORION knows it for its own.
constexpr std::string_view kOwn = "# ORION Media Center: ";
constexpr std::string_view kSays = "a game that is a folder on its server. Its files are in the "
                                   "folder of its name, and go with it.\n";
constexpr std::string_view kOther = "#+ ";
// Thousands of files, each by its whole name.
constexpr std::size_t kMostText = 2u << 20;

bool is_archive(std::string_view file)
{
    const std::string ext = extension_of(file);
    return ext == "zip" || ext == "7z" || ext == "rar";
}

// A disc by itself. Not a .bin, which is a cartridge as often.
bool is_disc(std::string_view file)
{
    constexpr std::string_view kDiscs[] = {"chd", "pbp", "iso", "cso",  "zso", "cdi",
                                           "nrg", "mdf", "img", "toc",  "ecm", "rvz",
                                           "wia", "gcz", "gcm", "wbfs", "ciso"};
    return is_sheet(file) ||
           std::find(std::begin(kDiscs), std::end(kDiscs), extension_of(file)) != std::end(kDiscs);
}

} // namespace

std::string set_name(std::string_view name)
{
    std::string out(name);
    std::replace_if(
        out.begin(), out.end(),
        [](char c) { return c == '|' || c == '\\' || static_cast<unsigned char>(c) < 0x20; }, '_');
    for (std::size_t at = out.size(); at > 0 && out[at - 1] == ' '; --at)
        out[at - 1] = '_';
    return out;
}

std::string set_folder(std::string_view list)
{
    return set_name(stem_of(file_of(list)));
}

std::string set_text(const GameSet &set)
{
    std::string text(kOwn);
    text += kSays;
    for (const std::string &name : set.starts)
    {
        // As it stands it would be a remark, or trimmed, or taken for a path
        // on a PC ("D: The Game/Vale.cue").
        if (name.front() == '#' || name.front() == ' ' || name.find(':') == 1)
            text += "./";
        text += name + "\n";
    }
    for (const std::string &name : set.others)
        text += std::string(kOther) + name + "\n";
    return text;
}

bool parse_set(std::string_view list, std::string_view text, GameSet *set)
{
    if (text.substr(0, kOwn.size()) != kOwn)
        return false;
    // A list that was changed by hand names nothing outside of its game.
    const std::string folder = set_folder(list) + "/";
    const auto is_its = [&folder](const std::string &name)
    {
        return name.size() > folder.size() && name.compare(0, folder.size(), folder) == 0 &&
               stays_below(name);
    };
    set->starts.clear();
    set->others.clear();
    for (NamedFile &named : files_named("list.m3u", text))
    {
        if (is_its(named.name))
            set->starts.push_back(std::move(named.name));
    }
    while (!text.empty())
    {
        const std::size_t end = std::min(text.find('\n'), text.size());
        const std::string_view line = text.substr(0, end);
        text.remove_prefix(std::min(end + 1, text.size()));
        if (line.substr(0, kOther.size()) != kOther)
            continue;
        std::string name(line.substr(kOther.size()));
        if (is_its(name))
            set->others.push_back(std::move(name));
    }
    return !set->starts.empty();
}

std::shared_ptr<const GameSet> read_set(const std::string &list)
{
    std::string text;
    GameSet set;
    if (extension_of(list) != "m3u" || !save::read_file(list, &text, kMostText) ||
        !parse_set(list, text, &set))
        return nullptr;
    return std::make_shared<const GameSet>(std::move(set));
}

std::vector<std::string> set_files(const std::string &list, const GameSet &set)
{
    const std::string folder(folder_of(list));
    std::vector<std::string> files;
    files.reserve(set.starts.size() + set.others.size());
    for (const auto *names : {&set.starts, &set.others})
    {
        for (const std::string &name : *names)
            files.push_back(folder + name);
    }
    return files;
}

std::string set_start(const std::string &list, const GameSet &set,
                      const std::function<bool(const std::string &ending)> &takes)
{
    // Discs to change, or one: RetroArch names saves after the file it is
    // given, and many a disc is called "disc.gdi", so the list, which has the
    // game's name, comes before the one disc in it. An archive in a list is
    // unpacked by nobody.
    if (takes("m3u") && std::none_of(set.starts.begin(), set.starts.end(), is_archive) &&
        (set.starts.size() > 1 || (!set.starts.empty() && is_disc(set.starts.front()))))
        return list;
    for (const std::string &name : set.starts)
    {
        if (takes(extension_of(name))) // a digital Xbox 360 game has none
            return std::string(folder_of(list)) + name;
    }
    for (const std::string &name : set.others)
    {
        if (const std::string ending = extension_of(name); !ending.empty() && takes(ending))
            return std::string(folder_of(list)) + name;
    }
    return "";
}

std::string first_file(const std::string &file, const GameSet *set)
{
    return set == nullptr || set->starts.empty()
               ? file
               : std::string(folder_of(file)) + set->starts.front();
}

bool is_folder_on_server(std::string_view file, std::string_view remote)
{
    return extension_of(file) == "m3u" && remote.ends_with(".zip");
}

} // namespace hui::library
