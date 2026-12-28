// ORION Media Center - A game's files: a sheet with its tracks, a list of discs, a whole folder.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/game_files.hpp"

#include "core/save_file.hpp"
#include "library/emulators.hpp"
#include "library/file_names.hpp"
#include "library/game_set.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <iterator>
#include <memory>
#include <unordered_map>
#include <utility>

#include <sys/stat.h>
#include <unistd.h>

namespace hui::library
{

namespace
{

constexpr std::size_t kMostNames = 1000; // a disc has 99 tracks at most
constexpr int kMostSheetsRead = 200;     // of one folder: seconds, on a hard disk

// The next word of a line, from *at on: in quotes ("Quiet Bay (Track 1).bin")
// or bare. Empty at the line's end.
std::string next_word(std::string_view line, std::size_t *at)
{
    while (*at < line.size() && (line[*at] == ' ' || line[*at] == '\t'))
        ++*at;
    if (*at >= line.size())
        return "";
    if (line[*at] == '"')
    {
        const std::size_t open = *at + 1;
        const std::size_t close = line.find('"', open);
        *at = close == std::string_view::npos ? line.size() : close + 1;
        return close == std::string_view::npos ? std::string()
                                               : std::string(line.substr(open, close - open));
    }
    const std::size_t start = *at;
    while (*at < line.size() && line[*at] != ' ' && line[*at] != '\t')
        ++*at;
    return std::string(line.substr(start, *at - start));
}

// A name as it is written in a sheet, from the sheet's folder on.
std::string from_here(std::string name)
{
    const bool pc = (name.size() > 2 && name[1] == ':' &&
                     std::isalpha(static_cast<unsigned char>(name[0])) != 0) ||
                    name.rfind("\\\\", 0) == 0;
    std::replace(name.begin(), name.end(), '\\', '/');
    if (pc)
        name.erase(0, name.rfind('/') + 1);
    while (name.rfind("./", 0) == 0)
        name.erase(0, 2);
    return name == "." || name == ".." || name.empty() || name.back() == '/' ? std::string() : name;
}

// The ending of a file that goes by a sheet's name: in capitals where the
// sheet's is, as the emulators look for it.
std::string like(std::string_view sheet, const char *ending)
{
    std::string out = ending;
    const std::string_view its = sheet.substr(sheet.size() - 3);
    for (std::size_t i = 0; i < 3; ++i)
    {
        if (std::isupper(static_cast<unsigned char>(its[i])) != 0)
            out[i] = static_cast<char>(std::toupper(static_cast<unsigned char>(out[i])));
    }
    return out;
}

// What a sheet or a list names, read from its file. None where that cannot
// be read.
std::vector<NamedFile> names_in(const std::string &file)
{
    const std::string ext = extension_of(file);
    std::string text;
    if ((ext == "cue" || ext == "gdi" || ext == "m3u") &&
        !save::read_file(file, &text, kSheetLimit))
        return {};
    return files_named(file, text);
}

// What a disc's tracks and images are called. Not a .chd or a .pbp, which are
// whole discs by themselves.
bool is_track(std::string_view file)
{
    constexpr std::string_view kEndings[] = {"bin", "img", "iso", "raw",  "wav", "mp3",
                                             "ogg", "ape", "mdf", "flac", "sub"};
    return std::find(std::begin(kEndings), std::end(kEndings), extension_of(file)) !=
           std::end(kEndings);
}

// Whether a stem in lower case ends with a track's number: "quiet bay (track
// 2)", "quiet bay [track 02]", "quiet bay - track 2", "track02". *disc is what
// comes before it.
bool ends_with_track(std::string_view stem, std::string_view *disc)
{
    const char last = stem.empty() ? '\0' : stem.back();
    const char open = last == ')' ? '(' : last == ']' ? '[' : '\0';
    if (open != '\0')
        stem.remove_suffix(1);
    const auto drop = [&stem](const auto &wanted)
    {
        const std::size_t before = stem.size();
        while (!stem.empty() && wanted(static_cast<unsigned char>(stem.back())))
            stem.remove_suffix(1);
        return stem.size() != before;
    };
    const auto between = [](unsigned char c)
    { return c == ' ' || c == '_' || c == '-' || c == '.'; };
    if (!drop([](unsigned char c) { return std::isdigit(c) != 0; }))
        return false;
    drop(between);
    constexpr std::string_view kWord = "track";
    if (!stem.ends_with(kWord))
        return false;
    stem.remove_suffix(kWord.size());
    if (open != '\0')
    {
        if (stem.empty() || stem.back() != open)
            return false;
        stem.remove_suffix(1);
    }
    // The end of a longer word is no track: "Soundtrack 2".
    else if (!stem.empty() && !between(static_cast<unsigned char>(stem.back())))
        return false;
    drop(between);
    *disc = stem;
    return true;
}

// The files of a folder by their names in lower case: a sheet made on
// Windows may spell a name in another case than the file has, and some
// drives do not tell case apart at all.
class FilesHere
{
  public:
    explicit FilesHere(const std::string &folder)
        : entries_(save::list_directory(folder.empty() ? "." : folder))
    {
        for (const save::DirectoryEntry &entry : entries_)
        {
            if (!entry.directory)
                by_name_[lower(entry.name)].push_back(&entry.name);
        }
    }
    const std::vector<save::DirectoryEntry> &entries() const
    {
        return entries_;
    }
    bool has(const std::string &name) const
    {
        return by_name_.count(lower(name)) != 0;
    }
    // The file that a name means: the one spelled so, else the only one that
    // differs in case alone; of two such, which it is cannot be told. Empty
    // where there is none.
    std::string find(const std::string &name) const
    {
        const auto alike = by_name_.find(lower(name));
        if (alike == by_name_.end())
            return "";
        for (const std::string *one : alike->second)
        {
            if (*one == name)
                return name;
        }
        return alike->second.size() == 1 ? *alike->second.front() : std::string();
    }

