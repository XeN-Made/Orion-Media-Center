// ORION Media Center - What the launch helper is asked to start, each emulator its own way.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/launch_request.hpp"

#include "core/i18n.hpp"
#include "library/emulators.hpp"
#include "orion/removal.hpp"

#include <sys/stat.h>

#include <utility>

namespace hui::orion
{

std::string staged_retroarch_args(const std::string &state_dir)
{
    return state_dir + "/retroarch-args.txt";
}

std::string staged_retroarch_test_run(const std::string &state_dir)
{
    return state_dir + "/retroarch-test-run.txt";
}

std::string staged_retroarch_continue(const std::string &state_dir)
{
    return state_dir + "/retroarch-continue.cfg";
}

std::string staged_note(const std::string &state_dir, const library::EmulatorApp &app)
{
    return state_dir + "/" + app.key + "-launch.txt";
}

std::string launch_request(const LaunchWish &wish)
{
    const library::EmulatorApp *app = wish.app;
    const std::string launcher = app != nullptr ? app->title_id : std::string();
    std::string request = wish.title_id + "\n";
    if (app != nullptr && app->key == "retroarch")
        // Its launcher is told through args.txt and test-run.txt, as its own
        // ES-DE tells it: the helper puts the staged ones in RetroArch's
        // folder and the originals back afterwards.
        request = launcher + "\n@install " + staged_retroarch_args(wish.state_dir) + "\t" +
                  app->root + "/args.txt\n@install " + staged_retroarch_test_run(wish.state_dir) +
                  "\t" + app->root + "/test-run.txt\n";
    else if (app != nullptr &&
             (app->key == "porpoise" || app->key == "ecam" || app->key == "psswanstation" ||
              app->key == "eden" || app->key == "eglantine"))
        // These start a game from their command line, as their own home-screen
        // tiles do, and close when it ends, so ORION comes back.
        request =
            launcher + "\n" + library::porpoise_arguments(launcher, wish.rom, wish.return_on_close);
    else if (app != nullptr && app->key == "ps5x360")
        // The game is its first argument, as a file it can open.
        request = launcher + "\n" + library::game_arguments(wish.rom);
    else if (app != nullptr && !wish.note.empty())
        // The note it looks for as it starts, written by the helper: the place
        // is out of ORION's reach.
        request = launcher + "\n@install " + staged_note(wish.state_dir, *app) + "\t" +
                  library::note_file(*app) + "\n";
    else if (app != nullptr)
        request = launcher + "\n"; // opens it; the game is picked there
    // A start the system refuses is said by this name: a title ID, the
    // emulator's for a game, says nothing to the player.
    const std::string name = one_line(wish.title_name);
    if (!name.empty())
        request += "@name " + name + "\n";
    // Coming back: the helper waits for the game to close, then starts ORION.
    if (wish.return_on_close && !wish.self.empty())
        request +=
            "@return " + wish.self + "\n@notify " +
            one_line(i18n::trf("Close {0} from the PS button menu to return to ORION", {name})) +
            "\n";
    // How long it is played goes in ORION's own folder, which the helper
    // can write to (orion/playtime.hpp).
    if (!wish.self_path.empty())
        request += "@record " + wish.title_id + "\t" + wish.self_path + "/play-log.txt\n";
    return request;
}

std::string put_back_request(const std::vector<library::EmulatorApp> &apps,
                             const std::string &state_dir)
{
    std::string request;
    for (const library::EmulatorApp &app : apps)
    {
        std::vector<std::pair<std::string, std::string>> files; // staged, and where it went
        if (app.key == "retroarch")
            files = {{staged_retroarch_args(state_dir), app.root + "/args.txt"},
                     {staged_retroarch_test_run(state_dir), app.root + "/test-run.txt"},
                     {staged_retroarch_continue(state_dir), app.root + "/orion-continue.cfg"}};
        else if (const std::string note = library::note_file(app); !note.empty())
            files = {{staged_note(state_dir, app), note}};
        for (const auto &[staged, file] : files)
        {
            // What the helper leaves beside a file it changed (start_file.h).
            struct stat info = {};
            if (::stat((file + ".orion-backup").c_str(), &info) == 0 ||
                ::stat((file + ".orion-absent").c_str(), &info) == 0)
                request += "@put-back " + staged + "\t" + file + "\n";
        }
    }
    return request;
}

} // namespace hui::orion
