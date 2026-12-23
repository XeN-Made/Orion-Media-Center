// ORION Media Center - Emulated systems: the emulators' games as library entries.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/emulators.hpp"

#include "core/i18n.hpp"
#include "core/save_file.hpp"
#include "core/zip.hpp"
#include "library/art_match.hpp"
#include "library/json.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <iterator>
#include <unordered_map>
#include <unordered_set>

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
};
constexpr ShortName kShortNames[] = {
    {"Nintendo - Game Boy Advance", "GBA", "gba"},
    {"Nintendo - Game Boy Color", "GBC", "gbc"},
    {"Nintendo - Game Boy", "Game Boy", "gb"},
    {"Nintendo - Nintendo DS", "DS", "nds"},
    {"Nintendo - Nintendo 3DS", "3DS", "n3ds"},
    {"Nintendo - Nintendo 64", "N64", "n64"},
    {"Nintendo - Nintendo Entertainment System", "NES", "nes"},
    {"Nintendo - Family Computer Disk System", "FDS", "fds"},
    {"Nintendo - Super Nintendo Entertainment System", "SNES", "snes"},
    {"Nintendo - GameCube", "NGC", "gc"},
    {"Nintendo - Wii", "Wii", "wii"},
    {"Nintendo - Wii U", "Wii U", "wiiu"},
    {"Nintendo - Switch", "Switch", "switch"},
    {"Nintendo - Virtual Boy", "Virtual Boy", "virtualboy"},
    {"Nintendo - Pokemon Mini", "Pokemon Mini", "pokemini"},
    {"Sony - PlayStation", "PS1", "psx"},
    {"Sony - PlayStation 2", "PS2", "ps2"},
    {"Sony - PlayStation Portable", "PSP", "psp"},
    {"Sony - PlayStation 3", "PS3", "ps3"},
    {"Sony - PlayStation Vita", "PS Vita", "psvita"},
    {"Microsoft - Xbox", "Xbox", "xbox"},
    {"Microsoft - Xbox 360", "Xbox 360", "xbox360"},
    {"Sega - Mega Drive - Genesis", "Genesis", "genesis"},
    {"Sega - Master System - Mark III", "Master System", "mastersystem"},
    {"Sega - Mega-CD - Sega CD", "Sega CD", "segacd"},
    {"Sega - Dreamcast", "Dreamcast", "dreamcast"},
    {"Sega - Game Gear", "Game Gear", "gamegear"},
    {"Sega - Saturn", "Saturn", "saturn"},
    {"Sega - 32X", "32X", "sega32x"},
    {"Sega - Naomi", "Naomi", "naomi"},
    {"Sega - SG-1000", "SG-1000", "sg-1000"},
    {"NEC - PC Engine - TurboGrafx 16", "PC Engine", "pcengine"},
    {"NEC - PC Engine SuperGrafx", "SuperGrafx", "supergrafx"},
    {"NEC - PC-FX", "PC-FX", "pcfx"},
    {"SNK - Neo Geo Pocket Color", "NGPC", "ngpc"},
    {"SNK - Neo Geo Pocket", "NGP", "ngp"},
    {"SNK - Neo Geo CD", "Neo Geo CD", "neogeocd"},
    {"FBNeo - Arcade Games", "Arcade", "fbneo"},
    {"The 3DO Company - 3DO", "3DO", "3do"},
    {"Bandai - WonderSwan Color", "WonderSwan C", "wonderswancolor"},
    {"Bandai - WonderSwan", "WonderSwan", "wonderswan"},
    {"Commodore - 64", "C64", "c64"},
    {"Commodore - Amiga", "Amiga", "amiga"},
};

std::string trim(std::string_view text)
{
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front())) != 0)
        text.remove_prefix(1);
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back())) != 0)
        text.remove_suffix(1);
    return std::string(text);
}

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

std::string extension_of(std::string_view file)
{
    const std::size_t dot = file.rfind('.');
    if (dot == std::string_view::npos || dot + 1 >= file.size())
        return "";
    std::string ext(file.substr(dot + 1));
    for (char &c : ext)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return ext;
}

bool is_folder(const std::string &path)
{
    struct stat info = {};
    return ::stat(path.c_str(), &info) == 0 && S_ISDIR(info.st_mode);
}

namespace
{

// The files of each folder asked about, listed once. A stat per game costs
// little on the console's own storage and a great deal on a USB drive: a
// playlist of 13,000 games there kept ORION from opening.
class FolderIndex
{
  public:
    // Whether the folder holding file exists, and whether file is in it.
    bool folder_of(const std::string &file)
    {
        return folder(parent(file)).exists;
    }
    bool has(const std::string &file)
    {
        const Folder &listed = folder(parent(file));
        return listed.exists && listed.files.count(file.substr(file.rfind('/') + 1)) != 0;
    }

  private:
    struct Folder
    {
        bool exists = false;
        std::unordered_set<std::string> files;
    };
    static std::string parent(const std::string &file)
    {
        const std::size_t slash = file.rfind('/');
        return slash == std::string::npos || slash == 0 ? std::string() : file.substr(0, slash);
    }
    const Folder &folder(const std::string &path)
    {
        const auto known = folders_.find(path);
        if (known != folders_.end())
            return known->second;
        Folder &made = folders_[path];
        made.exists = !path.empty() && is_folder(path);
        if (made.exists)
        {
            for (save::DirectoryEntry &entry : save::list_directory(path))
            {
                if (!entry.directory)
                    made.files.insert(std::move(entry.name));
            }
        }
        return made;
    }
    std::unordered_map<std::string, Folder> folders_;
};

} // namespace

std::string lower(std::string_view text)
{
    std::string out(text);
    for (char &c : out)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

bool takes(const Core &core, const std::string &ext)
{
    return std::find(core.extensions.begin(), core.extensions.end(), ext) != core.extensions.end();
}

} // namespace

