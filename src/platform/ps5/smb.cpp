// ORION Media Center - SMB shares: listing and copying files off a Windows share or a NAS.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "platform/ps5/smb.hpp"

#include "core/netbios.hpp"
#include "core/save_file.hpp"
#include "core/smb_errors.hpp"
#include "core/ws_discovery.hpp"
#include "platform/ps5/smb_connection.hpp"

// smb2.h first: libsmb2.h uses its types.
#include <smb2/smb2.h>
#include <smb2/libsmb2.h>
#include <smb2/libsmb2-raw.h>
#include <smb2/libsmb2-dcerpc.h>
#include <smb2/libsmb2-dcerpc-srvsvc.h>

#include <algorithm>
#include <arpa/inet.h>
#include <chrono>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <string>
#include <unistd.h>
#include <utility>
#include <vector>

// libsmb2 asks for TCP's protocol number by name (for TCP_NODELAY); the
// console's C library has no protocol database. TCP is 6 everywhere.
extern "C" struct protoent *getprotobyname(const char *name)
{
    static char tcp_name[] = "tcp";
    static char *no_aliases[] = {nullptr};
    static protoent tcp = {tcp_name, no_aliases, 6};
    return name != nullptr && std::strcmp(name, "tcp") == 0 ? &tcp : nullptr;
}

namespace hui::sys
{

namespace
{

std::string text_of(std::uint32_t address)
{
    in_addr ip = {};
    ip.s_addr = htonl(address);
    char text[INET_ADDRSTRLEN] = {};
    ::inet_ntop(AF_INET, &ip, text, sizeof(text));
    return text;
}

// A Windows PC by its name ("MEDIA-PC"). The console's resolver knows only
// DNS, which has no such name on a home network: it is asked the way
// Windows asks, a NetBIOS name query broadcast on the local network, for the
// file server's name, which a PC sharing folders answers.
bool windows_address(const std::string &name, std::string *address)
{
    if (name.empty() || name.size() > 15)
        return false;
    const auto id = static_cast<std::uint16_t>(::getpid() ^ 0x4f52);
    const std::string question = netbios_question(id, name, NetbiosAsk::file_server);
    const int s = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0)
        return false;
    int on = 1;
    ::setsockopt(s, SOL_SOCKET, SO_BROADCAST, &on, sizeof(on));
    sockaddr_in to = {};
    to.sin_family = AF_INET;
    to.sin_port = htons(kNetbiosPort);
    to.sin_addr.s_addr = htonl(INADDR_BROADCAST);
    std::uint32_t found = 0;
    for (int attempt = 0; attempt < 3 && found == 0; ++attempt)
    {
        ::sendto(s, question.data(), question.size(), 0, reinterpret_cast<const sockaddr *>(&to),
                 sizeof(to));
        pollfd wait = {s, POLLIN, 0};
        while (found == 0 && ::poll(&wait, 1, 700) > 0)
        {
            char answer[576];
            sockaddr_in from = {};
            socklen_t from_size = sizeof(from);
            const ssize_t got = ::recvfrom(s, answer, sizeof(answer), 0,
                                           reinterpret_cast<sockaddr *>(&from), &from_size);
            // It came from the address that can be reached from here; the
            // PC says its others too, and maybe first.
            if (got > 0)
                found = netbios_address(id, {answer, static_cast<std::size_t>(got)},
                                        ntohl(from.sin_addr.s_addr));
        }
    }
    ::close(s);
    if (found != 0)
        *address = text_of(found);
    return found != 0;
}

// The server as libsmb2 can reach it: an address as it is, a name DNS
// knows as it is, else a Windows PC's name made its address.
bool reachable(const std::string &server, std::string *host, std::string *error)
{
    *host = server;
    in_addr ip = {};
    if (::inet_pton(AF_INET, server.c_str(), &ip) == 1 || server.find(':') != std::string::npos)
        return true;
    addrinfo hints = {};
    hints.ai_family = AF_INET;
    addrinfo *found = nullptr;
    if (::getaddrinfo(server.c_str(), nullptr, &hints, &found) == 0)
    {
        ::freeaddrinfo(found);
        return true;
    }
    if (windows_address(server, host))
        return true;
    *error = "could not find " + server +
             " on the network: use its IP address instead, like "
             "192.168.1.20 (on Windows: Settings, Network, your connection, IPv4 address)";
    return false;
}

} // namespace

