// ORION Media Center - A game fetched from a RomM server, with all the files it is kept as.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/romm_copy.hpp"

#include "core/save_file.hpp"
#include "library/art_match.hpp"
#include "library/file_names.hpp"
#include "library/game_files.hpp"
#include "library/game_names.hpp"
#include "library/json.hpp"
#include "orion/romm.hpp"
#include "orion/romm_saves.hpp"
#include "orion/set_copy.hpp"
#include "platform/ps5/system.hpp"

#include <algorithm>
#include <cctype>
#include <initializer_list>
#include <map>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include <sys/stat.h>

namespace hui::orion
{

namespace
{

using library::extension_of;
using library::file_of;
using library::folder_of;
using library::lower;
using library::stem_of;

// A game's page has its texts and pictures' addresses, then some 700 bytes a
// file. In memory that is five times as much, of ORION's 128 MB.
constexpr std::size_t kMaxPage = 4u << 20;
// More are not asked for one by one: a game of so many files is its own
// folder on a drive, or an archive.
constexpr std::size_t kMostFiles = 3000;
// No game has as many discs: of a folder with more to start from, these are.
constexpr std::size_t kMostStarts = 99;

bool has_ending(std::string_view file, std::initializer_list<std::string_view> endings)
{
    return std::find(endings.begin(), endings.end(), extension_of(file)) != endings.end();
}

bool is_archive(std::string_view file)
{
    return has_ending(file, {"zip", "7z"});
}

// What tells about a game or shows it, and is none of it.
bool is_document(std::string_view file)
{
    return has_ending(file, {"txt", "nfo",  "diz",  "pdf", "rtf", "doc",  "docx",
                             "md",  "htm",  "html", "url", "jpg", "jpeg", "png",
                             "gif", "webp", "bmp",  "sfv", "md5", "sha1", "torrent"});
}

// What lies beside a game's file and starts nothing: a disc's protection, its
// songs, a cartridge's saves and patches, notes for a program.
bool is_beside(std::string_view file)
{
    return has_ending(file, {"sbi",   "lsd",  "sub",  "msu", "pcm",    "ogg", "mp3",  "wav",
                             "flac",  "ape",  "srm",  "sav", "sra",    "eep", "fla",  "rtc",
                             "state", "ips",  "bps",  "ups", "xdelta", "ppf", "cht",  "cfg",
                             "ini",   "conf", "json", "xml", "dat",    "key", "keys", "m3u"}) ||
           extension_of(file).empty();
}

// An image of a disc by itself. A .bin is one only where nothing better is.
bool is_image(std::string_view file)
{
    return has_ending(file, {"chd", "pbp", "iso", "cso", "zso", "cdi", "nrg", "mdf", "img", "toc",
                             "ecm", "rvz", "wia", "gcz", "gcm", "wbfs", "ciso"});
}

bool is_pc_program(std::string_view file)
{
    return has_ending(file, {"exe", "com", "bat"});
}

bool is_pc(const std::string &system)
{
    const std::string name = lower(system);
    return name == "dos" || name == "msdos" || name == "pc" || name == "ibm-pc" ||
           name.rfind("win", 0) == 0;
}

// A cabinet's game is an archive of its chips; a disc or a hard disk lies
// beside it.
bool is_cabinet(const std::string &system)
{
    const std::string name = lower(system);
    for (const char *known : {"arcade", "mame", "fbneo", "fba", "naomi", "atomiswave", "cps",
                              "model2", "model3", "hikaru", "stv"})
    {
        if (name.find(known) != std::string::npos)
            return true;
    }
    return (name.find("neogeo") != std::string::npos ||
            name.find("neo-geo") != std::string::npos) &&
           name.find("cd") == std::string::npos && name.find("pocket") == std::string::npos;
}

// The one a game that is kept unpacked starts from, as its emulator looks for
// it: a Wii U game's title.tmd or program, an Xbox 360 game's (a digital one is
// a file without an ending, its data in "<file>.data/"), a PS3 game's
// PARAM.SFO, a Switch 2 game's program (not an update's), the note that tells
// ScummVM which game it is. Empty for any other.
std::string unpacked_start(const std::vector<RommFile> &files)
{
    std::unordered_set<std::string> with_data;
    for (const RommFile &file : files)
    {
        const std::string folder(folder_of(file.name));
        if (folder.ends_with(".data/"))
            with_data.insert(folder.substr(0, folder.size() - 6));
    }
    std::string best;
    int best_rank = 0;
    for (const RommFile &file : files)
    {
        const std::string name = "/" + lower(file.name);
        int rank = 0;
        if (has_ending(name, {"scummvm", "svm"}) || name.ends_with("/title.tmd") ||
            name.ends_with("/default.xex") || name.ends_with("/default.xbe") ||
            name.ends_with("/ps3_game/param.sfo") || with_data.count(file.name) != 0 ||
            (name.ends_with("/exefs/main") && name.find("/updates/") == std::string::npos))
            rank = 2;
        else if (extension_of(name) == "rpx" && folder_of(name).ends_with("/code/"))
            rank = 1;
        if (rank > best_rank || (rank > 0 && rank == best_rank && file.name.size() < best.size()))
        {
            best = file.name;
            best_rank = rank;
        }
    }
    return best;
}

// "Disc 2" before "Disc 10".
bool natural_less(std::string_view a, std::string_view b)
{
    const auto digit = [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; };
    while (!a.empty() && !b.empty())
    {
        if (digit(a.front()) && digit(b.front()))
        {
            const auto number = [&digit](std::string_view *text)
            {
                while (text->size() > 1 && text->front() == '0' && digit((*text)[1]))
                    text->remove_prefix(1);
                std::size_t end = 0;
                while (end < text->size() && digit((*text)[end]))
                    ++end;
                const std::string_view digits = text->substr(0, end);
                text->remove_prefix(end);
                return digits;
            };
            const std::string_view one = number(&a);
            const std::string_view other = number(&b);
            if (one != other)
                return one.size() != other.size() ? one.size() < other.size() : one < other;
            continue;
        }
        if (a.front() != b.front())
            return a.front() < b.front();
        a.remove_prefix(1);
        b.remove_prefix(1);
    }
    return a.size() < b.size();
}

// A game's discs in the order they are played in; of two versions the better
// one first (library::version_score).
void put_in_order(std::vector<std::string> *names, const std::string &game)
{
    struct Key
    {
        bool other;       // not of the game's own name
        std::string part; // "disc2"
        int score;
        std::string name;
    };
    std::vector<std::pair<Key, std::string>> keyed;
    for (std::string &name : *names)
    {
        Key key = {lower(stem_of(file_of(name))) != lower(game), library::game_part(name),
                   -library::version_score(name), lower(name)};
        keyed.emplace_back(std::move(key), std::move(name));
    }
    std::sort(keyed.begin(), keyed.end(),
              [](const auto &one, const auto &two)
              {
                  const Key &a = one.first;
                  const Key &b = two.first;
                  if (a.other != b.other)
                      return b.other;
                  if (a.part != b.part)
                      return natural_less(a.part, b.part);
                  if (a.score != b.score)
                      return a.score < b.score;
                  return natural_less(a.name, b.name);
              });
    names->clear();
    for (auto &[key, name] : keyed)
        names->push_back(std::move(name));
}

using Read = std::function<std::string(const std::string &name)>;

// The files by their names in lower case: a sheet may spell one in another
// case than the server has it in.
std::unordered_map<std::string, std::string> by_name(const std::vector<RommFile> &files)
{
    std::unordered_map<std::string, std::string> names;
    for (const RommFile &file : files)
        names.emplace(lower(file.name), file.name);
    return names;
}

// What the folder's own list of discs names, of what is there.
std::vector<std::string> own_list(const std::vector<RommFile> &files, const std::string &game,
                                  const Read &read)
{
    std::vector<std::string> lists;
    for (const RommFile &file : files)
    {
        if (extension_of(file.name) == "m3u" && file.name.find('/') == std::string::npos)
            lists.push_back(file.name);
    }
    put_in_order(&lists, game);
    const std::unordered_map<std::string, std::string> names = by_name(files);
    for (const std::string &list : lists)
    {
        std::vector<std::string> discs;
        for (const library::NamedFile &named : library::files_named(list, read(list)))
        {
            if (const auto at = names.find(lower(named.name)); at != names.end())
                discs.push_back(at->second);
        }
        if (!discs.empty())
            return discs;
    }
    return {};
}

// The discs among the files, each by its sheet, or by the image where no
// sheet has it.
std::vector<std::string> discs_among(const std::vector<RommFile> &files, const Read &read)
{
    std::map<std::string, std::vector<std::string>> folders; // the names in each
    for (const RommFile &file : files)
        folders[std::string(folder_of(file.name))].emplace_back(file_of(file.name));
    std::vector<std::string> discs;
    std::vector<std::string> plain; // .bin
    for (const auto &[folder, names] : folders)
    {
        std::unordered_map<std::string, std::string> here; // by their names in lower case
        std::vector<std::string> sheets;
        for (const std::string &name : names)
        {
            here.emplace(lower(name), name);
            if (library::is_sheet(name))
                sheets.push_back(name);
        }
        // Of two sheets of one disc the .cue: every emulator reads that.
        const auto rank = [](const std::string &sheet)
        {
            const std::string ext = extension_of(sheet);
            return ext == "cue" ? 0 : ext == "gdi" ? 1 : ext == "ccd" ? 2 : 3;
        };
        std::sort(sheets.begin(), sheets.end(), [&](const std::string &a, const std::string &b)
                  { return rank(a) != rank(b) ? rank(a) < rank(b) : a < b; });
        std::unordered_set<std::string> done; // the discs, by what they are called
        for (const std::string &sheet : sheets)
        {
            const std::string disc = lower(stem_of(sheet));
            if (done.count(disc) != 0)
                continue;
            bool any = false;
            bool all = true;
            for (const library::NamedFile &named :
                 library::files_named(sheet, read(folder + sheet)))
            {
                const bool is_here = here.count(lower(named.name)) != 0;
                any = any || (named.needed && is_here);
                all = all && (!named.needed || is_here);
            }
            std::string start = any ? sheet : std::string();
            // A sheet that goes on naming what its image was called once
            // (library::image_beside).
            for (const char *ending : {".bin", ".img", ".iso"})
            {
                const auto image = here.find(disc + ending);
                if ((any && all) || extension_of(sheet) != "cue" || image == here.end())
                    continue;
                start = image->second;
                break;
            }
            if (start.empty())
                continue; // of a disc that is not there
            done.insert(disc);
            discs.push_back(folder + start);
        }
        const std::vector<int> sheet_of = library::sheets_of_tracks(
            names, [](std::size_t, std::size_t) { return true; },
            [&](const std::string &sheet) { return read(folder + sheet); });
        for (std::size_t i = 0; i < names.size(); ++i)
        {
            if (sheet_of[i] >= 0 || library::is_sheet(names[i]))
                continue;
            if (is_image(names[i]))
                discs.push_back(folder + names[i]);
            else if (extension_of(names[i]) == "bin")
                plain.push_back(folder + names[i]);
        }
    }
    return discs.empty() ? plain : discs;
}

// What a game on no disc starts from: every file of it of one kind (a game on
// four floppies), or the one that has the game's name, the largest of those.
std::vector<std::string> programs_among(const std::vector<RommFile> &files, const std::string &game,
                                        bool packed)
{
    std::vector<const RommFile *> programs;
    for (const RommFile &file : files)
    {
        if (!is_beside(file.name) && !is_document(file.name) && !library::is_sheet(file.name) &&
            (!packed || is_archive(file.name)))
            programs.push_back(&file);
    }
    const auto archive = [](const RommFile *file) { return is_archive(file->name); };
    if (!std::all_of(programs.begin(), programs.end(), archive))
        std::erase_if(programs, archive);
    std::unordered_set<std::string> kinds;
    for (const RommFile *file : programs)
        kinds.insert(extension_of(file->name));
    if (kinds.size() > 1)
    {
        const auto its = [&game](const RommFile *file)
        { return lower(stem_of(file_of(file->name))) == lower(game); };
        if (std::any_of(programs.begin(), programs.end(), its))
            std::erase_if(programs, [&its](const RommFile *file) { return !its(file); });
        const RommFile *largest = *std::max_element(programs.begin(), programs.end(),
                                                    [](const RommFile *a, const RommFile *b)
                                                    { return a->size < b->size; });
        programs = {largest};
    }
    std::vector<std::string> names;
    for (const RommFile *file : programs)
        names.push_back(file->name);
    return names;
}

// A game that is a folder on the server, on its way in.
class FolderCopy
{
  public:
    FolderCopy(const std::string &url, const std::vector<std::string> &headers,
               const std::string &path, std::size_t limit, CameAlong *along)
        : url_(url), page_(url.substr(0, url.rfind("/content/"))), headers_(headers), path_(path),
          top_(folder_of(path)), folder_(library::set_folder(path)), left_(limit), along_(along),
          coming_(top_)
    {
    }