bool is_retroarch(const Title &title)
{
    std::string name = title.name;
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

std::string rom_display_name(std::string_view file)
{
    const std::size_t dot = file.rfind('.');
    std::string name(dot == std::string_view::npos ? file : file.substr(0, dot));
    // Trailing tags of No-Intro and GoodTools names: "(USA)", "(En,Ja)", "[!]".
    for (;;)
    {
        while (!name.empty() && name.back() == ' ')
            name.pop_back();
        if (name.empty() || (name.back() != ')' && name.back() != ']'))
            break;
        const char open = name.back() == ')' ? '(' : '[';
        const std::size_t at = name.rfind(open);
        if (at == std::string::npos || at == 0)
            break;
        name.erase(at);
    }
    while (!name.empty() && name.back() == ' ')
        name.pop_back();
    // A release number in front, as scene sets name DS games: "3055 - ".
    if (name.size() > 7 && std::isdigit(static_cast<unsigned char>(name[0])) != 0 &&
        std::isdigit(static_cast<unsigned char>(name[1])) != 0 &&
        std::isdigit(static_cast<unsigned char>(name[2])) != 0 &&
        std::isdigit(static_cast<unsigned char>(name[3])) != 0 && name.compare(4, 3, " - ") == 0)
        name.erase(0, 7);
    return name.empty() ? std::string(file) : name;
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
        const std::string es = esde_system_name(rom.system);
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
        if (!es.empty())
            candidates.push_back(root + "/es-de/ES-DE/downloaded_media/" + es + "/covers/" + stem +
                                 ".png");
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

// The games in one folder of one system, added to its System (made when it
// has none yet). dir is the folder as ORION sees it, seen as RetroArch does
// (its own content is /app0/content/... to it; anything else is the same
// path). Games already listed (the same file) are skipped.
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

static int add_system_folder(Emulator &emulator, const std::string &name, const std::string &dir,
                             const std::string &seen, std::vector<Title> *roms)
{
    auto at = system_for(emulator, name);
    System &system = *at;
    std::vector<Title> found;
    for (const save::DirectoryEntry &entry : save::list_directory(dir))
    {
        if (entry.directory || entry.name.front() == '.' ||
            system.games + static_cast<int>(found.size()) >= static_cast<int>(kMaxRomsPerSystem))
            continue;
        // With a core for the system, only what a core takes is a game;
        // without one, every file is listed (the core may come later). A
        // zipped game is every core's: RetroArch unpacks it for a core that
        // does not open archives itself.
        const std::string ext = extension_of(entry.name);
        const bool taken =
            system.cores.empty() || ext == "zip" || ext == "7z" ||
            std::any_of(emulator.cores.begin(), emulator.cores.end(),
                        [&](const Core &core)
                        {
                            return takes(core, ext) &&
                                   std::find(system.cores.begin(), system.cores.end(), core.file) !=
                                       system.cores.end();
                        });
        if (!taken || ext.empty())
            continue;
        Title rom;
        rom.rom = seen + "/" + entry.name;
        rom.id = rom_id(rom.rom);
        if (std::any_of(roms->begin(), roms->end(), [&](const Title &t) { return t.id == rom.id; }))
            continue;
        rom.name = rom_display_name(entry.name);
        rom.system = name;
        const EmulatorApp *retroarch = emulator.app("retroarch");
        rom.launcher = retroarch != nullptr ? retroarch->title_id : std::string();
        rom.category = Category::game;
        rom.platform = Platform::unknown;
        rom.source = Source::image;
        rom.path = dir + "/" + entry.name;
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

std::string system_of_folder(std::string_view name, const Emulator &emulator)
{
    std::string folded(name);
    for (char &c : folded)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    for (const ShortName &entry : kShortNames)
    {
        std::string database(entry.database);
        std::string short_name(entry.name);
        for (char &c : database)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        for (char &c : short_name)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (folded == database || folded == entry.esde || folded == short_name)
            return entry.database;
    }
    // A system a core plays that the table does not know, by its full name.
    for (const std::string &system : known_systems(emulator))
    {
        std::string database = system;
        for (char &c : database)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (folded == database)
            return system;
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
    std::string folder = path;
    while (folder.size() > 1 && folder.back() == '/')
        folder.pop_back();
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

// SYSTEM.CNF's first sector, from a raw disc image: the volume descriptor
// (sector 16) says where the root folder is, and that where the file is.
// A sector is 2048 bytes of data, alone or inside 2352 raw ones, the data
// 24 bytes in (mode 2, every PlayStation disc) or 16 (mode 1).
std::string ps1_system_cnf(std::FILE *in)
{
    struct Layout
    {
        long long sector;
        long long data;
    };
    for (const Layout layout : {Layout{2352, 24}, Layout{2048, 0}, Layout{2352, 16}})
    {
        const auto sector = [&](std::uint32_t lba)
        { return read_at(in, static_cast<long long>(lba) * layout.sector + layout.data, 2048); };
        const std::string volume = sector(16);
        if (volume.size() < 190 || volume.compare(1, 5, "CD001") != 0)
            continue;
        const auto le32 = [](const std::string &bytes, std::size_t at)
        {
            std::uint32_t value = 0;
            for (std::size_t i = 0; i < 4; ++i)
                value |= static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[at + i]))
                         << (8 * i);
            return value;
        };
        // The root folder's record is at 156: its place at +2, its size at +10.
        const std::uint32_t root = le32(volume, 158);
        const std::uint32_t sectors = std::min<std::uint32_t>((le32(volume, 166) + 2047) / 2048, 8);
        for (std::uint32_t i = 0; i < sectors; ++i)
        {
            const std::string folder = sector(root + i);
            std::size_t at = 0;
            while (at + 34 <= folder.size())
            {
                const auto length = static_cast<unsigned char>(folder[at]);
                if (length == 0)
                    break; // the rest of this sector is empty
                const auto name_length = static_cast<unsigned char>(folder[at + 32]);
                if (length < 34 || at + length > folder.size() || 33u + name_length > length)
                    break;
                const std::string_view name(folder.data() + at + 33, name_length);
                if (name == "SYSTEM.CNF;1" || name == "SYSTEM.CNF")
                    return sector(le32(folder, at + 2));
                at += length;
            }
        }
        return "";
    }
    return "";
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

// A Switch update or add-on kept beside the games (it is installed into the
// emulator, not played). Dumps name them by their 16-digit title ID, which
// ends in 000 only for a game itself ([0100ABCD12345800] is its update), or
// by a tag.
bool switch_add_on(std::string_view file)
{
    const std::string name = lower(file);
    for (const char *tag :
         {"[dlc", "(dlc", "[upd", "(upd", "[update", "(update", "[addon", "[add-on", "[patch"})
    {
        if (name.find(tag) != std::string::npos)
            return true;
    }
    for (std::size_t at = name.find('['); at != std::string::npos; at = name.find('[', at + 1))
    {
        if (at + 17 >= name.size() || name[at + 17] != ']')
            continue;
        const std::string_view id = std::string_view(name).substr(at + 1, 16);
        if (std::all_of(id.begin(), id.end(),
                        [](char c) { return std::isxdigit(static_cast<unsigned char>(c)) != 0; }))
            return id.substr(13) != "000";
    }
    return false;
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

std::uint32_t little32(std::string_view bytes, std::size_t at)
{
    if (at + 4 > bytes.size())
        return 0;
    return static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[at])) |
           static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[at + 1])) << 8 |
           static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[at + 2])) << 16 |
           static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[at + 3])) << 24;
}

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

