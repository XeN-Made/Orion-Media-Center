// ORION Media Center - What a game's file name says: the game, its version, its disc.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/game_names.hpp"

#include "library/emulators.hpp"
#include "library/file_names.hpp"

#include <algorithm>
#include <cctype>
#include <unordered_map>
#include <utility>

namespace hui::library
{

namespace
{

// Takes the last of the tags a name ends in off it, and returns it with its
// brackets: "(USA)", "(En,Ja)", "[!]". Empty when there is none, or nothing
// in front of it.
std::string take_tag(std::string *name)
{
    while (!name->empty() && name->back() == ' ')
        name->pop_back();
    if (name->empty() || (name->back() != ')' && name->back() != ']'))
        return "";
    const std::size_t at = name->rfind(name->back() == ')' ? '(' : '[');
    if (at == std::string::npos || at == 0)
        return "";
    std::string tag = name->substr(at);
    name->erase(at);
    return tag;
}

// All of them, in the order the name has them.
std::vector<std::string> tags_in(std::string_view name)
{
    std::string rest(name);
    std::vector<std::string> tags;
    for (std::string tag = take_tag(&rest); !tag.empty(); tag = take_tag(&rest))
        tags.push_back(std::move(tag));
    std::reverse(tags.begin(), tags.end());
    return tags;
}

// A file's own tags or, where it has none, those of its folder when that is
// this game's alone: "Fen (Disc 2)/Fen.gdi", "Fen (Disc 2)/disc.gdi".
std::vector<std::string> tags_of(const std::string &path)
{
    const std::string file(file_of(path));
    std::vector<std::string> tags = tags_in(stem_of(file));
    const std::string_view above = folder_of(path);
    if (!tags.empty() || above.size() < 2)
        return tags;
    const std::string folder(file_of(above.substr(0, above.size() - 1)));
    if (art_stem(path) != folder &&
        lower(rom_display_name(folder + ".")) != lower(rom_display_name(file)))
        return tags;
    return tags_in(folder);
}

bool is_digit(char c)
{
    return std::isdigit(static_cast<unsigned char>(c)) != 0;
}

// What a game comes in several of, by the words for it.
std::string_view kind_of_part(std::string_view word)
{
    constexpr std::pair<std::string_view, std::string_view> kKinds[] = {
        {"disc", "disc"}, {"disk", "disc"}, {"cd", "disc"},
        {"dvd", "disc"},  {"side", "side"}, {"tape", "tape"},
        {"part", "part"}, {"file", "file"}, {"cassette", "tape"},
    };
    for (const auto &[name, kind] : kKinds)
    {
        if (word == name)
            return kind;
    }
    return "";
}

// "2", "02" and "b" are 2; 0 for anything else. No game has more than the
// alphabet of them: "(CD32)" is a machine.
int number_of_part(std::string_view word)
{
    constexpr int kMost = 26;
    if (word.size() == 1 && !is_digit(word.front()))
        return word.front() - 'a' + 1;
    int number = 0;
    for (const char c : word)
    {
        if (!is_digit(c) || number > kMost)
            return 0;
        number = number * 10 + (c - '0');
    }
    return number <= kMost ? number : 0;
}

// Which of a game's discs, tapes or sides a tag says a file is.
struct Part
{
    std::string which;  // "disc2"; empty when the tag says something else
    bool later = false; // not the first one
};

Part part_in(std::string_view tag)
{
    // Its words, and the numbers in them: "[Disc2of4]" is disc, 2, of, 4.
    std::vector<std::string> words;
    bool within = false;
    for (const char c : tag)
    {
        if (!is_digit(c) && std::isalpha(static_cast<unsigned char>(c)) == 0)
        {
            within = false;
            continue;
        }
        if (!within || is_digit(c) != is_digit(words.back().back()))
            words.emplace_back();
        words.back() += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        within = true;
    }
    Part part;
    for (std::size_t at = 0; at + 1 < words.size(); at += 2)
    {
        const std::string_view kind = kind_of_part(words[at]);
        const int number = number_of_part(words[at + 1]);
        if (kind.empty() || number == 0)
            break;
        part.which += std::string(kind) + std::to_string(number);
        part.later = part.later || number > 1;
        if (at + 3 < words.size() && words[at + 2] == "of") // "2 of 3"
            at += 2;
    }
    return part;
}

// A title ID or a checksum in brackets: nobody knows a game by it.
bool is_code(std::string_view tag)
{
    return tag.size() >= 10 &&
           std::all_of(tag.begin() + 1, tag.end() - 1,
                       [](char c) { return std::isxdigit(static_cast<unsigned char>(c)) != 0; });
}

// The four digits a name begins with, taken as a year: from 1500 to 2099.
bool could_be_a_year(std::string_view name)
{
    return (name[0] == '1' && name[1] >= '5') || (name[0] == '2' && name[1] == '0');
}

// The handhelds whose games the scene numbered as they came out.
bool has_numbered_sets(std::string_view system)
{
    return system == "Nintendo - Game Boy Advance" || system == "Nintendo - Nintendo DS" ||
           system == "Nintendo - Nintendo 3DS" || system == "Sony - PlayStation Portable";
}

// One of the games that have one name, by its place among the titles.
struct Alike
{
    std::size_t place = 0;
    std::vector<std::string> tags;
    std::vector<std::string> keys; // the same in lower case