SmbConnection::~SmbConnection()
{
    if (smb2_ == nullptr)
        return;
    if (connected_ && !gone_)
        smb2_disconnect_share(smb2_);
    smb2_destroy_context(smb2_); // and the files still open through it
}

bool SmbConnection::open(const SmbLogin &login, std::string *error)
{
    std::string host;
    if (!reachable(login.server, &host, error))
        return false;
    smb2_ = smb2_init_context();
    if (smb2_ == nullptr)
    {
        *error = "could not start SMB";
        return false;
    }
    // Signing where the server wants it; no answer for 20 s is an error, not
    // a wait for ever.
    smb2_set_security_mode(smb2_, SMB2_NEGOTIATE_SIGNING_ENABLED);
    smb2_set_timeout(smb2_, 20);
    if (!login.domain.empty())
        smb2_set_domain(smb2_, login.domain.c_str());
    const std::string user = login.user.empty() ? std::string("guest") : login.user;
    smb2_set_user(smb2_, user.c_str());
    smb2_set_password(smb2_, login.password.c_str());
    if (smb2_connect_share(smb2_, host.c_str(), login.share.c_str(), user.c_str()) < 0)
    {
        *error = said();
        return false;
    }
    connected_ = true;
    return true;
}

std::string SmbConnection::said()
{
    const char *text = smb2_ != nullptr ? smb2_get_error(smb2_) : nullptr;
    const std::string error = text != nullptr && *text != '\0' ? text : "no answer";
    gone_ = gone_ || smb_server_gone(error);
    return error;
}

void SmbConnection::close(smb2fh *file)
{
    if (file != nullptr && !gone_)
        smb2_close(smb2_, file);
}

bool SmbConnection::follow(const std::string &path, SmbEntry *entry, std::string *error)
{
    smb2_stat_64 info = {};
    if (smb2_stat(smb2_, path.c_str(), &info) < 0)
    {
        *error = path + ": " + said();
        return false;
    }
    entry->size = info.smb2_size;
    entry->directory = info.smb2_type == SMB2_TYPE_DIRECTORY;
    if (info.smb2_type != SMB2_TYPE_LINK)
        return true;
    // It is no way to elsewhere, and still marked: OneDrive's, or a file the
    // server keeps in a way of its own. A folder is what opens as one.
    smb2dir *dir = smb2_opendir(smb2_, path.c_str());
    if (dir == nullptr)
    {
        *error = path + ": " + said();
        return !gone_;
    }
    smb2_closedir(smb2_, dir);
    entry->directory = true;
    return true;
}

bool SmbConnection::list(const std::string &folder, const std::string &prefix, int depth,
                         std::size_t most, std::vector<SmbEntry> *entries, std::string *error,
                         bool whole)
{
    smb2dir *dir = smb2_opendir(smb2_, folder.c_str());
    if (dir == nullptr)
    {
        *error = folder.empty() ? said() : folder + ": " + said();
        return false;
    }
    struct Found
    {
        std::string name;
        SmbEntry entry;
        bool link = false;
    };
    std::vector<Found> here;
    bool more = false;
    while (const smb2dirent *entry = smb2_readdir(smb2_, dir))
    {
        const std::string name = entry->name != nullptr ? entry->name : "";
        const bool directory = entry->st.smb2_type == SMB2_TYPE_DIRECTORY;
        if (name.empty() || name == "." || name == ".." || (name.front() == '.' && !whole) ||
            (directory && save::is_computers_own(name)))
            continue;
        more = entries->size() + here.size() >= most;
        if (more)
            break;
        Found found;
        found.name = name;
        found.entry.path = prefix.empty() ? name : prefix + "/" + name;
        found.entry.directory = directory;
        found.entry.size = entry->st.smb2_size;
        // What has a size is a file, however the server keeps it: no question.
        found.link = entry->st.smb2_type == SMB2_TYPE_LINK && entry->st.smb2_size == 0;
        here.push_back(std::move(found));
    }
    smb2_closedir(smb2_, dir);
    if (more && whole)
    {
        *error = folder.empty() ? std::string("too many files") : folder + ": too many files";
        return false;
    }
    std::vector<std::string> inner;
    std::string why; // of what is left out, which is no error of the list
    for (Found &found : here)
    {
        // A folder that is somewhere else on the PC (a junction), or that
        // OneDrive keeps, is listed as a link: neither folder nor file. Its
        // games were not found.
        if (found.link &&
            !follow(folder.empty() ? found.name : folder + "/" + found.name, &found.entry, &why))
        {
            if (whole || gone_)
            {
                *error = why;
                return false;
            }
            continue; // it leads nowhere
        }
        if (found.entry.directory && depth > 0)
            inner.push_back(found.name);
        entries->push_back(std::move(found.entry));
    }
    for (const std::string &name : inner)
    {
        if (entries->size() >= most && !whole)
            break;
        // A folder that cannot be read (no right to it) is left out, and the
        // rest still lists; a copy would be without it and not know. With the
        // server gone there is no rest: its games so far went for all of them.
        if (!list(folder.empty() ? name : folder + "/" + name,
                  prefix.empty() ? name : prefix + "/" + name, depth - 1, most, entries, &why,
                  whole) &&
            (whole || gone_))
        {
            *error = why;
            return false;
        }
    }
    return true;
}

