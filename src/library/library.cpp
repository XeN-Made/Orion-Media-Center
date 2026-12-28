// ORION Media Center - The console's own library: what ShadowMountPlus can mount.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// ShadowMountPlus registers every child of its scan roots that carries title
// metadata: an unpacked folder (sce_sys/param.json on PS5, param.sfo on PS4)
// or a disk image (.ffpfsc, .ffpkg, ...). Reading the same places gives the
// app the library the home screen shows, without asking the system: a title's
// sandbox cannot open the system's app database, but ShadowMountPlus mounts
// /data and /mnt/ext0 into every title it launches.

#include "library/library.hpp"

#include "core/letters.hpp"
#include "core/save_file.hpp"
#include "library/art_match.hpp"
#include "library/emulators.hpp"
#include "library/json.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace hui::library
{

namespace
{

// Metadata files are small; anything larger is not one.
constexpr std::size_t kMaxMetadata = 256u << 10;

constexpr std::string_view kImageExtensions[] = {".ffpfsc", ".ffpkg", ".ffpfs", ".exfat"};

using Entry = save::DirectoryEntry;

// Children of a directory with hidden names (".upload" temporaries) left out.
std::vector<Entry> visible_entries(const std::string &path, save::ListingStats *stats = nullptr)
{
    std::vector<Entry> entries = save::list_directory(path, stats);
    std::erase_if(entries, [](const Entry &entry) { return entry.name.front() == '.'; });
    return entries;
}

std::int64_t modified_time(const std::string &path)
{
    struct stat info = {};
    return ::stat(path.c_str(), &info) == 0 ? static_cast<std::int64_t>(info.st_mtime) : 0;
}

bool file_exists(const std::string &path)
{
    struct stat info = {};
    return ::stat(path.c_str(), &info) == 0 && S_ISREG(info.st_mode);
}

bool ends_with(std::string_view text, std::string_view suffix)
{
    return text.size() >= suffix.size() &&
           std::equal(suffix.begin(), suffix.end(), text.end() - suffix.size(),
                      [](char a, char b)
                      {
                          return std::tolower(static_cast<unsigned char>(a)) ==
                                 std::tolower(static_cast<unsigned char>(b));
                      });
}

Platform platform_of(std::string_view id)
{
    if (id.substr(0, 4) == "PPSA")
        return Platform::ps5;
    if (id.substr(0, 4) == "CUSA")
        return Platform::ps4;
    return Platform::unknown;
}

std::string trim(std::string_view text)
{
    const auto is_space = [](char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; };
    while (!text.empty() && is_space(text.front()))
        text.remove_prefix(1);
    while (!text.empty() && is_space(text.back()))
        text.remove_suffix(1);
    return std::string(text);
}

// A name made of separators only ("-", "_", ".") says nothing.
bool has_letters(std::string_view text)
{
    for (std::size_t at = 0; at < text.size();)
    {
        if (is_letter(next_codepoint(text, &at)))
            return true;
    }
    return false;
}

// Whether a part of an image's name is only what tools write beside the ID:
// the folder a dump comes in ("PPSA01234-app0"), a version, a region, the kind
// of the image. One number alone may be a game's name.
bool is_tools_words(std::string_view text)
{
    constexpr std::string_view kApart = " -_.";
    constexpr std::string_view kWords[] = {"app", "app0",  "patch",  "patch0", "dump", "ps4", "ps5",
                                           "usa", "eur",   "jpn",    "asia",   "us",   "eu",  "jp",
                                           "uk",  "exfat", "ffpfsc", "ffpkg",  "ffpfs"};
    int numbers = 0;
    int others = 0;
    for (std::size_t at = text.find_first_not_of(kApart); at != std::string_view::npos;)
    {
        const std::size_t end = std::min(text.find_first_of(kApart, at), text.size());
        const std::string word = plain_name(text.substr(at, end - at));
        const std::size_t digits = word.starts_with('v') ? 1 : 0; // "v1.02"
        const bool number = word.size() > digits &&
                            word.find_first_not_of("0123456789", digits) == std::string::npos;
        if (!number && std::find(std::begin(kWords), std::end(kWords), word) == std::end(kWords))
            return false;
        ++(number && digits == 0 ? numbers : others);
        at = text.find_first_not_of(kApart, end);
    }
    return others > 0 || numbers > 1;
}

// The publisher's part of a content ID ("UP0001-PPSA01234_00-QUIETBAY00000001").
bool is_publisher(std::string_view text)
{
    return text.size() == 6 && text.find_first_not_of("0123456789", 2) == std::string_view::npos;
}

// A game's name on one line, with a blank for what ends one: some are written
// in two ("Harbour\nThe Long Night").
std::string on_one_line(std::string_view text)
{
    std::string name;
    for (const char c : text)
    {
        if (static_cast<unsigned char>(c) > 0x20)
            name += c;
        else if (!name.empty() && name.back() != ' ')
            name += ' ';
    }
    return trim(name);
}

std::uint32_t read_u32(std::string_view bytes, std::size_t at)
{
    return static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[at])) |
           static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[at + 1])) << 8 |
           static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[at + 2])) << 16 |
           static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[at + 3])) << 24;
}

