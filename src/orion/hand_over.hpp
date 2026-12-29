// ORION Media Center - A start, a removal or an update handed to the launch helper.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// What ORION asks of the launch helper goes into files: the request, before it
// what the title that starts reads (RetroArch's arguments, the save state it goes
// on from), and then the helper itself goes to the console's ELF loader. Each
// file is flushed to the drive, a save state can be large and a loader busy, and
// for all of it the picture stood still, just as the game's case comes out of the
// shelf. So it is an errand (core/saver.hpp), and the frame asks how it went:
//
//   hand_over_.begin(std::move(load));
//   if (auto done = hand_over_.take())          // every frame; once it is over
//       if (done->is == orion::HandOver::Is::sent)
//           helper_.expect(done->before);       // orion/helper_watch.hpp

#pragma once

#include "orion/helper_watch.hpp"

#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace hui::orion
{

// Where a console's ELF loader listens.
inline constexpr int kLoaderPort = 9021;

class HandOver
{
  public:
    struct File
    {
        std::string path;
        std::string text;
    };
    struct Load
    {
        // The save state a game goes on from, and the one RetroArch loads by
        // itself: copied there, unless it is that one. Empty for none.
        std::string state;
        std::string state_to;
        // Written next, in this order, and open to every app (save::write_atomic):
        // ORION's sandbox makes files for ORION alone, and RetroArch's launcher,
        // which decides what to do before it repairs the permissions in its
        // folder, would read its defaults instead.
        std::vector<File> files;
        std::string request;   // what the helper is asked (orion/launch_request.hpp)
        std::string state_dir; // where the request goes, and the helper's log
        std::string app_dir;   // ORION's own folder, which may have that log too
        std::string helper;    // the file the helper is in
    };
    enum class Is : std::uint8_t
    {
        sent,       // the loader took the helper; whether it runs, HelperWatch sees
        no_state,   // the save state could not be read, or not be put there
        no_file,    // `file` could not be written
        no_request, // nor the request
        no_helper,  // the helper's file is not there
        no_loader,  // `error` is what the loader answered: an errno, or kLaunchUnsupported
    };
    struct Outcome
    {
        Is is = Is::sent;
        std::string file;
        int error = 0;
        HelperWatch::Before before; // for HelperWatch::expect()
    };

    // One at a time. Of an earlier one nothing more is told; it is done first
    // all the same.
    void begin(Load load);
    bool under_way() const;
    // Told once, when it is over. Where it was not sent there is no request left.
    std::optional<Outcome> take();

  private:
    struct Shared
    {
        std::atomic<bool> done{false};
        Outcome outcome;
    };
    std::shared_ptr<Shared> now_;
};

} // namespace hui::orion
