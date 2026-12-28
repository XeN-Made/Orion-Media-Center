// ORION Media Center - Emulated systems: the emulators' games as library entries.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/emulators.hpp"

#include "core/i18n.hpp"
#include "core/letters.hpp"
#include "core/save_file.hpp"
#include "core/zip.hpp"
#include "library/art_match.hpp"
#include "library/drive_games.hpp"
#include "library/file_names.hpp"
#include "library/game_files.hpp"
#include "library/json.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <iterator>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include <sys/stat.h>
#include <sys/types.h>

namespace hui::library
{

namespace
{

constexpr std::size_t kMaxInfo = 64u << 10;
constexpr std::size_t kMaxRomsPerSystem = 10000; // a tab; Game Boy and Color share one
// Server games (RomM) the library lists at most: each one is a title in
// memory, and ORION's heap is 128 MB; past this the RomM Games screen lists
// them.
constexpr int kMaxRemoteListed = 6000;
constexpr std::size_t kMaxPlaylist = 16u << 20; // a few thousand entries is a few megabytes

struct ShortName
{
    const char *database;
    const char *name;
    const char *esde; // ES-DE's folder for it (downloaded_media/<esde>/covers)
    // Other names its folder goes by, a space between two: ES-DE's for the
    // same machine in another part of the world, and RomM's.
    const char *also = "";
};
constexpr ShortName kShortNames[] = {
    {"Nintendo - Game Boy Advance", "GBA", "gba"},
    {"Nintendo - Game Boy Color", "GBC", "gbc"},
    {"Nintendo - Game Boy", "Game Boy", "gb"},
    {"Nintendo - Nintendo DS", "DS", "nds"},
    {"Nintendo - Nintendo 3DS", "3DS", "n3ds"},
    {"Nintendo - Nintendo 64", "N64", "n64"},
    {"Nintendo - Nintendo Entertainment System", "NES", "nes", "famicom"},
    {"Nintendo - Family Computer Disk System", "FDS", "fds"},
    {"Nintendo - Super Nintendo Entertainment System", "SNES", "snes", "sfc snesna sfam"},
    {"Nintendo - GameCube", "NGC", "gc", "gamecube"},
    {"Nintendo - Wii", "Wii", "wii"},
    {"Nintendo - Wii U", "Wii U", "wiiu"},
    {"Nintendo - Switch", "Switch", "switch"},
    {"Nintendo - Switch 2", "Switch 2", "switch2", "switch-2 nintendo-switch-2"},
    {"Nintendo - Virtual Boy", "Virtual Boy", "virtualboy"},
    {"Nintendo - Pokemon Mini", "Pokemon Mini", "pokemini"},
    {"Sony - PlayStation", "PS1", "psx", "ps"},
    {"Sony - PlayStation 2", "PS2", "ps2"},
    {"Sony - PlayStation Portable", "PSP", "psp"},
    {"Sony - PlayStation 3", "PS3", "ps3"},
    {"Sony - PlayStation Vita", "PS Vita", "psvita"},
    {"Microsoft - Xbox", "Xbox", "xbox"},
    {"Microsoft - Xbox 360", "Xbox 360", "xbox360"},
    {"Sega - Mega Drive - Genesis", "Genesis", "genesis",
     "megadrive megadrivejp genesis-slash-megadrive"},
    {"Sega - Master System - Mark III", "Master System", "mastersystem", "mark3 sms"},
    {"Sega - Mega-CD - Sega CD", "Sega CD", "segacd", "megacd megacdjp"},
    {"Sega - Dreamcast", "Dreamcast", "dreamcast", "dc"},
    {"Sega - Game Gear", "Game Gear", "gamegear"},
    {"Sega - Saturn", "Saturn", "saturn", "saturnjp"},
    {"Sega - 32X", "32X", "sega32x", "sega32xjp sega32xna sega32"},
    {"Sega - Naomi", "Naomi", "naomi"},
    {"Sega - SG-1000", "SG-1000", "sg-1000", "sg1000"},
    {"NEC - PC Engine - TurboGrafx 16", "PC Engine", "pcengine", "tg16 turbografx16--1"},
    {"NEC - PC Engine CD - TurboGrafx-CD", "TurboGrafx-CD", "pcenginecd", "tg-cd turbografxcd"},
    {"NEC - PC Engine SuperGrafx", "SuperGrafx", "supergrafx"},
    {"NEC - PC-FX", "PC-FX", "pcfx"},
    {"SNK - Neo Geo Pocket Color", "NGPC", "ngpc", "neo-geo-pocket-color"},
    {"SNK - Neo Geo Pocket", "NGP", "ngp", "neo-geo-pocket"},
    {"SNK - Neo Geo CD", "Neo Geo CD", "neogeocd", "neogeocdjp neo-geo-cd"},
    {"FBNeo - Arcade Games", "Arcade", "fbneo"},
    {"The 3DO Company - 3DO", "3DO", "3do"},
    {"Bandai - WonderSwan Color", "WonderSwan C", "wonderswancolor", "wonderswan-color"},
    {"Bandai - WonderSwan", "WonderSwan", "wonderswan"},
    {"Commodore - 64", "C64", "c64"},
    {"Commodore - Amiga", "Amiga", "amiga"},
};

std::vector<std::string> split(std::string_view text, char separator, bool lower)
{
    std::vector<std::string> parts;
    std::size_t start = 0;
    while (start <= text.size())
    {
        std::size_t end = text.find(separator, start);
        if (end == std::string_view::npos)
            end = text.size();
        std::string part = trim(text.substr(start, end - start));
        if (lower)
        {
            for (char &c : part)
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        if (!part.empty())
            parts.push_back(std::move(part));
        start = end + 1;
    }
    return parts;
}

// Every folder a system's games and pictures go by: ES-DE's name first.
std::vector<std::string> folder_names(const ShortName &entry)
{
    std::vector<std::string> names = split(entry.also, ' ', false);
    names.insert(names.begin(), entry.esde);
    return names;
}

bool is_folder(const std::string &path)
{
    struct stat info = {};
    return ::stat(path.c_str(), &info) == 0 && S_ISDIR(info.st_mode);
}

std::string without_last_slash(std::string folder)
{
    while (folder.size() > 1 && folder.back() == '/')
        folder.pop_back();
    return folder;
}

namespace
{

// The files of each folder asked about, listed once. A stat per game costs
// little on the console's own storage and a great deal on a USB drive: a
// playlist of 13,000 games there kept ORION from opening.
class FolderIndex
{
  public:
    // drives: where the console mounts its drives.
    explicit FolderIndex(std::string drives = "/mnt") : drives_(std::move(drives))
    {
    }
    // Whether the folder holding file exists, and whether file is in it.
    bool folder_of(const std::string &file)
    {
        return folder(parent(file)).exists;
    }
    bool has(const std::string &file)
    {
        const std::string path = parent(file);
        Folder &asked = folder(path);
        if (asked.exists && !asked.listed)
        {
            asked.listed = true;
            for (save::DirectoryEntry &entry : save::list_directory(path))
            {
                if (!entry.directory)
                    asked.files.insert(std::move(entry.name));
            }
        }
        return asked.files.count(file.substr(file.rfind('/') + 1)) != 0;
    }
    // Whether a game's file is missing from a folder that is there. One that
    // is a folder goes with it: the folder that was in is asked then, or a
    // deleted game would count as one on a drive that is not plugged in. A
    // stat is only for a name that is not in the folder: a drive may ignore
    // case.
    bool gone(const std::string &file)
    {
        struct stat info = {};
        const std::string own = game_folder(file);
        const bool missing = own.empty() ? folder_of(file) && !has(file) : folder_of(own);
        return missing && ::stat(file.c_str(), &info) != 0;
    }
    // Where file is at another slot than its own, the first that has it; empty
    // when none has.
    std::string at_another_slot(const std::string &file)
    {
        for (std::string &place : at_other_slots(file, drives_))
        {
            if (has(place))
                return std::move(place);
        }
        return {};
    }

  private:
    struct Folder
    {
        bool exists = false;
        bool listed = false; // once a file in it was asked about
        std::unordered_set<std::string> files;
    };
    static std::string parent(const std::string &file)
    {
        const std::size_t slash = file.rfind('/');
        return slash == std::string::npos || slash == 0 ? std::string() : file.substr(0, slash);
    }
    Folder &folder(const std::string &path)
    {
        const auto known = folders_.find(path);
        if (known != folders_.end())
            return known->second;
        Folder &made = folders_[path];
        made.exists = !path.empty() && folder_is_there(path, drives_);
        return made;
    }
    std::string drives_;
    std::unordered_map<std::string, Folder> folders_;
};

} // namespace

bool takes(const Core &core, const std::string &ext)
{
    return std::find(core.extensions.begin(), core.extensions.end(), ext) != core.extensions.end();
}

} // namespace

bool is_retroarch(const Title &title)
{
    // By its own name, whatever the player calls it.
    std::string name = title.own_name.empty() ? title.name : title.own_name;
    for (char &c : name)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (name.find("retroarch") == std::string::npos || title.source != Source::folder)
        return false;
    for (const save::DirectoryEntry &entry : save::list_directory(title.path))
    {
        if (entry.directory && entry.name == "cores")
            return true;
    }
    return false;
}

bool read_core_info(std::string_view text, const std::string &file, Core *core)
{
    Core out;
    out.file = file;
    std::size_t start = 0;
    while (start < text.size())
    {
        std::size_t end = text.find('\n', start);
        if (end == std::string_view::npos)
            end = text.size();
        const std::string_view line = text.substr(start, end - start);
        start = end + 1;
        const std::size_t equals = line.find('=');
        if (equals == std::string_view::npos || line.empty() || line.front() == '#')
            continue;
        const std::string key = trim(line.substr(0, equals));
        std::string value = trim(line.substr(equals + 1));
        if (value.size() >= 2 && value.front() == '"' && value.back() == '"')
            value = value.substr(1, value.size() - 2);
        if (key == "corename")
            out.name = value;
        else if (key == "database")
            out.databases = split(value, '|', false);
        else if (key == "supported_extensions")
            out.extensions = split(value, '|', true);
    }
    if (out.databases.empty() || out.extensions.empty())
        return false;
    if (out.name.empty())
        out.name = file;
    *core = std::move(out);
    return true;
}

std::string short_system_name(std::string_view database)
{
    for (const ShortName &entry : kShortNames)
    {
        if (database == entry.database)
            return entry.name;
    }
    const std::size_t dash = database.find(" - ");
    return std::string(dash == std::string_view::npos ? database : database.substr(dash + 3));
}

const std::string &shelf_of(const std::string &system)
{
    static const std::string color = "Nintendo - Game Boy Color";
    return system == "Nintendo - Game Boy" ? color : system;
}

std::string shelf_system(std::string_view system)
{
    if (system == "Nintendo - Game Boy")
        return "Nintendo - Game Boy Color";
    return std::string(system);
}

std::string esde_system_name(std::string_view database)
{
    for (const ShortName &entry : kShortNames)
    {
        if (database == entry.database)
            return entry.esde;
    }
    return "";
}

std::string thumbnail_name(std::string_view stem)
{
    std::string name(stem);
    for (char &c : name)
    {
        if (std::string_view("&*/:`<>?\\|\"").find(c) != std::string_view::npos)
            c = '_';
    }
    return name;
}

std::vector<std::string> esde_media(const std::string &root, const Title &rom,
                                    std::string_view kind)
{
    std::vector<std::string> files;
    const auto known =
        std::find_if(std::begin(kShortNames), std::end(kShortNames),
                     [&](const ShortName &entry) { return rom.system == entry.database; });
    if (known == std::end(kShortNames))
        return files;
    const std::string stem = art_stem(rom.rom);
    for (const std::string &folder : folder_names(*known))
    {
        const std::string file =
            root + "/es-de/ES-DE/downloaded_media/" + folder + "/" + std::string(kind) + "/" + stem;
        files.push_back(file + ".png");
        files.push_back(file + ".jpg");
    }
    return files;
}

int attach_rom_art(std::vector<Title> &roms, const std::string &root, const std::string &art_dir)
{
    FolderIndex index;
    const auto is_file = [&index](const std::string &file) { return index.has(file); };
    int found = 0;
    for (Title &rom : roms)
    {
        if (!rom.is_rom() || !rom.icon.empty())
            continue;
        const std::string stem = art_stem(rom.rom);
        std::vector<std::string> candidates;
        if (!art_dir.empty())
            candidates.push_back(art_dir + "/" + rom.system + "/" + stem + ".png");
        candidates.push_back(root + "/thumbnails/" + rom.system + "/Named_Boxarts/" +
                             thumbnail_name(stem) + ".png");
        // The PS5 port's own library folder, a folder per system, with or
        // without RetroArch's Named_Boxarts inside.
        for (const std::string &inner : {std::string("/Named_Boxarts/"), std::string("/")})
        {
            candidates.push_back(root + "/library/" + rom.system + inner + thumbnail_name(stem) +
                                 ".png");
            candidates.push_back(root + "/library/" + rom.system + inner + stem + ".png");
        }
        for (std::string &picture : esde_media(root, rom, "covers"))
            candidates.push_back(std::move(picture));
        for (const std::string &candidate : candidates)
        {
            if (is_file(candidate))
            {
                rom.icon = candidate;
                ++found;
                break;
            }
        }
    }
    return found;
}

std::string retroarch_args(const std::string &core_file, const std::string &rom,
                           const std::string &token, const std::string &append_config)
{
    // --appendconfig: settings for this start over RetroArch's own (Continue
    // turns savestate_auto_load on).
    return "# ORION " + token + ": this start only\n-L\n/app0/cores/" + core_file + "\n" +
           (append_config.empty() ? std::string() : "--appendconfig\n" + append_config + "\n") +
           rom + "\n";
}

std::string rom_id(std::string_view path)
{
    std::uint64_t hash = 1469598103934665603ull;
    for (char c : path)
        hash = (hash ^ static_cast<unsigned char>(c)) * 1099511628211ull;
    char text[24];
    std::snprintf(text, sizeof(text), "rom-%012llx",
                  static_cast<unsigned long long>(hash & 0xffffffffffffull));
    return text;
}

// The System of a shelf (shelf_system), made when there is none yet, with
// every core that plays a system on it.
static std::vector<System>::iterator system_for(Emulator &emulator, const std::string &game_system)
{
    const std::string shelf = shelf_system(game_system);
    auto at = std::find_if(emulator.systems.begin(), emulator.systems.end(),
                           [&](const System &s) { return s.name == shelf; });
    if (at != emulator.systems.end())
        return at;
    System system;
    system.name = shelf;
    system.short_name = short_system_name(shelf);
    for (const Core &core : emulator.cores)
    {
        if (std::any_of(core.databases.begin(), core.databases.end(),
                        [&](const std::string &database)
                        { return shelf_system(database) == shelf; }))
            system.cores.push_back(core.file);
    }
    emulator.systems.push_back(std::move(system));
    return emulator.systems.end() - 1;
}

namespace
{

// The endings of the files that are games in a system's folder: what a core
// for its shelf takes, there or on a network drive. Every file is one while
// there is no core for it, which may come later.
struct GameEndings
{
    GameEndings(const Emulator &emulator, const std::string &game_system)
    {
        const std::string shelf = shelf_system(game_system);
        for (const Core &core : emulator.cores)
        {
            if (std::none_of(core.databases.begin(), core.databases.end(),
                             [&](const std::string &database)
                             { return shelf_system(database) == shelf; }))
                continue;
            any = false;
            taken.insert(core.extensions.begin(), core.extensions.end());
        }
    }
    bool of(const std::string &file) const
    {
        // A zipped game is every core's: RetroArch unpacks it for a core that
        // does not open archives itself.
        const std::string ext = extension_of(file);
        return !ext.empty() && (any || ext == "zip" || ext == "7z" || taken.count(ext) != 0);
    }

