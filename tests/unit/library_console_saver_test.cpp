// ORION Media Center - Tests: the library saves and starts behind the frame, as in the app itself.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// To write a small file for good takes a PS5 a frame or two, and a loader that is
// busy answers when it is done. The picture stood still for it at every turn of a
// tab, every star and every start. The other tests have no save::Saver
// and do all of it on the spot; these have the one src/main.cpp makes.

#include "console_scenes.hpp"

#include "core/saver.hpp"
#include "library/favourites.hpp"
#include "slow_drive.hpp"

#include <gtest/gtest.h>

#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <sys/stat.h>
#include <thread>
#include <utility>
#include <vector>

namespace
{

using hui::Action;
using hui::Direction;
using hui::audio::Cue;
using hui::testing::SlowDrive;
namespace save = hui::save;

constexpr const char *kFirst = "PPSA90108"; // All opens on it
constexpr const char *kFirstName = "Ciel Ouvert";

// The console's ELF loader, still at another program: whoever sends it one waits
// until the test lets it answer, or ends. (ORION's other helpers go to it too,
// some after the test is over: what it says is kept for them.)
class BusyLoader
{
  public:
    explicit BusyLoader(hui::testing::StandInConsole &console)
    {
        console.set_loader(
            [said = said_](const std::string &, int)
            {
                std::unique_lock<std::mutex> lock(said->mutex);
                said->changed.wait(lock, [&said]() { return said->error.has_value(); });
                return *said->error;
            });
    }
    ~BusyLoader()
    {
        answers(0);
    }
    BusyLoader(const BusyLoader &) = delete;
    BusyLoader &operator=(const BusyLoader &) = delete;

    void answers(int error)
    {
        const std::lock_guard<std::mutex> lock(said_->mutex);
        said_->error = error;
        said_->changed.notify_all();
    }

  private:
    struct Said
    {
        std::mutex mutex;
        std::condition_variable changed;
        std::optional<int> error;
    };
    std::shared_ptr<Said> said_ = std::make_shared<Said>();
};

// What was on the drive each time one of ORION's programs came to the loader:
// for each, by its name, `look` says it, and touches nothing of the test's own.
class Notes
{
  public:
    using Looks = std::map<std::string, std::function<std::string()>>;
    void take(hui::testing::StandInConsole &console, Looks looks)
    {
        console.set_loader(
            [kept = kept_, looks = std::move(looks)](const std::string &program, int)
            {
                const std::lock_guard<std::mutex> lock(kept->mutex);
                for (const auto &[name, look] : looks)
                {
                    if (program.find(name) != std::string::npos)
                        kept->notes[name].push_back(look());
                }
                return 0;
            });
    }
    std::vector<std::string> of(const std::string &program) const
    {
        const std::lock_guard<std::mutex> lock(kept_->mutex);
        const auto notes = kept_->notes.find(program);
        return notes == kept_->notes.end() ? std::vector<std::string>() : notes->second;
    }

  private:
    struct Kept
    {
        std::mutex mutex;
        std::map<std::string, std::vector<std::string>> notes;
    };
    std::shared_ptr<Kept> kept_ = std::make_shared<Kept>();
};

class ConsoleSaver : public hui::testing::ConsoleScenes
{
  protected:
    void SetUp() override
    {
        ConsoleScenes::SetUp();
        saver_.emplace();
    }
    void TearDown() override
    {
        saver_.reset();
        ConsoleScenes::TearDown();
    }
    // What is on the drive, whatever is on its way there.
    std::string on_drive(const std::string &name) const
    {
        return at(dir_ + "/" + name);
    }
    static std::string at(const std::string &path)
    {
        std::ifstream in(path, std::ios::binary);
        return in ? std::string(std::istreambuf_iterator<char>(in), {}) : "(not there)";
    }
    ino_t number(const std::string &name) const
    {
        struct stat info = {};
        return ::stat((dir_ + "/" + name).c_str(), &info) == 0 ? info.st_ino : 0;
    }
    // ORION's first frame is over, with all that it asks and saves.
    std::unique_ptr<hui::app::Concept> open(const hui::orion::LibraryPrefs &prefs = {})
    {
        auto design = show(prefs);
        started(*design);
        save::finish();
        send(*design, idle(), 0.1f);
        return design;
    }