std::uint16_t read_u16(std::string_view bytes, std::size_t at)
{
    return static_cast<std::uint16_t>(static_cast<unsigned char>(bytes[at]) |
                                      static_cast<unsigned char>(bytes[at + 1]) << 8);
}

// The cached icon with the largest size, then the latest stamp, for an ID.
std::string cached_icon(const std::vector<Entry> &cache, const std::string &directory,
                        std::string_view id)
{
    std::string best;
    long best_size = -1;
    long best_stamp = -1;
    for (const Entry &entry : cache)
    {
        const std::string_view name = entry.name;
        if (entry.directory || name.size() < id.size() + 1 || name.substr(0, id.size()) != id ||
            name[id.size()] != '-' || !ends_with(name, ".png"))
            continue;
        const char *fields = entry.name.c_str() + id.size() + 1;
        char *end = nullptr;
        const long size = std::strtol(fields, &end, 10);
        const long stamp = *end == '-' ? std::strtol(end + 1, nullptr, 10) : 0;
        if (size > best_size || (size == best_size && stamp > best_stamp))
        {
            best_size = size;
            best_stamp = stamp;
            best = directory + "/" + entry.name;
        }
    }
    return best;
}

} // namespace

bool is_title_id(std::string_view text)
{
    if (text.size() != 9)
        return false;
    for (std::size_t i = 0; i < 4; ++i)
    {
        if (text[i] < 'A' || text[i] > 'Z')
            return false;
    }
    for (std::size_t i = 4; i < 9; ++i)
    {
        if (text[i] < '0' || text[i] > '9')
            return false;
    }
    return true;
}

