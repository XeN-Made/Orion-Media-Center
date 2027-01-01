// ORION Media Center - The key page: ORION's SteamGridDB key typed on a phone or PC.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/key_page.hpp"

#include "core/own_address.hpp"
#include "core/save_file.hpp"
#include "core/zip.hpp"
#include "orion/reasons.hpp"
#include "orion/romm.hpp"
#include "orion/shares.hpp"
#include "orion/steamgriddb.hpp"

#include <algorithm>
#include <arpa/inet.h>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#include <vector>

namespace hui::orion
{

namespace
{

using i18n::marked;

constexpr std::size_t kMaxRequest = 16u << 10;
constexpr std::size_t kMaxClients = 8;
constexpr std::int64_t kQuietMs = 30000; // a connection that long without a request is dropped

// The logs a bug report wants, from <state_dir>. A list, not a pattern:
// keys.txt and the RomM lists (a whole library) never go out.
constexpr const char *kLogFiles[] = {
    "boot.txt",           "scan.txt",
    "launch.txt",         "launch-helper.txt",
    "launcher.txt",       "autostart.txt",
    "resume.txt",         "art.txt",
    "art-trace.txt",      "title-music.txt",
    "registered.txt",     "drives.txt",
    "drives-space.txt",   "system-playtime.txt",
    "retroarch-args.txt", "opened-up.txt",
    "ftp-port.txt",       "title.txt",
    "shares.txt",         "new-title-id.txt",
    "library.json",       "theme.json",
    "boot-before.txt",    "crash.txt",
};
constexpr std::size_t kMaxLogBytes = 512u << 10; // the newest part of a long log

std::string response(std::string_view status, std::string_view body)
{
    return "HTTP/1.1 " + std::string(status) +
           "\r\nContent-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\n"
           "Connection: close\r\nContent-Length: " +
           std::to_string(body.size()) + "\r\n\r\n" + std::string(body);
}

// What the page says, in the language ORION is in: given to it, not asked
// for, because the page is answered on a thread of its own.
struct Words
{
    const i18n::Language *language = nullptr;