  private:
    std::vector<save::DirectoryEntry> entries_;
    std::unordered_map<std::string, std::vector<const std::string *>> by_name_;
};

// The image that has a .cue's own name.
std::string own_image(const FilesHere &here, std::string_view sheet)
{
    if (extension_of(sheet) != "cue")
        return "";
    const std::string stem(stem_of(sheet));
    for (const char *ending : {".bin", ".img", ".iso"})
    {
        if (std::string name = here.find(stem + ending); !name.empty())
            return name;
    }
    return "";
}

// 0 for what is no file.
std::uint64_t bytes_of(const std::string &path)
{
    struct stat info = {};
    return ::stat(path.c_str(), &info) == 0 && S_ISREG(info.st_mode)
               ? static_cast<std::uint64_t>(info.st_size)
               : 0;
}

// Where a name in a sheet is, whose folder ends in a slash.
std::string place_of(const std::string &folder, const std::string &name)
{
    return name.front() == '/' ? name : folder + name;
}

// A link is no file of the game's: what it points at is somewhere else. (A
// console may refuse lstat to an app in its sandbox. Nothing went with a sheet
// then: only the sheet was deleted, and the disc stayed on the drive.)
bool is_own_file(const std::string &path)
{
    struct stat info = {};
    return (::lstat(path.c_str(), &info) == 0 || ::stat(path.c_str(), &info) == 0) &&
           S_ISREG(info.st_mode);
}

// The files there are of those that a sheet or a list names, and of those
// that they name: all the discs of a list, then their tracks. Not `without`,
// nor what only that one names.
std::vector<std::string> all_named(const std::string &file, const std::string &without)
{
    std::vector<std::string> files = {file};
    for (std::size_t at = 0; at < files.size() && files.size() < kMostNames; ++at)
    {
        const std::string from = files[at]; // a copy: the list grows
        if (!in_several_files(from))
            continue;
        const std::string folder(folder_of(from));
        const auto add = [&](const std::string &path)
        {
            if (path == without || !is_own_file(path))
                return false;
            if (std::find(files.begin(), files.end(), path) == files.end())
                files.push_back(path);
            return true;
        };
        const std::vector<NamedFile> names = names_in(from);
        bool lost = names.empty();
        for (const NamedFile &named : names)
        {
            if (!stays_below(named.name) || !add(folder + named.name))
                lost = lost || named.needed;
        }
        if (const std::string image =
                lost ? own_image(FilesHere(folder), file_of(from)) : std::string();
            !image.empty())
            add(folder + image);
    }
    files.erase(files.begin());
    return files;
}

// What ORION fetched for a game that is a folder on its server, as far as it is
// there still. Nothing for any other list.
std::vector<std::string> files_of_set(const std::string &file)
{
    const std::shared_ptr<const GameSet> set = read_set(file);
    if (set == nullptr)
        return {};
    std::vector<std::string> files = set_files(file, *set);
    std::erase_if(files, [](const std::string &one) { return !is_own_file(one); });
    return files;
}

// How large a sheet is with what it names, and any other file by itself.
std::uint64_t disc_bytes(const std::string &file)
{
    std::uint64_t bytes = bytes_of(file);
    if (bytes == 0 || !is_sheet(file))
        return bytes;
    const std::string folder(folder_of(file));
    std::vector<std::string> lost;
    for (const NamedFile &named : names_in(file))
    {
        const std::uint64_t more = bytes_of(place_of(folder, named.name));
        bytes += more;
        if (more == 0)
            lost.push_back(named.name);
    }
    if (lost.empty())
        return bytes;
    // Names that are spelled in another case than their files.
    const FilesHere here(folder);
    bool found = false;
    for (const std::string &name : lost)
    {
        if (const std::string alike = here.find(name); !alike.empty())
        {
            bytes += bytes_of(folder + alike);
            found = true;
        }
    }
    if (const std::string image = found ? std::string() : own_image(here, file_of(file));
        !image.empty())
        bytes += bytes_of(folder + image);
    return bytes;
}

} // namespace

bool is_sheet(std::string_view file)
{
    const std::string ext = extension_of(file);
    return ext == "cue" || ext == "gdi" || ext == "ccd" || ext == "mds";
}

bool in_several_files(std::string_view file)
{
    return is_sheet(file) || extension_of(file) == "m3u";
}

std::vector<NamedFile> files_named(std::string_view file, std::string_view text)
{
    const std::string ext = extension_of(file);
    const std::string stem(stem_of(file_of(file)));
    if (ext == "ccd")
        return {{stem + "." + like(file, "img"), true}, {stem + "." + like(file, "sub"), false}};
    if (ext == "mds")
        return {{stem + "." + like(file, "mdf"), true}};
    std::vector<NamedFile> files;
    if (ext != "cue" && ext != "gdi" && ext != "m3u")
        return files;
    if (text.rfind("\xEF\xBB\xBF", 0) == 0)
        text.remove_prefix(3); // the mark a Windows editor saves a sheet with
    while (!text.empty() && files.size() < kMostNames)
    {
        const std::size_t end = text.find('\n');
        std::string_view line = text.substr(0, end);
        text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
        if (!line.empty() && line.back() == '\r')
            line.remove_suffix(1);
        std::size_t at = 0;
        std::string name;
        if (ext == "m3u")
        {
            // A disc a line, with the name RetroArch shows for it behind a
            // bar; what begins with # is a remark.
            name = trim(line.substr(0, line.find('|')));
            if (!name.empty() && name.front() == '#')
                name.clear();
        }
        else if (ext == "gdi")
        {
            // 1 0 4 2352 track01.bin 0: the fifth word.
            for (int word = 0; word < 5; ++word)
                name = next_word(line, &at);
        }
        else if (lower(next_word(line, &at)) == "file") // FILE "Quiet Bay.bin" BINARY
            name = next_word(line, &at);
        name = from_here(std::move(name));
        if (!name.empty() && std::none_of(files.begin(), files.end(),
                                          [&](const NamedFile &one) { return one.name == name; }))
            files.push_back({std::move(name), true});
    }
    return files;
}

bool stays_below(std::string_view name)
{
    return !name.empty() && name.front() != '/' && !save::goes_up(name);
}

std::vector<int>
sheets_of_tracks(const std::vector<std::string> &names,
                 const std::function<bool(std::size_t file, std::size_t sheet)> &fits,
                 const std::function<std::string(const std::string &sheet)> &read)
{
    std::vector<int> sheet_of(names.size(), -1);
    const auto by_name = [&names](std::size_t a, std::size_t b) { return names[a] < names[b]; };
    std::unordered_map<std::string, std::vector<std::size_t>> sheets; // by their stems
    for (std::size_t i = 0; i < names.size(); ++i)
    {
        if (is_sheet(names[i]))
            sheets[lower(stem_of(names[i]))].push_back(i);
    }
    if (sheets.empty())
        return sheet_of;
    // Of two sheets of one disc the first in the alphabet: the one that is
    // kept where a game is listed once (keep_best_versions).
    for (auto &[stem, places] : sheets)
        std::sort(places.begin(), places.end(), by_name);
    std::vector<bool> has_files(names.size(), false);
    const auto goes_with = [&](std::size_t file, const std::string &stem)
    {
        const auto at = sheets.find(stem);
        if (at == sheets.end())
            return false;
        for (const std::size_t sheet : at->second)
        {
            has_files[sheet] = true;
            if (sheet_of[file] < 0 && fits(file, sheet))
                sheet_of[file] = static_cast<int>(sheet);
        }
        return true;
    };
    std::vector<std::size_t> open; // the files that no name explains
    for (std::size_t i = 0; i < names.size(); ++i)
    {
        if (!is_track(names[i]))
            continue;
        const std::string stem = lower(stem_of(names[i]));
        std::string_view disc;
        if (!goes_with(i, stem) &&
            (!ends_with_track(stem, &disc) || !goes_with(i, std::string(disc))))
            open.push_back(i);
    }
    if (open.empty())
        return sheet_of;
    std::vector<std::size_t> lone; // the sheets that have no file yet
    for (const auto &[stem, places] : sheets)
        std::copy_if(places.begin(), places.end(), std::back_inserter(lone),
                     [&](std::size_t sheet) { return !has_files[sheet]; });
    std::sort(lone.begin(), lone.end(), by_name);
    if (!read)
    {
        for (const std::size_t file : open)
        {
            const std::string stem = lower(stem_of(names[file]));
            std::string_view disc;
            if (!ends_with_track(stem, &disc))
                continue;
            const std::string game = disc.empty() ? std::string() : rom_display_name(names[file]);
            for (const std::size_t sheet : lone)
            {
                if ((game.empty() || lower(game) == lower(rom_display_name(names[sheet]))) &&
                    fits(file, sheet))
                {
                    sheet_of[file] = static_cast<int>(sheet);
                    break;
                }
            }
        }
        return sheet_of;
    }
    std::unordered_map<std::string, std::vector<std::size_t>> left;
    for (const std::size_t file : open)
        left[lower(names[file])].push_back(file);
    int reads = 0;
    for (const std::size_t sheet : lone)
    {
        if (left.empty() || ++reads > kMostSheetsRead)
            break;
        for (const NamedFile &named : files_named(names[sheet], read(names[sheet])))
        {
            const auto at = left.find(lower(named.name));
            if (at == left.end())
                continue;
            for (const std::size_t file : at->second)
            {
                if (fits(file, sheet))
                    sheet_of[file] = static_cast<int>(sheet);
            }
            left.erase(at);
        }
    }
    return sheet_of;
}

std::vector<std::string> companion_files(const std::string &file)
{
    if (extension_of(file) == "m3u")
        return files_of_set(file);
    const std::string folder(folder_of(file));
    const std::string own(file_of(file));
    if (!is_sheet(own))
        return {};
    const FilesHere here(folder);
    const auto claims = [&](const std::string &sheet)
    {
        std::vector<NamedFile> files = names_in(folder + sheet);
        std::erase_if(files, [](const NamedFile &named)
                      { return named.name.find('/') != std::string::npos; });
        return files;
    };
    std::vector<std::string> mine; // as the sheet names them
    const auto add = [&](const std::string &name)
    {
        if (std::none_of(mine.begin(), mine.end(),
                         [&](const std::string &other) { return lower(other) == lower(name); }))
            mine.push_back(name);
    };
    bool lost = false;
    for (const NamedFile &named : claims(own))
    {
        if (lower(named.name) == lower(own))
            continue;
        if (here.has(named.name))
            add(named.name);
        else
            lost = lost || named.needed;
    }
    if (const std::string image = lost ? own_image(here, own) : std::string(); !image.empty())
        add(image);
    // What another sheet here names too stays: it is that game's as well (a
    // disc dumped with both a .ccd and a .cue has one image for the two).
    for (const save::DirectoryEntry &entry : here.entries())
    {
        if (mine.empty())
            break;
        if (entry.directory || entry.name == own || !is_sheet(entry.name))
            continue;
        for (const NamedFile &shared : claims(entry.name))
            std::erase_if(mine, [&](const std::string &name)
                          { return lower(name) == lower(shared.name); });
    }
    std::vector<std::string> files;
    for (const std::string &name : mine)
    {
        const std::string found = here.find(name);
        if (found.empty())
            continue;
        const std::string path = folder + found;
        if (is_own_file(path))
            files.push_back(path);
    }
    return files;
}

std::vector<std::string> copied_with(const std::string &file)
{
    if (std::vector<std::string> own = files_of_set(file); !own.empty())
        return own;
    std::vector<std::string> files = all_named(file, "");
    if (files.empty())
        return files;
    const std::string folder(folder_of(file));
    for (const save::DirectoryEntry &entry : save::list_directory(folder))
    {
        const std::string other = folder + entry.name;
        if (entry.directory || other == file || !in_several_files(entry.name) ||
            std::find(files.begin(), files.end(), other) != files.end())
            continue;
        // A list with this disc in it claims the tracks only through it.
        for (const std::string &shared : all_named(other, file))
            std::erase(files, shared);
    }
    return files;
}

std::string image_beside(const std::string &sheet)
{
    std::string text;
    if (extension_of(sheet) != "cue" || !save::read_file(sheet, &text, kSheetLimit))
        return "";
    const std::string folder(folder_of(sheet));
    const std::vector<NamedFile> files = files_named(sheet, text);
    if (!files.empty() &&
        std::all_of(files.begin(), files.end(), [&](const NamedFile &named)
                    { return !named.needed || bytes_of(place_of(folder, named.name)) > 0; }))
        return "";
    const std::string image = own_image(FilesHere(folder), file_of(sheet));
    return image.empty() ? image : folder + image;
}

std::string game_folder(const std::string &file)
{
    const std::size_t slash = file.rfind('/');
    if (slash == std::string::npos || slash == 0)
        return "";
    std::string folder = file.substr(0, slash);
    const std::string name = lower(file.substr(slash + 1));
    const std::string in = lower(folder.substr(folder.rfind('/') + 1));
    const std::string ext = extension_of(name);
    const auto up = [&folder]()
    {
        const std::size_t above = folder.rfind('/');
        folder.erase(above == std::string::npos ? 0 : above);
    };
    const bool program = in == "exefs" && name == "main";
    const bool one_up = program || (in == "ps3_game" && name == "param.sfo") ||
                        (in == "code" && (ext == "rpx" || name == "title.tmd")) ||
                        ((in == "00007000" || in == "000d0000") && ext.empty());
    if (one_up)
    {
        up();
        // One that has its updates beside it (base/ and updates/).
        if (program && lower(folder.substr(folder.rfind('/') + 1)) == "base")
            up();
    }
    else if (name != "title.tmd" && name != "default.xex" && name != "default.xbe")
        return "";
    return folder;
}

std::uint64_t game_bytes(const std::string &file)
{
    if (!game_folder(file).empty())
        return 0;
    const std::uint64_t own = bytes_of(file);
    if (own == 0 || extension_of(file) != "m3u")
        return own == 0 ? 0 : disc_bytes(file);
    std::uint64_t bytes = own;
    if (const std::shared_ptr<const GameSet> set = read_set(file))
    {
        for (const std::string &one : set_files(file, *set))
            bytes += bytes_of(one);
        return bytes;
    }
    const std::string folder(folder_of(file));
    for (const NamedFile &disc : names_in(file))
        bytes += disc_bytes(place_of(folder, disc.name));
    return bytes;
}

void remove_empty_folders(const std::string &file, const std::string &top)
{
    if (top.size() < 2 || top.front() != '/' || top.back() != '/' || save::goes_up(file))
        return;
    std::string folder(folder_of(file));
    while (folder.size() > top.size() && folder.compare(0, top.size(), top) == 0)
    {
        folder.pop_back();
        if (::rmdir(folder.c_str()) != 0) // refused where something is in it
            return;
        folder.erase(folder.rfind('/') + 1);
    }
}

Erased erase_game(const std::string &file, const std::vector<std::string> &companions)
{
    Erased result;
    std::vector<std::string> files(companions.rbegin(), companions.rend());
    files.push_back(file); // last: while it is there the game can be removed again
    for (const std::string &path : files)
    {
        struct stat info = {};
        int error = 0;
        if (::stat(path.c_str(), &info) != 0)
            error = errno;
        else if (!S_ISREG(info.st_mode))
            error = S_ISDIR(info.st_mode) ? EISDIR : EINVAL;
        else if (std::remove(path.c_str()) != 0)
            error = errno;
        if (error != 0)
        {
            result.failed = path;
            result.error = error;
            break;
        }
        ++result.files;
    }
    for (const std::string &path : files)
        remove_empty_folders(path, std::string(folder_of(file)));
    return result;
}

} // namespace hui::library
