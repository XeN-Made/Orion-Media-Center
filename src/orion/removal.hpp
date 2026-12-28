// ORION Media Center - Removing titles: the question, the hold on Delete, the helper's request.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "library/library.hpp"
#include "ui/components/dialog.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace hui::orion
{

// What a removal does to a title.
enum class Removal : std::uint8_t
{
    home,  // off the home screen; its files stay
    erase, // from the console: its files and its place, or an installed app's uninstall
    file,  // a game's file (a disc's tracks with its sheet; its folder, where the
           // game is one: library::game_folder), or an ELF program's
};

// Whether the folder a game is can go with it: it holds that game and nothing
// else. Not the top folder of a drive, one that games are looked for in (or
// that such a one is in), nor one that another title is in. True for a game
// that is no folder.
bool in_own_folder(const library::Title &game, const library::Library &library);

// Seconds of Cross on Delete before anything is erased.
inline constexpr float kHoldToDelete = 1.5f;

// The lines of text the dialog that asks these questions shows
// (ui::DialogStyle::body_lines). A question about several titles says what
// happens, that it cannot be undone, how many of them are folders, how many
// ticked titles stay and why, and the names of those that go: in German all
// but the names are more than the six lines a dialog shows by default, and in
// the wide pixel face they take eleven with three such reasons. Thirteen
// leave the names two lines there, which hold half a dozen, and are the most
// the screen has room for.
inline constexpr int kQuestionLines = 13;
// Dresses the dialog these questions are asked in: kQuestionLines lines, three
// of them for the title (a name too long even for those is what is cut, not
// the question), and its answers side by side only while their labels fit
// (ui::DialogButtons::fit). "Hold Cross to delete" beside Cancel was cut in
// German, in Hungarian and in the Pixel theme's wide face; there the two go
// one under the other, each as wide as the dialog.
void style_questions(ui::DialogStyle *style);

// The question before one title is removed. companions: the files that go
// with a game's (library::companion_files); others: the games that go with it
// (archive_mates). Both are named, so the player sees all that is erased.
//
//   dialog.open(orion::removal_question(orion::Removal::file, title, tracks), feedback);
ui::DialogContent removal_question(Removal kind, const library::Title &title,
                                   const std::vector<std::string> &companions,
                                   const std::vector<std::string> &others = {});
// The names of the other games in the archive a game is in. The archive is
// the file that is deleted, and they go with it. None for any other title.
std::vector<std::string> archive_mates(const std::vector<library::Title> &titles,
                                       const library::Title &game);
// What is said of several ticked titles besides the names of those that go.
struct TickedCounts
{
    // How many of those that go are games that are folders: with everything
    // in them, which "Game files are erased" does not say.
    int folders = 0;
    // How many stay and have Remove… in their own menus: a ShadowMountPlus
    // title, which is removed while ORION is closed, and a game in an archive
    // with one that is not ticked. The archive would take that one too, and
    // nothing goes here that was not ticked.
    int kept = 0;
    // How many stay since the folder they are holds more than the game
    // (in_own_folder). Their own menus refuse them too: not where to send
    // the player.
    int shared = 0;
    // How many games and ELF programs have no file here to delete: a
    // server's games, and those on a drive that is not plugged in.
    int away = 0;
};
// The question before several ticked titles are deleted. names: the ones
// that go, in any order; they are listed by name, after the warning and in
// one paragraph, so that what the dialog's lines cut is the end of the names
// and never the warning.
ui::DialogContent removal_question(std::vector<std::string> names, const TickedCounts &ticked);

// The Delete button's label for the seconds Cross has been held on it.
std::string delete_label(float held);

// Cross held on a Delete button, so a stray press never erases anything.
//
//   switch (hold.update(cross_is_down, dt))
//   {
//   case orion::DeleteHold::Step::fire:  ... delete ...
//   case orion::DeleteHold::Step::label: ... the button says delete_label(hold.held()) ...
//   }
class DeleteHold
{
  public:
    enum class Step : std::uint8_t
    {
        nothing,
        label, // the button's label changed: delete_label(held())
        fire,  // held long enough: delete now
    };
    // holding: Cross is down on the Delete button in this frame. Let go too
    // soon, the count starts over and nothing happens.
    Step update(bool holding, float dt);
    void reset()
    {
        held_ = 0.0f;
    }
    float held() const
    {
        return held_;
    }

  private:
    float held_ = 0.0f;
};

// A name with nothing in it that ends a line: for a line of a request to the
// launch helper, and for the names a question lists.
std::string one_line(std::string text);

// What the launch helper is asked for a removal. ShadowMountPlus touches no
// game while one is open, and ORION is one: the helper does it once ORION has
// closed, then opens ORION again (payload/launcher, "@remove"), and says how
// it went in <self_path>/remove-result.txt.
std::string removal_request(const std::string &self, const std::string &self_path, Removal kind,
                            const library::Title &title);

// The helper's answer: "<home|erase> <0|1> <title ID>\t<message>".
struct RemovalResult
{
    Removal kind = Removal::erase;
    bool ok = false;
    std::string id;
    std::string message; // why not, when it did not work
};
// False when the text is no answer.
bool read_removal_result(std::string_view text, RemovalResult *result);

// What deleting several titles came to, in one line: files erased (a disc's
// tracks among them), games' folders that are being deleted, apps handed to
// the system's uninstall, titles that could not be deleted. Of the four,
// those there are.
std::string removal_note(int erased, int folders, int uninstalls, int failed);

// The library lists a title whose file was deleted until it is read again,
// and removed holds its ID meanwhile: it is on no tab (orion/tab_titles.hpp).
// This lets go of the games and ELF programs that are back: the file is there
// again, copied or downloaded, or a server has the game, to be fetched from.
// Not of those whose folder is being deleted still (going: the files that
// start them, which are erased last).
void forget_returned(std::unordered_set<std::string> *removed,
                     const std::vector<library::Title> &titles,
                     const std::unordered_set<std::string> &going = {});

// The library's emulators and systems without those games: the numbers of
// the ones left, and no system whose last one went. The library counts them
// all until it is read again, and that system's tab stood there empty.
library::Emulator emulator_left(const library::Library &library,
                                const std::unordered_set<std::string> &removed);

} // namespace hui::orion