    std::string operator()(std::string_view english) const
    {
        return i18n::tr_in(language, english);
    }
    std::string operator()(std::string_view english,
                           std::initializer_list<std::string_view> args) const
    {
        return i18n::fill(i18n::tr_in(language, english), args);
    }
};

// What the page shows of ORION's settings: never a key itself.
struct Shown
{
    bool grid_key = false;
    std::string romm; // the RomM address, or empty
    bool paired = false;
    std::vector<std::string> shares; // the network drives' addresses
};

Shown shown(const std::string &state_dir)
{
    Shown out;
    out.grid_key = !read_service_key(state_dir, kSteamGridDb).empty();
    out.romm = romm_base(read_service_key(state_dir, kRommUrl));
    out.paired = !read_service_key(state_dir, kRommToken).empty();
    for (const Share &share : load_shares(state_dir))
        out.shares.push_back(share_address(share));
    return out;
}

// A file to save, not a page to show.
std::string download(std::string_view type, std::string_view name, std::string_view body)
{
    return "HTTP/1.1 200 OK\r\nContent-Type: " + std::string(type) +
           "\r\nContent-Disposition: attachment; filename=\"" + std::string(name) +
           "\"\r\nCache-Control: no-store\r\nConnection: close\r\nContent-Length: " +
           std::to_string(body.size()) + "\r\n\r\n" + std::string(body);
}

std::string escaped(std::string_view text)
{
    std::string out;
    for (const char c : text)
    {
        if (c == '<')
            out += "&lt;";
        else if (c == '>')
            out += "&gt;";
        else if (c == '&')
            out += "&amp;";
        else if (c == '"')
            out += "&quot;";
        else
            out += c;
    }
    return out;
}

// The page: a tab for each thing it sets, the one asked for open. A QR
// code names its tab after a "#" (".../#smb"); a form's answer opens the
// form's own. Without scripts every tab shows, one under another.
// `note` says what just happened (empty: nothing yet).
std::string page(const Shown &now, const Words &say, std::string_view note, bool good,
                 std::string_view tab = "art")
{
    // A language file's words go in as text, whatever signs they hold.
    const auto text = [&say](std::string_view english) { return escaped(say(english)); };
    // A field of a form, under what it asks for: as a hint in the field that
    // was cut on a phone, right where its example is.
    const auto field = [&text](std::string_view asks, std::string_view name, std::string_view kind)
    {
        return "<label>" + text(asks) + "<input name=\"" + std::string(name) +
               "\" autocomplete=\"off\" " + std::string(kind) + "></label>";
    };
    constexpr std::string_view kAsTyped = "autocapitalize=\"off\" spellcheck=\"false\"";
    std::string html =
        "<!doctype html><html lang=\"" +
        escaped(say.language != nullptr ? std::string_view(say.language->code) : "en") +
        "\"><head><meta charset=\"utf-8\">"
        "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
        "<title>ORION</title><style>"
        "body{font-family:system-ui,sans-serif;background:#0b1020;color:#e8ecf6;margin:0;"
        "display:flex;min-height:100vh;align-items:flex-start;justify-content:center}"
        "main{width:min(30rem,calc(100% - 2rem));padding:2rem 0}"
        "h1{font-size:1.4rem;margin:0 0 .8rem}h2{font-size:1.15rem;margin:0 0 .4rem}"
        "p,label{color:#aab3c8;line-height:1.45}label{display:block;margin-top:.8rem}"
        "input{width:100%;box-sizing:border-box;margin-top:.3rem;padding:.8rem;"
        "border-radius:.6rem;border:1px solid #2c3550;background:#141b31;color:#fff;"
        "font-size:1rem}button{margin-top:.8rem;padding:.75rem 1.4rem;border:0;"
        "border-radius:.6rem;background:#5b7cfa;color:#fff;font-size:1rem}"
        "nav{display:flex;flex-wrap:wrap;gap:.4rem;margin:0 0 1.2rem}"
        "nav a{padding:.5rem .9rem;border-radius:999px;background:#141b31;color:#aab3c8;"
        "text-decoration:none}nav a.on{background:#5b7cfa;color:#fff}"
        "section{display:none}section.on{display:block}"
        ".note{padding:.7rem .9rem;border-radius:.6rem;margin:.8rem 0}"
        ".good{background:#14351f;color:#a6f0bd}.bad{background:#3a1820;color:#f6b0bd}"
        "</style><noscript><style>section{display:block;margin-bottom:2rem}nav{display:none}"
        "</style></noscript></head><body data-tab=\"" +
        std::string(tab) + "\"><main><h1>ORION Media Center</h1><nav><a href=\"#art\">" +
        text(marked("Box art")) + "</a><a href=\"#romm\">RomM</a><a href=\"#smb\">" +
        text(marked("Network drive")) + "</a><a href=\"#logs\">" + text(marked("Logs")) +
        "</a></nav>";
    if (!note.empty())
        html += std::string("<div class=\"note ") + (good ? "good" : "bad") + "\">" +
                escaped(note) + "</div>";
    html += "<section id=\"art\"><h2>" + text(marked("SteamGridDB key")) + "</h2><p>" +
            text(marked("Free at steamgriddb.com: your profile, Preferences, API. ORION uses it "
                        "for covers no other source has, and for Find other art.")) +
            "</p><p>" +
            text(now.grid_key ? marked("Now: a key is set.") : marked("Now: no key yet.")) +
            "</p><form method=\"post\" action=\"/key\">" +
            field(marked("Paste the key here; empty removes it"), "steamgriddb", kAsTyped) +
            "<button>" + text(marked("Save")) + "</button></form></section>";
    const std::string romm = now.romm.empty() ? say(marked("Now: no server."))
                             : now.paired     ? say(marked("Now: {0}, paired."), {now.romm})
                                          : say(marked("Now: {0}, not paired yet."), {now.romm});
    html += "<section id=\"romm\"><h2>RomM</h2><p>" +
            text(marked("Your RomM server, and the code RomM shows to pair a device (your profile, "
                        "Client tokens, a new token, Pair). Its games then show on their systems' "
                        "tabs.")) +
            "</p><p>" + escaped(romm) + "</p><form method=\"post\" action=\"/romm\">" +
            field(marked("Address with the port, like 192.168.1.20:8080 (empty keeps it)"),
                  "romm_url", kAsTyped) +
            field(marked("Pairing code"), "romm_code",
                  "autocapitalize=\"characters\" spellcheck=\"false\"") +
            "<button>" + text(marked("Save and pair")) + "</button></form></section>";
    std::string drives;
    for (const std::string &address : now.shares)
        drives += (drives.empty() ? "" : ", ") + address;
    html +=
        "<section id=\"smb\"><h2>" + text(marked("Network drive")) + "</h2><p>" +
        text(marked("A shared folder on a Windows PC or a NAS (SMB) with your games in folders "
                    "named for their systems (gba, snes, psx...). ORION lists them and copies "
                    "one to the console the first time you play it, and installs PS5 games "
                    "from it (Settings, Network drives).")) +
        "</p><p>" +
        escaped(drives.empty() ? say(marked("Now: none.")) : say(marked("Now: {0}."), {drives})) +
        "</p><form method=\"post\" action=\"/smb\">" +
        field(marked("The share's address, like \\\\192.168.1.20\\games or "
                     "smb://192.168.1.20/games"),
              "smb_address", kAsTyped) +
        field(marked("User (empty: guest)"), "smb_user", kAsTyped) +
        field(marked("Password"), "smb_password", "type=\"password\"") + "<button>" +
        text(marked("Check and add it")) + "</button></form><p>" +
        text(marked("A Windows PC: its IP address works best (Settings, Network, your "
                    "connection). Its user must have a password: Windows lets no one in over "
                    "the network without one. A Microsoft account signs in with its email "
                    "address and its password.")) +
        "</p></section><section id=\"logs\"><h2>" + text(marked("Logs")) + "</h2><p>" +
        text(marked("Something not working? Download ORION's logs and attach the file to your "
                    "report on GitHub. They hold no keys or tokens; they do show your "
                    "console's and your servers' local addresses.")) +
        "</p><p><a style=\"color:#9db4ff\" href=\"/logs\">" +
        text(marked("Download ORION's logs")) +
        "</a></p></section>"
        "<script>function show(){var t=location.hash.slice(1)||document.body.dataset.tab;"
        "if(!document.getElementById(t))t='art';"
        "document.querySelectorAll('section').forEach(function(s){s.className=s.id==t?'on':''});"
        "document.querySelectorAll('nav a').forEach(function(a){"
        "a.className=a.getAttribute('href')=='#'+t?'on':''})}"
        "addEventListener('hashchange',show);show()</script>"
        "</main></body></html>";
    return html;
}

// Said where there is no page to show.
std::string line_alone(std::string_view text)
{
    return "<!doctype html><meta charset=\"utf-8\"><meta name=\"viewport\" "
           "content=\"width=device-width,initial-scale=1\"><p>" +
           escaped(text) + "</p>";
}

int hex_digit(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

// A header's value in a request's head (names are matched whatever their
// case), trimmed; empty when it is not there.
std::string header_value(std::string_view request, std::string_view name)
{
    const std::size_t head_end = request.find("\r\n\r\n");
    const std::string_view head = request.substr(0, head_end);
    std::size_t at = head.find("\r\n");
    while (at != std::string_view::npos)
    {
        at += 2;
        const std::size_t end = head.find("\r\n", at);
        const std::string_view line =
            head.substr(at, end == std::string_view::npos ? std::string_view::npos : end - at);
        const std::size_t colon = line.find(':');
        if (colon == name.size() &&
            std::equal(name.begin(), name.end(), line.begin(),
                       [](char a, char b)
                       {
                           return std::tolower(static_cast<unsigned char>(a)) ==
                                  std::tolower(static_cast<unsigned char>(b));
                       }))
        {
            std::string_view value = line.substr(colon + 1);
            while (!value.empty() && (value.front() == ' ' || value.front() == '\t'))
                value.remove_prefix(1);
            while (!value.empty() && (value.back() == ' ' || value.back() == '\t'))
                value.remove_suffix(1);
            return std::string(value);
        }
        at = end;
    }
    return {};
}

} // namespace

bool form_from_this_page(std::string_view request)
{
    const std::string origin = header_value(request, "origin");
    // No Origin: not a browser's form from another site (those always say).
    if (origin.empty())
        return true;
    constexpr std::string_view kScheme = "http://";
    if (origin.rfind(kScheme, 0) != 0)
        return false;
    const std::string_view from = std::string_view(origin).substr(kScheme.size());
    // The page is reached by the console's address, in numbers: a name is
    // another site's (or one made to point here).
    const bool numbers =
        !from.empty() && std::all_of(from.begin(), from.end(), [](char c)
                                     { return (c >= '0' && c <= '9') || c == '.' || c == ':'; });
    return numbers && from == header_value(request, "host");
}

std::string logs_zip(const std::string &state_dir, const std::string &app_dir)
{
    std::vector<std::pair<std::string, std::string>> files;
    const auto add = [&files](const std::string &path, const char *name)
    {
        std::string text;
        if (!save::read_file(path, &text, 64u << 20))
            return;
        if (text.size() > kMaxLogBytes)
            text = "(the first " + std::to_string(text.size() - kMaxLogBytes) +
                   " bytes are left out)\n" + text.substr(text.size() - kMaxLogBytes);
        files.emplace_back(std::string("orion-logs/") + name, std::move(text));
    };
    for (const char *name : kLogFiles)
        add(state_dir + "/" + name, name);
    add(app_dir + "/launch-helper.txt", "launch-helper-own-folder.txt");
    add(app_dir + "/sce_sys/param.json", "param.json");
    return zip_files(files);
}

bool request_complete(std::string_view request)
{
    const std::size_t head_end = request.find("\r\n\r\n");
    if (head_end == std::string_view::npos)
        return false;
    std::string head(request.substr(0, head_end));
    for (char &c : head)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    const std::size_t at = head.find("content-length:");
    const std::size_t body =
        at == std::string::npos ? 0 : std::strtoul(head.c_str() + at + 15, nullptr, 10);
    return request.size() >= head_end + 4 + std::min(body, kMaxRequest);
}

bool form_value(std::string_view body, std::string_view name, std::string *value)
{
    std::size_t start = 0;
    while (start <= body.size())
    {
        std::size_t end = body.find('&', start);
        if (end == std::string_view::npos)
            end = body.size();
        const std::string_view pair = body.substr(start, end - start);
        start = end + 1;
        const std::size_t equals = pair.find('=');
        if (pair.substr(0, equals) != name)
            continue;
        value->clear();
        const std::string_view raw =
            equals == std::string_view::npos ? std::string_view() : pair.substr(equals + 1);
        for (std::size_t i = 0; i < raw.size(); ++i)
        {
            if (raw[i] == '+')
                *value += ' ';
            else if (raw[i] == '%' && i + 2 < raw.size() && hex_digit(raw[i + 1]) >= 0 &&
                     hex_digit(raw[i + 2]) >= 0)
            {
                *value += static_cast<char>(hex_digit(raw[i + 1]) * 16 + hex_digit(raw[i + 2]));
                i += 2;
            }
            else
                *value += raw[i];
        }
        return true;
    }
    return false;
}

std::string answer_key_request(std::string_view request, const std::string &state_dir, bool *saved,
                               bool *shares, const SmbLister *check, const i18n::Language *language)
{
    const Words say{language};
    // The page as things stand now, with a line on what became of a form.
    const auto shows =
        [&](std::string_view status, std::string_view tab, bool good, const std::string &note = {})
    { return response(status, page(shown(state_dir), say, note, good, tab)); };
    *saved = false;
    if (shares != nullptr)
        *shares = false;
    // Nothing asked (a connection the browser opened and closed): nothing said.
    if (request.empty())
        return {};
    const std::size_t line_end = request.find("\r\n");
    const std::string_view line = request.substr(0, line_end);
    if (line.rfind("GET /logs ", 0) == 0)
        return download("application/zip", "orion-logs.zip", logs_zip(state_dir));
    if (line.rfind("GET ", 0) == 0)
    {
        if (line.rfind("GET / ", 0) == 0 || line.rfind("GET /key ", 0) == 0)
            return shows("200 OK", "art", true);
        if (line.rfind("GET /romm ", 0) == 0)
            return shows("200 OK", "romm", true);
        if (line.rfind("GET /smb ", 0) == 0)
            return shows("200 OK", "smb", true);
        return response("404 Not Found",
                        line_alone(say(marked("Not here: try the address alone."))));
    }
    const bool grid = line.rfind("POST /key ", 0) == 0;
    const bool romm = line.rfind("POST /romm ", 0) == 0;
    const bool smb = line.rfind("POST /smb ", 0) == 0;
    if (!grid && !romm && !smb)
        return response("405 Method Not Allowed",
                        line_alone(say(marked("Only the form is taken."))));
    // A form another website sent here (a page open in the same browser can
    // post to any address on the home network) changes nothing.
    if (!form_from_this_page(request))
        return response("403 Forbidden",
                        line_alone(say(marked("Only this page's own forms are taken."))));
    const std::size_t head_end = request.find("\r\n\r\n");
    const std::string_view body =
        head_end == std::string_view::npos ? std::string_view() : request.substr(head_end + 4);
    if (smb)
    {
        std::string address;
        std::string user;
        std::string password;
        form_value(body, "smb_address", &address);
        form_value(body, "smb_user", &user);
        form_value(body, "smb_password", &password);
        Share share;
        if (!parse_share_address(address, &share))
            return shows("200 OK", "smb", false,
                         say(marked("That is not a share's address: \\\\server\\share, or "
                                    "smb://server/share")));
        set_share_user(&share, user);
        // Tried before it is kept: signed in and its folder opened.
        if (check != nullptr && *check)
        {
            const sys::SmbLogin login = share_login_with(share, password);
            std::vector<sys::SmbEntry> entries;
            std::string error;
            const bool opened = (*check)(login, share.folder, 0, 1, &entries, &error);
            log_share(state_dir, "key page: " + share_address(share) + " as " +
                                     (share.user.empty() ? std::string("guest") : share.user) +
                                     (opened ? ": opened" : ": " + error));
            if (!opened)
            {
                const bool sentence = *share_hint(error) != '\0';
                return shows("200 OK", "smb", false,
                             say(marked("Could not open {0}: {1}"),
                                 {share_address(share),
                                  share_reason_in(language, error) +
                                      (sentence ? i18n::full_stop_in(language) : "")}));
            }
        }
        std::vector<Share> all = load_shares(state_dir);
        const std::string id = add_share(all, share).id;
        if (!save_shares(state_dir, all))
            return shows("200 OK", "smb", false, say(marked("Could not save the network drive")));
        write_service_key(state_dir, share_password_key(id), password);
        if (shares != nullptr)
            *shares = true;
        return shows("200 OK", "smb", true,
                     say(marked("It opened, and it is added. ORION is looking for its games now: "
                                "watch the console.")));
    }
    if (romm)
    {
        std::string address;
        std::string code;
        const bool has_address = form_value(body, "romm_url", &address) && !address.empty();
        const bool has_code = form_value(body, "romm_code", &code) && !code.empty();
        if (!has_address && !has_code)
            return shows("400 Bad Request", "romm", false, say(marked("Nothing was sent.")));
        if (has_address)
        {
            const std::string base = romm_base(address);
            if (base.empty())
                return shows("200 OK", "romm", false,
                             say(marked("That is not an address RomM can be reached at.")));
            // Another server: the old one's token means nothing there.
            if (base != romm_base(read_service_key(state_dir, kRommUrl)))
                write_service_key(state_dir, kRommToken, "");
            const std::string failed = write_service_key(state_dir, kRommUrl, base);
            if (!failed.empty())
                return shows("200 OK", "romm", false,
                             say(marked("Could not save it: {0}"), {reason_in(language, failed)}));
        }
        // The code is exchanged by ORION itself (it has the network calls):
        // it waits here for it, once.
        if (has_code)
            write_service_key(state_dir, kRommPairCode, code);
        *saved = true;
        return shows("200 OK", "romm", true,
                     say(has_code ? marked("Saved. ORION is pairing now: watch the console.")
                                  : marked("Saved.")));
    }
    std::string key;
    if (!form_value(body, "steamgriddb", &key))
        return shows("400 Bad Request", "art", false, say(marked("Nothing was sent.")));
    const std::string failed = write_service_key(state_dir, kSteamGridDb, key);
    if (!failed.empty())
        return shows("200 OK", "art", false,
                     say(marked("Could not save the key: {0}"), {reason_in(language, failed)}));
    *saved = true;
    return shows("200 OK", "art", true,
                 say(shown(state_dir).grid_key ? marked("Saved. ORION uses it from now on.")
                                               : marked("The key is removed.")));
}

std::string local_address()
{
    const int fd = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0)
        return {};
    sockaddr_in outward = {};
    outward.sin_family = AF_INET;
    outward.sin_port = htons(53);
    outward.sin_addr.s_addr = htonl(0x08080808u); // only routed: nothing is sent
    sockaddr_in self = {};
    socklen_t length = sizeof(self);
    std::string text;
    if (::connect(fd, reinterpret_cast<const sockaddr *>(&outward), sizeof(outward)) == 0 &&
        ::getsockname(fd, reinterpret_cast<sockaddr *>(&self), &length) == 0 &&
        self.sin_addr.s_addr != 0)
    {
        char buffer[INET_ADDRSTRLEN] = "";
        if (::inet_ntop(AF_INET, &self.sin_addr, buffer, sizeof(buffer)) != nullptr)
            text = buffer;
    }
    ::close(fd);
    return text;
}

KeyPage::~KeyPage()
{
    stop();
}

bool KeyPage::start(std::string state_dir, int port)
{
    if (running_.load())
        return true;
    const int listener = ::socket(AF_INET, SOCK_STREAM, 0);
    if (listener < 0)
        return false;
    const int on = 1;
    ::setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_port = htons(static_cast<std::uint16_t>(port));
    address.sin_addr.s_addr = net::open_address();
    if (::bind(listener, reinterpret_cast<const sockaddr *>(&address), sizeof(address)) != 0 ||
        ::listen(listener, 4) != 0)
    {
        ::close(listener);
        return false;
    }
    stopping_ = false;
    running_ = true;
    worker_ = std::thread([this, listener, state_dir = std::move(state_dir)]()
                          { serve(listener, state_dir); });
    return true;
}

void KeyPage::stop()
{
    stopping_ = true;
    if (worker_.joinable())
        worker_.join();
    running_ = false;
}

void KeyPage::serve(int listener, std::string state_dir)
{
    // Browsers open a spare connection or two and send nothing on them for
    // a while (to have one ready). Read from every open connection at once,
    // so a quiet one never holds up the request that matters, and close a
    // quiet one without a word: an answer on it would be read as the answer
    // to whatever the browser sends there later.
    struct Client
    {
        int fd = -1;
        std::string request;
        std::int64_t opened = 0; // monotonic ms
    };
    std::vector<Client> clients;
    const auto now_ms = []()
    {
        timespec now = {};
        ::clock_gettime(CLOCK_MONOTONIC, &now);
        return static_cast<std::int64_t>(now.tv_sec) * 1000 + now.tv_nsec / 1000000;
    };
    const auto finish = [&](Client &client)
    {
        bool saved = false;
        bool shares = false;
        const std::string answer = answer_key_request(client.request, state_dir, &saved, &shares,
                                                      check_ ? &check_ : nullptr, language_.load());
        std::size_t sent = 0;
        while (sent < answer.size())
        {
            const ssize_t put = ::send(client.fd, answer.data() + sent, answer.size() - sent,
#ifdef MSG_NOSIGNAL
                                       MSG_NOSIGNAL
#else
                                       0
#endif
            );
            if (put <= 0)
                break;
            sent += static_cast<std::size_t>(put);
        }
        ::close(client.fd);
        client.fd = -1;
        if (saved)
            saved_ = true;
        if (shares)
            shares_ = true;
    };
    while (!stopping_.load())
    {
        fd_set ready;
        FD_ZERO(&ready);
        FD_SET(listener, &ready);
        int top = listener;
        for (const Client &client : clients)
        {
            FD_SET(client.fd, &ready);
            top = std::max(top, client.fd);
        }
        // A short wait, so stop() is never kept waiting.
        timeval wait = {0, 250 * 1000};
        const int count = ::select(top + 1, &ready, nullptr, nullptr, &wait);
        if (count > 0 && FD_ISSET(listener, &ready))
        {
            const int fd = ::accept(listener, nullptr, nullptr);
            if (fd >= 0 && clients.size() >= kMaxClients)
                ::close(fd);
            else if (fd >= 0)
            {
                timeval limit = {5, 0};
                ::setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof(limit));
                clients.push_back({fd, std::string(), now_ms()});
            }
        }
        for (Client &client : clients)
        {
            if (client.fd < 0)
                continue;
            if (count > 0 && FD_ISSET(client.fd, &ready))
            {
                char buffer[2048];
                const ssize_t got = ::recv(client.fd, buffer, sizeof(buffer), 0);
                if (got <= 0)
                {
                    // Closed by the browser: an unfinished request is not
                    // answered either.
                    ::close(client.fd);
                    client.fd = -1;
                    continue;
                }
                client.request.append(buffer, static_cast<std::size_t>(got));
                if (request_complete(client.request) || client.request.size() >= kMaxRequest)
                {
                    finish(client);
                    continue;
                }
            }
            if (now_ms() - client.opened > kQuietMs)
            {
                if (client.request.empty())
                {
                    ::close(client.fd);
                    client.fd = -1;
                }
                else
                    finish(client); // half a request: told so
            }
        }
        std::erase_if(clients, [](const Client &client) { return client.fd < 0; });
    }
    for (const Client &client : clients)
        ::close(client.fd);
    ::close(listener);
}

} // namespace hui::orion