namespace
{

using Clock = std::chrono::steady_clock;

int ms_left(Clock::time_point until)
{
    const auto left =
        std::chrono::duration_cast<std::chrono::milliseconds>(until - Clock::now()).count();
    return left > 0 ? static_cast<int>(left) : 0;
}

// A socket that never waits: fcntl first, FIONBIO if that did not take.
bool never_waits(int s)
{
    ::fcntl(s, F_SETFL, ::fcntl(s, F_GETFL, 0) | O_NONBLOCK);
    if ((::fcntl(s, F_GETFL, 0) & O_NONBLOCK) != 0)
        return true;
    int on = 1;
    return ::ioctl(s, FIONBIO, &on) == 0;
}

void add_server(std::vector<SmbServer> *servers, const std::string &address)
{
    for (const SmbServer &server : *servers)
    {
        if (server.address == address)
            return;
    }
    servers->push_back({address, ""});
}

// A machine's name from its WS-Discovery metadata (core/ws_discovery.hpp):
// one HTTP request to an address that has just answered, so the connect
// does not hang the way one to an empty address does. Empty on any trouble.
std::string wsd_name(const std::string &xaddr, const std::string &endpoint, Clock::time_point until)
{
    const std::string rest = xaddr.substr(7);
    const std::size_t colon = rest.find(':');
    const std::size_t slash = rest.find('/');
    if (colon == std::string::npos || slash == std::string::npos || colon > slash)
        return {};
    sockaddr_in to = {};
    to.sin_family = AF_INET;
    to.sin_port = htons(static_cast<std::uint16_t>(std::atoi(rest.c_str() + colon + 1)));
    if (::inet_pton(AF_INET, rest.substr(0, colon).c_str(), &to.sin_addr) != 1)
        return {};
    const int s = ::socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0)
        return {};
    std::string reply;
    if (never_waits(s))
    {
        ::connect(s, reinterpret_cast<const sockaddr *>(&to), sizeof(to));
        pollfd ready = {s, POLLOUT, 0};
        int problem = 0;
        socklen_t size = sizeof(problem);
        if (::poll(&ready, 1, ms_left(until)) == 1 &&
            ::getsockopt(s, SOL_SOCKET, SO_ERROR, &problem, &size) == 0 && problem == 0)
        {
            const std::string request = wsd_get(xaddr, endpoint,
                                                wsd_message_id(static_cast<unsigned long long>(
                                                    Clock::now().time_since_epoch().count())));
            std::size_t sent = 0;
            while (sent < request.size())
            {
                pollfd room = {s, POLLOUT, 0};
                if (::poll(&room, 1, ms_left(until)) != 1)
                    break;
                const ssize_t put = ::send(s, request.data() + sent, request.size() - sent, 0);
                if (put <= 0)
                    break;
                sent += static_cast<std::size_t>(put);
            }
            while (sent == request.size() && reply.size() < (64u << 10))
            {
                pollfd wait = {s, POLLIN, 0};
                if (::poll(&wait, 1, ms_left(until)) != 1)
                    break;
                char piece[4096];
                const ssize_t got = ::recv(s, piece, sizeof(piece), 0);
                if (got <= 0)
                    break;
                reply.append(piece, static_cast<std::size_t>(got));
                if (!wsd_computer_name(reply).empty())
                    break;
            }
        }
    }
    ::close(s);
    return wsd_computer_name(reply);
}

} // namespace

