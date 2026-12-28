// ORION Media Center - Tests: games and packages installed off a network drive, on a console.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "console_scenes.hpp"

#include "core/i18n.hpp"
#include "core/save_file.hpp"
#include "orion/steamgriddb.hpp"
#include "orion/shares.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace
{

using hui::Action;
using hui::Direction;
using hui::audio::Cue;

// The packages on the drive: an add-on for each of two games the console
// has, and a game it has not.
constexpr const char *kNightPack = "Night Pack.pkg"; // Starfall Arcade's
constexpr const char *kSeeds = "Seeds.pkg";          // Glyph Garden's
constexpr const char *kKites = "Paper Kites.pkg";

// A network drive \\nas\games (a folder of the test's), kept in ORION's
// settings with its user and password, and a console with its own storage
// and one USB drive that is nearly full.
class ConsoleInstalls : public hui::testing::ConsoleScenes
{
  protected:
    void SetUp() override
    {
        ConsoleScenes::SetUp();
        nas_ = dir_ + "/nas";
        write(nas_ + "/Moon Garden/sce_sys/param.json", "{\"titleId\": \"PPSA90150\"}");
        write(nas_ + "/Moon Garden/eboot.bin", "the game");
        write(nas_ + "/Tidal Echo.ffpkg", std::string(5000, 'i'));
        write(nas_ + "/" + kNightPack, package("UP0000-PPSA90101_00-NIGHTPACK0000001"));
        write(nas_ + "/" + kSeeds, package("UP0000-PPSA90103_00-SEEDS00000000001"));
        write(nas_ + "/" + kKites, package("UP0000-PPSA90177_00-PAPERKITES000001"));
        write(nas_ + "/notes.txt", "nothing to install");
        console_.add_drive("nas", "games", nas_, "kit", "pw");
        std::vector<hui::orion::Share> shares;
        hui::orion::Share share;
        share.server = "nas";
        share.share = "games";
        share.user = "kit";
        const std::string id = hui::orion::add_share(shares, share).id;
        ASSERT_TRUE(hui::orion::save_shares(dir_, shares));
        ASSERT_TRUE(
            hui::orion::write_service_key(dir_, hui::orion::share_password_key(id), "pw").empty());
        // What the console has installed, as ORION's helper lists it.
        write(dir_ + "/system-apps/index.txt", "PPSA90101\nPPSA90103\n");
        write(dir_ + "/system-apps/PPSA90101/param.json",
              "{\"contentId\": \"UP0000-PPSA90101_00-STARFALLARCADE00\"}");
        write(dir_ + "/system-apps/PPSA90103/param.json",
              "{\"contentId\": \"UP0000-PPSA90103_00-GLYPHGARDEN00000\"}");
        // Its drives, and how full the helper last found them.
        library_.drives_root = dir_ + "/console";
        std::filesystem::create_directories(library_.drives_root + "/data");
        std::filesystem::create_directories(library_.drives_root + "/mnt/usb0");
        write(dir_ + "/drives-space.txt",
              "/data\t800000000000\t500000000000\n/mnt/usb0\t64000000000\t2000\n");
    }

    // A PS4 package's first bytes: its magic, and its content ID at 0x40.
    static std::string package(const std::string &content_id)
    {
        std::string bytes(4096, '\0');
        bytes.replace(0, 4,
                      "\x7f"
                      "CNT");
        bytes.replace(0x40, content_id.size(), content_id);
        return bytes;
    }
    // Settings, the drive's page, Install from this drive: the menu of what
    // the drive's top folder holds.
    void browse(hui::app::Concept &design)
    {
        open_drive(design);
        ASSERT_TRUE(says(design, "Install from this drive…")) << screen(design);
        to_setting(design, "PS5 games (folders, .ffpkg");
        send(design, press(Action::confirm), 0.0f);
        ASSERT_TRUE(listed(design, "Moon Garden/")) << screen(design);
    }
    // The page of a drive, the first one's or another's: their rows come
    // under Find drives, after the one that looks for games again (which
    // says how the last look went).
    void open_drive(hui::app::Concept &design, int number = 1)
    {
        to_setting(design, "The PCs and NAS drives sharing folders here");
        for (int row = 0; row < 1 + number; ++row)
            send(design, nav(Direction::down));
        send(design, press(Action::confirm));
    }
    // The menu open lists this once the drive has answered.
    bool listed(hui::app::Concept &design, const std::string &row)
    {
        for (int tries = 0; tries < 800; ++tries)
        {
            for (const MenuRow &one : menu_rows(design))
            {
                if (one.label == row)
                    return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            send(design, idle(), 0.05f);
        }
        return false;
    }
    // The job ORION left the go-between: its token, the address the package
    // is served at, and its name.
    std::vector<std::string> job() const
    {
        std::vector<std::string> fields;
        const std::string text = read("pkg-install.txt");
        for (std::size_t start = 0; start < text.size();)
        {
            std::size_t end = text.find_first_of("\t\n", start);
            if (end == std::string::npos)
                end = text.size();
            fields.push_back(text.substr(start, end - start));
            start = end + 1;
        }
        return fields;
    }
    // Whether anything listens on this port.
    static bool answers(int port)
    {
        const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in to = {};
        to.sin_family = AF_INET;
        to.sin_port = htons(static_cast<std::uint16_t>(port));
        to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        const bool there = ::connect(fd, reinterpret_cast<const sockaddr *>(&to), sizeof(to)) == 0;
        ::close(fd);
        return there;
    }
    // The console's installer reads the package from the address it was
    // given: all of it as one request, or a part ("bytes=0-99").
    static std::string fetch(const std::string &url, const std::string &part = {})
    {
        const std::size_t colon = url.rfind(':');
        const std::size_t slash = url.find('/', colon);
        const int port = std::atoi(url.substr(colon + 1, slash - colon - 1).c_str());
        return body_of(ask(port, "GET " + url.substr(slash) + " HTTP/1.1\r\nHost: 127.0.0.1\r\n" +
                                     (part.empty() ? "" : "Range: " + part + "\r\n") +
                                     "Connection: close\r\n\r\n"));
    }
    // The console's titles, as ORION wrote them down last, have that game.
    bool has_kites() const
    {
        return read("registered.tsv").find("PPSA90177") != std::string::npos;
    }
    // The installer took the package (ORION says so), then reads it.
    void installer_reads_it_whole(hui::app::Concept &design, const std::string &name)
    {
        listen();
        ASSERT_TRUE(wait_for(design, "The console is installing " + name)) << screen(design);
        reads_it_whole(name);
    }
    // The installer reads the package whole; then it is left alone for
    // longer than ORION waits before it calls it done. What ORION plays
    // from here on is listened for.
    void reads_it_whole(const std::string &name)
    {
        listen();
        const std::vector<std::string> asked = job();
        ASSERT_EQ(asked.size(), 3u);
        EXPECT_EQ(asked[2], name);
        std::string on_drive;
        hui::save::read_file(nas_ + "/" + name, &on_drive, 1u << 20);
        EXPECT_EQ(fetch(asked[1]), on_drive);
        console_.pass(21.0);
    }
    // A game's folder on the drive starts for the console's storage; the
    // library is in front again.
    void begin_installing(hui::app::Concept &design, const std::string &name)
    {
        browse(design);
        pick(design, name + "/");
        ASSERT_TRUE(listed(design, "Install " + name)) << screen(design);
        pick(design, "Install " + name);
        listen();
        pick(design, "The console's storage");
        EXPECT_TRUE(heard(Cue::select)) << screen(design);
        while (in_settings(design))
            send(design, press(Action::back));
    }
    // The same, until it is there.
    void install_game(hui::app::Concept &design, const std::string &name)
    {
        begin_installing(design, name);
        ASSERT_TRUE(hears(design, Cue::saved)) << screen(design);
    }
    // From here on a copy stands half way, some of the game written, while a
    // Hold on held_ lives. ORION can stop it there.
    void copies_stand_half_way()
    {
        console_.set_copier(
            [held = held_](const hui::sys::GameSource &, const std::string &into,
                           hui::sys::CopyProgress *progress, std::string *error)
            {
                write(into + "/eboot.bin", "half of it");
                while (held->load() && !progress->cancel.load())
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                if (progress->cancel.load())
                {
                    *error = "stopped";
                    return false;
                }
                write(into + "/sce_sys/param.json", param("PPSA90150", "Moon Garden"));
                return true;
            });
    }
    // The installer has taken this package from the drive's list, and has not
    // read any of it yet.
    void send_package(hui::app::Concept &design, const std::string &name)
    {
        browse(design);
        pick(design, name);
        ASSERT_TRUE(wait_for(design, "The console is installing " + name)) << screen(design);
    }
    // The PC sharing the drive goes to sleep, and is back.
    void drive_sleeps()
    {
        console_.remove_drive("nas", "games");
    }
    void drive_wakes()
    {
        console_.add_drive("nas", "games", nas_, "kit", "pw");
    }
    // Activity (L3) has this line, in as many as it takes.
    bool in_activity(hui::app::Concept &design, const std::string &line)
    {
        send(design, press(Action::l3));
        send(design, idle(), 0.5f);
        const bool there = shows_path(design, line, "");
        if (!there)
            ADD_FAILURE() << line << ": " << screen(design);
        send(design, press(Action::back));
        return there;
    }
    // The console's FTP server lists this app as installed.
    void installed_over_ftp(const std::string &id, const std::string &name)
    {
        ftp_.files["/user/app/" + id + "/app.pkg"] = "an app";
        ftp_.files["/user/appmeta/" + id + "/param.json"] = param(id, name);
    }
    // How often ORION has looked for what is installed: each look says in
    // its log how it went.
    std::size_t looks() const
    {
        return lines(read("registered.txt")).size();
    }
    // Until this is so, with no search for games asked for by anything before
    // it: one is, in the very frame an emulator goes or comes, and by other
    // things too (the drive that was looked through).
    template <typename Check> bool until_newly(hui::app::Concept &design, Check so)
    {
        return until(design,
                     [&]()
                     {
                         if (so())
                             return true;
                         context_.rescan_requested = false; // the app takes it
                         return false;
                     });
    }
    // On the console's storage, under the folder its homebrew goes in.
    std::string installed(const std::string &name) const
    {
        return library_.drives_root + "/data/homebrew/" + name;
    }

    std::string nas_; // the folder that is \\nas\games
    std::shared_ptr<std::atomic<bool>> held_ = std::make_shared<std::atomic<bool>>(false);
};

// The browser shows the drive's folders, then what can be installed: games
// by their size, packages by whether the console has them. Other files are
// left out.
TEST_F(ConsoleInstalls, TheDriveShowsWhatCanBeInstalled)
{
    auto design = show();
    browse(*design);
    EXPECT_EQ(menu_text(*design),
              std::string("\\\\nas\\games | Install all not installed (2) | Moon Garden/ | ") +
                  kNightPack + " | " + kKites + " | " + kSeeds + " | Tidal Echo.ffpkg");
    EXPECT_TRUE(shows(*design, "Not installed  ·  ")) << screen(*design);
    EXPECT_TRUE(shows(*design, "Its game is not here  ·  ")) << screen(*design);
    // Into the game's folder: it can be installed from there, and left.
    pick(*design, "Moon Garden/");
    ASSERT_TRUE(listed(*design, "Install Moon Garden")) << screen(*design);
    EXPECT_EQ(menu_text(*design),
              "\\\\nas\\games\\Moon Garden | Up one folder | Install Moon Garden");
    send(*design, press(Action::confirm)); // the first under the address is in focus
    EXPECT_TRUE(listed(*design, "Tidal Echo.ffpkg")) << screen(*design);
}

// The menu is headed by where one is. A drive that is a folder of a share
// starts in it, and had it there twice.
TEST_F(ConsoleInstalls, ADriveThatIsAFolderIsHeadedByItOnce)
{
    write(nas_ + "/shelf/ps5/Quiet Orbit/sce_sys/param.json", "{\"titleId\": \"PPSA90151\"}");
    std::vector<hui::orion::Share> shares = hui::orion::load_shares(dir_);
    shares.front().folder = "shelf/ps5";
    ASSERT_TRUE(hui::orion::save_shares(dir_, shares));
    auto design = show();
    open_drive(*design);
    to_setting(*design, "PS5 games (folders, .ffpkg");
    send(*design, press(Action::confirm), 0.0f);
    ASSERT_TRUE(listed(*design, "Quiet Orbit/")) << screen(*design);
    EXPECT_EQ(menu_text(*design), "\\\\nas\\games\\shelf\\ps5 | Up one folder | Quiet Orbit/");
    pick(*design, "Up one folder");
    ASSERT_TRUE(listed(*design, "ps5/")) << screen(*design);
    EXPECT_EQ(menu_text(*design), "\\\\nas\\games\\shelf | Up one folder | ps5/");
}

// Two updates of a game, their names longer than the menu is wide, differ at
// the end of them; and a folder deep in the drive is told by its end too.
TEST_F(ConsoleInstalls, LongNamesAreToldApart)
{
    const std::string deep = "from the shelf in the hall/consoles and handhelds/kept for a long "
                             "winter/updates and add-ons/Harbour Lights";
    const std::string name = "UP0001-PPSA90101_00-HARBOURLIGHTS000-HARBOUR-LIGHTS-AND-THE-LONG-"
                             "NIGHT-OVER-THE-BAY";
    for (const char *version : {"-A0104-V0100.pkg", "-A0105-V0100.pkg"})
        write(nas_ + "/" + deep + "/" + name + version,
              package("UP0000-PPSA90101_00-NIGHTPACK0000001"));
    std::vector<hui::orion::Share> shares = hui::orion::load_shares(dir_);
    shares.front().folder = deep;
    ASSERT_TRUE(hui::orion::save_shares(dir_, shares));
    auto design = show();
    open_drive(*design);
    to_setting(*design, "PS5 games (folders, .ffpkg");
    send(*design, press(Action::confirm), 0.0f);
    ASSERT_TRUE(listed(*design, "Up one folder")) << screen(*design);
    const std::string rows = menu_text(*design);
    EXPECT_TRUE(rows.starts_with("...")) << rows;
    EXPECT_NE(rows.find("\\Harbour Lights | Up one folder | "), std::string::npos) << rows;
    EXPECT_NE(rows.find("UP0001-PPSA90101"), std::string::npos) << rows;
    EXPECT_NE(rows.find("-A0104-V0100.pkg"), std::string::npos) << rows;
    EXPECT_NE(rows.find("-A0105-V0100.pkg"), std::string::npos) << rows;
}

// A drive that lets this user not in says so in the server's words.
TEST_F(ConsoleInstalls, ADriveThatRefusesSaysWhy)
{
    ASSERT_TRUE(
        hui::orion::write_service_key(
            dir_, hui::orion::share_password_key(hui::orion::load_shares(dir_)[0].id), "wrong")
            .empty());
    auto design = show();
    open_drive(*design);
    to_setting(*design, "PS5 games (folders, .ffpkg");
    send(*design, press(Action::confirm), 0.0f);
    EXPECT_TRUE(wait_for(*design, "Network drive: The user name or password is wrong"))
        << screen(*design);
}

// A drive that is slow to list its folder is gone back from and another one
// opened: the menu shows what that one holds. It showed the first one's
// folder under the second one's name, to be installed from where it is not.
TEST_F(ConsoleInstalls, TheFolderAskedForLastIsTheOneShown)
{
    write(dir_ + "/attic/Quiet Orbit/sce_sys/param.json", "{\"titleId\": \"PPSA90151\"}");
    console_.add_drive("nas", "attic", dir_ + "/attic", "kit", "pw");
    std::vector<hui::orion::Share> shares = hui::orion::load_shares(dir_);
    hui::orion::Share attic = shares.front();
    attic.share = "attic";
    const std::string id = hui::orion::add_share(shares, attic).id;
    ASSERT_TRUE(hui::orion::save_shares(dir_, shares));
    ASSERT_TRUE(
        hui::orion::write_service_key(dir_, hui::orion::share_password_key(id), "pw").empty());
    const auto held = std::make_shared<std::atomic<bool>>(false);
    console_.set_network_pace(
        [held](const std::string &asked)
        {
            while (asked == "\\\\nas\\games" && held->load())
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
        });
    auto design = show();
    hui::testing::Hold hold(held);
    open_drive(*design);
    to_setting(*design, "PS5 games (folders, .ffpkg");
    send(*design, press(Action::confirm), 0.0f);
    ASSERT_EQ(menu_text(*design), "Looking on the network drive…");
    send(*design, press(Action::back)); // the menu, and the drive's page
    send(*design, press(Action::back));
    open_drive(*design, 2);
    ASSERT_TRUE(says(*design, "\\\\nas\\attic")) << screen(*design);
    to_setting(*design, "PS5 games (folders, .ffpkg");
    send(*design, press(Action::confirm), 0.0f);
    hold.release();
    ASSERT_TRUE(listed(*design, "Quiet Orbit/")) << menu_text(*design);
    EXPECT_EQ(menu_text(*design), "\\\\nas\\attic | Quiet Orbit/");
}

// A package is not copied: ORION serves it from the drive, tells the
// console's installer where through the go-between, and calls it done once
// the installer has read all of it and let go.
TEST_F(ConsoleInstalls, APackageIsServedToTheConsolesInstaller)
{
    installer_answers("00000000");
    auto design = show();
    browse(*design);
    pick(*design, kNightPack);
    EXPECT_TRUE(played(Cue::select));
    EXPECT_FALSE(in_settings(*design)); // Settings made way for the status line
    installer_reads_it_whole(*design, kNightPack);
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    EXPECT_TRUE(shows(*design, std::string(kNightPack) + " went to the console whole"))
        << screen(*design);
    EXPECT_TRUE(until(*design, [&]() { return console_.sent("orion-pkginstall") == 1; }));
    EXPECT_FALSE(std::filesystem::exists(dir_ + "/pkg-install.txt")); // the go-between ends
    const std::string log = read("shares.txt");
    EXPECT_NE(log.find(std::string("package ") + kNightPack +
                       " (UP0000-PPSA90101_00-NIGHTPACK0000001): asked"),
              std::string::npos)
        << log;
    EXPECT_NE(log.find("package server: GET "), std::string::npos) << log;
    // The console lists it only at its next start: ORION counts it as in.
    browse(*design);
    EXPECT_NE(menu_text(*design).find("Install all not installed (1)"), std::string::npos)
        << menu_text(*design);
    EXPECT_TRUE(says(*design, "Installed")) << screen(*design);
    pick(*design, kNightPack);
    EXPECT_TRUE(played(Cue::error));
    EXPECT_TRUE(says(*design, std::string(kNightPack) + " is already installed"));
}

// The line at the library's top right ends at the margin and starts after
// ORION's own name: a long file name gives way there, not how far it is.
TEST_F(ConsoleInstalls, ALongFileNameLeavesHowFarItIs)
{
    std::string name = "Night Pack";
    for (int more = 0; more < 12; ++more)
        name += " and the Lanterns";
    name += ".pkg";
    write(nas_ + "/" + name, package("UP0000-PPSA90101_00-NIGHTPACK0000001"));
    installer_answers("00000000");
    auto design = show();
    browse(*design);
    for (const MenuRow &row : menu_rows(*design))
    {
        if (row.label.starts_with("Night Pack and")) // the menu cuts it too
        {
            pick(*design, row.label);
            break;
        }
    }
    ASSERT_TRUE(wait_for(*design, "The console is installing Night Pack and")) << screen(*design);
    send(*design, idle(), 7.0f); // the notes have been read
    int lines = 0;
    for (const Placed &one : placed(*design))
    {
        if (!one.text.starts_with("Sending Night Pack"))
            continue;
        ++lines;
        EXPECT_TRUE(one.text.ends_with("... to the console's installer  ·  0 MB of 0 MB"))
            << one.text;
        EXPECT_FLOAT_EQ(one.x, 1824.0f); // where it ends
        EXPECT_GT(one.x - fonts_.semibold.font->measure(one.text, 17.0f), 440.0f);
    }
    EXPECT_EQ(lines, 1) << screen(*design);
}

// The installer's refusal comes back with its code, and nothing is served
// any longer.
TEST_F(ConsoleInstalls, APackageTheInstallerRefusesSaysItsError)
{
    installer_answers("80990004");
    auto design = show();
    browse(*design);
    listen();
    pick(*design, kSeeds);
    ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design);
    EXPECT_TRUE(shows(*design, std::string("The console's installer refused ") + kSeeds +
                                   " (error 80990004)"))
        << screen(*design);
    EXPECT_FALSE(std::filesystem::exists(dir_ + "/pkg-install.txt"));
    EXPECT_NE(read("shares.txt").find("package server: nothing was asked for"), std::string::npos);
}

// No go-between, no answer: given up after half a minute. And an installer
// that took the package but stopped reading it is given up after ten.
TEST_F(ConsoleInstalls, APackageNobodyReadsIsGivenUp)
{
    auto design = show();
    browse(*design);
    pick(*design, kSeeds);
    EXPECT_TRUE(shows(*design, std::string("Asking the console's installer for ") + kSeeds))
        << screen(*design);
    send(*design, idle(), 29.0f);
    EXPECT_FALSE(says(*design, "The installer did not answer: is the ELF loader running?"));
    send(*design, idle(), 2.0f);
    EXPECT_TRUE(says(*design, "The installer did not answer: is the ELF loader running?"))
        << screen(*design);

    installer_answers("00000000");
    browse(*design);
    pick(*design, kSeeds);
    ASSERT_TRUE(wait_for(*design, std::string("The console is installing ") + kSeeds));
    console_.pass(599.0);
    send(*design, idle(), 1.0f);
    EXPECT_FALSE(shows(*design, "The installer stopped reading"));
    console_.pass(2.0);
    // Ten minutes went by in a moment here: the note before it is still up,
    // and is read first.
    EXPECT_TRUE(wait_for(*design, std::string("The installer stopped reading ") + kSeeds))
        << screen(*design);
}

// A PC that went to sleep half way says nothing, and a console waits more
// than a minute for it: the server is asking it as the package is given up.
// ORION goes on meanwhile, and the next package follows once that is over.
TEST_F(ConsoleInstalls, APcThatIsOffHoldsNothingUp)
{
    const auto held = std::make_shared<std::atomic<bool>>(false);
    const auto asked = std::make_shared<std::atomic<bool>>(false);
    console_.set_network_pace(
        [held, asked](const std::string &what)
        {
            while (what == std::string("\\\\nas\\games\\") + kSeeds && held->load())
            {
                asked->store(true);
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        });
    installer_answers("00000000");
    auto design = show();
    browse(*design);
    pick(*design, kSeeds);
    ASSERT_TRUE(wait_for(*design, std::string("The console is installing ") + kSeeds));
    browse(*design);
    pick(*design, kNightPack);
    EXPECT_TRUE(
        says(*design, std::string(kNightPack) + " waits its turn: Activity (L3) shows the queue"))
        << screen(*design);
    browse(*design); // the drive's list, read while its PC still answers
    hui::testing::Hold hold(held);
    std::thread installer([url = job().at(1)]() { fetch(url); });
    EXPECT_TRUE(until(*design, [&]() { return asked->load(); }));
    // An ORION that waits for the PC is let go of after a while.
    std::thread patience(
        [held]()
        {
            for (int tries = 0; tries < 2000 && held->load(); ++tries)
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            held->store(false);
        });
    console_.pass(601.0);
    EXPECT_TRUE(wait_for(*design, std::string("The installer stopped reading ") + kSeeds))
        << screen(*design);
    EXPECT_TRUE(held->load()) << "ORION stood still until the PC answered";
    // It is no longer being sent, and the other one waits for the server.
    EXPECT_FALSE(shows(*design, std::string("Sending ") + kSeeds)) << screen(*design);
    EXPECT_EQ(console_.sent("orion-pkginstall"), 1);
    // Nor does one that is chosen now hold ORION up.
    pick(*design, kKites);
    EXPECT_TRUE(
        says(*design, std::string(kKites) + " waits its turn: Activity (L3) shows the queue"))
        << screen(*design);
    EXPECT_TRUE(held->load()) << "ORION stood still until the PC answered";
    hold.release();
    patience.join();
    installer.join();
    for (const char *name : {kNightPack, kKites})
    {
        installer_reads_it_whole(*design, name);
        EXPECT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    }
}

// Apps ticked for removal while a package goes to the installer: the
// go-between does one thing at a time, so they wait for its end. They waited
// for ever, unless something else was removed later.
TEST_F(ConsoleInstalls, AppsToRemoveWaitForThePackage)
{
    for (const char *name : {"Ciel Ouvert", "Glyph Garden"})
        game(name).source = hui::library::Source::installed;
    installer_answers("00000000");
    auto design = show();
    send(*design, idle(), 0.1f);
    const int all = on_bar(*design, "All");
    browse(*design);
    pick(*design, kKites);
    ASSERT_TRUE(wait_for(*design, std::string("The console is installing ") + kKites));
    choose(*design, "Select several…"); // the first title
    send(*design, nav(Direction::right));
    send(*design, press(Action::confirm)); // and the second
    send(*design, press(Action::menu));
    pick(*design, "Delete…");
    hold_delete(*design);
    EXPECT_TRUE(wait_for(*design, "2 apps to uninstall")) << screen(*design);
    send(*design, idle(), 2.0f);
    EXPECT_EQ(console_.sent("orion-pkginstall"), 1);
    EXPECT_EQ(on_bar(*design, "All"), all);
    reads_it_whole(kKites);
    EXPECT_TRUE(until(*design, [&]() { return on_bar(*design, "All") == all - 2; }))
        << screen(*design);
    EXPECT_EQ(console_.sent("orion-pkginstall"), 3);
}

// One app removed meanwhile waits as well, as its note says. And a package
// chosen while the system removes an app waits for that: both are asked for
// in one file, and the second would take the first one's away.
TEST_F(ConsoleInstalls, AnAppAndAPackageTakeTurns)
{
    game("Ciel Ouvert").source = hui::library::Source::installed;
    installer_answers("00000000");
    auto design = show();
    send(*design, idle(), 0.1f);
    const int all = on_bar(*design, "All");
    browse(*design);
    pick(*design, kKites);
    ASSERT_TRUE(wait_for(*design, std::string("The console is installing ") + kKites));
    const auto remove = [&]()
    {
        choose(*design, "Remove…");
        pick(*design, "Delete from the console…");
        hold_delete(*design);
    };
    for (int times = 0; times < 2; ++times) // asked for again, it goes once
    {
        remove();
        EXPECT_TRUE(wait_for(*design, "Ciel Ouvert waits its turn: Activity (L3) shows the queue"))
            << screen(*design);
        EXPECT_TRUE(heard(Cue::select));
        send(*design, idle(), 6.0f);
    }
    send(*design, press(Action::l3));
    EXPECT_TRUE(says(*design, "Uninstall Ciel Ouvert")) << screen(*design);
    send(*design, press(Action::back));
    EXPECT_EQ(console_.sent("orion-pkginstall"), 1);
    browse(*design);              // now: the system has half a minute to answer a removal
    console_.set_loader(nullptr); // from here on the test answers
    reads_it_whole(kKites);
    ASSERT_TRUE(until(*design, [&]() { return console_.sent("orion-pkginstall") == 2; }));
    EXPECT_NE(read("pkg-install.txt").find("\tuninstall:PPSA90108\t"), std::string::npos);
    // The package's server has ended: the app alone is in the way.
    ASSERT_TRUE(until(*design, [&]() { return !answers(library_.package_port); }));
    pick(*design, kSeeds);
    EXPECT_TRUE(
        says(*design, std::string(kSeeds) + " waits its turn: Activity (L3) shows the queue"))
        << screen(*design);
    remove(); // and once more while the system is at it
    EXPECT_TRUE(shows(*design, "Asking the console to uninstall Ciel Ouvert")) << screen(*design);
    EXPECT_FALSE(shows(*design, "Ciel Ouvert waits")) << screen(*design);
    EXPECT_NE(read("pkg-install.txt").find("\tuninstall:PPSA90108\t"), std::string::npos);
    answer_installer("00000000");
    ASSERT_TRUE(until(*design, [&]() { return console_.sent("orion-pkginstall") == 3; }));
    EXPECT_EQ(on_bar(*design, "All"), all - 1);
    EXPECT_EQ(job().at(2), kSeeds) << "the app is gone: nothing is left to ask for";
}

// A folder's packages that are not in yet go one after another: the first
// now, the rest when the installer has let go of the one before.
TEST_F(ConsoleInstalls, AFoldersPackagesWaitTheirTurn)
{
    auto design = show();
    browse(*design);
    pick(*design, "Install all not installed (2)");
    EXPECT_TRUE(played(Cue::select));
    EXPECT_TRUE(says(*design, "2 packages queued: Activity (L3) shows them")) << screen(*design);
    // By name, as the drive lists them: the Night Pack first, and only it.
    ASSERT_EQ(job().size(), 3u);
    EXPECT_EQ(job()[2], kNightPack);
    ASSERT_TRUE(until(*design, [&]() { return console_.sent("orion-pkginstall") == 1; }));
    answer_installer("00000000");
    ASSERT_TRUE(wait_for(*design, std::string("The console is installing ") + kNightPack));
    // While it is going the browser says so, and takes neither twice.
    browse(*design);
    EXPECT_TRUE(says(*design, "Installing")) << screen(*design);
    EXPECT_TRUE(says(*design, "Waiting to install")) << screen(*design);
    pick(*design, kSeeds);
    EXPECT_TRUE(played(Cue::error));
    EXPECT_TRUE(says(*design, std::string(kSeeds) + " is already on its way to the installer"))
        << screen(*design);
    // A third waits behind them.
    send(*design, idle(), 5.5f);
    browse(*design);
    pick(*design, kKites);
    EXPECT_TRUE(played(Cue::select));
    EXPECT_TRUE(
        says(*design, std::string(kKites) + " waits its turn: Activity (L3) shows the queue"))
        << screen(*design);
    EXPECT_EQ(console_.sent("orion-pkginstall"), 1);
    // The first is read whole and let go of: the next starts by itself, and
    // the one after it.
    installer_answers("00000000");
    reads_it_whole(kNightPack);
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    installer_reads_it_whole(*design, kSeeds);
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    installer_reads_it_whole(*design, kKites);
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    EXPECT_TRUE(until(*design, [&]() { return console_.sent("orion-pkginstall") == 3; }));
    const std::string log = read("shares.txt");
    for (const char *name : {kNightPack, kSeeds, kKites})
        EXPECT_NE(log.find(std::string(name) + " went to the console whole"), std::string::npos)
            << name;
}

// A game's folder is copied to the drive the player picks, into the folder
// ShadowMountPlus looks in, and the app is told where it is.
TEST_F(ConsoleInstalls, AGamesFolderIsCopiedToTheDriveChosen)
{
    auto design = show();
    browse(*design);
    pick(*design, "Moon Garden/");
    ASSERT_TRUE(listed(*design, "Install Moon Garden")) << screen(*design);
    pick(*design, "Install Moon Garden");
    EXPECT_EQ(menu_text(*design), "Install Moon Garden to | The console's storage | USB drive 1");
    EXPECT_TRUE(says(*design, "500 GB free")) << screen(*design);
    context_.rescan_requested = false; // the drive's own games, as ORION opened
    listen();
    pick(*design, "The console's storage");
    EXPECT_TRUE(heard(Cue::select));
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    EXPECT_TRUE(says(*design, "Installed Moon Garden")) << screen(*design);
    EXPECT_TRUE(std::filesystem::exists(installed("Moon Garden/sce_sys/param.json")));
    EXPECT_TRUE(std::filesystem::exists(installed("Moon Garden/eboot.bin")));
    EXPECT_FALSE(std::filesystem::exists(library_.drives_root + "/data/.orion-install"));
    EXPECT_EQ(context_.installed_games, std::vector<std::string>{installed("Moon Garden")});
    EXPECT_FALSE(context_.rescan_requested) << "no emulator's games came of it";
    EXPECT_NE(read("shares.txt").find("install Moon Garden: into " + installed("Moon Garden")),
              std::string::npos);

    // Again: it is in the way, and nothing is written over it.
    send(*design, idle(), 5.5f);
    browse(*design);
    pick(*design, "Moon Garden/");
    ASSERT_TRUE(listed(*design, "Install Moon Garden")) << screen(*design);
    pick(*design, "Install Moon Garden");
    listen();
    pick(*design, "The console's storage");
    ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design);
    EXPECT_TRUE(shows(*design, "Moon Garden is already there:")) << screen(*design);
}

// The game is in the library at once: it was there the next time ORION was
// opened. The system takes a moment longer to have it. Started before that,
// ORION says so, where it closed for a start the system refuses; and it asks
// the system until the game is there, and no longer.
TEST_F(ConsoleInstalls, AnInstalledGameIsListedAtOnceAndStartsOnceTheConsoleHasIt)
{
    write(nas_ + "/Autumn Quay/sce_sys/param.json", param("PPSA90151", "Autumn Quay"));
    auto design = show();
    started(*design);
    send(*design, idle(), 6.0f); // the helper's list as ORION opens
    ASSERT_TRUE(until(*design, [&]() { return console_.sent("orion-playtime") == 1; }));
    const int all = on_bar(*design, "All");
    install_game(*design, "Autumn Quay");
    app_lists_them(*design);
    EXPECT_EQ(on_bar(*design, "All"), all + 1);
    EXPECT_EQ(game("Autumn Quay").path, installed("Autumn Quay"));

    // The first by its name: beside the one in focus.
    const auto start = [&]()
    {
        listen();
        send(*design, press(Action::confirm), 0.0f);
        return read("launch-request.txt").find("PPSA90151") != std::string::npos;
    };
    send(*design, nav(Direction::left));
    EXPECT_FALSE(start());
    EXPECT_TRUE(heard(Cue::error));
    EXPECT_TRUE(says(*design, "The console is still adding Autumn Quay: try again in a few "
                              "seconds"))
        << screen(*design);

    // It is asked for: not there yet, and then it is.
    ASSERT_TRUE(until(*design, [&]() { return console_.sent("orion-playtime") == 2; }));
    EXPECT_FALSE(start());
    ASSERT_TRUE(until(*design, [&]() { return console_.sent("orion-playtime") == 3; }));
    helper_lists({{"PPSA90101", "Starfall Arcade"}, {"PPSA90151", "Autumn Quay"}});
    // Well before it would be tried whatever the system says.
    bool starts = false;
    for (int tries = 0; tries < 200 && !starts; ++tries)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        send(*design, idle(), 0.05f);
        starts = start();
    }
    EXPECT_TRUE(starts) << screen(*design);
}