// A file on a drive slot ("/mnt/usb0/gbc/x.gbc") without its slot
// ("/gbc/x.gbc"); empty for anything else. The same drive is mounted at
// another slot from one start to the next, and a playlist made at each lists
// its games once per slot.
std::string drive_tail(const std::string &path)
{
    for (const char *slot : {"/mnt/usb", "/mnt/ext"})
    {
        const std::size_t length = std::string_view(slot).size();
        if (path.compare(0, length, slot) != 0)
            continue;
        const std::size_t slash = path.find('/', length);
        return slash == std::string::npos ? std::string() : path.substr(slash);
    }
    return {};
}

// The folders an emulator looks in by itself, as ORION sees them.
std::vector<std::string> own_folders(const std::string &key, const std::string &root)
{
    if (key == "psswanstation")
    {
        // Its games folder, and with its "USB drives" setting on, a folder of
        // PS1 games at the top of a drive.
        std::vector<std::string> folders = {root + "/games"};
        for (const char *drive : {"/mnt/usb0", "/mnt/usb1", "/mnt/usb2", "/mnt/usb3", "/mnt/ext0"})
        {
            for (const char *name : {"psx", "PSX", "ps1", "PS1", "playstation", "PlayStation"})
                folders.push_back(std::string(drive) + "/" + name);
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
        for (const char *drive :
             {"/mnt/usb0", "/mnt/usb1", "/mnt/usb2", "/mnt/usb3", "/mnt/ext0", "/mnt/ext1"})
            folders.push_back(std::string(drive) + "/xbox360");
        return folders;
    }
    if (key == "ps5sx3")
    {
        // Its games folder (where it copies discs to) and the PS3 folder it
        // looks for at the top of a drive.
        std::vector<std::string> folders = {root + "/rpcs3/games"};
        for (const char *drive :
             {"/mnt/usb0", "/mnt/usb1", "/mnt/usb2", "/mnt/usb3", "/mnt/ext0", "/mnt/ext1"})
        {
            for (const char *name : {"PS3", "ps3"})
                folders.push_back(std::string(drive) + "/" + name);
        }
        return folders;
    }
    if (key != "ps5sx2")
        return {};
    std::vector<std::string> folders = {"/data/PCSX2/games", "/data/PCSX2"};
    for (const char *drive : {"/mnt/usb0", "/mnt/usb1", "/mnt/usb2", "/mnt/usb3", "/mnt/ext0"})
    {
        folders.push_back(std::string(drive) + "/PS2");
        folders.push_back(std::string(drive) + "/PCSX2/games");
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
        rom.name = rom_display_name(name);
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

// One folder's discs for Porpoise or PS5SX2 (system: the player's choice, or
// empty to tell from each disc). Games already listed are skipped.
// One folder's games for PSwanStation (PS1) or ProsperoEden (Switch), with
// the covers each keeps: PSwanStation's covers/<file name>.png or .jpg (in its
// folder or in kSwanData), ProsperoEden's by title (eden_covers).
int add_file_folder(Emulator &emulator, std::size_t app_index, const std::string &dir,
                    const std::string &system, std::vector<Title> *roms)
{
    const EmulatorApp &app = emulator.apps[app_index];
    const bool swan = app.key == "psswanstation";
    const std::string own = swan ? kPs1 : kSwitch;
    if (!system.empty() && system != own)
        return 0;
    std::unordered_set<std::string> listed;
    for (const Title &rom : *roms)
        listed.insert(rom.id);
    const std::unordered_map<std::string, std::string> covers =
        swan ? std::unordered_map<std::string, std::string>() : eden_covers(kEdenData);
    FolderIndex pictures;
    std::vector<Title> found;
    for (const save::DirectoryEntry &entry : save::list_directory(dir))
    {
        const std::string ext = extension_of(entry.name);
        if (entry.directory || entry.name.front() == '.' ||
            !(swan ? swan_takes(ext) && !later_disc(entry.name)
                   : eden_takes(ext) && !switch_add_on(entry.name)))
            continue;
        const std::string path = dir + "/" + entry.name;
        Title rom;
        rom.rom = seen_by(app, path);
        rom.id = rom_id(rom.rom);
        if (!listed.insert(rom.id).second)
            continue;
        rom.system = own;
        rom.name = rom_display_name(entry.name);
        if (swan)
        {
            const std::string stem = entry.name.substr(0, entry.name.rfind('.'));
            for (const std::string &folder :
                 {app.root + "/covers", std::string(kSwanData) + "/covers"})
            {
                for (const char *kind : {".png", ".jpg"})
                {
                    if (rom.icon.empty() && pictures.has(folder + "/" + stem + kind))
                        rom.icon = folder + "/" + stem + kind;
                }
            }
        }
        else if (const auto cover = covers.find(art_key(rom.name)); cover != covers.end())
            rom.icon = cover->second;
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
                // Its own name, unless it has none; then the folder's (a title
                // ID folder's name is no name, but better than nothing).
                add(found, name.empty() ? entry.name + "." : name + ".",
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
            name = info.name;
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

// One folder's games for PS5SX3: the folder itself when it is a disc's, or
// the disc folders and disc images in it.
int add_ps3_folder(Emulator &emulator, std::size_t app_index, const std::string &dir,
                   const std::string &system, std::vector<Title> *roms)
{
    if (!system.empty() && system != kPs3)
        return 0;
    const EmulatorApp &app = emulator.apps[app_index];
    // By the path in small letters: a drive's file system takes PS3/ and
    // ps3/ for one folder (and gives each its own inode number, so the two
    // do not tell as one), and PS5SX3's list names it either way.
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
        for (const save::DirectoryEntry &entry : save::list_directory(dir))
        {
            if (entry.name.front() != '.')
                add(dir + "/" + entry.name, entry.directory);
        }
    }
    const int added = place_games(emulator, found, roms);
    emulator.apps[app_index].games += added;
    return added;
}

int add_app_folder(Emulator &emulator, std::size_t app_index, const std::string &dir,
                   const std::string &system, std::vector<Title> *roms)
{
    const std::string &key = emulator.apps[app_index].key;
    if (key == "psswanstation" || key == "eden")
        return add_file_folder(emulator, app_index, dir, system, roms);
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
        rom.name = !disc.title.empty() ? disc.title : rom_display_name(entry.name);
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

// A folder and the folders in it, one level down: a subfolder named for
// another system (roms/gba) is not this emulator's.
int add_app_tree(Emulator &emulator, std::size_t app_index, const std::string &path,
                 const std::string &system, std::vector<Title> *roms)
{
    int added = add_app_folder(emulator, app_index, path, system, roms);
    const std::vector<std::string> plays = known_systems(emulator, emulator.apps[app_index].key);
    for (const save::DirectoryEntry &entry : save::list_directory(path))
    {
        if (!entry.directory || entry.name.front() == '.' ||
            (emulator.apps[app_index].key == "eden" && switch_add_on_folder(entry.name)))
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
        added += add_app_folder(emulator, app_index, path + "/" + entry.name, inner, roms);
    }
    return added;
}

// PS5-ECAM's games: the list it keeps (read_ecam_library), then whatever its
// sides' folders (ps5cemu.json) hold that it has not listed yet.
// ProsperoEden's games: the Switch folder its settings name
// (config/prosperoeden.json, "game_files"), and its own roms folder.
void add_eden_games(Emulator &emulator, std::size_t index, const std::string &data,
                    std::vector<Title> *roms)
{
    std::vector<std::string> folders = {data + "/roms"};
    std::string text;
    json::Value root;
    if (save::read_file(data + "/config/prosperoeden.json", &text, kMaxInfo) &&
        json::parse(text, &root) && root.is_object())
    {
        std::string files = root["game_files"].string_or("");
        while (files.size() > 1 && files.back() == '/')
            files.pop_back();
        // Its data folder as the game folder holds everything it keeps (its
        // add-ons, its system files): only roms in it are games, and those
        // are listed already.
        if (!files.empty() && files != data && files != folders.front())
            folders.insert(folders.begin(), files);
    }
    for (const std::string &folder : folders)
    {
        if (!is_folder(folder))
            continue;
        std::vector<std::string> &own = emulator.apps[index].folders;
        if (std::find(own.begin(), own.end(), folder) == own.end())
            own.push_back(folder);
        add_app_tree(emulator, index, folder, kSwitch, roms);
    }
}

// PS5SX3's games: the list it keeps of the games it has seen
// (config/games.yml, "<ID>: <folder>/" a line), then its games folder, the
// game folders its settings name (config/disc-game-folders.txt, "folder="
// lines) and a drive's PS3 folder.
void add_ps5sx3_games(Emulator &emulator, std::size_t index, const std::string &data,
                      std::vector<Title> *roms)
{
    const auto lines = [](const std::string &text, const auto &each)
    {
        std::size_t at = 0;
        while (at < text.size())
        {
            const std::size_t end = std::min(text.find('\n', at), text.size());
            each(trim(std::string_view(text).substr(at, end - at)));
            at = end + 1;
        }
    };
    const auto bare = [](std::string path)
    {
        while (path.size() > 1 && path.back() == '/')
            path.pop_back();
        return path;
    };
    std::string text;
    if (save::read_file(data + "/config/games.yml", &text, kMaxInfo))
    {
        lines(text,
              [&](const std::string &line)
              {
                  const std::size_t colon = line.find(": ");
                  if (colon == std::string::npos || line.front() == '#')
                      return;
                  const std::string folder = bare(trim(std::string_view(line).substr(colon + 2)));
                  if (is_folder(folder + "/PS3_GAME"))
                      add_ps3_folder(emulator, index, folder, kPs3, roms);
              });
    }
    std::vector<std::string> folders = emulator.apps[index].folders;
    if (save::read_file(data + "/config/disc-game-folders.txt", &text, kMaxInfo))
    {
        lines(text,
              [&](const std::string &line)
              {
                  if (line.rfind("folder=", 0) == 0 && line.size() > 7)
                      folders.push_back(bare(line.substr(7)));
              });
    }
    emulator.apps[index].folders.clear();
    for (const std::string &folder : distinct_folders(folders))
    {
        emulator.apps[index].folders.push_back(folder);
        add_app_tree(emulator, index, folder, kPs3, roms);
    }
}

void add_ecam_games(Emulator &emulator, std::size_t index, const std::string &data,
                    std::vector<Title> *roms)
{
    std::string text;
    if (save::read_file(data + "/library.json", &text, kMaxPlaylist))
        read_ecam_library(emulator, text, data, roms);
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

std::string emulator_key(const Title &title)
{
    // A folder app, or one installed as a package (RecompStore and the like
    // install them so): only RetroArch needs its folder (its cores).
    if (title.source != Source::folder && title.source != Source::installed)
        return "";
    if (is_retroarch(title))
        return "retroarch";
    // The title IDs they ship with, for a tile renamed or a build named
    // otherwise: ProsperoEden's two (the original and its Switch UI, one data
    // folder between them) and the others as their releases have them.
    static constexpr std::pair<std::string_view, const char *> kShippedIds[] = {
        {"PPSA99008", "eden"},   {"PPSA99186", "eden"},          {"PPSA99764", "porpoise"},
        {"PPSA99203", "ps5sx2"}, {"PPSA99248", "psswanstation"}, {"PPSA99360", "ecam"},
        {"PPSA50011", "ps5x360"}};
    for (const auto &[id, key] : kShippedIds)
    {
        if (title.id == id)
            return key;
    }
    const std::string name = lower(title.name);
    // PS5SX3 shares its title ID (PPSA99303) with another RPCS3 port, which
    // keeps its games otherwise: its name or the helper only it ships tells.
    struct stat helper = {};
    if (name.find("ps5sx3") != std::string::npos ||
        (::stat((title.path + "/PS5SX3Helper.elf").c_str(), &helper) == 0 &&
         S_ISREG(helper.st_mode)))
        return "ps5sx3";
    if (name.find("porpoise") != std::string::npos || name.find("dolphin") != std::string::npos ||
        is_folder(title.path + "/porpoise"))
        return "porpoise";
    if (name.find("ps5sx2") != std::string::npos || name.find("pcsx2") != std::string::npos)
        return "ps5sx2";
    if (name.find("ecam") != std::string::npos || name.find("ps5cemu") != std::string::npos)
        return "ecam";
    if (name.find("swanstation") != std::string::npos)
        return "psswanstation";
    if (name.find("prosperoeden") != std::string::npos)
        return "eden";
    if (name.find("ps5x360") != std::string::npos || name.find("xenia") != std::string::npos)
        return "ps5x360";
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
            if (c < 0x80)
                out += static_cast<char>(c);
            else if (c < 0x800)
            {
                out += static_cast<char>(0xC0 | (c >> 6));
                out += static_cast<char>(0x80 | (c & 0x3F));
            }
            else
            {
                out += static_cast<char>(0xE0 | (c >> 12));
                out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
                out += static_cast<char>(0x80 | (c & 0x3F));
            }
        }
        return out;
    };
    *name = text_at(0x411);
    if (name->empty())
        *name = text_at(0x1691);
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
    return xbox360_title_id(game.path);
}

std::string art_stem(std::string_view rom)
{
    const std::size_t slash = rom.rfind('/');
    const std::string_view file = slash == std::string_view::npos ? rom : rom.substr(slash + 1);
    const std::size_t dot = file.rfind('.');
    const std::string_view stem =
        dot == std::string_view::npos || dot == 0 ? file : file.substr(0, dot);
    const std::string name = lower(file);
    // A PS3 disc folder's game: <game>/PS3_GAME/PARAM.SFO, kept by <game>.
    if (constexpr std::string_view inner = "/PS3_GAME/PARAM.SFO";
        rom.size() > inner.size() && rom.substr(rom.size() - inner.size()) == inner)
    {
        const std::string_view game = rom.substr(0, rom.size() - inner.size());
        const std::size_t before = game.rfind('/');
        return std::string(before == std::string_view::npos ? game : game.substr(before + 1));
    }
    if ((name != "title.tmd" && name != "default.xex" && name != "game.iso") ||
        slash == std::string_view::npos || slash == 0)
        return std::string(stem);
    const std::size_t before = rom.rfind('/', slash - 1);
    return std::string(before == std::string_view::npos
                           ? rom.substr(0, slash)
                           : rom.substr(before + 1, slash - before - 1));
}

std::string ps5sx2_launch_note(const std::string &game)
{
    return game + "\n";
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
                      std::vector<Title> *roms)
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
    FolderIndex files;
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
            std::string path = item["path"].string_or("");
            if (path.empty() || path.size() > 1024)
                continue;
            if (path.rfind("/app0/", 0) == 0)
                path = app.root + path.substr(5);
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
            struct stat info = {};
            if (files.folder_of(path) && !files.has(path) && ::stat(path.c_str(), &info) != 0)
                continue;
            Title rom;
            rom.rom = path;
            rom.id = id;
            rom.path = path;
            rom.system = side.system;
            const std::string name = item["name"].string_or("");
            rom.name = !name.empty() ? name : rom_display_name(path.substr(path.rfind('/') + 1));
            rom.icon = cover_for(side.side, item);
            rom.serial = item["gameId"].string_or("");
            rom.launcher = app.title_id;
            rom.category = Category::game;
            rom.platform = Platform::unknown;
            rom.source = Source::image;
            found.push_back(std::move(rom));
        }
    }
    const int added = place_games(emulator, found, roms);
    emulator.apps[index].games += added;
    return added;
}

int read_retroarch_playlist(Emulator &emulator, std::string_view text, const std::string &name,
                            std::vector<Title> *roms)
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
    const std::string scanned = root["scan_content_dir"].string_or("");
    if (!scanned.empty() &&
        std::find(app->folders.begin(), app->folders.end(), scanned) == app->folders.end())
        app->folders.push_back(scanned);

    std::unordered_set<std::string> listed;
    // The games already listed from a drive slot, by their path without it.
    std::unordered_map<std::string, std::size_t> on_drives; // tail: index in *roms
    for (std::size_t i = 0; i < roms->size(); ++i)
    {
        const Title &rom = (*roms)[i];
        listed.insert(rom.id);
        if (const std::string tail = drive_tail(rom.path); !tail.empty())
            on_drives.emplace(tail, i);
    }
    std::vector<Title> found;
    std::unordered_map<std::string, std::size_t> found_on_drives; // tail: index in found
    FolderIndex folders;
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
        // An archive's member ("game.zip#game.sfc") is RetroArch's to open.
        const std::string file = rom.rom.substr(0, rom.rom.find('#'));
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
        // The folder is listed once; a stat only for a name not in it (a
        // drive that ignores case).
        {
            struct stat info = {};
            if (folders.folder_of(rom.path) && !folders.has(rom.path) &&
                ::stat(rom.path.c_str(), &info) != 0)
                continue;
        }
        const std::string label = item["label"].string_or("");
        // Labels have no extension; the dot keeps rom_display_name from
        // taking one off ("Super Mario Bros. 3").
        rom.name = rom_display_name(label.empty() ? file.substr(file.rfind('/') + 1) : label + ".");
        rom.launcher = app->title_id;
        rom.category = Category::game;
        rom.platform = Platform::unknown;
        rom.source = Source::image;
        // The same game listed from another slot of the same drive: one copy,
        // the one whose folder is there now.
        if (const std::string tail = drive_tail(rom.path); !tail.empty())
        {
            Title *other = nullptr;
            if (const auto at = on_drives.find(tail); at != on_drives.end())
                other = &(*roms)[at->second];
            else if (const auto mine = found_on_drives.find(tail); mine != found_on_drives.end())
                other = &found[mine->second];
            if (other != nullptr)
            {
                if (!folders.folder_of(other->path) && folders.folder_of(rom.path))
                {
                    other->path = rom.path;
                    other->rom = rom.rom;
                }
                continue;
            }
            found_on_drives.emplace(tail, found.size());
        }
        found.push_back(std::move(rom));
    }
    const int added = place_games(emulator, found, roms);
    app->games += added;
    return added;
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
            player.rom = file_for(*retroarch);
            players.push_back(std::move(player));
        }
    }
    const auto standalone = [&](const char *key, const char *label, bool takes)
    {
        const EmulatorApp *app = emulator.app(key);
        if (app == nullptr || !takes)
            return;
        Player player;
        player.key = key;
        player.label = label;
        player.app = app;
        player.rom = file_for(*app);
        players.push_back(std::move(player));
    };
    standalone("porpoise", "Porpoise",
               (game.system == kGameCube || game.system == kWii) && porpoise_takes(ext));
    standalone("ps5sx2", "PS5SX2", game.system == kPs2 && ps2_takes(ext));
    standalone("psswanstation", "PSwanStation", game.system == kPs1 && swan_takes(ext));
    standalone("eden", "ProsperoEden", game.system == kSwitch && eden_takes(ext));
    standalone("ecam", "PS5-ECAM", ecam_takes(game.system, ext));
    // A digital game is its package, a file with no extension.
    standalone("ps5x360", "PS5X360",
               game.system == kXbox360 && (ext == "iso" || ext == "xex" || ext.empty()));
    // PS5SX2 reads its launch note after its jailbreak, where /data is /data.
    if (!players.empty() && players.back().key == "ps5sx2")
        players.back().rom = game.path;
    // A disc folder's game is its PARAM.SFO here.
    standalone("ps5sx3", "PS5SX3", game.system == kPs3 && (ext == "iso" || ext == "sfo"));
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
        std::string path = folder.path;
        while (path.size() > 1 && path.back() == '/')
            path.pop_back();
        const int added = add_app_tree(emulator, i, path, folder.system, roms);
        sort_systems(emulator);
        return added;
    }
    return 0;
}