std::vector<SmbServer> smb_find_servers(const std::string &own, std::string *trace,
                                        const std::function<void(const std::string &)> &step)
{
    const auto say = [&](const std::string &line)
    {
        if (step)
            step(line);
    };
    std::vector<SmbServer> servers;
    trace->clear();
    in_addr self = {};
    if (::inet_pton(AF_INET, own.c_str(), &self) != 1)
    {
        *trace = "no address of its own";
        return servers;
    }
    const auto started = Clock::now();
    // The whole search ends by then, whatever the network does.
    const auto deadline = started + std::chrono::seconds(8);
    const std::uint32_t me = ntohl(self.s_addr);
    say("search around " + own + ": asking the workgroup");

    // Windows PCs (and NAS drives that speak NetBIOS): a broadcast query for
    // the workgroup most are in, answered by each with its address. Knocking
    // on port 445 of every address around is no way here: the console's
    // connects wait about 75 s for an address with nothing on it, whatever
    // the socket is told.
    int workgroup = 0;
    const int u = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (u >= 0 && never_waits(u))
    {
        int on = 1;
        ::setsockopt(u, SOL_SOCKET, SO_BROADCAST, &on, sizeof(on));
        constexpr std::uint16_t kGroup = 0x5157;
        const std::string question = netbios_question(kGroup, "WORKGROUP", NetbiosAsk::workgroup);
        sockaddr_in to = {};
        to.sin_family = AF_INET;
        to.sin_port = htons(kNetbiosPort);
        to.sin_addr.s_addr = htonl(INADDR_BROADCAST);
        // Asked three times, a quarter of a second apart, as the protocol
        // does: a broadcast is lost now and then, and nothing says so. A
        // machine that answers each time is one machine (add_server).
        constexpr int kQuestions = 3;
        constexpr auto kApart = std::chrono::milliseconds(250);
        const auto until = std::min(deadline, Clock::now() + std::chrono::milliseconds(1200));
        auto next = Clock::now();
        int asked = 0;
        for (int reads = 0; reads < 192;)
        {
            if (asked < kQuestions && Clock::now() >= next)
            {
                ::sendto(u, question.data(), question.size(), 0,
                         reinterpret_cast<const sockaddr *>(&to), sizeof(to));
                ++asked;
                next += kApart;
            }
            const bool more = asked < kQuestions && next < until;
            pollfd wait = {u, POLLIN, 0};
            const int ready = ::poll(&wait, 1, ms_left(more ? next : until) + (more ? 1 : 0));
            if (ready == 0 && more)
                continue; // nobody yet: asked again
            if (ready <= 0)
                break;
            ++reads;
            char answer[576];
            const ssize_t got = ::recv(u, answer, sizeof(answer), 0);
            if (got < 0)
                break;
            // One answer is one machine with every address it has: it is kept
            // once, at the nearest. The console's own name is in there too.
            const std::uint32_t found =
                netbios_address(kGroup, {answer, static_cast<std::size_t>(got)}, me);
            if (found != 0 && found != me)
                add_server(&servers, text_of(found));
        }
        workgroup = static_cast<int>(servers.size());
    }

    // Windows 10 and 11 often answer no NetBIOS; every PC with network
    // discovery on answers a WS-Discovery probe for computers, as File
    // Explorer's Network view asks. The answer's sender is the machine.
    say("search: workgroup answers " + std::to_string(workgroup) + "; asking for computers");
    int discovered = 0;
    std::vector<std::pair<std::string, std::pair<std::string, std::string>>> metadata;
    const int w = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (w >= 0 && never_waits(w))
    {
        // Out of the console's own address, not whichever the system picks.
        ::setsockopt(w, IPPROTO_IP, IP_MULTICAST_IF, &self, sizeof(self));
        const std::string probe = wsd_probe(
            wsd_message_id(static_cast<unsigned long long>(started.time_since_epoch().count())));
        sockaddr_in to = {};
        to.sin_family = AF_INET;
        to.sin_port = htons(kWsdPort);
        ::inet_pton(AF_INET, kWsdAddress, &to.sin_addr);
        // Twice, as the protocol does: a multicast datagram can be lost.
        for (int copy = 0; copy < 2; ++copy)
            ::sendto(w, probe.data(), probe.size(), 0, reinterpret_cast<const sockaddr *>(&to),
                     sizeof(to));
        // Answers come within half a second of the probe (the protocol's
        // longest random delay), and a few more for a slow network.
        const auto until = std::min(deadline, Clock::now() + std::chrono::milliseconds(1500));
        for (int reads = 0; reads < 64; ++reads)
        {
            pollfd wait = {w, POLLIN, 0};
            if (::poll(&wait, 1, ms_left(until)) <= 0)
                break;
            char answer[8192];
            sockaddr_in from = {};
            socklen_t from_size = sizeof(from);
            const ssize_t got = ::recvfrom(w, answer, sizeof(answer), 0,
                                           reinterpret_cast<sockaddr *>(&from), &from_size);
            if (got <= 0)
                continue;
            const std::string_view text(answer, static_cast<std::size_t>(got));
            const std::uint32_t found = ntohl(from.sin_addr.s_addr);
            if (found == me || found == 0 || !wsd_is_computer(text))
                continue;
            // A PC answers from each of its networks (Hyper-V's and WSL's
            // too), all with one endpoint: it is kept once, by the address
            // nearest the console's own.
            const std::string endpoint = wsd_endpoint(text);
            bool known = false;
            for (auto &[address, where] : metadata)
            {
                if (endpoint.empty() || where.second != endpoint)
                    continue;
                known = true;
                in_addr kept = {};
                ::inet_pton(AF_INET, address.c_str(), &kept);
                if (nearness(found, me) <= nearness(ntohl(kept.s_addr), me))
                    break;
                const std::string nearer = text_of(found);
                bool listed = false;
                for (const SmbServer &server : servers)
                    listed = listed || server.address == nearer;
                if (listed) // NetBIOS has it there already
                    servers.erase(std::remove_if(servers.begin(), servers.end(),
                                                 [&address](const SmbServer &server)
                                                 { return server.address == address; }),
                                  servers.end());
                for (SmbServer &server : servers)
                {
                    if (server.address == address)
                        server.address = nearer;
                }
                address = nearer;
                where.first = wsd_xaddr(text);
                break;
            }
            if (known)
                continue;
            const std::string address = text_of(found);
            const std::size_t before = servers.size();
            add_server(&servers, address);
            if (servers.size() > before)
                ++discovered;
            metadata.push_back({address, {wsd_xaddr(text), endpoint}});
        }
    }
    if (w >= 0)
        ::close(w);

    // Each one's name: a NetBIOS node status query ("*"), answered with the
    // names it holds; the first unique workstation name is the machine's.
    say("search: " + std::to_string(discovered) + " more by WS-Discovery; asking their names");
    int named = 0;
    if (u >= 0)
    {
        constexpr unsigned kNames = 0x5200; // and which machine
        for (std::size_t i = 0; i < servers.size() && i < 256; ++i)
        {
            const std::string question =
                netbios_question(static_cast<std::uint16_t>(kNames + i), "*", NetbiosAsk::names);
            sockaddr_in to = {};
            to.sin_family = AF_INET;
            to.sin_port = htons(kNetbiosPort);
            ::inet_pton(AF_INET, servers[i].address.c_str(), &to.sin_addr);
            ::sendto(u, question.data(), question.size(), 0,
                     reinterpret_cast<const sockaddr *>(&to), sizeof(to));
        }
        const auto until = std::min(deadline + std::chrono::seconds(1),
                                    Clock::now() + std::chrono::milliseconds(900));
        for (int reads = 0; reads < 256 && !servers.empty(); ++reads)
        {
            pollfd wait = {u, POLLIN, 0};
            if (::poll(&wait, 1, ms_left(until)) <= 0)
                break;
            char answer[1024];
            const ssize_t got = ::recv(u, answer, sizeof(answer), 0);
            if (got < 0)
                break;
            const std::size_t which = got > 1 ? static_cast<unsigned char>(answer[1]) : 0;
            if (which >= servers.size())
                continue;
            const std::string name =
                netbios_machine_name(static_cast<std::uint16_t>(kNames + which),
                                     {answer, static_cast<std::size_t>(got)});
            if (!name.empty() && servers[which].name.empty())
                ++named;
            if (!name.empty())
                servers[which].name = name;
        }
    }
    if (u >= 0)
        ::close(u);
    // Those NetBIOS left nameless, from their WS-Discovery metadata.
    for (const auto &[address, where] : metadata)
    {
        for (SmbServer &server : servers)
        {
            if (server.address != address || !server.name.empty() || where.first.empty())
                continue;
            const auto until = std::min(deadline, Clock::now() + std::chrono::milliseconds(1500));
            server.name = wsd_name(where.first, where.second, until);
            if (!server.name.empty())
                ++named;
        }
    }
    const auto took =
        std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - started).count();
    *trace = "around " + own + ": workgroup answers " + std::to_string(workgroup) +
             ", WS-Discovery " + std::to_string(discovered) + ", named " + std::to_string(named) +
             ", " + std::to_string(took) + " ms";
    return servers;
}