// Nor is it asked for once the system has it.
TEST_F(ConsoleInstalls, WhatTheConsoleHasIsNotAskedForAgain)
{
    write(nas_ + "/Autumn Quay/sce_sys/param.json", param("PPSA90151", "Autumn Quay"));
    auto design = show();
    started(*design);
    send(*design, idle(), 6.0f);
    ASSERT_TRUE(until(*design, [&]() { return console_.sent("orion-playtime") == 1; }));
    install_game(*design, "Autumn Quay");
    ASSERT_TRUE(until(*design, [&]() { return console_.sent("orion-playtime") == 2; }));
    helper_lists({{"PPSA90151", "Autumn Quay"}});
    ASSERT_TRUE(until(*design, [&]()
                      { return read("registered.tsv").find("PPSA90151") != std::string::npos; }));
    wait_a_while(*design); // the look that found it has ended, and ORION has seen that
    for (int second = 0; second < 120; ++second)
        send(*design, idle(), 1.0f);
    EXPECT_EQ(console_.sent("orion-playtime"), 2);
}

// An image has no pictures or music ORION can read: the system is asked for
// them once it has the game. Asked as the game joined the library, it said that
// it had none, and that answer holds for half a day.
TEST_F(ConsoleInstalls, AnImagesPicturesAreAskedForOnceTheConsoleHasTheGame)
{
    const std::string id = "PPSA90152";
    const std::string image = id + "-Autumn Pond.ffpkg";
    write(nas_ + "/" + image, std::string(5000, 'i'));
    auto design = show();
    started(*design);
    send(*design, idle(), 6.0f);
    ASSERT_TRUE(until(*design, [&]() { return console_.sent("orion-playtime") == 1; }));
    std::remove((dir_ + "/system-want.txt").c_str()); // the payload has read it
    browse(*design);
    pick(*design, image);
    listen();
    pick(*design, "The console's storage");
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    while (in_settings(*design))
        send(*design, press(Action::back));
    app_lists_them(*design);
    send(*design, nav(Direction::left)); // the first by its name, beside the one in focus
    ASSERT_TRUE(says(*design, "Autumn Pond")) << screen(*design);
    for (int second = 0; second < 40; ++second) // longer than a start waits for the system
        send(*design, idle(), 1.0f);
    wait_a_while(*design);
    EXPECT_FALSE(std::filesystem::exists(dir_ + "/backdrops/" + id + ".none"));
    EXPECT_FALSE(std::filesystem::exists(dir_ + "/sounds/" + id + ".none"));
    EXPECT_EQ(read("system-want.txt").find(id), std::string::npos);

    // It has the game now, and its picture and music.
    ftp_.stop();
    ftp_.files["/user/appmeta/" + id + "/pic0.png"] = "a background";
    ftp_.files["/user/appmeta/" + id + "/snd0.at9"] = "a tune";
    ftp_.start();
    write(dir_ + "/ftp-port.txt", std::to_string(ftp_.port()) + "\n");
    helper_lists({{id, "Autumn Pond"}});
    const std::string background = dir_ + "/backdrops/" + id + ".png";
    ASSERT_TRUE(until(*design, [&]() { return std::filesystem::exists(background); }));
    ASSERT_TRUE(until(*design, [&]() { return !context_.title_music.empty(); }));
    EXPECT_EQ(context_.title_music, dir_ + "/sounds/" + id + ".at9");
    // The payload goes out for them too: there may be no FTP server.
    const std::vector<std::string> wanted = lines(read("system-want.txt"));
    EXPECT_EQ(std::count(wanted.begin(), wanted.end(), "pic0 " + id), 1);
    EXPECT_EQ(std::count(wanted.begin(), wanted.end(), "snd0 " + id), 1);
}

