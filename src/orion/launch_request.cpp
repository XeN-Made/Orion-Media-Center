// ORION Media Center - What the launch helper is asked to start, each emulator its own way.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/launch_request.hpp"

#include "library/emulators.hpp"
#include "orion/removal.hpp"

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

std::string staged_ps5sx2_note(const std::string &state_dir)
{
    return state_dir + "/ps5sx2-launch.txt";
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
    else if (app != nullptr && (app->key == "porpoise" || app->key == "ecam" ||
                                app->key == "psswanstation" || app->key == "eden"))
        // These start a game from their command line, as their own home-screen
        // tiles do, and close when it ends, so ORION comes back.
        request =
            launcher + "\n" + library::porpoise_arguments(launcher, wish.rom, wish.return_on_close);
    else if (app != nullptr && app->key == "ps5x360")
        // The game is its first argument, as a file it can open.
        request = launcher + "\n" + library::game_arguments(wish.rom);
    else if (app != nullptr && app->key == "ps5sx2")
        // The note PS5SX2's disc helper leaves it, written by the helper:
        // /data/PCSX2 is out of ORION's reach.
        request = launcher + "\n@install " + staged_ps5sx2_note(wish.state_dir) + "\t" +
                  library::kPs5sx2LaunchNote + "\n";
    else if (app != nullptr)
        request = launcher + "\n"; // opens it; the game is picked there
    // Coming back: the helper waits for the game to close, then starts ORION.
    if (wish.return_on_close && !wish.self.empty())
        request += "@return " + wish.self + "\n@notify Close " + one_line(wish.title_name) +
                   " from the PS button menu to return to ORION\n";
    // How long it is played goes in ORION's own folder, which the helper
    // can write to (orion/playtime.hpp).
    if (!wish.self_path.empty())
        request += "@record " + wish.title_id + "\t" + wish.self_path + "/play-log.txt\n";
    return request;
}

} // namespace hui::orion