Emulator scan_emulators(const std::vector<Title> &titles, const std::vector<GameFolder> &folders,
                        std::vector<Title> *roms)
{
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
                read_retroarch_playlist(emulator, text, entry.name, roms);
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
            // PS5SX3 has no way yet to be handed a game: it opens on its
            // shelf, where the game is chosen.
            app.starts_games = app.key != "retroarch" && app.key != "ps5sx3";
            app.folders = distinct_folders(own_folders(app.key, app.root));
            emulator.apps.push_back(std::move(app));
            const std::size_t index = emulator.apps.size() - 1;
            if (known.key == std::string_view("ps5sx3"))
            {
                add_ps5sx3_games(emulator, index, title.path + "/rpcs3", roms);
                continue;
            }
            if (known.key == std::string_view("ecam"))
            {
                add_ecam_games(emulator, index, kEcamData, roms);
                continue;
            }
            if (known.key == std::string_view("eden"))
            {
                add_eden_games(emulator, index, kEdenData, roms);
                continue;
            }
            const std::vector<std::string> own = emulator.apps[index].folders;
            for (const std::string &folder : own)
                add_app_tree(emulator, index, folder, "", roms);
        }
    }
    for (const GameFolder &folder : folders)
        scan_game_folder(emulator, folder, roms);
    if (EmulatorApp *retroarch = emulator.apps.empty() ? nullptr : &emulator.apps.front();
        retroarch != nullptr && retroarch->key == "retroarch")
        retroarch->systems = known_systems(emulator);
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
    const std::string text = ext == "pbp" ? read_at(in, 0, 4096) : ps1_system_cnf(in);
    std::fclose(in);
    return ps1_serial_in(text);
}