    bool run(std::string *error)
    {
        std::vector<RommFile> listed;
        std::string page;
        std::string why;
        if (sys::http_get(page_, headers_, kMaxPage, &page, &why))
            parse_romm_files(page, &listed);
        else if (why != "too large")
        {
            *error = why;
            return false;
        }
        page = std::string(); // not in memory beside gigabytes on their way
        const std::vector<RommFile> files = romm_own_files(listed);
        const bool one_by_one =
            !files.empty() && files.size() <= kMostFiles &&
            std::all_of(files.begin(), files.end(), [](const RommFile &f) { return f.id > 0; });
        library::GameSet set;
        if (one_by_one && !bring_files(files, &set, error))
            return false;
        if (set.starts.empty())
        {
            // Of one file the server makes no archive.
            const std::string packed =
                listed.size() == 1 ? library::set_name(listed.front().name) : folder_ + ".zip";
            const SetCopy::Came came = bring(url_, packed, 0, error);
            if (came == SetCopy::Came::missing)
                *error = "HTTP 404";
            if (came != SetCopy::Came::here)
                return false;
            set.starts = {packed};
        }
        for (auto *names : {&set.starts, &set.others})
        {
            for (std::string &name : *names)
                name = folder_ + "/" + name;
        }
        if (!save::write_atomic(path_ + ".part", library::set_text(set)).empty())
        {
            std::remove((path_ + ".part").c_str());
            *error = "could not write the file (disk full?)";
            return false;
        }
        coming_.add_start(path_);
        return coming_.put_in_place(error);
    }

