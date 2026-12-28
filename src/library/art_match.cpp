// ORION Media Center - Box art matching: a ROM's file name against the libretro thumbnail sets.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/art_match.hpp"

#include "core/letters.hpp"
#include "library/emulators.hpp"
#include "library/json.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <tuple>

namespace hui::library
{

namespace
{

constexpr const char *kPreferred[] = {"usa", "world", "europe", "japan"};

std::string lower(std::string_view text)
{
    std::string out(text);
    for (char &c : out)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::string stem_of(std::string_view file)
{
    const std::size_t dot = file.rfind('.');
    return std::string(dot == std::string_view::npos || dot == 0 ? file : file.substr(0, dot));
}

// GoodTools codes and No-Intro names alike: "(U)", "(USA, Europe)", "(J)".
std::string region_of(std::string_view word)
{
    struct Code
    {
        const char *word;
        const char *region;
    };
    static constexpr Code kCodes[] = {
        {"u", "usa"},       {"us", "usa"},    {"usa", "usa"},     {"ue", "usa"},
        {"ju", "usa"},      {"e", "europe"},  {"eu", "europe"},   {"europe", "europe"},
        {"j", "japan"},     {"jp", "japan"},  {"japan", "japan"}, {"w", "world"},
        {"world", "world"}, {"jue", "world"}, {"k", "korea"},     {"korea", "korea"},
    };
    for (const Code &code : kCodes)
    {
        if (word == code.word)
            return code.region;
    }
    return "";
}

std::vector<std::string> regions_of(std::string_view name)
{
    std::vector<std::string> found;
    std::size_t open = name.find('(');
    while (open != std::string_view::npos)
    {
        const std::size_t close = name.find(')', open);
        if (close == std::string_view::npos)
            break;
        const std::string tag = lower(name.substr(open + 1, close - open - 1));
        std::size_t start = 0;
        while (start <= tag.size())
        {
            std::size_t end = tag.find_first_of(", ", start);
            if (end == std::string::npos)
                end = tag.size();
            const std::string region = region_of(std::string_view(tag).substr(start, end - start));
            if (!region.empty() && std::find(found.begin(), found.end(), region) == found.end())
                found.push_back(region);
            start = end + 1;
        }
        open = name.find('(', close);
    }
    return found;
}

int hex_value(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

std::string url_decode(std::string_view text)
{
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        if (text[i] == '%' && i + 2 < text.size() && hex_value(text[i + 1]) >= 0 &&
            hex_value(text[i + 2]) >= 0)
        {
            out += static_cast<char>(hex_value(text[i + 1]) * 16 + hex_value(text[i + 2]));
            i += 2;
        }
        else
            out += text[i];
    }
    return out;
}

void replace_all(std::string &text, std::string_view from, std::string_view to)
{
    std::size_t at = text.find(from);
    while (at != std::string::npos)
    {
        text.replace(at, from.size(), to);
        at = text.find(from, at + to.size());
    }
}

// A picture of a thumbnail folder by its file name: not a folder, a hidden
// file or a list of something else.
bool is_art_name(std::string_view name)
{
    return name.size() > 4 && lower(name.substr(name.size() - 4)) == ".png" &&
           name.find_first_of("/\\") == std::string_view::npos && name.front() != '.';
}

// A system's repository: its name with the spaces as underscores.
std::string art_repository(std::string_view system)
{
    std::string name(system);
    std::replace(name.begin(), name.end(), ' ', '_');
    return "libretro-thumbnails/" + url_encode(name);
}

} // namespace

std::string github_art_list(std::string_view system)
{
    return "https://api.github.com/repos/" + art_repository(system) +
           "/git/trees/HEAD:Named_Boxarts";
}

std::string github_art_url(std::string_view system, std::string_view picture)
{
    return "https://raw.githubusercontent.com/" + art_repository(system) + "/HEAD/Named_Boxarts/" +
           url_encode(picture);
}

std::vector<std::string> parse_art_tree(std::string_view json)
{
    constexpr std::string_view kKey = "\"path\"";
    std::vector<std::string> pictures;
    std::size_t at = 0;
    while ((at = json.find(kKey, at)) != std::string_view::npos)
    {
        at = json.find_first_not_of(" \t\r\n", at + kKey.size());
        if (at == std::string_view::npos || json[at] != ':')
            continue; // a text that says "path", not the name of one
        at = json.find_first_not_of(" \t\r\n", at + 1);
        if (at == std::string_view::npos || json[at] != '"')
            continue;
        std::size_t end = at + 1;
        while (end < json.size() && json[end] != '"')
            end += json[end] == '\\' ? 2 : 1;
        if (end >= json.size())
            break;
        const std::string_view quoted = json.substr(at, end + 1 - at);
        at = end + 1;
        std::string name(quoted.substr(1, quoted.size() - 2));
        if (name.find('\\') != std::string::npos)
        {
            json::Value text;
            if (!json::parse(quoted, &text))
                continue;
            name = text.string_or("");
        }
        if (is_art_name(name))
            pictures.push_back(std::move(name));
    }
    return pictures;
}

std::string art_link(std::string_view body)
{
    if (body.size() > 255)
        return "";
    if (body.starts_with("./"))
        body.remove_prefix(2);
    const bool plain = std::none_of(body.begin(), body.end(),
                                    [](char c) { return static_cast<unsigned char>(c) < ' '; });
    return plain && is_art_name(body) ? std::string(body) : std::string();
}

std::vector<std::string> parse_art_index(std::string_view html)
{
    std::vector<std::string> pictures;
    std::size_t at = html.find("href=\"");
    while (at != std::string_view::npos)
    {
        const std::size_t start = at + 6;
        const std::size_t end = html.find('"', start);
        if (end == std::string_view::npos)
            break;
        std::string name = url_decode(html.substr(start, end - start));
        if (is_art_name(name))
            pictures.push_back(std::move(name));
        at = html.find("href=\"", end);
    }
    return pictures;
}

std::string art_key(std::string_view name)
{
    // Tags out, then a scene release number in front.
    std::string text;
    int depth = 0;
    for (char c : plain_name(name))
    {
        if (c == '(' || c == '[')
            ++depth;
        else if ((c == ')' || c == ']') && depth > 0)
            --depth;
        else if (depth == 0)
            text += c;
    }
    while (!text.empty() && text.front() == ' ')
        text.erase(0, 1);
    if (text.size() > 7 && std::isdigit(static_cast<unsigned char>(text[0])) != 0 &&
        std::isdigit(static_cast<unsigned char>(text[1])) != 0 &&
        std::isdigit(static_cast<unsigned char>(text[2])) != 0 &&
        std::isdigit(static_cast<unsigned char>(text[3])) != 0 && text.compare(4, 3, " - ") == 0)
        text.erase(0, 7);
    // "Legend of Zelda, The - ..." and "The Legend of Zelda - ..." are one game.
    replace_all(text, ", the ", " ");
    if (text.size() >= 5 && text.compare(text.size() - 5, 5, ", the") == 0)
        text.erase(text.size() - 5);
    if (text.rfind("the ", 0) == 0)
        text.erase(0, 4);
    replace_all(text, "&", " and ");
    // The letters of every script: with those of English alone, all names
    // written in Japanese were one game.
    std::string key;
    for (std::size_t at = 0; at < text.size();)
    {
        const std::size_t start = at;
        if (is_letter(next_codepoint(text, &at)))
            key.append(text, start, at - start);
    }
    return key;
}

std::string match_art(std::string_view rom_file, const std::vector<std::string> &pictures)
{
    const std::string stem = stem_of(rom_file);
    std::string exact = thumbnail_name(stem) + ".png";
    if (std::find(pictures.begin(), pictures.end(), exact) != pictures.end())
        return exact;
    const std::string want = art_key(stem);
    if (want.empty())
        return "";
    std::vector<std::string> order = regions_of(stem);
    for (const char *region : kPreferred)
    {
        if (std::find(order.begin(), order.end(), region) == order.end())
            order.emplace_back(region);
    }
    const auto rank = [&](const std::string &picture)
    {
        std::size_t best = order.size();
        for (const std::string &region : regions_of(picture))
        {
            const auto at = std::find(order.begin(), order.end(), region);
            best = std::min(best, static_cast<std::size_t>(at - order.begin()));
        }
        // Fewer extra tags first: "(USA)" before "(USA) (Beta)".
        const auto tags = static_cast<std::size_t>(std::count(picture.begin(), picture.end(), '('));
        return std::make_tuple(best, tags, picture.size(), picture);
    };
    const std::string *chosen = nullptr;
    for (const std::string &picture : pictures)
    {
        if (art_key(stem_of(picture)) != want)
            continue;
        if (chosen == nullptr || rank(picture) < rank(*chosen))
            chosen = &picture;
    }
    return chosen == nullptr ? std::string() : *chosen;
}

std::string gametdb_platform(std::string_view system)
{
    if (system == "Nintendo - Wii U")
        return "wiiu";
    if (system == "Nintendo - Nintendo 3DS")
        return "3ds";
    if (system == "Nintendo - Nintendo DS")
        return "ds";
    if (system == "Nintendo - Switch")
        return "switch";
    return "";
}

namespace
{

// The regions to ask GameTDB in for an ID: the one it says (its fourth
// letter), then USA, Europe and Japan. Switch IDs say none.
std::vector<std::string> gametdb_regions(std::string_view platform, std::string_view id)
{
    std::vector<std::string> regions;
    if (id.size() >= 4 && platform != "switch")
    {
        switch (id[3])
        {
        case 'E':
            regions.emplace_back("US");
            break;
        case 'P':
            regions.emplace_back("EN");
            break;
        case 'J':
            regions.emplace_back("JA");
            break;
        case 'K':
            regions.emplace_back("KO");
            break;
        default:
            break;
        }
    }
    for (const char *region : {"US", "EN", "JA"})
    {
        if (std::find(regions.begin(), regions.end(), region) == regions.end())
            regions.emplace_back(region);
    }
    return regions;
}

} // namespace

std::string gametdb_full_platform(std::string_view system)
{
    // GameCube discs are in the Wii folder.
    if (system == "Nintendo - GameCube" || system == "Nintendo - Wii")
        return "wii";
    return gametdb_platform(system);
}

std::vector<std::string> gametdb_full_covers(std::string_view platform, std::string_view id)
{
    // The Wii folder's are PNG, the others' JPEG.
    const char *extension = platform == "wii" ? ".png" : ".jpg";
    std::vector<std::string> urls;
    const auto add = [&](const char *size, std::string_view region, std::string_view game)
    {
        urls.push_back("https://art.gametdb.com/" + std::string(platform) + "/" + size + "/" +
                       std::string(region) + "/" + std::string(game) + extension);
    };
    for (const char *size : {"coverfullHQ", "coverfull"})
    {
        for (const std::string &region : gametdb_regions(platform, id))
            add(size, region, id);
    }
    // The other regions' releases of the game: the fourth letter of an ID
    // is its region, and each is kept in its own folder. Switch IDs say none.
    struct Sibling
    {
        char letter;
        const char *region;
    };
    if (id.size() >= 4 && platform != "switch")
    {
        for (const char *size : {"coverfullHQ", "coverfull"})
        {
            for (const Sibling &sibling :
                 {Sibling{'E', "US"}, Sibling{'P', "EN"}, Sibling{'J', "JA"}})
            {
                if (id[3] == sibling.letter)
                    continue;
                std::string other(id);
                other[3] = sibling.letter;
                add(size, sibling.region, other);
            }
        }
    }
    return urls;
}

std::string gametdb_medium_platform(std::string_view system)
{
    return gametdb_full_platform(system);
}

std::vector<std::string> gametdb_media(std::string_view platform, std::string_view id)
{
    std::vector<std::string> urls;
    const auto add = [&](const char *kind)
    {
        for (const std::string &region : gametdb_regions(platform, id))
            urls.push_back("https://art.gametdb.com/" + std::string(platform) + "/" + kind + "/" +
                           region + "/" + std::string(id) + ".png");
    };
    // The Wii folder has discs, the Wii U's a larger size of them too, the
    // others have cartridges.
    if (platform == "wiiu")
        add("discM");
    add(platform == "wii" || platform == "wiiu" ? "disc" : "cart");
    return urls;
}

std::vector<std::string> gametdb_covers(std::string_view platform, std::string_view id)
{
    const std::vector<std::string> regions = gametdb_regions(platform, id);
    std::vector<std::string> urls;
    for (const char *size : {"coverHQ", "coverM"})
    {
        for (const std::string &region : regions)
            urls.push_back("https://art.gametdb.com/" + std::string(platform) + "/" + size + "/" +
                           region + "/" + std::string(id) + ".jpg");
    }
    return urls;
}

std::string gametdb_title_index(std::string_view xml)
{
    std::string index;
    std::string seen = "\n";
    std::size_t at = 0;
    while ((at = xml.find("<game name=\"", at)) != std::string_view::npos)
    {
        const std::size_t start = at + 12;
        const std::size_t quote = xml.find('"', start);
        const std::size_t end = xml.find("</game>", start);
        if (quote == std::string_view::npos || end == std::string_view::npos)
            break;
        at = end;
        // "The Legend of Zelda: Tears of the Kingdom (EN,FR,DE,...)": the
        // languages in brackets are not part of the title.
        std::string_view name = xml.substr(start, quote - start);
        if (const std::size_t bracket = name.rfind(" ("); bracket != std::string_view::npos)
            name = name.substr(0, bracket);
        const std::size_t id_at = xml.find("<id>", quote);
        if (id_at == std::string_view::npos || id_at > end)
            continue;
        const std::size_t id_end = xml.find("</id>", id_at);
        const std::string_view id = xml.substr(id_at + 4, id_end - id_at - 4);
        // The XML escapes &, quotes and apostrophes; art_key reads & as "and".
        std::string plain(name);
        replace_all(plain, "&amp;", "&");
        replace_all(plain, "&apos;", "'");
        replace_all(plain, "&#39;", "'");
        replace_all(plain, "&quot;", "\"");
        const std::string key = art_key(plain);
        if (key.empty() || id.empty() || id.size() > 16 ||
            seen.find("\n" + key + "\n") != std::string::npos)
            continue;
        seen += key + "\n";
        index += key + "\t" + std::string(id) + "\n";
    }
    return index;
}

std::string gametdb_id(std::string_view index, std::string_view name)
{
    const std::string key = art_key(name);
    if (key.empty())
        return "";
    const std::string line = "\n" + key + "\t";
    const std::string padded = "\n" + std::string(index);
    const std::size_t at = padded.find(line);
    if (at == std::string::npos)
        return "";
    const std::size_t start = at + line.size();
    const std::size_t end = padded.find('\n', start);
    return padded.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

std::string url_encode(std::string_view text)
{
    std::string out;
    for (char c : text)
    {
        const auto byte = static_cast<unsigned char>(c);
        if (std::isalnum(byte) != 0 || c == '-' || c == '_' || c == '.' || c == '~')
            out += c;
        else
        {
            char escaped[4];
            std::snprintf(escaped, sizeof(escaped), "%%%02X", byte);
            out += escaped;
        }
    }
    return out;
}

} // namespace hui::library
