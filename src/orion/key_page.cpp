// ORION Media Center - The key page: ORION's SteamGridDB key typed on a phone or PC.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/key_page.hpp"

#include "core/save_file.hpp"
#include "core/zip.hpp"
#include "orion/romm.hpp"
#include "orion/shares.hpp"
#include "orion/steamgriddb.hpp"

#include <algorithm>
#include <arpa/inet.h>
#include <cctype>
#include <cstdint>
#include <cstdlib>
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
};
constexpr std::size_t kMaxLogBytes = 512u << 10; // the newest part of a long log

std::string response(std::string_view status, std::string_view body)
{
    return "HTTP/1.1 " + std::string(status) +
           "\r\nContent-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\n"
           "Connection: close\r\nContent-Length: " +
           std::to_string(body.size()) + "\r\n\r\n" + std::string(body);
}

// The form; `note` says what just happened (empty: nothing yet).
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
std::string page(const Shown &now, std::string_view note, bool good, std::string_view tab = "art")
{
    std::string html =
        "<!doctype html><html><head><meta charset=\"utf-8\">"
        "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
        "<title>ORION</title><style>"
        "body{font-family:system-ui,sans-serif;background:#0b1020;color:#e8ecf6;margin:0;"
        "display:flex;min-height:100vh;align-items:flex-start;justify-content:center}"
        "main{width:min(30rem,calc(100% - 2rem));padding:2rem 0}"
        "h1{font-size:1.4rem;margin:0 0 .8rem}h2{font-size:1.15rem;margin:0 0 .4rem}"
        "p{color:#aab3c8;line-height:1.45}input{width:100%;box-sizing:border-box;padding:.8rem;"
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
        std::string(tab) +
        "\"><main><h1>ORION Media Center</h1><nav><a href=\"#art\">Box art</a>"
        "<a href=\"#romm\">RomM</a><a href=\"#smb\">Network drive</a><a href=\"#logs\">Logs</a>"
        "</nav>";
    if (!note.empty())
        html += std::string("<div class=\"note ") + (good ? "good" : "bad") + "\">" +
                escaped(std::string(note)) + "</div>";
    html += std::string("<section id=\"art\"><h2>SteamGridDB key</h2><p>Free at steamgriddb.com: "
                        "your profile, Preferences, API. ORION uses it for covers no other "
                        "source has, and for Find other art.</p><p>Now: ") +
            (now.grid_key ? "a key is set." : "no key yet.") +
            "</p><form method=\"post\" action=\"/key\"><input name=\"steamgriddb\" "
            "autocomplete=\"off\" autocapitalize=\"off\" spellcheck=\"false\" "
            "placeholder=\"Paste the key here; empty removes it\"><button>Save</button>"
            "</form></section>";
    html +=
        "<section id=\"romm\"><h2>RomM</h2><p>Your RomM server, and the code RomM shows to pair "
        "a device (your profile, Client tokens, a new token, Pair). Its games then show on "
        "their systems' tabs.</p><p>Now: " +
        (now.romm.empty() ? std::string("no server.")
                          : escaped(now.romm) + (now.paired ? ", paired." : ", not paired yet.")) +
        "</p><form method=\"post\" action=\"/romm\"><input name=\"romm_url\" "
        "autocomplete=\"off\" autocapitalize=\"off\" spellcheck=\"false\" "
        "placeholder=\"Address with the port, like 192.168.1.20:8080 (empty keeps it)\">"
        "<input name=\"romm_code\" style=\"margin-top:.6rem\" autocomplete=\"off\" "
        "autocapitalize=\"characters\" spellcheck=\"false\" placeholder=\"Pairing code\">"
        "<button>Save and pair</button></form></section>";
    std::string drives;
    for (const std::string &address : now.shares)
        drives += (drives.empty() ? "" : ", ") + escaped(address);
    html +=
        "<section id=\"smb\"><h2>Network drive</h2><p>A shared folder on a Windows PC or a "
        "NAS (SMB) with your games in folders named for their systems (gba, snes, psx...). "
        "ORION lists them and copies one to the console the first time you play it, and "
        "installs PS5 games from it (Settings, Network drives).</p><p>Now: " +
        (drives.empty() ? std::string("none.") : drives + ".") +
        "</p><form method=\"post\" action=\"/smb\"><input name=\"smb_address\" "
        "autocomplete=\"off\" autocapitalize=\"off\" spellcheck=\"false\" "
        "placeholder=\"\\\\192.168.1.20\\games or smb://192.168.1.20/games\">"
        "<input name=\"smb_user\" style=\"margin-top:.6rem\" autocomplete=\"off\" "
        "autocapitalize=\"off\" spellcheck=\"false\" placeholder=\"User (empty: guest)\">"
        "<input name=\"smb_password\" type=\"password\" style=\"margin-top:.6rem\" "
        "autocomplete=\"off\" placeholder=\"Password\"><button>Check and add it</button></form>"
        "<p>A Windows PC: its IP address works best (Settings, Network, your connection). "
        "Its user must have a password: Windows lets no one in over the network without "
        "one. A Microsoft account signs in with its email address and its password.</p>"
        "</section>"
        "<section id=\"logs\"><h2>Logs</h2><p>Something not working? Download ORION's logs and "
        "attach the file to your report on GitHub. They hold no keys or tokens; they do show "
        "your console's and your servers' local addresses.</p>"
        "<p><a style=\"color:#9db4ff\" href=\"/logs\">Download ORION's logs</a></p></section>"
        "<script>function show(){var t=location.hash.slice(1)||document.body.dataset.tab;"
        "if(!document.getElementById(t))t='art';"
        "document.querySelectorAll('section').forEach(function(s){s.className=s.id==t?'on':''});"
        "document.querySelectorAll('nav a').forEach(function(a){"
        "a.className=a.getAttribute('href')=='#'+t?'on':''})}"
        "addEventListener('hashchange',show);show()</script>"
        "</main></body></html>";
    return html;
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

std::string logs_zip(const std::string &state_dir)
{
    std::vector<std::pair<std::string, std::string>> files;
    for (const char *name : kLogFiles)
    {
        std::string text;
        if (!save::read_file(state_dir + "/" + name, &text, 64u << 20))
            continue;
        if (text.size() > kMaxLogBytes)
            text = "(the first " + std::to_string(text.size() - kMaxLogBytes) +
                   " bytes are left out)\n" + text.substr(text.size() - kMaxLogBytes);
        files.emplace_back(std::string("orion-logs/") + name, std::move(text));
    }
    std::string param;
    if (save::read_file("/app0/sce_sys/param.json", &param, 64u << 10))
        files.emplace_back("orion-logs/param.json", std::move(param));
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
                               bool *shares, const SmbLister *check)
{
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
            return response("200 OK", page(shown(state_dir), "", true));
        if (line.rfind("GET /romm ", 0) == 0)
            return response("200 OK", page(shown(state_dir), "", true, "romm"));
        if (line.rfind("GET /smb ", 0) == 0)
            return response("200 OK", page(shown(state_dir), "", true, "smb"));
        return response("404 Not Found", "<p>Not here: try the address alone.</p>");
    }
    const bool grid = line.rfind("POST /key ", 0) == 0;
    const bool romm = line.rfind("POST /romm ", 0) == 0;
    const bool smb = line.rfind("POST /smb ", 0) == 0;
    if (!grid && !romm && !smb)
        return response("405 Method Not Allowed", "<p>Only the form is taken.</p>");
    // A form another website sent here (a page open in the same browser can
    // post to any address on the home network) changes nothing.
    if (!form_from_this_page(request))
        return response("403 Forbidden", "<p>Only this page's own forms are taken.</p>");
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
            return response("200 OK", page(shown(state_dir),
                                           "That is not a share's address: \\\\server\\share, "
                                           "or smb://server/share",
                                           false, "smb"));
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
                const std::string hint = share_hint(error);
                return response("200 OK", page(shown(state_dir),
                                               "Could not open " + share_address(share) + ": " +
                                                   error + (hint.empty() ? "" : ". " + hint + "."),
                                               false, "smb"));
            }
        }
        std::vector<Share> all = load_shares(state_dir);
        const std::string id = add_share(all, share).id;
        if (!save_shares(state_dir, all))
            return response("200 OK", page(shown(state_dir), "Could not save it.", false, "smb"));
        write_service_key(state_dir, share_password_key(id), password);
        if (shares != nullptr)
            *shares = true;
        return response("200 OK", page(shown(state_dir),
                                       "It opened, and it is added. ORION is looking for its "
                                       "games now: watch the console.",
                                       true, "smb"));
    }
    if (romm)
    {
        std::string address;
        std::string code;
        const bool has_address = form_value(body, "romm_url", &address) && !address.empty();
        const bool has_code = form_value(body, "romm_code", &code) && !code.empty();
        if (!has_address && !has_code)
            return response("400 Bad Request", page(shown(state_dir), "Nothing was sent.", false));
        if (has_address)
        {
            const std::string base = romm_base(address);
            if (base.empty())
                return response("200 OK",
                                page(shown(state_dir),
                                     "That is not an address RomM can be reached at.", false));
            // Another server: the old one's token means nothing there.
            if (base != romm_base(read_service_key(state_dir, kRommUrl)))
                write_service_key(state_dir, kRommToken, "");
            const std::string failed = write_service_key(state_dir, kRommUrl, base);
            if (!failed.empty())
                return response("200 OK",
                                page(shown(state_dir), "Could not save it: " + failed, false));
        }
        // The code is exchanged by ORION itself (it has the network calls):
        // it waits here for it, once.
        if (has_code)
            write_service_key(state_dir, kRommPairCode, code);
        *saved = true;
        return response(
            "200 OK",
            page(shown(state_dir),
                 has_code ? "Saved. ORION is pairing now: watch the console." : "Saved.", true));
    }
    std::string key;
    if (!form_value(body, "steamgriddb", &key))
        return response("400 Bad Request", page(shown(state_dir), "Nothing was sent.", false));
    const std::string failed = write_service_key(state_dir, kSteamGridDb, key);
    if (!failed.empty())
        return response("200 OK",
                        page(shown(state_dir), "Could not save the key: " + failed, false));
    *saved = true;
    const Shown now = shown(state_dir);
    return response("200 OK",
                    page(now,
                         now.grid_key ? "Saved. ORION uses it from now on." : "The key is removed.",
                         true));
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
    address.sin_addr.s_addr = htonl(INADDR_ANY);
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
                                                      check_ ? &check_ : nullptr);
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