    std::optional<save::Saver> saver_;
};

// The drive takes its time: tabs turn and stars are given all the same, and
// ORION knows of them, as what reads its settings while it runs does (src/main.cpp).
TEST_F(ConsoleSaver, TheLibraryGoesOnWhileTheDriveWrites)
{
    auto design = open();
    const std::string before = on_drive("library.json");
    SlowDrive drive(dir_ + "/slow");
    listen();
    send(*design, press(Action::west));
    EXPECT_TRUE(heard(Cue::favorite_on));
    EXPECT_EQ(hui::library::load_favourites(dir_), std::vector<std::string>{kFirst});
    send(*design, press(Action::page_next));
    const std::string tab = saved().last_tab;
    EXPECT_NE(tab, "");
    send(*design, press(Action::page_next));
    EXPECT_NE(saved().last_tab, tab);
    EXPECT_EQ(on_drive("library.json"), before);
    EXPECT_EQ(on_drive("favourites.json"), "(not there)");
    drive.go_on();
    save::settle();
    EXPECT_NE(on_drive("library.json"), before);
    EXPECT_NE(on_drive("library.json").find("\"last_tab\": \"" + saved().last_tab + "\""),
              std::string::npos);
    EXPECT_NE(on_drive("favourites.json").find(kFirst), std::string::npos);
}

// Two settings are files that say something by being there, for programs that
// read no settings. They were written anew each time a tab was turned.
TEST_F(ConsoleSaver, AFileThatSaysItByBeingThereIsWrittenOnce)
{
    hui::orion::LibraryPrefs prefs;
    prefs.reopen_after_rest = true;
    auto design = open(prefs);
    send(*design, press(Action::page_next));
    save::settle();
    const std::string tab = saved().last_tab;
    const ino_t settings = number("library.json");
    const ino_t off = number("autostart-off");
    const ino_t on = number("reopen-after-rest");
    EXPECT_NE(off, 0u);
    EXPECT_NE(on, 0u);
    // Files of the same size and time, told apart by their numbers: one that
    // stays keeps the drive from giving its number to the next.
    std::filesystem::create_hard_link(dir_ + "/library.json", dir_ + "/before.json");
    send(*design, press(Action::page_next));
    save::settle();
    EXPECT_NE(saved().last_tab, tab);
    EXPECT_NE(number("library.json"), settings);
    EXPECT_EQ(number("autostart-off"), off);
    EXPECT_EQ(number("reopen-after-rest"), on);
    // One that was changed says so again.
    ASSERT_EQ(save::write_atomic(dir_ + "/autostart-off", "something else\n"), "");
    std::filesystem::remove(dir_ + "/reopen-after-rest");
    send(*design, press(Action::page_prev));
    save::settle();
    EXPECT_NE(on_drive("autostart-off").find("autostart is off"), std::string::npos);
    EXPECT_NE(on_drive("reopen-after-rest").find("opens after rest mode"), std::string::npos);
}

// The picture goes on while the loader is busy: the start is under way, a second
// one is not taken, and ORION closes neither for the time it takes nor before
// the helper that was sent in the end has shown itself.
TEST_F(ConsoleSaver, AStartWaitsForABusyLoader)
{
    auto design = open();
    ASSERT_EQ(starts(), 0);
    console_.set_helper_log("");
    BusyLoader loader(console_);
    listen();
    send(*design, press(Action::confirm), 0.0f);
    EXPECT_TRUE(heard(Cue::launch));
    EXPECT_TRUE(shows(*design, std::string("Starting ") + kFirstName)) << screen(*design);
    ASSERT_TRUE(
        until(*design, [this]() { return on_drive("launch-request.txt") != "(not there)"; }));
    send(*design, idle(), 45.0f); // longer than a helper is waited for
    EXPECT_FALSE(context_.exit_requested);
    EXPECT_FALSE(heard(Cue::error));
    EXPECT_TRUE(shows(*design, std::string("Starting ") + kFirstName)) << screen(*design);
    EXPECT_EQ(read("launch.txt").find("sent the helper"), std::string::npos);
    send(*design, press(Action::confirm), 1.0f);
    loader.answers(0);
    ASSERT_TRUE(
        soon(*design, [this]()
             { return read("launch.txt").find("sent the helper to") != std::string::npos; }))
        << read("launch.txt");
    EXPECT_NE(
        read("launch.txt").find(std::string(kFirst) + "  " + kFirstName + "  sent the helper"),
        std::string::npos)
        << read("launch.txt");
    EXPECT_EQ(starts(), 1);
    send(*design, idle(), 1.0f);
    EXPECT_FALSE(context_.exit_requested);
    std::filesystem::remove(dir_ + "/launch-request.txt"); // it runs
    ASSERT_TRUE(until(*design, [this]() { return context_.exit_requested; }));
}

// One that answers with a refusal: what could not be started is said then, the
// game goes back to where it came from, and it can be started again.
TEST_F(ConsoleSaver, ALoaderThatRefusesInTheEndIsToldOf)
{
    auto design = open();
    {
        BusyLoader loader(console_);
        send(*design, press(Action::confirm), 2.0f);
        EXPECT_TRUE(shows(*design, std::string("Starting ") + kFirstName)) << screen(*design);
        listen();
        loader.answers(ETIMEDOUT);
        ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design);
    }
    EXPECT_TRUE(shows(*design, std::string("Could not start ") + kFirstName +
                                   ": the ELF loader did not answer (errno " +
                                   std::to_string(ETIMEDOUT) + ")"))
        << screen(*design);
    EXPECT_NE(read("launch.txt")
                  .find(std::string(kFirst) + "  " + kFirstName +
                        "  not launched: the ELF loader did not answer"),
              std::string::npos)
        << read("launch.txt");
    EXPECT_EQ(on_drive("launch-request.txt"), "(not there)");
    send(*design, idle(), 40.0f);
    EXPECT_FALSE(context_.exit_requested);
    console_.set_loader({});
    send(*design, press(Action::confirm), 0.0f);
    ASSERT_TRUE(until(*design, [this]() { return context_.exit_requested; })) << screen(*design);
}