namespace
{

constexpr std::size_t kSheetLimit = 64u << 10; // a sheet is a few lines of text

bool is_sheet(const std::string &ext)
{
    return ext == "cue" || ext == "gdi" || ext == "ccd" || ext == "mds";
}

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

// A file as a sheet names it, as a name in the sheet's folder. A path on the
// PC the sheet was made on ("C:\dumps\track 1.bin") gives its name, as the
// emulators read it; any other name with folders is a file somewhere else,
// and that is not the sheet's to take along: empty.
std::string name_in_folder(std::string name)
{
    const bool pc = (name.size() > 2 && name[1] == ':' &&
                     std::isalpha(static_cast<unsigned char>(name[0])) != 0) ||
                    name.rfind("\\\\", 0) == 0;
    const std::size_t slash = name.find_last_of("/\\");
    if (slash != std::string::npos)
    {
        if (!pc)
            return "";
        name.erase(0, slash + 1);
    }
    return name == "." || name == ".." ? std::string() : name;
}

// The files a sheet names: a .cue's FILE lines (FILE "Quiet Bay.bin" BINARY),
// a .gdi's tracks (1 0 4 2352 track01.bin 0: the fifth word).
std::vector<std::string> sheet_files(std::string_view text, bool gdi)
{
    if (text.rfind("\xEF\xBB\xBF", 0) == 0)
        text.remove_prefix(3); // the mark a Windows editor saves a sheet with
    std::vector<std::string> names;
    while (!text.empty())
    {
        const std::size_t end = text.find('\n');
        std::string_view line = text.substr(0, end);
        text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
        if (!line.empty() && line.back() == '\r')
            line.remove_suffix(1);
        std::size_t at = 0;
        std::string name;
        if (gdi)
        {
            for (int word = 0; word < 5; ++word)
                name = next_word(line, &at);
        }
        else if (lower(next_word(line, &at)) == "file")
            name = next_word(line, &at);
        name = name_in_folder(std::move(name));
        if (!name.empty() && std::find(names.begin(), names.end(), name) == names.end())
            names.push_back(std::move(name));
    }
    return names;
}

// The files the sheet `name` in `folder` (ending in a slash, or empty) takes
// along, as it names them: what a .cue or a .gdi lists, and for a .ccd or an
// .mds the images that go by its own name.
std::vector<std::string> sheet_claims(const std::string &folder, const std::string &name)
{
    const std::string ext = extension_of(name);
    if (ext == "cue" || ext == "gdi")
    {
        std::string text;
        return save::read_file(folder + name, &text, kSheetLimit) ? sheet_files(text, ext == "gdi")
                                                                  : std::vector<std::string>();
    }
    const std::string stem = name.substr(0, name.size() - 3); // "Quiet Bay."
    if (ext == "ccd")
        return {stem + "img", stem + "sub"};
    return {stem + "mdf"};
}

} // namespace

