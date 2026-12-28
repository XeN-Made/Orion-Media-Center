// ORION Media Center - Test fixture: the library on a console that stands in for a real one.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "fake_ftp.hpp"
#include "free_port.hpp"
#include "library_scenes.hpp"
#include "stand_in_console.hpp"

#include <arpa/inet.h>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <netinet/in.h>
#include <string>
#include <string_view>
#include <sys/socket.h>
#include <system_error>
#include <thread>
#include <unistd.h>
#include <utility>
#include <vector>

namespace hui::testing
{

// While one lives, the network of a test keeps whoever asks for its slow
// address waiting (the test's handler looks at the flag): ORION is caught
// in the middle of what it does. Declared after the design, so that it ends
// first: what waits would never end.
class Hold
{
  public:
    explicit Hold(std::shared_ptr<std::atomic<bool>> held) : held_(std::move(held))
    {
        held_->store(true);
    }
    ~Hold()
    {
        release();
    }
    Hold(const Hold &) = delete;
    Hold &operator=(const Hold &) = delete;
    void release()
    {
        held_->store(false);
    }

  private:
    std::shared_ptr<std::atomic<bool>> held_;
};

// The library of LibraryScenes on a console (stand_in_console.hpp): ORION's
// own folder with its helper programs in it, the console's FTP server, and
// ports nobody else has. What a real console does when a helper reaches its
// ELF loader (a title started, a package handed to the installer) is the
// test's to play: it answers as the helper would, in the files ORION reads.
class ConsoleScenes : public LibraryScenes
{
  protected:
    // ORION's own title, as its param.json names it.
    static constexpr const char *kOwnId = "PPSA99062";
    // The console's address on its network (one kept for examples), and the
    // RetroArch install_retroarch() puts on it.
    static constexpr const char *kAddress = "192.0.2.30";
    static constexpr const char *kRetroArch = "PPSA90120";
    // Its helper programs (payload/): to the stand-in console each is the
    // ELF magic and its name, which is how a test knows what was sent.
    static constexpr const char *kHelpers[] = {"orion-launcher", "orion-resume", "orion-playtime",
                                               "orion-pkginstall", "orion-smbshare"};

    void SetUp() override
    {
        LibraryScenes::SetUp();
        app_ = dir_ + "/app0";
        library_.app_dir = app_;
        be(kOwnId);
        // Servers of ORION's own, where no other run of the tests has one:
        // on ports kept for them, since ORION starts them when it will (the
        // page for a phone as it opens, the package server at an install).
        ASSERT_GT(key_page_port_.port(), 0);
        ASSERT_GT(package_port_.port(), 0);
        library_.key_page_port = key_page_port_.port();
        library_.package_port = package_port_.port();
        // Nothing answers as ShadowMountPlus here, and nothing will.
        ASSERT_GT(shadowmount_port_.port(), 0);
        library_.shadowmount_port = shadowmount_port_.port();
        // On a network, whatever the PC running the tests is on.
        library_.network_address = kAddress;
        console_.set_helper_log(dir_ + "/launch-helper.txt");
        // The console's FTP server has the system's folder of apps, so
        // ORION stops looking once it has found it.
        ftp_.files["/user/app/readme.txt"] = "what is installed";
    }
    void TearDown() override
    {
        ftp_.stop();
        LibraryScenes::TearDown();
    }

    // This ORION is the title `id`: installed in a folder of that name,
    // which is /app0 to itself (one folder under two names, as on a
    // console), with its helper programs and the param.json that names it.
    void be(const std::string &id)
    {
        library_.self_id = id;
        library_.self_path = dir_ + "/homebrew/" + id;
        std::error_code failed;
        std::filesystem::create_directories(library_.self_path, failed);
        std::filesystem::remove(app_, failed);
        std::filesystem::create_directory_symlink(library_.self_path, app_, failed);
        ASSERT_FALSE(failed) << failed.message();
        for (const char *helper : kHelpers)
            write(helper_file(helper), std::string("\x7f"
                                                   "ELF ") +
                                           helper);
        write(app_ + "/sce_sys/param.json", "{\"titleId\": \"" + id + "\"}");
    }