    bool has(const std::string &key) const
    {
        return std::find(keys.begin(), keys.end(), key) != keys.end();
    }
};

// Its name without the tags it has been given from its file already.
std::string untagged(std::string name, const Alike &game)
{
    for (std::string shorter = name; game.has(lower(take_tag(&shorter)));)
        name = trim(shorter);
    return name;
}

// What such a game says behind its name: of its tags those that tell it from
// one of the others that has all said before.
std::string telling(const Alike &game, const std::vector<Alike> &games)
{
    std::vector<const Alike *> others;
    others.reserve(games.size());
    for (const Alike &other : games)
    {
        if (&other != &game)
            others.push_back(&other);
    }
    const auto is_later = [](const std::string &tag) { return part_in(tag).later; };
    const bool later = std::any_of(game.tags.begin(), game.tags.end(), is_later);
    std::string said;
    for (std::size_t i = 0; i < game.tags.size(); ++i)
    {
        const std::string &key = game.keys[i];
        const std::size_t left = is_code(key) ? 0
                                              : std::erase_if(others, [&key](const Alike *other)
                                                              { return !other->has(key); });
        if (left > 0 || (later && !part_in(key).which.empty()))
            said += " " + game.tags[i];
    }
    return said;
}

} // namespace

std::string rom_display_name(std::string_view file, std::string_view system)
{
    const std::size_t dot = file.rfind('.');
    std::string name(dot == std::string_view::npos ? file : file.substr(0, dot));
    while (!take_tag(&name).empty())
    {
    }
    // A release number in front, as scene sets name DS games: "3055 - ".
    if (name.size() > 7 && std::all_of(name.begin(), name.begin() + 4, is_digit) &&
        name.compare(4, 3, " - ") == 0 && (!could_be_a_year(name) || has_numbered_sets(system)))
        name.erase(0, 7);
    return name.empty() ? std::string(file) : name;
}

std::string game_part(const std::string &rom)
{
    std::string part;
    for (const std::string &tag : tags_of(rom))
        part += part_in(tag).which;
    return part;
}

std::string later_part(std::string_view name)
{
    std::string said;
    bool later = false;
    for (const std::string &tag : tags_in(name))
    {
        const Part part = part_in(tag);
        if (!part.which.empty())
            said += (said.empty() ? "" : " ") + tag;
        later = later || part.later;
    }
    return later ? said : std::string();
}

int version_score(std::string_view file)
{
    const std::size_t slash = file.rfind('/');
    if (slash != std::string_view::npos)
        file.remove_prefix(slash + 1);
    const std::size_t dot = file.rfind('.');
    if (dot != std::string_view::npos)
        file = file.substr(0, dot);
    const auto flag = [](std::string_view tag, char letter)
    {
        // [b], [b1], [b2]...: GoodTools' marks are a letter and a number.
        return !tag.empty() && tag[0] == letter && (tag.size() == 1 || is_digit(tag[1]));
    };
    int score = 0;
    int region = 0;
    for (std::size_t at = 0; at < file.size(); ++at)
    {
        const char open = file[at];
        if (open != '[' && open != '(')
            continue;
        const std::size_t close = file.find(open == '[' ? ']' : ')', at + 1);
        if (close == std::string_view::npos)
            break;
        const std::string_view tag = file.substr(at + 1, close - at - 1);
        at = close;
        if (open == '[')
        {
            if (tag == "!")
                score += 20; // verified good
            else if (flag(tag, 'b'))
                score -= 100; // bad dump
            else if (flag(tag, 'o'))
                score -= 60; // overdump
            else if (flag(tag, 'h'))
                score -= 50; // hack
            else if (flag(tag, 'p'))
                score -= 40; // pirate
            else if (flag(tag, 't'))
                score -= 30; // trainer
            else if (tag.rfind("T+", 0) == 0 || tag.rfind("T-", 0) == 0)
                score -= 25; // translation
            else if (flag(tag, 'f'))
                score -= 20; // fixed
            else if (flag(tag, 'a'))
                score -= 10; // alternate
            continue;
        }
        const std::string words = lower(tag);
        for (const char *poor : {"hack", "beta", "proto", "demo", "sample", "kiosk", "debug"})
        {
            if (words.find(poor) != std::string::npos)
                score -= words.find("hack") != std::string::npos ? 50 : 35;
        }
        if (words.rfind("rev ", 0) == 0 ||
            (words.size() > 1 && words[0] == 'v' && is_digit(words[1])))
            score += 1; // a later revision
        // The region, as GoodTools (U, E, J, UE) and No-Intro (USA, Europe) write it.
        for (std::size_t start = 0; start < words.size();)
        {
            const std::size_t end = std::min(words.find(',', start), words.size());
            const std::string name = trim(std::string_view(words).substr(start, end - start));
            start = end + 1;
            if (name == "u" || name == "usa" || name == "ue" || name == "ju" || name == "w" ||
                name == "world")
                region = std::max(region, 15);
            else if (name == "e" || name == "europe" || name == "uk" || name == "a" ||
                     name == "australia")
                region = std::max(region, 10);
            else if (name == "j" || name == "japan")
                region = std::max(region, 5);
        }
    }
    return score + region;
}

int keep_best_versions(std::vector<Title> &roms, const std::string &launcher)
{
    // A game is its system's tab and its name, and its discs and sides are not
    // versions of each other.
    const auto key_of = [](const Title &rom)
    { return shelf_of(rom.system) + "\n" + lower(rom.name) + "\n" + game_part(rom.rom); };
    std::unordered_map<std::string, std::size_t> best;
    std::vector<bool> keep(roms.size(), true);
    for (std::size_t i = 0; i < roms.size(); ++i)
    {
        const Title &rom = roms[i];
        if (!rom.is_rom() || rom.launcher != launcher || launcher.empty())
            continue;
        const auto [at, fresh] = best.emplace(key_of(rom), i);
        if (fresh)
            continue;
        const Title &held = roms[at->second];
        const int mine = version_score(rom.path);
        const int theirs = version_score(held.path);
        // A game on the console beats a server's copy of it, whatever its file.
        const bool better = rom.remote.empty() != held.remote.empty() ? rom.remote.empty()
                            : mine != theirs                          ? mine > theirs
                            : rom.path.size() != held.path.size()
                                ? rom.path.size() < held.path.size()
                                : rom.path < held.path;
        keep[better ? at->second : i] = false;
        if (better)
            at->second = i;
    }
    int dropped = 0;
    std::size_t to = 0;
    for (std::size_t i = 0; i < roms.size(); ++i)
    {
        if (!keep[i])
        {
            ++dropped;
            continue;
        }
        if (to != i)
            roms[to] = std::move(roms[i]);
        ++to;
    }
    roms.resize(to);
    return dropped;
}

void tell_apart(std::vector<Title> *titles, std::size_t first)
{
    std::unordered_map<std::string, std::vector<Alike>> named; // by the tab and the name
    named.reserve(titles->size());
    for (std::size_t i = 0; i < titles->size(); ++i)
    {
        const Title &title = (*titles)[i];
        if (!title.is_rom())
            continue;
        Alike game;
        game.place = i;
        game.tags = tags_of(title.rom);
        for (const std::string &tag : game.tags)
            game.keys.push_back(lower(tag));
        // One that joined earlier has been told apart, and the player may have
        // given it another name since.
        const std::string name =
            untagged(title.own_name.empty() ? title.name : title.own_name, game);
        named[shelf_of(title.system) + "\n" + lower(name)].push_back(std::move(game));
    }
    for (const auto &[name, games] : named)
    {
        for (const Alike &game : games)
        {
            const std::string said = game.place < first ? std::string() : telling(game, games);
            if (said.empty())
                continue;
            std::string &shown = (*titles)[game.place].name;
            shown = untagged(shown, game) + said;
        }
    }
}

} // namespace hui::library