std::vector<std::string> companion_files(const std::string &file)
{
    const std::size_t slash = file.rfind('/');
    const std::string folder =
        slash == std::string::npos ? std::string() : file.substr(0, slash + 1);
    const std::string own = file.substr(folder.size());
    if (!is_sheet(extension_of(own)))
        return {};
    // The folder's files by their names in lower case: a sheet made on
    // Windows may spell a name in another case than the file has, and some
    // drives do not tell case apart at all.
    const std::vector<save::DirectoryEntry> entries =
        save::list_directory(folder.empty() ? "." : folder);
    std::unordered_map<std::string, std::vector<std::string>> here;
    for (const save::DirectoryEntry &entry : entries)
    {
        if (!entry.directory)
            here[lower(entry.name)].push_back(entry.name);
    }
    std::vector<std::pair<std::string, std::string>> mine; // as the sheet names it, in lower case
    for (std::string &name : sheet_claims(folder, own))
    {
        std::string key = lower(name);
        if (key != lower(own) && here.count(key) != 0 &&
            std::none_of(mine.begin(), mine.end(),
                         [&](const auto &other) { return other.second == key; }))
            mine.emplace_back(std::move(name), std::move(key));
    }
    // What another sheet here names too stays: it is that game's as well (a
    // disc dumped with both a .ccd and a .cue has one image for the two).
    for (const save::DirectoryEntry &entry : entries)
    {
        if (mine.empty())
            break;
        if (entry.directory || entry.name == own || !is_sheet(extension_of(entry.name)))
            continue;
        for (const std::string &shared : sheet_claims(folder, entry.name))
            std::erase_if(mine,
                          [key = lower(shared)](const auto &name) { return name.second == key; });
    }
    std::vector<std::string> files;
    for (const auto &[name, key] : mine)
    {
        // The file spelled as the sheet spells it, else the only one that
        // differs in case alone; of two such, the sheet's cannot be told.
        const std::vector<std::string> &alike = here[key];
        const bool exact = std::find(alike.begin(), alike.end(), name) != alike.end();
        if (!exact && alike.size() != 1)
            continue;
        const std::string path = folder + (exact ? name : alike.front());
        struct stat info = {};
        // A link is left alone: what it points at is somewhere else.
        if (::lstat(path.c_str(), &info) == 0 && S_ISREG(info.st_mode))
            files.push_back(path);
    }
    return files;
}

