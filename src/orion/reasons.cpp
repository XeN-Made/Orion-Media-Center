// ORION Media Center - Why something failed, in the language in use.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/reasons.hpp"

#include "core/smb_errors.hpp"
#include "orion/shares.hpp"

#include <array>

namespace hui::orion
{
namespace
{

using i18n::marked;

// One whose words another's fit into ("cannot make {0}") comes after it.
constexpr const char *kReasons[] = {
    // The web, a server at home, a network drive.
    marked("no network"),
    marked("no answer"),
    marked("the connection broke off"),
    marked("the server did not answer"),
    marked("Could not connect to server"), // curl's, as the five below are
    marked("Timeout was reached"),
    marked("Failure when receiving data from the peer"),
    marked("Server returned nothing (no headers, no data)"),
    marked("Transferred a partial file"),
    marked("the file on the server is empty"),
    marked("SSL peer certificate or SSH remote key was not OK"),
    marked("cannot find {0}"),
    marked("could not find {0} on the network: use its IP address instead, like 192.168.1.20 "
           "(on Windows: Settings, Network, your connection, IPv4 address)"),
    marked("plain http is only for servers on the local network"),
    marked("not a web address"),
    marked("too many redirects"),
    marked("too large"),
    marked("that network drive is no longer set up"),
    marked("could not start SMB"),
    marked("ShadowMountPlus did not answer (is it running?)"),
    marked("ShadowMountPlus said no"),
    marked("the delete did not finish"),
    marked("the delete is taking too long; ShadowMountPlus is still on it"),
    // Files.
    marked("could not write the file (disk full?)"),
    marked("could not write {0} (disk full?)"),
    marked("could not write {0}"),
    marked("cannot write {0} (errno {1})"),
    marked("could not finish the file"),
    marked("could not finish {0}"),
    marked("cannot rename the download (errno {0})"),
    marked("cannot make the folder of {0}"),
    marked("cannot make the folder for {0}"),
    marked("could not make the folders for {0}"),
    marked("cannot make {0}"),
    marked("could not make {0} (errno {1})"),
    marked("cannot read {0} (errno {1})"),
    marked("the drive does not take every file name"),
    marked("the drive is not plugged in"),
    marked("nothing to copy"),
    marked("too many files"),
    marked("stopped"),
    // ORION's own.
    marked("ORION was closed before it was done"),
    marked("another game is still downloading"),
    marked("the package server could not be started"),
    // The system's, for the files' errors a player can do something about.
    marked("No space left on device"),
    marked("Read-only file system"),
    marked("Permission denied"),
    marked("Operation not permitted"),
    marked("No such file or directory"),
    marked("Input/output error"),
    marked("Device not configured"),
    // Archives.
    marked("the archive is damaged"),
    marked("the archive could not be read"),
    marked("a volume is missing"),
    marked("ends early"), // a volume that is not whole
    marked("its headers are encrypted"),
    marked("{0} is encrypted"),
    // Updates.
    marked("the download failed"),
    marked("the download does not match SHA256SUMS"),
    marked("SHA256SUMS could not be read"),
    marked("SHA256SUMS does not list {0}"),
    marked("the release has no ZIP or no SHA256SUMS"),
    marked("the update holds no {0} folder"),
    marked("the update holds an unsafe path"),
    marked("not a ZIP archive"),
    marked("the update has no file list"),
    marked("no folder for the old files (errno {0})"),
    marked("could not replace {0} (errno {1})"),
    marked("GitHub's answer has no release in it"),
    // RomM, SteamGridDB and shared themes.
    marked("no RomM address"),
    marked("no pairing code"),
    marked("the server did not give a token"),
    marked("the server's answer is not a list of systems"),
    marked("the answer is not a list of games"),
    marked("not a list"),
    marked("no name to search for"),
    marked("SteamGridDB's answer is not a search"),
    marked("SteamGridDB's answer has no covers"),
    marked("not a picture"),
    marked("a key is one line"),
    marked("made for a newer ORION (version {0})"),
    marked("a theme of yours is already called “{0}”"),
    marked("ORION keeps at most 128 themes"),
};

// What the PC or the NAS of a network drive answers, by the name the answer
// has in SMB: "Query directory failed with (0xc0000022) STATUS_ACCESS_DENIED."
// tells a player nothing. (A sign-in that is refused: share_hint().)
struct Status
{
    std::string_view name;
    const char *words;
};
constexpr const char *kBrokeOff = "the connection broke off";
constexpr Status kStatuses[] = {
    {"STATUS_ACCESS_DENIED", "Permission denied"},
    {"STATUS_SHARING_VIOLATION", marked("another program has it open")},
    {"STATUS_OBJECT_NAME_NOT_FOUND", "No such file or directory"},
    {"STATUS_OBJECT_PATH_NOT_FOUND", "No such file or directory"},
    {"STATUS_NO_SUCH_FILE", "No such file or directory"},
    {"STATUS_IO_TIMEOUT", "the server did not answer"},
    {"Timeout expired and no connection", "the server did not answer"}, // it is off
    {"STATUS_CONNECTION_DISCONNECTED", kBrokeOff},
    {"STATUS_CONNECTION_RESET", kBrokeOff},
    {"STATUS_CONNECTION_ABORTED", kBrokeOff},
    {"STATUS_NETWORK_NAME_DELETED", kBrokeOff}, // it no longer shares the folder
    {"STATUS_USER_SESSION_DELETED", kBrokeOff}, // it was started again
};

constexpr std::string_view kThen = ": "; // before the reason for the reason

using Filling = std::array<std::string_view, 2>;

// Whether text is shape with its {0} and {1} filled in, and with what: a path,
// a name, a number. That has no ": " in it, which starts another reason.
bool has_shape(std::string_view text, std::string_view shape, Filling *filling)
{
    std::size_t hole = shape.find('{');
    if (hole == std::string_view::npos)
        return text == shape;
    if (text.substr(0, hole) != shape.substr(0, hole))
        return false;
    text.remove_prefix(hole);
    for (std::string_view &with : *filling)
    {
        shape.remove_prefix(hole + 3); // past the {0}
        hole = shape.find('{');
        // The words after it: the last ones end the text.
        const bool last = hole == std::string_view::npos;
        const std::string_view words = shape.substr(0, hole);
        const std::size_t end = !last                   ? text.find(words)
                                : text.ends_with(words) ? text.size() - words.size()
                                                        : std::string_view::npos;
        if (end == 0 || end == std::string_view::npos)
            return false;
        with = text.substr(0, end);
        if (with.find(kThen) != std::string_view::npos)
            return false;
        if (last)
            return true;
        text.remove_prefix(end + words.size());
    }
    return false; // no reason has more than two
}

} // namespace

std::string reason(std::string_view english)
{
    return reason_in(i18n::current(), english);
}

std::string reason_in(const i18n::Language *language, std::string_view english)
{
    for (const char *shape : kReasons)
    {
        Filling filling;
        if (has_shape(english, shape, &filling))
            return i18n::fill(i18n::tr_in(language, shape), {filling[0], filling[1]});
    }
    if (smb_broke_off(english))
        return i18n::tr_in(language, kBrokeOff);
    if (smb_not_reached(english))
        return i18n::tr_in(language, "Could not connect to server");
    // "the download failed: Timeout was reached", "Game Boy: too large".
    if (const std::size_t colon = english.find(kThen); colon != std::string_view::npos)
        return reason_in(language, english.substr(0, colon)) + std::string(kThen) +
               reason_in(language, english.substr(colon + kThen.size()));
    for (const Status &status : kStatuses)
    {
        if (english.find(status.name) != std::string_view::npos)
            return i18n::tr_in(language, status.words);
    }
    if (const char *hint = share_hint(english); *hint != '\0')
        return i18n::tr_in(language, hint);
    return std::string(english);
}

std::string share_reason_in(const i18n::Language *language, std::string_view english)
{
    const std::string why = reason_in(language, english);
    const char *hint = share_hint(english);
    const std::string more = *hint == '\0' ? std::string() : i18n::tr_in(language, hint);
    return more.empty() || why == more ? why : why + ". " + more;
}

} // namespace hui::orion
