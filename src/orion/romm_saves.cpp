// ORION Media Center - Saves between RomM and RetroArch: which save, and where RetroArch keeps it.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/romm_saves.hpp"

#include "core/save_file.hpp"
#include "core/saver.hpp"
#include "library/emulators.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <utility>

#include <sys/stat.h>

namespace hui::orion
{

namespace
{

std::string lowered(std::string_view text)
{
    std::string out(text);
    for (char &c : out)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

// The cores that name a game's save otherwise than "<game>.srm", after their
// pages on docs.libretro.com.
struct SaveFile
{
    std::string_view core;
    std::string_view ending;
    // What the cartridge or the card held and nothing else, as a .srm is: other
    // cores' files of that kind are read as well.
    bool plain;
};
constexpr SaveFile kSaveFiles[] = {
    {"desmume", ".dsv", true},
    {"desmume2015", ".dsv", true},
    {"melonds", ".sav", true}, // the older one; melonDS DS has a .srm
    {"mednafen_saturn", ".bkr", false},
    {"mednafen_ngp", ".flash", false},
    {"race", ".ngf", false},
    {"pokemini", ".eep", false},
    {"mednafen_gba", "", false}, // the ROM's checksum is in the name
    {"kronos", "", false},       // in folders of its own
};
constexpr std::string_view kPlainSaves[] = {".srm", ".sav", ".dsv", ".mcr", ".mcd"};

SaveFile save_file_of(const SaveCore &core)
{
    const std::string key = retroarch_core_key(core.file);
    // A cartridge's is a .srm there, a disc's a .brm (which the core reads
    // with its option to keep one per game: all share one otherwise).
    if (key.starts_with("genesis_plus_gx") && core.system == "Sega - Mega-CD - Sega CD")
        return {"genesis_plus_gx", ".brm", false};
    for (const SaveFile &file : kSaveFiles)
    {
        if (file.core == key)
            return file;
    }
    return {"", ".srm", true};
}

bool can_read(const SaveFile &file, const std::string &name)
{
    const std::size_t dot = name.rfind('.');
    const std::string ending = dot == std::string::npos ? std::string() : lowered(name.substr(dot));
    // "Reef.1.mcr" is what the second memory card held.
    return !ending.empty() && !lowered(name).ends_with(".1.mcr") &&
           (ending == file.ending ||
            (file.plain && std::find(std::begin(kPlainSaves), std::end(kPlainSaves), ending) !=
                               std::end(kPlainSaves)));
}

// "Beetle PSX HW" and "beetle_psx_hw" alike.
std::string letters_of(std::string_view name)
{
    std::string out;
    for (const char c : name)
    {
        if (std::isalnum(static_cast<unsigned char>(c)) != 0)
            out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

// RomM's web player names a core by its file ("mednafen_psx_hw"); what
// RetroArch's own Cloud Sync brought there, or another app, is told by the
// core's name.
bool made_by(const RommSave &save, const SaveCore &core)
{
    const std::string by = letters_of(save.emulator);
    return !by.empty() &&
           (by == letters_of(retroarch_core_key(core.file)) || by == letters_of(core.name));
}

// What DeSmuME writes behind a save, and how that ends.
constexpr std::string_view kDesmumeMark =
    "|<--Snip above here to create a raw sav by excluding this DeSmuME savedata footer:";
constexpr std::string_view kDesmumeEnd = "|-DESMUME SAVE-|";

bool has_desmume_mark(const std::string &path)
{
    std::FILE *in = std::fopen(path.c_str(), "rb");
    if (in == nullptr)
        return false;
    char tail[kDesmumeEnd.size()] = {};
    std::size_t read = 0;
    if (std::fseek(in, -static_cast<long>(sizeof tail), SEEK_END) == 0)
        read = std::fread(tail, 1, sizeof tail, in);
    std::fclose(in);
    return std::string_view(tail, read) == kDesmumeEnd;
}

// DeSmuME takes a .dsv with its mark only, and a plain save as a .sav where
// there is no .dsv: that name; else nothing.
std::string plain_name(const std::string &target)
{
    constexpr std::string_view kMarked = ".dsv";
    return target.ends_with(kMarked) ? target.substr(0, target.size() - kMarked.size()) + ".sav"
                                     : std::string();
}

// When a file was written, 0 for none.
std::int64_t written_at(const std::string &path)
{
    struct stat info = {};
    return ::stat(path.c_str(), &info) == 0 && S_ISREG(info.st_mode)
               ? static_cast<std::int64_t>(info.st_mtime)
               : 0;
}

// When the save of a place was, by either name its core reads.
std::int64_t written_there(const std::string &target)
{
    const std::string plain = plain_name(target);
    const std::int64_t at = written_at(target);
    return at > 0 || plain.empty() ? at : written_at(plain);
}

// A sum over a file's bytes (FNV-1a) and how many there are: whether two files
// hold the same. Empty when it cannot be read. A state may have 16 MB and more:
// it is not held in memory.
std::string sum_of(const std::string &path)
{
    std::FILE *in = std::fopen(path.c_str(), "rb");
    if (in == nullptr)
        return {};
    std::uint64_t sum = 0xcbf29ce484222325u;
    std::uint64_t size = 0;
    std::vector<unsigned char> bytes(64u * 1024u);
    while (const std::size_t read = std::fread(bytes.data(), 1, bytes.size(), in))
    {
        for (std::size_t i = 0; i < read; ++i)
            sum = (sum ^ bytes[i]) * 0x100000001b3u;
        size += read;
    }
    std::fclose(in);
    char text[48] = {};
    std::snprintf(text, sizeof text, "%016" PRIx64 "-%" PRIu64, sum, size);
    return text;
}

// What came from RomM last to a place here: a line each, the newest at the end.
struct Brought
{
    std::string updated; // RomM's date of it
    std::string sum;     // of the file as it was put there
    std::string target;
};
constexpr const char *kBroughtFile = "/romm-brought.tsv";
constexpr std::size_t kMostBrought = 2000;

std::vector<Brought> all_brought(const std::string &state_dir)
{
    std::string text;
    save::read_file(state_dir + kBroughtFile, &text);
    std::vector<Brought> all;
    for (std::size_t at = 0; at < text.size();)
    {
        const std::size_t end = std::min(text.find('\n', at), text.size());
        const std::string line = text.substr(at, end - at);
        at = end + 1;
        const std::size_t first = line.find('\t');
        const std::size_t second =
            first == std::string::npos ? std::string::npos : line.find('\t', first + 1);
        if (second != std::string::npos)
            all.push_back({line.substr(0, first), line.substr(first + 1, second - first - 1),
                           line.substr(second + 1)});
    }
    return all;
}

Brought brought_to(const std::string &state_dir, const std::string &target)
{
    for (Brought &one : all_brought(state_dir))
    {
        if (one.target == target)
            return std::move(one);
    }
    return {};
}

void keep_brought(const std::string &state_dir, Brought one)
{
    std::vector<Brought> all = all_brought(state_dir);
    std::erase_if(all, [&one](const Brought &other) { return other.target == one.target; });
    all.push_back(std::move(one));
    std::string text;
    for (std::size_t i = all.size() - std::min(all.size(), kMostBrought); i < all.size(); ++i)
        text += all[i].updated + "\t" + all[i].sum + "\t" + all[i].target + "\n";
    save::write_soon(state_dir + kBroughtFile, text);
}

std::string moved(const std::string &from, const std::string &to)
{
    if (std::rename(from.c_str(), to.c_str()) == 0)
        return {};
    return "cannot write " + to + " (errno " + std::to_string(errno) + ")";
}

// RetroArch's names for a game's save states: <stem>.state, a slot's number
// after it, or .auto for the one it loads by itself. What else begins like
// that is none of them: the picture it can take of each state just after it
// (<stem>.state1.png, the newest file there), a download on its way.
bool is_state_name(std::string_view name, std::string_view stem)
{
    constexpr std::string_view kState = ".state";
    if (!name.starts_with(stem) || !name.substr(stem.size()).starts_with(kState))
        return false;
    const std::string_view slot = name.substr(stem.size() + kState.size());
    return slot == ".auto" || slot.find_first_not_of("0123456789") == std::string_view::npos;
}

// A picture whatever its name says: Continue once took one for the newest
// state and kept it as the automatic one, where it would stay the newest.
bool is_picture(const std::string &path)
{
    constexpr std::string_view kPng = "\x89PNG\r\n\x1a\n";
    char head[kPng.size()] = {};
    std::FILE *in = std::fopen(path.c_str(), "rb");
    if (in == nullptr)
        return false;
    const std::size_t read = std::fread(head, 1, sizeof head, in);
    std::fclose(in);
    return std::string_view(head, read) == kPng;
}

} // namespace

std::string retroarch_stem(std::string_view rom)
{
    if (const std::size_t archive = library::archive_end(rom); archive != std::string_view::npos)
        rom = rom.substr(archive + 1);
    const std::size_t slash = rom.rfind('/');
    if (slash != std::string_view::npos)
        rom = rom.substr(slash + 1);
    const std::size_t dot = rom.rfind('.');
    return std::string(dot == std::string_view::npos || dot == 0 ? rom : rom.substr(0, dot));
}

std::string retroarch_core_key(std::string_view core_file)
{
    const std::size_t slash = core_file.rfind('/');
    if (slash != std::string_view::npos)
        core_file = core_file.substr(slash + 1);
    const std::size_t libretro = core_file.find("_libretro");
    return lowered(core_file.substr(0, libretro));
}

long long romm_id_from_url(std::string_view url)
{
    const std::size_t at = url.find("/api/roms/");
    if (at == std::string_view::npos)
        return 0;
    return std::atoll(std::string(url.substr(at + 10)).c_str());
}

std::unordered_map<std::string, long long> romm_ids_by_file(const std::vector<RommGame> &games)
{
    std::unordered_map<std::string, long long> ids;
    for (const RommGame &game : games)
        ids.emplace(lowered(game.fs_name), game.id);
    // And what ORION makes of one that is a folder there (romm_game_place).
    for (const RommGame &game : games)
    {
        for (const char *ending : {".m3u", ".zip"})
        {
            if (game.multi)
                ids.emplace(lowered(game.fs_name) + ending, game.id);
        }
    }
    return ids;
}

std::string_view core_save_ending(const SaveCore &core)
{
    return save_file_of(core).ending;
}

const RommSave *latest_romm_save(const std::vector<RommSave> &saves, long long rom_id,
                                 const SaveCore &core)
{
    const SaveFile file = save_file_of(core);
    const RommSave *best = nullptr;
    bool best_mine = false;
    for (const RommSave &save : saves)
    {
        if (save.rom_id != rom_id || save.state || !can_read(file, save.file_name))
            continue;
        // The core's own first (another's may not load), then the newest:
        // RomM's dates are ISO 8601 and compare as text.
        const bool mine = made_by(save, core);
        if (best == nullptr || (mine && !best_mine) ||
            (mine == best_mine && save.updated > best->updated))
        {
            best = &save;
            best_mine = mine;
        }
    }
    return best;
}

const RommSave *latest_romm_state(const std::vector<RommSave> &saves, long long rom_id,
                                  const SaveCore &core)
{
    const RommSave *best = nullptr;
    for (const RommSave &save : saves)
    {
        if (save.rom_id == rom_id && save.state && made_by(save, core) &&
            (best == nullptr || save.updated > best->updated))
            best = &save;
    }
    return best;
}

std::string romm_save_content_url(const std::string &base, const RommSave &save)
{
    return base + (save.state ? "/api/states/" : "/api/saves/") + std::to_string(save.id) +
           "/content";
}

std::string_view without_desmume_mark(std::string_view bytes)
{
    if (!bytes.ends_with(kDesmumeEnd))
        return bytes;
    return bytes.substr(0, bytes.rfind(kDesmumeMark));
}

std::int64_t own_save_written(const std::string &target)
{
    if (written_there(target) <= 0 && written_at(target + kSaveBefore) > 0)
        std::rename((target + kSaveBefore).c_str(), target.c_str());
    return written_there(target);
}

bool came_before(const std::string &state_dir, const std::string &target, const RommSave &save)
{
    const Brought last = brought_to(state_dir, target);
    return !last.target.empty() && save.updated <= last.updated;
}

PlacedSave put_save_in_place(const std::string &state_dir, const std::string &target,
                             const RommSave &save)
{
    const std::string coming = target + kSaveComing;
    const std::string plain = plain_name(target);
    std::vector<std::string> places = {target};
    PlacedSave placed;
    if (const bool marked = has_desmume_mark(coming); !marked && !plain.empty())
        places.push_back(plain);
    else if (marked && plain.empty())
    {
        // The older melonDS core takes a save of a size it does not know for
        // none that it can write to: the game could not save any more.
        std::string bytes;
        placed.error = save::read_file(coming, &bytes, 16u << 20)
                           ? save::write_atomic(coming, without_desmume_mark(bytes))
                           : "cannot read " + coming;
    }
    const std::string sum = sum_of(coming);
    const Brought last = brought_to(state_dir, target);
    if (placed.error.empty() && !sum.empty() && sum == last.sum && written_there(target) > 0)
    {
        placed.same = true;
        std::remove(coming.c_str());
        keep_brought(state_dir, {save.updated, sum, target});
        return placed;
    }
    // What is there now goes aside, and the save to the last of these places.
    std::vector<std::string> aside;
    std::vector<std::string> romms;
    for (const std::string &place : places)
    {
        if (!placed.error.empty() || written_at(place) <= 0)
            continue;
        if (written_at(place + kSaveBefore) > 0 && !last.sum.empty() && sum_of(place) == last.sum)
        {
            romms.push_back(place);
            continue;
        }
        placed.error = moved(place, place + kSaveBefore);
        if (placed.error.empty())
            aside.push_back(place);
    }
    if (placed.error.empty())
        placed.error = moved(coming, places.back());
    if (!placed.error.empty())
    {
        for (const std::string &place : aside)
            std::rename((place + kSaveBefore).c_str(), place.c_str());
        std::remove(coming.c_str());
        return placed;
    }
    for (const std::string &place : romms)
    {
        if (place != places.back())
            std::remove(place.c_str());
    }
    keep_brought(state_dir, {save.updated, sum, target});
    return placed;
}

std::string newest_state(const std::string &folder, const std::string &stem)
{
    std::string newest;
    long long newest_time = -1;
    for (const save::DirectoryEntry &entry : save::list_directory(folder))
    {
        if (entry.directory || !is_state_name(entry.name, stem))
            continue;
        const std::string path = folder + "/" + entry.name;
        struct stat info = {};
        if (::stat(path.c_str(), &info) != 0 || info.st_size <= 0)
            continue;
        if (static_cast<long long>(info.st_mtime) > newest_time && !is_picture(path))
        {
            newest_time = static_cast<long long>(info.st_mtime);
            newest = path;
        }
    }
    return newest;
}

} // namespace hui::orion
