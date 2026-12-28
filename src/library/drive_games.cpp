// ORION Media Center - Games on drives: one entry for a game, at the slot its drive is at.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/drive_games.hpp"

#include "core/save_file.hpp"
#include "library/emulators.hpp"
#include "library/game_files.hpp"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <map>
#include <set>
#include <utility>

#include <sys/stat.h>

namespace hui::library
{

namespace
{

// Where the console mounts drives: eight slots for USB drives, two for
// extended storage.
struct Slots
{
    const char *kind;
    int count;
};
constexpr Slots kSlots[] = {{"/usb", 8}, {"/ext", 2}};

// Where the slot ends in a path on a drive ("/mnt/usb0" in
// "/mnt/usb0/gbc/x.gbc"); npos for any other path.
std::size_t slot_end(const std::string &path, const std::string &root)
{
    for (const Slots &slots : kSlots)
    {
        const std::string kind = root + slots.kind;
        if (path.compare(0, kind.size(), kind) != 0)
            continue;
        const std::size_t end =
            std::min(path.find_first_not_of("0123456789", kind.size()), path.size());
        if (end > kind.size() && (end == path.size() || path[end] == '/'))
            return end;
    }
    return std::string::npos;
}

// A file on a drive without its slot ("/gbc/x.gbc"); empty for anything else.
std::string without_slot(const std::string &path, const std::string &root)
{
    const std::size_t end = slot_end(path, root);
    return end == std::string::npos ? std::string() : path.substr(end);
}

// Every path a game on a drive may have been listed by: as it is now, then as
// it is at the other slots. PS5SX3 has a list of its own that names its folder
// on a drive PS3 or ps3, which is one folder there: a game in it has both. None
// for a game that is not on a drive.
std::vector<std::string> listed_paths(const std::string &file, const std::string &root)
{
    std::vector<std::string> paths = at_other_slots(file, root);
    if (paths.empty())
        return paths;
    paths.insert(paths.begin(), file);
    const std::size_t slots = paths.size();
    for (std::size_t i = 0; i < slots; ++i)
    {
        const std::size_t folder = slot_end(paths[i], root);
        const bool large = paths[i].compare(folder, 5, "/PS3/") == 0;
        if (large || paths[i].compare(folder, 5, "/ps3/") == 0)
            paths.push_back(paths[i].substr(0, folder) + (large ? "/ps3/" : "/PS3/") +
                            paths[i].substr(folder + 5));
    }
    return paths;
}

} // namespace

DriveGames::DriveGames(std::string root) : root_(std::move(root))
{
}

void DriveGames::add(const Title &game, std::size_t place)
{
    const std::string file = without_slot(game.path, root_);
    if (!file.empty() && games_.insert(file + std::string(archive_member(game.rom))).second)
        files_[file].push_back(place);
}

bool DriveGames::lists(const Title &game, bool alone) const
{
    const std::string file = without_slot(game.path, root_);
    const std::string member(archive_member(game.rom));
    if (member.empty())
        return files_.count(file) != 0;
    return games_.count(file + member) != 0 || (alone && games_.count(file) != 0);
}

std::vector<std::size_t> DriveGames::of_file(const Title &game) const
{
    const auto places = files_.find(without_slot(game.path, root_));
    return places == files_.end() ? std::vector<std::size_t>() : places->second;
}

std::vector<std::string> at_other_slots(const std::string &path, const std::string &root)
{
    std::vector<std::string> places;
    const std::size_t end = slot_end(path, root);
    if (end == std::string::npos)
        return places;
    const std::string file = path.substr(end);
    for (const Slots &slots : kSlots)
    {
        for (int number = 0; number < slots.count; ++number)
        {
            std::string place = root + slots.kind + std::to_string(number) + file;
            if (place != path)
                places.push_back(std::move(place));
        }
    }
    return places;
}

void move_to_slot(Title *game, const std::string &path)
{
    const std::string member(archive_member(game->rom));
    // One in its emulator's own folder is under /app0 to it at every slot.
    const std::string folder =
        game->rom.rfind("/app0/", 0) == 0
            ? game->rom.substr(0, game->rom.rfind('/', game->rom.size() - member.size()) + 1)
            : path.substr(0, path.rfind('/') + 1);
    game->rom = folder + path.substr(path.rfind('/') + 1) + member;
    game->path = path;
}

bool folder_is_there(const std::string &path, const std::string &root)
{
    struct stat info = {};
    if (::stat(path.c_str(), &info) != 0 || !S_ISDIR(info.st_mode))
        return false;
    return slot_end(path, root) != path.size() || !save::list_directory(path).empty();
}

std::vector<std::string> folder_places(const std::string &folder,
                                       const std::vector<std::string> &others,
                                       const std::string &root)
{
    std::vector<std::string> places;
    if (!folder_is_there(folder, root))
    {
        for (std::string &place : at_other_slots(folder, root))
        {
            if (std::find(others.begin(), others.end(), place) == others.end() &&
                folder_is_there(place, root))
                places.push_back(std::move(place));
        }
    }
    if (places.empty())
        places.push_back(folder);
    return places;
}

std::string drive_folder(const std::string &folder,
                         const std::function<bool(const std::string &)> &has_drive,
                         const std::string &root)
{
    const std::size_t end = slot_end(folder, root);
    if (end == std::string::npos)
        return folder;
    const std::string rest = folder.substr(end);
    std::vector<std::string> kind = {folder.substr(0, end)}; // its own slot first
    for (const Slots &slots : kSlots)
    {
        for (int number = 0; number < slots.count; ++number)
        {
            if (folder.rfind(root + slots.kind, 0) == 0)
                kind.push_back(root + slots.kind + std::to_string(number));
        }
    }
    for (const std::string &slot : kind)
    {
        if (folder_is_there(slot + rest, root))
            return slot + rest;
    }
    for (const std::string &slot : kind)
    {
        if (folder_is_there(slot, root) || has_drive(slot))
            return slot + rest;
    }
    return folder;
}

std::string path_key(const std::string &path, const std::string &root)
{
    std::string key = path;
    if (slot_end(path, root) != std::string::npos)
    {
        for (char &c : key)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return key;
}

int take_doubles(EmulatorGames *games, const std::string &root)
{
    std::vector<Title> &roms = games->roms;
    std::unordered_map<std::string, std::size_t> first; // where the first title of each file is
    first.reserve(roms.size());
    std::size_t to = 0;
    for (std::size_t i = 0; i < roms.size(); ++i)
    {
        if (slot_end(roms[i].rom, root) != std::string::npos)
        {
            const std::string file =
                path_key(roms[i].path, root) + std::string(archive_member(roms[i].rom));
            if (const auto [title, fresh] = first.try_emplace(file, to); !fresh)
            {
                // With its own: the first may be here only since its drive was
                // found at this slot.
                auto own = games->doubles.extract(roms[i].id);
                std::vector<Title> &others = games->doubles[roms[title->second].id];
                others.push_back(std::move(roms[i]));
                if (!own.empty())
                    std::move(own.mapped().begin(), own.mapped().end(), std::back_inserter(others));
                continue;
            }
        }
        if (to != i)
            roms[to] = std::move(roms[i]);
        ++to;
    }
    const int taken = static_cast<int>(roms.size() - to);
    roms.resize(to);
    return taken;
}

SwappedDrives::SwappedDrives(std::string root) : root_(std::move(root))
{
}

void SwappedDrives::there(const std::string &path)
{
    if (const std::size_t end = slot_end(path, root_); end != std::string::npos)
        there_[path.substr(0, end)].push_back(path.substr(end));
}

void SwappedDrives::elsewhere(const std::string &path, Title title, bool alone)
{
    const std::size_t end = slot_end(path, root_);
    const std::size_t now = slot_end(title.path, root_);
    if (end == std::string::npos || now == std::string::npos || !ids_.insert(title.id).second)
        return;
    Listed listed;
    listed.slot = path.substr(0, end);
    listed.now = title.path.substr(0, now);
    listed.game.title = std::move(title);
    listed.game.alone = alone;
    elsewhere_.push_back(std::move(listed));
}

std::vector<SwappedDrives::Game>
SwappedDrives::take(const std::function<bool(const std::string &)> &has)
{
    // How many games are at one slot that are listed at another.
    std::map<std::pair<std::string, std::string>, std::size_t> drives;
    for (const Listed &listed : elsewhere_)
        ++drives[{listed.slot, listed.now}];
    // Whether the drive that has them is a copy of the one at their slot.
    std::set<std::pair<std::string, std::string>> copies;
    for (const auto &[slots, games] : drives)
    {
        const auto &[slot, now] = slots;
        std::size_t both = 0;
        for (const std::string &file : there_[slot])
        {
            if (has(now + file) && ++both >= games)
                break;
        }
        if (both >= games)
            copies.insert(slots);
    }
    std::vector<Game> games;
    for (Listed &listed : elsewhere_)
    {
        if (copies.count({listed.slot, listed.now}) == 0)
            games.push_back(std::move(listed.game));
    }
    elsewhere_.clear();
    return games;
}

void keep_titles(EmulatorGames *games, const TitleRecords &records, const std::string &root)
{
    const auto kept = [&records](const std::string &id) { return records.kept.count(id) != 0; };
    const auto hidden = [&records](const std::string &id) { return records.hidden.count(id) != 0; };
    // The titles the player has something of and no game listed is: games
    // that are gone, and games that are listed by another path by now.
    std::unordered_set<std::string> left = records.kept;
    left.insert(records.played.begin(), records.played.end());
    for (const Title &rom : games->roms)
    {
        left.erase(rom.id);
        if (const auto doubles = games->doubles.find(rom.id); doubles != games->doubles.end())
        {
            for (const Title &other : doubles->second)
                left.erase(other.id);
        }
    }
    // Makes a game the title the player knows it as. Returns the other ones
    // it was played as.
    const auto take_known = [&](Title &rom)
    {
        std::vector<std::string> was; // the ones this game was
        if (left.empty())
            return was;
        for (const std::string &path : listed_paths(rom.rom, root))
        {
            std::string id = rom_id(path);
            // Hidden while its folder's other name had it listed twice: that
            // is no reason to hide this one.
            if (hidden(id) && without_slot(path, root) != without_slot(rom.rom, root))
                continue;
            if (left.erase(id) != 0)
                was.push_back(std::move(id));
        }
        // A game that is a folder on its server was the archive of it, or a
        // file that had the folder's name.
        if (rom.set != nullptr || is_folder_on_server(rom.path, rom.remote))
        {
            const std::string name = rom.path.substr(0, rom.path.size() - 4);
            for (const char *ending : {".zip", ""})
            {
                if (std::string id = rom_id(name + ending); left.erase(id) != 0)
                    was.push_back(std::move(id));
            }
        }
        if (const auto known = std::find_if(was.begin(), was.end(), kept);
            known != was.end() && !kept(rom.id))
            std::swap(rom.id, *known); // it may have been played by its own, too
        std::erase_if(was,
                      [&records](const std::string &id) { return records.played.count(id) == 0; });
        return was;
    };
    // Whether one of a disc's tracks was shown as a game before its sheet took
    // it (take_tracks): each was where every version is, and where a game shows
    // once the image was, when its path comes before the sheet's
    // (keep_best_versions).
    const auto was_shown = [games](const Title &track, const Title &sheet)
    {
        return games->every_version ||
               (track.path.size() == sheet.path.size() ? track.path < sheet.path
                                                       : track.path.size() < sheet.path.size());
    };
    games->known_as.clear();
    bool another = false;
    for (Title &rom : games->roms)
    {
        const auto doubles = games->doubles.find(rom.id);
        std::vector<std::string> was = take_known(rom);
        if (doubles != games->doubles.end())
        {
            for (Title &other : doubles->second)
            {
                for (std::string &id : take_known(other))
                    was.push_back(std::move(id));
                if (is_sheet(rom.path) && !is_sheet(other.path))
                {
                    // A track of its disc: never the file it starts from, but
                    // the title the player may know the game as. It is hidden
                    // where the one title it had was.
                    const bool shown = was_shown(other, rom);
                    const bool alone = shown && !games->every_version;
                    if (hidden(rom.id)
                            ? shown && !hidden(other.id)
                            : !kept(rom.id) && kept(other.id) && (alone || !hidden(other.id)))
                        std::swap(rom.id, other.id);
                    was.push_back(std::move(other.id));
                    continue;
                }
                if (hidden(rom.id) && !hidden(other.id))
                {
                    std::swap(rom, other); // with the emulator it starts in
                    if (path_key(rom.path, root) != path_key(other.path, root))
                        move_to_slot(&rom, other.path); // only the first was followed there
                    another = true;
                }
                else if (!kept(rom.id) && kept(other.id) && !hidden(other.id))
                    std::swap(rom.id, other.id);
                // Only the first had its box art looked for.
                if (rom.icon.empty())
                    rom.icon = std::move(other.icon);
                if (rom.serial.empty())
                    rom.serial = std::move(other.serial);
                was.push_back(std::move(other.id));
            }
        }
        for (std::string &id : was)
            games->known_as.emplace(std::move(id), rom.id);
    }
    games->doubles.clear();
    if (another)
        count_games(games);
}

} // namespace hui::library