struct SmbFile::Open
{
    SmbConnection connection;
    smb2fh *file = nullptr;
    std::uint32_t chunk = 1u << 20;
    std::string why; // of the last read that failed
};

SmbFile::SmbFile() = default;

SmbFile::~SmbFile()
{
    close();
}

bool SmbFile::open(const SmbLogin &login, const std::string &path, std::string *error)
{
    close();
    open_ = new Open();
    if (!open_->connection.open(login, error))
    {
        close();
        return false;
    }
    open_->file = smb2_open(open_->connection.get(), path.c_str(), O_RDONLY);
    smb2_stat_64 info = {};
    if (open_->file == nullptr || smb2_fstat(open_->connection.get(), open_->file, &info) < 0)
    {
        *error = path + ": " + open_->connection.said();
        close();
        return false;
    }
    size_ = info.smb2_size;
    const std::uint32_t most = smb2_get_max_read_size(open_->connection.get());
    if (most != 0 && most < open_->chunk)
        open_->chunk = most;
    return true;
}

long long SmbFile::read(std::uint64_t offset, void *buffer, std::size_t count)
{
    if (open_ == nullptr || open_->file == nullptr)
        return -1;
    const std::uint32_t asked =
        static_cast<std::uint32_t>(std::min<std::size_t>(count, open_->chunk));
    const int got = smb2_pread(open_->connection.get(), open_->file,
                               static_cast<std::uint8_t *>(buffer), asked, offset);
    if (got < 0)
        open_->why = open_->connection.said();
    return got < 0 ? -1 : got;
}

