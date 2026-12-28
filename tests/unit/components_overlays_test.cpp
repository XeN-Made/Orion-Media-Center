// ORION Media Center - Tests: Dialog, Sheet, ToastStack and Tooltip behaviour.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "component_fixture.hpp"
#include "ui/components/dialog.hpp"
#include "ui/components/sheet.hpp"
#include "ui/components/toast.hpp"
#include "ui/components/tooltip.hpp"

#include <gtest/gtest.h>

#include <iterator>
#include <string>
#include <vector>

namespace
{

using hui::Action;
using hui::Direction;
using hui::audio::Cue;
using hui::gfx::Rect;
using hui::ui::ButtonKind;
using hui::ui::Dialog;
using hui::ui::DialogContent;
using hui::ui::Event;
using hui::ui::Sheet;
using hui::ui::SheetEdge;
using hui::ui::StatusKind;
using hui::ui::ToastAnchor;
using hui::ui::ToastStack;
using hui::ui::Tooltip;
using hui::ui::TooltipPlacement;

class ComponentsOverlays : public hui::testing::ComponentFixture
{
  protected:
    static DialogContent destructive()
    {
        DialogContent content;
        content.icon = StatusKind::danger;
        content.title = "Delete this save?";
        content.body = "Slot 2, Lantern Pass, 63 hours. This cannot be undone.";
        content.buttons = {{"Cancel", ButtonKind::secondary, false},
                           {"Delete", ButtonKind::primary, true}};
        content.default_button = 1; // asks for the destructive one
        return content;
    }
    // The same question with an answer no button of a row can hold.
    static DialogContent wordy()
    {
        DialogContent content = destructive();
        content.buttons[1].label = "Hold the button down until every one of them is gone";
        return content;
    }

    Event send(Dialog &dialog, const hui::InputFrame &input)
    {
        feedback_.clear();
        const Event event = dialog.handle(input, feedback_);
        settle(dialog);
        return event;
    }

    template <typename Component> void settle(Component &component, float seconds = 1.0f)
    {
        for (int i = 0, frames = static_cast<int>(seconds / kFrame); i < frames; ++i)
            component.update(kFrame);
    }

    int count(Cue cue) const
    {
        int total = 0;
        for (const hui::audio::CueEvent &event : feedback_.cues)
            total += event.cue == cue ? 1 : 0;
        return total;
    }

