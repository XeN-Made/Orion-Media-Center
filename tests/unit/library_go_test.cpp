// ORION Media Center - Tests: a test program's shortcuts lead where the buttons do.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "console_scenes.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace
{

using hui::Action;
using hui::Direction;
using hui::app::Concept;
using hui::orion::LibraryPrefs;

// The wish as the program passes it on (Context::go_to), and what the log
// says of it.
template <typename Scenes> class Going : public Scenes
{
  protected:
    std::string go(Concept &design, const std::string &place, float seconds = 1.0f)
    {
        this->context_.go_to = place;
        ::testing::internal::CaptureStderr();
        this->send(design, Scenes::idle(), seconds);
        const std::string log = ::testing::internal::GetCapturedStderr();
        EXPECT_TRUE(this->context_.go_to.empty()) << place << " is asked for still";
        const std::string mark = "[HUI] go ";
        const std::size_t at = log.find(mark);
        if (at == std::string::npos)
            return "nothing";
        const std::size_t from = at + mark.size();
        EXPECT_EQ(log.find(mark, from), std::string::npos) << "said twice: " << log;
        return log.substr(from, log.find('\n', from) - from);
    }
    // All a screen says, for two of them to be compared: but for how full the
    // console is, which is asked now and then.
    std::string page(const Concept &design)
    {
        std::string all;
        for (const std::string &one : this->said(design))
            all += one.starts_with("The console's storage: ") ? "" : one + "\n";
        return all;
    }
    // And where on the screen each stands.
    std::string layout(const Concept &design)
    {
        std::string all;
        for (const auto &[text, x, y] : this->placed(design))
        {
            if (!text.starts_with("The console's storage: "))
                all += text + " " + std::to_string(std::lround(x)) + ", " +
                       std::to_string(std::lround(y)) + "\n";
        }
        return all;
    }
};

class LibraryGo : public Going<hui::testing::LibraryScenes>
{
  protected:
    static constexpr const char *kTidal = "PPSA90104";
    static LibraryPrefs with_tabs()
    {
        LibraryPrefs prefs;
        prefs.tabs = {{"a", "Weekend"}, {"b", "Short ones"}};
        prefs.set_tab_parent("tab:b", "tab:a");
        return prefs;
    }
};

TEST_F(LibraryGo, TabsSystemsViewsAndTitlesByTheirNames)
{
    auto design = show(with_tabs());
    send(*design, idle(), 1.0f);
    const std::string snes = "sys:Nintendo - Super Nintendo Entertainment System";
    EXPECT_EQ(go(*design, "tab/games"), "tab/games");
    EXPECT_EQ(saved().last_tab, "games");
    EXPECT_EQ(in_focus(*design), "CUSA90106");
    EXPECT_EQ(go(*design, "tab/EMULATORS"), "tab/EMULATORS");
    EXPECT_EQ(saved().last_tab, "sys:Nintendo - Game Boy Advance");
    EXPECT_EQ(go(*design, "system/snes"), "system/snes");
    EXPECT_EQ(saved().last_tab, snes);
    EXPECT_EQ(in_focus(*design), game("Brass Meridian").id);
    EXPECT_EQ(go(*design, "view/List"), "view/List");
    EXPECT_EQ(saved().tab_view(snes), "list");
    EXPECT_EQ(go(*design, "view/default"), "view/default");
    EXPECT_EQ(saved().tab_view(snes), "");
    EXPECT_EQ(go(*design, "system/Sony - PlayStation"), "system/Sony - PlayStation");
    EXPECT_EQ(in_focus(*design), game("Cinder Atlas").id);
    // One of the player's own, and one that is inside it.
    EXPECT_EQ(go(*design, "tab/Weekend"), "tab/Weekend");
    EXPECT_EQ(saved().last_tab, "tab:a");
    EXPECT_EQ(go(*design, "tab/short ones"), "tab/short ones");
    EXPECT_EQ(saved().last_tab, "tab:b");
    EXPECT_EQ(go(*design, "tab/all"), "tab/all");
    for (const char *view : {"grid", "cases", "list"})
    {
        EXPECT_EQ(go(*design, std::string("view/") + view), std::string("view/") + view);
        EXPECT_EQ(go(*design, "title/tidal echo"), "title/tidal echo");
        EXPECT_EQ(in_focus(*design), kTidal) << view;
        EXPECT_EQ(go(*design, "title/Ciel Ouvert"), "title/Ciel Ouvert");
        EXPECT_EQ(in_focus(*design), "PPSA90108") << view;
    }
}

// The full screen view shows the same titles, in the tab's own view or in one
// row, and its shortcut leaves it as it is where it is already so.
TEST_F(LibraryGo, TheFullScreenViewAndItsTitles)
{
    for (const char *layout : {"auto", "row", "view"})
    {
        SCOPED_TRACE(layout);
        LibraryPrefs prefs;
        prefs.full_screen_layout = layout;
        auto design = show(prefs);
        send(*design, idle(), 1.0f);
        for (int times = 0; times < 2; ++times)
        {
            EXPECT_EQ(go(*design, "full-screen/on"), "full-screen/on");
            EXPECT_TRUE(saved().full_screen);
        }
        EXPECT_EQ(go(*design, "title/Tidal Echo"), "title/Tidal Echo");
        EXPECT_EQ(in_focus(*design), kTidal);
        EXPECT_EQ(go(*design, "system/snes"), "system/snes");
        EXPECT_EQ(in_focus(*design), game("Brass Meridian").id);
        EXPECT_EQ(go(*design, "tab/all"), "tab/all");
        EXPECT_EQ(go(*design, "title/Ciel Ouvert"), "title/Ciel Ouvert");
        EXPECT_EQ(in_focus(*design), "PPSA90108");
        EXPECT_EQ(go(*design, "full-screen/off"), "full-screen/off");
        EXPECT_FALSE(saved().full_screen);
        EXPECT_EQ(in_focus(*design), "PPSA90108");
    }
}

// From the pickers over the covers too, and from the tabs over them in the full
// screen view: Right goes to the next title then, not to the next tab.
TEST_F(LibraryGo, TheTitlesHaveTheFocusWhateverHadItBefore)
{
    for (const char *layout : {"", "auto", "row"})
    {
        SCOPED_TRACE(layout);
        LibraryPrefs prefs;
        prefs.full_screen = *layout != '\0';
        if (prefs.full_screen)
            prefs.full_screen_layout = layout;
        auto design = show(prefs);
        send(*design, idle(), 1.0f);
        send(*design, nav(Direction::up), 1.0f);
        EXPECT_EQ(go(*design, "library"), "library");
        send(*design, nav(Direction::right), 1.0f);
        EXPECT_EQ(in_focus(*design), "PPSA90103");
        send(*design, nav(Direction::up), 1.0f);
        EXPECT_EQ(go(*design, "title/Tidal Echo"), "title/Tidal Echo");
        send(*design, nav(Direction::right), 1.0f);
        EXPECT_EQ(in_focus(*design), "PPSA90105"); // the one after it
    }
}

// The tab is drawn in the view at once, as ORION draws it after a restart.
TEST_F(LibraryGo, AViewIsThatOfTheNextStart)
{
    for (const char *view : {"grid", "cases", "list"})
    {
        SCOPED_TRACE(view);
        auto design = show(in_view(std::string_view(view) == "list" ? "grid" : "list"));
        send(*design, idle(), 1.0f);
        const std::string before = layout(*design);
        EXPECT_EQ(go(*design, std::string("view/") + view, 2.0f), std::string("view/") + view);
        const std::string now = layout(*design);
        EXPECT_NE(now, before);
        auto next = show(saved());
        send(*next, idle(), 2.0f);
        EXPECT_EQ(now, layout(*next));
    }
}

// It is said, and ORION stays where it is.
TEST_F(LibraryGo, WhatThereIsNoneOfIsSaid)
{
    auto design = show();
    send(*design, idle(), 1.0f);
    const std::string before = page(*design);
    const std::string could_not = ": could not, ";
    for (const auto &[place, why] : std::vector<std::pair<std::string, std::string>>{
             {"tab/Nowhere", "no such tab"},
             {"tab/", "no such tab"},
             {"tab/SNES", "no such tab"},
             {"system/All", "no such system"},
             {"system/N64", "no such system"},
             {"view/shelf", "no such view"},
             {"full-screen/yes", "it is on or off"},
             {"title/Nobody's Game", "no such title on this tab"},
             {"settings/Nowhere", "Settings has no such page"},
             {"settings/", "Settings has no such page"},
             {"delete-ticked", "no title is ticked"},
             {"continue", "it has nothing to continue"},
             {"moon", "no such place"}})
    {
        EXPECT_EQ(go(*design, place), place + could_not + why);
        EXPECT_EQ(page(*design), before) << place;
    }
}

// The question is asked as by the buttons, and it alone: the focus is on
// Cancel, and Cross there leaves the game where it is.
TEST_F(LibraryGo, TheQuestionBeforeAGameIsDeleted)
{
    const std::string file = game("Amber Vault").rom;
    auto design = show();
    to_emulators(*design);
    choose(*design, "Remove…");
    pick(*design, "Delete the game file…");
    send(*design, idle(), 1.0f);
    const std::string asked = page(*design);
    EXPECT_NE(asked.find("Delete Amber Vault?"), std::string::npos) << asked;
    send(*design, press(Action::back), 1.0f);
    const std::string before = page(*design);

    EXPECT_EQ(go(*design, "delete"), "delete");
    EXPECT_EQ(page(*design), asked);
    // Not even another shortcut answers it.
    for (const char *place : {"library", "delete", "settings/About", "scan"})
    {
        EXPECT_EQ(go(*design, place), std::string(place) + ": could not, a question is open");
        EXPECT_EQ(page(*design), asked) << place;
    }
    send(*design, press(Action::confirm), 1.0f); // Cancel
    EXPECT_EQ(page(*design), before);
    EXPECT_TRUE(std::filesystem::exists(file));
    // It has no tile on the home screen to take away.
    EXPECT_EQ(go(*design, "remove"), "remove: could not, it is only ever deleted");
    EXPECT_EQ(page(*design), before);
}

TEST_F(LibraryGo, TheQuestionBeforeATitleLeavesTheHomeScreen)
{
    auto design = show();
    go(*design, "title/Tidal Echo");
    choose(*design, "Remove…");
    pick(*design, "Remove from home screen…");
    send(*design, idle(), 1.0f);
    const std::string asked = page(*design);
    send(*design, press(Action::back), 1.0f);
    EXPECT_NE(page(*design), asked);
    EXPECT_EQ(go(*design, "remove"), "remove");
    EXPECT_EQ(page(*design), asked);
    send(*design, press(Action::back), 1.0f);
}

// The ticked titles' question; and a title in focus has none of its own
// while others are ticked.
TEST_F(LibraryGo, TheQuestionBeforeTheTickedAreDeleted)
{
    auto design = show();
    to_emulators(*design);
    choose(*design, "Select several…"); // ticks Amber Vault
    choose(*design, "Delete…");
    send(*design, idle(), 1.0f);
    const std::string asked = page(*design);
    EXPECT_NE(asked.find("Delete 1 title?"), std::string::npos) << asked;
    send(*design, press(Action::back), 1.0f);
    EXPECT_NE(page(*design), asked);
    EXPECT_EQ(go(*design, "delete-ticked"), "delete-ticked");
    EXPECT_EQ(page(*design), asked);
    send(*design, press(Action::back), 1.0f);
    EXPECT_EQ(go(*design, "delete"), "delete: could not, titles are being ticked");
    EXPECT_EQ(go(*design, "continue"), "continue: could not, titles are being ticked");
    EXPECT_TRUE(std::filesystem::exists(game("Amber Vault").rom));
}

// Every page, as R3, L1/R1 and Right open it: in its rows, on the first.
TEST_F(LibraryGo, APageOfSettingsOnItsFirstRow)
{
    auto design = show();
    send(*design, idle(), 1.0f);
    std::vector<std::string> names;
    for (const char *name : {"Library", "Tabs", "Labels", "Emulators", "Appearance", "Box art",
                             "Storage", "Sound", "RomM", "Network drives", "System", "About"})
        names.emplace_back(name);
    // By the buttons: from the first section, a press of R1 for each.
    std::vector<std::string> pages;
    send(*design, press(Action::r3), 1.0f);
    send(*design, nav(Direction::right), 1.0f);
    for (int section = 0; section < 16; ++section)
        send(*design, press(Action::page_prev), 0.0f);
    for (;;)
    {
        for (int row = 0; row < 80; ++row)
            send(*design, nav(Direction::up), 0.0f);
        send(*design, idle(), 1.0f);
        pages.push_back(page(*design));
        send(*design, press(Action::page_next), 0.0f);
        if (played(hui::audio::Cue::error))
            break;
    }
    while (in_settings(*design))
        send(*design, press(Action::back), 1.0f);
    EXPECT_EQ(pages.size(), names.size());
    for (const std::string &name : names)
    {
        EXPECT_EQ(go(*design, "settings/" + name), "settings/" + name);
        EXPECT_NE(std::find(pages.begin(), pages.end(), page(*design)), pages.end())
            << name << ": " << page(*design);
        // The first thing asked of an ORION too, but for how far the list of
        // the pages has moved on the way.
        const auto rows = [&](const Concept &one)
        {
            std::string all;
            for (const auto &[line, x, y] : placed(one))
            {
                if (std::find(names.begin(), names.end(), line) == names.end())
                    all += line + " " + std::to_string(std::lround(x)) + ", " +
                           std::to_string(std::lround(y)) + "\n";
            }
            return all;
        };
        auto fresh = show();
        send(*fresh, idle(), 1.0f);
        EXPECT_EQ(go(*fresh, "settings/" + name), "settings/" + name);
        EXPECT_EQ(rows(*fresh), rows(*design)) << name;
    }
    // Each its own: the one is left for the next.
    EXPECT_EQ(go(*design, "settings/About"), "settings/About");
    const std::string about = page(*design);
    EXPECT_EQ(go(*design, "settings/romm"), "settings/romm");
    EXPECT_NE(page(*design), about);
}

// Settings, Emulators, Scan for emulators, and Cross on it.
TEST_F(LibraryGo, TheScanForEmulators)
{
    auto design = show();
    send(*design, idle(), 1.0f);
    press_setting(*design, "Finds the emulators on this console, and their games");
    send(*design, idle(), 1.0f);
    EXPECT_TRUE(context_.rescan_requested);
    const std::string scanning = page(*design);
    context_.rescan_requested = false;
    auto other = show();
    send(*other, idle(), 1.0f);
    EXPECT_EQ(go(*other, "scan"), "scan");
    EXPECT_TRUE(context_.rescan_requested);
    EXPECT_EQ(page(*other), scanning);
}

// Out of whatever lies over the library, as Circle leads out.
TEST_F(LibraryGo, WhatIsOpenIsLeftFirst)
{
    auto design = show(with_tabs());
    send(*design, idle(), 1.0f);
    const std::string before = page(*design);
    const auto left = [&](const char *what)
    {
        send(*design, idle(), 1.0f);
        EXPECT_NE(page(*design), before) << what;
        EXPECT_EQ(go(*design, "library", 2.0f), "library") << what;
        EXPECT_EQ(page(*design), before) << what;
    };
    send(*design, press(Action::menu));
    left("a title's menu");
    choose(*design, "Details…");
    left("a title's page");
    send(*design, press(Action::l3));
    left("Activity");
    EXPECT_EQ(go(*design, "settings/Tabs"), "settings/Tabs");
    send(*design, nav(Direction::down)); // from New tab, over Group emulator tabs
    send(*design, nav(Direction::down));
    send(*design, press(Action::confirm));
    EXPECT_TRUE(says(*design, "Move right")) << screen(*design);
    left("a tab's page in Settings");
    // The list of orders over the covers, and the focus on it alone.
    send(*design, nav(Direction::up));
    send(*design, press(Action::confirm));
    left("the list of orders");
    send(*design, nav(Direction::up));
    EXPECT_EQ(go(*design, "library"), "library");
    EXPECT_EQ(in_focus(*design), "PPSA90108");
}

// Not over what waits for the player's own answer.
TEST_F(LibraryGo, NothingIsAnsweredForThePlayer)
{
    auto design = show();
    send(*design, idle(), 1.0f);
    send(*design, press(Action::north), 1.0f);
    const std::string typing = page(*design);
    EXPECT_EQ(go(*design, "library"), "library: could not, something is being typed");
    EXPECT_EQ(page(*design), typing);
    send(*design, press(Action::back), 1.0f);

    choose(*design, "Move within this tab");
    const std::string moving = page(*design);
    EXPECT_EQ(go(*design, "settings/About"), "settings/About: could not, a title is being moved");
    EXPECT_EQ(page(*design), moving);
    send(*design, press(Action::back), 1.0f);

    library_.offer_setup = true;
    auto fresh = show();
    send(*fresh, idle(), 1.0f);
    const std::string setup = page(*fresh);
    EXPECT_EQ(go(*fresh, "library"), "library: could not, the setup is open");
    EXPECT_EQ(page(*fresh), setup);
}

// ---- on a console ----

class ConsoleGo : public Going<hui::testing::ConsoleScenes>
{
};

TEST_F(ConsoleGo, OnFromTheLastSaveState)
{
    install_retroarch();
    write(retroarch_ + "/savestates/mGBA/Amber Vault.state.auto", "a state");
    auto design = show();
    started(*design);
    to_emulators(*design);
    listen();
    EXPECT_EQ(go(*design, "continue"), "continue");
    ASSERT_TRUE(hears(*design, hui::audio::Cue::launch)) << screen(*design);
    EXPECT_EQ(starts(), 1);
    EXPECT_NE(read("launch-request.txt").find("Amber Vault"), std::string::npos)
        << read("launch-request.txt");
    // It is starting: nothing leads away from that.
    if (!context_.exit_requested)
    {
        EXPECT_EQ(go(*design, "settings/About", 0.0f),
                  "settings/About: could not, a title is starting");
    }
}

// The waits after a start, a tenth of each (Library::start_pace): what
// comes five seconds in comes after half a one.
TEST_F(ConsoleGo, WhatWaitsAfterAStartWaitsLess)
{
    library_.start_pace = 0.1f;
    auto design = show();
    started(*design);
    // soon() lets four seconds pass at the most.
    EXPECT_TRUE(soon(*design, [&]() { return console_.sent("orion-playtime") == 1; }));
}

} // namespace