    bool any = true;
    std::unordered_set<std::string> taken;
};

} // namespace

// The games in one folder of one system, added to its System (made when it
// has none yet). dir is the folder as ORION sees it, seen as RetroArch does
// (its own content is /app0/content/... to it; anything else is the same
// path). Games already listed (the same file) are skipped.
static int add_system_folder(Emulator &emulator, const std::string &name, const std::string &dir,
                             const std::string &seen, std::vector<Title> *roms)
{
    auto at = system_for(emulator, name);
    System &system = *at;
    const GameEndings games(emulator, name);
    std::vector<Title> found;
    const std::vector<save::DirectoryEntry> entries = save::list_directory(dir);
    std::unordered_set<std::string> folders;
    for (const save::DirectoryEntry &entry : entries)
    {
        if (entry.directory)
            folders.insert(entry.name);
    }
    for (const save::DirectoryEntry &entry : entries)
    {
        if (entry.directory || entry.name.front() == '.' ||
            system.games + static_cast<int>(found.size()) >= static_cast<int>(kMaxRomsPerSystem))
            continue;
        // A game that is a folder on its server is one whatever its system's
        // cores take: they are given a file of it, not the list.
        std::shared_ptr<const GameSet> set;
        if (extension_of(entry.name) == "m3u" && folders.count(set_folder(entry.name)) != 0)
            set = read_set(dir + "/" + entry.name);
        if (set == nullptr && !games.of(entry.name))
            continue;
        Title rom;
        rom.rom = seen + "/" + entry.name;
        rom.id = rom_id(rom.rom);
        if (std::any_of(roms->begin(), roms->end(), [&](const Title &t) { return t.id == rom.id; }))
            continue;
        rom.name = rom_display_name(entry.name, name);
        rom.system = name;
        const EmulatorApp *retroarch = emulator.app("retroarch");
        rom.launcher = retroarch != nullptr ? retroarch->title_id : std::string();
        rom.category = Category::game;
        rom.platform = Platform::unknown;
        rom.source = Source::image;
        rom.path = dir + "/" + entry.name;
        rom.set = std::move(set);
        found.push_back(std::move(rom));
    }
    std::sort(found.begin(), found.end(),
              [](const Title &a, const Title &b) { return a.name < b.name; });
    system.games += static_cast<int>(found.size());
    const int added = static_cast<int>(found.size());
    for (Title &rom : found)
        roms->push_back(std::move(rom));
    // A system with nothing to play has no tab.
    if (system.games == 0)
        emulator.systems.erase(at);
    return added;
}

static void sort_systems(Emulator &emulator)
{
    std::sort(emulator.systems.begin(), emulator.systems.end(),
              [](const System &a, const System &b) { return a.short_name < b.short_name; });
}

Emulator scan_retroarch(const Title &retroarch, std::vector<Title> *roms)
{
    Emulator emulator;
    EmulatorApp app;
    app.key = "retroarch";
    app.name = "RetroArch";
    app.title_id = retroarch.id;
    app.root = retroarch.path;
    app.starts_games = true;
    if (is_folder(retroarch.path + "/content"))
        app.folders.push_back(retroarch.path + "/content");
    emulator.apps.push_back(std::move(app));

    // The cores and what they take. .info files sit beside the cores here;
    // info/ is read too, for ports that keep them apart.
    for (const char *dir : {"/cores", "/info"})
    {
        for (const save::DirectoryEntry &entry : save::list_directory(retroarch.path + dir))
        {
            const std::string &name = entry.name;
            if (entry.directory || name.size() < 6 ||
                name.compare(name.size() - 5, 5, ".info") != 0)
                continue;
            const std::string core_file = name.substr(0, name.size() - 5) + ".so";
            if (std::any_of(emulator.cores.begin(), emulator.cores.end(),
                            [&](const Core &c) { return c.file == core_file; }))
                continue;
            std::string text;
            Core core;
            if (save::read_file(retroarch.path + dir + "/" + name, &text, kMaxInfo) &&
                read_core_info(text, core_file, &core))
                emulator.cores.push_back(std::move(core));
        }
    }

    for (const save::DirectoryEntry &folder : save::list_directory(retroarch.path + "/content"))
    {
        // A folder named as ES-DE names them (content/gba) joins the system
        // of its full name: one GBA tab, not a GBA and a gba.
        if (!folder.directory || folder.name.front() == '.')
            continue;
        const std::string known = system_of_folder(folder.name, emulator);
        add_system_folder(emulator, known.empty() ? folder.name : known,
                          retroarch.path + "/content/" + folder.name,
                          "/app0/content/" + folder.name, roms);
    }
    sort_systems(emulator);
    return emulator;
}

// Asked for every game of a server, thousands at a time and between two
// frames when its list opens: nothing is copied to compare it.
std::string system_of_folder(std::string_view name, const Emulator &emulator)
{
    const auto is = [name](std::string_view other)
    {
        return name.size() == other.size() &&
               std::equal(name.begin(), name.end(), other.begin(),
                          [](char a, char b)
                          {
                              return std::tolower(static_cast<unsigned char>(a)) ==
                                     std::tolower(static_cast<unsigned char>(b));
                          });
    };
    const auto among = [&is](std::string_view names)
    {
        while (!names.empty())
        {
            const std::size_t end = std::min(names.find(' '), names.size());
            if (is(names.substr(0, end)))
                return true;
            names.remove_prefix(std::min(end + 1, names.size()));
        }
        return false;
    };
    for (const ShortName &entry : kShortNames)
    {
        if (is(entry.database) || is(entry.esde) || is(entry.name) || among(entry.also))
            return entry.database;
    }
    // A system a core plays that the table does not know, by its full name.
    for (const Core &core : emulator.cores)
    {
        const auto known = std::find_if(core.databases.begin(), core.databases.end(), is);
        if (known != core.databases.end())
            return *known;
    }
    return "";
}

std::vector<std::string> known_systems(const Emulator &emulator)
{
    std::vector<std::string> systems;
    for (const Core &core : emulator.cores)
    {
        for (const std::string &database : core.databases)
        {
            if (std::find(systems.begin(), systems.end(), database) == systems.end())
                systems.push_back(database);
        }
    }
    std::sort(systems.begin(), systems.end(), [](const std::string &a, const std::string &b)
              { return short_system_name(a) < short_system_name(b); });
    return systems;
}

int scan_rom_folder(Emulator &emulator, const std::string &path, const std::string &system,
                    std::vector<Title> *roms)
{
    const std::string folder = without_last_slash(path);
    const std::size_t slash = folder.rfind('/');
    const std::string name = slash == std::string::npos ? folder : folder.substr(slash + 1);
    const std::string own = !system.empty() ? system : system_of_folder(name, emulator);
    int added = 0;
    if (!own.empty())
        added = add_system_folder(emulator, own, folder, folder, roms);
    else
    {
        // A folder of system folders, as ES-DE keeps them: roms/gba, roms/nds.
        for (const save::DirectoryEntry &entry : save::list_directory(folder))
        {
            if (!entry.directory || entry.name.front() == '.')
                continue;
            const std::string inner = system_of_folder(entry.name, emulator);
            if (!inner.empty())
                added += add_system_folder(emulator, inner, folder + "/" + entry.name,
                                           folder + "/" + entry.name, roms);
        }
    }
    sort_systems(emulator);
    return added;
}

namespace
{

constexpr KnownEmulator kKnownEmulators[] = {
    {"retroarch", "RetroArch", i18n::marked("Every system its cores play")},
    {"porpoise", "Porpoise", i18n::marked("GameCube, Wii")},
    {"ps5sx2", "PS5SX2", i18n::marked("PS2")},
    {"psswanstation", "PSwanStation", i18n::marked("PS1")},
    {"eden", "ProsperoEden", i18n::marked("Switch")},
    {"mariachii", "Mariachii", i18n::marked("Switch 2")},
    {"eglantine", "EglantinePS5", i18n::marked("Switch, Switch 2")},
    {"ecam", "PS5-ECAM", i18n::marked("Wii U, 3DS, DS, Switch")},
    {"ps5x360", "PS5X360", i18n::marked("Xbox 360")},
    {"ps5sx3", "PS5SX3", i18n::marked("PS3")},
};
constexpr const char *kPs3 = "Sony - PlayStation 3";
constexpr const char *kPs1 = "Sony - PlayStation";
constexpr const char *kGameCube = "Nintendo - GameCube";
constexpr const char *kWii = "Nintendo - Wii";
constexpr const char *kPs2 = "Sony - PlayStation 2";
constexpr const char *kWiiU = "Nintendo - Wii U";
constexpr const char *k3ds = "Nintendo - Nintendo 3DS";
constexpr const char *kDs = "Nintendo - Nintendo DS";
constexpr const char *kSwitch = "Nintendo - Switch";
constexpr const char *kSwitch2 = "Nintendo - Switch 2";
constexpr const char *kXbox360 = "Microsoft - Xbox 360";
// PS5-ECAM's sides, as its library.json and its covers folders name them.
struct EcamSide
{
    const char *side;
    const char *system;
};
constexpr EcamSide kEcamSides[] = {
    {"wiiu", kWiiU},
    {"3ds", k3ds},
    {"ds", kDs},
    {"switch", kSwitch},
};
constexpr std::size_t kDiscHead = 1024; // enough for every header read_nintendo_disc knows

std::uint32_t big32(std::string_view bytes, std::size_t at)
{
    if (at + 4 > bytes.size())
        return 0;
    return static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[at])) << 24 |
           static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[at + 1])) << 16 |
           static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[at + 2])) << 8 |
           static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[at + 3]));
}

std::uint32_t little32(std::string_view bytes, std::size_t at)
{
    if (at + 4 > bytes.size())
        return 0;
    return static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[at])) |
           static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[at + 1])) << 8 |
           static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[at + 2])) << 16 |
           static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[at + 3])) << 24;
}

// The header GameCube and Wii discs start with: the game's ID, a magic word
// that says which console, and the title.
bool disc_header(std::string_view head, std::size_t at, Disc *disc)
{
    if (head.size() < at + 0x60)
        return false;
    if (big32(head, at + 0x1c) == 0xC2339F3Du)
        disc->system = kGameCube;
    else if (big32(head, at + 0x18) == 0x5D1C9EA3u)
        disc->system = kWii;
    else
        return false;
    disc->id.clear();
    for (std::size_t i = 0; i < 6; ++i)
    {
        const char c = head[at + i];
        if (std::isalnum(static_cast<unsigned char>(c)) == 0)
        {
            disc->id.clear();
            break;
        }
        disc->id += c;
    }
    const std::string_view name = head.substr(at + 0x20, 0x40);
    disc->title = trim(name.substr(0, std::min(name.find('\0'), name.size())));
    // Some titles are Shift-JIS; a name that is not plain text is left out.
    if (std::any_of(disc->title.begin(), disc->title.end(),
                    [](char c) {
                        return static_cast<unsigned char>(c) < 0x20 ||
                               static_cast<unsigned char>(c) > 0x7e;
                    }))
        disc->title.clear();
    return true;
}

std::string read_head(const std::string &file)
{
    std::string head(kDiscHead, '\0');
    std::FILE *in = std::fopen(file.c_str(), "rb");
    if (in == nullptr)
        return "";
    const std::size_t got = std::fread(head.data(), 1, head.size(), in);
    std::fclose(in);
    head.resize(got);
    return head;
}

// Bytes of a file from an offset; fewer (or none) when it ends first.
std::string read_at(std::FILE *in, long long offset, std::size_t size)
{
    std::string bytes(size, '\0');
    if (fseeko(in, static_cast<off_t>(offset), SEEK_SET) != 0)
        return "";
    bytes.resize(std::fread(bytes.data(), 1, size, in));
    return bytes;
}

// Where a file or a folder is on a disc image, and how its sectors lie there.
struct OnDisc
{
    long long sector = 0; // bytes of the image a sector takes
    long long data = 0;   // of those, the ones before its 2048 bytes of data
    std::uint32_t place = 0;
    std::uint32_t size = 0;
};

std::string read_sector(std::FILE *in, const OnDisc &disc, std::uint32_t sector)
{
    return read_at(in, static_cast<long long>(sector) * disc.sector + disc.data, 2048);
}

// The sectors one takes: one at least, and no more than this many, whatever a
// damaged disc says.
std::uint32_t sectors_of(const OnDisc &one, std::uint32_t most)
{
    return std::clamp(one.size / 2048 + (one.size % 2048 != 0 ? 1u : 0u), 1u, most);
}

// Looks for one by its path on the disc ("PS3_GAME/PARAM.SFO") in its file
// system (ISO 9660): the volume descriptor (sector 16) says where the root
// folder is, and each folder where what is in it is. A sector is 2048 bytes of
// data, alone or inside 2352 raw ones, the data 24 bytes in (mode 2, every
// PlayStation disc) or 16 (mode 1).
bool find_on_disc(std::FILE *in, std::string_view path, OnDisc *found)
{
    std::string volume;
    for (const OnDisc layout : {OnDisc{2352, 24}, OnDisc{2048, 0}, OnDisc{2352, 16}})
    {
        volume = read_sector(in, layout, 16);
        *found = layout;
        if (volume.size() >= 190 && volume.compare(1, 5, "CD001") == 0)
            break;
        volume.clear();
    }
    if (volume.empty())
        return false;
    // A record says the place of what it names at +2, and the size at +10. The
    // root folder's is at 156.
    found->place = little32(volume, 158);
    found->size = little32(volume, 166);
    while (!path.empty())
    {
        const std::size_t end = std::min(path.find('/'), path.size());
        const std::string wanted = lower(path.substr(0, end));
        path.remove_prefix(std::min(end + 1, path.size()));
        const std::uint32_t first = found->place;
        const std::uint32_t sectors = sectors_of(*found, 8); // some 300 names
        bool here = false;
        for (std::uint32_t i = 0; i < sectors && !here; ++i)
        {
            const std::string folder = read_sector(in, *found, first + i);
            std::size_t at = 0;
            while (at + 34 <= folder.size())
            {
                const auto length = static_cast<unsigned char>(folder[at]);
                if (length == 0)
                    break; // the rest of this sector is empty
                const auto name_length = static_cast<unsigned char>(folder[at + 32]);
                if (length < 34 || at + length > folder.size() || 33u + name_length > length)
                    break;
                // "SYSTEM.CNF;1": which version of the file it is comes last.
                std::string_view name(folder.data() + at + 33, name_length);
                name = name.substr(0, name.find(';'));
                if (lower(name) == wanted)
                {
                    found->place = little32(folder, at + 2);
                    found->size = little32(folder, at + 10);
                    here = true;
                    break;
                }
                at += length;
            }
        }
        if (!here)
            return false;
    }
    return true;
}

// A small file on a disc image, in whole sectors. Empty where it is not there.
std::string file_on_disc(std::FILE *in, std::string_view path)
{
    OnDisc file;
    std::string bytes;
    if (!find_on_disc(in, path, &file))
        return bytes;
    const std::uint32_t sectors = sectors_of(file, kMaxInfo / 2048);
    for (std::uint32_t i = 0; i < sectors; ++i)
        bytes += read_sector(in, file, file.place + i);
    return bytes;
}

bool porpoise_takes(const std::string &ext)
{
    // .wad: a WiiWare or Virtual Console download, which Porpoise installs
    // and starts like a disc.
    for (const char *known : {"iso", "gcm", "rvz", "wia", "wbfs", "ciso", "gcz", "wad"})
    {
        if (ext == known)
            return true;
    }
    return false;
}

// The system a PS5-ECAM game's file is for, from its extension (empty when
// PS5-ECAM does not take it): Cemu, Azahar, melonDS and Eden's own formats.
std::string ecam_system(const std::string &ext)
{
    for (const char *known : {"tmd", "wua", "wud", "wux", "rpx"})
    {
        if (ext == known)
            return kWiiU;
    }
    for (const char *known : {"3ds", "cci", "cia", "cxi", "3dsx"})
    {
        if (ext == known)
            return k3ds;
    }
    if (ext == "nds")
        return kDs;
    for (const char *known : {"xci", "nsp", "nro"})
    {
        if (ext == known)
            return kSwitch;
    }
    return "";
}

bool ecam_takes(const std::string &system, const std::string &ext)
{
    // melonDS opens a DS game zipped, as No-Intro sets come.
    return ecam_system(ext) == system || (system == kDs && ext == "zip");
}

bool ecam_plays(const std::string &system)
{
    return std::any_of(std::begin(kEcamSides), std::end(kEcamSides),
                       [&system](const EcamSide &side) { return system == side.system; });
}

bool ps2_takes(const std::string &ext)
{
    for (const char *known : {"iso", "chd", "cso", "zso"})
    {
        if (ext == known)
            return true;
    }
    return false;
}

// PSwanStation's discs (a .bin goes with its .cue, which is the game).
bool swan_takes(const std::string &ext)
{
    for (const char *known : {"chd", "cue", "iso", "img", "pbp", "ecm", "mds"})
    {
        if (ext == known)
            return true;
    }
    return false;
}

// ProsperoEden's Switch games.
bool eden_takes(const std::string &ext)
{
    return ext == "xci" || ext == "nsp" || ext == "nro";
}

// The 16-digit title ID a Switch dump has in its name, in brackets; empty where
// it has none.
std::string_view switch_id(std::string_view name)
{
    for (std::size_t at = name.find('['); at != std::string_view::npos; at = name.find('[', at + 1))
    {
        if (at + 17 >= name.size() || name[at + 17] != ']')
            continue;
        const std::string_view id = name.substr(at + 1, 16);
        if (std::all_of(id.begin(), id.end(),
                        [](char c) { return std::isxdigit(static_cast<unsigned char>(c)) != 0; }))
            return id;
    }
    return {};
}

// A Switch update or add-on kept beside the games (it is installed into the
// emulator, not played). Dumps name them by their title ID, which ends in 000
// only for a game itself ([0100ABCD12345800] is its update), or by a tag.
bool switch_add_on(std::string_view file)
{
    const std::string name = lower(file);
    for (const char *tag :
         {"[dlc", "(dlc", "[upd", "(upd", "[update", "(update", "[addon", "[add-on", "[patch"})
    {
        if (name.find(tag) != std::string::npos)
            return true;
    }
    const std::string_view id = switch_id(name);
    return !id.empty() && id.substr(13) != "000";
}

// The emulators of the Switch's and the Switch 2's games alone.
bool plays_switch(std::string_view key)
{
    return key == "eden" || key == "eglantine" || key == "mariachii";
}

// The system that a file in a folder of one of those is a game of; empty for
// what that one does not take. A .nup is always the Switch 2's; of the other
// dumps the title ID tells (its games' begin with 0400, the Switch's with 0100).
std::string switch_system(std::string_view key, std::string_view file)
{
    const std::string ext = extension_of(file);
    if (key == "mariachii")
        return ext == "nup" || ext == "nro" ? kSwitch2 : "";
    if (key == "eglantine" &&
        (ext == "nup" || (eden_takes(ext) && switch_id(file).substr(0, 4) == "0400")))
        return kSwitch2;
    return eden_takes(ext) ? kSwitch : "";
}