// Where the system does not say what it has (no ELF loader, no FTP server),
// the game is tried once it has had the time to be added.
TEST_F(ConsoleInstalls, AStartIsTriedOnceTheConsoleHasHadTime)
{
    write(nas_ + "/Autumn Quay/sce_sys/param.json", param("PPSA90151", "Autumn Quay"));
    console_.set_loader([](const std::string &, int) { return ECONNREFUSED; });
    auto design = show();
    send(*design, idle(), 0.1f);
    install_game(*design, "Autumn Quay");
    app_lists_them(*design);
    send(*design, nav(Direction::left));
    send(*design, idle(), 25.0f);
    listen();
    send(*design, press(Action::confirm));
    EXPECT_TRUE(shows(*design, "The console is still adding Autumn Quay")) << screen(*design);
    send(*design, idle(), 6.0f);
    console_.set_loader(nullptr);
    send(*design, press(Action::confirm));
    EXPECT_NE(read("launch-request.txt").find("PPSA90151"), std::string::npos) << screen(*design);
}

// ShadowMountPlus told in its config.ini to look elsewhere: a game copied to
// `homebrew` was one it never found. It goes where it is looked for, and a
// drive it does not look on is not offered.
TEST_F(ConsoleInstalls, AGameGoesWhereShadowMountPlusLooks)
{
    library_.roots = {"/data/games/ps5", "/data/homebrew"};
    auto design = show();
    started(*design);
    install_game(*design, "Moon Garden");
    EXPECT_EQ(context_.installed_games,
              std::vector<std::string>{dir_ + "/console/data/games/ps5/Moon Garden"});
    EXPECT_FALSE(std::filesystem::exists(installed("Moon Garden")));
}