bool is_item_id(std::string_view text)
{
    if (is_title_id(text))
        return true;
    if (text.size() != 16 || (text.substr(0, 4) != "rom-" && text.substr(0, 4) != "elf-"))
        return false;
    return std::all_of(text.begin() + 4, text.end(),
                       [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

bool read_param_json(std::string_view text, Title *title)
{
    json::Value root;
    if (!json::parse(text, &root) || !root.is_object())
        return false;
    const std::string id = root["titleId"].string_or("");
    if (!is_title_id(id))
        return false;

    // The display name lives under the default language. English follows, and
    // then any other, where there is none or it cannot be read here: a
    // Japanese edition was a row of question marks, and had its English name
    // in the same file.
    const json::Value &languages = root["localizedParameters"];
    std::vector<std::string> names;
    const auto add = [&names](const json::Value &language)
    { names.push_back(on_one_line(language["titleName"].string_or(""))); };
    add(languages[languages["defaultLanguage"].string_or("en-US")]);
    add(languages["en-US"]);
    add(languages["en-GB"]);
    for (const auto &member : languages.members())
        add(member.second);
    const std::string name = name_to_show(names);

    title->id = id;
    title->name = name.empty() ? id : name;
    title->version = root["contentVersion"].string_or("");
    title->platform = Platform::ps5;
    title->homebrew = root["applicationDrmType"].string_or("") == "free";
    // 0 is the Games area and 65536 Media (docs/platform/CONFIGURATION.md).
    const double type = root["applicationCategoryType"].number_or(0.0);
    title->category = type == 0.0       ? Category::game
                      : type == 65536.0 ? Category::media
                                        : Category::app;
    return true;
}

bool read_param_sfo(std::string_view bytes, Title *title)
{
    // Header: magic "\0PSF", version, key table, data table, entry count;
    // then 16-byte entries: key offset, format, length, capacity, data offset.
    constexpr std::size_t kHeader = 20;
    constexpr std::size_t kEntry = 16;
    if (bytes.size() < kHeader || bytes.substr(0, 4) != std::string_view("\0PSF", 4))
        return false;
    const std::uint32_t keys = read_u32(bytes, 8);
    const std::uint32_t data = read_u32(bytes, 12);
    const std::uint32_t count = read_u32(bytes, 16);
    if (count > 256 || kHeader + std::size_t{count} * kEntry > bytes.size() ||
        keys > bytes.size() || data > bytes.size())
        return false;

    // TITLE is the name in the game's own language; TITLE_00 and on are those
    // in the console's, of which 01 is American and 18 British English.
    constexpr std::size_t kOwn = 0;
    constexpr std::size_t kAmerican = 1;
    constexpr std::size_t kBritish = 2;
    std::vector<std::string> names(3);
    std::string id;
    std::string category;
    std::string version;
    for (std::uint32_t i = 0; i < count; ++i)
    {
        const std::size_t at = kHeader + std::size_t{i} * kEntry;
        const std::size_t key_at = keys + read_u16(bytes, at);
        const std::uint16_t format = read_u16(bytes, at + 2);
        const std::size_t length = read_u32(bytes, at + 4);
        const std::size_t value_at = data + std::size_t{read_u32(bytes, at + 12)};
        if (key_at >= bytes.size() || value_at > bytes.size() || length > bytes.size() - value_at)
            continue;
        const std::string_view key_area = bytes.substr(key_at);
        const std::string_view key = key_area.substr(0, key_area.find('\0'));
        if (format != 0x0204 && format != 0x0004) // UTF-8 strings only
            continue;
        std::string_view value = bytes.substr(value_at, length);
        value = value.substr(0, value.find('\0'));
        if (key == "TITLE_ID")
            id = std::string(value);
        else if (key == "TITLE")
            names[kOwn] = on_one_line(value);
        else if (key == "TITLE_01")
            names[kAmerican] = on_one_line(value);
        else if (key == "TITLE_18")
            names[kBritish] = on_one_line(value);
        else if (key.size() == 8 && key.starts_with("TITLE_"))
            names.push_back(on_one_line(value));
        else if (key == "CATEGORY")
            category = std::string(value);
        else if (key == "APP_VER")
            version = std::string(value);
    }
    if (!is_title_id(id))
        return false;
    const std::string name = name_to_show(names);
    title->id = id;
    title->name = name.empty() ? id : name;
    title->version = version;
    title->platform = platform_of(id) == Platform::unknown ? Platform::ps4 : platform_of(id);
    // "gd" is an application in the Games area; everything else (patches,
    // system and media apps) is listed as an app.
    title->category = category == "gd" ? Category::game : Category::app;
    return true;
}

bool parse_image_name(std::string_view file_name, Title *title)
{
    std::string_view stem = file_name;
    bool known = false;
    for (std::string_view extension : kImageExtensions)
    {
        if (ends_with(stem, extension))
        {
            stem.remove_suffix(extension.size());
            known = true;
            break;
        }
    }
    if (!known)
        return false;

    // The ID may sit anywhere in a release name; take the first one.
    std::size_t at = std::string_view::npos;
    for (std::size_t i = 0; i + 9 <= stem.size(); ++i)
    {
        if (is_title_id(stem.substr(i, 9)) &&
            (i == 0 || !std::isalnum(static_cast<unsigned char>(stem[i - 1]))))
        {
            at = i;
            break;
        }
    }
    if (at == std::string_view::npos)
        return false;

    // Release names put the title before the ID; ShadowMountPlus's own naming
    // is "ID - Title". Separators around the name are dropped, and what is
    // left of brackets around the ID ("Title [", "] Title").
    const auto strip = [](std::string_view text)
    {
        constexpr std::string_view kBefore = " -_])";
        constexpr std::string_view kAfter = " -_[(";
        while (!text.empty() && kBefore.find(text.front()) != std::string_view::npos)
            text.remove_prefix(1);
        while (!text.empty() && kAfter.find(text.back()) != std::string_view::npos)
            text.remove_suffix(1);
        return text;
    };
    // A release group's tags go ("[SPSX]-", "(EUR)"), and a name written with
    // dots or underscores for spaces ("Planet.Zoo") gets its spaces back.
    const auto cleaned = [&strip](std::string_view part)
    {
        part = strip(part);
        const bool spaced = part.find(' ') != std::string_view::npos;
        std::string clean;
        for (std::size_t i = 0; i < part.size(); ++i)
        {
            const char close = part[i] == '[' ? ']' : part[i] == '(' ? ')' : '\0';
            if (const std::size_t end =
                    close != '\0' ? part.find(close, i) : std::string_view::npos;
                end != std::string_view::npos)
            {
                i = end;
                continue;
            }
            const char c = !spaced && (part[i] == '.' || part[i] == '_') ? ' ' : part[i];
            if (c != ' ' || (!clean.empty() && clean.back() != ' '))
                clean += c;
        }
        return std::string(strip(clean));
    };
    const auto names_it = [](const std::string &part)
    { return has_letters(part) && !is_tools_words(part); };
    const std::string before = cleaned(stem.substr(0, at));
    const std::string after = cleaned(stem.substr(at + 9));
    // What goes on with "_00-" is a content ID, and names nothing.
    const bool content_id = stem.substr(at + 9).starts_with("_00-");

    title->id = std::string(stem.substr(at, 9));
    if (names_it(before) && !(content_id && is_publisher(before)))
        title->name = before;
    else
        title->name = !content_id && names_it(after) ? after : title->id;
    title->platform = platform_of(title->id);
    title->category = Category::game;
    title->source = Source::image;
    return true;
}

std::string registered_line(const Title &title)
{
    std::string name = title.name;
    for (char &c : name)
    {
        if (c == '\t' || c == '\n' || c == '\r')
            c = ' ';
    }
    return title.id + "\t" + std::to_string(static_cast<int>(title.platform)) + "\t" +
           std::to_string(static_cast<int>(title.category)) + "\t" + (title.homebrew ? "1" : "0") +
           "\t" + name + "\n";
}

int merge_registered(Library &library, std::string_view cache, const std::string &icons,
                     const std::string &skip_id)
{
    int changed = 0;
    std::size_t start = 0;
    while (start < cache.size())
    {
        std::size_t end = cache.find('\n', start);
        if (end == std::string_view::npos)
            end = cache.size();
        const std::string_view line = cache.substr(start, end - start);
        start = end + 1;
        std::vector<std::string_view> fields;
        std::size_t at = 0;
        for (int i = 0; i < 4; ++i)
        {
            const std::size_t tab = line.find('\t', at);
            if (tab == std::string_view::npos)
                break;
            fields.push_back(line.substr(at, tab - at));
            at = tab + 1;
        }
        if (fields.size() != 4 || at >= line.size() || !is_title_id(fields[0]) ||
            fields[0] == skip_id)
            continue;
        const std::string id(fields[0]);
        const auto listed = std::find_if(library.titles.begin(), library.titles.end(),
                                         [&](const Title &t) { return t.id == id; });
        if (listed != library.titles.end())
        {
            // An image's name was read from its file name; the system's is
            // the game's own, and taken unless only the file's can be read. A
            // name the player gave it stays (apply_names keeps the one it came
            // with in own_name).
            const std::string_view registered = line.substr(at);
            std::string &name = listed->own_name.empty() ? listed->name : listed->own_name;
            if (listed->source == Source::image && name != registered && has_letters(registered) &&
                (can_be_read(registered) || !can_be_read(name)))
            {
                name = std::string(registered);
                ++changed;
            }
            continue;
        }
        const auto number = [](std::string_view text, int top)
        {
            const int value = text.size() == 1 ? text[0] - '0' : -1;
            return value >= 0 && value <= top ? value : -1;
        };
        const int platform = number(fields[1], static_cast<int>(Platform::unknown));
        const int category = number(fields[2], static_cast<int>(Category::app));
        if (platform < 0 || category < 0)
            continue;
        Title title;
        title.id = id;
        title.name = std::string(line.substr(at));
        title.platform = static_cast<Platform>(platform);
        title.category = static_cast<Category>(category);
        title.homebrew = fields[3] == "1";
        title.source = Source::installed;
        const std::string icon = icons + "/" + id + ".png";
        if (file_exists(icon))
            title.icon = icon;
        library.titles.push_back(std::move(title));
        ++changed;
    }
    return changed;
}

int apply_kinds(Library &library, const TitleNotes &labels)
{
    int changed = 0;
    for (Title &title : library.titles)
    {
        if (title.is_rom())
            continue; // a game for an emulator is its system's
        const std::string &label = labels.of(title.id);
        const bool game = label == "ps5" || label == "ps4";
        const bool wanted = game || label == "homebrew" || label == "media";
        if (!wanted && !title.kind_set)
            continue;
        if (!title.kind_set)
        {
            title.own_homebrew = title.homebrew;
            title.own_category = title.category;
        }
        const bool homebrew = wanted ? label == "homebrew" : title.own_homebrew;
        const Category category =
            !wanted ? title.own_category
            : game  ? Category::game
            : label == "media"
                ? Category::media
                : (title.own_category == Category::media ? Category::app : title.own_category);
        title.kind_set = wanted;
        if (title.homebrew != homebrew || title.category != category)
        {
            title.homebrew = homebrew;
            title.category = category;
            ++changed;
        }
    }
    return changed;
}

void add_icons(Library &library, const std::vector<NewIcon> &icons)
{
    std::unordered_map<std::string_view, const std::string *> files;
    for (const NewIcon &icon : icons)
    {
        if (!icon.worn)
            files.insert_or_assign(icon.id, &icon.path);
    }
    if (files.empty())
        return;
    for (Title &title : library.titles)
    {
        const auto file = title.icon.empty() ? files.find(title.id) : files.end();
        if (file != files.end())
            title.icon = *file->second;
    }
}

int apply_names(Library &library, const std::vector<std::pair<std::string, std::string>> &names)
{
    int changed = 0;
    for (const auto &[id, name] : names)
    {
        for (Title &title : library.titles)
        {
            if (title.id != id)
                continue;
            if (title.own_name.empty())
                title.own_name = title.name;
            const std::string &wanted = name.empty() ? title.own_name : name;
            if (title.name != wanted)
            {
                title.name = wanted;
                ++changed;
            }
        }
    }
    return changed;
}

namespace
{

// The player's pictures in a folder, found for a title by its ID, its name,
// the name it came with, or its game's file; case and punctuation aside
// (art_key). The folder is read once.
class PictureFolder
{
  public:
    explicit PictureFolder(const std::string &folder)
    {
        for (const save::DirectoryEntry &entry : save::list_directory(folder))
        {
            const std::size_t dot = entry.name.rfind('.');
            if (entry.directory || dot == std::string::npos || dot == 0)
                continue;
            std::string extension = entry.name.substr(dot + 1);
            for (char &c : extension)
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (extension != "png" && extension != "jpg" && extension != "jpeg")
                continue;
            const std::string stem = entry.name.substr(0, dot);
            const std::string path = folder + "/" + entry.name;
            exact_.emplace(stem, path);
            const std::string key = art_key(stem);
            if (!key.empty())
                folded_.emplace(key, path);
        }
    }

    std::string find(const Title &title) const
    {
        if (const auto found = exact_.find(title.id); found != exact_.end())
            return found->second;
        std::string picture = by_key(title.name);
        if (picture.empty())
            picture = by_key(title.own_name);
        if (picture.empty() && !title.rom.empty())
        {
            const std::size_t slash = title.rom.rfind('/');
            const std::string file = title.rom.substr(slash == std::string::npos ? 0 : slash + 1);
            picture = by_key(file.substr(0, file.rfind('.')));
        }
        return picture;
    }

  private:
    std::string by_key(const std::string &name) const
    {
        const auto found = folded_.find(art_key(name));
        return name.empty() || found == folded_.end() ? std::string() : found->second;
    }

    std::unordered_map<std::string, std::string> exact_;
    std::unordered_map<std::string, std::string> folded_;
};

} // namespace

namespace
{

// Whether two files are one picture: the same one, or one in the box art folder
// and its copy in the folder that is in use now (<folder>/<system>/<name>.png).
bool same_picture(std::string_view one, std::string_view other)
{
    const auto in_folder = [](std::string_view path)
    {
        const std::size_t name = path.rfind('/');
        const std::size_t system = name == 0 || name == std::string_view::npos
                                       ? std::string_view::npos
                                       : path.rfind('/', name - 1);
        return system == std::string_view::npos ? std::string_view() : path.substr(system);
    };
    const std::string_view inside = in_folder(one);
    return one == other || (!inside.empty() && inside == in_folder(other));
}

} // namespace

std::vector<Title> take_rom_pictures(const Library &library)
{
    std::vector<Title> held;
    for (const Title &title : library.titles)
    {
        if (title.is_rom() && (title.texture != 0 || title.sharp_texture != 0 ||
                               title.wide_texture != 0 || title.full_texture != 0))
            held.push_back(title);
    }
    return held;
}

std::vector<std::uint32_t> return_rom_pictures(Library &library, std::vector<Title> &held)
{
    std::unordered_map<std::string_view, Title *> by_id;
    by_id.reserve(held.size());
    for (Title &old : held)
        by_id.emplace(old.id, &old);
    for (Title &title : library.titles)
    {
        const auto found = title.is_rom() ? by_id.find(title.id) : by_id.end();
        if (found == by_id.end())
            continue;
        Title &old = *found->second;
        // Its cover, when the scan found the same picture for it or none.
        if (old.texture != 0 && (title.icon.empty() || same_picture(title.icon, old.icon)))
        {
            if (title.icon.empty())
                title.icon = old.icon;
            title.texture = std::exchange(old.texture, 0u);
            title.icon_width = old.icon_width;
            title.icon_height = old.icon_height;
            title.edge_colour = old.edge_colour;
            title.edge_known = old.edge_known;
            title.side_strip = old.side_strip;
            title.cover_seen = old.cover_seen;
        }
        // The sharp copy is of the same file.
        if (old.sharp_texture != 0 && same_picture(title.icon, old.icon))
        {
            title.sharp_texture = std::exchange(old.sharp_texture, 0u);
            title.sharp_width = old.sharp_width;
            title.sharp_height = old.sharp_height;
        }
        // The wide copy is kept by the title's ID alone.
        if (old.wide_texture != 0)
        {
            title.wide_texture = std::exchange(old.wide_texture, 0u);
            title.wide_width = old.wide_width;
            title.wide_height = old.wide_height;
        }
        // A record made afresh has no full cover yet: it takes the old
        // one's with its file, for attach_full_covers to compare against.
        if (old.full_texture != 0 && title.full_cover.empty())
        {
            title.full_cover = old.full_cover;
            title.full_texture = std::exchange(old.full_texture, 0u);
            title.full_width = old.full_width;
            title.full_height = old.full_height;
        }
    }
    std::vector<std::uint32_t> left;
    for (Title &old : held)
    {
        for (std::uint32_t *texture :
             {&old.texture, &old.sharp_texture, &old.wide_texture, &old.full_texture})
        {
            if (*texture != 0)
                left.push_back(std::exchange(*texture, 0u));
        }
    }
    return left;
}

std::vector<std::string> attach_full_covers(Library &library, const std::string &scans,
                                            const std::string &art_dir)
{
    const PictureFolder player(scans);
    // The downloaded ones, a folder per system, each listed once.
    std::unordered_map<std::string, std::unordered_set<std::string>> downloaded;
    const std::string full = art_dir + "/full";
    for (const save::DirectoryEntry &system : save::list_directory(full))
    {
        if (!system.directory)
            continue;
        std::unordered_set<std::string> &files = downloaded[system.name];
        for (const save::DirectoryEntry &entry : save::list_directory(full + "/" + system.name))
        {
            if (!entry.directory)
                files.insert(entry.name);
        }
    }
    std::vector<std::string> changed;
    for (Title &title : library.titles)
    {
        std::string picture = scans.empty() ? std::string() : player.find(title);
        if (picture.empty() && title.is_rom() && !art_dir.empty())
        {
            const auto system = downloaded.find(title.system);
            const std::string file = art_stem(title.rom) + ".png";
            if (system != downloaded.end() && system->second.count(file) != 0)
                picture = full + "/" + title.system + "/" + file;
        }
        // A console title's, from the art server: by its title ID.
        else if (picture.empty() && !art_dir.empty())
        {
            const auto console = downloaded.find(kConsoleFullCovers);
            if (console != downloaded.end() && console->second.count(title.id + ".png") != 0)
                picture = full + "/" + kConsoleFullCovers + "/" + title.id + ".png";
        }
        if (!same_picture(picture, title.full_cover))
            changed.push_back(title.id);
        title.full_cover = std::move(picture);
    }
    return changed;
}

std::vector<std::string> apply_custom_art(Library &library, const std::string &folder)
{
    const PictureFolder pictures(folder);
    std::vector<std::string> changed;
    for (Title &title : library.titles)
    {
        const std::string picture = pictures.find(title);
        if (!picture.empty() && title.icon != picture)
        {
            if (title.own_icon.empty())
                title.own_icon = title.icon.empty() ? std::string("-") : title.icon;
            title.icon = picture;
            changed.push_back(title.id);
        }
        else if (picture.empty() && !title.own_icon.empty())
        {
            // "-": it had no picture before the player's.
            title.icon = title.own_icon == "-" ? std::string() : title.own_icon;
            title.own_icon.clear();
            changed.push_back(title.id);
        }
    }
    return changed;
}

int prefer_saved_icons(Library &library, const std::string &folder)
{
    int found = 0;
    for (Title &title : library.titles)
    {
        // Under a picture of the player's it is the one the title came with.
        std::string &icon = title.own_icon.empty() ? title.icon : title.own_icon;
        const std::string saved = folder + "/" + title.id + ".png";
        if (title.is_rom() || icon == saved || !file_exists(saved))
            continue;
        icon = saved;
        ++found;
    }
    return found;
}

std::vector<std::string> icons_to_reload(const Library &library,
                                         const std::vector<std::string> &ids,
                                         const std::vector<std::string> &copied,
                                         const std::string &folder)
{
    const std::unordered_set<std::string> asked(ids.begin(), ids.end());
    const std::unordered_set<std::string> fresh(copied.begin(), copied.end());
    std::vector<std::string> reload;
    for (const Title &title : library.titles)
    {
        const std::string &icon = title.own_icon.empty() ? title.icon : title.own_icon;
        const std::string saved = folder + "/" + title.id + ".png";
        if (title.is_rom() || asked.count(title.id) == 0 ||
            (icon == saved && fresh.count(title.id) == 0) || !file_exists(saved))
            continue;
        reload.push_back(title.id);
    }
    return reload;
}

ScanOptions console_defaults()
{
    // ShadowMountPlus's built-in list: its README, "Game locations and
    // scanning". A game it mounts from any of them must be listed here too.
    ScanOptions options;
    options.roots = {"/data/homebrew", "/data/etaHEN/games"};
    std::vector<std::string> drives;
    drives.reserve(10);
    for (int usb = 0; usb < 8; ++usb)
        drives.push_back("/mnt/usb" + std::to_string(usb));
    drives.emplace_back("/mnt/ext0");
    drives.emplace_back("/mnt/ext1");
    for (const std::string &drive : drives)
    {
        options.roots.push_back(drive + "/homebrew");
        options.roots.push_back(drive + "/etaHEN/games");
    }
    // The drives' own roots last: a game copied straight onto one.
    options.roots.insert(options.roots.end(), drives.begin(), drives.end());
    options.icon_cache = "/data/shadowmount/icon-cache";
    return options;
}

namespace
{

std::string_view trimmed(std::string_view text)
{
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front())) != 0)
        text.remove_prefix(1);
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back())) != 0)
        text.remove_suffix(1);
    return text;
}

