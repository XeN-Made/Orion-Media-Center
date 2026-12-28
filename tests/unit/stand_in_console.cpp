// ORION Media Center - Test helper: the tests' system services, a PC's until a console stands in.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "stand_in_console.hpp"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <condition_variable>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <system_error>
#include <unistd.h>
#include <utility>

namespace hui
{
namespace
{

using testing::StandInConsole;

// What the PC preview says to anything that needs a network.
constexpr const char *kNoNetwork = "the PC preview has no network";
// What libsmb2 says of a PC that is off, after its 20 seconds.
constexpr const char *kOff = "Timeout expired and no connection exists";

struct Drive
{
    std::string server;
    std::string share;
    std::string folder;
    std::string user;
    std::string password;
};

// What the console standing in holds. Never destroyed: a thread ORION let
// go of may still ask after the tests have ended.
struct Stand
{
    std::mutex mutex;
    std::condition_variable idle;
    bool on = false;
    int number = 0;    // which console this is: one more with each
    int answering = 0; // questions being answered now
    StandInConsole::Loader loader;
    std::string helper_log;
    StandInConsole::Web web;
    StandInConsole::Copier copier;
    StandInConsole::Pace pace;         // of the files that come off a drive
    StandInConsole::Pace network_pace; // of what is asked about the drives
    std::vector<std::string> programs;
    std::vector<StandInConsole::Request> requests;
    std::vector<Drive> drives;
    std::vector<sys::SmbServer> servers;
    std::vector<std::string> notifications;
    std::vector<std::string> trace;
    std::vector<std::string> launched;
    std::string language;
    std::optional<DayClock> clock;
};

Stand &stand()
{
    static Stand *const one = new Stand;
    return *one;
}

// sys::on_console() is asked many times a frame: it waits for no lock.
std::atomic<bool> console_on{false};
// What a test added to the clock (StandInConsole::pass), in microseconds.
std::atomic<std::int64_t> clock_ahead{0};

// The console a thread asked first (Stand::number). ORION lets some of its
// threads go: a helper the loader refused is sent again ten seconds later,
// by when its test is over and another has a console of its own. To such a
// thread no console stands in: a test neither answers what it did not
// start nor finds it among what its own ORION sent.
thread_local int console_asked = 0;

// One question put to the console. It starts under the console's lock, for
// what the answer needs to be copied out; the answer itself is given with
// the lock let go (a test's answer may take its time), and is counted, so
// that the console does not end under it.
class Asking
{
  public:
    Asking() : lock_(stand().mutex), on_(stand().on && asks_this_one())
    {
        if (on_)
            ++stand().answering;
    }
    ~Asking()
    {
        if (!lock_.owns_lock())
            lock_.lock();
        if (on_ && --stand().answering == 0)
            stand().idle.notify_all();
    }
    Asking(const Asking &) = delete;
    Asking &operator=(const Asking &) = delete;
    // A console stands in: without one, the PC's answer is given.
    bool on() const
    {
        return on_;
    }
    void unlock()
    {
        lock_.unlock();
    }

  private:
    // The console standing in is the first this thread asks, or the one it
    // asked before. Under the lock.
    static bool asks_this_one()
    {
        if (console_asked == 0)
            console_asked = stand().number;
        return console_asked == stand().number;
    }