// The free space over the covers is what there is after an installation, not
// what there was when ORION opened.
TEST_F(ConsoleInstalls, TheFreeSpaceFollowsAnInstallation)
{
    auto design = show();
    started(*design);
    EXPECT_TRUE(shows(*design, "The console's storage: 500 GB free of 800 GB")) << screen(*design);
    install_game(*design, "Moon Garden");
    // (Settings, on the way to the drive, asked once too.) It is asked for
    // at once, not only when the console's titles are looked for again.
    ASSERT_TRUE(soon(*design, [&]() { return starts() == 2; }));
    // The drive's own games were looked for as ORION opened, and the line
    // over the covers would tell of that.
    context_.rescan_requested = false;
    write(dir_ + "/drives-space.txt", "/data\t800000000000\t440000000000\n");
    EXPECT_TRUE(wait_for(*design, "The console's storage: 440 GB free of 800 GB"))
        << screen(*design);
}

// A game installed as a package is in no folder ORION reads: it was in the
// library the next time ORION was opened. The console goes on installing it
// for a while after the last byte was read, and is asked until it has it.
TEST_F(ConsoleInstalls, AGameFromAPackageJoinsOnceTheConsoleHasIt)
{
    installer_answers("00000000");
    auto design = show();
    started(*design);
    send(*design, idle(), 6.0f);
    ASSERT_TRUE(until(*design, [&]() { return console_.sent("orion-playtime") == 1; }));
    const int all = on_bar(*design, "All");
    browse(*design);
    pick(*design, kKites);
    installer_reads_it_whole(*design, kKites);
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    for (int look = 2; look < 5; ++look)
        ASSERT_TRUE(until(*design, [&]() { return console_.sent("orion-playtime") == look; }));
    EXPECT_EQ(on_bar(*design, "All"), all);
    context_.registered_changed = false;
    helper_lists({{"PPSA90101", "Starfall Arcade"}, {"PPSA90177", "Paper Kites"}});
    ASSERT_TRUE(until(*design, [&]() { return context_.registered_changed && has_kites(); }));
    app_lists_them(*design);
    EXPECT_EQ(on_bar(*design, "All"), all + 1);
    EXPECT_EQ(game("Paper Kites").source, hui::library::Source::installed);
}