// The program an unpacked Switch game starts from, empty where the folder is
// none. A game with updates may be kept as base/ and updates/.
std::string unpacked_program(const std::string &folder)
{
    for (const char *inner : {"/exefs/main", "/base/exefs/main"})
    {
        struct stat info = {};
        std::string program = folder + inner;
        if (::stat(program.c_str(), &info) == 0 && S_ISREG(info.st_mode))
            return program;
    }
    return "";
}

// A folder of Switch updates or add-ons, by its name.
bool switch_add_on_folder(std::string_view folder)
{
    const std::string name = lower(folder);
    for (const char *known : {"dlc", "dlcs", "update", "updates", "upd", "patches", "addons",
                              "add-ons", "nand", "keys", "cache", "config", "covers", "shaders"})
    {
        if (name == known)
            return true;
    }
    return false;
}

// An Xbox 360 executable's header is a few kilobytes; its execution info is
// in the first 64.
constexpr std::size_t kXexHead = 64u << 10;
// The root folder of an Xbox disc is one or two sectors; anything near this
// is not one.
constexpr std::uint32_t kMaxXboxFolder = 1u << 20;
constexpr long long kXboxSector = 2048;

// size bytes at offset (a disc is several gigabytes: a 64-bit offset).
bool read_at(std::FILE *in, long long offset, std::size_t size, std::string *out)
{
    out->assign(size, '\0');
    if (::fseeko(in, static_cast<off_t>(offset), SEEK_SET) != 0)
        return false;
    const std::size_t got = std::fread(out->data(), 1, size, in);
    out->resize(got);
    return got == size;
}

// The disc's default.xex, read through XDVDFS, the Xbox's disc file system:
// its volume descriptor (sector 32 of the game partition, which starts where
// the disc's kind puts it) names the root folder, a binary tree of entries.
std::string xbox_disc_title_id(const std::string &path)
{
    std::FILE *in = std::fopen(path.c_str(), "rb");
    if (in == nullptr)
        return "";
    std::string id;
    // A bare game partition (extracted), XGD3, XGD2, then XGD1.
    for (const long long partition : {0LL, 0x2080000LL, 0xFD90000LL, 0x18300000LL})
    {
        std::string volume;
        if (!read_at(in, partition + 32 * kXboxSector, 28, &volume) ||
            volume.compare(0, 20, "MICROSOFT*XBOX*MEDIA") != 0)
            continue;
        const std::uint32_t root = little32(volume, 20);
        const std::uint32_t size = little32(volume, 24);
        std::string folder;
        if (size == 0 || size > kMaxXboxFolder ||
            !read_at(in, partition + root * kXboxSector, size, &folder))
            break;
        // Each entry: left and right subtrees (in 4-byte steps from the
        // folder's start, 0 for none), first sector, size, attributes, the
        // name's length, the name. 0xFFFF pads a sector's end.
        std::vector<std::size_t> todo = {0};
        for (int steps = 0; !todo.empty() && steps < 4096; ++steps)
        {
            const std::size_t at = todo.back();
            todo.pop_back();
            if (at + 14 > folder.size())
                continue;
            const std::uint32_t links = little32(folder, at);
            const std::uint32_t left = links & 0xffffu;
            const std::uint32_t right = links >> 16;
            if (left == 0xffffu)
                continue;
            const std::size_t length = static_cast<unsigned char>(folder[at + 13]);
            if (at + 14 + length <= folder.size() &&
                lower(folder.substr(at + 14, length)) == "default.xex")
            {
                std::string head;
                const std::uint32_t file_size = little32(folder, at + 8);
                read_at(in, partition + little32(folder, at + 4) * kXboxSector,
                        std::min<std::size_t>(file_size, kXexHead), &head);
                id = xex_title_id(head);
                break;
            }
            if (left != 0)
                todo.push_back(left * 4);
            if (right != 0)
                todo.push_back(right * 4);
        }
        break;
    }
    std::fclose(in);
    return id;
}

// "... (Disc 2)" and later: PSwanStation shows a game on several discs once,
// from its first, and changes discs while it plays.
bool later_disc(const std::string &file)
{
    const std::string name = lower(file);
    const std::size_t at = name.find("(disc ");
    return at != std::string::npos && at + 6 < name.size() && name[at + 6] >= '2' &&
           name[at + 6] <= '9';
}

// The archives a playlist lists more than one game of, by their paths.
std::unordered_set<std::string> archives_of_several(const json::Value &items)
{
    std::unordered_map<std::string, std::string> first; // archive: the first of its games
    std::unordered_set<std::string> several;
    for (const json::Value &item : items.elements())
    {
        const std::string path = item["path"].string_or("");
        const std::size_t end = archive_end(path);
        if (end == std::string::npos)
            continue;
        const auto [at, fresh] = first.try_emplace(path.substr(0, end), path);
        if (!fresh && at->second != path)
            several.insert(at->first);
    }
    return several;
}

// The lines of a small file, trimmed, but for the empty ones.
std::vector<std::string> lines_of(const std::string &file)
{
    std::string text;
    if (!save::read_file(file, &text, kMaxInfo))
        return {};
    return split(text, '\n', false);
}

// The folder of every slot a drive can be at.
std::vector<std::string> all_drives(const std::string &mounts)
{
    std::vector<std::string> drives = at_other_slots(mounts + "/usb0/ORION", mounts);
    for (std::string &drive : drives)
        drive.erase(drive.rfind('/'));
    drives.insert(drives.begin(), mounts + "/usb0");
    return drives;
}

// Where PS5SX3 keeps its games, its settings and its logs, as it works that
// out itself: a folder beside its program, unless a file there says another.
// Of one on a drive that is at another slot by now the mark it left there tells.
std::string ps5sx3_data(const std::string &title, const std::string &mounts)
{
    const std::string beside = title + "/rpcs3";
    if (const std::vector<std::string> root = lines_of(title + "/rpcs3-root.txt");
        !root.empty() && root.front().front() == '/')
        return without_last_slash(
            root.front().rfind("/app0/", 0) == 0 ? title + root.front().substr(5) : root.front());
    // It was moved to a drive: only in the title's usual place does it look.
    const bool usual = title.ends_with("/data/homebrew/PPSA99303");
    std::string place;
    std::string mark;
    if (usual)
    {
        for (const std::string &line : lines_of(title + "/rpcs3-location.txt"))
        {
            if (line.rfind("where=/", 0) == 0)
                place = without_last_slash(line.substr(6));
            else if (line.rfind("id=", 0) == 0)
                mark = line;
        }
    }
    if (!place.empty())
    {
        if (is_folder(place))
            return place;
        for (const std::string &other : at_other_slots(place, mounts))
        {
            const std::vector<std::string> marks = lines_of(other + "/../ps5sx3-data.txt");
            if (!mark.empty() && std::find(marks.begin(), marks.end(), mark) != marks.end())
                return other;
        }
        return beside; // its drive is not plugged in
    }
    // Its first versions kept everything in /data/rpcs3. It stays there where
    // it runs from any other folder than its usual one. Where it has run there
    // are its logs.
    const std::string old = "/data/rpcs3";
    for (const char *inner : {"/logs", ""})
    {
        for (const std::string &folder : {usual ? beside : old, usual ? old : beside})
        {
            if (is_folder(folder + inner))
                return folder;
        }
    }
    return beside;
}

// The folders PS5SX3 looks in for games, in its own order and as it spells them
// itself: it takes a game to start from one of these alone (start_note). The
// last ones are those it lists, which has the player's in it.
std::vector<std::string> ps5sx3_folders(const std::string &data, const std::string &mounts)
{
    std::vector<std::string> folders = {data + "/games", data + "/iso"};
    std::vector<std::string> tops = all_drives(mounts);
    tops.insert(tops.begin(), "/data");
    for (const std::string &top : tops)
    {
        for (const char *name : {"/PS3ISO", "/GAMES", "/ps3", "/PS3"})
            folders.push_back(top + name);
    }
    for (const std::string &line : lines_of(data + "/config/disc-game-folders.txt"))
    {
        if (line.rfind("folder=", 0) == 0 && line.size() > 7)
            folders.push_back(without_last_slash(line.substr(7)));
    }
    return folders;
}

// The folders an emulator looks in by itself, as ORION sees them. mounts:
// where the console has its drives ("/mnt").
std::vector<std::string> own_folders(const EmulatorApp &app, const std::string &mounts)
{
    const std::string &key = app.key;
    const std::string &root = app.root;
    if (key == "mariachii")
    {
        std::vector<std::string> folders = {std::string(kMariachiiData) + "/roms"};
        for (const std::string &drive : all_drives(mounts))
            folders.push_back(drive + "/mariachii/roms");
        return folders;
    }
    if (key == "psswanstation")
    {
        // Its games folder, those of SwanStationPS5 (another port of the same
        // emulator, with the same command line), and a folder of PS1 games at
        // the top of a drive ("USB drives" in its settings).
        std::vector<std::string> folders = {root + "/games", std::string(kSwanPs5Data) + "/games",
                                            "/data/PSXS5/games"};
        for (const std::string &drive : all_drives(mounts))
        {
            for (const char *name :
                 {"/psx", "/PSX", "/ps1", "/PS1", "/playstation", "/PlayStation"})
                folders.push_back(drive + name);
        }
        return folders;
    }
    if (key == "porpoise")
        return {root + "/porpoise/games", "/data/porpoise/games", "/data/games", "/data/roms",
                "/data/iso"};
    if (key == "ps5x360")
    {
        // Its own default locations: a folder per game, or disc images.
        std::vector<std::string> folders = {root + "/assets/roms", "/data/xbox360"};
        for (const char *drive : {"/usb0/", "/usb1/", "/usb2/", "/usb3/", "/ext0/", "/ext1/"})
            folders.push_back(mounts + drive + "xbox360");
        return folders;
    }
    if (key == "ps5sx3")
    {
        // Its games folder (where it copies discs to), then the PS3 folder at
        // the top of a drive: by this name first, which is not PS5SX3's order,
        // as the games there have always been listed from (a star and a play
        // time are kept by a game's path). Then all the others.
        std::vector<std::string> folders = {app.data + "/games"};
        for (const char *drive : {"/usb0/", "/usb1/", "/usb2/", "/usb3/", "/ext0/", "/ext1/"})
        {
            for (const char *name : {"PS3", "ps3"})
                folders.push_back(mounts + drive + name);
        }
        const std::vector<std::string> all = ps5sx3_folders(app.data, mounts);
        folders.insert(folders.end(), all.begin(), all.end());
        return folders;
    }
    if (key != "ps5sx2")
        return {};
    std::vector<std::string> folders = {"/data/PCSX2/games", "/data/PCSX2"};
    for (const std::string &drive : all_drives(mounts))
    {
        for (const char *name : {"/PS2", "/PCSX2/games", "/PS5SX2/games"})
            folders.push_back(drive + name);
    }
    return folders;
}

// The file as the emulator sees it: its own folder is /app0 to it.
std::string seen_by(const EmulatorApp &app, const std::string &path)
{
    if (!app.root.empty() && path.size() > app.root.size() &&
        path.compare(0, app.root.size(), app.root) == 0 && path[app.root.size()] == '/')
        return "/app0" + path.substr(app.root.size());
    return path;
}

// Games found, sorted by name, onto their systems (made when there is none
// yet, with the RetroArch cores that play it) and appended to *roms.
int place_games(Emulator &emulator, std::vector<Title> &found, std::vector<Title> *roms)
{
    std::sort(found.begin(), found.end(),
              [](const Title &a, const Title &b) { return a.name < b.name; });
    int added = 0;
    for (Title &rom : found)
    {
        const auto at = system_for(emulator, rom.system);
        if (at->games >= static_cast<int>(kMaxRomsPerSystem))
            continue;
        ++at->games;
        ++added;
        roms->push_back(std::move(rom));
    }
    return added;
}

// The same, with the games counted for the emulators that start them.
void place_found(Emulator &emulator, std::vector<Title> &found, std::vector<Title> *roms)
{
    const std::size_t before = roms->size();
    place_games(emulator, found, roms);
    for (std::size_t i = before; i < roms->size(); ++i)
    {
        for (EmulatorApp &app : emulator.apps)
        {
            if (app.title_id == (*roms)[i].launcher)
                ++app.games;
        }
    }
}

// Whether a game in an emulator's own list is still one: not when it is gone
// from a folder that is there. When it is at another slot, *elsewhere is its
// file there, and *swapped tells at the end which it is: deleted, or on a drive
// that another took the place of (none given: such a game counts as deleted).
bool still_listed(FolderIndex &folders, const std::string &path, SwappedDrives *swapped,
                  std::string *elsewhere)
{
    if (folders.gone(path))
    {
        if (swapped != nullptr)
            *elsewhere = folders.at_another_slot(path);
        return !elsewhere->empty();
    }
    if (swapped != nullptr && folders.folder_of(path))
        swapped->there(path);
    return true;
}

// One folder's games for PS5-ECAM (system: the side whose folder it is, or
// empty to tell from each file). A Wii U game kept as its NUS files is a
// folder holding title.tmd, which is what PS5-ECAM starts.
int add_ecam_folder(Emulator &emulator, std::size_t app_index, const std::string &dir,
                    const std::string &system, std::vector<Title> *roms)
{
    const EmulatorApp &app = emulator.apps[app_index];
    std::unordered_set<std::string> listed;
    for (const Title &rom : *roms)
        listed.insert(rom.id);
    std::vector<Title> found;
    // name: what the game is called by, its folder's for a title.tmd ("."
    // so that rom_display_name keeps all of it).
    const auto add = [&](const std::string &path, const std::string &name, const std::string &ext)
    {
        const std::string own = !system.empty() ? system : ecam_system(ext);
        if (own.empty() || !ecam_takes(own, ext))
            return;
        Title rom;
        rom.rom = path;
        rom.id = rom_id(path);
        if (!listed.insert(rom.id).second)
            return;
        rom.system = own;
        rom.name = rom_display_name(name, own);
        rom.launcher = app.title_id;
        rom.category = Category::game;
        rom.platform = Platform::unknown;
        rom.source = Source::image;
        rom.path = path;
        found.push_back(std::move(rom));
    };
    const std::size_t slash = dir.rfind('/');
    const std::string folder_name = slash == std::string::npos ? dir : dir.substr(slash + 1);
    for (const save::DirectoryEntry &entry : save::list_directory(dir))
    {
        if (entry.name.front() == '.')
            continue;
        const std::string path = dir + "/" + entry.name;
        if (entry.directory)
        {
            struct stat info = {};
            const std::string tmd = path + "/title.tmd";
            if (::stat(tmd.c_str(), &info) == 0 && S_ISREG(info.st_mode))
                add(tmd, entry.name + ".", "tmd");
        }
        else if (entry.name == "title.tmd")
            add(path, folder_name + ".", "tmd");
        else
            add(path, entry.name, extension_of(entry.name));
    }
    const int added = place_games(emulator, found, roms);
    emulator.apps[app_index].games += added;
    return added;
}

// A game of an emulator's own folders. name: what it is called by, a file's
// name, or a folder's with a "." after it (so that all of that is kept).
Title game_title(const EmulatorApp &app, const std::string &path, const std::string &system,
                 std::string_view name)
{
    Title rom;
    rom.rom = seen_by(app, path);
    rom.id = rom_id(rom.rom);
    rom.system = system;
    rom.name = rom_display_name(name, system);
    rom.launcher = app.title_id;
    rom.category = Category::game;
    rom.platform = Platform::unknown;
    rom.source = Source::image;
    rom.path = path;
    return rom;
}

// One folder's games for PSwanStation, with the covers it keeps:
// covers/<file name>.png or .jpg, in its folder or its data folder.
int add_swan_folder(Emulator &emulator, std::size_t app_index, const std::string &dir,
                    const std::string &system, std::vector<Title> *roms)
{
    if (!system.empty() && system != kPs1)
        return 0;
    const EmulatorApp &app = emulator.apps[app_index];
    std::unordered_set<std::string> listed;
    for (const Title &rom : *roms)
        listed.insert(rom.id);
    FolderIndex pictures;
    std::vector<Title> found;
    for (const save::DirectoryEntry &entry : save::list_directory(dir))
    {
        if (entry.directory || entry.name.front() == '.' || !swan_takes(extension_of(entry.name)) ||
            later_disc(entry.name))
            continue;
        Title rom = game_title(app, dir + "/" + entry.name, kPs1, entry.name);
        if (!listed.insert(rom.id).second)
            continue;
        const std::string stem(stem_of(entry.name));
        for (const std::string &folder : {app.root + "/covers", std::string(kSwanData) + "/covers",
                                          std::string(kSwanPs5Data) + "/covers"})
        {
            for (const char *kind : {".png", ".jpg"})
            {
                if (rom.icon.empty() && pictures.has(folder + "/" + stem + kind))
                    rom.icon = folder + "/" + stem + kind;
            }
        }
        found.push_back(std::move(rom));
    }
    const int added = place_games(emulator, found, roms);
    emulator.apps[app_index].games += added;
    return added;
}

// The picture Mariachii shows for a game: in the game's own folder, where it
// has one (folder), or in its covers folder by the game's title ID or its name.
std::string mariachii_cover(const std::string &path, const std::string &folder,
                            FolderIndex *pictures)
{
    std::vector<std::string> places;
    if (!folder.empty())
        places = {folder + "/cover", folder + "/icon"};
    for (const std::string &name : {art_stem(path), std::string(file_of(folder))})
    {
        const std::string kept = std::string(kMariachiiData) + "/covers/";
        std::string id(switch_id(name));
        std::transform(id.begin(), id.end(), id.begin(), [](char c)
                       { return static_cast<char>(std::toupper(static_cast<unsigned char>(c))); });
        if (!id.empty())
            places.push_back(kept + id);
        if (!name.empty())
            places.push_back(kept + name);
    }
    for (const std::string &place : places)
    {
        for (const char *kind : {".png", ".jpg", ".jpeg", ".tga"})
        {
            if (pictures->has(place + kind))
                return place + kind;
        }
    }
    return "";
}