// The helper is quick, and says before the next frame that it does not know the
// firmware: that is seen, though ORION looks at its log only then.
TEST_F(ConsoleSaver, AFirmwareTheHelperDoesNotKnowIsSaid)
{
    auto design = open();
    console_.set_helper_log("");
    Notes notes;
    notes.take(console_, {{"orion-launcher", [log = dir_ + "/launch-helper.txt"]()
                           {
                               std::ofstream(log, std::ios::app)
                                   << "0  start   firmware 14.60 is not known to this program: it "
                                      "did not run\n";
                               return std::string();
                           }}});
    listen();
    send(*design, press(Action::confirm), 0.0f);
    ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design);
    EXPECT_TRUE(
        mentions(*design, std::string("Could not start ") + kFirstName +
                              ": this version of ORION does not support firmware 14.60 yet"))
        << screen(*design);
    send(*design, idle(), 10.0f);
    EXPECT_FALSE(context_.exit_requested);
}

// The question about the drives is still at the loader when a game is started:
// each program finds its own request, and ORION closes for the start.
TEST_F(ConsoleSaver, AStartComesAfterTheQuestionBeforeIt)
{
    Notes requests;
    std::optional<BusyLoader> loader(std::in_place, console_);
    auto design = show();
    send(*design, idle(), 0.1f); // ORION's first question
    ASSERT_TRUE(soon(*design, [this]() { return console_.sent("orion-launcher") == 1; }));
    send(*design, press(Action::confirm), 0.5f);
    EXPECT_EQ(read("launch-request.txt"), "@space\n");
    EXPECT_FALSE(context_.exit_requested);
    requests.take(console_, {{"orion-launcher", [file = dir_ + "/launch-request.txt"]()
                              { return lines(at(file)).front(); }}});
    loader.reset();
    ASSERT_TRUE(until(*design, [this]() { return context_.exit_requested; }));
    save::finish();
    EXPECT_EQ(requests.of("orion-launcher"), std::vector<std::string>{kFirst});
}

