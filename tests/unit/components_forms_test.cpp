// ORION Media Center - Tests: Form, Stepper, ChoicePicker and TextField behaviour.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "component_fixture.hpp"
#include "ui/components/choice.hpp"
#include "ui/components/form.hpp"
#include "ui/components/stepper.hpp"
#include "ui/components/text_field.hpp"

#include <algorithm>
#include <gtest/gtest.h>
#include <string>
#include <vector>

namespace
{

using hui::Action;
using hui::Direction;
using hui::audio::Cue;
using hui::ui::ChoicePicker;
using hui::ui::Event;
using hui::ui::Form;
using hui::ui::Stepper;
using hui::ui::TextField;

enum Id
{
    kSwitch = 1,
    kChoice,
    kSlider,
    kStepper,
    kValue,
    kAction,
    kLocked,
    kFine,
};
constexpr int kValueRow = 6; // the index of the read-only row

class ComponentsForms : public hui::testing::ComponentFixture
{
  protected:
    ComponentsForms()
    {
        form_.add_header("Section");
        form_.add_toggle(kSwitch, "Switch", false).description = "What the switch does";
        form_.add_choice(kChoice, "Choice", {"One", "Two", "Three"}, 0);
        form_.add_slider(kSlider, "Slider", 50.0f, 0.0f, 100.0f, 10.0f).unit = " %";
        form_.add_stepper(kStepper, "Stepper", 4, 0, 10, 2);
        form_.add_header("More");
        form_.add_value(kValue, "Value", "Read only");
        form_.add_action(kAction, "Action");
        form_.add_toggle(kLocked, "Locked", true).disabled = true;
        form_.add_slider(kFine, "Fine", 0.0f, 0.0f, 100.0f, 1.0f);
        form_.set_bounds({100.0f, 100.0f, 800.0f, 260.0f});
    }

    // One input to a component, then half a second of animation.
    template <typename Component> Event send(Component &component, const hui::InputFrame &input)
    {
        feedback_.clear();
        const Event event = component.handle(input, feedback_);
        for (int i = 0; i < 30; ++i)
            component.update(kFrame);
        return event;
    }
    Event send(const hui::InputFrame &input)
    {
        return send(form_, input);
    }
    static hui::InputFrame repeat(Direction direction)
    {
        hui::InputFrame input = nav(direction);
        input.nav_repeat = true;
        return input;
    }
    // The pitch the last input asked this cue to play at; 0 when it did not.
    float pitch(Cue cue) const
    {
        for (const hui::audio::CueEvent &event : feedback_.cues)
        {
            if (event.cue == cue)
                return event.pitch;
        }
        return 0.0f;
    }