    std::unique_lock<std::mutex> lock_;
    bool on_;
};

// Whether a search of the network finds this machine: it answers then,
// whatever it shares. Under the lock.
bool on_network(const std::string &server)
{
    return std::any_of(stand().servers.begin(), stand().servers.end(),
                       [&](const sys::SmbServer &one) { return one.address == server; });
}

// The drive a login opens, copied out under the lock. False with *error set
// as a server words it (orion::share_hint reads those words).
bool drive_of(const sys::SmbLogin &login, Drive *drive, std::string *error)
{
    bool server = on_network(login.server);
    for (const Drive &one : stand().drives)
    {
        if (one.server != login.server)
            continue;
        server = true;
        if (one.share != login.share)
            continue;
        if (!one.user.empty() && (one.user != login.user || one.password != login.password))
        {
            *error = "STATUS_LOGON_FAILURE";
            return false;
        }
        *drive = one;
        return true;
    }
    *error = server ? "STATUS_BAD_NETWORK_NAME" : kOff;
    return false;
}

// A folder's entries by name, hidden ones left out, and its folders' down to
// `depth` more levels: paths from the folder listed.
void list_folder(const std::filesystem::path &folder, const std::string &prefix, int depth,
                 std::size_t most, std::vector<sys::SmbEntry> *entries)
{
    std::error_code failed;
    std::vector<std::filesystem::path> found;
    for (std::filesystem::directory_iterator it(folder, failed), end; !failed && it != end;
         it.increment(failed))
        found.push_back(it->path());
    std::sort(found.begin(), found.end());
    for (const std::filesystem::path &path : found)
    {
        const std::string name = path.filename().string();
        if (name.empty() || name.front() == '.')
            continue;
        if (entries->size() >= most)
            return;
        sys::SmbEntry entry;
        entry.path = prefix + name;
        entry.directory = std::filesystem::is_directory(path, failed);
        entry.size = entry.directory ? 0 : std::filesystem::file_size(path, failed);
        entries->push_back(entry);
        if (entry.directory && depth > 0)
            list_folder(path, entry.path + "/", depth - 1, most, entries);
    }
}

// A file copied through <to>.part, as the console's own copies are.
bool copy_file(const std::string &from, const std::string &to, std::uint64_t *bytes,
               std::string *error)
{
    std::error_code failed;
    const std::string part = to + ".part";
    std::filesystem::copy_file(from, part, std::filesystem::copy_options::overwrite_existing,
                               failed);
    if (failed)
    {
        *error = "STATUS_OBJECT_NAME_NOT_FOUND";
        return false;
    }
    *bytes = std::filesystem::file_size(part, failed);
    std::filesystem::rename(part, to, failed);
    if (failed)
        *error = "cannot write " + to;
    return !failed;
}

// The plain copy of a game: a folder's contents, or files by their names.
bool copy_plain(const Drive &drive, const sys::GameSource &source, const std::string &into,
                sys::CopyProgress *progress, std::string *error)
{
    if (source.kind == sys::GameSourceKind::archive || source.kind == sys::GameSourceKind::none)
    {
        *error = "the stand-in console unpacks no archives";
        return false;
    }
    std::error_code failed;
    for (const std::string &path : source.paths)
    {
        const std::filesystem::path from = std::filesystem::path(drive.folder) / path;
        std::vector<std::pair<std::filesystem::path, std::string>> files; // where, and as what
        if (source.kind == sys::GameSourceKind::file)
            files.emplace_back(from, from.filename().string());
        else
        {
            for (std::filesystem::recursive_directory_iterator it(from, failed), end;
                 !failed && it != end; it.increment(failed))
            {
                if (it->is_regular_file(failed))
                    files.emplace_back(
                        it->path(), std::filesystem::relative(it->path(), from, failed).string());
            }
        }
        if (failed || files.empty())
        {
            *error = "STATUS_OBJECT_NAME_NOT_FOUND";
            return false;
        }
        for (const auto &[file, name] : files)
        {
            if (progress != nullptr && progress->cancel.load())
            {
                *error = "stopped";
                return false;
            }
            const std::filesystem::path to = std::filesystem::path(into) / name;
            std::filesystem::create_directories(to.parent_path(), failed);
            std::uint64_t bytes = 0;
            if (!copy_file(file.string(), to.string(), &bytes, error))
                return false;
            if (progress != nullptr)
            {
                progress->done += bytes;
                progress->total += bytes;
                if (progress->note)
                    progress->note("copied " + name);
            }
        }
    }
    return true;
}

// A request on the network, answered by the test's web.
bool ask_web(const char *method, const std::string &url, const std::vector<std::string> &headers,
             const std::string &body, std::size_t limit, std::string *answer, std::string *error)
{
    answer->clear();
    Asking asking;
    if (!asking.on())
    {
        *error = kNoNetwork;
        return false;
    }
    StandInConsole::Request request;
    request.method = method;
    request.url = url;
    request.headers = headers;
    request.body = body;
    stand().requests.push_back(request);
    const StandInConsole::Web web = stand().web;
    asking.unlock();
    if (!web)
    {
        *error = "HTTP 404";
        return false;
    }
    StandInConsole::Answer got = web(request);
    if (got.ok && got.body.size() > limit)
    {
        got.ok = false;
        got.error = "too large"; // as the console words it
    }
    if (!got.ok)
    {
        *error = got.error.empty() ? "no answer" : got.error;
        return false;
    }
    *answer = std::move(got.body);
    return true;
}

} // namespace

namespace testing
{

StandInConsole::StandInConsole()
{
    const std::lock_guard<std::mutex> lock(stand().mutex);
    if (stand().on)
    {
        std::fputs("StandInConsole: one console at a time\n", stderr);
        std::abort();
    }
    stand().on = true;
    // The test's own thread asks every console in turn.
    console_asked = ++stand().number;
    console_on = true;
}

StandInConsole::~StandInConsole()
{
    std::unique_lock<std::mutex> lock(stand().mutex);
    Stand &one = stand();
    one.on = false;
    console_on = false;
    one.idle.wait(lock, [&one] { return one.answering == 0; });
    one.loader = nullptr;
    one.helper_log.clear();
    one.web = nullptr;
    one.copier = nullptr;
    // These wait for things of the test that made this one: the next test's
    // questions would have gone to them.
    one.pace = nullptr;
    one.network_pace = nullptr;
    one.programs.clear();
    one.requests.clear();
    one.drives.clear();
    one.servers.clear();
    one.notifications.clear();
    one.trace.clear();
    one.launched.clear();
    one.language.clear();
    one.clock.reset();
    clock_ahead = 0;
}

void StandInConsole::set_loader(Loader loader)
{
    const std::lock_guard<std::mutex> lock(stand().mutex);
    stand().loader = std::move(loader);
}

void StandInConsole::set_helper_log(std::string path)
{
    const std::lock_guard<std::mutex> lock(stand().mutex);
    stand().helper_log = std::move(path);
}

std::vector<std::string> StandInConsole::programs() const
{
    const std::lock_guard<std::mutex> lock(stand().mutex);
    return stand().programs;
}

int StandInConsole::sent(std::string_view text) const
{
    const std::lock_guard<std::mutex> lock(stand().mutex);
    return static_cast<int>(std::count_if(stand().programs.begin(), stand().programs.end(),
                                          [&](const std::string &program)
                                          { return program.find(text) != std::string::npos; }));
}

void StandInConsole::set_web(Web web)
{
    const std::lock_guard<std::mutex> lock(stand().mutex);
    stand().web = std::move(web);
}

std::vector<StandInConsole::Request> StandInConsole::requests() const
{
    const std::lock_guard<std::mutex> lock(stand().mutex);
    return stand().requests;
}

int StandInConsole::asked(std::string_view text) const
{
    const std::lock_guard<std::mutex> lock(stand().mutex);
    return static_cast<int>(std::count_if(stand().requests.begin(), stand().requests.end(),
                                          [&](const Request &request)
                                          { return request.url.find(text) != std::string::npos; }));
}

void StandInConsole::remove_drive(const std::string &server, const std::string &share)
{
    const std::lock_guard<std::mutex> lock(stand().mutex);
    std::erase_if(stand().drives, [&](const Drive &drive)
                  { return drive.server == server && drive.share == share; });
}

void StandInConsole::add_drive(std::string server, std::string share, std::string folder,
                               std::string user, std::string password)
{
    Drive drive;
    drive.server = std::move(server);
    drive.share = std::move(share);
    drive.folder = std::move(folder);
    drive.user = std::move(user);
    drive.password = std::move(password);
    const std::lock_guard<std::mutex> lock(stand().mutex);
    stand().drives.push_back(std::move(drive));
}

void StandInConsole::set_drive_pace(Pace pace)
{
    const std::lock_guard<std::mutex> lock(stand().mutex);
    stand().pace = std::move(pace);
}

void StandInConsole::set_network_pace(Pace pace)
{
    const std::lock_guard<std::mutex> lock(stand().mutex);
    stand().network_pace = std::move(pace);
}

void StandInConsole::set_servers(std::vector<sys::SmbServer> servers)
{
    const std::lock_guard<std::mutex> lock(stand().mutex);
    stand().servers = std::move(servers);
}

void StandInConsole::set_copier(Copier copier)
{
    const std::lock_guard<std::mutex> lock(stand().mutex);
    stand().copier = std::move(copier);
}

std::vector<std::string> StandInConsole::notifications() const
{
    const std::lock_guard<std::mutex> lock(stand().mutex);
    return stand().notifications;
}

std::vector<std::string> StandInConsole::trace() const
{
    const std::lock_guard<std::mutex> lock(stand().mutex);
    return stand().trace;
}

std::vector<std::string> StandInConsole::launched() const
{
    const std::lock_guard<std::mutex> lock(stand().mutex);
    return stand().launched;
}

void StandInConsole::set_language(std::string code)
{
    const std::lock_guard<std::mutex> lock(stand().mutex);
    stand().language = std::move(code);
}

void StandInConsole::set_clock(std::optional<DayClock> clock)
{
    const std::lock_guard<std::mutex> lock(stand().mutex);
    stand().clock = clock;
}

void StandInConsole::pass(double seconds)
{
    clock_ahead += static_cast<std::int64_t>(seconds * 1000000.0);
}

} // namespace testing

namespace sys
{

std::int64_t monotonic_us()
{
    timespec now{};
    clock_gettime(CLOCK_MONOTONIC, &now);
    return static_cast<std::int64_t>(now.tv_sec) * 1000000 + now.tv_nsec / 1000 +
           clock_ahead.load();
}

void log(const char *format, ...)
{
    va_list arguments;
    va_start(arguments, format);
    std::vfprintf(stderr, format, arguments);
    va_end(arguments);
    std::fputc('\n', stderr);
}

bool hide_splash_screen()
{
    return true;
}

void sleep_us(std::uint32_t microseconds)
{
    usleep(microseconds);
}

std::uint64_t thread_cores()
{
    return 0;
}

bool set_thread_cores(std::uint64_t)
{
    return false;
}

void park()
{
    std::exit(1);
}

void quit()
{
    std::exit(0);
}

int launch_app(const char *title_id)
{
    Asking asking;
    if (!asking.on())
    {
        std::fprintf(stderr, "[HUI] launch %s: not on a console\n", title_id);
        return kLaunchUnsupported;
    }
    stand().launched.emplace_back(title_id);
    return 0;
}

bool on_console()
{
    return console_on.load();
}

std::string system_language()
{
    Asking asking;
    if (asking.on() && !stand().language.empty())
        return stand().language;
    const char *language = std::getenv("HUI_LANG");
    return language != nullptr && *language != '\0' ? language : "en";
}

std::optional<DayClock> local_clock()
{
    Asking asking;
    if (asking.on())
        return stand().clock;
    return DayClock{20, 7, true};
}

void art_trace(const char *step, bool reset)
{
    Asking asking;
    if (!asking.on())
        return;
    if (reset)
        stand().trace.clear();
    stand().trace.emplace_back(step);
}

bool http_get(const std::string &url, std::size_t limit, std::string *body, std::string *error)
{
    return ask_web("GET", url, {}, "", limit, body, error);
}

bool http_get(const std::string &url, const std::vector<std::string> &headers, std::size_t limit,
              std::string *body, std::string *error)
{
    return ask_web("GET", url, headers, "", limit, body, error);
}

bool http_download(const std::string &url, const std::vector<std::string> &headers,
                   const std::string &path, std::size_t limit, std::atomic<std::uint64_t> *done,
                   std::string *error)
{
    if (done != nullptr)
        *done = 0;
    std::string body;
    if (!ask_web("GET", url, headers, "", limit, &body, error))
        return false;
    if (done != nullptr)
        *done = body.size();
    const std::string part = path + ".part";
    std::FILE *file = std::fopen(part.c_str(), "wb");
    const bool written =
        file != nullptr && std::fwrite(body.data(), 1, body.size(), file) == body.size();
    if (file != nullptr && std::fclose(file) != 0)
    {
        *error = "cannot write " + part;
        return false;
    }
    if (!written || std::rename(part.c_str(), path.c_str()) != 0)
    {
        *error = "cannot write " + part;
        return false;
    }
    return true;
}

bool http_download(const std::string &url, const std::string &path, std::size_t limit,
                   std::string *error)
{
    return http_download(url, {}, path, limit, nullptr, error);
}

bool http_post(const std::string &url, const std::vector<std::string> &headers,
               const std::string &body, std::size_t limit, std::string *answer, std::string *error)
{
    return ask_web("POST", url, headers, body, limit, answer, error);
}

bool smb_list(const SmbLogin &login, const std::string &folder, int depth, std::size_t most,
              std::vector<SmbEntry> *entries, std::string *error)
{
    entries->clear();
    Drive drive;
    Asking asking;
    if (!asking.on())
    {
        *error = kNoNetwork;
        return false;
    }
    const StandInConsole::Pace pace = stand().network_pace;
    const bool opened = drive_of(login, &drive, error);
    asking.unlock();
    if (pace)
        pace("\\\\" + login.server + "\\" + login.share);
    if (!opened)
        return false;
    std::error_code failed;
    const std::filesystem::path local = std::filesystem::path(drive.folder) / folder;
    if (!std::filesystem::is_directory(local, failed))
    {
        *error = "STATUS_OBJECT_NAME_NOT_FOUND";
        return false;
    }
    list_folder(local, "", depth, most, entries);
    return true;
}

bool smb_download(const SmbLogin &login, const std::string &path, const std::string &local,
                  std::atomic<std::uint64_t> *done, const std::atomic<bool> *cancel,
                  std::string *error)
{
    if (done != nullptr)
        *done = 0;
    Drive drive;
    StandInConsole::Pace pace;
    {
        Asking asking;
        if (!asking.on())
        {
            *error = kNoNetwork;
            return false;
        }
        if (!drive_of(login, &drive, error))
            return false;
        pace = stand().pace;
    }
    if (pace)
        pace(path);
    if (cancel != nullptr && cancel->load())
    {
        *error = "stopped";
        return false;
    }
    std::uint64_t bytes = 0;
    if (!copy_file((std::filesystem::path(drive.folder) / path).string(), local, &bytes, error))
        return false;
    if (done != nullptr)
        *done = bytes;
    return true;
}

struct SmbFile::Open
{
    std::FILE *file = nullptr;
    SmbLogin login;
    std::string why; // the last read failed
};

SmbFile::SmbFile() = default;

SmbFile::~SmbFile()
{
    close();
}

bool SmbFile::open(const SmbLogin &login, const std::string &path, std::string *error)
{
    close();
    Drive drive;
    {
        Asking asking;
        if (!asking.on())
        {
            *error = kNoNetwork;
            return false;
        }
        const StandInConsole::Pace pace = stand().network_pace;
        const bool opened = drive_of(login, &drive, error);
        asking.unlock();
        if (pace)
            pace("\\\\" + login.server + "\\" + login.share + "\\" + path);
        if (!opened)
            return false;
    }
    const std::string local = (std::filesystem::path(drive.folder) / path).string();
    std::error_code failed;
    const std::uintmax_t size = std::filesystem::file_size(local, failed);
    std::FILE *file = failed ? nullptr : std::fopen(local.c_str(), "rb");
    if (file == nullptr)
    {
        *error = "STATUS_OBJECT_NAME_NOT_FOUND";
        return false;
    }
    open_ = new Open;
    open_->file = file;
    open_->login = login;
    size_ = size;
    return true;
}

long long SmbFile::read(std::uint64_t offset, void *buffer, std::size_t count)
{
    if (open_ == nullptr || std::fseek(open_->file, static_cast<long>(offset), SEEK_SET) != 0)
        return -1;
    Asking asking;
    Drive drive;
    std::string error;
    if (asking.on() && !drive_of(open_->login, &drive, &error))
    {
        // As libsmb2 says that nothing came back in its 20 seconds.
        open_->why = "Read/Write failed with (0xc00000b5) SMB2_STATUS_IO_TIMEOUT";
        return -1;
    }
    return static_cast<long long>(std::fread(buffer, 1, count, open_->file));
}

std::string SmbFile::said() const
{
    return open_ != nullptr ? open_->why : std::string();
}

void SmbFile::close()
{
    if (open_ != nullptr)
    {
        std::fclose(open_->file);
        delete open_;
    }
    open_ = nullptr;
    size_ = 0;
}

std::vector<SmbServer> smb_find_servers(const std::string &own, std::string *trace,
                                        const std::function<void(const std::string &)> &step)
{
    (void)own;
    Asking asking;
    if (!asking.on())
    {
        *trace = kNoNetwork;
        return {};
    }
    const std::vector<SmbServer> servers = stand().servers;
    const StandInConsole::Pace pace = stand().network_pace;
    asking.unlock();
    if (step)
        step("asking the stand-in console's network");
    if (pace)
        pace("machines");
    *trace = std::to_string(servers.size()) + " on the stand-in console's network";
    return servers;
}

bool smb_shares(const SmbLogin &login, std::vector<std::string> *shares, std::string *error)
{
    shares->clear();
    Asking asking;
    if (!asking.on())
    {
        *error = kNoNetwork;
        return false;
    }
    bool server = on_network(login.server);
    bool refused = false;
    for (const Drive &drive : stand().drives)
    {
        if (drive.server != login.server)
            continue;
        server = true;
        if (!drive.user.empty() && (drive.user != login.user || drive.password != login.password))
            refused = true;
        else
            shares->push_back(drive.share);
    }
    const StandInConsole::Pace pace = stand().network_pace;
    asking.unlock();
    if (pace)
        pace(login.server);
    if (!server || (shares->empty() && refused))
    {
        *error = server ? "STATUS_LOGON_FAILURE" : kOff;
        return false;
    }
    return true;
}

bool copy_game(const GameSource &source, const std::string &into, CopyProgress *progress,
               std::string *error)
{
    Asking asking;
    if (!asking.on())
    {
        *error = kNoNetwork;
        return false;
    }
    const StandInConsole::Copier copier = stand().copier;
    Drive drive;
    if (!copier && !drive_of(source.login, &drive, error))
        return false;
    asking.unlock();
    return copier ? copier(source, into, progress, error)
                  : copy_plain(drive, source, into, progress, error);
}

void notify(const std::string &text)
{
    Asking asking;
    if (!asking.on())
    {
        std::fprintf(stderr, "[HUI] notification: %s\n", text.c_str());
        return;
    }
    stand().notifications.push_back(text);
}

int send_payload(const std::string &elf, int port)
{
    Asking asking;
    if (!asking.on())
    {
        std::fprintf(stderr, "[HUI] payload of %zu bytes for port %d: not on a console\n",
                     elf.size(), port);
        return kLaunchUnsupported;
    }
    // Nothing else listens for programs on a console.
    if (port != StandInConsole::kLoaderPort)
        return ECONNREFUSED;
    stand().programs.push_back(elf);
    const StandInConsole::Loader loader = stand().loader;
    const std::string log =
        elf.find("orion-launcher") != std::string::npos ? stand().helper_log : std::string();
    asking.unlock();
    const int error = loader ? loader(elf, port) : 0;
    if (error == 0 && !log.empty())
        std::ofstream(log, std::ios::app) << "0  helper  started\n";
    return error;
}

} // namespace sys
} // namespace hui