// A folder as ORION lists it: absolute, no trailing slash.
std::string clean_folder(std::string_view text)
{
    std::string folder(trimmed(text));
    if (folder.size() >= 2 && folder.front() == '"' && folder.back() == '"')
        folder = folder.substr(1, folder.size() - 2);
    while (folder.size() > 1 && folder.back() == '/')
        folder.pop_back();
    return folder.empty() || folder.front() != '/' ? std::string() : folder;
}

bool truthy(std::string_view value)
{
    return value == "1" || value == "true" || value == "yes" || value == "on";
}

} // namespace

void follow_shadowmount(ScanOptions *options, std::string_view config, std::string_view manual)
{
    std::vector<std::string> paths;
    int depth = 0;
    std::string section;
    std::size_t at = 0;
    while (at < config.size())
    {
        std::size_t end = config.find('\n', at);
        if (end == std::string_view::npos)
            end = config.size();
        const std::string_view line = trimmed(config.substr(at, end - at));
        at = end + 1;
        if (line.empty() || line.front() == '#' || line.front() == ';')
            continue;
        if (line.front() == '[')
        {
            section = std::string(trimmed(line.substr(1, line.find(']') - 1)));
            continue;
        }
        const std::size_t equals = line.find('=');
        if (equals == std::string_view::npos)
            continue;
        const std::string_view key = trimmed(line.substr(0, equals));
        const std::string_view value = trimmed(line.substr(equals + 1));
        // Version 2 keeps them in [scan]; the older file, anywhere.
        const bool scan = section == "scan";
        if ((scan && key == "path") || key == "scanpath")
        {
            if (std::string folder = clean_folder(value); !folder.empty() && paths.size() < 64)
                paths.push_back(std::move(folder));
        }
        else if ((scan && key == "depth") || key == "scan_depth")
            depth = std::atoi(std::string(value).c_str());
        else if (key == "recursive_scan" && truthy(value))
            depth = 2;
    }
    if (!paths.empty())
        options->roots = std::move(paths);
    if (depth >= 1)
        options->depth = std::min(depth, 2);

    at = 0;
    while (at < manual.size())
    {
        std::size_t end = manual.find('\n', at);
        if (end == std::string_view::npos)
            end = manual.size();
        const std::string_view line = trimmed(manual.substr(at, end - at));
        at = end + 1;
        if (line.empty() || line.front() == '#')
            continue;
        if (std::string folder = clean_folder(line);
            !folder.empty() && options->titles.size() < 256)
            options->titles.push_back(std::move(folder));
    }
}