// Of the files in a folder that Mariachii takes for one game, the one it
// starts: the largest of its packages (the others are that one's updates and
// add-ons, whatever they are called), else the first of its programs.
void keep_one_game(const std::string &dir, std::vector<std::string> *files)
{
    const auto rank = [&dir](const std::string &file)
    {
        struct stat info = {};
        const bool package = extension_of(file) == "nup";
        const bool read = package && ::stat((dir + "/" + file).c_str(), &info) == 0;
        return std::make_tuple(!package, read ? -static_cast<long long>(info.st_size) : 0LL, file);
    };
    const auto first = std::min_element(files->begin(), files->end(),
                                        [&rank](const std::string &a, const std::string &b)
                                        { return rank(a) < rank(b); });
    if (first != files->end())
        *files = {std::string(*first)};
}

// One folder's games for an emulator of the Switch or the Switch 2: files, and
// for the Switch 2's also games kept unpacked, each a folder. Covers as the
// emulator keeps them: ProsperoEden's and EglantinePS5's by title
// (eden_covers), Mariachii's by name. of_one_game: a folder in Mariachii's own,
// which is one game to it (keep_one_game).
int add_switch_folder(Emulator &emulator, std::size_t app_index, const std::string &dir,
                      const std::string &system, std::vector<Title> *roms, bool of_one_game)
{
    const EmulatorApp &app = emulator.apps[app_index];
    const std::vector<std::string> plays = known_systems(emulator, app.key);
    if (!system.empty() && std::find(plays.begin(), plays.end(), system) == plays.end())
        return 0;
    const bool mariachii = app.key == "mariachii";
    const bool one = mariachii && of_one_game;
    std::unordered_set<std::string> listed;
    for (const Title &rom : *roms)
        listed.insert(rom.id);
    std::unordered_map<std::string, std::string> covers;
    if (!mariachii)
        covers = eden_covers(app.key == "eden" ? kEdenData : kEglantineData);
    FolderIndex pictures;
    std::vector<Title> found;
    const auto add = [&](const std::string &path, const std::string &own, std::string_view name)
    {
        Title rom = game_title(app, path, own, name);
        if (!listed.insert(rom.id).second)
            return;
        if (mariachii)
            rom.icon = mariachii_cover(path, one ? dir : game_folder(path), &pictures);
        else if (const auto cover = covers.find(art_key(rom.name)); cover != covers.end())
            rom.icon = cover->second;
        found.push_back(std::move(rom));
    };
    const auto add_unpacked = [&](const std::string &folder)
    {
        const std::string program = app.key == "eden" ? std::string() : unpacked_program(folder);
        if (program.empty())
            return false;
        const std::string name = art_stem(program);
        const std::string_view id = switch_id(name);
        const bool first = !mariachii && (id.empty() ? system == kSwitch : id.starts_with("0100"));
        add(program, first ? kSwitch : kSwitch2, name + ".");
        return true;
    };
    std::vector<std::string> files;
    if (!add_unpacked(dir))
    {
        for (const save::DirectoryEntry &entry : save::list_directory(dir))
        {
            if (entry.name.front() == '.' || switch_add_on(entry.name))
                continue;
            if (!entry.directory && !switch_system(app.key, entry.name).empty())
                files.push_back(entry.name);
            else if (entry.directory && !switch_add_on_folder(entry.name))
                add_unpacked(dir + "/" + entry.name);
        }
    }
    if (one)
        keep_one_game(dir, &files);
    for (const std::string &file : files)
    {
        const std::string own = switch_system(app.key, file);
        // The folder's word for a dump whose name does not tell, and its name
        // where it is one game.
        add(dir + "/" + file, own == kSwitch && !system.empty() ? system : own,
            one ? std::string(file_of(dir)) + "." : file);
    }
    const int added = place_games(emulator, found, roms);
    emulator.apps[app_index].games += added;
    return added;
}

// One folder's games for PS5X360: disc images, and folders holding an
// extracted game's default.xex (named for the folder). Covers as it keeps
// them: cover.png or cover.jpg in a game's folder, or a picture named as the
// disc beside it.
int add_x360_folder(Emulator &emulator, std::size_t app_index, const std::string &dir,
                    const std::string &system, std::vector<Title> *roms)
{
    if (!system.empty() && system != kXbox360)
        return 0;
    const EmulatorApp &app = emulator.apps[app_index];
    std::unordered_set<std::string> listed;
    for (const Title &rom : *roms)
        listed.insert(rom.id);
    const std::size_t slash = dir.rfind('/');
    const std::string folder_name = slash == std::string::npos ? dir : dir.substr(slash + 1);
    FolderIndex files;
    std::vector<Title> found;
    // name: what the game is called by ("." keeps all of a folder's name).
    const auto add = [&](const std::string &path, const std::string &name,
                         const std::vector<std::string> &covers)
    {
        Title rom;
        rom.rom = seen_by(app, path);
        rom.id = rom_id(rom.rom);
        if (!listed.insert(rom.id).second)
            return;
        rom.system = kXbox360;
        rom.name = rom_display_name(name);
        for (const std::string &cover : covers)
        {
            if (rom.icon.empty() && files.has(cover))
                rom.icon = cover;
        }
        rom.launcher = app.title_id;
        rom.category = Category::game;
        rom.platform = Platform::unknown;
        rom.source = Source::image;
        rom.path = path;
        found.push_back(std::move(rom));
    };
    // A digital game's package in `folder`, its title ID folder, or a
    // folder named for the game around that: <folder>[/<title ID>]/<type>/<file>.
    const auto package = [&](const std::string &folder, std::string *name) -> std::string
    {
        std::vector<std::string> tries = {folder};
        for (const save::DirectoryEntry &inner : save::list_directory(folder))
        {
            if (inner.directory && inner.name.size() == 8)
                tries.push_back(folder + "/" + inner.name);
        }
        for (const std::string &base : tries)
        {
            for (const char *type : {"00007000", "000D0000", "000d0000"})
            {
                const std::string kind = base + "/" + type;
                for (const save::DirectoryEntry &file : save::list_directory(kind))
                {
                    if (file.directory || file.name.front() == '.' ||
                        !extension_of(file.name).empty())
                        continue;
                    std::string head;
                    std::string id;
                    std::FILE *in = std::fopen((kind + "/" + file.name).c_str(), "rb");
                    if (in == nullptr)
                        continue;
                    read_at(in, 0, kStfsHead, &head);
                    std::fclose(in);
                    if (stfs_package(head, &id, name))
                        return kind + "/" + file.name;
                }
            }
        }
        return {};
    };
    for (const save::DirectoryEntry &entry : save::list_directory(dir))
    {
        if (entry.name.front() == '.')
            continue;
        const std::string path = dir + "/" + entry.name;
        if (entry.directory)
        {
            std::string name;
            if (files.has(path + "/default.xex"))
                add(path + "/default.xex", entry.name + ".",
                    {path + "/cover.png", path + "/cover.jpg"});
            else if (const std::string found = package(path, &name); !found.empty())
                // Its own name, unless it has none that can be read; then the
                // folder's (a title ID folder's name is no name, but better
                // than nothing).
                add(found, name_to_show({name, entry.name}) + ".",
                    {path + "/cover.png", path + "/cover.jpg"});
            continue;
        }
        if (entry.name == "default.xex")
        {
            add(path, folder_name + ".", {dir + "/cover.png", dir + "/cover.jpg"});
            continue;
        }
        if (extension_of(entry.name) != "iso")
            continue;
        const std::string stem = entry.name.substr(0, entry.name.rfind('.'));
        // A disc in a folder of its own may be called just game.iso.
        const std::string generic = lower(stem);
        const std::string name =
            generic == "game" || generic == "default" ? folder_name + "." : entry.name;
        add(path, name,
            {dir + "/" + stem + ".png", dir + "/" + stem + ".jpg", dir + "/cover.png",
             dir + "/cover.jpg"});
    }
    const int added = place_games(emulator, found, roms);
    emulator.apps[app_index].games += added;
    return added;
}

// A PS3 game as PS5SX3 takes one: a disc's folder (PS3_GAME/PARAM.SFO in it,
// which names and numbers the game) or a disc image. A folder's game is kept
// by that PARAM.SFO, a file, as every other game here is.
bool ps3_game(const EmulatorApp &app, const std::string &path, bool folder, Title *rom)
{
    const std::size_t slash = path.rfind('/');
    std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    if (folder)
    {
        const std::string sfo = path + "/PS3_GAME/PARAM.SFO";
        std::string bytes;
        if (!save::read_file(sfo, &bytes, kMaxInfo))
            return false;
        Title info;
        if (read_param_sfo(bytes, &info))
        {
            rom->serial = info.id;
            name = name_to_show({info.name, name});
        }
        name += "."; // so that all of it is kept as the name
        rom->rom = sfo;
    }
    else if (extension_of(path) == "iso")
        rom->rom = path;
    else
        return false;
    rom->id = rom_id(rom->rom);
    rom->system = kPs3;
    rom->name = rom_display_name(name);
    rom->launcher = app.title_id;
    rom->category = Category::game;
    rom->platform = Platform::unknown;
    rom->source = Source::image;
    rom->path = rom->rom;
    return true;
}

// Whether a folder is one for the discs of any console, or in one: a drive's
// "games", which PS5SX3 looks in as well. Not its own of that name.
bool of_any_console(const EmulatorApp &app, std::string_view dir)
{
    const std::string own = app.data + "/games";
    for (int i = 0; i < 2; ++i)
    {
        if (lower(file_of(dir)) == "games")
            return dir != own;
        const std::string_view above = folder_of(dir);
        dir = above.substr(0, above.empty() ? 0 : above.size() - 1);
    }
    return false;
}

// Whether a disc image is a PS3's.
bool is_ps3_disc(const std::string &file)
{
    std::FILE *in = std::fopen(file.c_str(), "rb");
    if (in == nullptr)
        return false;
    OnDisc folder;
    const bool found = find_on_disc(in, "PS3_GAME", &folder);
    std::fclose(in);
    return found;
}

// One folder's games for PS5SX3: the folder itself when it is a disc's, or
// the disc folders and disc images in it. Where another console's images may
// be among those, each is asked what it is, as PS5SX3 does.
int add_ps3_folder(Emulator &emulator, std::size_t app_index, const std::string &dir,
                   const std::string &system, std::vector<Title> *roms)
{
    if (!system.empty() && system != kPs3)
        return 0;
    const EmulatorApp &app = emulator.apps[app_index];
    // By the path in small letters: a drive's file system takes PS3/ and
    // ps3/ for one folder, and PS5SX3's list names it either way.
    std::unordered_set<std::string> listed;
    for (const Title &rom : *roms)
    {
        if (rom.system == kPs3)
            listed.insert(lower(rom.rom));
    }
    std::vector<Title> found;
    const auto add = [&](const std::string &path, bool folder)
    {
        Title rom;
        if (ps3_game(app, path, folder, &rom) && listed.insert(lower(rom.rom)).second)
            found.push_back(std::move(rom));
    };
    if (is_folder(dir + "/PS3_GAME"))
        add(dir, true);
    else
    {
        const bool any = of_any_console(app, dir);
        std::unordered_set<std::string> others; // the discs another emulator has
        for (const Title &rom : *roms)
        {
            if (any && rom.system != kPs3)
                others.insert(rom.path);
        }
        for (const save::DirectoryEntry &entry : save::list_directory(dir))
        {
            const std::string path = dir + "/" + entry.name;
            if (entry.name.front() == '.' ||
                (any && !entry.directory && extension_of(path) == "iso" &&
                 (others.count(path) != 0 || !is_ps3_disc(path))))
                continue;
            add(path, entry.directory);
        }
    }
    const int added = place_games(emulator, found, roms);
    emulator.apps[app_index].games += added;
    return added;
}

// One folder's games for an emulator of its own kind; for Porpoise or PS5SX2,
// its discs (system: the player's choice, or empty to tell from each disc).
// Games already listed are skipped. of_one_game: see add_switch_folder.
int add_app_folder(Emulator &emulator, std::size_t app_index, const std::string &dir,
                   const std::string &system, std::vector<Title> *roms, bool of_one_game = false)
{
    const std::string &key = emulator.apps[app_index].key;
    if (key == "psswanstation")
        return add_swan_folder(emulator, app_index, dir, system, roms);
    if (plays_switch(key))
        return add_switch_folder(emulator, app_index, dir, system, roms, of_one_game);
    if (key == "ps5sx3")
        return add_ps3_folder(emulator, app_index, dir, system, roms);
    if (key == "ps5x360")
        return add_x360_folder(emulator, app_index, dir, system, roms);
    const EmulatorApp &app = emulator.apps[app_index];
    if (app.key == "ecam")
        return add_ecam_folder(emulator, app_index, dir, system, roms);
    const bool porpoise = app.key == "porpoise";
    std::vector<Title> found;
    for (const save::DirectoryEntry &entry : save::list_directory(dir))
    {
        const std::string ext = extension_of(entry.name);
        if (entry.directory || entry.name.front() == '.' ||
            !(porpoise ? porpoise_takes(ext) : ps2_takes(ext)))
            continue;
        const std::string path = dir + "/" + entry.name;
        Title rom;
        rom.rom = seen_by(app, path);
        rom.id = rom_id(rom.rom);
        if (std::any_of(roms->begin(), roms->end(),
                        [&](const Title &t) { return t.id == rom.id; }) ||
            std::any_of(found.begin(), found.end(), [&](const Title &t) { return t.id == rom.id; }))
            continue;
        Disc disc;
        const bool wad = porpoise && ext == "wad";
        if (wad)
            disc.system = kWii;
        const bool nintendo = wad || read_nintendo_disc(read_head(path), &disc);
        // A shared folder (/data/roms, /data/iso) holds both kinds of .iso.
        if (porpoise != nintendo)
            continue;
        rom.system = !system.empty() ? system : porpoise ? disc.system : std::string(kPs2);
        // A disc's own name can say its release as a file's does ("(USA)").
        rom.name = rom_display_name(!disc.title.empty() ? disc.title + "." : entry.name);
        // Porpoise keeps the covers it downloads by the disc's ID.
        if (porpoise && !disc.id.empty())
        {
            for (const std::string &covers :
                 {std::string("/data/porpoise/covers"), app.root + "/porpoise/covers"})
            {
                struct stat info = {};
                const std::string cover = covers + "/" + disc.id + ".png";
                if (rom.icon.empty() && ::stat(cover.c_str(), &info) == 0 && S_ISREG(info.st_mode))
                    rom.icon = cover;
            }
        }
        rom.launcher = app.title_id;
        rom.category = Category::game;
        rom.platform = Platform::unknown;
        rom.source = Source::image;
        rom.path = path;
        found.push_back(std::move(rom));
    }
    const int added = place_games(emulator, found, roms);
    emulator.apps[app_index].games += added;
    return added;
}

// A game whose file is called as any game's could be ("disc.cue") is called
// what its folder is, as its box art is (art_stem).
void name_by_folder(const Emulator &emulator, Title *rom)
{
    const std::string file(stem_of(file_of(rom->path)));
    const std::string folder = art_stem(rom->path);
    if (folder != file && lower(rom->name) == lower(file) &&
        system_of_folder(folder, emulator).empty())
        rom->name = rom_display_name(folder + ".", rom->system);
}

// A folder and the folders in it, one level down: a subfolder named for
// another system (roms/gba) is not this emulator's. own: one of the folders the
// emulator looks in by itself, not one the player added in ORION.
int add_app_tree(Emulator &emulator, std::size_t app_index, const std::string &path,
                 const std::string &system, std::vector<Title> *roms, bool own = false)
{
    int added = add_app_folder(emulator, app_index, path, system, roms);
    const std::vector<std::string> plays = known_systems(emulator, emulator.apps[app_index].key);
    for (const save::DirectoryEntry &entry : save::list_directory(path))
    {
        if (!entry.directory || entry.name.front() == '.' ||
            (plays_switch(emulator.apps[app_index].key) && switch_add_on_folder(entry.name)))
            continue;
        std::string inner = system;
        const std::string named = system_of_folder(entry.name, emulator);
        if (!named.empty())
        {
            if (std::find(plays.begin(), plays.end(), named) == plays.end())
                continue;
            if (inner.empty())
                inner = named;
        }
        const std::size_t before = roms->size();
        added += add_app_folder(emulator, app_index, path + "/" + entry.name, inner, roms,
                                own && named.empty());
        for (std::size_t i = before; i < roms->size(); ++i)
            name_by_folder(emulator, &(*roms)[i]);
    }
    return added;
}

