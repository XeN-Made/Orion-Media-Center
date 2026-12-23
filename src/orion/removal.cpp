// ORION Media Center - Removing titles: the question, the hold on Delete, the helper's request.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/removal.hpp"

#include "core/i18n.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>

namespace hui::orion
{
namespace
{

// The order the library lists names in: by their letters, capitals aside.
// Two that differ in capitals alone still have one order.
bool name_before(const std::string &a, const std::string &b)
{
    const auto lower_before = [](char x, char y)
    {
        return std::tolower(static_cast<unsigned char>(x)) <
               std::tolower(static_cast<unsigned char>(y));
    };
    if (std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end(), lower_before))
        return true;
    if (std::lexicographical_compare(b.begin(), b.end(), a.begin(), a.end(), lower_before))
        return false;
    return a < b;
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

} // namespace

void style_questions(ui::DialogStyle *style)
{
    style->body_lines = kQuestionLines;
    style->buttons = ui::DialogButtons::fit;
}

ui::DialogContent removal_question(Removal kind, const library::Title &title,
                                   const std::vector<std::string> &companions)
{
    ui::DialogContent content;
    if (kind == Removal::home)
    {
        content.icon = ui::StatusKind::warning;
        content.title = i18n::trf("Remove {0} from the home screen?", {title.name});
        content.body = i18n::trf(
            "Its files stay where they are:\n{0}\nORION moves it to the Hidden tab.", {title.path});
        content.buttons = {{i18n::tr("Cancel")},
                           {i18n::tr("Remove"), ui::ButtonKind::primary, false}};
    }
    else
    {
        content.icon = ui::StatusKind::danger;
        content.title = i18n::trf("Delete {0}?", {title.name});
        // A disc kept as a sheet and its tracks goes whole (the sheet alone
        // is a few hundred bytes): the tracks are named with it, so the
        // player sees all that is erased. They come last in the dialog,
        // after the warning: it shows kQuestionLines lines, and what does
        // not fit is cut at the end, which must be the list's.
        const bool file = kind == Removal::file;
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
            : file && tracks > 0
                ? i18n::trf("Its game files are erased for good.\nThis cannot be undone.\n{0}",
                            {files})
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

ui::DialogContent removal_question(std::vector<std::string> names, int kept)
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
    if (kept > 0)
        content.body += "\n" + i18n::plural(kept,
                                            "{0} ticked title is not deleted here: it has "
                                            "Remove… in its own menu.",
                                            "{0} ticked titles are not deleted here: they "
                                            "have Remove… in their own menus.");
    // One paragraph, so three lines hold some ten names where a line each
    // held three, and by name, since ticks have no order. The bytes are
    // those three lines in the usual face: past them a list says less than
    // it costs to read, and a whole library ticked must not become a text
    // of its length. The first is named whatever its length.
    constexpr std::size_t kListed = 150;
    std::sort(names.begin(), names.end(), name_before);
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
    if (!listed.empty())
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

std::string removal_note(int erased, int uninstalls, int failed)
{
    std::string note = i18n::plural(erased, "{0} file deleted", "{0} files deleted");
    if (uninstalls > 0)
        note +=
            "   ·   " + i18n::plural(uninstalls, "{0} app to uninstall", "{0} apps to uninstall");
    if (failed > 0)
        note += "   ·   " +
                i18n::plural(failed, "{0} could not be deleted", "{0} could not be deleted");
    return note;
}

} // namespace hui::orion
