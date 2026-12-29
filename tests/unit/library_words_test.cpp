// ORION Media Center - Tests: ORION's own words are whole on screen, in every language.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "console_scenes.hpp"
#include "reading.hpp"

#include "core/i18n.hpp"
#include "orion/romm.hpp"
#include "orion/steamgriddb.hpp"
#include "ui/components/component.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <ctime>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace
{

using hui::Action;
using hui::Direction;
using hui::testing::FrameReader;
using hui::testing::Reading;

// ORION on a console in one of its languages, in its own look and in the two
// that set words widest: capitals far apart, and a bitmap face.
class LibraryWords : public hui::testing::ConsoleScenes,
                     public ::testing::WithParamInterface<std::tuple<const char *, const char *>>
{
  protected:
    using Design = hui::app::Concept;

    void SetUp() override
    {
        ConsoleScenes::SetUp();
        const auto [theme, language] = GetParam();
        library_.themes_dir = std::string(HUI_SOURCE_DIR) + "/assets/themes";
        write(dir_ + "/theme.json", std::string(R"({"base": ")") + theme + "\"}");
        ASSERT_TRUE(
            hui::orion::write_service_key(dir_, hui::orion::kRommUrl, "http://nas:8080").empty());
        ASSERT_TRUE(hui::orion::write_service_key(dir_, hui::orion::kRommToken, "tok").empty());
        prefs_.language = language;
    }
    void TearDown() override
    {
        hui::i18n::use(nullptr);
        ConsoleScenes::TearDown();
    }

    // Nothing ORION says is cut: neither to "..." nor by the edge of what it
    // stands in. A game's name and a folder may be, being anyone's.
    void expect_whole(const std::string &place, const Design &design)
    {
        said(design); // draws it, and keeps the texts
        for (const Reading &one : FrameReader(frame_, hui::gfx::Color::rgb(0x02040b)).read())
        {
            if (one.seen < 0.1f || one.ink.a < 0.2f || one.text.find('/') != std::string::npos ||
                named(one.text))
                continue;
            // An entry of a menu ends in "…" because a choice follows it; the
            // lines at the foot of the screen, at its left, because they were
            // cut.
            const bool foot = one.box.y > 970.0f && one.box.x < 110.0f;
            const bool cut = one.text.ends_with("...") || (foot && one.text.ends_with("…"));
            const bool out = one.box.x < one.clip.x - 3.0f ||
                             one.box.x + one.box.w > one.clip.x + one.clip.w + 3.0f;
            if ((cut || out) && told_.insert(one.text).second)
                ADD_FAILURE() << place << ": \"" << one.text << "\" at " << one.box.x << ", "
                              << one.box.y << (cut ? " is cut" : " goes past its edge");
        }
    }
    // The start of the name of something in the library.
    bool named(std::string text) const
    {
        if (text.ends_with("..."))
            text.resize(text.size() - 3);
        return std::any_of(library_.titles.begin(), library_.titles.end(),
                           [&](const hui::library::Title &title) {
                               return title.name.starts_with(text) ||
                                      hui::ui::upper(title.name).starts_with(text);
                           });
    }

    hui::orion::LibraryPrefs prefs_;
    std::set<std::string> told_; // once is enough
};

TEST_P(LibraryWords, OfEverySettingAreWhole)
{
    auto design = show(prefs_);
    send(*design, press(Action::r3));
    expect_whole("the sections", *design);
    send(*design, nav(Direction::right), 0.0f);
    for (int section = 0; section < 14; ++section)
    {
        for (int row = 0; row < 80; ++row)
        {
            send(*design, idle(), 0.3f); // the row unfolds
            expect_whole("section " + std::to_string(section), *design);
            send(*design, nav(Direction::down), 0.0f);
            if (!played(hui::audio::Cue::focus))
                break;
        }
        send(*design, press(Action::page_next), 0.0f);
        if (played(hui::audio::Cue::error))
            break; // that was the last one
    }
}

TEST_P(LibraryWords, OfTheSetupAreWhole)
{
    library_.offer_setup = true;
    prefs_.setup_done = false;
    auto design = show(prefs_);
    send(*design, idle(), 1.0f);
    for (int step = 0; step < 12; ++step)
    {
        for (int row = 0; row < 20; ++row)
        {
            send(*design, idle(), 0.3f);
            expect_whole("step " + std::to_string(step), *design);
            send(*design, nav(Direction::down), 0.0f);
            if (!played(hui::audio::Cue::focus))
                break;
        }
        send(*design, press(Action::page_next), 0.0f);
    }
}

TEST_P(LibraryWords, OfTheLibraryAreWhole)
{
    write(dir_ + "/play-log.txt", "1000 1060 PPSA90102\n2000 5060 PPSA90103\n");
    auto design = show(prefs_);
    send(*design, idle(), 1.0f);
    expect_whole("the covers", *design);
    // The header's two pickers, each with its list open.
    send(*design, nav(Direction::up));
    send(*design, nav(Direction::up));
    send(*design, press(Action::confirm));
    expect_whole("the orders", *design);
    send(*design, press(Action::back));
    send(*design, nav(Direction::left));
    send(*design, press(Action::confirm));
    expect_whole("the views", *design);
    send(*design, press(Action::back));
    send(*design, press(Action::back));
    send(*design, press(Action::menu));
    expect_whole("a title's menu", *design);
    send(*design, press(Action::back));
    to_emulators(*design);
    expect_whole("the emulated games", *design);
    send(*design, press(Action::menu));
    expect_whole("an emulated game's menu", *design);
    for (const MenuRow &row : menu_rows(*design))
    {
        const std::string details = hui::i18n::tr("Details…");
        if (row.label != details && row.label != hui::ui::upper(details))
            continue;
        pick(*design, row.label);
        send(*design, idle(), 0.5f);
        expect_whole("its details", *design);
        send(*design, press(Action::back));
        break;
    }
    send(*design, press(Action::l3));
    expect_whole("Activity", *design);
    send(*design, press(Action::back));
    send(*design, press(Action::north));
    expect_whole("the search", *design);
}

// The full screen view has its tabs and its clock on one line, and the words
// of the title in focus over its buttons.
TEST_P(LibraryWords, OfTheFullScreenViewAreWhole)
{
    write(dir_ + "/play-log.txt", "1000 1060 PPSA90102\n2000 5060 PPSA90103\n");
    console_.set_clock(hui::DayClock{12, 45, true});
    prefs_.full_screen = false;
    prefs_.full_screen_layout = "row";
    auto design = show(prefs_);
    send(*design, idle(), 1.0f);
    send(*design, press(Action::touch));
    send(*design, press(Action::west)); // a star, said with when it was played
    send(*design, idle(), 1.0f);
    expect_whole("the view, and how to leave it", *design);
    send(*design, nav(Direction::down));
    send(*design, nav(Direction::right), 1.5f);
    expect_whole("its buttons", *design);
    send(*design, press(Action::confirm));
    expect_whole("the menu beside them", *design);
    send(*design, press(Action::back));
    send(*design, press(Action::back));
    send(*design, press(Action::north));
    type(*design, "a rather long name to look for");
    done(*design);
    const bool sought = mentions(*design, "a rather lo") || mentions(*design, "A RATHER LO");
    EXPECT_TRUE(sought) << screen(*design);
    send(*design, press(Action::back));
    to_emulators(*design);
    send(*design, idle(), 1.0f);
    expect_whole("the emulated games in it", *design);
    send(*design, nav(Direction::up));
    send(*design, nav(Direction::up));
    send(*design, nav(Direction::right), 1.5f);
    expect_whole("its search", *design);
    send(*design, nav(Direction::right), 1.5f);
    expect_whole("its settings", *design);
}

// So are those of a tab's own view in it: its tabs, what stands over its covers,
// a title's menu beside them, and what the buttons do while titles are ticked.
TEST_P(LibraryWords, OfATabsOwnViewInFullScreenAreWhole)
{
    write(dir_ + "/play-log.txt", "1000 1060 PPSA90102\n2000 5060 PPSA90103\n");
    console_.set_clock(hui::DayClock{12, 45, true});
    prefs_.full_screen = false;
    prefs_.full_screen_layout = "view";
    // Box art in place of letters: the edge of the screen cuts the last cases.
    std::uint32_t cover = 500;
    for (hui::library::Title &title : library_.titles)
    {
        title.texture = ++cover;
        title.icon_width = title.icon_height = 512;
    }
    for (const char *view : {"cases", "grid", "list"})
    {
        SCOPED_TRACE(view);
        prefs_.view = view;
        auto design = show(prefs_);
        send(*design, idle(), 1.0f);
        send(*design, press(Action::touch), 1.0f);
        expect_whole("the view, and how to leave it", *design);
        send(*design, press(Action::menu));
        expect_whole("a title's menu", *design);
        const std::string several = hui::i18n::tr("Select several…");
        const std::vector<MenuRow> rows = menu_rows(*design);
        const auto entry =
            std::find_if(rows.begin(), rows.end(), [&](const MenuRow &row)
                         { return row.label == several || row.label == hui::ui::upper(several); });
        ASSERT_NE(entry, rows.end()) << screen(*design);
        pick(*design, entry->label);
        send(*design, idle(), 1.0f);
        expect_whole("titles being ticked", *design);
        send(*design, press(Action::back));
        for (int i = 0; i < 4; ++i)
            send(*design, press(Action::page_next));
        expect_whole("a tab with nothing in it", *design);
        send(*design, press(Action::page_next), 1.0f);
        expect_whole("the emulated games", *design);
    }
}

// What an empty field asks for says how: an address like this one, a name
// that may be left away. The end of it was cut in Portuguese, where the field
// for a network drive's address was too short for its example.
TEST_P(LibraryWords, OfEveryFieldAreWhole)
{
    using hui::i18n::tr;
    auto design = show(prefs_);
    const auto empty = [&](const std::string &place)
    {
        erase(*design, 40);
        send(*design, idle(), 0.3f);
        expect_whole(place, *design);
    };
    for (const char *row :
         {"A shelf of your own: move any game into it from its menu",
          "A label of your own: give it to any game from its menu (Label…)",
          "Its address with the port, like 192.168.1.20:8080 or https://romm.example.com",
          "In RomM: your profile, Client tokens, a new token, Pair; then type the code here",
          "Free at steamgriddb.com: your profile, Preferences, API. Typing it here works too",
          "Keeps this look as a theme file in /data/orion/themes, to reuse or share",
          "Windows asks for these when it connects"})
    {
        press_setting(*design, hui::ui::first_letters(tr(row), 24));
        EXPECT_TRUE(played(hui::audio::Cue::modal_open)) << row << ": " << screen(*design);
        empty(row);
        send(*design, press(Action::back));
    }
    // The user name is the row over the password.
    send(*design, nav(Direction::up));
    send(*design, press(Action::confirm));
    empty("the user name");
    send(*design, press(Action::back));
    // A drive: its address, then the user, then the password.
    press_setting(*design,
                  hui::ui::first_letters(
                      tr("A Windows share or a NAS (SMB): its address, user and password"), 24));
    empty("a drive's address");
    type(*design, "\\\\nas\\games");
    done(*design);
    empty("a drive's user");
    done(*design);
    empty("a drive's password");
    send(*design, press(Action::back));
    // A title's own name, and the one its art is looked for under.
    send(*design, press(Action::back));
    send(*design, press(Action::back));
    send(*design, press(Action::menu));
    const std::string rename = tr("Rename…");
    for (const MenuRow &row : menu_rows(*design))
    {
        if (row.label == rename || row.label == hui::ui::upper(rename))
        {
            pick(*design, row.label);
            empty("a title's name");
            break;
        }
    }
    EXPECT_TRUE(shows(*design, tr("A new name; empty gives it its own back").substr(0, 12)))
        << screen(*design);
}

// What a game is and what plays it, at the foot of the screen beside the
// buttons. There is the least room for it in Cases view, with the button that
// turns a case, and more to say once it has been played.
TEST_P(LibraryWords, AboutTheGameInFocusAreWhole)
{
    hui::library::EmulatorApp app;
    app.key = "retroarch";
    app.name = "RetroArch";
    app.title_id = kRetroArch;
    app.starts_games = true;
    library_.emulator.apps.push_back(app);
    hui::library::Core core;
    core.name = "Mupen64Plus-Next";
    core.file = "one_libretro.so";
    core.extensions = {"bin"};
    for (hui::library::System &system : library_.emulator.systems)
    {
        core.databases.push_back(system.name);
        system.cores.push_back(core.file);
    }
    library_.emulator.cores.push_back(core);
    for (hui::library::Title &title : library_.titles)
        title.launcher = title.is_rom() ? kRetroArch : "";
    write(dir_ + "/play-log.txt", "1000 1060 rom-000000000001\n");
    prefs_.view = "cases";
    auto design = show(prefs_);
    to_emulators(*design);
    for (int system = 0; system < 6; ++system)
    {
        EXPECT_TRUE(mentions(*design, "Mupen64Plus-Next")) << screen(*design);
        expect_whole("game " + std::to_string(system), *design);
        next_system(*design);
    }
}

// Played for days, and starred: where the line has no room for "Favourite" it
// goes without, for the star is on the cover. "Fa…" stood there in German.
TEST_P(LibraryWords, OfALongPlayHistoryAreWhole)
{
    const long ended = static_cast<long>(std::time(nullptr)) - 11 * 86400 - 60;
    std::string log;
    for (int i = 0; i < 20; ++i) // just under five hours each
    {
        const long end = ended - i * 86400;
        log += std::to_string(end - 17940) + " " + std::to_string(end) + " rom-000000000001\n";
    }
    write(dir_ + "/play-log.txt", log);
    hui::library::save_favourites(dir_, {"rom-000000000001"});
    prefs_.view = "cases";
    auto design = show(prefs_);
    to_emulators(*design);
    EXPECT_TRUE(mentions(*design, "99")) << "hours: " << screen(*design);
    expect_whole("a game long played", *design);
}

// "GBA   GBA" said nothing twice.
TEST_P(LibraryWords, OfAGameWithItsSystemsEndingSayItOnce)
{
    for (hui::library::Title &title : library_.titles)
    {
        if (title.is_rom())
            title.path = "/games/one.gba";
    }
    prefs_.view = "cases";
    auto design = show(prefs_);
    to_emulators(*design);
    EXPECT_FALSE(mentions(*design, "GBA   GBA")) << screen(*design);
    EXPECT_TRUE(shows(*design, "GBA   ")) << "with what plays it: " << screen(*design);
    next_system(*design);
    EXPECT_TRUE(shows(*design, "SNES   GBA")) << "one that is not the system's own";
}

INSTANTIATE_TEST_SUITE_P(Languages, LibraryWords,
                         ::testing::Combine(::testing::Values("orion", "hazard", "pixel"),
                                            ::testing::Values("en", "de", "es", "hu", "pt-BR", "sv",
                                                              "ja", "zh-Hans")),
                         [](const auto &info)
                         {
                             std::string name = std::string(std::get<0>(info.param)) + "_" +
                                                std::get<1>(info.param);
                             std::replace(name.begin(), name.end(), '-', '_');
                             return name;
                         });

} // namespace