// ProsperoEden's games: the Switch folder its settings name
// (config/prosperoeden.json, "game_files"), and its own roms folder.
// EglantinePS5 is made from it and keeps its settings the same way; of the
// folder they name only its roms folder holds games.
void add_eden_games(Emulator &emulator, std::size_t index, const std::string &data,
                    const std::string &settings, std::vector<Title> *roms)
{
    const bool eden = emulator.apps[index].key == "eden";
    std::vector<std::string> folders = {data + "/roms"};
    std::string text;
    json::Value root;
    if (save::read_file(data + "/config/" + settings, &text, kMaxInfo) &&
        json::parse(text, &root) && root.is_object())
    {
        const std::string files = without_last_slash(root["game_files"].string_or(""));
        // Its data folder as the game folder holds everything it keeps (its
        // add-ons, its system files): only roms in it are games, and those
        // are listed already.
        if (!files.empty() && files != data && files != folders.front())
            folders.insert(folders.begin(), eden ? files : files + "/roms");
    }
    for (const std::string &folder : folders)
    {
        if (!is_folder(folder))
            continue;
        std::vector<std::string> &own = emulator.apps[index].folders;
        if (std::find(own.begin(), own.end(), folder) == own.end())
            own.push_back(folder);
        add_app_tree(emulator, index, folder, eden ? kSwitch : "", roms);
    }
}

// PS5SX3's games: the list it keeps of the games it has seen
// (config/games.yml, "<ID>: <folder>/" a line), then the folders it looks in.
void add_ps5sx3_games(Emulator &emulator, std::size_t index, std::vector<Title> *roms)
{
    for (const std::string &line : lines_of(emulator.apps[index].data + "/config/games.yml"))
    {
        const std::size_t colon = line.find(": ");
        if (colon == std::string::npos || line.front() == '#')
            continue;
        const std::string folder =
            without_last_slash(trim(std::string_view(line).substr(colon + 2)));
        if (is_folder(folder + "/PS3_GAME"))
            add_ps3_folder(emulator, index, folder, kPs3, roms);
    }
    const std::vector<std::string> folders = emulator.apps[index].folders;
    for (const std::string &folder : folders)
        add_app_tree(emulator, index, folder, kPs3, roms);
}

// PS5-ECAM's games: the list it keeps (read_ecam_library), then whatever its
// sides' folders (ps5cemu.json) hold that it has not listed yet.
void add_ecam_games(Emulator &emulator, std::size_t index, const std::string &data,
                    std::vector<Title> *roms, const std::string &drives, SwappedDrives *swapped)
{
    std::string text;
    if (save::read_file(data + "/library.json", &text, kMaxPlaylist))
        read_ecam_library(emulator, text, data, roms, drives, swapped);
    json::Value root;
    if (!save::read_file(data + "/ps5cemu.json", &text, kMaxInfo) || !json::parse(text, &root) ||
        !root.is_object())
        return;
    // The Wii U's folder is at the top; each other side has an object.
    const std::pair<std::string, const char *> folders[] = {
        {root["gamesFolder"].string_or(""), kWiiU},
        {root["n3ds"]["gamesFolder"].string_or(""), k3ds},
        {root["nds"]["gamesFolder"].string_or(""), kDs},
        {root["switch"]["gamesFolder"].string_or(""), kSwitch},
    };
    for (const auto &[folder, system] : folders)
    {
        if (folder.empty() || !is_folder(folder))
            continue;
        std::vector<std::string> &own = emulator.apps[index].folders;
        if (std::find(own.begin(), own.end(), folder) == own.end())
            own.push_back(folder);
        add_app_tree(emulator, index, folder, system, roms);
    }
}

} // namespace

std::span<const KnownEmulator> known_emulators()
{
    return kKnownEmulators;
}

namespace
{

// How an emulator is told by its title.
struct EmulatorSigns
{
    const char *key;
    std::string_view names; // one of these in the title's name, any case
    std::string_view ids;   // the title IDs its releases have
    std::string_view about; // what a tile with such an ID is called when the player renamed it
};
constexpr EmulatorSigns kEmulatorSigns[] = {
    {"porpoise", "porpoise", "PPSA99764", "cube wii nintendo"},
    {"ps5sx2", "ps5sx2 pcsx2", "PPSA99203", "ps2 playstation sx2"},
    {"ecam", "ps5cemu", "PPSA99360", "cemu wii 3ds playtendo nintendo switch"},
    {"psswanstation", "swanstation", "PPSA99248", "ps1 psx playstation swan duckstation"},
    // The original, its new ID, DarkEden and the Switch UI: they share one
    // data folder.
    {"eden", "prosperoeden darkeden", "PPSA99008 PPSA99016 PPSA99017 PPSA99186",
     "eden switch nintendo yuzu"},
    {"mariachii", "mariachii", "PPSA99021", "mariachi switch nintendo"},
    {"eglantine", "eglantineps5", "PPSA98515", "eglantine eden switch nintendo"},
    {"ps5x360", "ps5x360", "PPSA50011", "360 xbox"},
};

// Whether a text has one of the words, a space between two of them.
bool has_any(std::string_view text, std::string_view words)
{
    while (!words.empty())
    {
        const std::size_t end = std::min(words.find(' '), words.size());
        if (text.find(words.substr(0, end)) != std::string_view::npos)
            return true;
        words.remove_prefix(std::min(end + 1, words.size()));
    }
    return false;
}

// Whether a name has a word by itself: "ecam" is in the middle of "became".
bool has_word(std::string_view name, std::string_view word)
{
    const auto letter = [](char c) { return std::isalpha(static_cast<unsigned char>(c)) != 0; };
    for (std::size_t at = name.find(word); at != std::string_view::npos;
         at = name.find(word, at + 1))
    {
        const std::size_t end = at + word.size();
        if ((at == 0 || !letter(name[at - 1])) && (end == name.size() || !letter(name[end])))
            return true;
    }
    return false;
}

// Whether a title is a build of an emulator whose name is a word like any
// other: called that alone, or that and what it runs on ("Dolphin PS5"). A
// game may begin with it too ("Dolphin Cove").
bool is_build_of(std::string_view name, std::string_view emulator)
{
    if (name.substr(0, emulator.size()) != emulator)
        return false;
    const std::string rest = trim(name.substr(emulator.size()));
    return rest.empty() || has_any(rest, "ps5 emu canary");
}

} // namespace

std::string emulator_key(const Title &title)
{
    // A folder app, or one installed as a package (RecompStore and the like
    // install them so): only RetroArch needs its folder (its cores).
    if (title.source != Source::folder && title.source != Source::installed)
        return "";
    if (is_retroarch(title))
        return "retroarch";
    // By its own name, whatever the player calls it.
    const std::string name = lower(title.own_name.empty() ? title.name : title.own_name);
    const auto holds = [&title](const char *file)
    {
        struct stat info = {};
        return ::stat((title.path + "/" + file).c_str(), &info) == 0 && S_ISREG(info.st_mode);
    };
    // PS5SX3 shares its title ID (PPSA99303) with another RPCS3 port, which
    // keeps its games otherwise: its name or the helper only it ships tells.
    // The tiles it puts on the home screen for a game are copies of it with a
    // title ID each, and start that game alone.
    if (name.find("ps5sx3") != std::string::npos || holds("PS5SX3Helper.elf"))
        return holds("ps5sx3-game-tile.txt") || holds("ps5sx3-disc-tile.txt") ? "" : "ps5sx3";
    if (is_build_of(name, "dolphin") || is_folder(title.path + "/porpoise"))
        return "porpoise";
    if (has_word(name, "ecam"))
        return "ecam";
    if (is_build_of(name, "xenia"))
        return "ps5x360";
    for (const EmulatorSigns &signs : kEmulatorSigns)
    {
        if (has_any(name, signs.names))
            return signs.key;
    }
    // The title IDs their releases have. Nobody hands those out: a game whose
    // maker took one of them is no emulator, so the name has to speak of one
    // too, where there is a name.
    const bool unnamed = name.empty() || name == lower(title.id);
    for (const EmulatorSigns &signs : kEmulatorSigns)
    {
        if (has_any(signs.ids, title.id) &&
            (unnamed || has_any(name, signs.about) || has_any(name, "emulat")))
            return signs.key;
    }
    return "";
}

bool read_nintendo_disc(std::string_view head, Disc *disc)
{
    *disc = Disc();
    // WIA and RVZ: the disc's type at 0x48 (1 GameCube, 2 Wii), a copy of its
    // header at 0x58.
    if (head.size() >= 0x58 && (head.substr(0, 4) == std::string_view("WIA\x01", 4) ||
                                head.substr(0, 4) == std::string_view("RVZ\x01", 4)))
    {
        if (disc_header(head, 0x58, disc))
            return true;
        const std::uint32_t type = big32(head, 0x48);
        if (type != 1 && type != 2)
            return false;
        disc->system = type == 1 ? kGameCube : kWii;
        return true;
    }
    // GCZ: a magic word, then the kind (0 GameCube, 1 Wii), little-endian.
    if (head.size() >= 8 && big32(head, 0) == 0x01C00BB1u)
    {
        disc->system = head[4] == 1 ? kWii : kGameCube;
        return true;
    }
    // WBFS keeps Wii discs only, its header a sector in.
    if (head.substr(0, 4) == "WBFS")
    {
        if (!disc_header(head, 0x200, disc))
            disc->system = kWii;
        return true;
    }
    // CISO: blocks of a disc, its header 32 KiB in; nearly always GameCube.
    if (head.substr(0, 4) == "CISO")
    {
        disc->system = kGameCube;
        return true;
    }
    return disc_header(head, 0, disc);
}

std::string porpoise_arguments(const std::string &title_id, const std::string &disc,
                               bool exit_after_game)
{
    // Its own tiles pass the title ID first, as a program's name.
    return title_id + "\n--rom\n" + disc + "\n" + (exit_after_game ? "--exit-after-game\n" : "");
}

std::string game_arguments(const std::string &game)
{
    return game + "\n";
}

std::string xex_title_id(std::string_view head)
{
    if (head.size() < 24 || head.substr(0, 4) != "XEX2")
        return "";
    // Optional headers after the fixed ones: a key and a value each; the
    // execution info's value is where it is (media ID, version, base
    // version, title ID, ...).
    const std::uint32_t count = big32(head, 20);
    for (std::uint32_t i = 0; i < count && i < 256; ++i)
    {
        const std::size_t at = 24 + static_cast<std::size_t>(i) * 8;
        if (at + 8 > head.size())
            break;
        if (big32(head, at) != 0x00040006u)
            continue;
        const std::uint32_t id = big32(head, static_cast<std::size_t>(big32(head, at + 4)) + 12);
        if (id == 0)
            return "";
        char text[9];
        std::snprintf(text, sizeof(text), "%08X", static_cast<unsigned>(id));
        return text;
    }
    return "";
}

bool stfs_package(std::string_view head, std::string *title_id, std::string *name)
{
    if (head.size() < kStfsHead ||
        (head.substr(0, 4) != "LIVE" && head.substr(0, 4) != "PIRS" && head.substr(0, 4) != "CON "))
        return false;
    // Its metadata, as Free60 documents it: the content type at 0x344
    // (0x7000 Games on Demand, 0xD0000 Arcade), the title ID at 0x360, the
    // display name at 0x411 (English first of its languages) and the title's
    // name at 0x1691, both 0x80 bytes of UTF-16 big-endian.
    const std::uint32_t type = big32(head, 0x344);
    if (type != 0x7000u && type != 0xD0000u)
        return false;
    char id[9];
    std::snprintf(id, sizeof(id), "%08X", static_cast<unsigned>(big32(head, 0x360)));
    *title_id = id;
    const auto text_at = [&](std::size_t at)
    {
        std::string out;
        for (std::size_t i = at; i + 1 < at + 0x80; i += 2)
        {
            std::uint32_t c = (static_cast<unsigned char>(head[i]) << 8) |
                              static_cast<unsigned char>(head[i + 1]);
            if (c == 0)
                break;
            if (c >= 0xD800 && c <= 0xDFFF)
                c = '?'; // a surrogate pair: no game's name was seen to need one
            append_codepoint(&out, c);
        }
        return out;
    };
    *name = name_to_show({text_at(0x411), text_at(0x1691)});
    return true;
}

std::string xbox360_title_id(const std::string &path)
{
    if (extension_of(path).empty())
    {
        std::string head;
        std::string id;
        std::string name;
        std::FILE *in = std::fopen(path.c_str(), "rb");
        if (in == nullptr)
            return "";
        read_at(in, 0, kStfsHead, &head);
        std::fclose(in);
        return stfs_package(head, &id, &name) ? id : "";
    }
    if (extension_of(path) != "xex")
        return xbox_disc_title_id(path);
    std::string head;
    std::FILE *in = std::fopen(path.c_str(), "rb");
    if (in == nullptr)
        return "";
    read_at(in, 0, kXexHead, &head);
    std::fclose(in);
    return xex_title_id(head);
}

std::string cover_id(const Title &game)
{
    if (!game.serial.empty() || game.system != kXbox360)
        return game.serial;
    return xbox360_title_id(first_file(game.path, game.set.get()));
}

namespace
{

// A file's name that says what is in it and not which game it is: what a
// game kept in a folder of its own is often called there.
bool is_shared_name(std::string_view file)
{
    const std::string extension = extension_of(file);
    const std::string name = lower(stem_of(file));
    // What its maker calls it on every disc, or beside its updates.
    if ((name == "title" && extension == "tmd") || (name == "eboot" && extension == "pbp") ||
        (name == "default" && (extension == "xex" || extension == "xbe")) ||
        ((name == "base" || name == "main") && extension == "nup"))
        return true;
    constexpr std::string_view kNames[] = {"disc", "disk", "game", "image"};
    constexpr std::string_view kDiscs[] = {"iso", "gdi", "cue", "chd", "cso", "bin",  "img", "ccd",
                                           "mds", "cdi", "m3u", "rvz", "gcm", "wbfs", "nup"};
    return std::find(std::begin(kNames), std::end(kNames), name) != std::end(kNames) &&
           std::find(std::begin(kDiscs), std::end(kDiscs), extension) != std::end(kDiscs);
}

} // namespace

std::string art_stem(std::string_view rom)
{
    // The folder the game is kept in, where that one has its name.
    std::string_view folder;
    const auto inside = [&](std::string_view inner)
    {
        if (rom.size() <= inner.size() || lower(rom.substr(rom.size() - inner.size())) != inner)
            return false;
        folder = rom.substr(0, rom.size() - inner.size());
        return true;
    };
    const std::string_view file = file_of(rom);
    const std::string in_code = lower("/code/" + std::string(file));
    // A PS3 disc folder's game (<game>/PS3_GAME/PARAM.SFO), an unpacked Switch 2
    // game (<game>/exefs/main), an unpacked Wii U game
    // (<game>/code/<whatever>.rpx), and a file called as any other is.
    if (!inside("/ps3_game/param.sfo") && !inside("/base/exefs/main") && !inside("/exefs/main") &&
        !(extension_of(file) == "rpx" && inside(in_code)) && is_shared_name(file))
        folder = rom.substr(0, rom.size() - file.size() - (rom.size() > file.size() ? 1 : 0));
    return std::string(folder.empty() ? stem_of(file) : file_of(folder));
}

std::string art_file_name(const Title &game)
{
    const std::string_view file = file_of(game.rom);
    const std::string stem = art_stem(game.rom);
    if (stem == stem_of(file))
        return std::string(file);
    // Its folder's name says the release as well ("Moon Garden (USA)"), where
    // it is the game's name at all: a PS3 game's is often its serial, and the
    // name shown is the one in its PARAM.SFO.
    const std::string shown = art_key(game.name);
    const bool folders = shown == art_key(stem) || shown == art_key(stem_of(file));
    return (folders ? stem : game.name) + "." + extension_of(file);
}

std::string note_file(const EmulatorApp &app)
{
    if (app.key == "ps5sx2")
        return "/data/PCSX2/logs/disc-launch.txt";
    if (app.key == "mariachii")
        return std::string(kMariachiiData) + "/launch.txt";
    return app.key == "ps5sx3" ? app.data + "/logs/disc-launch.txt" : std::string();
}

std::string start_note(const EmulatorApp &app, const Title &game, const std::string &rom,
                       const std::string &mounts)
{
    // Each of them reads its note once it sees the console's folders as they
    // are: its own is not /app0 any more.
    std::string file = rom.rfind("/app0/", 0) == 0 ? app.root + rom.substr(5) : rom;
    if (file.empty() || file.find_first_of("\r\n") != std::string::npos)
        return "";
    if (app.key == "ps5sx2")
        return file + "\n";
    if (app.key == "mariachii")
    {
        // An unpacked game is its folder. More than 511 bytes it does not read,
        // and by an empty note it starts the game that was played last.
        constexpr std::string_view kProgram = "/exefs/main";
        if (file.ends_with(kProgram))
            file.resize(file.size() - kProgram.size());
        return file.empty() || file.size() > 511 ? std::string() : file + "\n";
    }
    if (app.key != "ps5sx3" || !app.starts_games)
        return "";
    // A disc's folder or its image, by the name it has in one of PS5SX3's
    // folders, the game's serial (its settings are kept by it), its title, and
    // that folder, spelled as PS5SX3 does. None for a game that is in no such
    // folder, or deeper in one: it takes that from its shelf alone.
    if (const std::string folder = game_folder(file); !folder.empty())
        file = folder;
    else if (!file.ends_with(".iso") && !file.ends_with(".ISO"))
        return "";
    const std::string name(file_of(file));
    const std::string dir = without_last_slash(std::string(folder_of(file)));
    struct stat here = {};
    if (name.empty() || name.find("..") != std::string::npos ||
        name.find('\\') != std::string::npos || ::stat(dir.c_str(), &here) != 0)
        return "";
    for (const std::string &folder : ps5sx3_folders(app.data, mounts))
    {
        struct stat info = {};
        if (path_key(folder, mounts) != path_key(dir, mounts) ||
            ::stat(folder.c_str(), &info) != 0 || info.st_dev != here.st_dev ||
            info.st_ino != here.st_ino)
            continue;
        std::string title = game.name;
        std::replace_if(
            title.begin(), title.end(), [](char c) { return c == '\r' || c == '\n'; }, ' ');
        // The first of them is its own games folder, which needs no name.
        const std::string text = name + "\n" + game.serial + "\n" + title + "\n" +
                                 (folder == app.data + "/games" ? "" : folder) + "\n";
        return text.size() > 1023 ? std::string() : text; // what it reads of it
    }
    return "";
}

