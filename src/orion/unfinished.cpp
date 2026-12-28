// ORION Media Center - What ends when ORION closes: asked about before, told of at the next start.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/unfinished.hpp"

#include "core/i18n.hpp"
#include "core/save_file.hpp"
#include "orion/reasons.hpp"
#include "orion/removal.hpp"
#include "orion/romm.hpp"

#include <algorithm>
#include <cstdio>
#include <string_view>

#include <unistd.h>

namespace hui::orion
{

using i18n::tr;
using i18n::trf;

namespace
{

// Why each of them was not done, as reason() knows it.
constexpr const char *kClosed = "ORION was closed before it was done";

// How the record calls each of them.
struct Name
{
    std::string_view word;
    OpenJob::Kind kind;
    Fetch from;
};
constexpr Name kNames[] = {
    {"install", OpenJob::Kind::install, Fetch::romm_game},
    {"romm", OpenJob::Kind::fetch, Fetch::romm_game},
    {"drive", OpenJob::Kind::fetch, Fetch::drive_game},
    {"uninstall", OpenJob::Kind::uninstall, Fetch::romm_game},
    {"delete", OpenJob::Kind::erase, Fetch::romm_game},
};

int remove_parts(const std::string &folder, int depth)
{
    int removed = 0;
    for (const save::DirectoryEntry &entry : save::list_directory(folder))
    {
        const std::string path = folder + "/" + entry.name;
        if (entry.directory)
        {
            const int inside = depth > 0 ? remove_parts(path, depth - 1) : 0;
            // Made for them, and empty again (refused where it is not).
            if (inside > 0)
                ::rmdir(path.c_str());
            removed += inside;
        }
        else if (entry.name.ends_with(".part") && std::remove(path.c_str()) == 0)
            ++removed;
    }
    return removed;
}

} // namespace

std::vector<OpenJob> open_jobs(const ActivityNow &now)
{
    std::vector<OpenJob> open;
    const auto add = [&open](OpenJob::Kind kind, const std::string &name,
                             Fetch from = Fetch::romm_game) { open.push_back({kind, from, name}); };
    if (now.installing)
        add(OpenJob::Kind::install, now.install_name);
    if (now.sending && !now.package_read)
        add(OpenJob::Kind::install, now.package_name);
    if (now.fetching && (now.fetch == Fetch::romm_game || now.fetch == Fetch::drive_game))
        add(OpenJob::Kind::fetch, now.fetch_name, now.fetch);
    for (const std::string &name : now.deleting)
        add(OpenJob::Kind::erase, name);
    for (const std::string &name : now.packages_waiting)
        add(OpenJob::Kind::install, name);
    for (const std::string &name : now.romm_waiting)
        add(OpenJob::Kind::fetch, name);
    for (const std::string &name : now.apps_waiting)
        add(OpenJob::Kind::uninstall, name);
    return open;
}

ui::DialogContent closing_question(const std::vector<OpenJob> &open, const std::string &anyway)
{
    const OpenJob &first = open.front();
    ui::DialogContent content;
    content.icon = ui::StatusKind::warning;
    content.title =
        first.kind == OpenJob::Kind::fetch       ? trf("Still downloading {0}", {first.name})
        : first.kind == OpenJob::Kind::uninstall ? trf("Still uninstalling {0}", {first.name})
        : first.kind == OpenJob::Kind::erase     ? trf("Still deleting {0}", {first.name})
                                                 : trf("Still installing {0}", {first.name});
    content.title_name = first.name;
    content.body =
        first.kind == OpenJob::Kind::erase
            ? tr("It stops when ORION closes, and what is left of the game stays on its drive "
                 "until it is deleted again.")
            : tr("It stops when ORION closes, and has to be started again from the beginning.");
    if (open.size() > 1)
        content.body += "\n" + i18n::plural(static_cast<long long>(open.size() - 1),
                                            "{0} more waits its turn and goes with it.",
                                            "{0} more wait their turn and go with it.");
    // Not "Cancel": beside "Still installing" that reads as the installation's.
    content.buttons = {{tr("Keep ORION open")}, {anyway, ui::ButtonKind::primary, false}};
    content.default_button = 0;
    return content;
}

std::string open_jobs_text(const std::vector<OpenJob> &open)
{
    std::string text;
    for (const OpenJob &job : open)
    {
        for (const Name &name : kNames)
        {
            if (name.kind != job.kind ||
                (job.kind == OpenJob::Kind::fetch && name.from != job.from))
                continue;
            text += std::string(name.word) + "\t" + one_line(job.name) + "\n";
            break;
        }
    }
    return text;
}

std::vector<OpenJob> read_open_jobs(const std::string &text)
{
    std::vector<OpenJob> open;
    for (std::size_t at = 0; at < text.size();)
    {
        const std::size_t end = std::min(text.find('\n', at), text.size());
        const std::string_view line = std::string_view(text).substr(at, end - at);
        at = end + 1;
        const std::size_t tab = line.find('\t');
        if (tab == std::string_view::npos || tab + 1 == line.size())
            continue;
        for (const Name &name : kNames)
        {
            if (name.word == line.substr(0, tab))
                open.push_back({name.kind, name.from, std::string(line.substr(tab + 1))});
        }
    }
    return open;
}

std::string cut_short_text(const OpenJob &job)
{
    if (job.kind == OpenJob::Kind::fetch)
        return fetched_text(job.from, job.name, kClosed);
    if (job.kind == OpenJob::Kind::erase)
        return trf("Could not delete {0} ({1})", {job.name, reason(kClosed)});
    return job.kind == OpenJob::Kind::uninstall
               ? trf("Could not remove {0}: {1}", {job.name, reason(kClosed)})
               : trf("Could not install {0}: {1}", {job.name, reason(kClosed)});
}

std::string cut_short_note(const std::vector<OpenJob> &jobs)
{
    return jobs.size() == 1
               ? cut_short_text(jobs.front())
               : trf("ORION was closed with {0} jobs unfinished: Activity (L3) shows them",
                     {std::to_string(jobs.size())});
}

int remove_cut_off_downloads(const std::string &state_dir)
{
    // By system, and by drive and system; a game's files in folders of their
    // own below that.
    return remove_parts(romm_folder(state_dir) + "/games", 8) +
           remove_parts(state_dir + "/shares", 8) + remove_parts(state_dir + "/update", 0);
}

} // namespace hui::orion