// An app uninstalled here is out of what ORION keeps of the installed ones:
// the next time ORION opened, it was listed again. And its package, still on
// the drive, was refused as installed. Once it is in again, the app is back.
TEST_F(ConsoleInstalls, AnUninstalledAppIsForgottenAndCanBeInstalledAgain)
{
    constexpr const char *kCiel = "Ciel Ouvert.pkg";
    write(nas_ + "/" + kCiel, package("UP0000-PPSA90108_00-CIELOUVERT000000"));
    game("Ciel Ouvert").source = hui::library::Source::installed;
    helper_lists({{"PPSA90101", "Starfall Arcade"}, {"PPSA90108", "Ciel Ouvert"}});
    write(dir_ + "/system-apps/PPSA90108/param.json",
          "{\"contentId\": \"UP0000-PPSA90108_00-CIELOUVERT000000\", " +
              param("PPSA90108", "Ciel Ouvert").substr(1));
    write(dir_ + "/system-apps/addcont.txt", "PPSA90108\tNIGHTPACK0000001\n");
    installer_answers("00000000");
    auto design = show();
    started(*design);
    send(*design, idle(), 6.0f);
    ASSERT_TRUE(until(*design, [&]()
                      { return read("registered.tsv").find("PPSA90108") != std::string::npos; }));
    const int all = on_bar(*design, "All");
    browse(*design);
    pick(*design, kCiel);
    EXPECT_TRUE(says(*design, "Ciel Ouvert.pkg is already installed")) << screen(*design);
    while (in_settings(*design))
        send(*design, press(Action::back));

    choose(*design, "Remove…");
    pick(*design, "Delete from the console…");
    hold_delete(*design);
    ASSERT_TRUE(until(*design, [&]() { return on_bar(*design, "All") == all - 1; }))
        << screen(*design);
    EXPECT_EQ(read("system-apps/index.txt"), "PPSA90101\n");
    EXPECT_EQ(read("system-apps/addcont.txt"), "");
    EXPECT_EQ(read("registered.tsv").find("PPSA90108"), std::string::npos);

    browse(*design);
    pick(*design, kCiel);
    installer_reads_it_whole(*design, kCiel);
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    EXPECT_EQ(on_bar(*design, "All"), all - 1);
    const int sent = console_.sent("orion-playtime");
    ASSERT_TRUE(until(*design, [&]() { return console_.sent("orion-playtime") == sent + 1; }));
    helper_lists({{"PPSA90101", "Starfall Arcade"}, {"PPSA90108", "Ciel Ouvert"}});
    EXPECT_TRUE(until(*design, [&]() { return on_bar(*design, "All") == all; })) << screen(*design);
}

// The games of an emulator go with it: they stayed until ORION was opened
// again, and none of them could start. They come back with it.
TEST_F(ConsoleInstalls, AnUninstalledEmulatorTakesItsGamesWithIt)
{
    constexpr const char *kEmulator = "PPSA90108";
    constexpr const char *kPackage = "Emulator.pkg";
    write(nas_ + "/" + kPackage, package("UP0000-PPSA90108_00-CIELOUVERT000000"));
    hui::library::Title &title = game("Ciel Ouvert");
    title.source = hui::library::Source::installed;
    title.name = "Aqua Porpoise"; // a name emulator_key() knows; first on the shelf
    helper_lists({{"PPSA90101", "Starfall Arcade"}, {kEmulator, title.name}});
    write(dir_ + "/system-apps/PPSA90108/param.json",
          "{\"contentId\": \"UP0000-PPSA90108_00-CIELOUVERT000000\", " +
              param(kEmulator, title.name).substr(1));
    installer_answers("00000000");
    auto design = show();
    started(*design);
    ASSERT_TRUE(until(*design, [&]()
                      { return read("registered.tsv").find(kEmulator) != std::string::npos; }));
    send(*design, idle(), 1.0f);
    EXPECT_TRUE(context_.apps_gone.empty());
    choose(*design, "Remove…");
    pick(*design, "Delete from the console…");
    hold_delete(*design);
    ASSERT_TRUE(until_newly(*design, [&]() { return !context_.apps_gone.empty(); }))
        << screen(*design);
    EXPECT_EQ(context_.apps_gone, (std::unordered_set<std::string>{kEmulator}));
    EXPECT_TRUE(context_.rescan_requested);

    browse(*design);
    pick(*design, kPackage);
    installer_reads_it_whole(*design, kPackage);
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    const int sent = console_.sent("orion-playtime");
    ASSERT_TRUE(until(*design, [&]() { return console_.sent("orion-playtime") == sent + 1; }));
    helper_lists({{"PPSA90101", "Starfall Arcade"}, {kEmulator, title.name}});
    ASSERT_TRUE(until_newly(*design, [&]() { return context_.apps_gone.empty(); }))
        << screen(*design);
    EXPECT_TRUE(context_.rescan_requested);
}

// The same for one that is a folder: deleted by ShadowMountPlus while ORION
// was closed, then copied from the drive again. It is back on its tabs, and
// its games are looked for.
TEST_F(ConsoleInstalls, AnEmulatorCopiedBackIsListedWithItsGames)
{
    constexpr const char *kEmulator = "PPSA90108";
    constexpr const char *kName = "Aqua Porpoise"; // one emulator_key() knows
    game("Ciel Ouvert").name = kName;
    write(nas_ + "/" + kName + "/sce_sys/param.json", param(kEmulator, kName));
    write(library_.self_path + "/remove-result.txt", std::string("erase 1 ") + kEmulator + "\t\n");
    auto design = show();
    started(*design);
    EXPECT_EQ(context_.apps_gone, (std::unordered_set<std::string>{kEmulator}));
    const int all = on_bar(*design, "All");
    begin_installing(*design, kName);
    ASSERT_TRUE(until_newly(*design, [&]() { return context_.apps_gone.empty(); }))
        << screen(*design);
    EXPECT_TRUE(context_.rescan_requested);
    EXPECT_EQ(on_bar(*design, "All"), all + 1);
}

// What a package brought counted as installed until ORION was opened again,
// also once it had been uninstalled: its package was refused.
TEST_F(ConsoleInstalls, WhatAPackageBroughtCanGoAndComeAgain)
{
    installer_answers("00000000");
    auto design = show();
    started(*design);
    send(*design, idle(), 6.0f);
    ASSERT_TRUE(until(*design, [&]() { return console_.sent("orion-playtime") == 1; }));
    browse(*design);
    pick(*design, kKites);
    installer_reads_it_whole(*design, kKites);
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    while (in_settings(*design))
        send(*design, press(Action::back));
    context_.registered_changed = false;
    ASSERT_TRUE(until(*design, [&]() { return console_.sent("orion-playtime") == 2; }));
    helper_lists({{"PPSA90101", "Starfall Arcade"}, {"PPSA90177", "Autumn Kites"}});
    // The look before this one may have news of its own, and tell it now.
    ASSERT_TRUE(until(*design, [&]() { return context_.registered_changed && has_kites(); }));
    app_lists_them(*design);
    const int all = on_bar(*design, "All");

    send(*design, nav(Direction::left)); // the first by its name
    choose(*design, "Remove…");
    pick(*design, "Delete from the console…");
    ASSERT_TRUE(mentions(*design, "Autumn Kites")) << screen(*design);
    hold_delete(*design);
    ASSERT_TRUE(until(*design, [&]() { return on_bar(*design, "All") == all - 1; }))
        << screen(*design);
    browse(*design);
    pick(*design, kKites);
    installer_reads_it_whole(*design, kKites);
}

// The helper lists what is installed in the moment an uninstall is answered.
// What is new in its list joins all the same; what ORION itself takes out of
// that list is no news; and there is more room now, which is asked for.
TEST_F(ConsoleInstalls, AnAppListedAsAnotherGoesJoins)
{
    game("Ciel Ouvert").source = hui::library::Source::installed;
    helper_lists({{"PPSA90101", "Starfall Arcade"}, {"PPSA90108", "Ciel Ouvert"}});
    auto design = show();
    started(*design);
    send(*design, idle(), 6.0f);
    const auto kept = [&](const char *id)
    { return read("registered.tsv").find(id) != std::string::npos; };
    ASSERT_TRUE(until(*design, [&]() { return kept("PPSA90108"); }));
    wait_a_while(*design);
    const std::size_t looked = looks();
    choose(*design, "Remove…");
    pick(*design, "Delete from the console…");
    hold_delete(*design);
    ASSERT_TRUE(until(*design, [&]() { return !read("pkg-install.txt").empty(); }));
    EXPECT_EQ(starts(), 0);
    helper_lists({{"PPSA90101", "Starfall Arcade"},
                  {"PPSA90108", "Ciel Ouvert"},
                  {"PPSA90177", "Paper Kites"}});
    answer_installer("00000000");
    EXPECT_TRUE(until(*design, [&]() { return kept("PPSA90177"); }));
    EXPECT_FALSE(kept("PPSA90108"));
    wait_a_while(*design);
    EXPECT_EQ(looks(), looked + 1);
    EXPECT_EQ(starts(), 1);
}