    Form form_;
};

// A direction that is held as the focus comes to the form, or as its rows
// come in, was pressed for something else: its repeats change no value.
TEST_F(ComponentsForms, LeavesADirectionHeldSinceBeforeAlone)
{
    form_.focus_row(kFine);
    form_.set_active(false);
    form_.set_active(true);
    for (int i = 0; i < 3; ++i)
        EXPECT_EQ(send(repeat(Direction::right)), Event::none);
    EXPECT_FLOAT_EQ(form_.slider_value(kFine), 0.0f);
    EXPECT_TRUE(feedback_.cues.empty());
    // A press of its own changes it, and so do that one's repeats.
    EXPECT_EQ(send(nav(Direction::right)), Event::changed);
    EXPECT_EQ(send(repeat(Direction::right)), Event::changed);
    EXPECT_FLOAT_EQ(form_.slider_value(kFine), 2.0f);
    form_.set_active(true); // it had the focus: nothing new
    EXPECT_EQ(send(repeat(Direction::right)), Event::changed);
    form_.enter();
    EXPECT_EQ(send(repeat(Direction::right)), Event::none);
    EXPECT_FLOAT_EQ(form_.slider_value(kFine), 3.0f);
    // Down may go on: it moves the focus and changes nothing.
    form_.focus_row(kSwitch);
    EXPECT_EQ(send(repeat(Direction::down)), Event::moved);
}

TEST_F(ComponentsForms, FocusSkipsHeadersAndReadOnlyRows)
{
    EXPECT_EQ(form_.focus_id(), kSwitch);
    EXPECT_EQ(send(nav(Direction::up)), Event::refused);
    for (int i = 0; i < 3; ++i)
        EXPECT_EQ(send(nav(Direction::down)), Event::moved);
    EXPECT_TRUE(asked(Cue::focus));
    EXPECT_EQ(form_.focus_id(), kStepper);
    EXPECT_EQ(send(nav(Direction::down)), Event::moved);
    EXPECT_EQ(form_.focus_id(), kAction);

    // The knob that lets read-only rows take the focus: they refuse confirm.
    form_.style.focus_values = true;
    EXPECT_EQ(send(nav(Direction::up)), Event::moved);
    EXPECT_EQ(form_.focus(), kValueRow);
    EXPECT_EQ(send(press(Action::confirm)), Event::refused);
}

// scroll_by looks through the rows without moving the focus, and stops at
// either end of them.
TEST_F(ComponentsForms, ScrollByMovesTheRowsNotTheFocus)
{
    const float top = form_.row_rect(1).y;
    form_.scroll_by(80.0f);
    for (int i = 0; i < 60; ++i)
        form_.update(kFrame);
    EXPECT_LT(form_.row_rect(1).y, top - 40.0f);
    EXPECT_EQ(form_.focus_id(), kSwitch);
    form_.scroll_by(100000.0f); // past the end: the last row stays in view
    for (int i = 0; i < 60; ++i)
        form_.update(kFrame);
    const hui::gfx::Rect last = form_.row_rect(form_.row_count() - 1);
    EXPECT_LE(last.y + last.h, 100.0f + 260.0f + 1.0f);
    form_.scroll_by(-100000.0f);
    for (int i = 0; i < 60; ++i)
        form_.update(kFrame);
    EXPECT_NEAR(form_.row_rect(1).y, top, 1.0f);
}

// Rows the focus skips stand before the first it can be on and after the
// last: they come into view with it. Where there are more of them than fit,
// up and down go on through them, a row at a time, and back the same way.
TEST_F(ComponentsForms, ReadOnlyRowsAtTheEndsAreSeen)
{
    constexpr float kTop = 100.0f;
    constexpr float kEnd = kTop + 260.0f;
    const auto build = [this](int before, int after)
    {
        form_.clear();
        form_.add_header("About");
        for (int i = 0; i < before; ++i)
            form_.add_value(100 + i, "Before", "Read only");
        for (int i = 0; i < 6; ++i)
            form_.add_toggle(1 + i, "Switch", false);
        for (int i = 0; i < after; ++i)
            form_.add_value(200 + i, "After", "Read only");
        form_.focus_row(1);
        for (int i = 0; i < 60; ++i)
            form_.update(kFrame);
    };
    const auto whole = [&](int index)
    {
        const hui::gfx::Rect row = form_.row_rect(index);
        return row.y > kTop - 0.5f && row.y + row.h < kEnd + 0.5f;
    };
    build(1, 2);
    EXPECT_TRUE(whole(0)); // the section's title
    EXPECT_TRUE(whole(1));
    EXPECT_TRUE(whole(form_.focus()));
    EXPECT_EQ(send(nav(Direction::up)), Event::refused); // nothing further up
    for (int i = 0; i < 5; ++i)
        send(nav(Direction::down));
    EXPECT_EQ(form_.focus_id(), 6);
    EXPECT_TRUE(whole(form_.focus()));
    EXPECT_TRUE(whole(form_.row_count() - 1));
    EXPECT_EQ(send(nav(Direction::down)), Event::refused);
    for (int i = 0; i < 5; ++i)
        send(nav(Direction::up));
    EXPECT_TRUE(whole(0));

    build(9, 9);
    EXPECT_TRUE(whole(form_.focus()));
    EXPECT_FALSE(whole(0));
    const float opened = form_.row_rect(form_.focus()).y;
    int up = 0;
    while (send(nav(Direction::up)) == Event::moved && ++up < 20)
    {
        EXPECT_TRUE(asked(Cue::focus));
        EXPECT_EQ(form_.focus_id(), 1);
    }
    EXPECT_EQ(up, 8);
    EXPECT_TRUE(asked(Cue::error));
    EXPECT_TRUE(whole(0));
    EXPECT_FALSE(whole(form_.focus()));
    for (int i = 0; i < 8; ++i)
    {
        EXPECT_FALSE(whole(form_.focus()) && i == 0);
        EXPECT_EQ(send(nav(Direction::down)), Event::moved);
        EXPECT_EQ(form_.focus_id(), 1);
    }
    EXPECT_NEAR(form_.row_rect(form_.focus()).y, opened, 0.5f); // back where it was
    for (int i = 0; i < 5; ++i)
        EXPECT_EQ(send(nav(Direction::down)), Event::moved);
    EXPECT_EQ(form_.focus_id(), 6);
    EXPECT_TRUE(whole(form_.focus()));
    EXPECT_FALSE(whole(form_.row_count() - 1));
    while (send(nav(Direction::down)) == Event::moved)
        EXPECT_EQ(form_.focus_id(), 6);
    EXPECT_TRUE(whole(form_.row_count() - 1));
    // The row in focus is out of sight: Cross and the sides show it again
    // first, and change nothing.
    EXPECT_FALSE(whole(form_.focus()));
    EXPECT_EQ(send(press(Action::confirm)), Event::moved);
    EXPECT_FALSE(form_.toggle_value(6));
    EXPECT_TRUE(whole(form_.focus()));
    EXPECT_EQ(send(press(Action::confirm)), Event::changed);
    EXPECT_TRUE(form_.toggle_value(6));
    form_.scroll_by(-100000.0f); // by the right stick, the same
    EXPECT_EQ(send(nav(Direction::left)), Event::moved);
    EXPECT_TRUE(form_.toggle_value(6));
    EXPECT_EQ(send(nav(Direction::left)), Event::changed);
}

// Built anew with a row more or less above it, a form goes back to the row
// the player was on, where it was on screen; to the one in its place when
// it is gone.
TEST_F(ComponentsForms, ItsPlaceIsKeptWhenItIsBuiltAnew)
{
    const auto build = [this](bool news, int gone)
    {
        form_.clear();
        form_.add_header("About");
        if (news)
            form_.add_action(50, "Install the update");
        for (int i = 1; i <= 9; ++i)
        {
            if (i != gone)
                form_.add_toggle(i, "Switch", false);
        }
        form_.set_bounds({100.0f, 100.0f, 800.0f, 260.0f});
    };
    build(false, 0);
    form_.focus_row(1);
    for (int i = 0; i < 7; ++i)
        send(nav(Direction::down));
    send(nav(Direction::up));
    send(nav(Direction::up)); // the row is at the view's top now
    EXPECT_EQ(form_.focus_id(), 6);
    const float at = form_.row_rect(form_.focus()).y;

    Form::Place place = form_.place();
    build(false, 0);
    form_.restore(place);
    EXPECT_EQ(form_.focus_id(), 6);
    EXPECT_NEAR(form_.row_rect(form_.focus()).y, at, 0.5f);
    form_.update(kFrame);
    EXPECT_NEAR(form_.row_rect(form_.focus()).y, at, 0.5f);

    place = form_.place();
    build(true, 0);
    form_.restore(place);
    form_.update(kFrame);
    EXPECT_EQ(form_.focus_id(), 6); // not the one that has its place now
    const hui::gfx::Rect row = form_.row_rect(form_.focus());
    EXPECT_GE(row.y, 100.0f - 0.5f);
    EXPECT_LE(row.y + row.h, 360.0f + 0.5f);

    place = form_.place();
    build(true, 6);
    form_.restore(place);
    EXPECT_EQ(form_.focus_id(), 7);

    // Looked down the rows by hand: they stay where they are.
    form_.set_focus(1);
    form_.scroll_by(150.0f);
    for (int i = 0; i < 60; ++i)
        form_.update(kFrame);
    const float seen = form_.row_rect(5).y;
    place = form_.place();
    build(true, 6);
    form_.restore(place);
    for (int i = 0; i < 60; ++i)
        form_.update(kFrame);
    EXPECT_NEAR(form_.row_rect(5).y, seen, 0.5f);

    // Rows of a list, by their places in it: found by what they are about.
    const auto list = [this](const std::vector<const char *> &names)
    {
        form_.clear();
        int id = 100;
        for (const char *name : names)
            form_.add_toggle(id++, name, false).key = name;
        form_.set_bounds({100.0f, 100.0f, 800.0f, 260.0f});
    };
    list({"Beta", "Gamma", "Delta"});
    form_.focus_row(101);
    place = form_.place();
    list({"Alpha", "Beta", "Gamma", "Delta"});
    form_.restore(place);
    EXPECT_EQ(form_.focus_id(), 102);
    list({"Beta", "Delta"}); // gone: whatever has its place
    form_.restore(place);
    EXPECT_EQ(form_.focus_id(), 101);

    form_.clear();
    form_.restore(place); // nothing to go back to
    EXPECT_EQ(form_.focus_id(), -1);
}

// A description longer than its line takes as many as description_lines
// lets it, and the row and the highlight unfold that far; a short one takes
// one. By default there is one, and what does not fit is cut.
// A read-only row is never in focus, so nothing would unfold what explains
// it: it always shows. Rows on end with the same words say them once.
TEST_F(ComponentsForms, AReadOnlyRowAlwaysShowsWhatExplainsIt)
{
    Form form;
    form.add_action(1, "Scan");
    form.add_value(2, "Address", "http://10.0.0.7").description = "Open it on a phone";
    form.add_value(3, "First folder", "/one").description = "Built in";
    form.add_value(4, "Second folder", "/two").description = "Built in";
    form.add_action(5, "Add a folder").description = "Pick one";
    form.set_bounds({100.0f, 100.0f, 900.0f, 700.0f});
    const auto shown = [&](const std::string &text)
    {
        for (int i = 0; i < 40; ++i)
            form.update(kFrame);
        hui::ui::Canvas frame = canvas();
        list_.keep_text(true);
        form.draw(frame);
        const std::vector<std::string> &texts = list_.kept_text();
        return std::count(texts.begin(), texts.end(), text);
    };
    EXPECT_EQ(shown("Open it on a phone"), 1);
    EXPECT_EQ(shown("Built in"), 1);
    EXPECT_EQ(shown("Pick one"), 0) << "a row that can be in focus waits for it";
    const float bare = form.row_rect(0).h;
    EXPECT_GT(form.row_rect(1).h, bare + 10.0f);
    EXPECT_NEAR(form.row_rect(2).h, bare, 0.5f);
    EXPECT_GT(form.row_rect(3).h, bare + 10.0f);
    EXPECT_NEAR(form.row_rect(2).y, form.row_rect(1).y + form.row_rect(1).h + form.style.gap, 0.5f);

    // The rows are where they are drawn: the last one's end is in view.
    form.set_bounds({100.0f, 100.0f, 900.0f, 200.0f});
    send(form, nav(Direction::down));
    EXPECT_EQ(form.focus_id(), 5);
    EXPECT_EQ(shown("Pick one"), 1);
    EXPECT_LE(form.row_rect(4).y + form.row_rect(4).h, 300.5f);

    form.style.focus_values = true; // the focus unfolds them, then
    form.set_bounds({100.0f, 100.0f, 900.0f, 700.0f});
    form.set_focus(0);
    EXPECT_EQ(shown("Built in"), 0);
    form.style.focus_values = false;
    form.style.describe_values = false;
    EXPECT_EQ(shown("Built in"), 0);
}

TEST_F(ComponentsForms, ALongDescriptionUnfoldsWhole)
{
    const std::string text = "What the first choice does is told here at some length, so that it "
                             "goes on for more than the one line there is room for in a form that "
                             "is only so wide, and a little further still";
    form_.row(kChoice)->description = text;
    const auto described = [&]
    {
        for (int i = 0; i < 40; ++i)
            form_.update(kFrame);
        hui::ui::Canvas frame = canvas();
        list_.keep_text(true);
        form_.draw(frame);
        // What is drawn between the row's label and the next row's.
        const std::vector<std::string> &texts = list_.kept_text();
        std::string shown;
        const float next = form_.row_rect(form_.focus() + 1).y;
        const float line = form_.row_rect(form_.focus()).y + form_.style.row_height * 0.8f;
        for (std::size_t i = 0; i < texts.size(); ++i)
        {
            const float at = list_.kept_text_at()[i].y;
            if (at > line && at < next)
                shown += (shown.empty() ? "" : " ") + texts[i];
        }
        return shown;
    };
    const float bare = form_.row_rect(2).h;
    EXPECT_EQ(described(), "What the switch does");
    const float one = form_.row_rect(1).h;
    EXPECT_GT(one, bare);
    send(nav(Direction::down));
    EXPECT_TRUE(described().ends_with("..."));
    EXPECT_NEAR(form_.row_rect(2).h, one, 0.5f);

    form_.style.description_lines = 4;
    described(); // the fonts are known from here on
    EXPECT_EQ(described(), text);
    const float unfolded = form_.row_rect(2).h;
    EXPECT_GT(unfolded, one + 1.9f * form_.style.description_size);
    EXPECT_NEAR(form_.row_rect(3).y, form_.row_rect(2).y + unfolded + form_.style.gap, 0.5f);
    send(nav(Direction::up));
    EXPECT_EQ(described(), "What the switch does");
    EXPECT_NEAR(form_.row_rect(1).h, one, 0.5f);

    form_.style.description_lines = 2;
    send(nav(Direction::down));
    EXPECT_TRUE(described().ends_with("..."));
    EXPECT_LT(form_.row_rect(2).h, unfolded);

    // Told its fonts beforehand, a form opens as it stays.
    Form fresh;
    fresh.style.description_lines = 4;
    fresh.add_toggle(kSwitch, "Switch", false).description = text;
    fresh.add_action(kAction, "Action");
    fresh.set_bounds({100.0f, 100.0f, 800.0f, 600.0f});
    fresh.measure(fonts_);
    fresh.update(kFrame);
    EXPECT_NEAR(fresh.row_rect(0).h, unfolded, 0.5f);
}

TEST_F(ComponentsForms, ToggleFlipsWithConfirmAndDirections)
{
    EXPECT_EQ(send(press(Action::confirm)), Event::changed);
    EXPECT_TRUE(form_.toggle_value(kSwitch));
    EXPECT_EQ(form_.changed_id(), kSwitch);
    EXPECT_GT(pitch(Cue::toggle), 1.0f); // up for on

    EXPECT_EQ(send(nav(Direction::right)), Event::refused); // it is on already
    EXPECT_EQ(send(nav(Direction::left)), Event::changed);
    EXPECT_FALSE(form_.toggle_value(kSwitch));
    EXPECT_GT(pitch(Cue::toggle), 0.0f);
    EXPECT_LT(pitch(Cue::toggle), 1.0f); // down for off
}

TEST_F(ComponentsForms, ChoiceCyclesAndWrapIsAKnob)
{
    form_.focus_row(kChoice);
    EXPECT_TRUE(form_.uses_horizontal());
    EXPECT_EQ(send(nav(Direction::left)), Event::changed); // wraps by default
    EXPECT_EQ(form_.choice_index(kChoice), 2);
    EXPECT_EQ(form_.choice_text(kChoice), "Three");
    EXPECT_EQ(form_.changed_id(), kChoice);
    EXPECT_TRUE(asked(Cue::toggle));

    form_.style.wrap_choices = false;
    EXPECT_EQ(send(nav(Direction::right)), Event::refused);
    EXPECT_TRUE(asked(Cue::error));
    EXPECT_EQ(form_.choice_index(kChoice), 2);
    // Confirm always finds a next option.
    EXPECT_EQ(send(press(Action::confirm)), Event::changed);
    EXPECT_EQ(form_.choice_index(kChoice), 0);
}

TEST_F(ComponentsForms, SliderStepsClampsAndStaysQuietOnRepeat)
{
    form_.focus_row(kSlider);
    EXPECT_EQ(send(nav(Direction::right)), Event::changed);
    EXPECT_FLOAT_EQ(form_.slider_value(kSlider), 60.0f);
    EXPECT_EQ(form_.changed_id(), kSlider);
    const float low = pitch(Cue::slider);
    EXPECT_GT(low, 0.0f);
    EXPECT_EQ(form_.slider_text(*form_.row(kSlider)), "60 %");

    form_.set_slider(kSlider, 90.0f);
    EXPECT_EQ(send(nav(Direction::right)), Event::changed);
    EXPECT_GT(pitch(Cue::slider), low); // the pitch follows the value
    EXPECT_EQ(send(nav(Direction::right)), Event::refused);
    EXPECT_TRUE(asked(Cue::error));
    EXPECT_EQ(send(repeat(Direction::right)), Event::refused);
    EXPECT_TRUE(feedback_.cues.empty());
    EXPECT_FLOAT_EQ(form_.slider_value(kSlider), 100.0f);
}

TEST_F(ComponentsForms, HeldSliderAccelerates)
{
    form_.focus_row(kFine);
    EXPECT_EQ(send(nav(Direction::right)), Event::changed);
    for (int i = 0; i < 5; ++i)
        send(repeat(Direction::right));
    EXPECT_FLOAT_EQ(form_.slider_value(kFine), 6.0f);
    // The seventh step of a hold is fast_factor steps long.
    send(repeat(Direction::right));
    EXPECT_FLOAT_EQ(form_.slider_value(kFine), 10.0f);
    // A fresh press is a single step again.
    send(nav(Direction::left));
    EXPECT_FLOAT_EQ(form_.slider_value(kFine), 9.0f);
}

TEST_F(ComponentsForms, StepperRowHonoursItsRange)
{
    form_.focus_row(kStepper);
    for (int i = 0; i < 3; ++i)
        EXPECT_EQ(send(nav(Direction::right)), Event::changed);
    EXPECT_EQ(form_.stepper_value(kStepper), 10);
    EXPECT_EQ(form_.changed_id(), kStepper);
    EXPECT_TRUE(asked(Cue::slider));
    EXPECT_EQ(send(nav(Direction::right)), Event::refused);
    EXPECT_EQ(send(nav(Direction::left)), Event::changed);
    EXPECT_EQ(form_.stepper_value(kStepper), 8);
    EXPECT_EQ(send(press(Action::confirm)), Event::none); // nothing to confirm
}

TEST_F(ComponentsForms, ActionActivatesAndDisabledRowsRefuse)
{
    form_.focus_row(kAction);
    EXPECT_FALSE(form_.uses_horizontal());
    // Left and right are the screen's to use on a row that has no use for them.
    EXPECT_EQ(send(nav(Direction::right)), Event::none);
    EXPECT_TRUE(feedback_.cues.empty());
    EXPECT_EQ(send(press(Action::confirm)), Event::activated);
    EXPECT_EQ(form_.changed_id(), kAction);
    EXPECT_TRUE(asked(Cue::select));

    form_.focus_row(kLocked);
    EXPECT_EQ(send(press(Action::confirm)), Event::refused);
    EXPECT_EQ(send(nav(Direction::left)), Event::refused);
    EXPECT_TRUE(form_.toggle_value(kLocked));
    EXPECT_EQ(send(press(Action::back)), Event::cancelled);
    EXPECT_TRUE(asked(Cue::back));
}

TEST_F(ComponentsForms, SettersAreSilentAndStateSurvivesRestyling)
{
    form_.set_toggle(kSwitch, true);
    form_.set_choice(kChoice, 1);
    form_.set_slider(kSlider, 250.0f); // clamped
    form_.set_stepper(kStepper, 6);
    form_.set_value_text(kValue, "Changed");
    form_.focus_row(kSlider);

    form_.style.theme = hui::ui::themes()[5];
    form_.style.compact = true;
    form_.style.values_right = false;
    form_.style.panel = true;
    for (int i = 0; i < 30; ++i)
        form_.update(kFrame);

    EXPECT_TRUE(feedback_.cues.empty());
    EXPECT_TRUE(form_.toggle_value(kSwitch));
    EXPECT_EQ(form_.choice_index(kChoice), 1);
    EXPECT_FLOAT_EQ(form_.slider_value(kSlider), 100.0f);
    EXPECT_EQ(form_.stepper_value(kStepper), 6);
    EXPECT_EQ(form_.value_text(kValue), "Changed");
    EXPECT_EQ(form_.focus_id(), kSlider);
    // An id the form does not have reads as nothing and writes nowhere.
    form_.set_toggle(99, true);
    EXPECT_FALSE(form_.toggle_value(99));
    EXPECT_EQ(form_.row(99), nullptr);
}

TEST_F(ComponentsForms, ScrollKeepsTheFocusedRowInsideAndHelpFollowsIt)
{
    EXPECT_EQ(form_.help_text(), "What the switch does");
    for (int i = 0; i < 8; ++i)
        send(nav(Direction::down));
    EXPECT_EQ(form_.focus_id(), kFine);
    EXPECT_TRUE(form_.help_text().empty());
    EXPECT_EQ(send(nav(Direction::down)), Event::refused);
    const hui::gfx::Rect row = form_.row_rect(form_.focus());
    EXPECT_GE(row.y, 100.0f - 0.5f);
    EXPECT_LE(row.y + row.h, 360.0f + 0.5f);

    form_.style.wrap = true;
    EXPECT_EQ(send(nav(Direction::down)), Event::moved);
    EXPECT_EQ(form_.focus_id(), kSwitch);
    // The focused row is taller by its description line.
    EXPECT_GT(form_.row_rect(form_.focus()).h, form_.row_rect(2).h);
}

TEST_F(ComponentsForms, StandaloneStepper)
{
    Stepper stepper;
    stepper.set_range(0, 30, 4);
    stepper.set_value(28);
    stepper.set_suffix(" px");
    EXPECT_EQ(stepper.text(), "28 px");
    EXPECT_EQ(send(stepper, nav(Direction::right)), Event::changed);
    EXPECT_EQ(stepper.value(), 30); // lands on the limit, off the step grid
    EXPECT_TRUE(asked(Cue::slider));
    EXPECT_EQ(send(stepper, nav(Direction::right)), Event::refused);
    EXPECT_TRUE(asked(Cue::error));
    EXPECT_EQ(send(stepper, nav(Direction::left)), Event::changed);
    EXPECT_EQ(stepper.value(), 28); // ... and back onto it

    stepper.style.wrap = true;
    stepper.set_value(30);
    EXPECT_EQ(send(stepper, nav(Direction::right)), Event::changed);
    EXPECT_EQ(stepper.value(), 0);
    EXPECT_FLOAT_EQ(stepper.fraction(), 0.0f);

    stepper.format = [](int value) { return value == 0 ? std::string("Off") : std::string("On"); };
    EXPECT_EQ(stepper.text(), "Off");
    EXPECT_EQ(send(stepper, press(Action::back)), Event::cancelled);
}

TEST_F(ComponentsForms, StandaloneChoicePicker)
{
    ChoicePicker picker;
    picker.set_options({"Low", "Medium", "High"});
    picker.set_index(2);
    EXPECT_EQ(picker.value(), "High");
    EXPECT_EQ(send(picker, nav(Direction::right)), Event::changed); // wraps
    EXPECT_EQ(picker.index(), 0);
    EXPECT_GT(pitch(Cue::toggle), 1.0f);

    picker.style.wrap = false;
    EXPECT_EQ(send(picker, nav(Direction::left)), Event::refused);
    EXPECT_EQ(picker.index(), 0);
    EXPECT_EQ(send(picker, press(Action::confirm)), Event::changed);
    EXPECT_EQ(picker.index(), 1);

    picker.style.confirm_cycles = false;
    EXPECT_EQ(send(picker, press(Action::confirm)), Event::activated);
    EXPECT_TRUE(asked(Cue::select));
    EXPECT_EQ(picker.index(), 1);

    ChoicePicker empty;
    EXPECT_TRUE(empty.value().empty());
    EXPECT_EQ(send(empty, nav(Direction::right)), Event::refused);
}

TEST_F(ComponentsForms, TextFieldEditsAndReportsConfirm)
{
    TextField field;
    field.style.max_length = 5;
    EXPECT_TRUE(field.insert("h\xC3\xA9llo world")); // cut to five characters, not bytes
    EXPECT_EQ(field.text(), "h\xC3\xA9llo");
    EXPECT_EQ(field.length(), 5);
    EXPECT_TRUE(field.full());
    EXPECT_FALSE(field.insert('x'));

    feedback_.clear();
    EXPECT_EQ(field.insert('x', feedback_), Event::refused);
    EXPECT_TRUE(asked(Cue::error));
    feedback_.clear();
    EXPECT_EQ(field.backspace(feedback_), Event::changed);
    EXPECT_TRUE(asked(Cue::erase));
    EXPECT_EQ(field.text(), "h\xC3\xA9ll");
    feedback_.clear();
    EXPECT_EQ(field.insert('!', feedback_), Event::changed);
    EXPECT_TRUE(asked(Cue::type));
    EXPECT_FALSE(field.insert('\n')); // one line only

    for (int i = 0; i < 4; ++i)
        EXPECT_TRUE(field.backspace());
    EXPECT_EQ(field.text(), "h");
    EXPECT_TRUE(field.backspace());
    EXPECT_FALSE(field.backspace());
    field.set_text("abc");
    field.clear();
    EXPECT_TRUE(field.text().empty());

    EXPECT_EQ(send(field, press(Action::confirm)), Event::activated);
    EXPECT_TRUE(asked(Cue::select));
    field.set_disabled(true);
    EXPECT_EQ(send(field, press(Action::confirm)), Event::refused);

    // The helper line, and the error that replaces it, need room.
    const float bare = field.preferred_height();
    field.set_error("Too short");
    EXPECT_GT(field.preferred_height(), bare);
    EXPECT_EQ(field.error(), "Too short");
}

TEST_F(ComponentsForms, DrawsInEveryThemeAndVariant)
{
    using hui::ui::HighlightKind;
    Stepper stepper;
    stepper.set_range(0, 10);
    stepper.set_bounds({100.0f, 400.0f, 240.0f, 56.0f});
    stepper.set_active(true);
    ChoicePicker picker;
    picker.set_options({"One", "Two", "Three"});
    picker.set_bounds({400.0f, 400.0f, 360.0f, 56.0f});
    picker.set_active(true);
    TextField field;
    field.set_label("Name");
    field.set_placeholder("Nobody yet");
    field.set_helper("Shown to other players");
    field.set_bounds({100.0f, 500.0f, 420.0f, 130.0f});
    field.set_active(true);
    // Draw them mid-animation: a change, a refusal and a focus fading in.
    send(stepper, nav(Direction::right));
    send(picker, nav(Direction::right));
    stepper.update(kFrame);
    picker.update(kFrame);
    field.update(kFrame);
    form_.focus_row(kAction);
    form_.row(kAction)->danger = true;

    int variant = 0;
    for (const hui::ui::Theme &theme : hui::ui::themes())
    {
        for (HighlightKind kind :
             {HighlightKind::ring, HighlightKind::fill, HighlightKind::tint, HighlightKind::bar,
              HighlightKind::underline, HighlightKind::glow, HighlightKind::none})
        {
            ++variant;
            form_.style.theme = theme;
            form_.style.highlight.kind = kind;
            form_.style.compact = variant % 2 == 0;
            form_.style.panel = variant % 3 == 0;
            form_.style.dividers = variant % 3 == 1;
            form_.style.values_right = variant % 4 != 0;
            form_.style.description_inline = variant % 5 != 0;
            form_.style.stepper_buttons = variant % 2 == 0 ? hui::ui::StepperButtons::plain
                                                           : hui::ui::StepperButtons::surface;
            form_.update(kFrame);
            stepper.style.theme = theme;
            stepper.style.buttons = form_.style.stepper_buttons;
            stepper.style.boxed = variant % 3 == 0;
            picker.style.theme = theme;
            picker.style.boxed = variant % 2 == 0;
            picker.style.dots = variant % 3 != 0;
            field.style.theme = theme;
            field.style.password = variant % 2 == 0;
            field.style.max_length = variant % 3 == 0 ? 8 : 0;
            field.set_text(variant % 4 == 0 ? "" : "A rather long value for a field");
            field.set_error(variant % 5 == 0 ? "Not like this" : "");

            {
                hui::ui::Canvas target = canvas();
                form_.draw(target);
                expect_drawn(theme.id);
            }
            hui::ui::Canvas target = canvas();
            stepper.draw(target);
            picker.draw(target);
            field.draw(target);
            expect_drawn(theme.id);
        }
    }
}

} // namespace
