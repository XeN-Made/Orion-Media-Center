// ORION Media Center - Removing titles: the question, the hold on Delete, the helper's request.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "library/library.hpp"
#include "ui/components/dialog.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace hui::orion
{

// What a removal does to a title.
enum class Removal : std::uint8_t
{
    home,  // off the home screen; its files stay
    erase, // from the console: its files and its place, or an installed app's uninstall
    file,  // a game's file (a disc's tracks with its sheet), or an ELF program's
};

// Seconds of Cross on Delete before anything is erased.
inline constexpr float kHoldToDelete = 1.5f;

// The lines of text the dialog that asks these questions shows
// (ui::DialogStyle::body_lines). A question about several titles says what
// happens, that it cannot be undone, how many ticked titles stay and their
// names: in German the first three fill the six lines a dialog shows by
// default, and in the wide pixel face they take seven. Nine leave the names
// two lines there, which hold half a dozen.
inline constexpr int kQuestionLines = 9;
// Dresses the dialog these questions are asked in: kQuestionLines lines, and
// its answers side by side only while their labels fit
// (ui::DialogButtons::fit). "Hold Cross to delete" beside Cancel was cut in
// German, in Hungarian and in the Pixel theme's wide face; there the two go
// one under the other, each as wide as the dialog.
void style_questions(ui::DialogStyle *style);

// The question before one title is removed. companions: the files that go
// with a game's (library::companion_files): they are named, so the player
// sees all that is erased.
//
//   dialog.open(orion::removal_question(orion::Removal::file, title, tracks), feedback);
ui::DialogContent removal_question(Removal kind, const library::Title &title,
                                   const std::vector<std::string> &companions);
// The question before several ticked titles are deleted. names: the ones
// that go, in any order; they are listed by name, after the warning and in
// one paragraph, so that what the dialog's lines cut is the end of the names
// and never the warning. kept: how many ticked ones stay (each has Remove…
// in its own menu).
ui::DialogContent removal_question(std::vector<std::string> names, int kept);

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
// tracks among them), apps handed to the system's uninstall, titles that
// could not be deleted.
std::string removal_note(int erased, int uninstalls, int failed);

} // namespace hui::orion