// The console's titles are being read while one of them is uninstalled. That
// look has it still and writes it down once more, so the next ORION listed
// an app that was gone. Another one follows it.
TEST_F(ConsoleInstalls, ALookUnderWayDoesNotBringAnAppBack)
{
    constexpr const char *kCiel = "PPSA90108";
    game("Ciel Ouvert").source = hui::library::Source::installed;
    installed_over_ftp("PPSA90101", "Starfall Arcade");
    installed_over_ftp(kCiel, "Ciel Ouvert");
    installed_over_ftp("PPSA90177", "Paper Kites"); // asked about last
    ftp_.stands_at = "/user/appmeta/PPSA90177/param.json";
    ftp_.held = held_;
    installer_answers("00000000");
    auto design = show();
    started(*design);
    send(*design, idle(), 6.0f);
    const auto kept = [&]() { return read("registered.tsv").find(kCiel) != std::string::npos; };
    ASSERT_TRUE(until(*design, kept));
    wait_a_while(*design);
    const std::size_t looked = looks();
    const int all = on_bar(*design, "All");

    hui::testing::Hold hold(held_);
    helper_lists({{"PPSA90101", "Starfall Arcade"}, {kCiel, "Ciel Ouvert"}});
    ASSERT_TRUE(until(*design, [&]() { return ftp_.standing.load(); }));
    choose(*design, "Remove…");
    pick(*design, "Delete from the console…");
    hold_delete(*design);
    ASSERT_TRUE(until(*design, [&]() { return on_bar(*design, "All") == all - 1; }))
        << screen(*design);
    EXPECT_FALSE(kept());
    ftp_.files.erase(std::string("/user/app/") + kCiel + "/app.pkg");
    ftp_.files.erase(std::string("/user/appmeta/") + kCiel + "/param.json");
    hold.release();
    EXPECT_TRUE(until(*design, [&]() { return looks() == looked + 2 && !kept(); }));
    EXPECT_EQ(on_bar(*design, "All"), all - 1);
}

// An app that is put in anew from the home screen is not there for a moment,
// and a look had just read that. Where another is to follow it does not
// count: the app went from its tab, and was back a moment later.
TEST_F(ConsoleInstalls, WhatAnOlderLookMissedStays)
{
    game("Ciel Ouvert").source = hui::library::Source::installed;
    installed_over_ftp("PPSA90101", "Starfall Arcade");
    installed_over_ftp("PPSA90177", "Paper Kites");
    ftp_.stands_at = "/user/appmeta/PPSA90177/param.json";
    ftp_.held = held_;
    auto design = show();
    started(*design);
    send(*design, idle(), 6.0f);
    ASSERT_TRUE(until(*design, [&]() { return looks() == 1; }));
    wait_a_while(*design);
    const int all = on_bar(*design, "All");

    hui::testing::Hold hold(held_);
    helper_lists({{"PPSA90101", "Starfall Arcade"}});
    ASSERT_TRUE(until(*design, [&]() { return ftp_.standing.load(); }));
    installed_over_ftp("PPSA90108", "Ciel Ouvert");
    helper_lists({{"PPSA90101", "Starfall Arcade"}}); // again: a look is to follow
    send(*design, idle(), 1.0f);
    hold.release();
    bool there = true;
    const auto stays = [&]() { return there = there && on_bar(*design, "All") == all; };
    ASSERT_TRUE(until(*design, [&]() { return !stays() || looks() == 3; }));
    for (int frame = 0; frame < 60 && stays(); ++frame)
        send(*design, idle(), 0.0f);
    EXPECT_TRUE(there) << screen(*design);
}

// What the helper listed for an earlier ORION says nothing of what has been
// installed since. With no ELF loader now, the apps that are not on that
// list stay.
TEST_F(ConsoleInstalls, AnOldListTakesNoAppAway)
{
    game("Ciel Ouvert").source = hui::library::Source::installed;
    console_.set_loader([](const std::string &, int) { return ECONNREFUSED; });
    installed_over_ftp("PPSA90103", "Glyph Garden"); // one the look does find
    auto design = show();
    ASSERT_TRUE(until(*design, [&]() { return looks() == 1; })); // the one of the start
    const int all = on_bar(*design, "All");
    install_game(*design, "Moon Garden");
    ASSERT_TRUE(until(*design, [&]() { return looks() == 2; }));
    wait_a_while(*design);
    EXPECT_NE(read("registered.tsv").find("PPSA90103"), std::string::npos);
    EXPECT_EQ(on_bar(*design, "All"), all);
}

// What has ended since ORION opened is kept in Activity, how each of them
// went with it, and read in the language chosen since.
TEST_F(ConsoleInstalls, WhatEndedIsSaidInTheLanguageChosen)
{
    using hui::i18n::tr;
    using hui::i18n::trf;
    library_.themes_dir = std::string(HUI_SOURCE_DIR) + "/assets/themes"; // languages beside them
    auto design = show();
    const auto install = [&](const std::string &package)
    {
        send(*design, idle(), 5.5f); // the note before it has been read
        browse(*design);
        listen();
        pick(*design, package);
    };
    installer_answers("80990004");
    install(kSeeds);
    ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design);
    console_.set_loader([](const std::string &, int) { return 0; }); // and nobody answers
    install(kSeeds);
    // It starts once the server has let go of the first try, in real time.
    ASSERT_TRUE(until(*design, [&]() { return console_.sent("orion-pkginstall") == 2; }));
    send(*design, idle(), 31.0f);
    installer_answers("00000000");
    install(kSeeds);
    ASSERT_TRUE(wait_for(*design, std::string("The console is installing ") + kSeeds));
    console_.pass(601.0);
    ASSERT_TRUE(wait_for(*design, std::string("The installer stopped reading ") + kSeeds));
    install(kNightPack);
    installer_reads_it_whole(*design, kNightPack);
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    for (const Cue end : {Cue::saved, Cue::error}) // the second time it is in the way
    {
        install("Moon Garden/");
        ASSERT_TRUE(listed(*design, "Install Moon Garden")) << screen(*design);
        pick(*design, "Install Moon Garden");
        listen();
        pick(*design, "The console's storage");
        ASSERT_TRUE(hears(*design, end)) << screen(*design);
    }

    std::string before;
    for (const char *language : {"", "de", "hu"})
    {
        speak(*design, language);
        send(*design, press(Action::l3));
        send(*design, idle(), 0.5f);
        float above = 0.0f; // the newest first
        for (const std::string &line :
             {trf("{0} is already there: {1}", {"Moon Garden", installed("Moon Garden")}),
              trf("Installed {0}", {"Moon Garden"}), trf("Installed {0}", {kNightPack}),
              trf("The installer stopped reading {0}", {kSeeds}),
              tr("The installer did not answer: is the ELF loader running?"),
              trf("The console's installer refused {0} (error {1})", {kSeeds, "80990004"})})
        {
            EXPECT_TRUE(shows_path(*design, line, "")) << line << ": " << screen(*design);
            // Where it starts: the longest text drawn that the line begins with.
            const std::vector<Placed> all = placed(*design);
            const Placed *start = nullptr;
            for (const Placed &one : all)
            {
                if (one.text.size() > 9 && line.starts_with(one.text) &&
                    (start == nullptr || one.text.size() > start->text.size()))
                    start = &one;
            }
            ASSERT_NE(start, nullptr) << line << ": " << screen(*design);
            EXPECT_GT(start->y, above) << line;
            above = start->y;
        }
        EXPECT_NE(tr("Installed {0}"), before);
        before = tr("Installed {0}");
        send(*design, press(Action::back));
    }
}

// An image goes by its own name; a drive with less room than it needs
// cannot be chosen.
TEST_F(ConsoleInstalls, AnImageGoesWhereThereIsRoom)
{
    auto design = show();
    browse(*design);
    pick(*design, "Tidal Echo.ffpkg");
    ASSERT_EQ(menu_rows(*design).size(), 3u) << menu_text(*design);
    EXPECT_EQ(menu_rows(*design)[0].label, "Install Tidal Echo.ffpkg to");
    // It opens on the console's storage. USB drive 1 under it has 2000 bytes
    // for 5000.
    send(*design, nav(Direction::down));
    send(*design, press(Action::confirm));
    EXPECT_TRUE(played(Cue::error)) << screen(*design);
    send(*design, nav(Direction::up));
    listen();
    send(*design, press(Action::confirm));
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    EXPECT_TRUE(std::filesystem::exists(installed("Tidal Echo.ffpkg")));
    EXPECT_FALSE(std::filesystem::exists(library_.drives_root + "/mnt/usb0/homebrew"));
}

// ORION's end is the end of a copy half way, and nobody was told: Circle held
// asks about it first. The answer in focus keeps ORION open, as Circle does;
// the other one closes it.
TEST_F(ConsoleInstalls, ClosingOverAnInstallationIsAskedAboutFirst)
{
    copies_stand_half_way();
    auto design = show();
    hui::testing::Hold hold(held_);
    begin_installing(*design, "Moon Garden");
    EXPECT_EQ(read("unfinished.txt"), "install\tMoon Garden\n");
    for (const Action answer : {Action::confirm, Action::back})
    {
        listen();
        hold_circle(*design);
        EXPECT_FALSE(context_.exit_requested);
        EXPECT_TRUE(heard(Cue::modal_open));
        ASSERT_TRUE(says(*design, "Still installing Moon Garden")) << screen(*design);
        EXPECT_TRUE(shows(*design, "It stops when ORION closes")) << screen(*design);
        send(*design, press(answer));
        send(*design, idle(), 3.0f);
        EXPECT_FALSE(says(*design, "Still installing Moon Garden")) << screen(*design);
        EXPECT_FALSE(context_.exit_requested);
    }
    hold_circle(*design);
    send(*design, nav(Direction::right));
    EXPECT_TRUE(says(*design, "Close anyway")) << screen(*design);
    send(*design, press(Action::confirm), 0.0f);
    EXPECT_TRUE(context_.exit_requested);
    EXPECT_EQ(read("unfinished.txt"), "install\tMoon Garden\n"); // for the next start
}

