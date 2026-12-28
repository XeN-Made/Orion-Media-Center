// ORION Media Center - Tests: the setup of a new console, through the controller.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "component_fixture.hpp"
#include "orion/look.hpp"
#include "orion/setup_panel.hpp"
#include "there_and_back.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace
{

using hui::Action;
using hui::Direction;
using hui::orion::SetupPanel;

class OrionSetup : public hui::testing::ComponentFixture
{
  protected:
    SetupPanel::Change send_to(SetupPanel &panel, const hui::InputFrame &input)
    {
        feedback_.clear();
        const SetupPanel::Change change = panel.handle(input, feedback_, &look_, &prefs_);
        for (int i = 0; i < 4; ++i)
            panel.update(kFrame);
        return change;
    }

    hui::orion::Look look_;
    hui::orion::LibraryPrefs prefs_;
};

// The setup can be run again on a console that is set up. Whoever steps
// through the choices of its rows and back, and on to the next step, has all
// they had: the look they made, their labels, a folder typed for box art.
TEST_F(OrionSetup, SteppingThroughTheChoicesAndBackCostsNothing)
{
    hui::orion::ThemeLibrary themes;
    themes.load(std::string(HUI_SOURCE_DIR) + "/assets/themes", "");
    look_ = hui::orion::look_of(*themes.find("paper"));
    look_.accent = hui::gfx::Color::rgb(0x123456);
    prefs_.add_tab("Couch");
    prefs_.add_label("GOLD", 0x123456, 0x654321);
    prefs_.set_title_label("PPSA90103", prefs_.labels[0].id);
    prefs_.place("PPSA90104", "media");
    prefs_.art_dir = "/mnt/usb1/covers";
    hui::library::Emulator emulator;
    emulator.systems.emplace_back().name = "Nintendo - Game Boy Advance";

    SetupPanel panel;
    panel.set_themes(themes);
    panel.set_languages({{"", "Automatic"}, {"en", "English"}, {"de", "Deutsch"}});
    panel.set_emulator(emulator);
    panel.set_tabs({{"games", "Games"}, {"sys:Nintendo - Game Boy Advance", "GBA"}});
    std::vector<SetupPanel::Game> games(2);
    games[0].id = "PPSA90103";
    games[1].id = "PPSA90104";
    games[0].name = games[1].name = "A game";
    games[0].shelf = games[1].shelf = "games";
    panel.set_games(games);
    panel.set_background(true);
    panel.set_titles(2);
    panel.open(look_, prefs_, feedback_);
    const auto step = [&](int way, bool held)
    {
        hui::InputFrame input = nav(way < 0 ? Direction::left : Direction::right);
        input.nav_repeat = held;
        send_to(panel, input);
    };
    const auto state = [&]()
    { return hui::orion::prefs_text(prefs_) + hui::orion::look_text(look_); };
    int steps = 0;
    while (panel.step() != SetupPanel::Step::done && !HasFailure())
    {
        const std::string where = "step " + std::to_string(static_cast<int>(panel.step()));
        const std::string before = state();
        // A label that is switched off goes as its step is left: its rows are
        // compared then.
        const bool labels = panel.step() == SetupPanel::Step::labels;
        for (int row = 0; row < 40; ++row)
        {
            if (labels)
            {
                for (const int way : {1, -1, 1, -1})
                    step(way, true);
            }
            else
                steps += hui::testing::there_and_back(step, state,
                                                      where + ", row " + std::to_string(row));
            send_to(panel, nav(Direction::down));
            if (!asked(hui::audio::Cue::focus) || HasFailure())
                break;
        }
        if (!labels)
            EXPECT_EQ(state(), before) << where;
        send_to(panel, press(Action::page_next));
    }
    EXPECT_GT(steps, 60);
}

} // namespace