  private:
    std::string place(const std::string &name) const
    {
        return top_ + folder_ + "/" + name;
    }
    // A sheet that has come; it has its name once all of the game is here.
    std::string text_of(const std::string &name) const
    {
        std::string text;
        if (!save::read_file(place(name) + ".part", &text, library::kSheetLimit))
            save::read_file(place(name), &text, library::kSheetLimit);
        return text;
    }

    // One file, or all of them packed. What is here already from a copy that
    // was cut short at its very end is not asked for again.
    SetCopy::Came bring(const std::string &url, const std::string &name, std::uint64_t size,
                        std::string *error)
    {
        const std::string file = place(name);
        struct stat info = {};
        if (size > 0 && ::stat(file.c_str(), &info) == 0 && S_ISREG(info.st_mode) &&
            static_cast<std::uint64_t>(info.st_size) == size)
            return SetCopy::Came::here;
        if (!ComingFiles::make_folder(file, error))
            return SetCopy::Came::failed;
        std::string why;
        const bool came =
            sys::http_download(url, headers_, file + ".part", left_, &along_->running, &why);
        const std::uint64_t bytes = along_->running.exchange(0);
        if (!came)
        {
            coming_.drop_folder(file);
            if (why == "HTTP 404")
                return SetCopy::Came::missing;
            *error = why;
            return SetCopy::Came::failed;
        }
        along_->whole += bytes;
        left_ -= std::min<std::uint64_t>(bytes, left_);
        coming_.add(file);
        return SetCopy::Came::here;
    }

