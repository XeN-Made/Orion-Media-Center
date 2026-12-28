// ORION Media Center - Tests: the notes over the library: news waits its turn, an answer does not.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "console_scenes.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <cerrno>
#include <string>
#include <string_view>

namespace
{

using hui::Action;

constexpr const char *kFirst = "Could not remove Pocket Cinema: the system is busy";
constexpr const char *kSecond = "ORION could not update to 99.100.000: the drive is full";

// A reason that takes a note as wide as the screen, in two lines.
constexpr const char *kLong =
    "the launch helper found the game's folder open in another program and left everything in it "
    "as it was, so nothing is lost: close it and try once more";

class LibraryNotes : public hui::testing::ConsoleScenes
{
  protected:
    // What the launch helper left behind while ORION was closed.
    void a_removal_failed(const std::string &why = "the system is busy")
    {
        write(library_.self_path + "/remove-result.txt", "home 0 PPSA90102\t" + why + "\n");
    }
    void an_update_failed()
    {
        write(library_.self_path + "/update-result.txt", "0 99.100.000\tthe drive is full\n");
    }
    // Nothing answers at the ELF loader's port.
    void no_loader()
    {
        console_.set_loader(
            [this](const std::string &, int)
            {
                ++refused_;
                return ECONNREFUSED;
            });
    }
    // ORION with nothing of its own to report as it starts.
    static hui::orion::LibraryPrefs quiet()
    {
        hui::orion::LibraryPrefs prefs;
        prefs.check_updates = false;
        prefs.auto_art = false;
        return prefs;
    }

    // The last thing written that begins like this (what lies on top is
    // drawn last), above `under`; at 0, 0 where there is none.
    Placed line_of(const hui::app::Concept &design, std::string_view start, float under = 1080.0f)
    {
        Placed found;
        for (const Placed &one : placed(design))
        {
            if (one.text.starts_with(start) && one.y < under)
                found = one;
        }
        return found;
    }
    // Where a note's line ends.
    float ends(const Placed &line) const
    {
        return line.x + fonts_.semibold.measure(line.text, 24.0f);
    }

    // Circle, held long enough to see what comes of holding it.
    void hold_half_a_second(hui::app::Concept &design)
    {
        hui::InputFrame held = press(Action::back);
        send(design, held, 0.0f);
        held.pressed = 0;
        for (int frame = 0; frame < 30; ++frame)
            send(design, held, 0.0f);
    }

