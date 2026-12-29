// ORION Media Center - Files saved behind the frame, on a thread of their own.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// To write even a small file for good (save::write_atomic: flushed to the drive,
// then put in its place) takes a PS5 a frame or two, and the picture stands still
// that long: at every turn of a tab, for one, as the tab ORION opens on is
// remembered. What is saved because a button was pressed is handed over:
//
//   save::Saver saver;               // main(), before the first frame
//   save::write_soon(path, text);    // on the frame: it is back at once
//   save::read_file(path, &text);    // has it, whether it is written yet or not
//   save::errand(work);              // when those files are there: what they are for
//   save::settle();                  // before the app ends: they are on the drive
//
// Where there is no Saver (the PC preview, the tools) all of it is done on the
// spot.

#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <thread>

namespace hui::save
{

// While it lives, what is handed over is done on its threads: files on one, in
// their order, and errands on another, for one may wait long for its answer.
// There is one at a time. Its end waits for what is left.
class Saver
{
  public:
    // Told of a file that could not be written, on the thread that tried.
    using Failed = std::function<void(const std::string &path, const std::string &error)>;
    explicit Saver(Failed failed = {});
    ~Saver();
    Saver(const Saver &) = delete;
    Saver &operator=(const Saver &) = delete;

  private:
    std::thread files_;
    std::thread errands_;
};

// The file as write_atomic() writes it, soon. Of several texts for one file only
// the last is written, when none of them was yet. Returns an error, where it was
// written on the spot, or "".
std::string write_soon(const std::string &path, std::string data);

// Takes the file away, soon: after what was handed over for it before.
void remove_soon(const std::string &path);

// Something slow that needs the files handed over before it: it is done once
// those are written, one errand after the other. It runs on another thread.
void errand(std::function<void()> work);

// Waits until the files handed over so far are written.
void settle();
// And until the errands so far are done. (Not from an errand.)
void finish();

// ---- for save_file.cpp, and tests ----

// What a file will hold, if it waits to be written or is being written now.
enum class Waiting : std::uint8_t
{
    no,
    text,    // this, in *data
    removed, // nothing: it will be gone
};
Waiting waiting(const std::string &path, std::string *data);
// It is about to be written on the spot: what waits for it is older, and is
// dropped; an older one that is being written now is waited for.
void make_way(const std::string &path);
bool being_written(const std::string &path);

} // namespace hui::save