std::vector<std::string> known_systems(const Emulator &emulator, std::string_view key)
{
    if (key == "porpoise")
        return {kGameCube, kWii};
    if (key == "ps5sx2")
        return {kPs2};
    if (key == "ecam")
        return {kWiiU, k3ds, kDs, kSwitch};
    if (key == "psswanstation")
        return {kPs1};
    if (key == "eden")
        return {kSwitch};
    if (key == "mariachii")
        return {kSwitch2};
    if (key == "eglantine")
        return {kSwitch, kSwitch2};
    if (key == "ps5x360")
        return {kXbox360};
    if (key == "ps5sx3")
        return {kPs3};
    return known_systems(emulator);
}

std::vector<std::string> distinct_folders(const std::vector<std::string> &folders)
{
    std::vector<std::string> kept;
    std::vector<std::pair<dev_t, ino_t>> seen;
    for (const std::string &folder : folders)
    {
        struct stat info = {};
        if (::stat(folder.c_str(), &info) != 0 || !S_ISDIR(info.st_mode))
            continue;
        const std::pair<dev_t, ino_t> identity{info.st_dev, info.st_ino};
        if (std::find(seen.begin(), seen.end(), identity) != seen.end())
            continue;
        seen.push_back(identity);
        kept.push_back(folder);
    }
    return kept;
}

std::unordered_map<std::string, std::string> eden_covers(const std::string &data)
{
    std::unordered_map<std::string, std::string> covers;
    const std::string folder = data + "/covers";
    for (const save::DirectoryEntry &entry : save::list_directory(folder))
    {
        if (entry.directory || extension_of(entry.name) != "name")
            continue;
        std::string title;
        const std::string stem = entry.name.substr(0, entry.name.size() - 5);
        struct stat info = {};
        const std::string picture = folder + "/" + stem + ".tga";
        if (save::read_file(folder + "/" + entry.name, &title, 1024) &&
            ::stat(picture.c_str(), &info) == 0)
            covers.emplace(art_key(title), picture);
    }
    return covers;
}

int read_ecam_library(Emulator &emulator, std::string_view text, const std::string &data_dir,
                      std::vector<Title> *roms, const std::string &drives, SwappedDrives *swapped)
{
    std::size_t index = emulator.apps.size();
    for (std::size_t i = 0; i < emulator.apps.size(); ++i)
    {
        if (emulator.apps[i].key == "ecam")
            index = i;
    }
    json::Value root;
    if (index == emulator.apps.size() || !json::parse(text, &root) || !root.is_object())
        return 0;
    const EmulatorApp &app = emulator.apps[index];
    // Where each game listed so far is, for the covers of games another
    // emulator listed first (RetroArch's DS games).
    constexpr std::size_t kNew = static_cast<std::size_t>(-1);
    std::unordered_map<std::string, std::size_t> listed;
    for (std::size_t i = 0; i < roms->size(); ++i)
        listed.emplace((*roms)[i].id, i);
    FolderIndex files(drives);
    const auto cover_for = [&](const char *side, const json::Value &item)
    {
        const std::string covers = data_dir + "/covers";
        const std::string title_id = item["titleId"].string_or("");
        const std::string game_id = item["gameId"].string_or("");
        std::vector<std::string> candidates;
        // The box (GameTDB's, by the game's ID), then the game's own icon:
        // the DS side's in a folder of its own, the Wii U's at the top.
        if (!game_id.empty())
            candidates.push_back(covers + "/boxart/" + side + "/" + game_id + ".tga");
        if (!title_id.empty())
        {
            candidates.push_back(covers + "/" + side + "/" + title_id + ".tga");
            candidates.push_back(covers + "/" + title_id + ".tga");
        }
        for (const std::string &candidate : candidates)
        {
            if (files.has(candidate))
                return candidate;
        }
        return std::string();
    };
    std::vector<Title> found;
    for (const EcamSide &side : kEcamSides)
    {
        for (const json::Value &item : root[side.side].elements())
        {
            const std::string file = item["path"].string_or("");
            if (file.empty() || file.size() > 1024)
                continue;
            const std::string path =
                file.rfind("/app0/", 0) == 0 ? app.root + file.substr(5) : file;
            const std::string id = rom_id(path);
            const auto known = listed.find(id);
            if (known != listed.end())
            {
                if (known->second != kNew && (*roms)[known->second].icon.empty())
                    (*roms)[known->second].icon = cover_for(side.side, item);
                continue;
            }
            listed.emplace(id, kNew);
            // As with RetroArch's lists: a game deleted since (its folder is
            // there, the file is not) is left out.
            std::string elsewhere;
            if (!still_listed(files, path, swapped, &elsewhere))
                continue;
            Title rom;
            rom.rom = path;
            rom.id = id;
            rom.path = path;
            rom.system = side.system;
            rom.name =
                name_to_show({item["name"].string_or(""),
                              rom_display_name(path.substr(path.rfind('/') + 1), side.system)});
            rom.icon = cover_for(side.side, item);
            rom.serial = item["gameId"].string_or("");
            rom.launcher = app.title_id;
            rom.category = Category::game;
            rom.platform = Platform::unknown;
            rom.source = Source::image;
            if (elsewhere.empty())
                found.push_back(std::move(rom));
            else
            {
                move_to_slot(&rom, elsewhere);
                swapped->elsewhere(file, std::move(rom), true);
            }
        }
    }
    const int added = place_games(emulator, found, roms);
    emulator.apps[index].games += added;
    return added;
}

std::size_t archive_end(std::string_view path)
{
    // The last three are archives to newer versions of RetroArch only.
    constexpr std::string_view kArchives[] = {".zip", ".7z", ".apk", ".rar", ".zst", ".bz2"};
    for (std::size_t at = path.find('#'); at != std::string_view::npos; at = path.find('#', at + 1))
    {
        const std::size_t length = std::min<std::size_t>(at, 4);
        const std::string before = lower(path.substr(at - length, length));
        for (const std::string_view archive : kArchives)
        {
            if (at > archive.size() && before.ends_with(archive))
                return at;
        }
    }
    return std::string_view::npos;
}

std::string_view archive_member(std::string_view path)
{
    const std::size_t end = archive_end(path);
    return end == std::string_view::npos ? std::string_view() : path.substr(end);
}

bool is_archive_mate(const Title &title, const Title &game)
{
    const std::string_view member = archive_member(title.rom);
    return !member.empty() && title.path == game.path && member != archive_member(game.rom);
}

int read_retroarch_playlist(Emulator &emulator, std::string_view text, const std::string &name,
                            std::vector<Title> *roms, const std::string &drives,
                            SwappedDrives *swapped)
{
    EmulatorApp *app = nullptr;
    for (EmulatorApp &candidate : emulator.apps)
    {
        if (candidate.key == "retroarch")
            app = &candidate;
    }
    json::Value root;
    if (app == nullptr || !json::parse(text, &root) || !root.is_object())
        return 0;
    const auto stem = [](std::string file)
    {
        const std::size_t slash = file.rfind('/');
        if (slash != std::string::npos)
            file.erase(0, slash + 1);
        const std::size_t dot = file.rfind('.');
        return dot == std::string::npos ? file : file.substr(0, dot);
    };
    // A core's file ("/app0/cores/snes9x_libretro.so") to the system it plays.
    // Each lookup walks every core's systems; a big playlist asks the same
    // few names thousands of times.
    std::unordered_map<std::string, std::string> systems;
    const auto system_named = [&](const std::string &name) -> const std::string &
    {
        const auto known = systems.find(name);
        if (known != systems.end())
            return known->second;
        return systems[name] = system_of_folder(name, emulator);
    };
    const auto core_system = [&](const std::string &core_path)
    {
        const std::size_t slash = core_path.rfind('/');
        const std::string file =
            slash == std::string::npos ? core_path : core_path.substr(slash + 1);
        for (const Core &core : emulator.cores)
        {
            if (core.file == file && !core.databases.empty())
                return core.databases.front();
        }
        return std::string();
    };
    const std::string system = system_of_folder(stem(name), emulator);
    const std::string default_core = root["default_core_path"].string_or("");

    std::unordered_set<std::string> listed;
    DriveGames on_drives(drives); // places in *roms, and after those in found
    for (std::size_t i = 0; i < roms->size(); ++i)
    {
        const Title &rom = (*roms)[i];
        listed.insert(rom.id);
        on_drives.add(rom, i);
    }
    std::vector<Title> found;
    FolderIndex folders(drives);
    const std::unordered_set<std::string> several = archives_of_several(root["items"]);
    // The folder RetroArch scanned to make the playlist: one of its own.
    if (const std::string scanned = root["scan_content_dir"].string_or("");
        !scanned.empty() && scanned.front() == '/' &&
        std::find(app->folders.begin(), app->folders.end(), scanned) == app->folders.end())
        app->folders.push_back(scanned);
    for (const json::Value &item : root["items"].elements())
    {
        Title rom;
        rom.rom = item["path"].string_or("");
        if (rom.rom.empty() || rom.rom.size() > 1024)
            continue;
        rom.id = rom_id(rom.rom);
        if (!listed.insert(rom.id).second)
            continue;
        rom.system = system_named(stem(item["db_name"].string_or("")));
        if (rom.system.empty())
            rom.system = core_system(item["core_path"].string_or(""));
        if (rom.system.empty())
            rom.system = system;
        // The file on the drive: for a game inside an archive, which is
        // RetroArch's to open, the archive.
        const std::string file = rom.rom.substr(0, archive_end(rom.rom));
        // A playlist of several systems ("usb0.lpl", its cores "DETECT")
        // names none: the game's folder may ("/mnt/usb0/psp/...").
        if (rom.system.empty())
        {
            const std::size_t slash = file.rfind('/');
            const std::size_t before = slash == std::string::npos || slash == 0
                                           ? std::string::npos
                                           : file.rfind('/', slash - 1);
            if (before != std::string::npos)
                rom.system =
                    system_of_folder(file.substr(before + 1, slash - before - 1), emulator);
        }
        // The extension, where it names a system (.gba, .nds), before a core
        // that plays several (mGBA: Game Boy, Color and Advance).
        if (rom.system.empty())
            rom.system = system_named(extension_of(rom.rom));
        if (rom.system.empty())
            rom.system = core_system(default_core);
        if (rom.system.empty())
            continue; // nothing says what plays it
        rom.path = file.rfind("/app0/", 0) == 0 ? app->root + file.substr(5) : file;
        // A game deleted since RetroArch listed it (its folder is there, the
        // file is not) is not listed; one on a drive not plugged in still is.
        // One that is at another slot may be either: that is told at the end,
        // by where it was listed. In RetroArch's own folder that is no slot
        // but /app0, so it was deleted.
        std::string elsewhere;
        if (!still_listed(folders, rom.path, swapped, &elsewhere))
            continue;
        const std::string label = item["label"].string_or("");
        // Labels have no extension; the dot keeps rom_display_name from
        // taking one off ("Super Mario Bros. 3").
        rom.name = name_to_show({label.empty() ? label : rom_display_name(label + ".", rom.system),
                                 rom_display_name(file.substr(file.rfind('/') + 1), rom.system)});
        name_by_folder(emulator, &rom);
        // The label says which disc it is where the file does not ("cd2.bin").
        if (const std::string part = later_part(label); !part.empty() && game_part(rom.rom).empty())
            rom.name += " " + part;
        rom.launcher = app->title_id;
        rom.category = Category::game;
        rom.platform = Platform::unknown;
        rom.source = Source::image;
        const bool alone = several.count(file) == 0;
        if (!elsewhere.empty())
        {
            move_to_slot(&rom, elsewhere);
            swapped->elsewhere(file, std::move(rom), alone);
            continue;
        }
        // The same drive at another slot: a game is one entry, and what is
        // listed of its file is where the drive is now.
        if (folders.folder_of(rom.path))
        {
            for (const std::size_t place : on_drives.of_file(rom))
            {
                Title &other = place < roms->size() ? (*roms)[place] : found[place - roms->size()];
                if (!folders.folder_of(other.path))
                    move_to_slot(&other, rom.path);
            }
        }
        if (on_drives.lists(rom, alone))
            continue;
        on_drives.add(rom, roms->size() + found.size());
        found.push_back(std::move(rom));
    }
    const int added = place_games(emulator, found, roms);
    app->games += added;
    return added;
}

namespace
{

// What a core is given to start a game, file being the game's as RetroArch sees
// it: that, or of a game that is a folder on its server the one of its files
// that the core takes. A zipped one is every core's (RetroArch unpacks it).
std::string file_for_core(const std::string &file, const Title &game, const Core *core)
{
    if (game.set == nullptr)
        return file;
    std::string start;
    if (core != nullptr)
        start = set_start(file, *game.set,
                          [core](const std::string &ending) { return takes(*core, ending); });
    if (start.empty())
        start = set_start(file, *game.set, [](const std::string &ending)
                          { return ending == "zip" || ending == "7z"; });
    return start.empty() ? first_file(file, game.set.get()) : start;
}

} // namespace

const EmulatorApp *usual_app(const Emulator &emulator, const Title &game)
{
    const EmulatorApp *found_by = emulator.app_of(game);
    if (found_by != nullptr && found_by->key != "retroarch")
        return found_by;
    const std::string shelf = shelf_system(game.system);
    if (found_by != nullptr &&
        std::any_of(emulator.systems.begin(), emulator.systems.end(), [&](const System &system)
                    { return system.name == shelf && !system.cores.empty(); }))
        return found_by;
    const std::vector<Player> players = players_for(emulator, game);
    return players.empty() ? found_by : players.front().app;
}

Player usual_player(const Emulator &emulator, const Title &game, const std::string &core)
{
    Player player;
    player.app = usual_app(emulator, game);
    player.rom = game.rom;
    if (player.app == nullptr)
        return player;
    if (player.app->key == "retroarch")
    {
        player.core = core;
        player.key = "retroarch:" + core;
        const auto its = std::find_if(emulator.cores.begin(), emulator.cores.end(),
                                      [&core](const Core &one) { return one.file == core; });
        player.rom = file_for_core(game.rom, game, its == emulator.cores.end() ? nullptr : &*its);
        return player;
    }
    player.key = player.app->key;
    if (game.set == nullptr && player.app == emulator.app_of(game))
        return player;
    for (Player &own : players_for(emulator, game))
    {
        if (own.key == player.key)
            return std::move(own);
    }
    return player;
}

std::vector<Player> players_for(const Emulator &emulator, const Title &game)
{
    std::vector<Player> players;
    if (!game.is_rom())
        return players;
    const EmulatorApp *found_by = emulator.app_of(game);
    // The file as another emulator sees it: its own folder is /app0 to it.
    const auto file_for = [&](const EmulatorApp &app)
    { return &app == found_by ? game.rom : seen_by(app, game.path); };
    const std::string ext = extension_of(game.path);
    // What there is of a game that is a folder on its server is known once it
    // is here: until then, every emulator that plays its system may.
    const bool any = game.set == nullptr && is_folder_on_server(game.path, game.remote);
    if (const EmulatorApp *retroarch = emulator.app("retroarch"))
    {
        for (const Core &core : emulator.cores)
        {
            if (std::find(core.databases.begin(), core.databases.end(), game.system) ==
                core.databases.end())
                continue;
            Player player;
            player.key = "retroarch:" + core.file;
            player.label = "RetroArch · " + core.name;
            player.app = retroarch;
            player.core = core.file;
            player.rom = file_for_core(file_for(*retroarch), game, &core);
            players.push_back(std::move(player));
        }
    }
    // file: the game's as the emulator sees it, where that is not what every
    // other one would.
    const auto standalone = [&](const char *key, const char *label, bool plays, const auto &takes,
                                const std::string &file = {})
    {
        const EmulatorApp *app = plays ? emulator.app(key) : nullptr;
        if (app == nullptr)
            return;
        Player player;
        player.key = key;
        player.label = label;
        player.app = app;
        player.rom = file.empty() ? file_for(*app) : file;
        if (game.set != nullptr)
            player.rom = set_start(player.rom, *game.set, takes);
        if (game.set != nullptr ? !player.rom.empty() : any || takes(ext))
            players.push_back(std::move(player));
    };
    standalone("porpoise", "Porpoise", game.system == kGameCube || game.system == kWii,
               porpoise_takes);
    // PS5SX2 reads its launch note after its jailbreak, where /data is /data.
    standalone("ps5sx2", "PS5SX2", game.system == kPs2, ps2_takes, game.path);
    standalone("psswanstation", "PSwanStation", game.system == kPs1, swan_takes);
    standalone("eden", "ProsperoEden", game.system == kSwitch, eden_takes);
    // The program of an unpacked game is a file with no extension.
    standalone(
        "mariachii", "Mariachii", game.system == kSwitch2, [](const std::string &ending)
        { return ending == "nup" || ending == "nro" || ending.empty(); }, game.path);
    standalone("eglantine", "EglantinePS5", game.system == kSwitch || game.system == kSwitch2,
               [](const std::string &ending)
               { return eden_takes(ending) || ending == "nup" || ending.empty(); });
    standalone("ecam", "PS5-ECAM", ecam_plays(game.system),
               [&game](const std::string &ending) { return ecam_takes(game.system, ending); });
    // A digital game is its package, a file with no extension.
    standalone("ps5x360", "PS5X360", game.system == kXbox360, [](const std::string &ending)
               { return ending == "iso" || ending == "xex" || ending.empty(); });
    // A disc folder's game is its PARAM.SFO here.
    standalone(
        "ps5sx3", "PS5SX3", game.system == kPs3,
        [](const std::string &ending) { return ending == "iso" || ending == "sfo"; }, game.path);
    return players;
}