std::vector<Title> scan(const ScanOptions &options)
{
    std::vector<Title> titles;
    std::vector<Title> images;
    const auto known = [&](const std::string &id)
    {
        if (std::find(options.exclude.begin(), options.exclude.end(), id) != options.exclude.end())
            return true;
        return std::any_of(titles.begin(), titles.end(),
                           [&](const Title &title) { return title.id == id; });
    };

    // A folder with its metadata is a title; true when it was one (listed
    // now, or already).
    const auto add_folder = [&](const std::string &path)
    {
        Title title;
        std::string metadata;
        const bool json = save::read_file(path + "/sce_sys/param.json", &metadata, kMaxMetadata);
        if (!(json ? read_param_json(metadata, &title)
                   : save::read_file(path + "/sce_sys/param.sfo", &metadata, kMaxMetadata) &&
                         read_param_sfo(metadata, &title)))
            return false;
        if (known(title.id))
            return true;
        title.source = Source::folder;
        title.path = path;
        title.added = modified_time(path);
        if (file_exists(path + "/sce_sys/icon0.png"))
            title.icon = path + "/sce_sys/icon0.png";
        titles.push_back(std::move(title));
        return true;
    };
    const auto add_image = [&](const std::string &path, const std::string &name)
    {
        Title title;
        if (!parse_image_name(name, &title))
            return;
        title.path = path;
        title.added = modified_time(path);
        images.push_back(std::move(title));
    };
    // The games in a folder; at depth 2, in the folders in it too.
    const auto look_in =
        [&](const std::string &folder, const std::vector<Entry> &entries, bool deeper)
    {
        for (const Entry &entry : entries)
        {
            const std::string path = folder + "/" + entry.name;
            if (!entry.directory)
                add_image(path, entry.name);
            else if (!add_folder(path) && deeper)
            {
                for (const Entry &inner : visible_entries(path))
                {
                    const std::string inside = path + "/" + inner.name;
                    if (inner.directory)
                        add_folder(inside);
                    else
                        add_image(inside, inner.name);
                }
            }
        }
    };

    for (const std::string &root : options.roots)
    {
        save::ListingStats stats;
        const std::vector<Entry> entries = visible_entries(root, &stats);
        const std::size_t before = titles.size() + images.size();
        look_in(root, entries, options.depth >= 2);
        if (options.report != nullptr)
        {
            // Every root gets a line, so a folder that comes back empty says why.
            char line[256];
            if (stats.open_error != 0)
                std::snprintf(line, sizeof(line), "%s: cannot open (errno %d)", root.c_str(),
                              stats.open_error);
            else
                std::snprintf(line, sizeof(line),
                              "%s: %zu entries, %zu titles (reads %d, records %d, empty %d, "
                              "read errno %d, stat failures %d errno %d)",
                              root.c_str(), entries.size(), titles.size() + images.size() - before,
                              stats.reads, stats.records, stats.empty_records, stats.read_error,
                              stats.stat_failures, stats.stat_error);
            options.report->push_back(line);
        }
    }

    // The games listed one by one, wherever they are.
    for (const std::string &single : options.titles)
    {
        struct stat info = {};
        if (::stat(single.c_str(), &info) != 0)
            continue;
        if (S_ISDIR(info.st_mode))
            add_folder(single);
        else
            add_image(single, single.substr(single.rfind('/') + 1));
    }

    // Images last, so a folder of the same title is the one listed.
    const std::vector<Entry> cache = visible_entries(options.icon_cache);
    for (Title &image : images)
    {
        if (known(image.id))
            continue;
        image.icon = cached_icon(cache, options.icon_cache, image.id);
        titles.push_back(std::move(image));
    }
    // Folder titles without an icon of their own may still have a cached one.
    for (Title &title : titles)
    {
        if (title.icon.empty())
            title.icon = cached_icon(cache, options.icon_cache, title.id);
    }

    std::sort(titles.begin(), titles.end(),
              [](const Title &a, const Title &b)
              {
                  const std::string first = plain_name(a.name);
                  const std::string second = plain_name(b.name);
                  return first != second ? first < second : a.id < b.id;
              });
    return titles;
}