std::string SmbFile::said() const
{
    return open_ != nullptr ? open_->why : std::string();
}

void SmbFile::close()
{
    if (open_ == nullptr)
        return;
    open_->connection.close(open_->file);
    delete open_;
    open_ = nullptr;
    size_ = 0;
}

bool smb_shares(const SmbLogin &login, std::vector<std::string> *shares, std::string *error)
{
    shares->clear();
    // The list is asked of the server's IPC$ share.
    SmbLogin ipc = login;
    ipc.share = "IPC$";
    SmbConnection connection;
    if (!connection.open(ipc, error))
        return false;
    struct Answer
    {
        bool done = false;
        int status = 0;
        srvsvc_NetrShareEnum_rep *rep = nullptr;
    } answer;
    const smb2_command_cb done = [](smb2_context *, int status, void *data, void *mine)
    {
        Answer *answer = static_cast<Answer *>(mine);
        answer->done = true;
        answer->status = status;
        answer->rep = static_cast<srvsvc_NetrShareEnum_rep *>(data);
    };
    if (smb2_share_enum_async(connection.get(), SHARE_INFO_1, done, &answer) < 0)
    {
        *error = connection.said();
        return false;
    }
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    while (!answer.done && std::chrono::steady_clock::now() < until)
    {
        pollfd wait = {smb2_get_fd(connection.get()),
                       static_cast<short>(smb2_which_events(connection.get())), 0};
        if (::poll(&wait, 1, 1000) < 0 || smb2_service(connection.get(), wait.revents) < 0)
            break;
    }
    if (!answer.done || answer.status != 0 || answer.rep == nullptr)
    {
        *error = answer.done ? connection.said() : std::string("no answer");
        if (answer.rep != nullptr)
            smb2_free_data(connection.get(), answer.rep);
        return false;
    }
    const srvsvc_SHARE_INFO_1_CONTAINER &list = answer.rep->ses.ShareInfo.Level1;
    for (std::uint32_t i = 0; list.Buffer != nullptr && i < list.EntriesRead; ++i)
    {
        const srvsvc_SHARE_INFO_1 &info = list.Buffer->share_info_1[i];
        // Decoding fills in the name as UTF-8 only: utf16 is libsmb2's own
        // and stays empty, which once left every list empty.
        if ((info.type & 0x0fffffffu) != SHARE_TYPE_DISKTREE || info.netname.utf8 == nullptr)
            continue;
        const std::string text = info.netname.utf8;
        if (!text.empty() && text.back() != '$')
            shares->push_back(text);
    }
    smb2_free_data(connection.get(), answer.rep);
    std::sort(shares->begin(), shares->end());
    return true;
}