    // Runs the toast stack for a while, keeping every cue it asks for.
    void run(ToastStack &toasts, float seconds)
    {
        for (int i = 0, frames = static_cast<int>(seconds / kFrame); i < frames; ++i)
            toasts.update(kFrame, feedback_);
    }
};

TEST_F(ComponentsOverlays, DialogOpensOnTheSafeButton)
{
    Dialog dialog;
    EXPECT_FALSE(dialog.is_open());
    EXPECT_FALSE(dialog.visible());
    dialog.open(destructive(), feedback_);
    EXPECT_TRUE(dialog.is_open());
    EXPECT_TRUE(asked(Cue::modal_open));
    EXPECT_EQ(dialog.focus(), 0);
    EXPECT_EQ(dialog.choice(), -1);

    // Without a destructive button the default is honoured.
    DialogContent plain = destructive();
    plain.buttons[1].destructive = false;
    dialog.open(plain, feedback_);
    EXPECT_EQ(dialog.focus(), 1);

    // No buttons at all: the dialog still has an answer.
    dialog.open(DialogContent{}, feedback_);
    ASSERT_EQ(dialog.content().buttons.size(), 1u);
    EXPECT_EQ(dialog.focus(), 0);
}

TEST_F(ComponentsOverlays, DialogMovesBetweenButtonsAndRefusesAtTheEnds)
{
    Dialog dialog;
    dialog.open(destructive(), feedback_);
    EXPECT_EQ(send(dialog, nav(Direction::left)), Event::refused);
    EXPECT_TRUE(asked(Cue::error));
    EXPECT_EQ(send(dialog, nav(Direction::right)), Event::moved);
    EXPECT_TRUE(asked(Cue::focus));
    EXPECT_EQ(dialog.focus(), 1);
    hui::InputFrame held = nav(Direction::right);
    held.nav_repeat = true;
    EXPECT_EQ(send(dialog, held), Event::refused);
    EXPECT_TRUE(feedback_.cues.empty());
    // A row ignores the other axis; a stack uses it.
    EXPECT_EQ(send(dialog, nav(Direction::up)), Event::none);
    dialog.style.buttons = hui::ui::DialogButtons::stacked;
    EXPECT_EQ(send(dialog, nav(Direction::up)), Event::moved);
    EXPECT_EQ(dialog.focus(), 0);
    EXPECT_EQ(send(dialog, nav(Direction::left)), Event::none);
}

TEST_F(ComponentsOverlays, DialogConfirmGivesTheChoiceAndCloses)
{
    Dialog dialog;
    dialog.open(destructive(), feedback_);
    settle(dialog);
    feedback_.clear();
    dialog.handle(nav(Direction::right), feedback_);
    feedback_.clear();
    EXPECT_EQ(dialog.handle(press(Action::confirm), feedback_), Event::activated);
    EXPECT_TRUE(asked(Cue::select));
    EXPECT_EQ(dialog.choice(), 1);
    EXPECT_FALSE(dialog.is_open());
    EXPECT_TRUE(dialog.visible()); // still animating out
    settle(dialog, 2.0f);
    EXPECT_FALSE(dialog.visible());
    // Closed, it takes no input.
    EXPECT_EQ(send(dialog, press(Action::confirm)), Event::none);

    dialog.style.close_on_activate = false;
    dialog.open(feedback_);
    EXPECT_EQ(send(dialog, press(Action::confirm)), Event::activated);
    EXPECT_TRUE(dialog.is_open());
}

TEST_F(ComponentsOverlays, DialogBackCancelsUnlessItMustBeAnswered)
{
    Dialog dialog;
    dialog.open(destructive(), feedback_);
    EXPECT_EQ(send(dialog, press(Action::back)), Event::cancelled);
    EXPECT_TRUE(asked(Cue::modal_close));
    EXPECT_FALSE(dialog.is_open());
    EXPECT_EQ(dialog.choice(), -1);

    dialog.style.dismissable = false;
    dialog.open(feedback_);
    EXPECT_EQ(send(dialog, press(Action::back)), Event::refused);
    EXPECT_TRUE(dialog.is_open());
}

TEST_F(ComponentsOverlays, DialogPanelFollowsItsTextAndAlignment)
{
    Dialog dialog;
    dialog.set_content(destructive());
    hui::ui::Canvas target = canvas();
    const Rect small = dialog.panel_rect(target);
    EXPECT_FLOAT_EQ(small.w, dialog.style.width);
    EXPECT_NEAR(small.cy(), 540.0f, 1.0f);

    DialogContent wordy = destructive();
    wordy.body = "One sentence is not enough here. The panel has to grow with the text it is "
                 "given, line by line, until the limit of lines is reached and the rest is cut.";
    dialog.set_content(wordy);
    const Rect tall = dialog.panel_rect(target);
    EXPECT_GT(tall.h, small.h + dialog.style.body_size);

    dialog.style.align = hui::ui::DialogAlign::bottom;
    const Rect low = dialog.panel_rect(target);
    EXPECT_NEAR(low.y + low.h, 1080.0f - dialog.style.bottom_margin, 0.5f);

    // Restyling keeps what is open and where the focus is.
    dialog.open(feedback_);
    dialog.set_focus(1);
    dialog.style.theme = hui::ui::themes()[5];
    settle(dialog);
    EXPECT_TRUE(dialog.is_open());
    EXPECT_EQ(dialog.focus(), 1);
}

// A title too long for its lines loses the end of the name in it, once the
// dialog knows which of its words are one; else its own end.
TEST_F(ComponentsOverlays, DialogShortensTheNameInItsTitle)
{
    const std::string name = "The Extraordinarily Long Voyage of the Paper Lantern Around the "
                             "Harbour and Back Again Before the Tide";
    DialogContent content;
    content.title = "Delete " + name + "?";
    content.buttons = {{"Cancel"}, {"Delete"}};
    const auto title = [&]()
    {
        Dialog dialog;
        hui::ui::Canvas target = canvas();
        dialog.open(content, feedback_);
        list_.keep_text(true);
        list_.clear();
        dialog.draw(target);
        std::string read;
        for (const std::string &line : list_.kept_text())
        {
            if (line == "Cancel")
                break;
            read += (read.empty() ? "" : " ") + line;
        }
        return read;
    };
    const std::string cut = title();
    EXPECT_TRUE(cut.starts_with("Delete The Extraordinarily")) << cut;
    EXPECT_TRUE(cut.ends_with("...")) << cut;
    content.title_name = name;
    const std::string shortened = title();
    EXPECT_TRUE(shortened.starts_with("Delete The Extraordinarily")) << shortened;
    EXPECT_TRUE(shortened.ends_with("...?")) << shortened;
    // One that fits stays, and so does a title the name is not in.
    content.title = "Delete Kiln?";
    content.title_name = "Kiln";
    EXPECT_EQ(title(), "Delete Kiln?");
    content.title_name = "Reef";
    EXPECT_EQ(title(), "Delete Kiln?");
}

// DialogButtons::fit: side by side while every label fits its button, one
// under the other when one would be cut.
TEST_F(ComponentsOverlays, DialogFitStacksItsAnswersWhenALabelDoesNotFit)
{
    Dialog dialog;
    dialog.style.buttons = hui::ui::DialogButtons::fit;
    hui::ui::Canvas target = canvas();
    dialog.draw(target); // closed, it draws nothing: it has seen the fonts

    dialog.open(destructive(), feedback_);
    const Rect row = dialog.panel_rect(target);
    EXPECT_EQ(send(dialog, nav(Direction::right)), Event::moved);
    EXPECT_EQ(send(dialog, nav(Direction::up)), Event::none);

    dialog.open(wordy(), feedback_);
    const Rect stack = dialog.panel_rect(target);
    // One more button's height, and the gap above it.
    EXPECT_FLOAT_EQ(stack.h, row.h + dialog.style.button_height + dialog.style.button_gap);
    EXPECT_EQ(dialog.focus(), 0);
    EXPECT_EQ(send(dialog, nav(Direction::right)), Event::none);
    EXPECT_EQ(send(dialog, nav(Direction::down)), Event::moved);
    EXPECT_EQ(dialog.focus(), 1);
    dialog.draw(target);
    expect_drawn("a dialog whose answers went under one another");

    // The other two take no notice of the labels: a row with one cut, a
    // stack of two that would fit.
    dialog.style.buttons = hui::ui::DialogButtons::row;
    EXPECT_FLOAT_EQ(dialog.panel_rect(target).h, row.h);
    dialog.open(destructive(), feedback_);
    dialog.style.buttons = hui::ui::DialogButtons::stacked;
    EXPECT_FLOAT_EQ(dialog.panel_rect(target).h, stack.h);
}

// What is decided as the dialog opens holds while it is open. A label that
// gets shorter under a held button does not bring the answers back side by
// side, and one that will get longer is given its room from the start.
TEST_F(ComponentsOverlays, DialogFitKeepsItsAnswersInPlaceWhileOpen)
{
    Dialog dialog;
    dialog.style.buttons = hui::ui::DialogButtons::fit;
    hui::ui::Canvas target = canvas();
    dialog.draw(target);
    dialog.open(destructive(), feedback_);
    const Rect row = dialog.panel_rect(target);
    dialog.open(wordy(), feedback_);
    const Rect stack = dialog.panel_rect(target);
    ASSERT_GT(stack.h, row.h);

    // Shorter while open: still one under the other.
    dialog.set_content(destructive());
    EXPECT_FLOAT_EQ(dialog.panel_rect(target).h, stack.h);
    // Closed and opened with the short labels: a row again.
    dialog.close(feedback_);
    dialog.open(destructive(), feedback_);
    EXPECT_FLOAT_EQ(dialog.panel_rect(target).h, row.h);
    // Longer while open: under one another, since a label would be cut, and
    // at once: the next press already finds Delete below.
    dialog.set_content(wordy());
    EXPECT_EQ(send(dialog, nav(Direction::right)), Event::none);
    EXPECT_EQ(send(dialog, nav(Direction::down)), Event::moved);
    EXPECT_FLOAT_EQ(dialog.panel_rect(target).h, stack.h);
    // New content for a closed dialog is laid out afresh.
    dialog.close(feedback_);
    dialog.set_content(destructive());
    EXPECT_FLOAT_EQ(dialog.panel_rect(target).h, row.h);

    // Another question asked while one is still open is laid out for its own
    // labels: what held was the open question's, not the dialog's.
    dialog.open(wordy(), feedback_);
    ASSERT_FLOAT_EQ(dialog.panel_rect(target).h, stack.h);
    dialog.open(destructive(), feedback_);
    EXPECT_FLOAT_EQ(dialog.panel_rect(target).h, row.h);

    // Room asked for from the start: under one another before the label grows.
    DialogContent holds = destructive();
    holds.buttons[1].room_for = wordy().buttons[1].label;
    dialog.open(holds, feedback_);
    EXPECT_FLOAT_EQ(dialog.panel_rect(target).h, stack.h);
    EXPECT_EQ(dialog.content().buttons[1].label, "Delete");
}

// A dialog that was never drawn has no fonts to measure with: its answers are
// a row until its first draw, or until it is told the fonts.
TEST_F(ComponentsOverlays, DialogFitNeedsFontsToKnow)
{
    Dialog dialog;
    dialog.style.buttons = hui::ui::DialogButtons::fit;
    dialog.open(wordy(), feedback_);
    EXPECT_EQ(send(dialog, nav(Direction::down)), Event::none);
    EXPECT_EQ(send(dialog, nav(Direction::right)), Event::moved); // a row, for want of fonts
    dialog.set_focus(0);
    dialog.measure(fonts_);
    EXPECT_EQ(send(dialog, nav(Direction::right)), Event::none);
    EXPECT_EQ(send(dialog, nav(Direction::down)), Event::moved);
    // Told again, nothing moves: the ring stays where it glides to.
    dialog.measure(fonts_);
    EXPECT_EQ(dialog.focus(), 1);

    // The first draw tells as much.
    Dialog drawn;
    drawn.style.buttons = hui::ui::DialogButtons::fit;
    drawn.open(wordy(), feedback_);
    hui::ui::Canvas target = canvas();
    drawn.draw(target);
    EXPECT_EQ(send(drawn, nav(Direction::down)), Event::moved);

    // So does a draw of the closed dialog, for the next time it opens: one
    // drawn every frame is laid out before its first frame on screen.
    Dialog seen;
    seen.style.buttons = hui::ui::DialogButtons::fit;
    seen.draw(target);
    seen.open(wordy(), feedback_);
    EXPECT_EQ(send(seen, nav(Direction::right)), Event::none);
    EXPECT_EQ(send(seen, nav(Direction::down)), Event::moved);

    // And the fonts mean nothing to the other two.
    Dialog plain;
    plain.open(wordy(), feedback_);
    plain.measure(fonts_);
    EXPECT_EQ(send(plain, nav(Direction::right)), Event::moved);
}

// Told its fonts only after it opened, a dialog is at once the one that knew
// them from the start: the ring lies on its button's new place, and does not
// glide there from where the row had it.
TEST_F(ComponentsOverlays, DialogToldItsFontsLateIsDrawnAsOneToldEarly)
{
    const auto drawn = [this](Dialog &dialog)
    {
        for (int frame = 0; frame < 3; ++frame)
            dialog.update(kFrame);
        list_.clear();
        hui::ui::Canvas target = canvas();
        dialog.draw(target);
        std::vector<std::vector<float>> rects;
        for (const hui::gfx::Instance &instance : list_.instances())
            rects.emplace_back(std::begin(instance.rect), std::end(instance.rect));
        return rects;
    };
    Dialog early;
    early.style.buttons = hui::ui::DialogButtons::fit;
    early.measure(fonts_);
    early.open(wordy(), feedback_);
    Dialog late;
    late.style.buttons = hui::ui::DialogButtons::fit;
    late.open(wordy(), feedback_);
    late.measure(fonts_);
    const std::vector<std::vector<float>> first = drawn(early);
    ASSERT_FALSE(first.empty());
    EXPECT_EQ(drawn(late), first);

    // One that never learned them differs: this is not a comparison of two
    // rows.
    Dialog row;
    row.open(wordy(), feedback_);
    EXPECT_NE(drawn(row), first);
}

// What fits in one face does not in another: capitals set wide and the Pixel
// theme's letters take far more room. In each theme the answers go under one
// another exactly where a row would cut one of them, and then none is cut.
TEST_F(ComponentsOverlays, DialogFitFollowsTheThemesFace)
{
    DialogContent ask = destructive();
    ask.buttons[1].label = "Hold Cross to delete";
    list_.keep_text(true);
    hui::ui::Canvas target = canvas();
    // Some text of the last draw ends in the dots of a cut.
    const auto cut = [this]()
    {
        for (const std::string &text : list_.kept_text())
        {
            if (text.size() >= 3 && text.compare(text.size() - 3, 3, "...") == 0)
                return true;
        }
        return false;
    };
    int rows = 0;
    int stacks = 0;
    for (const hui::ui::Theme &theme : hui::ui::themes())
    {
        float heights[3] = {};
        bool cuts[3] = {};
        const hui::ui::DialogButtons kinds[] = {hui::ui::DialogButtons::row,
                                                hui::ui::DialogButtons::stacked,
                                                hui::ui::DialogButtons::fit};
        for (int i = 0; i < 3; ++i)
        {
            Dialog dialog;
            dialog.style.theme = theme;
            dialog.style.buttons = kinds[i];
            dialog.draw(target);
            dialog.open(ask, feedback_);
            heights[i] = dialog.panel_rect(target).h;
            list_.clear();
            dialog.draw(target);
            EXPECT_FALSE(list_.kept_text().empty());
            cuts[i] = cut();
        }
        ASSERT_GT(heights[1], heights[0]) << theme.id;
        EXPECT_FALSE(cuts[1]) << theme.id; // as wide as the dialog, it fits everywhere
        const bool stacked = heights[2] == heights[1];
        EXPECT_TRUE(stacked || heights[2] == heights[0]) << theme.id;
        EXPECT_EQ(stacked, cuts[0]) << theme.id;
        EXPECT_FALSE(cuts[2]) << theme.id;
        if (std::string(theme.id) == "pixel")
            EXPECT_TRUE(stacked);
        if (std::string(theme.id) == "orion")
            EXPECT_FALSE(stacked);
        rows += stacked ? 0 : 1;
        stacks += stacked ? 1 : 0;
    }
    EXPECT_GT(stacks, 0);
    EXPECT_GT(rows, stacks);
}

// Where a sheet's title ends, in the face and the size it is drawn in.
TEST_F(ComponentsOverlays, SheetSaysWhereItsTitleEnds)
{
    Sheet sheet;
    const Rect area = sheet.content_rect();
    EXPECT_FLOAT_EQ(sheet.title_end(fonts_), area.x) << "no title";
    for (const hui::ui::Theme &theme : hui::ui::themes())
    {
        sheet.style.theme = theme;
        sheet.set_title("Up");
        const float brief = sheet.title_end(fonts_);
        EXPECT_GT(brief, area.x + 20.0f) << theme.id;
        sheet.set_title("Up next");
        EXPECT_GT(sheet.title_end(fonts_), brief + 20.0f) << theme.id;
        sheet.set_title("Everything there is to play this evening, and what comes after it");
        EXPECT_LE(sheet.title_end(fonts_), area.x + area.w) << theme.id;
        EXPECT_GT(sheet.title_end(fonts_), area.x + area.w * 0.6f) << theme.id;
    }
}

TEST_F(ComponentsOverlays, SheetSlidesFromItsEdgeAndOnlyWantsBack)
{
    Sheet sheet;
    sheet.set_title("Queue");
    int drawn = 0;
    Rect seen;
    sheet.content = [&](hui::ui::Canvas &, const Rect &area, float opacity)
    {
        ++drawn;
        seen = area;
        EXPECT_GT(opacity, 0.0f);
    };
    hui::ui::Canvas target = canvas();
    sheet.draw(target);
    EXPECT_EQ(drawn, 0); // closed: nothing to draw

    sheet.open(feedback_);
    EXPECT_TRUE(asked(Cue::modal_open));
    settle(sheet);
    sheet.draw(target);
    EXPECT_EQ(drawn, 1);
    const Rect area = sheet.content_rect();
    EXPECT_FLOAT_EQ(seen.x, area.x);
    EXPECT_FLOAT_EQ(seen.h, area.h);

    const Rect right = sheet.panel_rect();
    EXPECT_FLOAT_EQ(right.x + right.w, 1920.0f);
    EXPECT_FLOAT_EQ(right.w, sheet.style.size);
    sheet.style.edge = SheetEdge::left;
    EXPECT_FLOAT_EQ(sheet.panel_rect().x, 0.0f);
    sheet.style.edge = SheetEdge::bottom;
    sheet.style.footer = 100.0f;
    const Rect low = sheet.panel_rect();
    EXPECT_FLOAT_EQ(low.y + low.h, 980.0f);
    EXPECT_FLOAT_EQ(low.h, sheet.style.size);
    sheet.style.margin = 30.0f;
    EXPECT_FLOAT_EQ(sheet.panel_rect().x, 30.0f);
    // Centred: in the middle of the room above the footer, as big as asked.
    sheet.style.edge = SheetEdge::center;
    sheet.style.size = 1200.0f;
    sheet.style.height = 700.0f;
    const Rect middle = sheet.panel_rect();
    EXPECT_FLOAT_EQ(middle.cx(), 960.0f);
    EXPECT_FLOAT_EQ(middle.cy(), 490.0f);
    EXPECT_FLOAT_EQ(middle.w, 1200.0f);
    EXPECT_FLOAT_EQ(middle.h, 700.0f);
    sheet.style.height = 0.0f;
    EXPECT_FLOAT_EQ(sheet.panel_rect().h, 980.0f - 60.0f);
    sheet.style.edge = SheetEdge::bottom;

    // Everything but back belongs to what is inside.
    feedback_.clear();
    EXPECT_EQ(sheet.handle(nav(Direction::down), feedback_), Event::none);
    EXPECT_EQ(sheet.handle(press(Action::confirm), feedback_), Event::none);
    EXPECT_TRUE(feedback_.cues.empty());
    EXPECT_EQ(sheet.handle(press(Action::back), feedback_), Event::cancelled);
    EXPECT_TRUE(asked(Cue::modal_close));
    EXPECT_FALSE(sheet.is_open());
    EXPECT_TRUE(sheet.visible());
    settle(sheet, 2.0f);
    EXPECT_FALSE(sheet.visible());
}

TEST_F(ComponentsOverlays, ToastsQueuePastTheLimitAndChimeOnceEach)
{
    ToastStack toasts;
    toasts.style.max_visible = 2;
    toasts.style.duration = 1.0f;
    for (int i = 0; i < 5; ++i)
        toasts.push(StatusKind::info, "Saved", "Slot 2");
    EXPECT_EQ(toasts.visible_count(), 0);
    EXPECT_EQ(toasts.queued_count(), 5);

    feedback_.clear();
    run(toasts, 0.5f);
    EXPECT_EQ(toasts.visible_count(), 2);
    EXPECT_EQ(toasts.queued_count(), 3);
    EXPECT_EQ(count(Cue::notify), 2);

    // Each one sounds when it appears, however long it waited.
    run(toasts, 8.0f);
    EXPECT_EQ(count(Cue::notify), 5);
    EXPECT_TRUE(toasts.empty());

    toasts.style.sounds.notify = Cue::count;
    feedback_.clear();
    toasts.push(StatusKind::success, "Quiet");
    run(toasts, 0.2f);
    EXPECT_TRUE(feedback_.cues.empty());
}

TEST_F(ComponentsOverlays, ToastsCountDownStayOrAreDismissed)
{
    ToastStack toasts;
    const int timed = toasts.push(StatusKind::warning, "Battery low", "", 2.0f);
    const int sticky = toasts.push(StatusKind::danger, "Connection lost", "", -1.0f);
    EXPECT_FLOAT_EQ(toasts.remaining(timed), -1.0f); // not on screen yet
    run(toasts, 1.0f);
    EXPECT_NEAR(toasts.remaining(timed), 0.5f, 0.05f);
    EXPECT_FLOAT_EQ(toasts.remaining(sticky), 1.0f);
    run(toasts, 6.0f);
    EXPECT_FLOAT_EQ(toasts.remaining(timed), -1.0f);
    EXPECT_EQ(toasts.visible_count(), 1);

    toasts.dismiss(sticky);
    EXPECT_EQ(toasts.visible_count(), 0);
    run(toasts, 3.0f);
    EXPECT_TRUE(toasts.empty());

    toasts.push(StatusKind::info, "One");
    toasts.push(StatusKind::info, "Two");
    run(toasts, 0.1f);
    toasts.clear(true);
    EXPECT_TRUE(toasts.empty());
}

TEST_F(ComponentsOverlays, TooltipFlipsAndSlidesToStayOnScreen)
{
    Tooltip tip;
    hui::ui::Canvas target = canvas();
    const Rect middle{900.0f, 500.0f, 200.0f, 60.0f};
    tip.show(middle, "Opens the save menu");
    Tooltip::Placed placed = tip.place(target);
    EXPECT_EQ(placed.placement, TooltipPlacement::above);
    EXPECT_LE(placed.bubble.y + placed.bubble.h, middle.y);
    EXPECT_NEAR(placed.tip_x, middle.cx(), 0.5f);

    // No room above: it goes below.
    tip.show({900.0f, 30.0f, 200.0f, 60.0f}, "Opens the save menu");
    placed = tip.place(target);
    EXPECT_EQ(placed.placement, TooltipPlacement::below);
    EXPECT_GE(placed.bubble.y, 90.0f);

    // No room on the right: it goes left; in a corner it slides along the edge.
    tip.style.placement = TooltipPlacement::right;
    tip.show({1700.0f, 1000.0f, 200.0f, 60.0f}, "Opens the save menu");
    placed = tip.place(target);
    EXPECT_EQ(placed.placement, TooltipPlacement::left);
    EXPECT_LE(placed.bubble.x + placed.bubble.w, 1700.0f);
    EXPECT_LE(placed.bubble.y + placed.bubble.h, 1080.0f - tip.style.screen_margin + 0.5f);

    // Long text wraps instead of growing past the limit.
    tip.style.placement = TooltipPlacement::above;
    tip.show(middle, "A long explanation that cannot fit on one line of a small label bubble "
                     "and has to wrap to a second one");
    placed = tip.place(target);
    EXPECT_LE(placed.bubble.w, tip.style.max_width + 0.5f);
    EXPECT_GT(placed.bubble.h, 2.0f * tip.style.text_size);
}

TEST_F(ComponentsOverlays, TooltipWaitsForItsDelayAndFollowsTheAnchor)
{
    Tooltip tip;
    tip.style.delay = 0.5f;
    const Rect first{300.0f, 500.0f, 200.0f, 60.0f};
    tip.show(first, "First");
    settle(tip, 0.3f);
    EXPECT_TRUE(tip.is_shown());
    EXPECT_FALSE(tip.visible());
    settle(tip, 0.6f);
    EXPECT_TRUE(tip.visible());

    // The same text again only moves it: no new wait.
    hui::ui::Canvas target = canvas();
    tip.show({400.0f, 500.0f, 200.0f, 60.0f}, "First");
    tip.update(kFrame);
    EXPECT_TRUE(tip.visible());
    EXPECT_NEAR(tip.place(target).tip_x, 500.0f, 0.5f);

    // Other text: the old bubble fades while the new one waits its turn.
    tip.show(first, "Second");
    EXPECT_EQ(tip.text(), "Second");
    settle(tip, 1.5f);
    EXPECT_TRUE(tip.visible());
    tip.hide();
    settle(tip, 1.5f);
    EXPECT_FALSE(tip.visible());
}

// One unit a character, whatever its bytes.
float characters(std::string_view s)
{
    float n = 0.0f;
    for (const char c : s)
        n += (static_cast<unsigned char>(c) & 0xc0) != 0x80 ? 1.0f : 0.0f;
    return n;
}

// A label cut to fit loses whole characters: an "ü" goes whole, or stays.
TEST(FitText, CutsWholeCharacters)
{
    const std::string text = "Zu Favoriten hinzuf\xc3\xbc"
                             "gen!!";
    EXPECT_EQ(hui::ui::fit_text(text, 40.0f, characters), text);
    EXPECT_EQ(hui::ui::fit_text(text, 23.0f, characters), "Zu Favoriten hinzuf\xc3\xbc...");
    EXPECT_EQ(hui::ui::fit_text(text, 22.0f, characters), "Zu Favoriten hinzuf...");
}

using Lines = std::vector<std::string>;

// A word wider than a line goes on over the next ones, and nothing of it is
// lost while there are lines. It was once cut to one line: a long path with
// no space in it lost its end, the name of the file.
TEST(WrapText, BreaksAWordWiderThanALine)
{
    const std::string word = "abcdefghijklmnopqrstuvwxyz";
    EXPECT_EQ(hui::ui::wrap_text(word, 10.0f, 4, characters),
              (Lines{"abcdefghij", "klmnopqrst", "uvwxyz"}));
    // It starts a line of its own, and the words after it go on in its last.
    EXPECT_EQ(hui::ui::wrap_text("see " + word + " now", 10.0f, 5, characters),
              (Lines{"see", "abcdefghij", "klmnopqrst", "uvwxyz now"}));
    // One that just fits is left alone, as are words that fit.
    EXPECT_EQ(hui::ui::wrap_text("abcdefghij", 10.0f, 3, characters), (Lines{"abcdefghij"}));
    EXPECT_EQ(hui::ui::wrap_text("one two three four", 9.0f, 4, characters),
              (Lines{"one two", "three", "four"}));
    EXPECT_EQ(hui::ui::wrap_text("one\n\ntwo  three", 20.0f, 4, characters),
              (Lines{"one", "", "two three"}));
    // After a line break of the text's own.
    EXPECT_EQ(hui::ui::wrap_text("Gone for good:\n" + word, 14.0f, 4, characters),
              (Lines{"Gone for good:", "abcdefghijklmn", "opqrstuvwxyz"}));
}

// "Quiet Bay (Disc" and "2)" on the line below read as neither.
TEST(WrapText, KeepsAShortGroupInBracketsTogether)
{
    EXPECT_EQ(hui::ui::wrap_text("Quiet Bay (Disc 2)", 16.0f, 3, characters),
              (Lines{"Quiet Bay", "(Disc 2)"}));
    EXPECT_EQ(hui::ui::wrap_text("Delete Quiet Bay [Rev 1]? No", 23.0f, 3, characters),
              (Lines{"Delete Quiet Bay", "[Rev 1]? No"}));
    EXPECT_EQ(hui::ui::wrap_text("Quiet Bay (Disc 2) too", 22.0f, 3, characters),
              (Lines{"Quiet Bay (Disc 2) too"}));
    // Where a line has no room for it, it breaks at its space.
    EXPECT_EQ(hui::ui::wrap_text("Bay (Disc 2)", 6.0f, 3, characters),
              (Lines{"Bay", "(Disc", "2)"}));
    // A longer one is part of a sentence, one that is not closed is none, and
    // a break of the text's own stays where it is.
    EXPECT_EQ(hui::ui::wrap_text("Bay (with all of its boats) too", 16.0f, 4, characters),
              (Lines{"Bay (with all of", "its boats) too"}));
    EXPECT_EQ(hui::ui::wrap_text("Bay (Disc 2 of 4", 9.0f, 3, characters),
              (Lines{"Bay (Disc", "2 of 4"}));
    EXPECT_EQ(hui::ui::wrap_text("Bay (Disc\n2) too", 20.0f, 3, characters),
              (Lines{"Bay (Disc", "2) too"}));
}

// A path is let go after a slash, so a folder's name stays whole, unless
// that would leave most of the line empty.
TEST(WrapText, LetsAPathGoAfterASlash)
{
    const std::string path = "/mnt/usb0/homebrew/roms/Doomed_Disc.cue";
    EXPECT_EQ(hui::ui::wrap_text(path, 24.0f, 3, characters),
              (Lines{"/mnt/usb0/homebrew/roms/", "Doomed_Disc.cue"}));
    EXPECT_EQ(hui::ui::wrap_text(path, 22.0f, 3, characters),
              (Lines{"/mnt/usb0/homebrew/", "roms/Doomed_Disc.cue"}));
    EXPECT_EQ(hui::ui::wrap_text(path, 12.0f, 5, characters),
              (Lines{"/mnt/usb0/", "homebrew/", "roms/Doomed_", "Disc.cue"}));
    // The only slash lies in the line's first half: the line is filled.
    EXPECT_EQ(hui::ui::wrap_text("/a/bcdefghijklmnopqrstuvwxyz", 10.0f, 4, characters),
              (Lines{"/a/bcdefgh", "ijklmnopqr", "stuvwxyz"}));
    // Whatever the widths, the pieces put together are the path.
    for (int width = 1; width <= 45; ++width)
    {
        std::string whole;
        for (const std::string &line :
             hui::ui::wrap_text(path, static_cast<float>(width), 64, characters))
        {
            EXPECT_LE(characters(line), static_cast<float>(width)) << width;
            EXPECT_FALSE(line.empty()) << width;
            whole += line;
        }
        EXPECT_EQ(whole, path) << width;
    }
}

// Where the lines run out inside a long word, the last one holds what fits
// of the rest and says there was more.
TEST(WrapText, CutsWhatIsLeftOfAWordAtTheLastLine)
{
    const std::string word = "abcdefghijklmnopqrstuvwxyz";
    EXPECT_EQ(hui::ui::wrap_text(word, 10.0f, 2, characters), (Lines{"abcdefghij", "klmnopq..."}));
    EXPECT_EQ(hui::ui::wrap_text(word, 10.0f, 1, characters), (Lines{"abcdefg..."}));
    EXPECT_EQ(hui::ui::wrap_text("so " + word, 10.0f, 1, characters), (Lines{"so..."}));
    EXPECT_EQ(hui::ui::wrap_text("so " + word, 10.0f, 2, characters), (Lines{"so", "abcdefg..."}));
    EXPECT_TRUE(hui::ui::wrap_text(word, 10.0f, 0, characters).empty());
}

// A word breaks between characters, never inside one, and a column no
// character fits in ends the wrapping as it did: the word is cut.
TEST(WrapText, KeepsCharactersWholeWhereAWordBreaks)
{
    const std::string word = "aaaa\xc3\xbc\xc3\xbc\xc3\xbc\xc3\xbc"
                             "bbbb";
    EXPECT_EQ(hui::ui::wrap_text(word, 5.0f, 4, characters), (Lines{"aaaa\xc3\xbc",
                                                                    "\xc3\xbc\xc3\xbc\xc3\xbc"
                                                                    "bb",
                                                                    "bb"}));
    EXPECT_EQ(hui::ui::wrap_text(word, 1.0f, 12, characters).size(), 12u);
    // Nor is the width of half a character ever asked for: a face measures
    // the bytes left of one as a sign of its own, wider or narrower.
    int halves = 0;
    const auto strict = [&halves](std::string_view s)
    {
        const bool starts_inside = !s.empty() && (static_cast<unsigned char>(s[0]) & 0xc0) == 0x80;
        const bool ends_inside = !s.empty() && static_cast<unsigned char>(s.back()) >= 0xc0;
        halves += starts_inside || ends_inside ? 1 : 0;
        return characters(s);
    };
    std::string umlauts;
    for (int i = 0; i < 23; ++i)
        umlauts += "\xc3\xbc";
    for (int width = 1; width <= 24; ++width)
    {
        std::string whole;
        for (const std::string &line :
             hui::ui::wrap_text(umlauts, static_cast<float>(width), 64, strict))
        {
            EXPECT_EQ(line.size() % 2, 0u) << width;
            whole += line;
        }
        EXPECT_EQ(whole, umlauts) << width;
    }
    EXPECT_EQ(halves, 0);
    EXPECT_EQ(hui::ui::wrap_text("abc", 0.5f, 3, characters), (Lines{"..."}));
    EXPECT_EQ(hui::ui::wrap_text("ab cd", 0.5f, 3, characters), (Lines{"...", "..."}));
}

TEST_F(ComponentsOverlays, DrawInEveryThemeAndVariant)
{
    const StatusKind kinds[] = {StatusKind::info,   StatusKind::success,  StatusKind::warning,
                                StatusKind::danger, StatusKind::question, StatusKind::none};
    const SheetEdge edges[] = {SheetEdge::left, SheetEdge::right, SheetEdge::bottom,
                               SheetEdge::center};
    const ToastAnchor anchors[] = {ToastAnchor::top_left,      ToastAnchor::top_center,
                                   ToastAnchor::top_right,     ToastAnchor::bottom_left,
                                   ToastAnchor::bottom_center, ToastAnchor::bottom_right};
    const TooltipPlacement sides[] = {TooltipPlacement::above, TooltipPlacement::below,
                                      TooltipPlacement::left, TooltipPlacement::right};
    int round = 0;
    for (const hui::ui::Theme &theme : hui::ui::themes())
    {
        for (int variant = 0; variant < 4; ++variant, ++round)
        {
            const bool odd = (variant & 1) != 0;
            const bool high = (variant & 2) != 0;

            Dialog dialog;
            dialog.style.theme = theme;
            dialog.style.reduced_motion = high;
            dialog.style.frosted = odd;
            dialog.style.centered = !high;
            const hui::ui::DialogButtons answers[] = {hui::ui::DialogButtons::row,
                                                      hui::ui::DialogButtons::stacked,
                                                      hui::ui::DialogButtons::fit};
            dialog.style.buttons = answers[round % 3];
            dialog.style.align = high ? hui::ui::DialogAlign::bottom : hui::ui::DialogAlign::center;
            DialogContent content = destructive();
            content.icon = kinds[round % 6];
            content.buttons.push_back(
                {"A third answer with a long label", ButtonKind::ghost, false});
            dialog.open(content, feedback_);
            // Half way in, then settled: both must draw.
            settle(dialog, 0.05f);
            hui::ui::Canvas target = canvas();
            dialog.draw(target);
            settle(dialog);
            dialog.draw(target);

            Sheet sheet;
            sheet.style.theme = theme;
            sheet.style.edge = edges[round % 4];
            sheet.style.margin = odd ? 24.0f : 0.0f;
            sheet.style.frosted = high;
            sheet.style.handle = !odd;
            sheet.set_title("A sheet title that is far too long for a narrow drawer to hold");
            sheet.open(feedback_);
            settle(sheet, 0.1f);
            sheet.draw(target);

            ToastStack toasts;
            toasts.style.theme = theme;
            toasts.style.anchor = anchors[round % 6];
            toasts.style.progress = odd;
            toasts.style.frosted = high;
            toasts.style.reduced_motion = odd;
            for (const StatusKind kind : kinds)
                toasts.push(kind, "Controller battery low", "About twenty minutes are left");
            run(toasts, 0.3f);
            toasts.draw(target);

            Tooltip tip;
            tip.style.theme = theme;
            tip.style.placement = sides[round % 4];
            tip.style.inverted = odd;
            tip.style.pointer = high ? 0.0f : 10.0f;
            tip.show({800.0f, 500.0f, 240.0f, 64.0f}, "Explains the focused control");
            settle(tip, 0.2f);
            tip.draw(target);

            expect_drawn(theme.id);
        }
    }
}

} // namespace