std::vector<std::string> add_titles(Library &library, const std::vector<std::string> &paths,
                                    const std::string &icon_cache)
{
    ScanOptions options;
    options.titles = paths;
    options.icon_cache = icon_cache;
    if (!library.self_id.empty())
        options.exclude.push_back(library.self_id);
    std::vector<std::string> joined;
    for (Title &title : scan(options))
    {
        const auto listed = std::find_if(library.titles.begin(), library.titles.end(),
                                         [&](const Title &t) { return t.id == title.id; });
        struct stat info = {};
        if (listed != library.titles.end() && !listed->path.empty() &&
            ::stat(listed->path.c_str(), &info) == 0)
            continue;
        joined.push_back(title.id);
        if (listed == library.titles.end())
        {
            library.titles.push_back(std::move(title));
            continue;
        }
        // What the player calls it, labelled it and chose for it stays; what
        // it came with is what lies there now. (An image's name is a guess at
        // its file name: the one listed is as good or better.)
        std::string &name = listed->own_name.empty() ? listed->name : listed->own_name;
        std::string &icon = listed->own_icon.empty() ? listed->icon : listed->own_icon;
        if (title.source == Source::folder)
            name = std::move(title.name);
        if (!title.icon.empty() && !file_exists(icon))
            icon = std::move(title.icon);
        if (!title.version.empty())
            listed->version = std::move(title.version);
        listed->source = title.source;
        listed->path = std::move(title.path);
        listed->added = title.added;
    }
    return joined;
}