    // The files that make the game up. *set stays without a start where it
    // cannot be told from their names what that is: nothing has come then.
    bool bring_files(const std::vector<RommFile> &listed, library::GameSet *set, std::string *error)
    {
        std::vector<RommFile> files = listed;
        // The sheets first: what they name says what the game starts from,
        // and how the names of its files are to be spelled.
        std::stable_partition(files.begin(), files.end(), [](const RommFile &file)
                              { return library::in_several_files(file.name); });
        const auto url_of = [this](const RommFile &file)
        {
            return page_ + "/content/" + library::url_encode(std::string(file_of(file.name))) +
                   "?file_ids=" + std::to_string(file.id);
        };
        const std::string system(file_of(std::string_view(top_).substr(0, top_.size() - 1)));
        const Read read = [this](const std::string &name) { return text_of(name); };
        std::vector<RommFile> here;
        std::string missing;
        const auto fetch = [&](RommFile file, const std::string &name)
        {
            const std::string url = url_of(file);
            const SetCopy::Came came = bring(url, name, file.size, error);
            if (came == SetCopy::Came::here)
            {
                file.name = name;
                here.push_back(std::move(file));
            }
            else if (missing.empty())
                missing = name;
            return came != SetCopy::Came::failed;
        };
        std::size_t next = 0;
        for (; next < files.size() && library::in_several_files(files[next].name); ++next)
        {
            if (!fetch(files[next], library::set_name(files[next].name)))
                return false;
        }
        const std::unordered_map<std::string, std::string> spelled = names_in_sheets(here, files);
        std::unordered_set<std::string> taken;
        for (const RommFile &file : files)
            taken.insert(file.name);
        std::vector<RommFile> all = here;
        for (std::size_t i = next; i < files.size(); ++i)
        {
            RommFile file = files[i];
            // Not a name that another file there has.
            const auto at = spelled.find(lower(file.name));
            if (at != spelled.end() && (at->second == file.name || taken.insert(at->second).second))
                file.name = at->second;
            else
                file.name = library::set_name(file.name);
            all.push_back(std::move(file));
        }
        if (romm_set(all, folder_, system, read).starts.empty())
        {
            coming_.keep(0);
            return true;
        }
        const std::size_t first = here.size(); // of the others, in all
        for (std::size_t i = next; i < files.size(); ++i)
        {
            if (!fetch(files[i], all[first + i - next].name))
                return false;
        }
        *set = romm_set(here, folder_, system, read);
        if (!set->starts.empty())
            return true;
        *error = missing + ": No such file or directory";
        return false;
    }

