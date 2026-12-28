// ORION Media Center - Removing titles: the question, the hold on Delete, the helper's request.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/removal.hpp"

#include "core/i18n.hpp"
#include "core/letters.hpp"
#include "library/emulators.hpp"
#include "library/game_files.hpp"
#include "orion/files_here.hpp"
#include "orion/folder_delete.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <unordered_map>
#include <utility>

namespace hui::orion
{
namespace
{

// The titles that go, for a question: by name, since neither ticks nor an
// archive have an order the player knows, and in one paragraph, so three
// lines hold some ten names where a line each held three. The bytes are those
// three lines in the usual face: past them a list says less than it costs to
// read, and a whole library ticked must not become a text of its length. The
// first is named whatever its length.
std::string listed_by_name(std::vector<std::string> names)
{
    constexpr std::size_t kListed = 150;
    sort_names(&names);
    std::string listed;
    for (const std::string &name : names)
    {
        const std::string next = one_line(name);
        if (!listed.empty() && listed.size() + 2 + next.size() > kListed)
        {
            listed += ", …";
            break;
        }
        if (!listed.empty())
            listed += ", ";
        listed += next;
    }
    return listed;
}

// The button a delete is held on. It has room for what it says at the end of
// the hold from the start, so the answers never move under a held Cross.
ui::DialogButton delete_button()
{
    ui::DialogButton button;
    button.label = delete_label(0.0f);
    button.kind = ui::ButtonKind::primary;
    button.destructive = true;
    button.room_for = delete_label(kHoldToDelete);
    return button;
}

// Whether a path is this folder or in it, whatever its letters' case: some
// drives do not tell the two apart.
bool is_in(std::string_view path, std::string_view folder)
{
    return path.size() >= folder.size() &&
           std::equal(folder.begin(), folder.end(), path.begin(),
                      [](char a, char b)
                      {
                          return std::tolower(static_cast<unsigned char>(a)) ==
                                 std::tolower(static_cast<unsigned char>(b));
                      }) &&
           (path.size() == folder.size() || path[folder.size()] == '/');
}

} // namespace

bool in_own_folder(const library::Title &game, const library::Library &library)
{
    const std::string folder = game.is_rom() ? library::game_folder(game.path) : std::string();
    if (folder.empty())
        return true;
    if (!may_be_erased(folder))
        return false;
    const auto holds = [&folder](const std::string &path) { return is_in(path, folder); };
    return std::none_of(library.emulator.places.begin(), library.emulator.places.end(), holds) &&
           std::none_of(library.roots.begin(), library.roots.end(), holds) &&
           std::none_of(library.titles.begin(), library.titles.end(),
                        [&](const library::Title &title)
                        { return !is_in(title.path, game.path) && is_in(title.path, folder); });
}

void style_questions(ui::DialogStyle *style)
{
    style->title_lines = 3; // a game's name can be longer than a line
    style->body_lines = kQuestionLines;
    style->buttons = ui::DialogButtons::fit;
}

std::vector<std::string> archive_mates(const std::vector<library::Title> &titles,
                                       const library::Title &game)
{
    std::vector<std::string> names;
    for (const library::Title &title : titles)
    {
        if (library::is_archive_mate(title, game))
            names.push_back(title.name);
    }
    return names;
}

ui::DialogContent removal_question(Removal kind, const library::Title &title,
                                   const std::vector<std::string> &companions,
                                   const std::vector<std::string> &others)
{
    ui::DialogContent content;
    if (kind == Removal::home)
    {
        content.icon = ui::StatusKind::warning;
        content.title = i18n::trf("Remove {0} from the home screen?", {title.name});
        content.title_name = title.name;
        content.body = i18n::trf(
            "Its files stay where they are:\n{0}\nORION moves it to the Hidden tab.", {title.path});
        content.buttons = {{i18n::tr("Cancel")},
                           {i18n::tr("Remove"), ui::ButtonKind::primary, false}};
    }
    else
    {
        content.icon = ui::StatusKind::danger;
        content.title = i18n::trf("Delete {0}?", {title.name});
        content.title_name = title.name;
        // A disc kept as a sheet and its tracks goes whole (the sheet alone
        // is a few hundred bytes): the tracks are named with it, so the
        // player sees all that is erased. They come last in the dialog,
        // after the warning: it shows kQuestionLines lines, and what does
        // not fit is cut at the end, which must be the list's.
        const bool file = kind == Removal::file;
        const std::string folder =
            file && title.is_rom() ? library::game_folder(title.path) : std::string();
        std::string files = title.path;
        int tracks = 0;
        if (file && title.source != library::Source::payload)
        {
            for (const std::string &companion : companions)
            {
                if (++tracks > 5)
                {
                    files += "\n…";
                    break;
                }
                files += "\n" + companion.substr(companion.rfind('/') + 1);
            }
        }
        content.body =
            title.source == library::Source::installed
                ? i18n::tr("The console uninstalls it, as Delete on its home screen does. Its "
                           "saved data stays.\nThis cannot be undone.")
            : file && title.source == library::Source::payload
                ? i18n::trf("The ELF file is erased for good:\n{0}\nThis cannot be undone.",
                            {title.path})
            : !folder.empty()
                ? i18n::trf("Its folder is erased for good, with everything in it:\n{0}\nThis "
                            "cannot be undone.",
                            {folder})
            : file && tracks > 0
                ? i18n::trf("Its game files are erased for good.\nThis cannot be undone.\n{0}",
                            {files})
            // An archive goes whole as well. How many games it takes is said
            // before the warning; which ones, and where it is, after.
            : file && !others.empty()
                ? i18n::plural(static_cast<long long>(others.size()),
                               "Its archive is erased for good, with the other game in it.\n"
                               "This cannot be undone.",
                               "Its archive is erased for good, with {0} other games in it.\n"
                               "This cannot be undone.") +
                      "\n" + listed_by_name(others) + "\n" + title.path
            : file ? i18n::trf("Its game file is erased for good:\n{0}\nThis cannot be undone.",
                               {title.path})
                   : i18n::trf("Its files are erased for good:\n{0}\nIt leaves the home screen "
                               "too.\nThis cannot be undone.",
                               {title.path});
        content.buttons = {{i18n::tr("Cancel")}, delete_button()};
    }
    content.default_button = 0;
    return content;
}

ui::DialogContent removal_question(std::vector<std::string> names, const TickedCounts &ticked)
{
    ui::DialogContent content;
    content.icon = ui::StatusKind::danger;
    content.title = i18n::plural(static_cast<long long>(names.size()), "Delete {0} title?",
                                 "Delete {0} titles?");
    // What happens comes first and the names last, as for one title: the
    // dialog cuts what is past its lines, which must be the names. Named
    // first, a line each, in a dialog of six lines, four titles left "This
    // cannot be undone." out and six left nothing of the warning at all.
    content.body = i18n::tr("Game files and ELF files are erased; installed apps are uninstalled "
                            "by the console. Saved data stays.\nThis cannot be undone.");
    const auto add = [&content](int count, const std::string &line)
    { content.body += count > 0 ? "\n" + line : std::string(); };
    add(ticked.folders,
        i18n::plural(ticked.folders, "{0} game is a folder: everything in it is erased.",
                     "{0} games are folders: everything in them is erased."));
    add(ticked.kept,
        i18n::plural(ticked.kept,
                     "{0} ticked title is not deleted here: it has Remove… in its own menu.",
                     "{0} ticked titles are not deleted here: they have Remove… in their own "
                     "menus."));
    add(ticked.shared,
        i18n::plural(ticked.shared, "{0} ticked title is not deleted: its folder is not its alone.",
                     "{0} ticked titles are not deleted: their folders are not theirs alone."));
    add(ticked.away, i18n::plural(ticked.away, "{0} ticked title is not on this console.",
                                  "{0} ticked titles are not on this console."));
    if (const std::string listed = listed_by_name(std::move(names)); !listed.empty())
        content.body += "\n" + listed;
    content.buttons = {{i18n::tr("Cancel")}, delete_button()};
    content.default_button = 0;
    return content;
}

std::string delete_label(float held)
{
    if (held <= 0.0f)
        return i18n::tr("Hold Cross to delete"); // the fonts have no ✕
    return i18n::trf("Keep holding… {0}%",
                     {std::to_string(static_cast<int>(held / kHoldToDelete * 100.0f))});
}

DeleteHold::Step DeleteHold::update(bool holding, float dt)
{
    if (!holding)
    {
        // Let go too soon: nothing happens, and the button says so again.
        if (held_ <= 0.0f)
            return Step::nothing;
        held_ = 0.0f;
        return Step::label;
    }
    const float was = held_;
    held_ += dt;
    if (held_ >= kHoldToDelete)
    {
        held_ = 0.0f;
        return Step::fire;
    }
    // The label counts up in tenths of a second, so it changes as you hold.
    return static_cast<int>(was * 10.0f) != static_cast<int>(held_ * 10.0f) || was == 0.0f
               ? Step::label
               : Step::nothing;
}

std::string one_line(std::string text)
{
    for (char &c : text)
    {
        if (c == '\n' || c == '\r' || c == '\t')
            c = ' ';
    }
    return text;
}

std::string removal_request(const std::string &self, const std::string &self_path, Removal kind,
                            const library::Title &title)
{
    return self + "\n@remove " + (kind == Removal::home ? "home" : "erase") + "\t" + title.id +
           "\t" + one_line(title.name) + "\n@remove-result " + self_path + "/remove-result.txt\n";
}

bool read_removal_result(std::string_view text, RemovalResult *result)
{
    const std::size_t tab = text.find('\t');
    const std::string_view head = text.substr(0, tab);
    std::string_view message =
        tab == std::string_view::npos ? std::string_view() : text.substr(tab + 1);
    while (!message.empty() && (message.back() == '\n' || message.back() == '\r'))
        message.remove_suffix(1);
    const std::size_t first = head.find(' ');
    const std::size_t second =
        first == std::string_view::npos ? std::string_view::npos : head.find(' ', first + 1);
    if (first == std::string_view::npos || second == std::string_view::npos)
        return false;
    result->kind = head.substr(0, first) == "home" ? Removal::home : Removal::erase;
    result->ok = head.substr(first + 1, second - first - 1) == "1";
    result->id = std::string(head.substr(second + 1));
    result->message = std::string(message);
    return true;
}

std::string removal_note(int erased, int folders, int uninstalls, int failed)
{
    std::string note;
    const auto add = [&note](const std::string &part)
    { note += (note.empty() ? "" : "   ·   ") + part; };
    // Apps alone have no files of their own to count: "0 files deleted" in
    // front of them read as if nothing had worked.
    if (erased > 0 || (folders <= 0 && uninstalls <= 0 && failed <= 0))
        add(i18n::plural(erased, "{0} file deleted", "{0} files deleted"));
    if (folders > 0)
        add(i18n::plural(folders, "{0} game folder to delete", "{0} game folders to delete"));
    if (uninstalls > 0)
        add(i18n::plural(uninstalls, "{0} app to uninstall", "{0} apps to uninstall"));
    if (failed > 0)
        add(i18n::plural(failed, "{0} could not be deleted", "{0} could not be deleted"));
    return note;
}

void forget_returned(std::unordered_set<std::string> *removed,
                     const std::vector<library::Title> &titles,
                     const std::unordered_set<std::string> &going)
{
    if (removed->empty())
        return;
    FilesHere files;
    for (const library::Title &title : titles)
    {
        // The console's own titles are not read again while ORION is open:
        // one of them is listed until it closes, whatever became of it.
        const bool one_file = title.is_rom() || title.source == library::Source::payload;
        if (!one_file || removed->count(title.id) == 0)
            continue;
        if (!title.remote.empty() || (files.has(title.path) && going.count(title.path) == 0))
            removed->erase(title.id);
    }
}

library::Emulator emulator_left(const library::Library &library,
                                const std::unordered_set<std::string> &removed)
{
    library::Emulator emulator = library.emulator;
    if (removed.empty())
        return emulator;
    std::unordered_map<std::string, int> left;
    std::unordered_set<std::string> fewer; // the systems a game went from
    for (const library::Title &title : library.titles)
    {
        if (!title.is_rom())
            continue;
        const std::string system = library::shelf_system(title.system);
        if (removed.count(title.id) == 0)
        {
            ++left[system];
            continue;
        }
        fewer.insert(system);
        for (library::EmulatorApp &app : emulator.apps)
            app.games -= app.title_id == title.launcher && app.games > 0 ? 1 : 0;
    }
    for (library::System &system : emulator.systems)
    {
        if (fewer.count(system.name) != 0)
            system.games = left[system.name];
    }
    std::erase_if(emulator.systems, [&](const library::System &system)
                  { return fewer.count(system.name) != 0 && system.games == 0; });
    return emulator;
}

} // namespace hui::orion