int scan_game_folder(Emulator &emulator, const GameFolder &folder, std::vector<Title> *roms)
{
    const std::string key = folder.emulator.empty() ? std::string("retroarch") : folder.emulator;
    for (std::size_t i = 0; i < emulator.apps.size(); ++i)
    {
        if (emulator.apps[i].key != key)
            continue;
        if (key == "retroarch")
        {
            const std::size_t before = roms->size();
            const int added = scan_rom_folder(emulator, folder.path, folder.system, roms);
            emulator.apps[i].games += static_cast<int>(roms->size() - before);
            return added;
        }
        const int added =
            add_app_tree(emulator, i, without_last_slash(folder.path), folder.system, roms);
        sort_systems(emulator);
        return added;
    }
    return 0;
}

// One of the player's folders whose drive is at another slot than when it was
// added, where the folder is place. Its games are listed as from the slot it
// was added at, as a playlist's are: each is the title it was there (the
// player's star and name for it are the title's), and follow_drives has it
// start from where it is. What is listed from there already stays that title.
static void scan_moved_folder(Emulator &emulator, const GameFolder &folder,
                              const std::string &place, std::vector<Title> *roms)
{
    std::unordered_set<std::string> listed;
    for (const Title &rom : *roms)
        listed.insert(rom.id);
    const std::size_t before = roms->size();
    // With a copy: the tabs and the counts are for what is kept of it.
    Emulator scratch = emulator;
    scan_game_folder(scratch, {place, folder.system, folder.emulator}, roms);
    const std::string added = without_last_slash(folder.path);
    std::vector<Title> found;
    for (std::size_t i = before; i < roms->size(); ++i)
    {
        Title &rom = (*roms)[i];
        // Not one in its emulator's own folder, which is /app0 at any slot.
        if (rom.rom == rom.path)
        {
            rom.path = added + rom.path.substr(place.size());
            rom.rom = rom.path;
            rom.id = rom_id(rom.rom);
        }
        if (listed.insert(rom.id).second)
            found.push_back(std::move(rom));
    }
    roms->resize(before);
    place_found(emulator, found, roms);
}

// The games that are listed where another drive is by now (SwappedDrives). They
// come last: a game that is listed from where it is, too, stays that title.
static void add_swapped_games(Emulator &emulator, std::vector<SwappedDrives::Game> games,
                              std::vector<Title> *roms, const std::string &drives)
{
    if (games.empty())
        return;
    DriveGames listed(drives);
    for (std::size_t i = 0; i < roms->size(); ++i)
        listed.add((*roms)[i], i);
    std::vector<Title> found;
    for (SwappedDrives::Game &game : games)
    {
        if (listed.lists(game.title, game.alone))
            continue;
        listed.add(game.title, roms->size() + found.size());
        found.push_back(std::move(game.title));
    }
    place_found(emulator, found, roms);
}

Emulator scan_emulators(const std::vector<Title> &titles, const std::vector<GameFolder> &folders,
                        std::vector<Title> *roms, const std::string &drives)
{
    SwappedDrives swapped(drives);
    Emulator emulator;
    for (const Title &title : titles)
    {
        if (emulator_key(title) == "retroarch")
        {
            emulator = scan_retroarch(title, roms);
            emulator.apps.front().games = static_cast<int>(roms->size());
            // And what its playlists list; the history ones are only what was
            // played (builtin/content_history.lpl).
            for (const save::DirectoryEntry &entry :
                 save::list_directory(title.path + "/playlists"))
            {
                std::string text;
                if (entry.directory || extension_of(entry.name) != "lpl" ||
                    entry.name.rfind("content_", 0) == 0 ||
                    !save::read_file(title.path + "/playlists/" + entry.name, &text, kMaxPlaylist))
                    continue;
                read_retroarch_playlist(emulator, text, entry.name, roms, drives, &swapped);
            }
            break;
        }
    }
    for (const KnownEmulator &known : kKnownEmulators)
    {
        if (std::string_view(known.key) == "retroarch")
            continue;
        for (const Title &title : titles)
        {
            if (emulator.app(known.key) != nullptr || emulator_key(title) != known.key)
                continue;
            EmulatorApp app;
            app.key = known.key;
            app.name = known.name;
            app.title_id = title.id;
            app.root = title.path;
            app.systems = known_systems(emulator, known.key);
            if (app.key == "ps5sx3")
                app.data = ps5sx3_data(title.path, drives);
            // PS5SX3 looks in its log folder for the game to start (start_note).
            // Before its first run there is none: it opens, to set itself up.
            app.starts_games = app.key != "ps5sx3" || is_folder(app.data + "/logs");
            app.folders = distinct_folders(own_folders(app, drives));
            emulator.apps.push_back(std::move(app));
            const std::size_t index = emulator.apps.size() - 1;
            if (known.key == std::string_view("ps5sx3"))
            {
                add_ps5sx3_games(emulator, index, roms);
                continue;
            }
            if (known.key == std::string_view("ecam"))
            {
                add_ecam_games(emulator, index, kEcamData, roms, drives, &swapped);
                continue;
            }
            if (known.key == std::string_view("eden"))
            {
                add_eden_games(emulator, index, kEdenData, "prosperoeden.json", roms);
                continue;
            }
            if (known.key == std::string_view("eglantine"))
            {
                add_eden_games(emulator, index, kEglantineData, "eglantineps5.json", roms);
                continue;
            }
            const std::vector<std::string> own = emulator.apps[index].folders;
            for (const std::string &folder : own)
                add_app_tree(emulator, index, folder, "", roms, true);
        }
    }
    // The player's folders: the ones whose drive is at another slot after the
    // others, so that a game one of those lists from there stays that title.
    std::vector<std::string> added;
    added.reserve(folders.size());
    for (const GameFolder &folder : folders)
        added.push_back(without_last_slash(folder.path));
    std::vector<std::pair<const GameFolder *, std::string>> moved;
    for (std::size_t i = 0; i < folders.size(); ++i)
    {
        for (std::string &place : folder_places(added[i], added, drives))
        {
            if (place == added[i])
                scan_game_folder(emulator, folders[i], roms);
            else
                moved.emplace_back(&folders[i], std::move(place));
        }
    }
    for (const auto &[folder, place] : moved)
        scan_moved_folder(emulator, *folder, place, roms);
    emulator.places = std::move(added);
    for (const auto &[folder, place] : moved)
        emulator.places.push_back(place);
    for (const EmulatorApp &app : emulator.apps)
        emulator.places.insert(emulator.places.end(), app.folders.begin(), app.folders.end());
    FolderIndex files(drives);
    add_swapped_games(emulator,
                      swapped.take([&files](const std::string &file) { return files.has(file); }),
                      roms, drives);
    if (EmulatorApp *retroarch = emulator.apps.empty() ? nullptr : &emulator.apps.front();
        retroarch != nullptr && retroarch->key == "retroarch")
        retroarch->systems = known_systems(emulator);
    // Settings lists the folders: one on a drive under one of its names.
    for (EmulatorApp &app : emulator.apps)
    {
        std::unordered_set<std::string> listed;
        std::erase_if(app.folders, [&](const std::string &folder)
                      { return !listed.insert(path_key(folder, drives)).second; });
    }
    sort_systems(emulator);
    return emulator;
}

std::string ps1_serial_in(std::string_view text)
{
    const auto letter = [](char c) { return c >= 'A' && c <= 'Z'; };
    const auto digit = [](char c) { return c >= '0' && c <= '9'; };
    for (std::size_t at = 0; at + 9 <= text.size(); ++at)
    {
        // Sony's serials start with S (SLUS, SCES, SLPM...); a letter before
        // it would make it the end of a longer word.
        if (text[at] != 'S' || (at > 0 && letter(text[at - 1])) || !letter(text[at + 1]) ||
            !letter(text[at + 2]) || !letter(text[at + 3]))
            continue;
        std::string digits;
        std::size_t end = at + 4;
        for (; end < text.size() && digits.size() < 5; ++end)
        {
            if (digit(text[end]))
                digits += text[end];
            else if (text[end] != '_' && text[end] != '-' && text[end] != '.')
                break;
        }
        if (digits.size() == 5 && (end == text.size() || !digit(text[end])))
            return std::string(text.substr(at, 4)) + "-" + digits;
    }
    return "";
}

std::string read_ps1_serial(const std::string &file)
{
    const std::string ext = extension_of(file);
    std::string image = file;
    if (ext == "cue")
    {
        // FILE "Quiet Bay (Track 1).bin" BINARY: the first is the data track.
        std::string sheet;
        if (!save::read_file(file, &sheet, 64u << 10))
            return "";
        const std::size_t at = sheet.find("FILE");
        const std::size_t open = at == std::string::npos ? at : sheet.find('"', at);
        const std::size_t close = open == std::string::npos ? open : sheet.find('"', open + 1);
        if (close == std::string::npos)
            return "";
        std::string name = sheet.substr(open + 1, close - open - 1);
        // A sheet made on a PC may name its file with that PC's folders.
        if (const std::size_t slash = name.find_last_of("/\\"); slash != std::string::npos)
            name.erase(0, slash + 1);
        const std::size_t slash = file.rfind('/');
        image = (slash == std::string::npos ? std::string() : file.substr(0, slash + 1)) + name;
    }
    else if (ext != "bin" && ext != "img" && ext != "iso" && ext != "pbp")
        return "";
    std::FILE *in = std::fopen(image.c_str(), "rb");
    if (in == nullptr)
        return "";
    // A .pbp keeps it in the PARAM.SFO at its start (DISC_ID).
    const std::string text = ext == "pbp" ? read_at(in, 0, 4096) : file_on_disc(in, "SYSTEM.CNF");
    std::fclose(in);
    return ps1_serial_in(text);
}

std::string read_ps3_serial(const std::string &file)
{
    std::FILE *in = extension_of(file) == "iso" ? std::fopen(file.c_str(), "rb") : nullptr;
    if (in == nullptr)
        return "";
    const std::string sfo = file_on_disc(in, "PS3_GAME/PARAM.SFO");
    std::fclose(in);
    Title info;
    return read_param_sfo(sfo, &info) ? info.id : std::string();
}

std::string read_handheld_code(const std::string &file)
{
    const std::string ext = extension_of(file);
    const bool ds = ext == "nds";
    const bool zipped = ext == "zip";
    const bool card = ext == "3ds" || ext == "cci";
    if (!ds && !zipped && !card && ext != "cxi")
        return "";
    std::FILE *in = std::fopen(file.c_str(), "rb");
    if (in == nullptr)
        return "";
    std::string code;
    if (ds)
        code = read_at(in, 0x0c, 4);
    else if (zipped)
    {
        // A DS game zipped by itself: its header is the start of the
        // archive's first file, which the archive's first bytes hold.
        const std::string head = unzip_first_head(read_at(in, 0, 64u << 10), 0x10);
        if (head.size() == 0x10)
            code = head.substr(0x0c, 4);
    }
    else
    {
        // A card image's header (NCSD) says where its first part, the game,
        // starts, in units of 512 bytes; a .cxi is that part alone. The
        // part's header (NCCH) is never encrypted.
        long long part = 0;
        if (card)
        {
            const std::string header = read_at(in, 0x100, 0x24);
            if (header.size() == 0x24 && header.compare(0, 4, "NCSD") == 0)
                part = static_cast<long long>(little32(header, 0x20)) * 0x200;
            else
                part = -1;
        }
        const std::string header = part < 0 ? std::string() : read_at(in, part + 0x100, 0x60);
        // "CTR-P-AQBE": the code is what follows the second dash.
        if (header.size() == 0x60 && header.compare(0, 4, "NCCH") == 0 &&
            header.compare(0x50, 4, "CTR-") == 0 && header[0x55] == '-')
            code = header.substr(0x56, 4);
    }
    std::fclose(in);
    const bool sound = code.size() == 4 &&
                       std::all_of(code.begin(), code.end(), [](char c)
                                   { return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); });
    return sound ? code : std::string();
}

std::string read_wiiu_id(const std::string &file)
{
    // <game>/code/<name>.rpx, and <game>/meta/meta.xml beside it.
    const std::size_t slash = file.rfind('/');
    const std::size_t before =
        slash == std::string::npos || slash == 0 ? std::string::npos : file.rfind('/', slash - 1);
    if (extension_of(file) != "rpx" || before == std::string::npos ||
        lower(file.substr(before + 1, slash - before - 1)) != "code")
        return "";
    std::string xml;
    if (!save::read_file(file.substr(0, before) + "/meta/meta.xml", &xml, 256u << 10))
        return "";
    // <product_code type="string" length="32">WUP-P-AQBE</product_code>
    const auto value = [&xml](const char *tag)
    {
        const std::size_t at = xml.find(std::string("<") + tag);
        const std::size_t open = at == std::string::npos ? at : xml.find('>', at);
        const std::size_t close = open == std::string::npos ? open : xml.find('<', open);
        return close == std::string::npos ? std::string() : xml.substr(open + 1, close - open - 1);
    };
    const std::string product = value("product_code");
    const std::string company = value("company_code");
    if (product.size() < 4 || company.size() < 2)
        return "";
    const std::string id = product.substr(product.size() - 4) + company.substr(company.size() - 2);
    const bool sound = std::all_of(id.begin(), id.end(), [](char c)
                                   { return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); });
    return sound ? id : std::string();
}

int attach_emulator_covers(std::vector<Title> &roms, const std::string &pcsx2_dir,
                           const std::string &porpoise_dir, const std::string &cache_file)
{
    // Disc IDs read on an earlier start, by the disc's path; kNoId is a file
    // whose header said nothing, not read again either. An empty one and "-"
    // are from earlier versions, which read fewer kinds of file and kept "-"
    // of a disc whose drive was not plugged in, too: read once more.
    constexpr std::string_view kNoId = "none";
    std::unordered_map<std::string, std::string> disc_ids;
    std::string disc_cache;
    if (!cache_file.empty() && save::read_file(cache_file, &disc_cache, 4u << 20))
    {
        for (const std::string &line : split(disc_cache, '\n', false))
        {
            const std::size_t tab = line.find('\t');
            if (tab != std::string::npos)
                disc_ids[line.substr(0, tab)] = line.substr(tab + 1);
        }
    }
    bool disc_ids_changed = false;
    std::string disc_ids_kept;
    // With no covers of Porpoise's there is nothing a disc's ID would find.
    struct stat covers = {};
    const bool porpoise_covers =
        ::stat((porpoise_dir + "/covers").c_str(), &covers) == 0 && S_ISDIR(covers.st_mode);
    const auto is_file = [](const std::string &file)
    {
        struct stat info = {};
        return ::stat(file.c_str(), &info) == 0 && S_ISREG(info.st_mode);
    };
    // PS5SX2's serials, by the file as ORION sees it (its paths are the same).
    std::unordered_map<std::string, std::string> serials;
    std::string cache;
    if (save::read_file(pcsx2_dir + "/chd-serials.txt", &cache, 4u << 20))
    {
        for (const std::string &line : split(cache, '\n', false))
        {
            const std::vector<std::string> fields = split(line, '\t', false);
            if (fields.size() >= 4 && !fields[3].empty())
                serials[fields[0]] = fields[3];
        }
    }
    int found = 0;
    for (Title &rom : roms)
    {
        // A PS2 game's serial is also what its case's back is found by.
        if (rom.system == kPs2 && rom.serial.empty())
        {
            const auto serial = serials.find(rom.path);
            if (serial != serials.end())
                rom.serial = serial->second;
        }
        // A game's own ID (a GameCube, Wii or PlayStation disc's, a DS or
        // 3DS game's code, a Wii U game's) is what its case's back and its
        // disc's picture are found by, whatever its box art: read from the
        // file once, then kept (cache_file). A game whose emulator named
        // its ID (PS5-ECAM's list, PS5SX2's serials) is not read.
        const bool nintendo = rom.system == kGameCube || rom.system == kWii;
        const bool handheld = (rom.system == kDs || rom.system == k3ds) && rom.serial.empty();
        const bool wiiu = rom.system == kWiiU && rom.serial.empty();
        // A PS2 disc image names its program as a PlayStation's does.
        const bool sony = rom.system == kPs1 || (rom.system == kPs2 && rom.serial.empty());
        const bool ps3 = rom.system == kPs3 && rom.serial.empty();
        const std::string file = first_file(rom.path, rom.set.get());
        if ((nintendo || handheld || wiiu || sony || ps3) && rom.is_rom() && rom.remote.empty() &&
            !rom.path.empty())
        {
            auto known = disc_ids.find(file);
            const bool unread =
                known == disc_ids.end() || known->second.empty() || known->second == "-";
            if (unread && is_file(file))
            {
                std::string id;
                if (nintendo)
                {
                    Disc disc;
                    read_nintendo_disc(read_head(file), &disc);
                    id = disc.id;
                }
                else if (handheld)
                    id = read_handheld_code(file);
                else if (wiiu)
                    id = read_wiiu_id(file);
                else if (ps3)
                    id = read_ps3_serial(file);
                else
                    id = read_ps1_serial(file);
                known = disc_ids.insert_or_assign(file, id.empty() ? kNoId : id).first;
                disc_ids_changed = true;
            }
            else if (unread)
                known = disc_ids.end(); // its drive is not plugged in
            if (known != disc_ids.end())
            {
                disc_ids_kept += file + "\t" + known->second + "\n";
                if (rom.serial.empty() && known->second != kNoId)
                    rom.serial = known->second;
            }
        }
        if (!rom.is_rom() || !rom.icon.empty())
            continue;
        std::vector<std::string> candidates;
        if (rom.system == kPs2)
        {
            const auto serial = serials.find(rom.path);
            if (serial != serials.end())
            {
                candidates.push_back(pcsx2_dir + "/covers/" + serial->second + ".jpg");
                candidates.push_back(pcsx2_dir + "/covers/" + serial->second + ".png");
            }
        }
        else if (rom.system == kGameCube || rom.system == kWii)
        {
            if (porpoise_covers && !rom.serial.empty())
                candidates.push_back(porpoise_dir + "/covers/" + rom.serial + ".png");
        }
        for (const std::string &candidate : candidates)
        {
            if (is_file(candidate))
            {
                rom.icon = candidate;
                ++found;
                break;
            }
        }
    }
    // Only the discs still there are kept, so the file does not grow.
    if (!cache_file.empty() && disc_ids_changed)
        save::write_atomic(cache_file, disc_ids_kept);
    return found;
}