// Once it is there, there is nothing to ask about, nor to tell of later.
TEST_F(ConsoleInstalls, NothingIsAskedOnceAllIsDone)
{
    copies_stand_half_way();
    {
        auto design = show();
        hui::testing::Hold hold(held_);
        begin_installing(*design, "Moon Garden");
        EXPECT_FALSE(read("unfinished.txt").empty());
        hold.release();
        ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
        send(*design, idle());
        EXPECT_FALSE(std::filesystem::exists(dir_ + "/unfinished.txt"));
        hold_circle(*design);
        EXPECT_TRUE(context_.exit_requested);
    }
    auto design = show();
    send(*design, idle());
    EXPECT_FALSE(mentions(*design, "ORION was closed")) << screen(*design);
}

// However ORION ended (the PS button's menu asks nobody), its next start says
// what was not finished, once. What had been copied of it is cleared away:
// gigabytes on no tab, there until the next installation on that drive.
TEST_F(ConsoleInstalls, TheNextStartTellsOfWhatWasNotFinishedAndClearsIt)
{
    library_.roots = hui::library::console_defaults().roots;
    library_.roots.emplace_back("/mnt/ext1/shelf/ps5"); // a folder the player added
    copies_stand_half_way();
    {
        auto design = show();
        started(*design);
        hui::testing::Hold hold(held_);
        begin_installing(*design, "Moon Garden");
        // The drives' space, asked for as Settings opened: on its way still, it
        // would be counted with the next ORION's.
        ASSERT_TRUE(until(*design, [&]() { return starts() == 1; }));
    }
    // On a console nothing tidies up as ORION ends. The half game is beside
    // its place, or in it where that is a drive of its own.
    const std::vector<std::string> half = {library_.drives_root + "/data/.orion-install",
                                           library_.drives_root +
                                               "/mnt/usb0/homebrew/.orion-install",
                                           library_.drives_root + "/mnt/ext1/shelf/.orion-install"};
    for (const std::string &folder : half)
        write(folder + "/Moon Garden/eboot.bin", "half of it");
    write(installed("Quiet Bay/eboot.bin"), "a game that is there");
    const std::string told = "Could not install Moon Garden: ORION was closed before it was done";
    const int sent = console_.sent("orion-launcher");
    {
        auto design = show();
        send(*design, idle());
        EXPECT_TRUE(shows_path(*design, told, "")) << screen(*design);
        EXPECT_FALSE(std::filesystem::exists(dir_ + "/unfinished.txt"));
        EXPECT_TRUE(until(*design,
                          [&]()
                          {
                              return std::none_of(half.begin(), half.end(),
                                                  [](const std::string &folder)
                                                  { return std::filesystem::exists(folder); });
                          }));
        EXPECT_TRUE(std::filesystem::exists(installed("Quiet Bay/eboot.bin")));
        // The drives have that room again: asked about once more than at any
        // other start.
        EXPECT_TRUE(until(*design, [&]() { return console_.sent("orion-launcher") == sent + 2; }));
        EXPECT_TRUE(in_activity(*design, told));
        EXPECT_NE(read("shares.txt").find("install: cleared " + half[0]), std::string::npos)
            << read("shares.txt");
    }
    auto design = show();
    send(*design, idle());
    EXPECT_FALSE(mentions(*design, "ORION was closed")) << screen(*design);
}

// Of several the note says how many, and Activity has each of them, the one
// that was running first.
TEST_F(ConsoleInstalls, SeveralThatWereNotFinishedAreCountedAndListed)
{
    write(dir_ + "/unfinished.txt",
          "install\tMoon Garden\nromm\tAmber Vault\nuninstall\tTidal Echo\n");
    auto design = show();
    send(*design, idle());
    EXPECT_TRUE(shows_path(*design,
                           "ORION was closed with 3 jobs unfinished: "
                           "Activity (L3) shows them",
                           ""))
        << screen(*design);
    for (const char *line : {"Could not install Moon Garden: ORION was closed before it was done",
                             "Could not download Amber Vault: ORION was closed before it was done",
                             "Could not remove Tidal Echo: ORION was closed before it was done"})
        EXPECT_TRUE(in_activity(*design, line));
    send(*design, press(Action::l3));
    const auto at = [&](const std::string &start)
    {
        for (const Placed &one : placed(*design))
        {
            if (one.text.starts_with(start))
                return one.y;
        }
        return -1.0f;
    };
    EXPECT_LT(at("Could not install Moon"), at("Could not download Amber")) << screen(*design);
    EXPECT_LT(at("Could not download Amber"), at("Could not remove Tidal")) << screen(*design);
}

// ORION closes for the game it starts: that ends the copy as well, and is
// asked about before anything is written for the start.
TEST_F(ConsoleInstalls, AStartOverAnInstallationIsAskedAboutFirst)
{
    copies_stand_half_way();
    auto design = show();
    hui::testing::Hold hold(held_);
    begin_installing(*design, "Moon Garden");
    listen();
    send(*design, press(Action::confirm));
    ASSERT_TRUE(says(*design, "Still installing Moon Garden")) << screen(*design);
    send(*design, press(Action::confirm)); // Keep ORION open
    send(*design, idle(), 3.0f);
    EXPECT_FALSE(heard(Cue::launch));
    EXPECT_FALSE(context_.exit_requested);
    EXPECT_EQ(read("launch-request.txt"), "@space\n");

    send(*design, press(Action::confirm));
    send(*design, nav(Direction::right));
    EXPECT_TRUE(says(*design, "Start anyway")) << screen(*design);
    send(*design, press(Action::confirm), 0.0f);
    EXPECT_TRUE(heard(Cue::launch));
    EXPECT_TRUE(says(*design, "Starting Ciel Ouvert…")) << screen(*design);
    EXPECT_EQ(lines(read("launch-request.txt")).at(0), "PPSA90108");
    send(*design, idle(), 6.0f);
    EXPECT_TRUE(context_.exit_requested);
}

// So is a removal, which ShadowMountPlus does once ORION has closed. (Cross
// is still held down as the question comes up: that is no answer to it.)
TEST_F(ConsoleInstalls, ARemovalOverAnInstallationIsAskedAboutFirst)
{
    copies_stand_half_way();
    auto design = show();
    hui::testing::Hold hold(held_);
    begin_installing(*design, "Moon Garden");
    const auto remove = [&]()
    {
        choose(*design, "Remove…");
        pick(*design, "Delete from the console…");
        hold_delete(*design);
        EXPECT_TRUE(says(*design, "Still installing Moon Garden")) << screen(*design);
        EXPECT_FALSE(mentions(*design, "Deleting Ciel Ouvert")) << screen(*design);
    };
    remove();
    send(*design, press(Action::confirm)); // Keep ORION open
    send(*design, idle(), 3.0f);
    EXPECT_FALSE(context_.exit_requested);
    EXPECT_EQ(read("launch-request.txt"), "@space\n");
    remove();
    send(*design, nav(Direction::right));
    send(*design, press(Action::confirm), 0.0f);
    EXPECT_TRUE(shows(*design, "Deleting Ciel Ouvert: ORION closes now")) << screen(*design);
    const std::vector<std::string> request = lines(read("launch-request.txt"));
    ASSERT_EQ(request.size(), 3u);
    EXPECT_EQ(request[1], "@remove erase\tPPSA90108\tCiel Ouvert");
}

// A package needs ORION until the installer has read all of it, and one that
// waits behind it needs it too.
TEST_F(ConsoleInstalls, APackageNeedsOrionUntilItIsReadWhole)
{
    installer_answers("00000000");
    auto design = show();
    send_package(*design, kSeeds);
    browse(*design);
    pick(*design, kNightPack);
    EXPECT_EQ(read("unfinished.txt"),
              std::string("install\t") + kSeeds + "\ninstall\t" + kNightPack + "\n");
    hold_circle(*design);
    ASSERT_TRUE(says(*design, std::string("Still installing ") + kSeeds)) << screen(*design);
    EXPECT_TRUE(says(*design, "1 more waits its turn and goes with it.")) << screen(*design);
    send(*design, press(Action::confirm));
    reads_it_whole(kSeeds);
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    ASSERT_TRUE(wait_for(*design, std::string("The console is installing ") + kNightPack))
        << screen(*design);
    // Read whole, it is the console's own affair; ORION is still at it for a
    // moment, in case a piece is asked for again.
    fetch(job().at(1));
    send(*design, idle(), 0.0f);
    EXPECT_EQ(read("unfinished.txt"), std::string("install\t") + kNightPack + "\n")
        << "its last piece may be asked for again";
    console_.pass(3.0);
    send(*design, idle());
    EXPECT_FALSE(shows(*design, std::string(kNightPack) + " went to the console whole"))
        << screen(*design);
    EXPECT_FALSE(std::filesystem::exists(dir_ + "/unfinished.txt"));
    hold_circle(*design);
    EXPECT_TRUE(context_.exit_requested);
}