    // The library as these settings show it, on the console. Its FTP server
    // starts here, with the files the test gave it (ftp_.files), where ORION
    // found it last: it looks on no other port then.
    std::unique_ptr<app::Concept> show(const orion::LibraryPrefs &prefs = {})
    {
        if (has_ftp_ && ftp_.port() == 0)
        {
            ftp_.start();
            write(dir_ + "/ftp-port.txt", std::to_string(ftp_.port()) + "\n");
        }
        return LibraryScenes::show(prefs);
    }
    // A console that runs no FTP server, as most do: nobody answers where
    // ORION asks. Said before show().
    void without_ftp()
    {
        has_ftp_ = false;
        write(dir_ + "/ftp-port.txt", std::to_string(no_ftp_port_.port()) + "\n");
    }

    std::string helper_file(const std::string &helper) const
    {
        return app_ + "/assets/payloads/" + helper + ".elf";
    }
    // A RetroArch is installed (its files under retroarch_), with the core
    // that plays Amber Vault: a game for an emulator can be started.
    void install_retroarch()
    {
        retroarch_ = dir_ + "/retroarch";
        library::EmulatorApp app;
        app.key = "retroarch";
        app.name = "RetroArch";
        app.title_id = kRetroArch;
        app.root = retroarch_;
        app.starts_games = true;
        library_.emulator.apps.push_back(app);
        library::Core core;
        core.name = "mGBA";
        core.file = "mgba_libretro.so";
        core.databases = {"Nintendo - Game Boy Advance"};
        core.extensions = {"bin"};
        library_.emulator.cores.push_back(core);
        library_.emulator.systems[0].cores.push_back(core.file); // Amber Vault's system
        game("Amber Vault").launcher = kRetroArch;
    }
    // ORION's first frame, and the launch helper it sends then to ask how
    // full the drives are: from here on, a launch helper sent is a title
    // started, and starts() counts them. (Settings' Storage page asks for
    // the space again: a test that walks Settings tells a start by the
    // request the helper was left.) A test may open ORION more than once:
    // what the one before sent, for a start or for the drives, is not counted.
    void started(app::Concept &design)
    {
        const int before = console_.sent("orion-launcher");
        send(design, idle(), 0.0f);
        ASSERT_TRUE(until(design, [&]() { return console_.sent("orion-launcher") > before; }));
        opened_ = before + 1;
    }
    int starts() const
    {
        return console_.sent("orion-launcher") - opened_;
    }
    // The start is through: ORION would be closed by now. A test that looks at
    // it further has to wait for this, as presses do nothing while the start's
    // scene hides the library.
    void closes(app::Concept &design)
    {
        EXPECT_TRUE(until(design, [&]() { return context_.exit_requested; }));
        send(design, idle(), 0.5f);
    }
    // A file with this in it, its folders made.
    static void write(const std::string &path, const std::string &text)
    {
        std::filesystem::create_directories(std::filesystem::path(path).parent_path());
        ASSERT_TRUE(save::write_atomic(path, text).empty()) << path;
    }
    // A file of ORION's folder (dir_), or nothing when it is not there.
    std::string read(const std::string &name) const
    {
        std::string text;
        save::read_file(dir_ + "/" + name, &text, 4u << 20);
        return text;
    }
    // The lines of a text, without the empty ones.
    static std::vector<std::string> lines(const std::string &text)
    {
        std::vector<std::string> out;
        for (std::size_t start = 0; start < text.size();)
        {
            std::size_t end = text.find('\n', start);
            if (end == std::string::npos)
                end = text.size();
            if (end > start)
                out.push_back(text.substr(start, end - start));
            start = end + 1;
        }
        return out;
    }
    // The package go-between as a console runs it (payload/pkginstall): it
    // reads the job ORION wrote and leaves the system's answer to it, eight
    // hex digits ("00000000": taken). Other programs are taken and do nothing.
    void installer_answers(const std::string &code)
    {
        console_.set_loader(
            [dir = dir_, code](const std::string &program, int)
            {
                if (program.find("orion-pkginstall") == std::string::npos)
                    return 0;
                std::string job;
                save::read_file(dir + "/pkg-install.txt", &job, 4096);
                save::write_atomic(dir + "/pkg-install-result.txt",
                                   job.substr(0, job.find('\t')) + "\t" + code + "\n");
                return 0;
            });
    }
    // A PS5 title's metadata, as its param.json has it.
    static std::string param(const std::string &id, const std::string &name)
    {
        return R"({"titleId": ")" + id +
               R"(", "applicationCategoryType": 0, "localizedParameters": )"
               R"({"defaultLanguage": "en-US", "en-US": {"titleName": ")" +
               name + R"("}}})";
    }
    // ORION's helper has read what is installed (payload/playtime): these
    // titles, by ID and name, and no others.
    void helper_lists(const std::vector<std::pair<std::string, std::string>> &apps)
    {
        std::string index;
        for (const auto &[id, name] : apps)
        {
            write(dir_ + "/system-apps/" + id + "/param.json", param(id, name));
            index += id + "\n";
        }
        write(dir_ + "/system-apps/index.txt", index);
    }
    // What the app does between two frames (src/main.cpp) with what ORION
    // found: the games just installed and the system's titles join.
    void app_lists_them(app::Concept &design)
    {
        library::add_titles(library_, std::exchange(context_.installed_games, {}), "");
        if (std::exchange(context_.registered_changed, false))
            library::merge_registered(library_, read("registered.tsv"), dir_ + "/icons", kOwnId);
        ++library_.generation;
        send(design, idle(), 0.0f);
    }
    // Lets the design run until this is so: what a thread of ORION's brings
    // (a helper's answer, a list read, a file fetched) takes real time to
    // come, or none at all.
    template <typename Check> bool until(app::Concept &design, Check so)
    {
        for (int tries = 0; tries < 800 && !so(); ++tries)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            send(design, idle(), 0.05f);
        }
        return so();
    }
    // The same for what comes at once, not some seconds on: it has as much
    // real time, and next to none of the design's.
    template <typename Check> bool soon(app::Concept &design, Check so)
    {
        for (int tries = 0; tries < 250 && !so(); ++tries)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            send(design, idle(), 0.0f);
        }
        return so();
    }
    // What has not come by now is not on its way.
    void wait_a_while(app::Concept &design)
    {
        int frames = 0;
        until(design, [&]() { return ++frames > 60; });
    }
    // Until this cue has been played since listen().
    bool hears(app::Concept &design, audio::Cue cue)
    {
        return until(design, [&]() { return heard(cue); });
    }
    // One request to a server ORION runs on this console (its page for a
    // phone, a package for the installer), as a browser makes it: the whole
    // answer back, and what follows its headers.
    static std::string ask(int port, const std::string &request)
    {
        const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in to = {};
        to.sin_family = AF_INET;
        to.sin_port = htons(static_cast<std::uint16_t>(port));
        to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        EXPECT_EQ(::connect(fd, reinterpret_cast<const sockaddr *>(&to), sizeof(to)), 0)
            << "nothing listens on port " << port;
        ::send(fd, request.data(), request.size(), 0);
        ::shutdown(fd, SHUT_WR);
        std::string answer;
        char chunk[65536];
        for (;;)
        {
            const ssize_t got = ::recv(fd, chunk, sizeof(chunk), 0);
            if (got <= 0)
                break;
            answer.append(chunk, static_cast<std::size_t>(got));
        }
        ::close(fd);
        return answer;
    }
    static std::string body_of(const std::string &answer)
    {
        const std::size_t end = answer.find("\r\n\r\n");
        return end == std::string::npos ? std::string() : answer.substr(end + 4);
    }
    // ORION's page for a phone or PC (the key page), as a browser gets it.
    std::string page() const
    {
        return body_of(ask(library_.key_page_port, "GET / HTTP/1.1\r\n\r\n"));
    }
    // A form sent to it, as a browser sends it: the page that answers.
    std::string post(const std::string &path, const std::string &form) const
    {
        return body_of(ask(library_.key_page_port,
                           "POST " + path +
                               " HTTP/1.1\r\nContent-Type: application/x-www-form-urlencoded\r\n"
                               "Content-Length: " +
                               std::to_string(form.size()) + "\r\n\r\n" + form));
    }
    // The system's answer to the job ORION has left the go-between, written
    // as the go-between writes it: for a test that answers when it chooses.
    void answer_installer(const std::string &code)
    {
        const std::string job = read("pkg-install.txt");
        ASSERT_FALSE(job.empty()) << "ORION left no job for the installer";
        write(dir_ + "/pkg-install-result.txt", job.substr(0, job.find('\t')) + "\t" + code + "\n");
    }

    StandInConsole console_;
    FakeFtp ftp_;
    bool has_ftp_ = true;
    HeldPort no_ftp_port_;
    // Where ORION's own servers listen, and where it asks for ShadowMountPlus.
    HeldPort key_page_port_;
    HeldPort package_port_;
    HeldPort shadowmount_port_;
    int opened_ = 0;        // launch helpers sent by the time started() was done
    std::string app_;       // ORION's own folder
    std::string retroarch_; // RetroArch's, once install_retroarch() put it there
};

} // namespace hui::testing