int follow_drives(std::vector<Title> &roms, const std::string &drives,
                  const std::unordered_map<std::string, std::vector<Title>> &doubles)
{
    std::unordered_set<std::string> listed; // the files, as their emulators are given them
    for (const Title &rom : roms)
        listed.insert(rom.rom);
    for (const auto &[id, others] : doubles)
    {
        for (const Title &rom : others)
            listed.insert(rom.rom);
    }
    FolderIndex folders(drives);
    // Where a game's file is now; empty when the game is there already, and
    // when its drive is at no slot. A drive that is plugged in is asked for a
    // folder's names once: a stat per game of a long playlist is what kept
    // ORION from opening.
    const auto now_at = [&](const Title &rom)
    { return folders.folder_of(rom.path) ? std::string() : folders.at_another_slot(rom.path); };
    std::vector<Title> kept;
    kept.reserve(roms.size());
    for (Title &rom : roms)
    {
        if (const std::string place = now_at(rom); !place.empty())
        {
            move_to_slot(&rom, place);
            if (!listed.insert(rom.rom).second)
                continue; // the title that was listed from there stays
        }
        kept.push_back(std::move(rom));
    }
    const int left = static_cast<int>(roms.size() - kept.size());
    roms = std::move(kept);
    return left;
}

namespace
{

std::string file_key(const std::string &path)
{
    return lower(file_of(path));
}

} // namespace

OwnedGames::OwnedGames(const std::vector<Title> &roms,
                       const std::unordered_set<std::string> &deleted)
{
    for (const Title &rom : roms)
    {
        if (!rom.is_rom() || !rom.remote.empty() || deleted.count(rom.id) != 0)
            continue;
        const std::string shelf = shelf_system(rom.system);
        keys_.insert(shelf + "\n" + file_key(rom.path));
        if (const std::string name = art_key(rom.name); !name.empty())
            keys_.insert(shelf + "\t" + name);
        // Its file's own name too, whatever system it was put under: a
        // playlist that mixes systems can say the wrong one, and a file named
        // "101-in-1 Megamix [NPEH00068] [PSP].zip" is that game anywhere.
        keys_.insert("*\n" + file_key(rom.path)); // no system is called "*"
    }
}

bool OwnedGames::has(const std::string &system, const std::string &path,
                     const std::string &name) const
{
    const std::string shelf = shelf_system(system);
    const std::string file = file_key(path);
    const bool folder = file.size() > 4 && (file.ends_with(".zip") || file.ends_with(".m3u"));
    return keys_.count(shelf + "\n" + file) != 0 || keys_.count("*\n" + file) != 0 ||
           (folder && keys_.count(shelf + "\n" + file.substr(0, file.size() - 4)) != 0) ||
           keys_.count(shelf + "\t" + art_key(name)) != 0;
}

namespace
{

// Whether whatever starts a disc's image starts its sheet too. A core may
// take an .mdf and no .mds, and PS5SX2 takes an .iso and no .cue.
class SheetFits
{
  public:
    explicit SheetFits(const Emulator &emulator) : emulator_(emulator)
    {
    }

    bool operator()(const Title &image, const Title &sheet)
    {
        if (shelf_system(image.system) != shelf_system(sheet.system))
            return false;
        const std::string pair =
            image.system + "\n" + extension_of(image.path) + "\n" + extension_of(sheet.path);
        const auto [at, fresh] = known_.try_emplace(pair, false);
        if (fresh)
            at->second = look(image, sheet);
        return at->second;
    }

  private:
    bool look(const Title &image, const Title &sheet) const
    {
        const std::vector<Player> others = players_for(emulator_, sheet);
        for (const Player &player : players_for(emulator_, image))
        {
            if (starts(player, image) &&
                std::none_of(others.begin(), others.end(), [&](const Player &other)
                             { return other.key == player.key && starts(other, sheet); }))
                return false;
        }
        return true;
    }
    // RetroArch's cores are offered for every game of their systems, whatever
    // kind of file it is.
    bool starts(const Player &player, const Title &game) const
    {
        return player.core.empty() ||
               std::any_of(
                   emulator_.cores.begin(), emulator_.cores.end(), [&](const Core &core)
                   { return core.file == player.core && takes(core, extension_of(game.path)); });
    }

    const Emulator &emulator_;
    std::unordered_map<std::string, bool> known_;
};

} // namespace

std::vector<int> sheets_among(const Emulator &emulator, const std::vector<RemoteGame> &games)
{
    std::vector<int> sheet_of(games.size(), -1);
    std::unordered_map<std::string_view, std::vector<std::size_t>> folders;
    for (const RemoteGame &game : games)
    {
        if (is_sheet(game.path))
            folders.try_emplace(folder_of(game.path));
    }
    if (folders.empty())
        return sheet_of;
    for (std::size_t i = 0; i < games.size(); ++i)
    {
        const auto at = folders.find(folder_of(games[i].path));
        if (at != folders.end())
            at->second.push_back(i);
    }
    SheetFits fits(emulator);
    for (const auto &[folder, places] : folders)
    {
        std::vector<std::string> names;
        for (const std::size_t place : places)
            names.emplace_back(file_of(games[place].path));
        Title image;
        image.system = system_of_folder(games[places.front()].system_folder, emulator);
        if (image.system.empty())
            continue;
        Title sheet = image;
        const GameEndings endings(emulator, image.system);
        const std::vector<int> found =
            sheets_of_tracks(names,
                             [&](std::size_t file, std::size_t its_sheet)
                             {
                                 image.path = names[file];
                                 sheet.path = names[its_sheet];
                                 return endings.of(sheet.path) && fits(image, sheet);
                             });
        for (std::size_t i = 0; i < places.size(); ++i)
        {
            if (found[i] >= 0)
                sheet_of[places[i]] = static_cast<int>(places[static_cast<std::size_t>(found[i])]);
        }
    }
    return sheet_of;
}

int take_tracks(EmulatorGames *games)
{
    std::vector<Title> &roms = games->roms;
    // By folder. What is on a network drive is apart from what was copied
    // from it: a file that is here is no part of a disc that is not.
    const auto folder_key = [](const Title &rom)
    { return (rom.remote.empty() ? "" : "\n") + std::string(folder_of(rom.path)); };
    std::unordered_map<std::string, std::vector<std::size_t>> folders;
    for (const Title &rom : roms)
    {
        if (is_sheet(rom.path))
            folders.try_emplace(folder_key(rom));
    }
    if (folders.empty())
        return 0;
    for (std::size_t i = 0; i < roms.size(); ++i)
    {
        if (const auto at = folders.find(folder_key(roms[i])); at != folders.end())
            at->second.push_back(i);
    }
    std::vector<int> sheet_of(roms.size(), -1);
    SheetFits fits(games->emulator);
    for (const auto &[key, places] : folders)
    {
        std::vector<std::string> names;
        for (const std::size_t place : places)
            names.emplace_back(file_of(roms[place].path));
        const Title &one = roms[places.front()];
        const std::string folder(folder_of(one.path));
        std::function<std::string(const std::string &)> read;
        if (one.remote.empty())
            read = [&folder](const std::string &sheet)
            {
                std::string text;
                save::read_file(folder + sheet, &text, 64u << 10);
                return text;
            };
        const std::vector<int> found = sheets_of_tracks(
            names, [&](std::size_t file, std::size_t sheet)
            { return fits(roms[places[file]], roms[places[sheet]]); }, read);
        for (std::size_t i = 0; i < places.size(); ++i)
        {
            if (found[i] >= 0)
                sheet_of[places[i]] = static_cast<int>(places[static_cast<std::size_t>(found[i])]);
        }
    }
    for (std::size_t i = 0; i < roms.size(); ++i)
    {
        if (sheet_of[i] < 0)
            continue;
        auto own = games->doubles.extract(roms[i].id);
        std::vector<Title> &others = games->doubles[roms[static_cast<std::size_t>(sheet_of[i])].id];
        others.push_back(std::move(roms[i]));
        if (!own.empty())
            std::move(own.mapped().begin(), own.mapped().end(), std::back_inserter(others));
    }
    std::size_t to = 0;
    for (std::size_t i = 0; i < roms.size(); ++i)
    {
        if (sheet_of[i] >= 0)
            continue;
        if (to != i)
            roms[to] = std::move(roms[i]);
        ++to;
    }
    const int taken = static_cast<int>(roms.size() - to);
    roms.resize(to);
    return taken;
}

int add_remote_games(Emulator &emulator, const std::vector<RemoteGame> &games,
                     std::vector<Title> *roms, bool missing_only)
{
    const EmulatorApp *retroarch = emulator.app("retroarch");
    std::unordered_set<std::string> listed;
    for (const Title &rom : *roms)
        listed.insert(rom.id);
    const OwnedGames owned(*roms);
    const std::vector<int> sheet_of = sheets_among(emulator, games);
    std::unordered_map<std::string, GameEndings> endings; // by system
    std::vector<Title> found;
    int discs = 0; // the images among them, which are the game of their sheet
    for (std::size_t i = 0; i < games.size(); ++i)
    {
        const RemoteGame &game = games[i];
        if (static_cast<int>(found.size()) - discs >= kMaxRemoteListed)
            break;
        // A track. The image of its sheet's own name was the title of the
        // game: what the player has of that is the sheet's (take_tracks).
        const bool image = sheet_of[i] >= 0;
        if (image && lower(stem_of(game.path)) !=
                         lower(stem_of(games[static_cast<std::size_t>(sheet_of[i])].path)))
            continue;
        const std::string system = system_of_folder(game.system_folder, emulator);
        if (system.empty() || game.path.empty())
            continue;
        if (game.filtered && !endings.try_emplace(system, emulator, system)
                                  .first->second.of(std::string(file_of(game.path))))
            continue;
        if (missing_only && owned.has(system, game.path, game.name))
            continue;
        Title rom;
        rom.rom = game.path;
        rom.id = rom_id(rom.rom);
        if (!listed.insert(rom.id).second)
            continue;
        rom.system = system;
        // A drive's file is called what a local one would be: which system it
        // is for is known only here.
        rom.name = game.filtered ? rom_display_name(file_of(game.path), system) : game.name;
        rom.path = game.path;
        rom.remote = game.remote;
        rom.remote_cover = game.cover;
        rom.launcher = retroarch != nullptr ? retroarch->title_id : std::string();
        rom.category = Category::game;
        rom.platform = Platform::unknown;
        rom.source = Source::image;
        found.push_back(std::move(rom));
        discs += image ? 1 : 0;
    }
    return place_games(emulator, found, roms);
}

void count_games(EmulatorGames *games)
{
    Emulator &emulator = games->emulator;
    for (System &system : emulator.systems)
        system.games = 0;
    for (EmulatorApp &app : emulator.apps)
        app.games = 0;
    for (const Title &rom : games->roms)
    {
        ++system_for(emulator, rom.system)->games;
        for (EmulatorApp &app : emulator.apps)
            app.games += app.title_id == rom.launcher ? 1 : 0;
    }
    std::erase_if(emulator.systems, [](const System &system) { return system.games == 0; });
    sort_systems(emulator);
}

EmulatorGames find_emulator_games(const std::vector<Title> &titles,
                                  const std::vector<GameFolder> &folders,
                                  const std::string &art_dir, bool every_version,
                                  const std::function<void(const char *)> &step,
                                  const std::vector<RemoteGame> &remote, bool remote_missing_only,
                                  const std::string &drives)
{
    const auto at = [&step](const char *stage)
    {
        if (step)
            step(stage);
    };
    // The emulators are looked for among what is installed: the games an
    // earlier search found are not that.
    std::vector<Title> installed;
    std::copy_if(titles.begin(), titles.end(), std::back_inserter(installed),
                 [](const Title &title) { return !title.is_rom(); });
    EmulatorGames games;
    games.every_version = every_version;
    Emulator &emulator = games.emulator;
    std::vector<Title> &roms = games.roms;
    emulator = scan_emulators(installed, folders, &roms, drives);
    // Before the choice of versions: it is among RetroArch's games, and the
    // second title of a version it leaves out may be another emulator's.
    int left_out = take_doubles(&games, drives);
    if (!remote.empty())
    {
        const int added = add_remote_games(emulator, remote, &roms, remote_missing_only);
        for (EmulatorApp &app : emulator.apps)
        {
            if (app.key == "retroarch")
                app.games += added; // they play in RetroArch
        }
        sort_systems(emulator);
    }
    // Before the choice of versions too: an image is none of its sheet's.
    left_out += take_tracks(&games);
    at("emulator games found");
    const EmulatorApp *retroarch = emulator.app("retroarch");
    if (!every_version && retroarch != nullptr)
        left_out += keep_best_versions(roms, retroarch->title_id);
    // After the choice of versions, which goes by the paths the games were
    // listed with: which title stands for a game (the player's star and name
    // for it are the title's) is as it was, and only where it starts from
    // changes.
    left_out += follow_drives(roms, drives, games.doubles);
    // And again for what is on one drive only now that each is where it is.
    left_out += take_doubles(&games, drives);
    if (left_out > 0)
        count_games(&games);
    // The emulators' own covers first: high quality, and nothing to download.
    at("best versions kept");
    attach_emulator_covers(roms, "/data/PCSX2", "/data/porpoise",
                           art_dir.empty() ? std::string() : art_dir + "/disc-ids.tsv");
    at("emulator covers");
    attach_rom_art(roms, retroarch != nullptr ? retroarch->root : std::string(), art_dir);
    // A server game with no emulator art: a cover kept from its server.
    if (!remote.empty())
    {
        std::unordered_map<std::string, std::string> kept;
        for (const RemoteGame &game : remote)
        {
            if (!game.icon.empty())
                kept.emplace(game.path, game.icon);
        }
        for (Title &rom : roms)
        {
            if (rom.icon.empty() && !rom.remote.empty())
                if (const auto found = kept.find(rom.path); found != kept.end())
                    rom.icon = found->second;
        }
    }
    at("box art found");
    return games;
}

int take_emulator_games(Library &library, EmulatorGames found)
{
    std::erase_if(library.titles, [](const Title &title) { return title.is_rom(); });
    library.emulator = std::move(found.emulator);
    library.known_as = std::move(found.known_as);
    const int count = static_cast<int>(found.roms.size());
    const std::size_t first = library.titles.size();
    for (Title &rom : found.roms)
        library.titles.push_back(std::move(rom));
    // Now that the versions are chosen, by their games' own names, and the
    // titles (keep_titles).
    tell_apart(&library.titles, first);
    return count;
}

int add_emulator_games(Library &library, const std::vector<GameFolder> &folders,
                       const std::string &art_dir, bool every_version,
                       const std::function<void(const char *)> &step,
                       const std::vector<RemoteGame> &remote, bool remote_missing_only)
{
    return take_emulator_games(library,
                               find_emulator_games(library.titles, folders, art_dir, every_version,
                                                   step, remote, remote_missing_only));
}

int add_downloaded_games(Library &library, const std::vector<RemoteGame> &games,
                         const std::string &art_dir)
{
    // By their files: a title may have an ID it was given by another path.
    std::unordered_set<std::string> listed;
    for (const Title &title : library.titles)
    {
        if (title.is_rom())
            listed.insert({title.path, title.rom});
    }
    std::vector<RemoteGame> fresh;
    for (const RemoteGame &game : games)
    {
        if (listed.count(game.path) == 0)
            fresh.push_back(game);
    }
    std::vector<Title> roms;
    const int added = add_remote_games(library.emulator, fresh, &roms, false);
    if (added == 0)
        return 0;
    for (Title &rom : roms)
        rom.set = read_set(rom.path);
    for (EmulatorApp &app : library.emulator.apps)
    {
        if (app.key == "retroarch")
            app.games += added;
    }
    sort_systems(library.emulator);
    const EmulatorApp *retroarch = library.emulator.app("retroarch");
    attach_rom_art(roms, retroarch != nullptr ? retroarch->root : std::string(), art_dir);
    const std::size_t first = library.titles.size();
    for (Title &rom : roms)
        library.titles.push_back(std::move(rom));
    tell_apart(&library.titles, first);
    return added;
}

} // namespace hui::library