// A drive can go away while a package is read off it (a PC that went to
// sleep); the installer sees no more than its connection end, and asks again.
// Activity says so after a moment and a note after twenty seconds, once; and
// with the drive back it goes on by itself.
TEST_F(ConsoleInstalls, APackageWaitsForItsDrive)
{
    installer_answers("00000000");
    auto design = show();
    send_package(*design, kSeeds);
    const std::string note =
        std::string(kSeeds) + " waits for its network drive: the server did not answer";
    const std::string why = "Network drive: the server did not answer";
    // The note of its start is read first: a later one waits for that.
    const auto read_out = [&]() { send(*design, idle(), 12.0f); };
    read_out();
    drive_sleeps();
    EXPECT_EQ(fetch(job().at(1)), "");
    send(*design, press(Action::l3));
    send(*design, idle(), 0.5f);
    EXPECT_FALSE(shows_path(*design, why, "")) << "a moment is no trouble: " << screen(*design);
    send(*design, press(Action::back));
    console_.pass(6.0);
    EXPECT_TRUE(in_activity(*design, why));
    for (int half = 0; half < 6; ++half)
    {
        send(*design, idle(), 0.5f);
        EXPECT_FALSE(shows_path(*design, note, "")) << screen(*design);
    }
    console_.pass(15.0);
    EXPECT_TRUE(until(*design, [&]() { return shows_path(*design, note, ""); })) << screen(*design);
    read_out();
    EXPECT_FALSE(shows_path(*design, note, "")) << screen(*design);
    console_.pass(30.0);
    send(*design, idle(), 1.0f);
    EXPECT_FALSE(shows_path(*design, note, "")) << "said again: " << screen(*design);
    // It is back, and goes away once more: that is news again.
    drive_wakes();
    EXPECT_EQ(fetch(job().at(1), "bytes=0-99").size(), 100u);
    send(*design, idle(), 1.0f);
    drive_sleeps();
    EXPECT_EQ(fetch(job().at(1)), "");
    console_.pass(21.0);
    EXPECT_TRUE(until(*design, [&]() { return shows_path(*design, note, ""); })) << screen(*design);
    drive_wakes();
    reads_it_whole(kSeeds);
    EXPECT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    EXPECT_NE(read("shares.txt").find(std::string("package ") + kSeeds + ": Timeout expired"),
              std::string::npos)
        << read("shares.txt");
}

// It can go away between two pieces of one connection as well.
TEST_F(ConsoleInstalls, APackagesDriveGoesAwayInTheMiddle)
{
    installer_answers("00000000");
    auto design = show();
    send_package(*design, kSeeds);
    const std::string url = job().at(1);
    const int installer = ::socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in to = {};
    to.sin_family = AF_INET;
    to.sin_port = htons(static_cast<std::uint16_t>(library_.package_port));
    to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    ASSERT_EQ(::connect(installer, reinterpret_cast<const sockaddr *>(&to), sizeof(to)), 0);
    const auto range = [&](const std::string &bytes)
    {
        const std::string request = "GET " + url.substr(url.find('/', 8)) +
                                    " HTTP/1.1\r\nHost: 127.0.0.1\r\nRange: bytes=" + bytes +
                                    "\r\n\r\n";
        ::send(installer, request.data(), request.size(), 0);
        std::string answer;
        char chunk[4096];
        while (body_of(answer).size() < 100)
        {
            const ssize_t got = ::recv(installer, chunk, sizeof(chunk), 0);
            if (got <= 0)
                break;
            answer.append(chunk, static_cast<std::size_t>(got));
        }
        return body_of(answer).size();
    };
    EXPECT_EQ(range("0-99"), 100u);
    drive_sleeps();
    EXPECT_EQ(range("100-199"), 0u);
    ::close(installer);
    console_.pass(6.0);
    EXPECT_TRUE(in_activity(*design, "Network drive: the server did not answer"));
}

// A drive that stays away: the package is given up after ten minutes, after
// two where another one waits for the installer, and what is said is what is
// wrong with the drive, not that the installer stopped reading.
TEST_F(ConsoleInstalls, APackageWhoseDriveStaysAwayIsGivenUp)
{
    const std::string told =
        std::string("Could not install ") + kSeeds + ": the server did not answer";
    for (const bool another : {false, true})
    {
        SCOPED_TRACE(another ? "another one waits" : "alone");
        drive_wakes();
        installer_answers("00000000");
        auto design = show();
        send_package(*design, kSeeds);
        if (another)
        {
            browse(*design);
            pick(*design, kNightPack);
        }
        drive_sleeps();
        EXPECT_EQ(fetch(job().at(1)), "");
        console_.pass(another ? 115.0 : 595.0);
        send(*design, idle(), 0.5f);
        EXPECT_FALSE(shows_path(*design, told, "")) << screen(*design);
        EXPECT_EQ(job().at(2), kSeeds) << "given up too soon";
        console_.pass(6.0);
        EXPECT_TRUE(until(*design, [&]() { return shows_path(*design, told, ""); }))
            << screen(*design);
        EXPECT_TRUE(in_activity(*design, told));
    }
}

// The installer refuses what it cannot read, with a number: with the drive
// away that is why. Nor is the ELF loader to blame where the installer has
// asked for the package, and waits for a drive that does not answer.
TEST_F(ConsoleInstalls, AnInstallerWithNothingToReadIsNotToBlame)
{
    const std::string told =
        std::string("Could not install ") + kSeeds + ": the server did not answer";
    {
        auto design = show();
        browse(*design);
        pick(*design, kSeeds);
        drive_sleeps();
        EXPECT_EQ(fetch(job().at(1)), "");
        answer_installer("80990004");
        EXPECT_TRUE(until(*design, [&]() { return shows_path(*design, told, ""); }))
            << screen(*design);
        EXPECT_FALSE(mentions(*design, "refused")) << screen(*design);
    }
    drive_wakes();
    const auto asked = std::make_shared<std::atomic<bool>>(false);
    console_.set_network_pace(
        [held = held_, asked](const std::string &what)
        {
            while (what == std::string("\\\\nas\\games\\") + kSeeds && held->load())
            {
                asked->store(true);
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        });
    auto design = show();
    browse(*design);
    hui::testing::Hold hold(held_);
    pick(*design, kSeeds);
    std::thread installer([url = job().at(1)]() { fetch(url); });
    ASSERT_TRUE(until(*design, [&]() { return asked->load(); }));
    send(*design, idle(), 60.0f);
    EXPECT_FALSE(job().empty()) << "given up too soon";
    EXPECT_FALSE(mentions(*design, "Could not install")) << screen(*design);
    EXPECT_FALSE(mentions(*design, "ELF loader")) << screen(*design);
    send(*design, idle(), 61.0f);
    EXPECT_TRUE(in_activity(*design, told));
    hold.release();
    installer.join();
}

// One that is paused in the console's Downloads keeps its connection and
// reads nothing. It was given up after ten minutes; now it has all the time
// it likes, until something else waits for the installer.
TEST_F(ConsoleInstalls, APausedPackageIsKeptUntilAnotherWaits)
{
    // More than a connection holds.
    write(nas_ + "/" + kSeeds,
          package("UP0000-PPSA90103_00-SEEDS00000000001") + std::string(24u << 20, 's'));
    installer_answers("00000000");
    auto design = show();
    send_package(*design, kSeeds);
    const std::string url = job().at(1);
    const int installer = ::socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in to = {};
    to.sin_family = AF_INET;
    to.sin_port = htons(static_cast<std::uint16_t>(library_.package_port));
    to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    ASSERT_EQ(::connect(installer, reinterpret_cast<const sockaddr *>(&to), sizeof(to)), 0);
    const std::string request =
        "GET " + url.substr(url.find('/', 8)) + " HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n";
    ::send(installer, request.data(), request.size(), 0);
    std::this_thread::sleep_for(std::chrono::milliseconds(400)); // until no more fits into it
    browse(*design);
    console_.pass(3600.0);
    send(*design, idle(), 1.0f);
    EXPECT_FALSE(mentions(*design, "stopped reading")) << screen(*design);
    EXPECT_EQ(read("unfinished.txt"), std::string("install\t") + kSeeds + "\n");
    pick(*design, kNightPack);
    EXPECT_TRUE(wait_for(*design, std::string("The installer stopped reading ") + kSeeds))
        << screen(*design);
    ::close(installer);
    installer_reads_it_whole(*design, kNightPack);
    EXPECT_TRUE(hears(*design, Cue::saved)) << screen(*design);
}

// Something else has the port ORION serves packages at: said with that as the
// reason, in Activity as well, which had only that it did not work.
TEST_F(ConsoleInstalls, APackageThatCannotBeServedSaysWhy)
{
    const int taken = ::socket(AF_INET, SOCK_STREAM, 0);
    const int on = 1;
    ::setsockopt(taken, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    sockaddr_in at = {};
    at.sin_family = AF_INET;
    at.sin_port = htons(static_cast<std::uint16_t>(library_.package_port));
    at.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    ASSERT_EQ(::bind(taken, reinterpret_cast<const sockaddr *>(&at), sizeof(at)), 0);
    ASSERT_EQ(::listen(taken, 1), 0);
    const std::string told =
        std::string("Could not install ") + kSeeds + ": the package server could not be started";
    auto design = show();
    browse(*design);
    listen();
    pick(*design, kSeeds);
    EXPECT_TRUE(heard(Cue::error));
    EXPECT_TRUE(shows_path(*design, told, "")) << screen(*design);
    EXPECT_FALSE(std::filesystem::exists(dir_ + "/pkg-install.txt"));
    while (in_settings(*design))
        send(*design, press(Action::back));
    EXPECT_TRUE(in_activity(*design, told));
    EXPECT_FALSE(std::filesystem::exists(dir_ + "/unfinished.txt"));
    ::close(taken);
}

// One that waited its turn is told of as well when it cannot begin then: a
// note, and Activity for whoever was not looking.
TEST_F(ConsoleInstalls, APackageThatCannotBeginAfterItsWaitSaysWhy)
{
    installer_answers("00000000");
    auto design = show();
    send_package(*design, kSeeds);
    browse(*design);
    pick(*design, kNightPack);
    std::filesystem::remove(helper_file("orion-pkginstall"));
    reads_it_whole(kSeeds);
    ASSERT_TRUE(hears(*design, Cue::saved)) << screen(*design);
    ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design);
    EXPECT_FALSE(std::filesystem::exists(dir_ + "/pkg-install.txt"));
    send(*design, idle(), 12.0f); // the note has been read
    EXPECT_TRUE(in_activity(*design, "Packages are installed on the console"));
}

// No drive answered the helper: nowhere to install to.
TEST_F(ConsoleInstalls, WithNoDriveKnownNothingIsInstalled)
{
    write(dir_ + "/drives-space.txt", "");
    auto design = show();
    browse(*design);
    pick(*design, "Tidal Echo.ffpkg");
    EXPECT_TRUE(played(Cue::error));
    EXPECT_TRUE(says(*design, "No drive to install to")) << screen(*design);
}

} // namespace