std::string title_id_at(const std::string &path)
{
    ScanOptions options;
    options.titles = {path};
    const std::vector<Title> found = scan(options);
    return found.empty() ? std::string() : found.front().id;
}

std::vector<Title> scan_payloads(const std::vector<std::string> &folders)
{
    std::vector<Title> found;
    for (const std::string &folder : folders)
    {
        const std::vector<save::DirectoryEntry> entries = save::list_directory(folder);
        const auto has = [&](const std::string &name)
        {
            return std::any_of(entries.begin(), entries.end(), [&](const save::DirectoryEntry &e)
                               { return !e.directory && e.name == name; });
        };
        for (const save::DirectoryEntry &entry : entries)
        {
            const std::size_t dot = entry.name.rfind('.');
            if (entry.directory || dot == std::string::npos || dot == 0)
                continue;
            std::string extension = entry.name.substr(dot + 1);
            for (char &c : extension)
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (extension != "elf")
                continue;
            Title title;
            title.path = folder + "/" + entry.name;
            // Its ID by its path, as an emulated game's is.
            std::uint64_t hash = 1469598103934665603ull;
            for (const char c : title.path)
                hash = (hash ^ static_cast<unsigned char>(c)) * 1099511628211ull;
            char id[24];
            std::snprintf(id, sizeof(id), "elf-%012llx",
                          static_cast<unsigned long long>(hash & 0xffffffffffffull));
            title.id = id;
            if (std::any_of(found.begin(), found.end(),
                            [&](const Title &t) { return t.id == title.id; }))
                continue;
            const std::string stem = entry.name.substr(0, dot);
            for (const char c : stem)
                title.name += c == '_' ? ' ' : c;
            for (const char *kind : {".png", ".jpg", ".jpeg"})
            {
                if (title.icon.empty() && has(stem + kind))
                    title.icon = folder + "/" + stem + kind;
            }
            title.category = Category::app;
            title.homebrew = true;
            title.source = Source::payload;
            struct stat info = {};
            if (::stat(title.path.c_str(), &info) == 0)
                title.added = static_cast<std::int64_t>(info.st_mtime);
            found.push_back(std::move(title));
        }
    }
    return found;
}

Shelf shelf_of(const Title &title)
{
    if (title.category == Category::media)
        return Shelf::media;
    // Retail titles are PPSA (PS5) or CUSA (PS4). Tools a payload installs
    // as a tile (PSUP00001, PLDM00001, WKAL00001...) often declare no DRM
    // type at all, so their ID is what tells them from games.
    const bool retail_id =
        !is_title_id(title.id) || title.id.rfind("PPSA", 0) == 0 || title.id.rfind("CUSA", 0) == 0;
    return title.homebrew || !retail_id ? Shelf::homebrew : Shelf::games;
}

const char *category_name(Category category)
{
    switch (category)
    {
    case Category::game:
        return "Game";
    case Category::media:
        return "Media";
    case Category::app:
        return "App";
    }
    return "App";
}

const char *platform_name(Platform platform)
{
    switch (platform)
    {
    case Platform::ps5:
        return "PS5";
    case Platform::ps4:
        return "PS4";
    case Platform::unknown:
        return "";
    }
    return "";
}

} // namespace hui::library