    // How the sheets spell the names of files there are: the console tells
    // "TRACK01.BIN" from "track01.bin", and the PC a sheet was made on did not.
    std::unordered_map<std::string, std::string>
    names_in_sheets(const std::vector<RommFile> &sheets, const std::vector<RommFile> &files) const
    {
        std::unordered_set<std::string> exact;
        for (const RommFile &file : files)
            exact.insert(file.name);
        std::unordered_map<std::string, std::string> spelled;
        for (const RommFile &sheet : sheets)
        {
            if (!library::is_sheet(sheet.name))
                continue; // the folder's own list of discs: ORION writes one
            const std::string folder(folder_of(sheet.name));
            for (const library::NamedFile &named :
                 library::files_named(sheet.name, text_of(sheet.name)))
            {
                std::string name = folder + named.name;
                if (!library::stays_below(named.name))
                    continue;
                // One sheet has it as it is there: that one keeps it.
                if (exact.count(name) != 0)
                    spelled[lower(name)] = name;
                else
                    spelled.emplace(lower(name), std::move(name));
            }
        }
        return spelled;
    }

    const std::string url_;
    const std::string page_; // the game's own
    const std::vector<std::string> &headers_;
    const std::string path_;
    const std::string top_;    // its system's folder, with the slash
    const std::string folder_; // where its files go, in that
    std::uint64_t left_;       // of the bytes it may take
    CameAlong *along_;
    ComingFiles coming_;
};

// A sheet or a list of discs that is a game of its own on the server, with
// what it names: files of the same folder there, each a game of its own too.
bool copy_sheet(const std::string &state_dir, const std::string &url,
                const std::vector<std::string> &headers, const std::string &path, std::size_t limit,
                CameAlong *along, std::string *error)
{
    const std::string base = url.substr(0, url.find("/api/roms/"));
    const std::string own(file_of(path));
    const std::string top(folder_of(path));
    const std::string system(file_of(std::string_view(top).substr(0, top.size() - 1)));
    std::optional<std::unordered_map<std::string, std::string>> others; // name: address
    const auto address_of = [&](const std::string &name)
    {
        if (name == own)
            return url;
        if (!others)
        {
            others.emplace();
            std::string text;
            save::read_file(state_dir + "/romm-games.tsv", &text, 32u << 20);
            for (const RommGame &game : read_romm_catalogue(text))
            {
                if (game.fs_slug == system && !game.multi)
                    others->emplace(lower(game.fs_name), romm_content_url(base, game));
            }
        }
        const auto found = others->find(lower(name));
        return found == others->end() ? std::string() : found->second;
    };
    SetCopy copy(
        [&](const std::string &name, const std::string &to, std::atomic<std::uint64_t> *bytes,
            std::string *why)
        {
            const std::string from = address_of(name);
            if (from.empty())
                return SetCopy::Came::missing;
            if (sys::http_download(from, headers, to, limit, bytes, why))
                return SetCopy::Came::here;
            return *why == "HTTP 404" ? SetCopy::Came::missing : SetCopy::Came::failed;
        },
        along);
    return copy.run(own, path, error);
}

} // namespace

bool parse_romm_files(std::string_view text, std::vector<RommFile> *files)
{
    files->clear();
    json::Value root;
    if (!json::parse(text, &root) || !root["files"].is_array())
        return false;
    const std::string in = "/" + root["fs_name"].string_or("") + "/";
    std::unordered_set<std::string> names;
    for (const json::Value &item : root["files"].elements())
    {
        if (item["missing_from_fs"].bool_or(false))
            continue;
        RommFile file;
        file.id = item["id"].count_or(0);
        const std::string own =
            item["file_name"].string_or(item["filename"].string_or(item.string_or("")));
        // Its place on the server is "roms/psx/Vale (USA)/dlc/More.bin".
        std::string place = item["full_path"].string_or("");
        if (place.empty())
            place = item["file_path"].string_or("") + "/" + own;
        const std::size_t folder = place.find(in);
        file.name = folder == std::string::npos ? own : place.substr(folder + in.size());
        file.size = static_cast<std::uint64_t>(item["file_size_bytes"].count_or(0));
        file.category = lower(item["category"].string_or(""));
        if (library::stays_below(file.name) && file.name.back() != '/' &&
            file.name.find("//") == std::string::npos &&
            names.insert(library::set_name(file.name)).second)
            files->push_back(std::move(file));
    }
    return !files->empty();
}

std::vector<RommFile> romm_own_files(const std::vector<RommFile> &files)
{
    const auto aside = [](const RommFile &file)
    {
        for (const char *known :
             {"manual", "walkthrough", "screenshot", "soundtrack", "cheat", "patch"})
        {
            if (file.category == known)
                return true;
        }
        return false;
    };
    const auto may_start = [](const RommFile &file)
    { return !is_document(file.name) && !is_beside(file.name); };
    std::vector<RommFile> own;
    std::vector<RommFile> all; // with its updates, hacks, translations, ...
    for (const RommFile &file : files)
    {
        // A .part is the rest of a download, on the server as it is here
        // (remove_cut_off_downloads).
        if (aside(file) || extension_of(file.name) == "part")
            continue;
        all.push_back(file);
        if (file.category.empty() || file.category == "game")
            own.push_back(file);
    }
    if (std::none_of(own.begin(), own.end(), may_start))
        own = std::move(all);
    // Of a game kept unpacked any file may be read: its pictures are its own.
    if (unpacked_start(own).empty())
        std::erase_if(own, [](const RommFile &file) { return is_document(file.name); });
    return own;
}

library::GameSet romm_set(const std::vector<RommFile> &files, const std::string &game,
                          const std::string &system, const Read &read)
{
    library::GameSet set;
    set.starts = own_list(files, game, read);
    if (set.starts.empty())
    {
        if (std::string start = unpacked_start(files); !start.empty())
            set.starts = {std::move(start)};
    }
    if (set.starts.empty())
    {
        const auto has = [&files](const auto &kind)
        {
            return std::any_of(files.begin(), files.end(),
                               [&kind](const RommFile &file) { return kind(file.name); });
        };
        const bool discs = has(library::is_sheet) || has(is_image);
        // The core that plays a PC's games takes the whole of one packed.
        if (has(is_pc_program) && (is_pc(system) || !discs))
            return set;
        const bool packed = is_cabinet(system) && has(is_archive);
        if (!packed)
            set.starts = discs_among(files, read);
        if (set.starts.empty())
            set.starts = programs_among(files, game, packed);
        put_in_order(&set.starts, game);
    }
    if (set.starts.size() > kMostStarts)
        set.starts.resize(kMostStarts);
    const std::unordered_set<std::string> starts(set.starts.begin(), set.starts.end());
    for (const RommFile &file : files)
    {
        if (starts.count(file.name) == 0)
            set.others.push_back(file.name);
    }
    return set;
}

bool download_romm_file(const std::string &state_dir, const std::string &url,
                        const std::vector<std::string> &headers, const std::string &path,
                        std::size_t limit, CameAlong *along, std::string *error)
{
    if (romm_id_from_url(url) > 0 && url.find("/content/") != std::string::npos)
    {
        if (extension_of(path) == "m3u" && url.ends_with(".zip"))
            return FolderCopy(url, headers, path, limit, along).run(error);
        if (library::in_several_files(path))
            return copy_sheet(state_dir, url, headers, path, limit, along, error);
    }
    return sys::http_download(url, headers, path, limit, nullptr, error);
}

} // namespace hui::orion