bool smb_list(const SmbLogin &login, const std::string &folder, int depth, std::size_t most,
              std::vector<SmbEntry> *entries, std::string *error)
{
    entries->clear();
    SmbConnection connection;
    if (!connection.open(login, error))
        return false;
    return connection.list(folder, "", depth, most, entries, error);
}

bool smb_download(const SmbLogin &login, const std::string &path, const std::string &local,
                  std::atomic<std::uint64_t> *done, const std::atomic<bool> *cancel,
                  std::string *error)
{
    if (done != nullptr)
        *done = 0;
    SmbConnection connection;
    if (!connection.open(login, error))
        return false;
    smb2fh *file = smb2_open(connection.get(), path.c_str(), O_RDONLY);
    if (file == nullptr)
    {
        *error = path + ": " + connection.said();
        return false;
    }
    const std::string part = local + ".part";
    const int fd = ::open(part.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0)
    {
        // Before the server is told, which has errors of its own.
        *error = "cannot write " + part + " (errno " + std::to_string(errno) + ")";
        connection.close(file);
        return false;
    }
    ::fchmod(fd, 0666); // open to every user, as write_atomic's files are
    // As much as the server takes in one read, up to 1 MB.
    std::uint32_t chunk = smb2_get_max_read_size(connection.get());
    if (chunk == 0 || chunk > (1u << 20))
        chunk = 1u << 20;
    std::vector<std::uint8_t> buffer(chunk);
    std::string why;
    std::uint64_t total = 0;
    for (;;)
    {
        if (cancel != nullptr && cancel->load())
        {
            why = "stopped";
            break;
        }
        const int got = smb2_read(connection.get(), file, buffer.data(), chunk);
        if (got < 0)
        {
            why = connection.said();
            break;
        }
        if (got == 0)
            break;
        std::size_t written = 0;
        while (written < static_cast<std::size_t>(got))
        {
            const ssize_t put =
                ::write(fd, buffer.data() + written, static_cast<std::size_t>(got) - written);
            if (put < 0 && errno == EINTR)
                continue;
            if (put <= 0)
            {
                why = "could not write the file (disk full?)";
                break;
            }
            written += static_cast<std::size_t>(put);
        }
        if (!why.empty())
            break;
        total += static_cast<std::uint64_t>(got);
        if (done != nullptr)
            *done = total;
    }
    connection.close(file);
    // Both, whatever the first says: a failed fsync would leave the file open.
    const bool synced = ::fsync(fd) == 0;
    const bool closed = ::close(fd) == 0 && synced;
    if (why.empty() && !closed)
        why = "could not finish the file";
    if (why.empty() && ::rename(part.c_str(), local.c_str()) != 0)
        why = "cannot rename the download (errno " + std::to_string(errno) + ")";
    if (!why.empty())
    {
        ::unlink(part.c_str());
        *error = why;
        return false;
    }
    return true;
}

} // namespace hui::sys