Erased erase_game(const std::string &file)
{
    Erased result;
    std::vector<std::string> files = companion_files(file);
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
    return result;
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
    // Disc IDs read on an earlier start, by the disc's path; "-" is a file
    // whose header said nothing, not read again either. An empty one is
    // from before more kinds of file were read: it is read once more.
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
        if ((nintendo || handheld || wiiu || sony) && rom.is_rom() && rom.remote.empty() &&
            !rom.path.empty())
        {
            auto known = disc_ids.find(rom.path);
            if (known == disc_ids.end() || known->second.empty())
            {
                std::string id;
                if (nintendo)
                {
                    Disc disc;
                    read_nintendo_disc(read_head(rom.path), &disc);
                    id = disc.id;
                }
                else if (handheld)
                    id = read_handheld_code(rom.path);
                else if (wiiu)
                    id = read_wiiu_id(rom.path);
                else
                    id = read_ps1_serial(rom.path);
                known = disc_ids.insert_or_assign(rom.path, id.empty() ? "-" : id).first;
                disc_ids_changed = true;
            }
            disc_ids_kept += rom.path + "\t" + known->second + "\n";
            if (rom.serial.empty() && known->second != "-")
                rom.serial = known->second;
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
            const auto known = disc_ids.find(rom.path);
            if (porpoise_covers && known != disc_ids.end() && !known->second.empty() &&
                known->second != "-")
                candidates.push_back(porpoise_dir + "/covers/" + known->second + ".png");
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
        return !tag.empty() && tag[0] == letter &&
               (tag.size() == 1 || std::isdigit(static_cast<unsigned char>(tag[1])) != 0);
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
        if (words.rfind("rev ", 0) == 0 || (words.size() > 1 && words[0] == 'v' &&
                                            std::isdigit(static_cast<unsigned char>(words[1]))))
            score += 1; // a later revision
        // The region, as GoodTools (U, E, J, UE) and No-Intro (USA, Europe) write it.
        for (const std::string &part : split(words, ',', true))
        {
            const std::string name = trim(part);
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
    // A game is its system's tab and its name; a disc or side keeps its own
    // ("(Disc 2)"), since those are not versions of each other.
    const auto key_of = [](const Title &rom)
    {
        std::string key = shelf_system(rom.system) + "\n" + lower(rom.name);
        const std::string file = lower(rom.path);
        for (const char *part : {"(disc ", "(side ", "(disk "})
        {
            const std::size_t at = file.rfind(part);
            if (at != std::string::npos)
                key += file.substr(at, file.find(')', at) - at);
        }
        return key;
    };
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

namespace
{

std::string file_of(const std::string &path)
{
    const std::size_t slash = path.rfind('/');
    return lower(slash == std::string::npos ? path : path.substr(slash + 1));
}

} // namespace

OwnedGames::OwnedGames(const std::vector<Title> &roms)
{
    for (const Title &rom : roms)
    {
        if (!rom.is_rom() || !rom.remote.empty())
            continue;
        const std::string shelf = shelf_system(rom.system);
        keys_.insert(shelf + "\n" + file_of(rom.path));
        keys_.insert(shelf + "\t" + art_key(rom.name));
        // Its file's own name too, whatever system it was put under: a
        // playlist that mixes systems can say the wrong one, and a file named
        // "101-in-1 Megamix [NPEH00068] [PSP].zip" is that game anywhere.
        keys_.insert("*\n" + file_of(rom.path)); // no system is called "*"
    }
}

bool OwnedGames::has(const std::string &system, const std::string &path,
                     const std::string &name) const
{
    const std::string shelf = shelf_system(system);
    std::string file = file_of(path);
    const bool zipped = file.size() > 4 && file.compare(file.size() - 4, 4, ".zip") == 0;
    return keys_.count(shelf + "\n" + file) != 0 || keys_.count("*\n" + file) != 0 ||
           (zipped && keys_.count(shelf + "\n" + file.substr(0, file.size() - 4)) != 0) ||
           keys_.count(shelf + "\t" + art_key(name)) != 0;
}

// Whether a file in a system's folder is a game: what one of the system's
// cores takes, or a ZIP or 7z (RetroArch unpacks those for any core); with no
// core for it yet, any file (the core may come later).
static bool takes_file(const Emulator &emulator, const std::string &system, const std::string &file)
{
    const auto at = std::find_if(emulator.systems.begin(), emulator.systems.end(),
                                 [&](const System &s) { return s.name == system; });
    const std::string ext = extension_of(file);
    if (ext.empty())
        return false;
    if (at == emulator.systems.end() || at->cores.empty() || ext == "zip" || ext == "7z")
        return true;
    return std::any_of(emulator.cores.begin(), emulator.cores.end(),
                       [&](const Core &core)
                       {
                           return takes(core, ext) && std::find(at->cores.begin(), at->cores.end(),
                                                                core.file) != at->cores.end();
                       });
}

int add_remote_games(Emulator &emulator, const std::vector<RemoteGame> &games,
                     std::vector<Title> *roms, bool missing_only)
{
    const EmulatorApp *retroarch = emulator.app("retroarch");
    std::unordered_set<std::string> listed;
    for (const Title &rom : *roms)
        listed.insert(rom.id);
    const OwnedGames owned(*roms);
    std::vector<Title> found;
    for (const RemoteGame &game : games)
    {
        if (static_cast<int>(found.size()) >= kMaxRemoteListed)
            break;
        const std::string system = system_of_folder(game.system_folder, emulator);
        if (system.empty() || game.path.empty())
            continue;
        if (game.filtered && !takes_file(emulator, system, game.path))
            continue;
        if (missing_only && owned.has(system, game.path, game.name))
            continue;
        Title rom;
        rom.rom = game.path;
        rom.id = rom_id(rom.rom);
        if (!listed.insert(rom.id).second)
            continue;
        rom.system = system;
        rom.name = game.name;
        rom.path = game.path;
        rom.remote = game.remote;
        rom.remote_cover = game.cover;
        rom.launcher = retroarch != nullptr ? retroarch->title_id : std::string();
        rom.category = Category::game;
        rom.platform = Platform::unknown;
        rom.source = Source::image;
        found.push_back(std::move(rom));
    }
    return place_games(emulator, found, roms);
}

EmulatorGames find_emulator_games(const std::vector<Title> &titles,
                                  const std::vector<GameFolder> &folders,
                                  const std::string &art_dir, bool every_version,
                                  const std::function<void(const char *)> &step,
                                  const std::vector<RemoteGame> &remote, bool remote_missing_only)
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
    Emulator &emulator = games.emulator;
    std::vector<Title> &roms = games.roms;
    emulator = scan_emulators(installed, folders, &roms);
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
    at("emulator games found");
    if (const EmulatorApp *retroarch = emulator.app("retroarch");
        !every_version && retroarch != nullptr && keep_best_versions(roms, retroarch->title_id) > 0)
    {
        // The tabs' and the emulators' counts follow what is left.
        for (System &system : emulator.systems)
            system.games = static_cast<int>(
                std::count_if(roms.begin(), roms.end(), [&](const Title &rom)
                              { return shelf_system(rom.system) == system.name; }));
        for (EmulatorApp &app : emulator.apps)
            app.games =
                static_cast<int>(std::count_if(roms.begin(), roms.end(), [&](const Title &rom)
                                               { return rom.launcher == app.title_id; }));
    }
    // The emulators' own covers first: high quality, and nothing to download.
    at("best versions kept");
    attach_emulator_covers(roms, "/data/PCSX2", "/data/porpoise",
                           art_dir.empty() ? std::string() : art_dir + "/disc-ids.tsv");
    at("emulator covers");
    const EmulatorApp *retroarch = emulator.app("retroarch");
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
    const int count = static_cast<int>(found.roms.size());
    for (Title &rom : found.roms)
        library.titles.push_back(std::move(rom));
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
    std::unordered_set<std::string> listed;
    for (const Title &title : library.titles)
    {
        if (title.is_rom())
            listed.insert(title.id);
    }
    std::vector<RemoteGame> fresh;
    for (const RemoteGame &game : games)
    {
        if (listed.count(rom_id(game.path)) == 0)
            fresh.push_back(game);
    }
    std::vector<Title> roms;
    const int added = add_remote_games(library.emulator, fresh, &roms, false);
    if (added == 0)
        return 0;
    for (EmulatorApp &app : library.emulator.apps)
    {
        if (app.key == "retroarch")
            app.games += added;
    }
    sort_systems(library.emulator);
    const EmulatorApp *retroarch = library.emulator.app("retroarch");
    attach_rom_art(roms, retroarch != nullptr ? retroarch->root : std::string(), art_dir);
    for (Title &rom : roms)
        library.titles.push_back(std::move(rom));
    return added;
}

} // namespace hui::library