// A removal is the helper's too, and may be refused as late.
TEST_F(ConsoleSaver, ARemovalRefusedInTheEndIsToldOf)
{
    auto design = open();
    choose(*design, "Remove…");
    pick(*design, "Remove from home screen…");
    send(*design, nav(Direction::right));
    BusyLoader loader(console_);
    listen();
    send(*design, press(Action::confirm), 3.0f);
    EXPECT_TRUE(shows(*design, std::string("Removing ") + kFirstName + ": ORION closes now"))
        << screen(*design);
    EXPECT_FALSE(context_.exit_requested);
    loader.answers(ECONNREFUSED);
    ASSERT_TRUE(hears(*design, Cue::error)) << screen(*design);
    EXPECT_TRUE(shows(*design, std::string("Could not remove ") + kFirstName +
                                   ": the ELF loader did not answer"))
        << screen(*design);
    send(*design, idle(), 5.0f);
    EXPECT_FALSE(context_.exit_requested);
}

// ORION's other programs read a file too: which title to open after rest mode,
// which pictures to copy, which app to uninstall. A drive that takes its time does
// not send one of them off before what it reads is there.
TEST_F(ConsoleSaver, AProgramIsSentOnceItsFileIsThere)
{
    game(kFirstName).source = hui::library::Source::installed;
    hui::orion::LibraryPrefs prefs;
    prefs.reopen_after_rest = true;
    Notes notes;
    const auto text = [this](const std::string &name)
    { return [path = dir_ + "/" + name]() { return at(path); }; };
    notes.take(console_,
               {{"orion-resume", [title = text("title.txt"), on = text("reopen-after-rest")]()
                 { return title() + "|" + on(); }},
                {"orion-playtime", text("system-want.txt")},
                {"orion-pkginstall", text("pkg-install.txt")}});
    const auto nobody_yet = [&]()
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        return console_.programs().empty();
    };
    std::optional<SlowDrive> drive(std::in_place, dir_ + "/slow");
    // (The settings as they were, which show() writes on the spot elsewhere.)
    auto design = show(prefs);
    send(*design, idle(), 8.0f);
    EXPECT_TRUE(nobody_yet());
    choose(*design, "Remove…");
    pick(*design, "Delete from the console…");
    hold_delete(*design);
    EXPECT_TRUE(shows(*design, std::string("Asking the console to uninstall ") + kFirstName))
        << screen(*design);
    EXPECT_TRUE(nobody_yet());
    drive->go_on();
    ASSERT_TRUE(until(*design,
                      [&]()
                      {
                          return !notes.of("orion-resume").empty() &&
                                 !notes.of("orion-playtime").empty() &&
                                 !notes.of("orion-pkginstall").empty();
                      }));
    const std::string watcher = notes.of("orion-resume").front();
    EXPECT_EQ(watcher.rfind(std::string(kOwnId) + "\n|ORION opens after rest mode", 0), 0u)
        << watcher;
    EXPECT_NE(notes.of("orion-playtime").front().find("pic0 "), std::string::npos)
        << notes.of("orion-playtime").front();
    EXPECT_NE(notes.of("orion-pkginstall").front().find(std::string("uninstall:") + kFirst),
              std::string::npos)
        << notes.of("orion-pkginstall").front();
    drive.reset();
}

// Continue: the state RetroArch loads by itself is there before the helper is.
TEST_F(ConsoleSaver, AGameGoesOnFromItsStateBehindTheFrame)
{
    install_retroarch();
    const std::string states = retroarch_ + "/savestates/mGBA/";
    write(states + "Amber Vault.state3", "where the player was");
    auto design = open();
    to_emulators(*design);
    Notes notes;
    notes.take(console_, {{"orion-launcher", [state = states + "Amber Vault.state.auto",
                                              request = dir_ + "/launch-request.txt"]()
                           { return at(state) + "|" + at(request); }}});
    choose(*design, "Continue from the last save state");
    ASSERT_TRUE(until(*design, [this]() { return context_.exit_requested; })) << screen(*design);
    save::finish();
    ASSERT_EQ(notes.of("orion-launcher").size(), 1u);
    const std::string seen = notes.of("orion-launcher").front();
    EXPECT_EQ(seen.rfind("where the player was|", 0), 0u) << seen;
    EXPECT_NE(seen.find("/orion-continue.cfg"), std::string::npos) << seen;
}

} // namespace
