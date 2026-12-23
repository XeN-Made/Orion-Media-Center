// ORION Media Center - Whether each of many files is there, reading each folder once.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A game kept on a server is on the console once it was played, and its
// cover says which. That is asked for every such game on a tab at every
// visit to the tab; asked of the file system one file at a time, it took
// longer than all the rest of the visit when a server lists thousands of
// games. The games of a system are the files of one folder, which holds the
// few that were fetched: FilesHere reads a folder's names once and answers
// from them.
//
//   orion::FilesHere files; // for one walk over the titles, then dropped
//   for (const library::Title &title : titles)
//   {
//       if (files.has(title.path))
//           ...
//   }
//
// has() says what stat() would of the path. The first files of a folder are
// asked of the file system as before: for a few, that is the least work,
// and a folder may hold far more files than are asked about. From then on
// the folder's names answer. A name the folder does not hold is not there.
// One it holds in other letters' case is left to stat(), since a drive may
// or may not tell the two apart, and so is everything in a folder that
// could not be read to its end. What was read of a folder is kept: a file
// that comes or goes afterwards is not noticed, which is why a FilesHere is
// made where it is used and never kept.
#pragma once

#include <string>
#include <unordered_map>
#include <vector>

namespace hui::orion
{

class FilesHere
{
  public:
    FilesHere() = default;
    // It points into itself (the folder asked about last).
    FilesHere(const FilesHere &) = delete;
    FilesHere &operator=(const FilesHere &) = delete;

    // Whether something of this path is there: a file, a folder, or a link
    // to one.
    bool has(const std::string &path);

    // How many files of a folder are asked of the file system before the
    // folder is read.
    static constexpr int kAskedFirst = 32;

  private:
    struct Folder
    {
        int asked = 0; // files of it asked about so far
        bool read = false;
        // Every name in it is known: it was read to its end, or is not
        // there at all.
        bool known = false;
        // Its names as they are, by their letters in lower case.
        std::unordered_map<std::string, std::vector<std::string>> names;
    };
    void read(const std::string &directory, Folder *folder);

    std::unordered_map<std::string, Folder> folders_;
    // The folder asked about last: the games of a tab follow one another
    // folder by folder.
    std::string last_directory_;
    Folder *last_ = nullptr;
    // A name in lower case, kept between calls so that none is made for
    // each file asked about.
    std::string folded_;
};

} // namespace hui::orion