    std::atomic<int> refused_ = 0; // how often the ELF loader was asked for
};

// Two pieces of news at one start: the second took the place of the first
// in the same frame, and nobody ever saw that one.
TEST_F(LibraryNotes, NewsWaitsUntilTheNewsBeforeItIsRead)
{
    a_removal_failed();
    an_update_failed();
    auto design = show(quiet());
    send(*design, idle(), 0.5f);
    EXPECT_TRUE(says(*design, kFirst)) << screen(*design);
    send(*design, idle(), 4.0f);
    EXPECT_TRUE(says(*design, kFirst)) << screen(*design);
    EXPECT_FALSE(says(*design, kSecond)) << screen(*design);
    send(*design, idle(), 1.5f);
    EXPECT_FALSE(says(*design, kFirst)) << screen(*design);
    EXPECT_TRUE(says(*design, kSecond)) << screen(*design);
    send(*design, idle(), 6.0f);
    EXPECT_FALSE(says(*design, kSecond)) << screen(*design);
}

// What the player does is answered at once. News it covers before anybody
// can have read it is told again afterwards.
TEST_F(LibraryNotes, AnAnswerDoesNotWaitAndTheNewsComesAgain)
{
    a_removal_failed();
    no_loader();
    auto design = show(quiet());
    send(*design, idle(), 0.5f);
    ASSERT_TRUE(says(*design, kFirst)) << screen(*design);
    send(*design, press(Action::confirm), 0.0f);
    EXPECT_TRUE(mentions(*design, "Could not start Ciel Ouvert")) << screen(*design);
    EXPECT_FALSE(says(*design, kFirst)) << screen(*design);
    ASSERT_TRUE(wait_for(*design, kFirst)) << screen(*design);
    EXPECT_FALSE(mentions(*design, "Could not start Ciel Ouvert")) << screen(*design);
    send(*design, idle(), 6.0f);
    EXPECT_FALSE(says(*design, kFirst)) << screen(*design);
}

// News that was up long enough to read is not told twice.
TEST_F(LibraryNotes, NewsThatWasReadIsNotToldAgain)
{
    a_removal_failed();
    no_loader();
    auto design = show(quiet());
    send(*design, idle(), 3.0f);
    ASSERT_TRUE(says(*design, kFirst)) << screen(*design);
    send(*design, press(Action::confirm), 0.0f);
    ASSERT_TRUE(mentions(*design, "Could not start Ciel Ouvert")) << screen(*design);
    for (int second = 0; second < 15; ++second)
    {
        send(*design, idle(), 1.0f);
        EXPECT_FALSE(says(*design, kFirst)) << second << screen(*design);
    }
}

// A reason longer than the card is wide goes on in a second line: it was cut
// at the end, where the reason stands.
TEST_F(LibraryNotes, ALongNoteTakesASecondLine)
{
    a_removal_failed(kLong);
    auto design = show(quiet());
    send(*design, idle(), 1.0f);
    float first = 0.0f;
    float second = 0.0f;
    for (const Placed &one : placed(*design))
    {
        if (one.text.starts_with("Could not remove Pocket Cinema: the launch helper"))
            first = one.y;
        if (one.text.ends_with("close it and try once more"))
            second = one.y;
    }
    ASSERT_GT(first, 0.0f) << screen(*design);
    ASSERT_GT(second, 0.0f) << screen(*design);
    EXPECT_NEAR(second - first, 32.0f, 0.5f);
    // A short one keeps to its one line, where the first of two is: the card
    // grows downwards.
    send(*design, idle(), 6.0f);
    no_loader();
    send(*design, press(Action::confirm), 1.0f);
    float alone = 0.0f;
    for (const Placed &one : placed(*design))
    {
        if (one.text.starts_with("Could not start Ciel Ouvert"))
            alone = one.y;
    }
    EXPECT_NEAR(alone, first, 1.0f) << screen(*design);
}

// The small line at the top (the name, how much room is left) goes while a
// note as wide as the screen would leave half its words, and comes back.
TEST_F(LibraryNotes, AWideNoteHasTheTopToItself)
{
    const std::string name =
        "Ciel Ouvert, or How the Lighthouse Keeper Lost His Way Home and Found "
        "a Thousand Lanterns";
    game("Ciel Ouvert").name = name;
    // No pictures are copied this time: the line at the right would say so
    // in place of the room.
    write(dir_ + "/backdrops/.fetching", "");
    for (hui::library::Title &title : library_.titles)
        title.icon.clear();
    auto design = show(quiet());
    write(dir_ + "/drives-space.txt", "/data\t800000000000\t500000000000\n");
    const auto room_left = [&]() { return shows(*design, "The console's storage"); };
    ASSERT_TRUE(until(*design, room_left)) << screen(*design);
    EXPECT_TRUE(says(*design, "ORION MEDIA CENTER")) << screen(*design);
    send(*design, press(Action::menu));
    pick(*design, "Hide this title");
    ASSERT_FALSE(says(*design, name)) << screen(*design);
    ASSERT_TRUE(shows(*design, "Ciel Ouvert, or How")) << screen(*design);
    EXPECT_TRUE(says(*design, "Library")) << screen(*design);
    EXPECT_FALSE(says(*design, "ORION MEDIA CENTER")) << screen(*design);
    EXPECT_FALSE(room_left()) << screen(*design);
    send(*design, idle(), 6.0f);
    ASSERT_FALSE(shows(*design, "Ciel Ouvert, or How")) << screen(*design);
    EXPECT_TRUE(says(*design, "ORION MEDIA CENTER")) << screen(*design);
    ASSERT_TRUE(until(*design, room_left)) << screen(*design);
    // One that leaves them room is beside them.
    send(*design, press(Action::menu));
    pick(*design, "Hide this title");
    ASSERT_TRUE(shows(*design, "Glyph Garden")) << screen(*design);
    EXPECT_TRUE(says(*design, "ORION MEDIA CENTER")) << screen(*design);
    EXPECT_TRUE(room_left()) << screen(*design);
    // The panel that counts down to closing ORION lies on what is at the
    // right, which goes for it and comes back.
    send(*design, idle(), 6.0f);
    hold_half_a_second(*design);
    ASSERT_TRUE(says(*design, "Keep holding to close ORION")) << screen(*design);
    EXPECT_TRUE(says(*design, "ORION MEDIA CENTER")) << screen(*design);
    EXPECT_FALSE(room_left()) << screen(*design);
    send(*design, idle());
    EXPECT_FALSE(says(*design, "Keep holding to close ORION")) << screen(*design);
    EXPECT_TRUE(room_left()) << screen(*design);
}

// The panel that counts down to closing ORION has a place of its own at the
// top right, whatever else is there. A note that reaches it gives way while
// Circle is held, and is there again after it.
TEST_F(LibraryNotes, ThePanelThatClosesOrionStandsClearOfANote)
{
    constexpr float kPlace = 90.0f; // its words' line
    a_removal_failed();
    {
        auto design = show(quiet());
        send(*design, idle(), 1.0f);
        ASSERT_TRUE(says(*design, kFirst)) << screen(*design);
        hold_half_a_second(*design);
        EXPECT_NEAR(line_of(*design, "Keep holding").y, kPlace, 1.0f) << screen(*design);
        EXPECT_TRUE(says(*design, kFirst)) << screen(*design);
    }
    a_removal_failed(kLong);
    auto design = show(quiet());
    send(*design, idle(), 1.0f);
    ASSERT_TRUE(mentions(*design, "close it and try once more")) << screen(*design);
    hold_half_a_second(*design);
    EXPECT_NEAR(line_of(*design, "Keep holding").y, kPlace, 1.0f) << screen(*design);
    EXPECT_FALSE(mentions(*design, "close it and try once more")) << screen(*design);
    send(*design, idle(), 0.1f);
    EXPECT_FALSE(shows(*design, "Keep holding")) << screen(*design);
    EXPECT_TRUE(mentions(*design, "close it and try once more")) << screen(*design);
}

// In the full screen view a note lies at the foot of the screen, in nobody's
// way: the tabs and the clock stay for it, and it stays for the panel at the
// top right. The clock and the icons are where that panel lies, and go for it.
TEST_F(LibraryNotes, AtTheFootNothingGivesWay)
{
    console_.set_clock(hui::DayClock{20, 7, false});
    for (const char *layout : {"row", "view"})
    {
        SCOPED_TRACE(layout);
        a_removal_failed(kLong);
        hui::orion::LibraryPrefs prefs = quiet();
        prefs.full_screen = true;
        prefs.full_screen_layout = layout;
        auto design = show(prefs);
        send(*design, idle(), 1.0f);
        ASSERT_TRUE(mentions(*design, "close it and try once more")) << screen(*design);
        EXPECT_GT(line_of(*design, "Could not remove Pocket Cinema").y, 940.0f) << screen(*design);
        const auto there = [&](std::string_view text) { return colour_of(*design, text).a > 0.6f; };
        EXPECT_TRUE(there("Emulators"));
        EXPECT_TRUE(there("20:07"));
        hold_half_a_second(*design);
        ASSERT_TRUE(there("Keep holding to close ORION")) << screen(*design);
        EXPECT_TRUE(there("Could not remove Pocket Cinema"));
        EXPECT_TRUE(there("Emulators"));
        EXPECT_LT(colour_of(*design, "20:07").a, 0.05f);
        send(*design, idle(), 0.5f);
        EXPECT_FALSE(there("Keep holding"));
        EXPECT_TRUE(there("20:07"));
    }
}

// Over a title's details a long note lay on the title's name, all but its
// last letters. It stands beside the drawer, in as many lines as it takes,
// and is moved there when the drawer opens under it.
TEST_F(LibraryNotes, ANoteStandsBesideTheDrawerThatIsOpen)
{
    constexpr float kDrawer = 1240.0f; // where Details begins
    a_removal_failed(kLong);
    auto design = show(quiet());
    send(*design, idle(), 0.6f);
    const float before = line_of(*design, "Could not remove Pocket Cinema").x;
    ASSERT_GT(before, 0.0f) << screen(*design);
    EXPECT_GT(ends(line_of(*design, "Could not remove Pocket Cinema")), kDrawer) << "over it all";
    choose(*design, "Details…");
    send(*design, idle(), 0.6f);
    ASSERT_TRUE(says(*design, "Play history")) << screen(*design);
    std::string whole;
    int lines = 0;
    for (const Placed &one : placed(*design))
    {
        if (one.y > 150.0f || (whole.empty() && !one.text.starts_with("Could not remove")))
            continue;
        ++lines;
        whole += (whole.empty() ? "" : " ") + one.text;
        EXPECT_GE(one.x - 60.0f, 96.0f - 0.5f) << one.text;
        EXPECT_LT(ends(one), kDrawer - 28.0f) << one.text;
    }
    EXPECT_EQ(whole, std::string("Could not remove Pocket Cinema: ") + kLong);
    EXPECT_EQ(lines, 3) << screen(*design);
    EXPECT_GE(line_of(*design, "Ciel Ouvert", 150.0f).x, kDrawer) << screen(*design);
}

// A note comes down where it will stand, from its first frame, and not in
// from the side. One that is up glides aside for the drawer that opens.
TEST_F(LibraryNotes, ANoteComesFromAboveAndGlidesAside)
{
    a_removal_failed();
    auto design = show(quiet());
    const auto note = [&]() { return line_of(*design, kFirst); };
    for (int frame = 0; frame < 60 && !says(*design, kFirst); ++frame)
        send(*design, idle(), 0.0f);
    const Placed first = note();
    send(*design, idle(), 0.6f);
    const Placed rest = note();
    ASSERT_GT(rest.x, 0.0f) << screen(*design);
    EXPECT_NEAR(first.x, rest.x, 0.5f);
    EXPECT_LT(first.y, rest.y);

    send(*design, press(Action::menu), 0.2f);
    onto(*design, "Details…");
    send(*design, press(Action::confirm), 0.0f);
    int between = 0; // the frames in which it was on its way
    float at = note().x;
    for (int frame = 0; frame < 60; ++frame)
    {
        send(*design, idle(), 0.0f);
        const float now = note().x;
        EXPECT_LE(now, at + 0.01f) << "it goes one way";
        between += now < at - 0.01f ? 1 : 0;
        at = now;
    }
    ASSERT_TRUE(says(*design, "Play history")) << screen(*design);
    EXPECT_LT(at, rest.x - 50.0f);
    EXPECT_GT(between, 5) << "it jumped";
}

// Settings has its heading at the left: a note as wide as the screen stands
// next to that, and a short one in the middle as ever.
TEST_F(LibraryNotes, ANoteStandsBesideTheHeadingOfSettings)
{
    // The last one fills its lines to the last word: as wide as a note gets.
    std::string filled = "it";
    while (fonts_.semibold.measure(filled, 24.0f) < 1600.0f)
        filled += " is";
    for (const std::string &why : {std::string(kLong), std::string("the system is busy"), filled})
    {
        SCOPED_TRACE(why);
        a_removal_failed(why);
        auto design = show(quiet());
        send(*design, idle(), 0.3f);
        send(*design, press(Action::r3));
        send(*design, idle(), 1.0f);
        ASSERT_TRUE(says(*design, "Sections")) << screen(*design);
        const Placed heading = line_of(*design, "Settings", 120.0f);
        ASSERT_GT(heading.x, 0.0f) << screen(*design);
        const float heading_end = heading.x + fonts_.display.measure("Settings", 40.0f);
        const Placed note = line_of(*design, "Could not remove Pocket Cinema");
        ASSERT_GT(note.x, 0.0f) << screen(*design);
        EXPECT_GT(note.x - 60.0f, heading_end + 20.0f);
        // The card has 60 before its words and 36 after them.
        if (why.size() < 40)
            EXPECT_NEAR((note.x - 60.0f + ends(note) + 36.0f) * 0.5f, 960.0f, 1.0f);
    }
}

// Installed packages are read by a helper the ELF loader starts, or through
// the console's FTP server. With neither, the library lacks them and says so.
TEST_F(LibraryNotes, WithNoLoaderAndNoFtpServerItSaysWhatMayBeMissing)
{
    library_.loader_wait = 0;
    no_loader();
    const hui::testing::HeldPort nobody;
    ASSERT_GT(nobody.port(), 0);
    write(dir_ + "/ftp-port.txt", std::to_string(nobody.port()) + "\n");
    auto design = LibraryScenes::show(quiet());
    send(*design, idle(), 4.0f);
    EXPECT_FALSE(mentions(*design, "Installed games may be missing")) << screen(*design);
    ASSERT_TRUE(wait_for(*design, "Installed games may be missing: no ELF loader answered on port "
                                  "9021"))
        << screen(*design);
    // Said once.
    send(*design, idle(), 6.0f);
    for (int second = 0; second < 10; ++second)
    {
        send(*design, idle(), 1.0f);
        EXPECT_FALSE(mentions(*design, "Installed games may be missing")) << screen(*design);
    }
}

// The FTP server alone is enough: nothing is missing then.
TEST_F(LibraryNotes, WithAnFtpServerNothingIsMissing)
{
    library_.loader_wait = 0;
    no_loader();
    // An installed game nobody knew: the app is told once the look is over.
    ftp_.files["/user/app/PPSA90150/app.pkg"] = "a package";
    ftp_.files["/user/appmeta/PPSA90150/param.json"] =
        R"({"titleId": "PPSA90150", "localizedParameters": {"defaultLanguage": "en-US",)"
        R"( "en-US": {"titleName": "Paper Kites"}}})";
    auto design = show(quiet());
    ASSERT_TRUE(until(*design, [&]() { return context_.registered_changed && refused_ > 0; }))
        << screen(*design);
    for (int step = 0; step < 60; ++step)
    {
        send(*design, idle(), 0.25f);
        ASSERT_FALSE(mentions(*design, "Installed games may be missing")) << screen(*design);
    }
}

} // namespace
