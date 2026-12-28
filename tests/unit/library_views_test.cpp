// ORION Media Center - Tests: the Library design's views, every kind of case in each.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/save_file.hpp"
#include "library/case_shapes.hpp"
#include "library/case_templates.hpp"
#include "library/library.hpp"
#include "library_scenes.hpp"
#include "orion/prefs.hpp"
#include "orion/shares.hpp"
#include "reading.hpp"
#include "ui/theme.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace
{

using hui::Direction;
using hui::audio::Cue;
using hui::testing::kSceneGames;
using hui::testing::SceneGame;

class LibraryViews : public hui::testing::LibraryScenes
{
  protected:
    // The line under a title's name in the list: what it is and where it
    // is kept. The list writes it under the name's first letter.
    std::string line_under(const hui::app::Concept &design, const std::string &name)
    {
        const std::vector<Placed> all = placed(design);
        const Placed *title = nullptr;
        for (const Placed &one : all)
        {
            if (one.text == name)
                title = &one;
        }
        if (title == nullptr)
            return "(no row of that name)";
        const Placed *line = nullptr;
        for (const Placed &one : all)
        {
            if (std::fabs(one.x - title->x) < 1.0f && one.y > title->y &&
                one.y < title->y + 60.0f && (line == nullptr || one.y < line->y))
                line = &one;
        }
        return line != nullptr ? line->text : std::string();
    }

    // Where a picture is on the cases: the corners of each face it is drawn
    // on, as the frame around them, and the part of the picture there.
    struct Face
    {
        hui::gfx::Rect at;
        hui::gfx::Rect uv;
        hui::gfx::Point corner[4]; // of a turned one, from the top left, clockwise
    };
    std::vector<Face> faces(const hui::app::Concept &design, std::uint32_t texture)
    {
        frame_.reset();
        design.draw(frame_);
        std::vector<Face> all;
        for (const hui::gfx::DrawList *list : {&frame_.scene, &frame_.overlay})
        {
            for (const hui::gfx::Run &run : list->runs())
            {
                for (std::size_t i = 0; run.texture == texture && i < run.count; ++i)
                {
                    const hui::gfx::Instance &one = list->instances()[run.first + i];
                    if (static_cast<hui::gfx::Shape>(static_cast<int>(one.params[3])) !=
                            hui::gfx::Shape::quad ||
                        one.params[0] < 0.5f)
                        continue;
                    const auto [left, right] = std::minmax(
                        {one.rect[0], one.rect[2], one.border_color[0], one.border_color[2]});
                    const auto [top, bottom] = std::minmax(
                        {one.rect[1], one.rect[3], one.border_color[1], one.border_color[3]});
                    all.push_back({{left, top, right - left, bottom - top},
                                   {one.extra[0], one.extra[1], one.extra[2] - one.extra[0],
                                    one.extra[3] - one.extra[1]},
                                   {{one.rect[0], one.rect[1]},
                                    {one.rect[2], one.rect[3]},
                                    {one.border_color[0], one.border_color[1]},
                                    {one.border_color[2], one.border_color[3]}}});
                }
            }
        }
        return all;
    }
    // Where a picture lies flat, and the part of it there.
    std::vector<Face> pictures(const hui::app::Concept &design, std::uint32_t texture)
    {
        frame_.reset();
        design.draw(frame_);
        std::vector<Face> all;
        for (const hui::gfx::Run &run : frame_.scene.runs())
        {
            for (std::size_t i = 0; run.texture == texture && i < run.count; ++i)
            {
                const hui::gfx::Instance &one = frame_.scene.instances()[run.first + i];
                if (static_cast<hui::gfx::Shape>(static_cast<int>(one.params[3])) !=
                    hui::gfx::Shape::image)
                    continue;
                all.push_back({{one.rect[0], one.rect[1], one.rect[2], one.rect[3]},
                               {one.extra[0], one.extra[1], one.extra[2] - one.extra[0],
                                one.extra[3] - one.extra[1]},
                               {}});
            }
        }
        return all;
    }
    // A game's box art, of this shape.
    void dress(hui::library::Title &title, std::uint32_t texture, int width, int height)
    {
        title.icon = dir_ + "/" + title.name + ".png";
        title.texture = texture;
        title.icon_width = width;
        title.icon_height = height;
    }
    // A face of a turned case, as it is seen: its corners from the top left,
    // clockwise. line(): how high a line across it is at x that runs `down`
    // of the way from its upper edge to its lower one.
    struct Seen
    {
        hui::gfx::Point corner[4];
        float left() const
        {
            return std::min(corner[0].x, corner[3].x);
        }
        float right() const
        {
            return std::max(corner[1].x, corner[2].x);
        }
        float line(float down, float x) const
        {
            const auto between = [&](const hui::gfx::Point &top, const hui::gfx::Point &bottom)
            { return top.y + (bottom.y - top.y) * down; };
            const float from = between(corner[0], corner[3]);
            const float to = between(corner[1], corner[2]);
            return from + (to - from) * (x - left()) / std::max(right() - left(), 0.01f);
        }
    };
    // Those in one plain colour (a header with what is under it, the night
    // over a drawn back), in the frame drawn last.
    std::vector<Seen> plain_faces(hui::gfx::Color colour) const
    {
        std::vector<Seen> all;
        for (const hui::gfx::Instance &one : frame_.scene.instances())
        {
            const float off = std::fabs(one.color_top[0] - colour.r) +
                              std::fabs(one.color_top[1] - colour.g) +
                              std::fabs(one.color_top[2] - colour.b);
            if (static_cast<hui::gfx::Shape>(static_cast<int>(one.params[3])) ==
                    hui::gfx::Shape::quad &&
                off < 0.004f)
                all.push_back({{{one.rect[0], one.rect[1]},
                                {one.rect[2], one.rect[3]},
                                {one.border_color[0], one.border_color[1]},
                                {one.border_color[2], one.border_color[3]}}});
        }
        return all;
    }
    // The parts of `text` that can be read on the cases, each of them on one
    // of those faces from end to end, and between two lines across it.
    // Returns how many there are.
    int stands_on(const hui::app::Concept &design, const std::string &text,
                  const hui::ui::FontRef &font, hui::gfx::Color colour, float from, float to)
    {
        said(design);
        const std::vector<Seen> faces = plain_faces(colour);
        int found = 0;
        for (const hui::testing::Reading &one :
             hui::testing::FrameReader(frame_, hui::gfx::Color{}).read())
        {
            if (one.box.y < 300.0f || one.box.y > 700.0f || one.ink.a < 0.03f ||
                one.text.size() < 2 || text.find(one.text) == std::string::npos)
                continue;
            ++found;
            const hui::gfx::Rect ink = hui::testing::ink_of(one, font);
            const float right = ink.x + ink.w;
            const Seen *face = nullptr;
            for (const Seen &each : faces)
            {
                if (each.left() <= ink.x && right <= each.right())
                    face = &each;
            }
            EXPECT_NE(face, nullptr) << one.text << " from " << ink.x << " to " << right;
            for (const float x : {ink.x, right})
            {
                if (face == nullptr)
                    break;
                EXPECT_GE(ink.y, face->line(from, x) - 0.6f) << one.text << " at " << x;
                EXPECT_LE(ink.y + ink.h, face->line(to, x) + 0.6f) << one.text << " at " << x;
            }
        }
        return found;
    }
    // How many of the texts on screen are this one.
    long long written(const hui::app::Concept &design, const std::string &text)
    {
        const std::vector<std::string> all = said(design);
        return std::count(all.begin(), all.end(), text);
    }
};

// The list: a row a title, with its name, a tag for what it is and a line
// for where it is kept. A star is said there, a picture is drawn whatever
// its shape, and a name too long for its row ends in an ellipsis.
TEST_F(LibraryViews, TheListSaysWhatEveryTitleIs)
{
    std::string long_name = "Glyph Garden";
    while (long_name.size() < 260)
        long_name += " and the Thousand Lanterns of the Northern Shore";
    game("Glyph Garden").name = long_name;
    hui::library::Title &wide = game("Lantern Row");
    wide.texture = 31;
    wide.icon_width = 1280;
    wide.icon_height = 720;
    hui::library::Title &tall = game("Pocket Cinema");
    tall.texture = 32;
    tall.icon_width = 600;
    tall.icon_height = 900;
    // Pocket Cinema was played for three quarters of an hour, a moment ago.
    const std::time_t ended = std::time(nullptr) - 100;
    ASSERT_TRUE(hui::save::write_atomic(dir_ + "/play-log.txt", std::to_string(ended - 45 * 60) +
                                                                    " " + std::to_string(ended) +
                                                                    " PPSA90102\n")
                    .empty());
    auto design = show(in_view("list"));
    EXPECT_TRUE(says(*design, "Default (List)"));
    EXPECT_TRUE(says(*design, "PS5  \xc2\xb7  Folder   \xc2\xb7   Played 45 m, just now"));
    for (const char *name : {"Ciel Ouvert", "Lantern Row", "Pocket Cinema", "Starfall Arcade"})
        EXPECT_TRUE(says(*design, name)) << name;
    for (const char *tag : {"HOMEBREW", "MEDIA", "PS4", "PS5"})
        EXPECT_TRUE(says(*design, tag)) << tag;
    EXPECT_TRUE(says(*design, "PS4  \xc2\xb7  Folder"));
    // What was played lately is offered above the list too (its last rows
    // are below the fold for it: they are looked at further down).
    EXPECT_TRUE(says(*design, "Continue playing"));
    // Pictures in place of the letters, a wide one and a tall one.
    EXPECT_TRUE(draws(*design, 31));
    EXPECT_TRUE(draws(*design, 32));
    EXPECT_FALSE(says(*design, "LR"));
    EXPECT_FALSE(says(*design, "PC"));
    EXPECT_TRUE(says(*design, "SA"));
    // The long name: its beginning and three dots, not all of it.
    EXPECT_FALSE(says(*design, long_name));
    bool cut = false;
    for (const std::string &text : said(*design))
        cut = cut || (text.rfind("Glyph Garden and", 0) == 0 && text.size() < long_name.size() &&
                      text.ends_with("..."));
    EXPECT_TRUE(cut);
    // A star is said in the row (Square on Ciel Ouvert, the first by name).
    EXPECT_FALSE(says(*design, "PS5  \xc2\xb7  Folder   \xc2\xb7   Favourite"));
    send(*design, press(hui::Action::west));
    EXPECT_TRUE(played(Cue::favorite_on));
    EXPECT_TRUE(says(*design, "PS5  \xc2\xb7  Folder   \xc2\xb7   Favourite"));
    // Down the list and past its end.
    for (int row = 0; row < 6; ++row)
    {
        send(*design, nav(Direction::down));
        EXPECT_TRUE(played(Cue::focus)) << row;
    }
    EXPECT_TRUE(says(*design, "Velvet Circuit"));
    EXPECT_TRUE(says(*design, "PS5  \xc2\xb7  Image"));
    send(*design, nav(Direction::down));
    EXPECT_TRUE(played(Cue::error));
    expect_drawable(*design);

    // The systems' games: each its row, tagged with its system.
    to_emulators(*design);
    for (const SceneGame &one : kSceneGames)
    {
        EXPECT_TRUE(says(*design, one.name)) << one.name;
        EXPECT_TRUE(says(*design, one.tag)) << one.name;
        expect_drawable(*design);
        next_system(*design);
    }
    EXPECT_TRUE(played(Cue::error)); // past the last system
}

// A game kept on a server says where it is until its file is on the
// console; then it says what plays it, as any other game does.
TEST_F(LibraryViews, AGameOnAServerSaysSoUntilItsFileIsHere)
{
    // Two more games of the first system, so three share its tab: one on a
    // RomM server, one on a network drive, and the one that was always here.
    const std::string fetched = dir_ + "/romm/games/gba";
    hui::library::Title vault = game("Amber Vault");
    vault.id = "rom-000000000097";
    vault.name = "Amber Wake";
    vault.path = fetched + "/Amber Wake.gba";
    vault.rom = vault.path;
    vault.remote = "http://server.invalid/api/roms/7/content/Amber%20Wake.gba";
    library_.titles.push_back(vault);
    vault.id = "rom-000000000098";
    vault.name = "Amber Yard";
    vault.path = dir_ + "/shares/one/gba/Amber Yard.gba";
    vault.rom = vault.path;
    vault.remote = std::string(hui::orion::kShareScheme) + "one/gba/Amber Yard.gba";
    library_.titles.push_back(vault);
    library_.emulator.systems.front().games = 3;
    auto design = show(in_view("list"));
    to_emulators(*design);
    for (const char *name : {"Amber Vault", "Amber Wake", "Amber Yard"})
        EXPECT_TRUE(says(*design, name)) << name;
    // No emulator is installed in this library, which is what a game on the
    // console says of what plays it.
    EXPECT_TRUE(says(*design, "GBA  \xc2\xb7  not installed")) << screen(*design);
    EXPECT_TRUE(says(*design, "GBA  \xc2\xb7  On RomM")) << screen(*design);
    EXPECT_TRUE(says(*design, "GBA  \xc2\xb7  On a network drive")) << screen(*design);

    // The RomM game was fetched: seen the next time its tab is shown.
    ASSERT_TRUE(std::filesystem::create_directories(fetched));
    ASSERT_TRUE(hui::save::write_atomic(fetched + "/Amber Wake.gba", "game").empty());
    next_system(*design);
    send(*design, press(hui::Action::jump_prev));
    EXPECT_TRUE(says(*design, "Amber Wake"));
    EXPECT_FALSE(says(*design, "GBA  \xc2\xb7  On RomM")) << screen(*design);
    EXPECT_TRUE(says(*design, "GBA  \xc2\xb7  On a network drive"));
    // And gone again, it is on its server again.
    ASSERT_TRUE(std::filesystem::remove(fetched + "/Amber Wake.gba"));
    next_system(*design);
    send(*design, press(hui::Action::jump_prev));
    EXPECT_TRUE(says(*design, "GBA  \xc2\xb7  On RomM")) << screen(*design);
}

// The line under a game for an emulator names the app that plays it: the
// one that found it, or the one the player chose for this game (Play
// with…). Every cover of a tab asks, at every visit to the tab.
TEST_F(LibraryViews, AGameSaysWhichEmulatorPlaysIt)
{
    hui::library::EmulatorApp found; // the one whose cores play every system here
    found.key = "retroarch";
    found.name = "Arcade Deck";
    found.title_id = "PPSA90120";
    found.starts_games = true;
    library_.emulator.apps.push_back(found);
    hui::library::EmulatorApp other; // plays one system by itself
    other.key = "psswanstation";
    other.name = "Disc Player";
    other.title_id = "PPSA90121";
    other.starts_games = true;
    library_.emulator.apps.push_back(other);
    for (const std::size_t place : {0, 2}) // Amber Vault's system, Cinder Atlas's
        library_.emulator.systems[place].cores.push_back("deck_libretro.so");
    game("Amber Vault").launcher = "PPSA90120";
    hui::library::Title &cinder = game("Cinder Atlas");
    cinder.launcher = "PPSA90120";
    cinder.path = dir_ + "/Cinder Atlas.chd"; // a disc's picture, which the other one takes
    cinder.rom = cinder.path;
    const std::string id = cinder.id;

    const auto third_system = [this](hui::app::Concept &design)
    {
        to_emulators(design);
        next_system(design);
        next_system(design);
    };
    auto design = show(in_view("list"));
    to_emulators(*design);
    EXPECT_EQ(line_under(*design, "Amber Vault"), "GBA  \xc2\xb7  Arcade Deck");
    next_system(*design); // its system has no emulator
    EXPECT_EQ(line_under(*design, "Brass Meridian"), "SNES  \xc2\xb7  not installed");
    next_system(*design);
    EXPECT_EQ(line_under(*design, "Cinder Atlas"), "PS1  \xc2\xb7  Arcade Deck");

    // The player chose the other one for this game.
    hui::orion::LibraryPrefs chosen = in_view("list");
    chosen.set_game_player(id, "psswanstation");
    design = show(chosen);
    third_system(*design);
    EXPECT_EQ(line_under(*design, "Cinder Atlas"), "PS1  \xc2\xb7  Disc Player");
    // And only for this game.
    send(*design, press(hui::Action::jump_prev));
    send(*design, press(hui::Action::jump_prev));
    EXPECT_EQ(line_under(*design, "Amber Vault"), "GBA  \xc2\xb7  Arcade Deck");

    // A choice that plays it no more (the emulator was removed) is passed
    // over for the one that found the game.
    hui::orion::LibraryPrefs gone = in_view("list");
    gone.set_game_player(id, "ps5sx2");
    design = show(gone);
    third_system(*design);
    EXPECT_EQ(line_under(*design, "Cinder Atlas"), "PS1  \xc2\xb7  Arcade Deck");

    // The one that found it has no core for its system: the other one starts.
    library_.emulator.systems[2].cores.clear();
    design = show(in_view("list"));
    third_system(*design);
    EXPECT_EQ(line_under(*design, "Cinder Atlas"), "PS1  \xc2\xb7  Disc Player");
}

// A server may list thousands of games for a system: which of them are on
// the console is read off their folder (orion/files_here.hpp), and each row
// still says of its own game where it is.
TEST_F(LibraryViews, EachOfManyGamesOnAServerSaysWhereItIs)
{
    const std::string fetched = dir_ + "/romm/games/gba";
    ASSERT_TRUE(std::filesystem::create_directories(fetched));
    for (int number = 11; number <= 70; ++number)
    {
        hui::library::Title more = game("Amber Vault");
        more.id = "rom-0000000001" + std::to_string(number);
        more.name = "Amber Wake " + std::to_string(number);
        more.path = fetched + "/" + more.name + ".gba";
        more.rom = more.path;
        more.remote = "http://server.invalid/api/roms/" + std::to_string(number) + "/content";
        library_.titles.push_back(more);
        // Two near the top were fetched, and the very last.
        if (number == 11 || number == 13 || number == 70)
            ASSERT_TRUE(hui::save::write_atomic(more.path, "game").empty());
    }
    library_.emulator.systems.front().games = 61;
    auto design = show(in_view("list"));
    to_emulators(*design);
    const std::string here = "GBA  \xc2\xb7  not installed"; // no emulator in this library
    const std::string away = "GBA  \xc2\xb7  On RomM";
    EXPECT_EQ(line_under(*design, "Amber Vault"), here);
    EXPECT_EQ(line_under(*design, "Amber Wake 11"), here);
    EXPECT_EQ(line_under(*design, "Amber Wake 12"), away);
    EXPECT_EQ(line_under(*design, "Amber Wake 13"), here);
    EXPECT_EQ(line_under(*design, "Amber Wake 14"), away);
    EXPECT_EQ(line_under(*design, "Amber Wake 15"), away);
    // The other end of the list, by name from Z to A.
    hui::orion::LibraryPrefs backwards = in_view("list");
    backwards.sort = "name_reversed";
    design = show(backwards);
    to_emulators(*design);
    EXPECT_EQ(line_under(*design, "Amber Wake 70"), here);
    EXPECT_EQ(line_under(*design, "Amber Wake 69"), away);
    EXPECT_EQ(line_under(*design, "Amber Wake 68"), away);
}

// Cases: a game stands in its system's case, and Down turns the one in
// focus round to its back; Down again, or Circle, turns it to the front. The
// right stick turns it as far as it is pushed and lets it swing back.
TEST_F(LibraryViews, ACaseTurnsRoundAndBack)
{
    settings_.reduced_motion = true; // a turn is done at once
    auto design = show(in_view("cases"));
    EXPECT_TRUE(says(*design, "Default (Cases)"));
    to_emulators(*design);
    for (const SceneGame &one : kSceneGames)
    {
        EXPECT_TRUE(says(*design, one.name)) << one.name;
        const std::size_t front = shapes(*design);
        send(*design, nav(Direction::down));
        EXPECT_TRUE(played(Cue::toggle)) << one.name;
        const std::size_t back = shapes(*design);
        EXPECT_NE(back, front) << one.name;
        expect_drawable(*design);
        send(*design, press(hui::Action::back));
        EXPECT_TRUE(played(Cue::back)) << one.name;
        EXPECT_EQ(shapes(*design), front) << one.name;
        // Circle on a case that faces front is not the case's.
        send(*design, nav(Direction::down));
        EXPECT_EQ(shapes(*design), back) << one.name;
        send(*design, nav(Direction::down));
        EXPECT_TRUE(played(Cue::toggle)) << one.name;
        EXPECT_EQ(shapes(*design), front) << one.name;
        // A held Down turns nothing and stays quiet.
        hui::InputFrame held = nav(Direction::down);
        held.nav_repeat = true;
        send(*design, held);
        EXPECT_FALSE(played(Cue::toggle)) << one.name;
        EXPECT_FALSE(played(Cue::error)) << one.name;
        EXPECT_EQ(shapes(*design), front) << one.name;
        // The stick, pushed all the way: its back, while it is held.
        hui::InputFrame stick = idle();
        stick.stick2_x = 1.0f;
        send(*design, stick, 0.0f);
        EXPECT_EQ(shapes(*design), back) << one.name;
        send(*design, idle());
        EXPECT_EQ(shapes(*design), front) << one.name;
        next_system(*design);
    }
}

// The cases beside the one in hand are turned toward it. Their near edge is
// taller and lower on the screen, and still ends above the name under it;
// so does their shadow.
TEST_F(LibraryViews, ATurnedCaseStandsAboveItsName)
{
    auto design = show(in_view("cases"));
    send(*design, nav(Direction::right));
    send(*design, nav(Direction::right));
    send(*design, idle(), 2.0f);
    said(*design);
    int names = 0;
    for (const hui::testing::Reading &name :
         hui::testing::FrameReader(frame_, hui::gfx::Color{}).read())
    {
        // Lantern Row is the one in hand.
        const bool beside = name.text == "Glyph Garden" || name.text == "Pocket Cinema";
        if (!beside || name.box.y < 700.0f)
            continue;
        ++names;
        int turned = 0;
        for (const hui::gfx::Instance &shape : frame_.scene.instances())
        {
            const auto kind = static_cast<hui::gfx::Shape>(static_cast<int>(shape.params[3]));
            float left = shape.rect[0];
            float right = shape.rect[0] + shape.rect[2];
            float bottom = shape.rect[1] + shape.rect[3];
            if (kind == hui::gfx::Shape::quad)
            {
                const auto [x0, x1] = std::minmax(
                    {shape.rect[0], shape.rect[2], shape.border_color[0], shape.border_color[2]});
                left = x0;
                right = x1;
                bottom = std::max(
                    {shape.rect[1], shape.rect[3], shape.border_color[1], shape.border_color[3]});
            }
            else if (kind == hui::gfx::Shape::shadow && shape.rect[1] > 700.0f)
                bottom += shape.params[2] * 0.5f; // where it is all but gone
            else
                continue;
            if (left > name.box.x + name.box.w || right < name.box.x || bottom > 940.0f)
                continue; // nowhere near, or the bar's under all of it
            ++turned;
            EXPECT_LE(bottom, name.box.y + 1.0f)
                << name.text << ", a shape of kind " << shape.params[3] << " from " << left
                << " to " << right << "; the name is at " << name.box.x << ", " << name.box.y;
        }
        EXPECT_GT(turned, 5) << name.text;
    }
    EXPECT_EQ(names, 2) << screen(*design);
}

// However far a case is turned, its nearest corner stands on the shelf: what
// comes closer grows, and the case does not lift off for it.
TEST_F(LibraryViews, ATurnedCaseStaysOnItsShelf)
{
    settings_.reduced_motion = true;
    auto design = show(in_view("cases"));
    to_emulators(*design);
    ASSERT_TRUE(says(*design, "Amber Vault")); // alone on its shelf
    float shelf = 0.0f;
    for (const float push : {0.0f, 0.15f, 0.3f, 0.45f, 0.6f, 1.0f})
    {
        hui::InputFrame stick = idle();
        stick.stick2_x = push;
        send(*design, stick, 0.0f);
        frame_.reset();
        design->draw(frame_);
        float lowest = 0.0f;
        for (const hui::gfx::Instance &shape : frame_.scene.instances())
        {
            const float bottom = std::max(
                {shape.rect[1], shape.rect[3], shape.border_color[1], shape.border_color[3]});
            if (static_cast<hui::gfx::Shape>(static_cast<int>(shape.params[3])) ==
                    hui::gfx::Shape::quad &&
                bottom < 940.0f)
                lowest = std::max(lowest, bottom);
        }
        if (push == 0.0f)
            shelf = lowest;
        EXPECT_GT(lowest, 700.0f);
        EXPECT_NEAR(lowest, shelf, 1.5f) << push;
    }
}

// Flat cases have no back: Down refuses, once, and a held Down stays quiet.
TEST_F(LibraryViews, AFlatCaseDoesNotTurn)
{
    settings_.reduced_motion = true;
    auto design = show(in_view("cases", false));
    to_emulators(*design);
    for (const SceneGame &one : kSceneGames)
    {
        EXPECT_TRUE(says(*design, one.name)) << one.name;
        const std::size_t front = shapes(*design);
        send(*design, nav(Direction::down));
        EXPECT_TRUE(played(Cue::error)) << one.name;
        EXPECT_FALSE(played(Cue::toggle)) << one.name;
        hui::InputFrame held = nav(Direction::down);
        held.nav_repeat = true;
        send(*design, held);
        EXPECT_FALSE(played(Cue::error)) << one.name;
        hui::InputFrame stick = idle();
        stick.stick2_x = 1.0f;
        send(*design, stick, 0.0f);
        EXPECT_EQ(shapes(*design), front) << one.name;
        expect_drawable(*design);
        next_system(*design);
    }
}

// The console's own titles stand in its Blu-ray cases, a header across the
// sleeve saying what each is; they turn round as the games' cases do.
TEST_F(LibraryViews, ConsoleTitlesStandInCasesWithAHeader)
{
    settings_.reduced_motion = true;
    auto design = show(in_view("cases"));
    // A case turned round faces front again once the focus has left it.
    send(*design, idle()); // its entrance over
    const std::size_t first = shapes(*design);
    send(*design, nav(Direction::down));
    EXPECT_NE(shapes(*design), first);
    send(*design, nav(Direction::right));
    send(*design, nav(Direction::left));
    EXPECT_EQ(shapes(*design), first);
    const char *titles[][2] = {{"Ciel Ouvert", "HOMEBREW"}, {"Glyph Garden", "HOMEBREW"},
                               {"Lantern Row", "PS4"},      {"Pocket Cinema", "MEDIA"},
                               {"Starfall Arcade", "PS5"},  {"Tidal Echo", "PS5"},
                               {"Velvet Circuit", "PS5"}};
    for (const auto &[name, tag] : titles)
    {
        EXPECT_TRUE(says(*design, name)) << name;
        EXPECT_TRUE(says(*design, tag)) << name;
        const std::size_t front = shapes(*design);
        send(*design, nav(Direction::down));
        EXPECT_TRUE(played(Cue::toggle)) << name;
        EXPECT_NE(shapes(*design), front) << name;
        expect_drawable(*design);
        // The focus moves on: the case left behind faces front again.
        send(*design, nav(Direction::right));
    }
    EXPECT_TRUE(played(Cue::error)); // the shelf's end
}

// The light behind the game in focus lies round its cover, whatever shape
// that has: a wide box had a square of light standing above it, a tall one a
// strip on each side.
TEST_F(LibraryViews, TheLightLiesRoundACoverOfAnyShape)
{
    settings_.reduced_motion = true; // the light keeps its colour, red
    struct Shape
    {
        const char *what;
        int width;
        int height;
    };
    for (const Shape &shape : {Shape{"square", 512, 512}, Shape{"wide", 700, 500},
                               Shape{"tall", 500, 700}, Shape{"nearly square", 512, 460}})
    {
        hui::library::Title &title = game("Ciel Ouvert"); // the first: in focus
        title.texture = 71;
        title.icon_width = shape.width;
        title.icon_height = shape.height;
        hui::orion::LibraryPrefs prefs = in_view("grid");
        auto design = show(prefs);
        send(*design, idle(), 2.0f);
        frame_.reset();
        design->draw(frame_);
        const float *cover = nullptr;
        for (const hui::gfx::Run &run : frame_.scene.runs())
        {
            const float *rect = frame_.scene.instances()[run.first].rect;
            if (run.texture == 71 && (cover == nullptr || rect[2] > cover[2]))
                cover = rect;
        }
        ASSERT_NE(cover, nullptr) << shape.what;
        int lights = 0;
        for (const hui::gfx::Instance &light : frame_.scene.instances())
        {
            // Coloured, soft and about as large as the tile.
            if (static_cast<hui::gfx::Shape>(static_cast<int>(light.params[3])) !=
                    hui::gfx::Shape::shadow ||
                light.color_top[0] < 0.9f || light.color_top[1] > 0.6f || light.rect[2] < 100.0f)
                continue;
            ++lights;
            for (int side = 0; side < 4; ++side)
                EXPECT_NEAR(light.rect[side], cover[side], 1.0f) << shape.what << ", " << side;
        }
        EXPECT_EQ(lights, 1) << shape.what;
    }
}

// In a look with a focus ring of its own, that goes round what is in focus
// as it stands there. A wide box on a shelf of tall places had a light above
// it as large as itself, and the ring through its sides; so had a wide cover
// among square ones.
TEST_F(LibraryViews, TheRingGoesRoundABoxOfAnyShape)
{
    settings_.reduced_motion = true;
    const auto look =
        std::find_if(hui::ui::themes().begin(), hui::ui::themes().end(),
                     [](const hui::ui::Theme &one) { return std::string(one.id) == "brutal"; });
    ASSERT_NE(look, hui::ui::themes().end());
    ASSERT_TRUE(hui::save::write_atomic(dir_ + "/theme.json", "{\"base\": \"brutal\"}\n").empty());
    struct Shape
    {
        const char *what;
        int width;
        int height;
    };
    for (const Shape &shape :
         {Shape{"wide", 700, 500}, Shape{"tall", 500, 905}, Shape{"square", 512, 512}})
    {
        for (const char *place : {"grid", "flat", "3D"})
        {
            SCOPED_TRACE(std::string(shape.what) + ", " + place);
            const bool grid = std::string(place) == "grid";
            dress(game(grid ? "Ciel Ouvert" : "Brass Meridian"), 41, shape.width, shape.height);
            auto design = show(in_view(grid ? "grid" : "cases", std::string(place) == "3D"));
            if (!grid)
            {
                to_emulators(*design);
                next_system(*design);
            }
            send(*design, idle(), 2.0f);
            const std::vector<Face> cover =
                std::string(place) == "3D" ? faces(*design, 41) : pictures(*design, 41);
            ASSERT_FALSE(cover.empty());
            const hui::gfx::Rect &on = cover[0].at;
            int rings = 0;
            for (const hui::gfx::Instance &one : frame_.scene.instances())
            {
                if (static_cast<hui::gfx::Shape>(static_cast<int>(one.params[3])) ==
                        hui::gfx::Shape::quad ||
                    std::fabs(one.border_color[0] - look->focus.r) > 0.01f ||
                    std::fabs(one.border_color[1] - look->focus.g) > 0.01f ||
                    std::fabs(one.border_color[2] - look->focus.b) > 0.01f ||
                    one.border_color[3] < 0.9f || one.rect[3] < 100.0f)
                    continue;
                ++rings;
                // A flat case's own header and rims are round its cover.
                const float rims = std::string(place) == "flat" ? on.h * 0.2f : 0.0f;
                EXPECT_LT(one.rect[0], on.x);
                EXPECT_GT(one.rect[0], on.x - 25.0f - rims);
                EXPECT_LT(one.rect[1], on.y);
                EXPECT_GT(one.rect[1], on.y - 25.0f - rims);
                EXPECT_GT(one.rect[0] + one.rect[2], on.x + on.w);
                EXPECT_LT(one.rect[0] + one.rect[2], on.x + on.w + 35.0f + rims);
                EXPECT_GT(one.rect[1] + one.rect[3], on.y + on.h);
                EXPECT_LT(one.rect[1] + one.rect[3], on.y + on.h + 35.0f + rims);
            }
            EXPECT_EQ(rings, 1);
        }
    }
}

// Among square icons a wide cover and a tall one are whole, as large as the
// tile allows: on its bottom edge, by the title, and in its middle. So they
// are in the row of what was played last.
TEST_F(LibraryViews, ACoverOfAnotherShapeIsWholeOnItsTile)
{
    settings_.reduced_motion = true;
    const std::time_t ended = std::time(nullptr) - 100;
    ASSERT_TRUE(hui::save::write_atomic(dir_ + "/play-log.txt", std::to_string(ended - 45 * 60) +
                                                                    " " + std::to_string(ended) +
                                                                    " PPSA90101\n")
                    .empty());
    std::uint32_t texture = 40;
    for (const char *name :
         {"Ciel Ouvert", "Glyph Garden", "Lantern Row", "Tidal Echo", "Velvet Circuit"})
        dress(game(name), ++texture, 512, 512);
    dress(game("Pocket Cinema"), 51, 500, 905);
    dress(game("Starfall Arcade"), 52, 700, 500); // the one played
    auto design = show(in_view("grid"));
    send(*design, idle(), 2.0f);
    // In the grid, that is, and not in the row over it.
    const auto tile = [&](std::uint32_t which)
    {
        const std::vector<Face> all = pictures(*design, which);
        const auto lowest =
            std::max_element(all.begin(), all.end(), [](const Face &one, const Face &other)
                             { return one.at.y < other.at.y; });
        return lowest != all.end() ? lowest->at : hui::gfx::Rect{};
    };
    const hui::gfx::Rect beside = tile(43); // Lantern Row, a square one
    const hui::gfx::Rect tall = tile(51);
    const hui::gfx::Rect wide = tile(52);
    EXPECT_NEAR(beside.w, beside.h, 1.0f);
    EXPECT_NEAR(wide.w, beside.w, 0.5f);
    EXPECT_NEAR(wide.w / wide.h, 1.4f, 0.01f);
    EXPECT_NEAR(wide.y + wide.h, beside.y + beside.h, 0.5f);
    EXPECT_NEAR(tall.h, beside.h, 0.5f);
    EXPECT_NEAR(tall.w / tall.h, 500.0f / 905.0f, 0.01f);
    EXPECT_NEAR(tall.cx(), (beside.cx() + wide.cx()) * 0.5f, 0.5f);
    const std::vector<Face> both = pictures(*design, 52); // in the row, and in the grid
    ASSERT_EQ(both.size(), 2u);
    for (const Face &one : both)
    {
        EXPECT_NEAR(one.at.w / one.at.h, 1.4f, 0.01f);
        EXPECT_FLOAT_EQ(one.uv.w, 1.0f);
        EXPECT_FLOAT_EQ(one.uv.h, 1.0f);
    }
    // However low it is, it says what the title is, as a square one does.
    const std::size_t low = placed(*design).size();
    EXPECT_LT(wide.h, 160.0f);
    dress(game("Starfall Arcade"), 53, 512, 512);
    send(*design, idle(), 1.0f);
    EXPECT_GT(tile(53).h, 200.0f);
    EXPECT_EQ(placed(*design).size(), low);
}

// A flat case is made in its system's shape as the 3D ones are. All in one
// upright shape, a wide box lost the sides of its cover, its name among
// them, and a picture of a jewel case was drawn out tall.
TEST_F(LibraryViews, AFlatCaseHasItsSystemsShape)
{
    settings_.reduced_motion = true;
    hui::library::Title &wide = game("Brass Meridian");
    hui::library::Title &tall = game("Dusk Harbour");
    tall.system = wide.system;
    dress(wide, 41, 700, 500);
    dress(tall, 42, 500, 905);
    for (const bool banners : {true, false})
    {
        SCOPED_TRACE(banners);
        ASSERT_TRUE(hui::save::write_atomic(dir_ + "/theme.json",
                                            banners ? "{}\n" : "{\"badges\": false}\n")
                        .empty());
        auto design = show(in_view("cases", false));
        to_emulators(*design);
        next_system(*design);
        const std::vector<Face> first = pictures(*design, 41);
        send(*design, nav(Direction::right));
        const std::vector<Face> second = pictures(*design, 42);
        ASSERT_EQ(first.size(), 1u);
        ASSERT_EQ(second.size(), 1u);
        for (const Face &one : {first[0], second[0]})
        {
            // All of it: a header stands above it.
            EXPECT_GT(one.uv.w, 0.97f);
            EXPECT_GT(one.uv.h, 0.97f);
        }
        EXPECT_GT(first[0].at.w / first[0].at.h, 1.35f);
        EXPECT_LT(second[0].at.w / second[0].at.h, 0.68f);
        // Both stand on the shelf.
        EXPECT_NEAR(first[0].at.y + first[0].at.h, second[0].at.y + second[0].at.h, 8.0f);
    }
    // A picture of a case, whatever its own shape.
    hui::library::Title &disc = game("Cinder Atlas");
    hui::library::CaseTemplate shell;
    shell.key = hui::library::case_key(disc, nullptr);
    shell.texture = 51;
    shell.width = 1024;
    shell.height = 961;
    shell.window_x = 0.15f;
    shell.window_y = 0.02f;
    shell.window_w = 0.83f;
    shell.window_h = 0.95f;
    library_.cases = {shell};
    auto design = show(in_view("cases", false));
    to_emulators(*design);
    next_system(*design);
    next_system(*design);
    const std::vector<Face> made = pictures(*design, 51);
    ASSERT_EQ(made.size(), 1u) << screen(*design);
    EXPECT_NEAR(made[0].at.w / made[0].at.h, 142.0f / 125.0f, 0.01f);
}

// A long list ends with its last row at the foot of the view and the one
// before it over that, whatever the shape of its covers and in every look. The
// page stopped on whole rows alone, and where fewer than two are in view the
// last games stood by themselves at the top of an empty screen. Where two are,
// going down moves the focus before the page: an eighth of a row that was
// missing turned a page a row.
TEST_F(LibraryViews, TheLastRowOfCoversIsNotAlone)
{
    settings_.reduced_motion = true;
    struct Kind
    {
        const char *name;
        int width;
        int height;
        int columns;
    };
    const hui::library::Title first = game("Amber Vault");
    std::vector<std::string> ids = {first.id};
    for (int number = 11; number <= 60; ++number)
    {
        hui::library::Title more = first;
        more.id = "rom-0000000001" + std::to_string(number);
        more.name = "Amber Wake " + std::to_string(number);
        more.path = more.rom = "/mnt/usb0/roms/" + more.name + ".gba";
        library_.titles.push_back(more);
        ids.push_back(more.id);
    }
    library_.emulator.systems.front().games = 51;
    ASSERT_TRUE(hui::library::save_favourites(dir_, ids));
    for (const Kind kind :
         {Kind{"square", 500, 500, 7}, Kind{"tall", 500, 700, 8}, Kind{"wide", 700, 500, 5}})
    {
        std::uint32_t texture = 1000;
        for (hui::library::Title &title : library_.titles)
            dress(title, ++texture, kind.width, kind.height);
        const auto texture_of = [&](int place)
        {
            return game(place == 0 ? "Amber Vault"
                                   : ("Amber Wake " + std::to_string(10 + place)).c_str())
                .texture;
        };
        for (const hui::ui::Theme &look : hui::ui::themes())
        {
            ASSERT_TRUE(hui::save::write_atomic(dir_ + "/theme.json",
                                                "{\"base\": \"" + std::string(look.id) + "\"}\n")
                            .empty());
            for (const bool systems : {true, false})
            {
                SCOPED_TRACE(std::string(kind.name) + ", " + std::string(look.id) +
                             (systems ? ", a system" : ", Favourites"));
                auto design = show(in_view("grid"));
                if (systems)
                    to_emulators(*design);
                else
                {
                    for (int i = 0; i < 4; ++i)
                        send(*design, press(hui::Action::page_next));
                }
                const auto cover = [&](int place)
                {
                    const std::vector<Face> all = pictures(*design, texture_of(place));
                    return all.size() == 1 ? all[0].at : hui::gfx::Rect{};
                };
                // The second row's place, before and after it has the focus.
                const float before = cover(1 + kind.columns).y;
                const float row = before - cover(1).y;
                ASSERT_GT(row, 200.0f);
                send(*design, nav(Direction::down));
                const bool two = !systems || std::string(kind.name) != "tall";
                const float moved = before - cover(1 + kind.columns).y;
                if (two)
                    EXPECT_LT(std::fabs(moved), 32.0f);
                else
                    EXPECT_NEAR(moved, row, 1.0f);
                for (int i = 0; i < 12; ++i)
                    send(*design, nav(Direction::down));
                // Eight, seven or eleven rows: 51 games.
                const hui::gfx::Rect last = cover(50);
                const hui::gfx::Rect over = cover(50 - kind.columns);
                EXPECT_GT(last.y + last.h, 840.0f);
                EXPECT_LT(last.y + last.h, 920.0f);
                const float top = systems ? 336.0f : 280.0f;
                EXPECT_GT(over.y + over.h - std::max(over.y, top), over.h * 0.5f);
            }
        }
    }
}

// A label keeps inside its cover, however long: a player's own has up to 24
// letters, and a tall case is narrow. The favourites' star stands beside it,
// or under one that reaches into its corner, whose first letter it hid.
TEST_F(LibraryViews, ALabelKeepsInsideItsCover)
{
    settings_.reduced_motion = true;
    hui::library::Title &title = game("Amber Vault");
    ASSERT_TRUE(hui::library::save_favourites(dir_, {title.id}));
    for (const int width : {500, 700, 980})
    {
        dress(title, 41, width, 700);
        for (const std::string text :
             {"GBA", "MASTER SYSTEM", "Rainy days, two players", "COUCH CO-OP WITH FRIENDS"})
        {
            SCOPED_TRACE(text + " on " + std::to_string(width));
            hui::orion::LibraryPrefs prefs = in_view("grid");
            prefs.add_label(text, 0x12ab56, 0x08101c);
            prefs.set_title_label(title.id, prefs.labels[0].id);
            auto design = show(prefs);
            to_emulators(*design);
            const std::vector<Face> on = pictures(*design, 41);
            ASSERT_EQ(on.size(), 1u);
            const hui::gfx::Rect &cover = on[0].at;
            const auto of_colour = [&](std::uint32_t colour)
            {
                const hui::gfx::Color wanted = hui::gfx::Color::rgb(colour);
                std::vector<hui::gfx::Rect> all;
                for (const hui::gfx::Instance &one : frame_.scene.instances())
                {
                    if (static_cast<hui::gfx::Shape>(static_cast<int>(one.params[3])) ==
                            hui::gfx::Shape::rounded_rect &&
                        std::fabs(one.color_top[0] - wanted.r) < 0.002f &&
                        std::fabs(one.color_top[1] - wanted.g) < 0.002f &&
                        std::fabs(one.color_top[2] - wanted.b) < 0.002f && one.color_top[3] > 0.5f)
                        all.push_back({one.rect[0], one.rect[1], one.rect[2], one.rect[3]});
                }
                return all;
            };
            const std::vector<hui::gfx::Rect> pills = of_colour(0x12ab56);
            ASSERT_EQ(pills.size(), 1u);
            const hui::gfx::Rect pill = pills[0];
            EXPECT_GT(pill.x, cover.x + 8.0f);
            EXPECT_LT(pill.x + pill.w, cover.x + cover.w - 8.0f);
            // Its text, whole or as much of it as there is room for.
            placed(*design);
            int texts = 0;
            for (const hui::testing::Reading &one :
                 hui::testing::FrameReader(frame_, hui::gfx::Color{}).read())
            {
                if (one.box.y < pill.y - 10.0f || one.box.y + one.box.h > pill.y + pill.h + 10.0f ||
                    one.box.x > pill.x + pill.w || one.box.x + one.box.w < pill.x)
                    continue;
                ++texts;
                const hui::gfx::Rect ink = ink_of(one, context_.fonts.semibold);
                EXPECT_GT(ink.x, pill.x + 4.0f) << one.text;
                EXPECT_LT(ink.x + ink.w, pill.x + pill.w - 4.0f) << one.text;
                EXPECT_NEAR(ink.cy(), pill.cy(), 2.5f) << one.text; // (some hang lower)
                EXPECT_EQ(one.text.substr(0, 3), text.substr(0, 3));
                if (text.size() < 14 || (text[0] == 'R' && width > 500))
                    EXPECT_EQ(one.text, text);
            }
            EXPECT_EQ(texts, 1);
            const std::vector<hui::gfx::Rect> discs = of_colour(0x0b0e20);
            ASSERT_EQ(discs.size(), 1u);
            const hui::gfx::Rect star = discs[0];
            EXPECT_GT(star.x, cover.x);
            EXPECT_GT(star.y, cover.y);
            if (star.x + star.w > pill.x)
                EXPECT_GT(star.y, pill.y + pill.h);
            else
                EXPECT_LT(star.y, pill.y + pill.h);
        }
    }
}

// The player's own pictures of cases stand in for ORION's drawing, flat and
// in 3D, with the game's cover in the picture's window; Settings turns them
// off. A picture of a sleeve alone goes inside the moulding ORION draws.
TEST_F(LibraryViews, ThePlayersCasePicturesHoldTheCovers)
{
    settings_.reduced_motion = true;
    hui::library::Title &gba = game("Amber Vault");
    gba.texture = 41;
    gba.icon_width = 512;
    gba.icon_height = 512;
    int shown = 0;
    for (const bool cases_3d : {false, true})
    {
        for (const bool solid : {false, true})
        {
            for (const bool sleeve : {false, true})
            {
                hui::library::CaseTemplate shell;
                shell.key = hui::library::case_key(gba, nullptr);
                shell.texture = 51;
                shell.width = 600;
                shell.height = 760;
                shell.window_x = 0.1f;
                shell.window_y = 0.12f;
                shell.window_w = 0.8f;
                shell.window_h = 0.76f;
                shell.window_solid = solid;
                shell.sleeve = sleeve;
                library_.cases = {shell};
                hui::orion::LibraryPrefs prefs = in_view("cases", cases_3d);
                auto design = show(prefs);
                to_emulators(*design);
                const std::string where = std::string(cases_3d ? "3D" : "flat") +
                                          (solid ? ", solid window" : ", clear window") +
                                          (sleeve ? ", a sleeve" : ", a whole case");
                EXPECT_TRUE(draws(*design, 51)) << where;
                EXPECT_TRUE(draws(*design, 41)) << where;
                expect_drawable(*design);
                if (cases_3d)
                {
                    send(*design, nav(Direction::down));
                    EXPECT_TRUE(played(Cue::toggle)) << where;
                    expect_drawable(*design);
                }
                // The next system's game has no picture of its case.
                next_system(*design);
                EXPECT_FALSE(draws(*design, 51)) << where;
                prefs.case_pictures = false;
                auto plain = show(prefs);
                to_emulators(*plain);
                EXPECT_FALSE(draws(*plain, 51)) << where;
                EXPECT_TRUE(draws(*plain, 41)) << where;
                ++shown;
            }
        }
    }
    EXPECT_EQ(shown, 8);
}

// A full cover (the sleeve laid flat: back, spine, front) dresses a 3D case
// all round: its front part faces the player, its back shows when the case
// is turned. A jewel case's tray card is the full cover's back.
TEST_F(LibraryViews, AFullCoverGoesAllRoundItsCase)
{
    settings_.reduced_motion = true;
    std::uint32_t texture = 60;
    for (const char *name : {"Cinder Atlas", "Dusk Harbour", "Ember Run"})
    {
        hui::library::Title &title = game(name);
        title.texture = ++texture; // 61, 63, 65: the box art
        title.icon_width = 500;
        title.icon_height = 500;
        title.full_texture = ++texture; // 62, 64, 66: the full cover
        title.full_width = 1600;
        title.full_height = title.system == "Sony - PlayStation" ? 680 : 1130;
    }
    auto design = show(in_view("cases"));
    to_emulators(*design);
    next_system(*design); // GBA, SNES, then the jewel case
    next_system(*design);
    // A jewel case: the booklet under its lid stays the box art, the tray
    // card behind is the full cover's.
    EXPECT_TRUE(says(*design, "Cinder Atlas"));
    EXPECT_TRUE(draws(*design, 61));
    send(*design, nav(Direction::down));
    EXPECT_TRUE(draws(*design, 62));
    // Moulded cases: the full cover in front and behind, the box art nowhere.
    for (const std::uint32_t full : {64u, 66u})
    {
        next_system(*design);
        EXPECT_TRUE(draws(*design, full)) << full;
        EXPECT_FALSE(draws(*design, full - 1)) << full;
        send(*design, nav(Direction::down));
        EXPECT_TRUE(played(Cue::toggle)) << full;
        EXPECT_TRUE(draws(*design, full)) << full;
        expect_drawable(*design);
    }
}

// Open case shows what a game comes on, as it is made for its system: a
// cartridge with the game's box art on its label, or a disc with its name on
// it, the system's under it. The library waits meanwhile, and Circle closes
// the case.
TEST_F(LibraryViews, OpeningACaseShowsWhatIsInIt)
{
    settings_.reduced_motion = true;
    std::uint32_t texture = 40;
    for (const char *name : {"Amber Vault", "Brass Meridian", "Cinder Atlas"})
    {
        hui::library::Title &title = game(name);
        title.texture = ++texture;
        title.icon_width = 512;
        title.icon_height = 512;
    }
    auto design = show(in_view("cases"));
    to_emulators(*design);
    constexpr const char *kMarks[] = {"GAME BOY ADVANCE", "SUPER NES", "PLAYSTATION"};
    std::size_t opened[3] = {0, 0, 0};
    std::size_t which = 0;
    for (const char *name : {"Amber Vault", "Brass Meridian", "Cinder Atlas"})
    {
        ASSERT_TRUE(says(*design, name));
        EXPECT_FALSE(says(*design, kMarks[which]));
        const std::size_t closed = shapes(*design);
        choose(*design, "Open case");
        EXPECT_TRUE(played(Cue::toggle)) << name;
        opened[which] = shapes(*design);
        // Its cover is on the cartridge. A disc has its name, and the lid of
        // its case has turned over: the front is not seen.
        EXPECT_EQ(draws(*design, 41u + static_cast<std::uint32_t>(which)), which < 2) << name;
        EXPECT_TRUE(says(*design, kMarks[which])) << screen(*design);
        expect_drawable(*design);
        // Nothing else has the input: the shelf does not turn, no menu opens.
        send(*design, press(hui::Action::jump_next));
        send(*design, press(hui::Action::menu));
        EXPECT_TRUE(says(*design, name)) << name;
        EXPECT_FALSE(says(*design, "Rename\xe2\x80\xa6")) << name;
        send(*design, press(hui::Action::back));
        EXPECT_EQ(shapes(*design), closed) << name;
        next_system(*design);
        ++which;
    }
    // No two systems' are the same drawing.
    EXPECT_NE(opened[0], opened[1]);
    EXPECT_NE(opened[0], opened[2]);
    EXPECT_NE(opened[1], opened[2]);
}

// The case that stands on the page is the one that opens, on the shelf and in
// the full screen view, with depth and without: at every moment there is one,
// first where it stood, and there again once it is shut. The page had kept a
// second, darker one behind the scene.
TEST_F(LibraryViews, TheCaseOnThePageIsTheOneThatOpens)
{
    dress(game("Amber Vault"), 41, 512, 512);
    dress(game("Brass Meridian"), 42, 512, 512);
    // Its cover on a case that is closed: as large as that, not as on a tile
    // or on a cartridge. On the page, or in the scene over it.
    struct Cover
    {
        hui::gfx::Rect at;
        float opacity = 0.0f;
    };
    const auto covers = [this](const hui::app::Concept &design, bool page)
    {
        frame_.reset();
        design.draw(frame_);
        std::vector<Cover> all;
        const hui::gfx::DrawList &list = page ? frame_.scene : frame_.overlay;
        for (const hui::gfx::Run &run : list.runs())
        {
            for (std::size_t i = 0; run.texture == 41 && i < run.count; ++i)
            {
                const hui::gfx::Instance &one = list.instances()[run.first + i];
                const auto shape = static_cast<hui::gfx::Shape>(static_cast<int>(one.params[3]));
                hui::gfx::Rect at{one.rect[0], one.rect[1], one.rect[2], one.rect[3]};
                if (shape == hui::gfx::Shape::quad && one.params[0] > 0.5f)
                {
                    const auto [left, right] = std::minmax(
                        {one.rect[0], one.rect[2], one.border_color[0], one.border_color[2]});
                    const auto [top, bottom] = std::minmax(
                        {one.rect[1], one.rect[3], one.border_color[1], one.border_color[3]});
                    at = {left, top, right - left, bottom - top};
                }
                else if (shape != hui::gfx::Shape::image)
                    continue;
                if (at.w > 260.0f)
                    all.push_back({at, one.color_top[3]});
            }
        }
        return all;
    };
    const auto apart = [](const hui::gfx::Rect &a, const hui::gfx::Rect &b)
    {
        return std::max({std::fabs(a.x - b.x), std::fabs(a.y - b.y), std::fabs(a.w - b.w),
                         std::fabs(a.h - b.h)});
    };
    for (const bool full : {false, true})
    {
        for (const bool deep : {true, false})
        {
            for (const bool look : {true, false})
            {
                SCOPED_TRACE((full ? "full screen, " : "shelf, ") +
                             std::string(deep ? "3D, " : "flat, ") + (look ? "opened" : "started"));
                hui::orion::LibraryPrefs prefs = in_view("cases", deep);
                prefs.full_screen = full;
                auto design = show(prefs);
                to_emulators(*design);
                send(*design, idle(), 2.0f);
                ASSERT_EQ(covers(*design, false).size(), 0u);
                const std::vector<Cover> rests = covers(*design, true);
                ASSERT_EQ(rests.size(), 1u) << screen(*design);
                const hui::gfx::Rect rest = rests[0].at;
                if (look)
                {
                    send(*design, press(hui::Action::menu));
                    ASSERT_NO_FATAL_FAILURE(onto(*design, "Open case"));
                }
                // There it is the page's. A flat one turns into the one that
                // opens on the way: that comes over it.
                const auto follow = [&](hui::gfx::Rect last, float first, int frames, bool there)
                {
                    float over = there ? 0.0f : 1.0f;
                    for (int frame = 0; frame < frames; ++frame)
                    {
                        SCOPED_TRACE(frame);
                        EXPECT_TRUE(covers(*design, true).empty()) << "a second one";
                        const std::vector<Cover> now = covers(*design, false);
                        EXPECT_EQ(now.size(), deep ? 1u : 2u);
                        if (now.empty())
                            break;
                        EXPECT_FLOAT_EQ(now[0].opacity, 1.0f);
                        EXPECT_LT(apart(now[0].at, last), frame == 0 ? first : 80.0f);
                        last = now[0].at;
                        if (!deep && now.size() == 2)
                        {
                            const float more = now[1].opacity - over;
                            EXPECT_GE(there ? more : -more, 0.0f);
                            EXPECT_LT(std::fabs(more), 0.2f);
                            over = now[1].opacity;
                        }
                        send(*design, idle(), 0.0f);
                    }
                    return last;
                };
                send(*design, press(hui::Action::confirm), 0.0f);
                const hui::gfx::Rect opens = follow(rest, 25.0f, 17, true);
                EXPECT_GT(apart(opens, rest), 100.0f) << "it stands where it stood";
                send(*design, idle(), look ? 1.5f : 0.4f);
                EXPECT_TRUE(covers(*design, true).empty()) << "a second one";
                if (look)
                {
                    // It is shut in 0.37 s, and at its place 0.2 s later.
                    send(*design, press(hui::Action::back), 0.0f);
                    for (int frame = 0; frame < 23; ++frame)
                        send(*design, idle(), 0.0f);
                    const hui::gfx::Rect ends = follow(opens, 60.0f, 9, false);
                    EXPECT_LT(apart(ends, rest), 40.0f);
                    // And handed over: in no frame is there none, or are there
                    // two.
                    for (int frame = 0; frame < 20; ++frame)
                    {
                        EXPECT_EQ((covers(*design, false).empty() ? 0u : 1u) +
                                      covers(*design, true).size(),
                                  1u)
                            << frame;
                        send(*design, idle(), 0.0f);
                    }
                }
                send(*design, idle(), look ? 0.2f : 3.5f);
                EXPECT_TRUE(covers(*design, false).empty());
                const std::vector<Cover> again = covers(*design, true);
                ASSERT_EQ(again.size(), 1u);
                EXPECT_LT(apart(again[0].at, rest), 1.0f);
            }
        }
    }
}

// Where nothing moves the case is open at once and shut at once, and there is
// no second one on the page meanwhile either.
TEST_F(LibraryViews, AnOpenCaseIsNotOnThePageWithoutMotionEither)
{
    settings_.reduced_motion = true;
    dress(game("Amber Vault"), 41, 512, 512);
    const auto on_page = [this](const hui::app::Concept &design)
    {
        draws(design, 41);
        std::size_t large = 0;
        for (const hui::gfx::Run &run : frame_.scene.runs())
        {
            for (std::size_t i = 0; run.texture == 41 && i < run.count; ++i)
            {
                const hui::gfx::Instance &one = frame_.scene.instances()[run.first + i];
                const bool sheet = static_cast<hui::gfx::Shape>(static_cast<int>(one.params[3])) ==
                                   hui::gfx::Shape::quad;
                large += std::fabs(sheet ? one.rect[0] - one.rect[2] : one.rect[2]) > 260.0f;
            }
        }
        return large;
    };
    for (const bool full : {false, true})
    {
        SCOPED_TRACE(full ? "full screen" : "shelf");
        hui::orion::LibraryPrefs prefs = in_view("cases", true);
        prefs.full_screen = full;
        auto design = show(prefs);
        to_emulators(*design);
        send(*design, idle(), 1.0f);
        const std::size_t before = on_page(*design);
        ASSERT_GE(before, 1u);
        send(*design, press(hui::Action::menu));
        ASSERT_NO_FATAL_FAILURE(onto(*design, "Open case"));
        send(*design, press(hui::Action::confirm), 0.0f);
        EXPECT_EQ(on_page(*design), 0u);
        send(*design, idle(), 1.0f);
        EXPECT_EQ(on_page(*design), 0u);
        send(*design, press(hui::Action::back), 0.0f);
        EXPECT_EQ(on_page(*design), before);
    }
}

// How to shut an opened case stands where the page has its own buttons, and
// was written over them. Those go first, and are back when it is shut.
TEST_F(LibraryViews, HowToShutACaseTakesThePlaceOfThePagesButtons)
{
    for (const bool still : {false, true})
    {
        SCOPED_TRACE(still ? "without motion" : "with motion");
        settings_.reduced_motion = still;
        auto design = show(in_view("cases"));
        to_emulators(*design);
        const float whole = colour_of(*design, "Settings").a;
        ASSERT_GT(whole, 0.5f);
        send(*design, press(hui::Action::menu));
        ASSERT_NO_FATAL_FAILURE(onto(*design, "Open case"));
        send(*design, press(hui::Action::confirm), 0.0f);
        float shut = 0.0f;
        float page = 1.0f;
        for (int frame = 0; frame < 40; ++frame)
        {
            const float now = colour_of(*design, "Close").a;
            const float left = colour_of(*design, "Settings").a / whole;
            EXPECT_GE(now, shut - 0.001f) << frame;
            EXPECT_LE(left, page + 0.001f) << frame;
            EXPECT_LT(std::min(now, left), 0.16f) << frame << ": one over the other";
            if (still || frame > 20)
            {
                EXPECT_GT(now, 0.5f) << frame;
                EXPECT_FLOAT_EQ(left, 0.0f) << frame;
            }
            shut = now;
            page = left;
            send(*design, idle(), 0.0f);
        }
        send(*design, press(hui::Action::back), 0.0f);
        EXPECT_FALSE(says(*design, "Close"));
        send(*design, idle(), 1.0f);
        EXPECT_FLOAT_EQ(colour_of(*design, "Settings").a, whole);
    }
}

// The light round the case in focus lies under it, as large as its front. A
// case that turns is narrower than that, and the light showed beside it as a
// box of its own; it would stay on the shelf as one, ring and all, when the
// case has left that for the launch scene. They go with it and fade.
TEST_F(LibraryViews, NoLightIsLeftBesideACase)
{
    dress(game("Amber Vault"), 41, 512, 512);
    // What lies round a case, as large as it (the cases are sheets in
    // perspective): how much of a light, or of that and a ring.
    const auto round = [](const hui::gfx::DrawList &list, const hui::gfx::Rect &place, bool ring)
    {
        float most = 0.0f;
        for (const hui::gfx::Instance &one : list.instances())
        {
            const auto shape = static_cast<hui::gfx::Shape>(static_cast<int>(one.params[3]));
            const bool light =
                shape == hui::gfx::Shape::shadow &&
                std::max({one.color_top[0], one.color_top[1], one.color_top[2]}) > 0.1f;
            if (!light && !(ring && shape == hui::gfx::Shape::rounded_rect))
                continue;
            const hui::gfx::Rect at{one.rect[0], one.rect[1], one.rect[2], one.rect[3]};
            if (std::fabs(at.cx() - place.cx()) < 30.0f &&
                std::fabs(at.cy() - place.cy()) < 40.0f && at.w > place.w * 0.8f &&
                at.w < place.w * 1.4f && at.h > place.h * 0.8f && at.h < place.h * 1.4f)
                most = std::max({most, one.color_top[3], one.border_color[3]});
        }
        return most;
    };
    int lit = 0;
    for (const hui::ui::Theme &look : hui::ui::themes())
    {
        ASSERT_TRUE(hui::save::write_atomic(dir_ + "/theme.json",
                                            "{\"base\": \"" + std::string(look.id) + "\"}\n")
                        .empty());
        for (const char *ring : {"theme", "aurora"})
        {
            SCOPED_TRACE(std::string(look.id) + ", " + ring);
            auto design = show(in_view("cases"));
            to_emulators(*design);
            send(*design, idle(), 1.0f);
            const std::vector<Face> front = faces(*design, 41);
            ASSERT_EQ(front.size(), 1u);
            const hui::gfx::Rect place = front[0].at;
            const float rest = round(frame_.scene, place, false);
            lit += rest > 0.1f ? 1 : 0;
            EXPECT_GT(round(frame_.scene, place, true), 0.1f);

            send(*design, nav(Direction::down), 0.0f);
            for (int frame = 1; frame < 9; ++frame)
            {
                draws(*design, 41);
                EXPECT_LT(round(frame_.scene, place, false), 0.02f) << frame;
                send(*design, idle(), 0.0f);
            }
            send(*design, idle(), 1.0f);
            draws(*design, 41);
            EXPECT_GE(round(frame_.scene, place, false), rest * 0.75f) << "its back has it again";
            send(*design, nav(Direction::down), 1.0f);

            // A start: nothing of it stays on the shelf.
            send(*design, press(hui::Action::confirm), 0.0f);
            float last = 1.0f;
            std::vector<hui::gfx::Rect> way;
            for (int frame = 0; frame < 17; ++frame)
            {
                const std::vector<Face> now = faces(*design, 41);
                ASSERT_EQ(now.size(), 1u) << frame;
                way.push_back(now[0].at);
                EXPECT_FLOAT_EQ(round(frame_.scene, place, true), 0.0f) << frame;
                const float with_it = round(frame_.overlay, now[0].at, true);
                if (frame == 0)
                    EXPECT_GT(with_it, 0.1f);
                EXPECT_LE(with_it, last + 0.01f) << frame;
                last = with_it;
                send(*design, idle(), 0.0f);
            }
            EXPECT_LT(last, 0.05f);

            // One that was turned round goes the same way with its back to
            // the eye, turns, and has no light beside it as it does.
            send(*design, idle(), 4.0f);
            send(*design, nav(Direction::down), 1.0f);
            const std::size_t back = faces(*design, 41).size();
            send(*design, press(hui::Action::confirm), 0.0f);
            EXPECT_EQ(faces(*design, 41).size(), back) << "it left with its back to the eye";
            for (std::size_t frame = 0; frame < way.size(); ++frame)
            {
                const std::vector<Face> now = faces(*design, 41);
                if (frame > 5 && frame < 12)
                    EXPECT_LT(round(frame_.overlay, way[frame], false), 0.02f) << frame;
                if (frame + 1 == way.size())
                {
                    ASSERT_EQ(now.size(), 1u) << "its front";
                    EXPECT_NEAR(now[0].at.x, way.back().x, 3.0f);
                }
                send(*design, idle(), 0.0f);
            }
        }
    }
    EXPECT_GT(lit, 20) << "looks that light the case in focus";
}

// From a page that shows covers and no cases, a game's case comes up out of
// the dark in the middle, and its cover stays on the page.
TEST_F(LibraryViews, AStartFromTheCoversComesOutOfTheDark)
{
    dress(game("Amber Vault"), 41, 512, 512);
    // On a tab of covers, coming from one of cases too: that has a shelf.
    hui::orion::LibraryPrefs beside = in_view("cases");
    beside.set_tab_view(std::string("sys:") + kSceneGames[0].system, "grid");
    for (const hui::orion::LibraryPrefs &prefs : {in_view("grid"), beside})
    {
        SCOPED_TRACE(prefs.view);
        auto design = show(prefs);
        to_emulators(*design);
        send(*design, idle(), 1.0f);
        const std::size_t covers = pictures(*design, 41).size();
        ASSERT_GT(covers, 0u);
        send(*design, press(hui::Action::confirm), 0.0f);
        float last = 0.0f;
        for (int frame = 0; frame < 17; ++frame)
        {
            EXPECT_EQ(pictures(*design, 41).size(), covers) << frame;
            float opacity = 0.0f;
            for (const hui::gfx::Run &run : frame_.overlay.runs())
            {
                for (std::size_t i = 0; run.texture == 41 && i < run.count; ++i)
                {
                    const hui::gfx::Instance &one = frame_.overlay.instances()[run.first + i];
                    opacity = std::max(opacity, one.color_top[3]);
                    EXPECT_GT(std::min(one.rect[0], one.rect[2] + one.rect[0]), 300.0f) << frame;
                }
            }
            if (frame == 0)
                EXPECT_LT(opacity, 0.5f);
            EXPECT_GE(opacity, last) << frame;
            last = opacity;
            send(*design, idle(), 0.0f);
        }
        EXPECT_GT(last, 0.98f);
    }
}

// What only the page puts on a case stays there: its star is gone from it by
// the time it opens, and not from one moment to the next.
TEST_F(LibraryViews, TheStarOfACaseStaysOnThePage)
{
    dress(game("Amber Vault"), 41, 512, 512);
    const auto star = [this](const hui::app::Concept &design, bool scene)
    {
        frame_.reset();
        design.draw(frame_);
        float opacity = 0.0f;
        const hui::gfx::DrawList &list = scene ? frame_.scene : frame_.overlay;
        for (const hui::gfx::Instance &one : list.instances())
        {
            const auto shape = static_cast<hui::gfx::Shape>(static_cast<int>(one.params[3]));
            if (shape == hui::gfx::Shape::star && one.rect[2] > 20.0f && one.rect[1] > 200.0f)
                opacity = std::max(opacity, one.color_top[3]);
        }
        return opacity;
    };
    auto design = show(in_view("cases"));
    to_emulators(*design);
    ASSERT_FLOAT_EQ(star(*design, true), 0.0f);
    send(*design, press(hui::Action::west), 1.0f);
    ASSERT_FLOAT_EQ(star(*design, true), 1.0f);
    const float others = star(*design, false);
    send(*design, press(hui::Action::confirm), 0.0f);
    float last = 1.0f;
    for (int frame = 0; frame < 18; ++frame)
    {
        EXPECT_FLOAT_EQ(star(*design, true), 0.0f) << frame;
        const float now = std::max(star(*design, false) - others, 0.0f);
        EXPECT_LE(now, last) << frame;
        EXPECT_GT(now, last - 0.2f) << frame;
        last = now;
        send(*design, idle(), 0.0f);
    }
    EXPECT_LT(last, 0.05f);
}

// The library can be read again (a game was deleted, a drive changed) while a
// case is in the player's hands, and its game has another place in the new
// list. A case turned round stays so, and one opened keeps its own cartridge:
// it was the case beside it that turned, and the next game's cartridge.
TEST_F(LibraryViews, ANewListLeavesTheCaseInHandAsItIs)
{
    settings_.reduced_motion = true;
    std::uint32_t texture = 40;
    for (const char *name : {"Amber Vault", "Brass Meridian", "Cinder Atlas"})
    {
        hui::library::Title &title = game(name);
        title.system = game("Amber Vault").system;
        title.texture = ++texture;
        title.icon_width = 512;
        title.icon_height = 512;
        title.sharp_texture = texture + 20;
        title.sharp_width = 512;
        title.sharp_height = 512;
    }
    // Every picture on screen, in the order it is drawn, and on how much.
    using Pictures = std::vector<std::pair<std::uint32_t, std::uint32_t>>;
    const auto pictures = [this](const hui::app::Concept &design)
    {
        Pictures all;
        frame_.reset();
        design.draw(frame_);
        for (const hui::gfx::DrawList *list : {&frame_.scene, &frame_.overlay})
        {
            for (const hui::gfx::Run &run : list->runs())
                all.emplace_back(run.texture, static_cast<std::uint32_t>(run.count));
        }
        return all;
    };
    // The same titles, each in another place: the screen looks as it did.
    const auto read_again = [this](hui::app::Concept &design)
    {
        std::rotate(library_.titles.begin(), library_.titles.begin() + 1, library_.titles.end());
        ++library_.generation;
        send(design, idle());
    };
    auto design = show(in_view("cases"));
    to_emulators(*design);
    send(*design, nav(Direction::right));
    ASSERT_TRUE(says(*design, "Brass Meridian")) << screen(*design);
    const Pictures front = pictures(*design);
    read_again(*design);
    EXPECT_EQ(pictures(*design), front);
    send(*design, nav(Direction::down));
    const Pictures back = pictures(*design);
    ASSERT_NE(back, front);
    read_again(*design);
    EXPECT_EQ(pictures(*design), back);
    send(*design, press(hui::Action::back));
    EXPECT_EQ(pictures(*design), front);
    choose(*design, "Open case");
    const Pictures open = pictures(*design);
    ASSERT_NE(open, front);
    read_again(*design);
    EXPECT_EQ(pictures(*design), open);
    send(*design, press(hui::Action::back));
    EXPECT_EQ(pictures(*design), front);
}

// A game can leave the library while its case is open (its drive was pulled
// out). The case stays until the player closes it, without the cover: that
// texture is gone with its title.
TEST_F(LibraryViews, AGameGoneWhileItsCaseIsOpenTakesItsCoverAlong)
{
    settings_.reduced_motion = true;
    dress(game("Amber Vault"), 41, 512, 512);
    auto design = show(in_view("cases"));
    to_emulators(*design);
    choose(*design, "Open case");
    ASSERT_TRUE(draws(*design, 41));
    std::erase_if(library_.titles,
                  [](const hui::library::Title &title) { return title.name == "Amber Vault"; });
    ++library_.generation;
    send(*design, idle(), 0.5f);
    EXPECT_FALSE(draws(*design, 41));
    EXPECT_TRUE(says(*design, "GAME BOY ADVANCE")) << screen(*design); // still open
    send(*design, press(hui::Action::back));
    EXPECT_FALSE(says(*design, "GAME BOY ADVANCE")) << screen(*design);
    expect_drawable(*design);
}

// One system's games came in a wide box in North America and in a tall one
// in Japan. Each game is in the box its cover was printed for, as large
// beside the other as the two were, and both stand on the same shelf.
TEST_F(LibraryViews, AGameStandsInTheBoxItsCoverWasPrintedFor)
{
    settings_.reduced_motion = true;
    hui::library::Title &wide = game("Brass Meridian");
    hui::library::Title &tall = game("Dusk Harbour");
    tall.system = wide.system;
    dress(wide, 41, 700, 500);
    dress(tall, 42, 500, 905);
    auto design = show(in_view("cases"));
    to_emulators(*design);
    next_system(*design);
    ASSERT_TRUE(says(*design, "Brass Meridian")) << screen(*design);
    const std::vector<Face> first = faces(*design, 41);
    send(*design, nav(Direction::right));
    const std::vector<Face> second = faces(*design, 42);
    ASSERT_EQ(first.size(), 1u);
    ASSERT_EQ(second.size(), 1u);
    EXPECT_NEAR(first[0].at.w / first[0].at.h, 178.0f / 127.0f, 0.02f);
    EXPECT_NEAR(second[0].at.w / second[0].at.h, 105.0f / 190.0f, 0.01f);
    EXPECT_NEAR(second[0].at.h / first[0].at.h, 190.0f / 127.0f, 0.02f);
    EXPECT_NEAR(second[0].at.y + second[0].at.h, first[0].at.y + first[0].at.h, 2.0f);
}

// A shelf of wide boxes is as tall as the screen has room for, but no box
// reaches further over its neighbours than an eighth of its place.
TEST_F(LibraryViews, AWideBoxLeavesItsNeighboursInView)
{
    settings_.reduced_motion = true;
    hui::library::Title &one = game("Brass Meridian");
    hui::library::Title &other = game("Dusk Harbour");
    other.system = one.system;
    dress(one, 41, 700, 500);
    dress(other, 42, 700, 500);
    auto design = show(in_view("cases"));
    to_emulators(*design);
    next_system(*design);
    float at[2] = {0.0f, 0.0f}; // their names stand under their middles
    for (const Placed &text : placed(*design))
    {
        if (text.text == "Brass Meridian")
            at[0] = text.x;
        else if (text.text == "Dusk Harbour")
            at[1] = text.x;
    }
    const float apart = at[1] - at[0];
    ASSERT_GT(apart, 300.0f);
    ASSERT_EQ(faces(*design, 41).size(), 1u);
    EXPECT_GT(faces(*design, 41)[0].at.w, apart);
    EXPECT_LT(faces(*design, 41)[0].at.w, apart * 1.3f);
}

// A game whose box art is not here stands in its system's first case, which
// may be a taller one than those round it are in: it makes itself small, and
// not the whole shelf, until its cover says which case it has.
TEST_F(LibraryViews, AGameWithoutItsCoverTakesTheRoomThereIs)
{
    settings_.reduced_motion = true;
    hui::library::Title &one = game("Brass Meridian");
    hui::library::Title &bare = game("Dusk Harbour");
    one.system = library_.emulator.systems[1].name = "Sega - Saturn";
    dress(one, 41, 500, 500); // Japan's jewel case
    hui::gfx::Rect alone;
    for (const bool both : {false, true})
    {
        if (both)
            bare.system = one.system; // America's case, half as tall again
        auto design = show(in_view("cases"));
        to_emulators(*design);
        next_system(*design);
        EXPECT_EQ(says(*design, "Dusk Harbour"), both);
        ASSERT_EQ(faces(*design, 41).size(), 1u);
        const hui::gfx::Rect at = faces(*design, 41)[0].at;
        if (!both)
        {
            alone = at;
            continue;
        }
        EXPECT_FLOAT_EQ(at.h, alone.h);
        // Nor does it stand out over the shelf, into the tabs.
        constexpr float kShelf = 500.0f;
        for (const hui::gfx::Instance &shape : frame_.scene.instances())
        {
            if (static_cast<hui::gfx::Shape>(static_cast<int>(shape.params[3])) ==
                hui::gfx::Shape::quad)
                EXPECT_GT(std::min(shape.rect[1], shape.rect[3]), at.y + at.h - kShelf);
        }
    }
}

// A square cover has the shape a card has before its picture comes: the shelf
// did not see that it had come, and went on standing as small as for the case
// the game was taken to be in until then.
TEST_F(LibraryViews, ASquareCoverSaysWhichCaseItsGameIsIn)
{
    for (const bool still : {false, true})
    {
        SCOPED_TRACE(still);
        settings_.reduced_motion = still;
        hui::library::Title &title = game("Brass Meridian");
        title.system = library_.emulator.systems[1].name = "Sega - Saturn";
        float tall[2] = {};
        for (const bool late : {false, true})
        {
            dress(title, 0, 0, 0);
            if (!late)
                dress(title, 41, 500, 500);
            auto design = show(in_view("cases"));
            to_emulators(*design);
            next_system(*design);
            send(*design, idle(), 1.0f);
            dress(title, 41, 500, 500);
            send(*design, idle(), 2.0f);
            ASSERT_EQ(faces(*design, 41).size(), 1u);
            tall[late ? 1 : 0] = faces(*design, 41)[0].at.h;
        }
        EXPECT_NEAR(tall[1], tall[0], 1.0f);
    }
}

// Box art that arrives can put a game into a taller case than it stood in.
// The others on its shelf are drawn smaller then, for all to stay as large
// beside one another as they are: they shrink, they do not jump.
TEST_F(LibraryViews, AShelfMakesRoomForATallerCase)
{
    for (const bool still : {false, true})
    {
        settings_.reduced_motion = still;
        hui::library::Title &square = game("Brass Meridian");
        hui::library::Title &other = game("Dusk Harbour");
        square.system = other.system = "Commodore - 64";
        library_.emulator.systems[1].name = "Commodore - 64";
        dress(square, 41, 500, 500);
        dress(other, 42, 500, 500);
        auto design = show(in_view("cases"));
        to_emulators(*design);
        next_system(*design);
        send(*design, idle(), 2.0f);
        ASSERT_EQ(faces(*design, 41).size(), 1u);
        const float before = faces(*design, 41)[0].at.h;
        dress(other, 43, 500, 750);
        std::vector<float> heights;
        for (int frame = 0; frame < 90; ++frame)
        {
            send(*design, idle(), 0.0f);
            heights.push_back(faces(*design, 41)[0].at.h);
        }
        EXPECT_TRUE(std::is_sorted(heights.rbegin(), heights.rend())) << still;
        EXPECT_LT(heights.back(), before * 0.7f) << still;
        if (still)
            EXPECT_FLOAT_EQ(heights.front(), heights.back());
        else
            EXPECT_GT(heights.front(), before * 0.8f);
        ASSERT_EQ(faces(*design, 43).size(), 1u);
        // Turned toward the one in hand, it is a little smaller than it is.
        EXPECT_GT(faces(*design, 43)[0].at.h, heights.back() * 1.2f) << still;
    }
}

// A game without a cover says what it is for: its system's name stands
// across its case, whatever kind of case that is, until the box art is here.
// Without category banners there are none.
TEST_F(LibraryViews, ACaseWithoutACoverSaysItsSystem)
{
    settings_.reduced_motion = true;
    for (const bool banners : {true, false})
    {
        for (const SceneGame &one : kSceneGames)
            game(one.name).icon.clear();
        ASSERT_TRUE(hui::save::write_atomic(dir_ + "/theme.json",
                                            banners ? "{}\n" : "{\"badges\": false}\n")
                        .empty());
        auto design = show(in_view("cases"));
        to_emulators(*design);
        std::uint32_t texture = 40;
        for (const SceneGame &one : kSceneGames)
        {
            ASSERT_TRUE(says(*design, one.name)) << screen(*design);
            const long long bare = written(*design, one.tag);
            expect_drawable(*design);
            dress(game(one.name), ++texture, 500, 500);
            send(*design, idle(), 0.5f);
            EXPECT_EQ(written(*design, one.tag), bare - (banners ? 1 : 0)) << one.name;
            next_system(*design);
        }
    }
}

// However long that name is, the case holds it: a WonderSwan Color's ran out
// over the edge. The one in hand stands in the middle of the screen, so its
// name ends no nearer to the edge than it begins.
TEST_F(LibraryViews, ALongSystemNameStaysOnItsCase)
{
    settings_.reduced_motion = true;
    for (const char *system : {"Bandai - WonderSwan Color", "Sega - Master System - Mark III",
                               "Some - Home Computer With A Very Long Name Indeed"})
    {
        hui::library::Title &title = game("Amber Vault");
        title.system = library_.emulator.systems[0].name = system;
        std::string name = hui::library::short_system_name(system);
        for (char &letter : name)
            letter =
                letter >= 'a' && letter <= 'z' ? static_cast<char>(letter - 'a' + 'A') : letter;
        for (const bool solid : {true, false})
        {
            auto design = show(in_view("cases", solid));
            to_emulators(*design);
            said(*design);
            int found = 0;
            for (const hui::testing::Reading &one :
                 hui::testing::FrameReader(frame_, hui::gfx::Color{}).read())
            {
                if (one.text != name || one.box.y < 300.0f)
                    continue;
                ++found;
                if (solid)
                    EXPECT_LE(one.box.x + one.box.w - 960.0f, 962.0f - one.box.x) << name;
                EXPECT_GT(one.box.w, 60.0f) << name;
            }
            EXPECT_EQ(found, 1) << name << ": " << screen(*design);
        }
    }
}

// A case turned to the side is seen narrower, and letters are as wide as
// ever: the end of a long system name, two wide initials and the star hung
// over its edge. They are level too, and its header slants: the name's end
// hung out of it below. The case beside the one in hand is turned that way,
// and so is the one in hand while the stick holds it.
TEST_F(LibraryViews, WhatIsOnATurnedCaseStaysOnIt)
{
    settings_.reduced_motion = true;
    game("Amber Vault").name = "Wayward Moons";
    game("Brass Meridian").name = "Winter Marches";
    hui::library::Title &moons = game("Wayward Moons");
    hui::library::Title &marches = game("Winter Marches");
    const struct
    {
        const char *system;
        const char *name;
        std::uint32_t header;
    } kinds[] = {{"Bandai - WonderSwan Color", "WONDERSWAN C", 0x4b3fa6},
                 {"Nintendo - Virtual Boy", "VIRTUAL BOY", 0x8c1019},
                 {"Sega - Master System - Mark III", "MASTER SYSTEM", 0x9c1f27},
                 {"Nintendo - Switch", "SWITCH", 0xd5121e}};
    for (const auto &kind : kinds)
    {
        const hui::gfx::Color header = hui::gfx::Color::rgb(kind.header);
        moons.system = marches.system = library_.emulator.systems[0].name = kind.system;
        auto design = show(in_view("cases"));
        to_emulators(*design);
        ASSERT_TRUE(says(*design, "Winter Marches")) << screen(*design);
        if (hui::library::load_favourites(dir_).empty())
            send(*design, press(hui::Action::west));
        // The whole way of the stick is half a turn: these show the front.
        for (const float push : {0.0f, -0.1f, -0.2f, -0.3f, -0.4f, 0.4f, 0.3f, 0.2f, 0.1f})
        {
            SCOPED_TRACE(std::string(kind.system) + " at " + std::to_string(push));
            hui::InputFrame stick = idle();
            stick.stick2_x = push;
            send(*design, stick, 0.0f);
            // The header is the upper 115 thousandths of what is printed.
            const int names =
                stands_on(*design, kind.name, context_.fonts.semibold, header, 0.0f, 0.115f);
            const int letters =
                stands_on(*design, "WM", context_.fonts.display, header, 0.115f, 1.0f);
            if (push == 0.0f)
            {
                EXPECT_EQ(names, 2) << screen(*design);
                EXPECT_EQ(letters, 2) << screen(*design);
            }
            // The star's dark disc.
            const std::vector<Seen> fronts = plain_faces(header);
            const hui::gfx::Color disc = hui::gfx::Color::rgb(0x0b0e20);
            int discs = 0;
            for (const hui::gfx::Instance &one : frame_.scene.instances())
            {
                if (static_cast<hui::gfx::Shape>(static_cast<int>(one.params[3])) !=
                        hui::gfx::Shape::rounded_rect ||
                    std::fabs(one.color_top[0] - disc.r) + std::fabs(one.color_top[1] - disc.g) +
                            std::fabs(one.color_top[2] - disc.b) >
                        0.004f)
                    continue;
                ++discs;
                const float right = one.rect[0] + one.rect[2];
                EXPECT_TRUE(std::any_of(
                    fronts.begin(), fronts.end(), [&](const Seen &front)
                    { return front.left() <= one.rect[0] && right <= front.right() + 0.5f; }))
                    << "a star from " << one.rect[0] << " to " << right;
            }
            EXPECT_EQ(discs, 1);
        }
    }
}

// ORION's ring and the word beside it are one mark: on one line, and both on
// the header, however the case is turned.
TEST_F(LibraryViews, OrionsRingIsInLineWithItsWord)
{
    settings_.reduced_motion = true;
    // The header is dark at its top; its share of what is printed is 0.115.
    const hui::gfx::Color header = hui::gfx::Color::rgb(0x1b1450);
    // A label of the player's own may be long: over all of it the header of a
    // turned case slants more.
    for (const std::string word : {"HOMEBREW", "RAINY DAYS FOR TWO OF US"})
    {
        hui::orion::LibraryPrefs prefs = in_view("cases");
        if (word != "HOMEBREW")
        {
            prefs.add_label(word, hui::orion::kOwnColour, hui::orion::kOwnColour);
            prefs.set_title_label(game("Ciel Ouvert").id, prefs.labels[0].id);
        }
        auto design = show(prefs);
        ASSERT_TRUE(says(*design, "Ciel Ouvert")) << screen(*design);
        // (Turned further it fades: there the word of the case beside it is
        // the one that is read.)
        for (const float push : {0.0f, -0.1f, -0.2f, -0.3f, -0.34f, 0.34f, 0.3f, 0.2f, 0.1f})
        {
            SCOPED_TRACE(word + " at " + std::to_string(push));
            hui::InputFrame stick = idle();
            stick.stick2_x = push;
            send(*design, stick, 0.0f);
            EXPECT_GE(stands_on(*design, word, context_.fonts.semibold, header, 0.0f, 0.115f), 1)
                << screen(*design);
            const std::vector<Seen> fronts = plain_faces(header);
            std::vector<hui::gfx::Rect> rings;
            for (const hui::gfx::Instance &one : frame_.scene.instances())
            {
                // No fill, a border, and as wide as it is high.
                if (static_cast<hui::gfx::Shape>(static_cast<int>(one.params[3])) ==
                        hui::gfx::Shape::rounded_rect &&
                    one.color_top[3] == 0.0f && one.params[1] > 0.0f && one.rect[2] == one.rect[3])
                    rings.push_back({one.rect[0], one.rect[1], one.rect[2], one.rect[3]});
            }
            int words = 0;
            for (const hui::testing::Reading &one :
                 hui::testing::FrameReader(frame_, hui::gfx::Color{}).read())
            {
                if (one.text != word || one.ink.a < 0.03f || one.box.y < 300.0f)
                    continue;
                ++words;
                const hui::gfx::Rect ink = ink_of(one, context_.fonts.semibold);
                const auto ring = std::find_if(rings.begin(), rings.end(),
                                               [&](const hui::gfx::Rect &each)
                                               {
                                                   const float right = each.x + each.w;
                                                   return std::fabs(each.cy() - ink.cy()) < 1.0f &&
                                                          right < ink.x && right > ink.x - each.w;
                                               });
                ASSERT_NE(ring, rings.end()) << "the word at " << ink.x << ", " << ink.cy();
                for (const float x : {ring->x, ring->x + ring->w})
                {
                    EXPECT_TRUE(std::any_of(fronts.begin(), fronts.end(),
                                            [&](const Seen &front)
                                            {
                                                return front.left() <= x && x <= front.right() &&
                                                       ring->y > front.line(0.0f, x) - 0.6f &&
                                                       ring->y + ring->h <
                                                           front.line(0.115f, x) + 0.6f;
                                            }))
                        << "the ring from " << ring->y << " to " << ring->y + ring->h;
                }
            }
            EXPECT_GE(words, 1);
        }
    }
}

// The header of a wide box is low, and slants a good deal along a long label
// once that is turned: its letters are as small as that takes.
TEST_F(LibraryViews, ALongLabelKeepsToASlantingHeader)
{
    settings_.reduced_motion = true;
    const hui::library::Title &title = game("Brass Meridian");
    const std::string label = "RAINY DAYS FOR TWO OF US";
    hui::orion::LibraryPrefs prefs = in_view("cases");
    prefs.add_label(label, 0x12ab56, 0x08101c);
    prefs.set_title_label(title.id, prefs.labels[0].id);
    auto design = show(prefs);
    to_emulators(*design);
    next_system(*design);
    // (At the last of these it has begun to fade.)
    for (const float push :
         {0.0f, -0.1f, -0.2f, -0.3f, -0.34f, -0.37f, 0.37f, 0.34f, 0.3f, 0.2f, 0.1f})
    {
        SCOPED_TRACE(push);
        hui::InputFrame stick = idle();
        stick.stick2_x = push;
        send(*design, stick, 0.0f);
        EXPECT_EQ(stands_on(*design, label, context_.fonts.semibold, hui::gfx::Color::rgb(0x12ab56),
                            0.0f, 0.115f),
                  1)
            << screen(*design);
    }
}

// Nor does the name on a case's back, while the case is not quite round.
TEST_F(LibraryViews, TheNameOnATurnedBackStaysOnIt)
{
    settings_.reduced_motion = true;
    const std::string name = "Captain Merriweather and the Clockwork Sea";
    game("Amber Vault").name = name;
    auto design = show(in_view("cases"));
    to_emulators(*design);
    send(*design, nav(Direction::down));
    for (const float push : {0.0f, -0.1f, -0.2f, -0.3f, -0.4f, 0.4f, 0.3f, 0.2f, 0.1f})
    {
        SCOPED_TRACE(push);
        hui::InputFrame stick = idle();
        stick.stick2_x = push;
        send(*design, stick, 0.0f);
        // Above the pictures.
        const int lines = stands_on(*design, name, context_.fonts.semibold,
                                    hui::gfx::Color::rgb(0x06070d), 0.0f, 0.155f);
        if (std::fabs(push) < 0.35f)
            EXPECT_EQ(lines, 2) << screen(*design);
    }
}

// In the list a tag has the same room around a long word as around a short
// one: the space between its letters was not counted.
TEST_F(LibraryViews, ATagInTheListFitsItsWord)
{
    auto design = show(in_view("list"));
    said(*design);
    const float room = hui::testing::room_beside(frame_, "PS5");
    EXPECT_GT(room, 12.0f);
    EXPECT_LT(room, 40.0f);
    for (const char *tag : {"HOMEBREW", "MEDIA", "PS4"})
        EXPECT_NEAR(hui::testing::room_beside(frame_, tag), room, 3.0f) << tag;
}

// The name under a case is in the middle of it, however wide the case is.
TEST_F(LibraryViews, ANameStandsUnderTheMiddleOfItsCase)
{
    settings_.reduced_motion = true;
    for (const bool cases_3d : {true, false})
    {
        auto design = show(in_view("cases", cases_3d));
        to_emulators(*design);
        for (const SceneGame &one : kSceneGames)
        {
            said(*design);
            int found = 0;
            for (const hui::testing::Reading &name :
                 hui::testing::FrameReader(frame_, hui::gfx::Color{}).read())
            {
                if (name.text != one.name || name.box.y < 700.0f || name.box.y > 990.0f)
                    continue;
                ++found;
                EXPECT_NEAR(name.box.x + name.box.w * 0.5f, 960.0f, 3.0f)
                    << one.name << ", " << cases_3d;
            }
            EXPECT_EQ(found, 1) << one.name << ", " << cases_3d << ": " << screen(*design);
            next_system(*design);
        }
    }
}

// A jewel case's cover is its square booklet, beside the hinge; a wide one, a
// scan of the whole front, lies over the whole lid.
TEST_F(LibraryViews, AJewelCaseHoldsABookletOrAScanOfItsFront)
{
    settings_.reduced_motion = true;
    float left[2] = {0.0f, 0.0f};
    for (const bool scan : {false, true})
    {
        dress(game("Cinder Atlas"), 41, scan ? 575 : 500, 500);
        auto design = show(in_view("cases"));
        to_emulators(*design);
        next_system(*design);
        next_system(*design);
        const std::vector<Face> cover = faces(*design, 41);
        ASSERT_EQ(cover.size(), 1u) << scan;
        EXPECT_NEAR(cover[0].at.w / cover[0].at.h, scan ? 137.0f / 119.0f : 1.0f, 0.01f) << scan;
        EXPECT_NEAR(cover[0].uv.w, 1.0f, 0.01f) << scan;
        left[scan ? 1 : 0] = cover[0].at.x;
    }
    EXPECT_GT(left[0], left[1] + 40.0f);
    // Europe's and Japan's Mega-CD cards are kept with the spines at both
    // their ends: what is too much is cut off those.
    dress(game("Cinder Atlas"), 41, 650, 500);
    auto design = show(in_view("cases"));
    to_emulators(*design);
    next_system(*design);
    next_system(*design);
    const std::vector<Face> cover = faces(*design, 41);
    ASSERT_EQ(cover.size(), 1u);
    EXPECT_NEAR(cover[0].uv.x, 0.057f, 0.01f);
    EXPECT_NEAR(cover[0].uv.x * 2.0f + cover[0].uv.w, 1.0f, 0.001f);
}

// The PlayStation's first games came in long boxes in America, half as tall
// again as a jewel case. In a square one such a cover lost a third of its
// height. ORION's picture is of the jewel case: a long box stands in its own.
TEST_F(LibraryViews, ALongBoxIsNoJewelCase)
{
    settings_.reduced_motion = true;
    hui::library::Title &title = game("Cinder Atlas");
    hui::library::CaseTemplate shell;
    shell.key = hui::library::case_key(title, nullptr);
    shell.texture = 51;
    shell.width = 1024;
    shell.height = 961;
    shell.window_x = 0.154f;
    shell.window_w = 0.846f;
    shell.window_h = 1.0f;
    for (const bool orions : {true, false})
    {
        shell.sleeve = orions;
        library_.cases = {shell};
        for (const bool cases_3d : {true, false})
        {
            for (const int width : {310, 355, 500})
            {
                SCOPED_TRACE(std::to_string(width) + (cases_3d ? ", 3D" : ", flat") +
                             (orions ? ", ORION's picture" : ", the player's"));
                dress(title, 41, width, 500);
                auto design = show(in_view("cases", cases_3d));
                to_emulators(*design);
                next_system(*design);
                next_system(*design);
                ASSERT_TRUE(says(*design, "Cinder Atlas")) << screen(*design);
                const bool own = orions && width < 500;
                EXPECT_EQ(draws(*design, 51), !own);
                const std::vector<Face> on = cases_3d ? faces(*design, 41) : pictures(*design, 41);
                ASSERT_EQ(on.size(), 1u);
                if (!own)
                    continue;
                EXPECT_GT(on[0].uv.w, 0.95f);
                EXPECT_GT(on[0].uv.h, 0.95f);
            }
        }
    }
}

// The PS3's sleeve is shorter than its case, whose clear plastic shows above
// and below it. Drawn over all of the case, a cover lost a tenth of its width.
TEST_F(LibraryViews, ASleeveShorterThanItsCaseIsNotSqueezed)
{
    settings_.reduced_motion = true;
    hui::library::Title &title = game("Cinder Atlas");
    title.system = library_.emulator.systems[2].name = "Sony - PlayStation 3";
    dress(title, 41, 868, 1000);
    hui::library::CaseTemplate shell;
    shell.key = hui::library::case_key(title, nullptr);
    shell.texture = 51;
    shell.width = 869;
    shell.height = 1000;
    shell.window_x = 0.081f;
    shell.window_w = 0.919f;
    shell.window_h = 1.0f;
    // How wide a face shows its picture, and how that is to be: 1 for as it is.
    const auto squeezed = [](const Face &face, float picture)
    { return face.at.w / face.uv.w / (face.at.h / face.uv.h) / picture; };
    for (const bool cases_3d : {true, false})
    {
        for (const bool orions : {true, false})
        {
            SCOPED_TRACE(std::string(cases_3d ? "3D" : "flat") +
                         (orions ? ", ORION's picture" : ", the player's"));
            shell.sleeve = orions;
            library_.cases = {shell};
            auto design = show(in_view("cases", cases_3d));
            to_emulators(*design);
            next_system(*design);
            next_system(*design);
            ASSERT_TRUE(says(*design, "Cinder Atlas")) << screen(*design);
            const std::vector<Face> cover = cases_3d ? faces(*design, 41) : pictures(*design, 41);
            const std::vector<Face> picture = cases_3d ? faces(*design, 51) : pictures(*design, 51);
            ASSERT_EQ(cover.size(), 1u);
            // The player's own picture is of the whole case.
            EXPECT_NEAR(squeezed(cover[0], 0.868f), orions ? 1.0f : 0.914f, 0.02f);
            // ORION's holds covers of other shapes: this one names its console.
            ASSERT_EQ(picture.size(), orions ? 0u : 1u);
            if (!orions)
                EXPECT_NEAR(squeezed(picture[0], 0.869f), 0.914f, 0.02f);
        }
        // A poster stands in ORION's picture, whose sleeve is as short.
        dress(title, 41, 667, 1000);
        shell.sleeve = true;
        library_.cases = {shell};
        auto design = show(in_view("cases", cases_3d));
        to_emulators(*design);
        next_system(*design);
        next_system(*design);
        const std::vector<Face> picture = cases_3d ? faces(*design, 51) : pictures(*design, 51);
        ASSERT_EQ(picture.size(), 1u);
        EXPECT_NEAR(squeezed(picture[0], 0.869f), 1.0f, 0.02f);
        dress(title, 41, 868, 1000);
    }
}

// Spine and front are one sheet of paper: as tall as one another where they
// meet, and the header of the one runs on over the other.
TEST_F(LibraryViews, ASpineIsOneSheetWithItsFront)
{
    settings_.reduced_motion = true;
    hui::library::Title &title = game("Brass Meridian");
    hui::library::Title &other = game("Dusk Harbour");
    dress(title, 41, 868, 1000);
    dress(other, 42, 868, 1000);
    const auto left_edge = [](const Face &face)
    { return std::pair(face.corner[0].y, face.corner[3].y); };
    const auto right_edge = [](const Face &face)
    { return std::pair(face.corner[1].y, face.corner[2].y); };
    const auto beside = [&](const std::vector<Face> &all, const char *what)
    {
        ASSERT_EQ(all.size(), 2u) << what;
        const bool first = all[0].at.x < all[1].at.x;
        const auto [top, bottom] = right_edge(all[first ? 0 : 1]);
        const auto [front_top, front_bottom] = left_edge(all[first ? 1 : 0]);
        ASSERT_GT(bottom - top, 20.0f) << what;
        // The spine's print lies a little deeper in than the corner.
        EXPECT_NEAR((bottom - top) / (front_bottom - front_top), 1.0f, 0.015f) << what;
        EXPECT_NEAR(top, front_top, 1.5f) << what;
    };
    for (const char *system : {"Sony - PlayStation 3", "Sony - PlayStation 2"})
    {
        SCOPED_TRACE(system);
        title.system = other.system = library_.emulator.systems[1].name = system;
        title.full_texture = 62;
        title.full_width = 1600;
        title.full_height = 1000;
        library_.cases.clear();
        auto design = show(in_view("cases"));
        to_emulators(*design);
        next_system(*design);
        send(*design, nav(Direction::right), 1.0f);
        ASSERT_EQ(in_focus(*design), other.id) << screen(*design);
        beside(faces(*design, 62), "its whole sleeve");
        // Without one, the picture of its case: the header goes round. (A
        // poster; a scan of a PS3's front stands in none.)
        title.full_texture = 0;
        dress(title, 41, 667, 1000);
        hui::library::CaseTemplate shell;
        shell.key = hui::library::case_key(title, nullptr);
        shell.texture = 51;
        shell.width = 1000;
        shell.height = 1400;
        shell.window_y = 0.12f;
        shell.window_w = 1.0f;
        shell.window_h = 0.88f;
        shell.sleeve = true;
        library_.cases = {shell};
        design = show(in_view("cases"));
        to_emulators(*design);
        next_system(*design);
        send(*design, nav(Direction::right), 1.0f);
        std::vector<Face> header;
        for (const Face &face : faces(*design, 51))
        {
            if (face.uv.w < 0.5f)
                header.push_back(face);
        }
        ASSERT_EQ(header.size(), 1u);
        EXPECT_NEAR(header[0].uv.w, hui::library::kPlainEdge, 0.0001f);
        EXPECT_NEAR(header[0].uv.h, 0.12f, 0.0001f);
        dress(title, 41, 868, 1000);
    }
}

// Where nobody scanned a case's sleeve its spine has the title's name on it,
// read downward and inside it, on dark print and on light. A cardboard box has
// it on both its sides. One that faces the player shows no side, and a scanned
// sleeve has its own.
TEST_F(LibraryViews, ANameStandsAlongTheSideOfItsCase)
{
    settings_.reduced_motion = true;
    hui::library::Title &one = game("Brass Meridian");
    hui::library::Title &two = game("Dusk Harbour");
    // The names along the sides in the frame, each checked against the side
    // of its colour.
    const auto along = [&](const hui::app::Concept &design, std::uint32_t print)
    {
        said(design);
        const std::vector<Seen> sides = plain_faces(
            hui::gfx::mix(hui::gfx::Color::rgb(print), hui::gfx::Color::rgb(0x000000), 0.22f));
        std::vector<std::string> names;
        for (const hui::testing::Reading &each :
             hui::testing::FrameReader(frame_, hui::gfx::Color{}).read())
        {
            const hui::gfx::Rect &box = each.box;
            if (box.h < box.w * 2.0f || each.text.size() < 4)
                continue;
            names.push_back(each.text);
            EXPECT_GE(each.contrast, 3.0f) << each.text;
            EXPECT_GT(each.ink.a, 0.8f) << each.text;
            EXPECT_GT(each.along.y, box.h * 0.8f) << each.text;
            EXPECT_GT(each.upward.x, box.w * 0.5f) << each.text;
            bool held = false;
            for (const Seen &side : sides)
                held = held ||
                       (side.left() <= box.x && box.x + box.w <= side.right() &&
                        side.corner[0].y <= box.y && side.corner[1].y <= box.y &&
                        box.y + box.h <= side.corner[2].y && box.y + box.h <= side.corner[3].y);
            EXPECT_TRUE(held) << each.text << " from " << box.x << ", " << box.y << ", " << box.w
                              << " x " << box.h;
        }
        return names;
    };
    using Names = std::vector<std::string>;
    struct Kind
    {
        const char *system;
        bool cardboard;
    };
    for (const Kind &kind : {Kind{"Sony - PlayStation 2", false},
                             Kind{"Nintendo - Super Nintendo Entertainment System", true}})
    {
        for (const std::uint32_t print : {0x203050u, 0xf4f4f4u})
        {
            SCOPED_TRACE(std::string(kind.system) + (print > 0x800000u ? ", light" : ", dark"));
            one.system = two.system = library_.emulator.systems[1].name = kind.system;
            for (hui::library::Title *title : {&one, &two})
            {
                dress(*title, title == &one ? 41 : 42, 700, 1000);
                title->edge_known = true;
                title->edge_colour = print;
                title->full_texture = 0;
            }
            auto design = show(in_view("cases"));
            to_emulators(*design);
            next_system(*design);
            ASSERT_EQ(in_focus(*design), one.id) << screen(*design);
            // The other stands at its right and shows its opening side.
            send(*design, idle(), 1.0f);
            EXPECT_EQ(along(*design, print), kind.cardboard ? Names{two.name} : Names{});
            // From its other side the first shows its spine.
            send(*design, nav(Direction::right), 1.0f);
            EXPECT_EQ(along(*design, print), Names{one.name});
            // The right stick turns the one in front.
            hui::InputFrame turning = idle();
            turning.stick2_x = 0.5f;
            for (int frame = 0; frame < 30; ++frame)
                send(*design, turning, 0.0f);
            EXPECT_EQ(along(*design, print), (Names{one.name, two.name}));
            if (kind.cardboard)
                continue;
            one.full_texture = 62;
            one.full_width = 1600;
            one.full_height = 1100;
            design = show(in_view("cases"));
            to_emulators(*design);
            next_system(*design);
            send(*design, nav(Direction::right), 1.0f);
            EXPECT_EQ(faces(*design, 62).size(), 2u);
            EXPECT_EQ(along(*design, print), Names{});
        }
    }
    // One too long for its side is a little smaller, then cut. It keeps off
    // the header that runs round onto the spine.
    hui::library::Title &first = game("Ciel Ouvert");
    first.name = "Ciel Ouvert and the Thousand Lanterns of the Long Northern Shore, "
                 "the Whole Story as It Was Told Then (Europe)";
    dress(first, 43, 700, 1000);
    first.edge_known = true;
    first.edge_colour = 0x203050u;
    auto design = show(in_view("cases"));
    send(*design, nav(Direction::right), 1.0f);
    const Names cut = along(*design, 0x203050u);
    ASSERT_EQ(cut.size(), 1u);
    EXPECT_TRUE(cut[0].ends_with("... (Europe)")) << cut[0];
    EXPECT_GT(cut[0].size(), 30u) << cut[0];
}

// The name on a side comes in as the case is turned toward the eye: where
// only a few pixels of the side show there is none.
TEST_F(LibraryViews, TheNameOnASideComesInAsItTurns)
{
    settings_.reduced_motion = true;
    dress(game("Amber Vault"), 41, 700, 700);
    auto design = show(in_view("cases"));
    to_emulators(*design);
    ASSERT_EQ(in_focus(*design), game("Amber Vault").id) << screen(*design);
    std::vector<float> clear;
    for (int step = 0; step <= 50; ++step)
    {
        // Half pushed it shows its side alone.
        hui::InputFrame turning = idle();
        turning.stick2_x = static_cast<float>(step) * 0.01f;
        for (int frame = 0; frame < 3; ++frame)
            send(*design, turning, 0.0f);
        float now = 0.0f;
        said(*design);
        for (const hui::testing::Reading &each :
             hui::testing::FrameReader(frame_, hui::gfx::Color{}).read())
        {
            if (each.text == "Amber Vault" && each.box.h > each.box.w)
                now = each.ink.a;
        }
        if (!clear.empty())
            EXPECT_GE(now, clear.back() - 0.001f) << step;
        clear.push_back(now);
    }
    EXPECT_EQ(clear.front(), 0.0f);
    EXPECT_GT(clear.back(), 0.85f);
    EXPECT_GT(std::count_if(clear.begin(), clear.end(),
                            [](float each) { return each > 0.05f && each < 0.8f; }),
              0);
}

// What is kept of a PS1 game's case is its jewel case's back: none is asked
// for of one in a long box, and one put together for the other case before is
// not drawn out over this. The player's own scan is worn whatever its shape.
TEST_F(LibraryViews, AnotherCasesSleeveIsNotWorn)
{
    settings_.reduced_motion = true;
    hui::library::Title &title = game("Cinder Atlas");
    title.system = library_.emulator.systems[2].name = "Sega - Saturn";
    struct Sleeve
    {
        int cover; // of 500 high: the case
        int width; // of 1000 high: the whole sleeve
        bool fits;
    };
    for (const Sleeve &seen : {Sleeve{300, 1437, true}, Sleeve{300, 2352, false},
                               Sleeve{500, 2352, true}, Sleeve{500, 1437, false}})
    {
        for (const bool players : {false, true})
        {
            SCOPED_TRACE(std::to_string(seen.cover) + ", " + std::to_string(seen.width) +
                         (players ? ", the player's" : ", ORION's"));
            dress(title, 41, seen.cover, 500);
            title.full_texture = 62;
            title.full_width = seen.width;
            title.full_height = 1000;
            title.full_cover = players ? dir_ + "/case-scans/Cinder Atlas.png"
                                       : dir_ + "/art/full/Sega - Saturn/Cinder Atlas.png";
            auto design = show(in_view("cases"));
            to_emulators(*design);
            next_system(*design);
            next_system(*design);
            ASSERT_TRUE(says(*design, "Cinder Atlas")) << screen(*design);
            // A jewel case shows its booklet in front, whatever is behind.
            EXPECT_EQ(draws(*design, 41), seen.cover == 500 || !(seen.fits || players));
            send(*design, nav(Direction::down));
            EXPECT_EQ(draws(*design, 62), seen.fits || players);
            // Without it, one is drawn, with the game's name.
            EXPECT_EQ(written(*design, "Cinder Atlas"), seen.fits || players ? 1 : 2);
        }
    }
}

// ORION's picture of a PS1 case has the black strip down its left that
// America's have. A cover with a strip of its own showed two side by side,
// and a wide one lost the first letters of its title: it was taken for a scan
// with the case's hinge in it, and is a booklet that was not scanned square.
// Those stand in the plain jewel case, whole. A picture of the player's own is
// used for every cover.
TEST_F(LibraryViews, APs1CoverIsWholeAndHasOneStrip)
{
    settings_.reduced_motion = true;
    struct Cover
    {
        const char *what;
        int width; // of 500 high
        bool strip;
    };
    hui::library::Title &title = game("Cinder Atlas");
    hui::library::CaseTemplate shell;
    shell.key = hui::library::case_key(title, nullptr);
    shell.texture = 51;
    shell.width = 1024;
    shell.height = 961;
    shell.window_x = 0.154f;
    shell.window_y = 0.0f;
    shell.window_w = 0.846f;
    shell.window_h = 1.0f;
    for (const bool cases_3d : {true, false})
    {
        for (const bool orions : {true, false})
        {
            for (const Cover &cover :
                 {Cover{"plain", 500, false}, Cover{"with a strip", 500, true},
                  Cover{"wide", 585, false}, Cover{"wide, with a strip", 585, true}})
            {
                SCOPED_TRACE(std::string(cover.what) + (cases_3d ? ", 3D" : ", flat") +
                             (orions ? ", ORION's picture" : ", the player's"));
                shell.sleeve = orions;
                library_.cases = {shell};
                dress(title, 41, cover.width, 500);
                title.side_strip = cover.strip;
                auto design = show(in_view("cases", cases_3d));
                to_emulators(*design);
                next_system(*design);
                next_system(*design);
                ASSERT_TRUE(says(*design, "Cinder Atlas")) << screen(*design);
                const bool own = cover.strip || cover.width > 500;
                EXPECT_EQ(draws(*design, 51), !(orions && own));
                const std::vector<Face> on = cases_3d ? faces(*design, 41) : pictures(*design, 41);
                ASSERT_EQ(on.size(), 1u);
                EXPECT_GT(on[0].uv.w, 0.97f);
                // A flat case has its system's name over a cover, unless its
                // own strip says it. (The tab says it as well.)
                const bool header = !cases_3d && orions && own && !cover.strip;
                EXPECT_EQ(written(*design, "PS1"), header ? 2 : 1) << screen(*design);
                EXPECT_GT(on[0].uv.h, 0.97f);
                if (orions && own)
                    EXPECT_NEAR(on[0].at.w / on[0].at.h,
                                static_cast<float>(cover.width) / 500.0f / on[0].uv.h, 0.04f);
            }
        }
    }
    // The player's label for it is on the flat case still.
    hui::orion::LibraryPrefs prefs = in_view("cases", false);
    prefs.add_label("SEEN", 0xffc94a, 0x08101c);
    prefs.set_title_label(title.id, prefs.labels[0].id);
    shell.sleeve = true;
    library_.cases = {shell};
    auto design = show(prefs);
    to_emulators(*design);
    next_system(*design);
    next_system(*design);
    EXPECT_TRUE(says(*design, "SEEN")) << screen(*design);
}

// A PS3's and an Xbox's covers have their console's name printed across them,
// in another place than ORION's picture of the case has it. The picture's lay
// over it, and over the first letters of the title. A scan of the whole front
// stands in a case as ORION draws them, with no second name above it. (A dark
// strip down the side says so of a PS1 cover alone.)
TEST_F(LibraryViews, AFrontWithItsConsolesNameOnItIsWhole)
{
    settings_.reduced_motion = true;
    hui::library::Title &title = game("Cinder Atlas");
    title.side_strip = true;
    struct Cover
    {
        const char *system;
        const char *label;
        int width; // of 1000 high
        bool own;
    };
    hui::library::CaseTemplate shell;
    shell.texture = 51;
    shell.width = 710;
    shell.height = 1000;
    shell.window_y = 0.08f;
    shell.window_w = 1.0f;
    shell.window_h = 0.92f;
    shell.window_solid = true;
    for (const bool cases_3d : {true, false})
    {
        for (const bool orions : {true, false})
        {
            for (const Cover &cover : {Cover{"Sony - PlayStation 3", "PS3", 864, true},
                                       Cover{"Sony - PlayStation 3", "PS3", 667, false},
                                       Cover{"Sony - PlayStation 3", "PS3", 1000, false},
                                       Cover{"Microsoft - Xbox", "XBOX", 707, true},
                                       Cover{"Microsoft - Xbox", "XBOX", 600, false},
                                       Cover{"Sony - PlayStation 2", "PS2", 707, false}})
            {
                SCOPED_TRACE(std::string(cover.system) + ", " + std::to_string(cover.width) +
                             (cases_3d ? ", 3D" : ", flat") +
                             (orions ? ", ORION's picture" : ", the player's"));
                title.system = library_.emulator.systems[2].name = cover.system;
                shell.key = hui::library::case_key(title, nullptr);
                shell.sleeve = orions;
                library_.cases = {shell};
                dress(title, 41, cover.width, 1000);
                auto design = show(in_view("cases", cases_3d));
                to_emulators(*design);
                next_system(*design);
                next_system(*design);
                ASSERT_TRUE(says(*design, "Cinder Atlas")) << screen(*design);
                const bool own = orions && cover.own;
                EXPECT_EQ(draws(*design, 51), !own);
                const std::vector<Face> on = cases_3d ? faces(*design, 41) : pictures(*design, 41);
                ASSERT_EQ(on.size(), 1u);
                EXPECT_EQ(written(*design, cover.label), 0) << screen(*design);
                if (!own)
                    continue;
                EXPECT_GT(on[0].uv.w, 0.97f);
                EXPECT_GT(on[0].uv.h, 0.97f);
                EXPECT_NEAR(on[0].at.w / on[0].at.h, static_cast<float>(cover.width) / 1000.0f,
                            cases_3d ? 0.03f : 0.015f);
            }
        }
    }
}

// The Wii U's blue band is curved at its foot. A scan of a whole front goes
// up to the curve: beside its middle white corners were left. Another cover
// leaves them, as the sleeve is white.
TEST_F(LibraryViews, AScanGoesUpToACurvedBand)
{
    settings_.reduced_motion = true;
    hui::library::Title &title = game("Cinder Atlas");
    title.system = library_.emulator.systems[2].name = "Nintendo - Wii U";
    hui::library::CaseTemplate shell;
    shell.key = hui::library::case_key(title, nullptr);
    shell.texture = 51;
    shell.width = 710;
    shell.height = 1000;
    shell.window_y = 0.11f;
    shell.window_w = 1.0f;
    shell.window_h = 0.89f;
    shell.window_rise = 0.07f;
    shell.sleeve = true;
    library_.cases = {shell};
    for (const bool cases_3d : {true, false})
    {
        for (const int width : {711, 1000})
        {
            SCOPED_TRACE(std::to_string(width) + (cases_3d ? ", 3D" : ", flat"));
            dress(title, 41, width, 1000);
            auto design = show(in_view("cases", cases_3d));
            to_emulators(*design);
            next_system(*design);
            next_system(*design);
            const std::vector<Face> on = cases_3d ? faces(*design, 41) : pictures(*design, 41);
            const std::vector<Face> picture = cases_3d ? faces(*design, 51) : pictures(*design, 51);
            ASSERT_EQ(on.size(), 1u);
            ASSERT_EQ(picture.size(), 1u);
            const bool scan = width == 711;
            const auto down = [&](float y) { return (y - picture[0].at.y) / picture[0].at.h; };
            EXPECT_NEAR(down(on[0].at.y), scan ? 0.04f : 0.11f, 0.012f);
            EXPECT_NEAR(on[0].uv.y, scan ? 0.04f : 0.0f, 0.001f);
            EXPECT_NEAR(on[0].uv.y + on[0].uv.h, 1.0f, 0.001f);
            // White paper between the curve and the cover.
            int bare = 0;
            for (const hui::gfx::Instance &one : frame_.scene.instances())
            {
                const auto shape = static_cast<hui::gfx::Shape>(static_cast<int>(one.params[3]));
                const bool quad = shape == hui::gfx::Shape::quad && one.params[0] < 0.5f;
                if ((!quad && shape != hui::gfx::Shape::rounded_rect) || one.color_top[0] < 0.99f ||
                    one.color_top[1] < 0.99f || one.color_top[2] < 0.99f ||
                    one.color_top[3] < 0.99f)
                    continue;
                const float top = one.rect[1];
                const float foot = quad ? one.border_color[3] : one.rect[1] + one.rect[3];
                if (std::fabs(down(top) - 0.04f) < 0.012f && std::fabs(down(foot) - 0.11f) < 0.012f)
                    ++bare;
            }
            EXPECT_EQ(bare, scan ? 0 : 1);
        }
    }
}

// A poster has no console's header at its top: what the band of a case's
// picture hides of it goes half from its top and half from its foot. All of
// it from its top cut its title through.
TEST_F(LibraryViews, APosterIsCutEvenlyUnderACasesBand)
{
    settings_.reduced_motion = true;
    hui::library::Title &title = game("Cinder Atlas");
    title.system = library_.emulator.systems[2].name = "Sony - PlayStation 2";
    hui::library::CaseTemplate shell;
    shell.key = hui::library::case_key(title, nullptr);
    shell.texture = 51;
    shell.width = 710;
    shell.height = 1000;
    shell.window_y = 0.1f;
    shell.window_w = 1.0f;
    shell.window_h = 0.9f;
    shell.window_solid = true;
    shell.sleeve = true;
    library_.cases = {shell};
    for (const bool cases_3d : {true, false})
    {
        for (const int width : {667, 707})
        {
            SCOPED_TRACE(std::to_string(width) + (cases_3d ? ", 3D" : ", flat"));
            dress(title, 41, width, 1000);
            auto design = show(in_view("cases", cases_3d));
            to_emulators(*design);
            next_system(*design);
            next_system(*design);
            const std::vector<Face> on = cases_3d ? faces(*design, 41) : pictures(*design, 41);
            ASSERT_EQ(on.size(), 1u);
            EXPECT_NEAR(on[0].uv.y, width == 667 ? 0.05f : 0.1f, 0.001f);
            EXPECT_NEAR(on[0].uv.h, 0.9f, 0.001f);
        }
    }
}

// Beside the case in focus the flat ones stand in less light, as the 3D ones
// do. They were faded, which showed the stars, and each of their layers,
// through the one above. A star on one is as bright as ever.
TEST_F(LibraryViews, FlatCasesBesideTheOneInFocusAreSolid)
{
    settings_.reduced_motion = true;
    hui::library::Title &first = game("Brass Meridian");
    hui::library::Title &second = game("Dusk Harbour");
    first.system = second.system = library_.emulator.systems[1].name = "Sony - PlayStation 2";
    dress(first, 41, 707, 1000);
    dress(second, 42, 707, 1000);
    ASSERT_TRUE(hui::library::save_favourites(dir_, {first.id, second.id}));
    hui::library::CaseTemplate shell;
    shell.key = hui::library::case_key(first, nullptr);
    shell.texture = 51;
    shell.width = 710;
    shell.height = 1000;
    shell.window_y = 0.1f;
    shell.window_w = 1.0f;
    shell.window_h = 0.9f;
    shell.window_solid = true;
    shell.sleeve = true;
    for (const bool picture : {true, false})
    {
        SCOPED_TRACE(picture);
        library_.cases.clear();
        if (picture)
            library_.cases = {shell};
        auto design = show(in_view("cases", false));
        to_emulators(*design);
        next_system(*design);
        ASSERT_TRUE(says(*design, "Brass Meridian")) << screen(*design);
        const auto light = [&](std::uint32_t texture)
        {
            hui::gfx::Color seen{0.0f, 0.0f, 0.0f, 0.0f};
            for (const hui::gfx::Run &run : frame_.scene.runs())
            {
                for (std::size_t i = 0; run.texture == texture && i < run.count; ++i)
                {
                    const hui::gfx::Instance &one = frame_.scene.instances()[run.first + i];
                    if (static_cast<hui::gfx::Shape>(static_cast<int>(one.params[3])) ==
                        hui::gfx::Shape::image)
                        seen = {one.color_top[0], one.color_top[1], one.color_top[2],
                                one.color_top[3]};
                }
            }
            return seen;
        };
        EXPECT_NEAR(light(41).r, 1.0f, 0.001f);
        EXPECT_NEAR(light(41).a, 1.0f, 0.001f);
        EXPECT_LT(light(42).r, 0.85f);
        EXPECT_GT(light(42).r, 0.5f);
        EXPECT_NEAR(light(42).a, 1.0f, 0.001f);
        const hui::gfx::Color gold = hui::gfx::Color::rgb(0xffc94a);
        int stars = 0;
        for (const hui::gfx::Instance &one : frame_.scene.instances())
        {
            if (static_cast<hui::gfx::Shape>(static_cast<int>(one.params[3])) ==
                    hui::gfx::Shape::star &&
                std::fabs(one.color_top[0] - gold.r) < 0.002f &&
                std::fabs(one.color_top[1] - gold.g) < 0.002f && one.color_top[3] > 0.99f)
                ++stars;
        }
        EXPECT_EQ(stars, 2);
    }
}

// A game's cover is a scan of all of its box, its title often at the very
// top, and a flat case's header lay over that. It stands above the cover, and
// the case is as much taller. Sleeves that have their system's name printed
// across the top themselves get no second one. A square picture leaves room
// for the header on a tall case as it is made.
TEST_F(LibraryViews, AFlatCasesHeaderHidesNothingOfACover)
{
    settings_.reduced_motion = true;
    struct Front
    {
        const char *system;
        const char *label;
        int width; // of 1000 high; 0: the game has no cover
        bool header;
        bool taller; // than the case is made
        bool whole;
    };
    std::erase_if(library_.titles, [](const hui::library::Title &one)
                  { return one.is_rom() && one.name != "Cinder Atlas"; });
    library_.emulator.systems = {library_.emulator.systems[2]};
    hui::library::Title &title = game("Cinder Atlas");
    hui::orion::LibraryPrefs labelled = in_view("cases", false);
    labelled.add_label("SEEN", 0xffc94a, 0x08101c);
    labelled.set_title_label(title.id, labelled.labels[0].id);
    for (const Front &front :
         {Front{"Sega - Mega Drive - Genesis", "GENESIS", 710, true, true, true},
          Front{"Sega - Mega Drive - Genesis", "GENESIS", 0, true, true, false},
          Front{"Nintendo - Super Nintendo Entertainment System", "SNES", 1400, true, true, true},
          Front{"Nintendo - Nintendo DS", "DS", 1110, true, true, true},
          Front{"Nintendo - GameCube", "NGC", 706, false, false, true},
          Front{"Nintendo - GameCube", "NGC", 1000, true, false, false},
          Front{"Nintendo - GameCube", "NGC", 0, true, false, false},
          Front{"Sony - PlayStation Portable", "PSP", 578, false, false, true},
          Front{"Nintendo - Switch", "SWITCH", 618, false, false, true}})
    {
        for (const bool own_label : {false, true})
        {
            SCOPED_TRACE(std::string(front.system) + ", " + std::to_string(front.width) +
                         (own_label ? ", a label" : ""));
            title.system = library_.emulator.systems[0].name = front.system;
            title.icon.clear();
            title.texture = 0;
            title.icon_width = title.icon_height = 0;
            if (front.width > 0)
                dress(title, 41, front.width, 1000);
            auto design = show(own_label ? labelled : in_view("cases", false));
            to_emulators(*design);
            ASSERT_TRUE(says(*design, "Cinder Atlas")) << screen(*design);
            // The case: the tallest plain shape in the middle of the shelf.
            hui::gfx::Rect box;
            const std::vector<Placed> texts = placed(*design);
            for (const hui::gfx::Instance &one : frame_.scene.instances())
            {
                if (static_cast<hui::gfx::Shape>(static_cast<int>(one.params[3])) ==
                        hui::gfx::Shape::rounded_rect &&
                    std::fabs(one.rect[0] + one.rect[2] * 0.5f - 960.0f) < 1.0f &&
                    one.rect[2] < 1000.0f && one.rect[1] > 300.0f && one.rect[3] > box.h &&
                    one.params[1] == 0.0f)
                    box = {one.rect[0], one.rect[1], one.rect[2], one.rect[3]};
            }
            ASSERT_GT(box.h, 200.0f);
            const float cover = static_cast<float>(front.width) / 1000.0f;
            const hui::library::CaseShape made = hui::library::case_shape_of(front.system, cover);
            const float grown = box.h / box.w * made.width / made.height;
            const bool taller = front.taller || (own_label && front.whole);
            if (taller)
                EXPECT_GT(grown, 1.08f);
            else
                EXPECT_NEAR(grown, 1.0f, 0.005f);
            const std::string label = own_label ? "SEEN" : front.label;
            const auto header = std::find_if(texts.begin(), texts.end(),
                                             [&](const Placed &text)
                                             {
                                                 return text.text == label && text.x > box.x &&
                                                        text.x < box.x + box.w && text.y > box.y &&
                                                        text.y < box.y + box.h;
                                             });
            EXPECT_EQ(header != texts.end(), front.header || own_label) << screen(*design);
            const std::vector<Face> on = pictures(*design, 41);
            ASSERT_EQ(on.size(), front.width > 0 ? 1u : 0u);
            if (on.empty())
                continue;
            if (header != texts.end())
                EXPECT_LT(header->y, on[0].at.y);
            EXPECT_EQ(on[0].uv.w > 0.97f && on[0].uv.h > 0.97f, front.whole)
                << on[0].uv.w << " x " << on[0].uv.h;
        }
    }
}

// Beside ORION's picture of a case one that ORION draws has the corners of
// that; where no picture is shown they are all as round as they were.
TEST_F(LibraryViews, FlatCasesOnOneShelfHaveTheSameCorners)
{
    settings_.reduced_motion = true;
    hui::library::Title &scan = game("Brass Meridian");
    hui::library::Title &poster = game("Dusk Harbour");
    scan.system = poster.system = library_.emulator.systems[1].name = "Sony - PlayStation 3";
    dress(scan, 41, 864, 1000);
    dress(poster, 42, 667, 1000);
    hui::library::CaseTemplate shell;
    shell.key = hui::library::case_key(scan, nullptr);
    shell.texture = 51;
    shell.width = 864;
    shell.height = 1000;
    shell.window_x = 0.08f;
    shell.window_w = 0.92f;
    shell.window_h = 1.0f;
    shell.window_solid = true;
    shell.sleeve = true;
    library_.cases = {shell};
    for (const bool shown : {true, false})
    {
        SCOPED_TRACE(shown);
        hui::orion::LibraryPrefs prefs = in_view("cases", false);
        prefs.case_pictures = shown;
        auto design = show(prefs);
        to_emulators(*design);
        next_system(*design);
        EXPECT_EQ(draws(*design, 51), shown);
        for (const std::uint32_t texture : {41u, 42u})
        {
            const std::vector<Face> on = pictures(*design, texture);
            ASSERT_EQ(on.size(), 1u);
            // The plastic round it, that is, not the ring round the case.
            int seven = 0;
            int fourteen = 0;
            for (const hui::gfx::Instance &one : frame_.scene.instances())
            {
                if (static_cast<hui::gfx::Shape>(static_cast<int>(one.params[3])) !=
                        hui::gfx::Shape::rounded_rect ||
                    one.rect[0] > on[0].at.x || one.rect[1] > on[0].at.y ||
                    one.rect[0] + one.rect[2] < on[0].at.x + on[0].at.w ||
                    one.rect[1] + one.rect[3] < on[0].at.y + on[0].at.h)
                    continue;
                seven += one.params[0] == 7.0f ? 1 : 0;
                fourteen += one.params[0] == 14.0f ? 1 : 0;
            }
            EXPECT_EQ(seven > 0, shown) << texture;
            EXPECT_EQ(fourteen > 0, !shown) << texture;
        }
    }
}

// The lid of a jewel case is clear, and its tray black. The light behind the
// one in focus shone through beside the booklet and gave the hinge its colour.
TEST_F(LibraryViews, AJewelCaseShowsItsTrayThroughTheLid)
{
    settings_.reduced_motion = true;
    dress(game("Cinder Atlas"), 41, 500, 500);
    auto design = show(in_view("cases"));
    to_emulators(*design);
    next_system(*design);
    next_system(*design);
    const std::vector<Face> cover = faces(*design, 41);
    ASSERT_EQ(cover.size(), 1u);
    // What lies under the middle of the hinge, once the light is drawn.
    const float x = cover[0].at.x - cover[0].at.w * 0.08f;
    const float y = cover[0].at.cy();
    bool lit = false;
    bool covered = false;
    for (const hui::gfx::Instance &one : frame_.scene.instances())
    {
        const auto shape = static_cast<hui::gfx::Shape>(static_cast<int>(one.params[3]));
        if (shape == hui::gfx::Shape::shadow && one.color_top[3] > 0.1f &&
            one.color_top[0] + one.color_top[1] + one.color_top[2] > 1.0f &&
            std::fabs(one.rect[0] + one.rect[2] * 0.5f - 960.0f) < 40.0f && one.rect[2] > 200.0f)
            lit = true;
        if (lit && shape == hui::gfx::Shape::quad && one.color_top[3] > 0.99f &&
            one.color_top[0] < 0.2f && one.rect[0] < x && one.border_color[0] > x &&
            one.rect[1] < y && one.border_color[1] > y)
            covered = true;
    }
    EXPECT_TRUE(lit);
    EXPECT_TRUE(covered);
}

// The hinge of a flat jewel case stands beside its booklet, as in 3D. With a
// booklet as wide as the case a square cover lost a fifth of its height.
TEST_F(LibraryViews, AFlatJewelCaseHasItsHinge)
{
    settings_.reduced_motion = true;
    hui::library::Title &title = game("Cinder Atlas");
    title.system = library_.emulator.systems[2].name = "Sega - Dreamcast";
    dress(title, 41, 500, 500);
    for (const bool banners : {true, false})
    {
        SCOPED_TRACE(banners);
        ASSERT_TRUE(hui::save::write_atomic(dir_ + "/theme.json",
                                            banners ? "{}\n" : "{\"badges\": false}\n")
                        .empty());
        auto design = show(in_view("cases", false));
        to_emulators(*design);
        next_system(*design);
        next_system(*design);
        const std::vector<Face> on = pictures(*design, 41);
        ASSERT_EQ(on.size(), 1u) << screen(*design);
        EXPECT_GT(on[0].uv.w, 0.97f);
        EXPECT_GT(on[0].uv.h, 0.97f);
        // The case stands in the middle of the screen: its cover, beside the
        // hinge, to the right of that.
        EXPECT_GT(on[0].at.cx() - 960.0f, on[0].at.w * 0.05f);
    }
}

// America's tall Saturn and Sega CD cases have a hinge beside the print too:
// printed over all of the front, a cover was cut at its top and its foot. The
// back has none: its card runs from edge to edge.
TEST_F(LibraryViews, ATallCaseHasItsHingeBesideThePrint)
{
    settings_.reduced_motion = true;
    hui::library::Title &title = game("Cinder Atlas");
    title.system = library_.emulator.systems[2].name = "Sega - Saturn";
    dress(title, 41, 300, 500);
    const auto open = [&](bool cases_3d)
    {
        auto design = show(in_view("cases", cases_3d));
        to_emulators(*design);
        next_system(*design);
        next_system(*design);
        return design;
    };
    for (const bool cases_3d : {true, false})
    {
        SCOPED_TRACE(cases_3d);
        auto design = open(cases_3d);
        const std::vector<Face> on = cases_3d ? faces(*design, 41) : pictures(*design, 41);
        ASSERT_EQ(on.size(), 1u) << screen(*design);
        EXPECT_GT(on[0].uv.w, 0.97f);
        EXPECT_GT(on[0].uv.h, 0.97f);
        EXPECT_GT(on[0].at.cx() - 960.0f, on[0].at.w * 0.05f);
    }
    // Its full cover: the front part beside the hinge, in its own shape.
    title.full_texture = 62;
    title.full_width = 1600;
    title.full_height = 1113;
    auto design = open(true);
    const std::vector<Face> front = faces(*design, 62);
    ASSERT_EQ(front.size(), 1u);
    EXPECT_NEAR(front[0].at.w / front[0].at.h, 0.6f, 0.01f);
    send(*design, nav(Direction::down));
    const std::vector<Face> back = faces(*design, 62);
    ASSERT_EQ(back.size(), 1u);
    EXPECT_LT(back[0].uv.x, 0.01f);
    EXPECT_GT(back[0].at.w, front[0].at.w * 1.1f);
    EXPECT_NEAR(back[0].at.cx(), 960.0f, 3.0f);
}

// Cardboard boxes were made in more shapes than a table can hold. One is as
// its cover asks, and nothing of that is cut off: a wide cover in a tall box
// lost half. However wide or tall, it stands on the shelf between the tabs
// and its name.
TEST_F(LibraryViews, ABoxCutsNothingOffItsCover)
{
    settings_.reduced_motion = true;
    hui::library::Title &title = game("Brass Meridian");
    for (const char *system : {"Nintendo - Super Nintendo Entertainment System",
                               "Nintendo - Virtual Boy", "Sinclair - ZX Spectrum"})
    {
        title.system = library_.emulator.systems[1].name = system;
        for (const int width : {260, 325, 430, 500, 640, 760, 880})
        {
            for (const bool cases_3d : {true, false})
            {
                SCOPED_TRACE(std::string(system) + ", " + std::to_string(width) +
                             (cases_3d ? ", 3D" : ", flat"));
                dress(title, 41, width, 500);
                auto design = show(in_view("cases", cases_3d));
                to_emulators(*design);
                next_system(*design);
                const std::vector<Face> on = cases_3d ? faces(*design, 41) : pictures(*design, 41);
                ASSERT_EQ(on.size(), 1u) << screen(*design);
                EXPECT_GT(on[0].uv.w, 0.95f);
                EXPECT_GT(on[0].uv.h, 0.95f);
                EXPECT_GT(on[0].at.y, 260.0f);
                EXPECT_LT(on[0].at.y + on[0].at.h, 960.0f);
                EXPECT_GT(on[0].at.w, 150.0f);
            }
        }
    }
}

// In the player's picture of a jewel case, whose window lies beside a hinge
// it shows, the cover is whole: whatever shape it was scanned in, it is the
// booklet and has no hinge on it.
TEST_F(LibraryViews, ABookletKeepsItsLeftEdgeInAPictureOfItsCase)
{
    settings_.reduced_motion = true;
    hui::library::Title &title = game("Cinder Atlas");
    hui::library::CaseTemplate shell;
    shell.key = hui::library::case_key(title, nullptr);
    shell.texture = 51;
    shell.width = 1024;
    shell.height = 961;
    shell.window_x = 0.15f;
    shell.window_y = 0.02f;
    shell.window_w = 0.83f;
    shell.window_h = 0.95f;
    library_.cases = {shell};
    for (const int width : {450, 500, 568, 585, 650})
    {
        dress(title, 41, width, 500);
        auto design = show(in_view("cases"));
        to_emulators(*design);
        next_system(*design);
        next_system(*design);
        const std::vector<Face> cover = faces(*design, 41);
        ASSERT_EQ(cover.size(), 1u) << width;
        EXPECT_NEAR(cover[0].uv.x, 0.0f, 0.001f) << width;
        EXPECT_NEAR(cover[0].uv.w, 1.0f, 0.001f) << width;
        EXPECT_NEAR(cover[0].uv.h, 1.0f, 0.001f) << width;
    }
}

// The back ORION draws for a case it has no scan of: the game's name, parts
// of its cover, and the cover itself dark behind them. Nothing on it is
// seen in a mirror, as the cover shining through once was.
TEST_F(LibraryViews, ADrawnBackCarriesTheGamesName)
{
    settings_.reduced_motion = true;
    std::uint32_t texture = 40;
    for (const SceneGame &one : kSceneGames)
        dress(game(one.name), ++texture, 500, 500);
    auto design = show(in_view("cases"));
    to_emulators(*design);
    texture = 40;
    for (const SceneGame &one : kSceneGames)
    {
        ++texture;
        const long long front = written(*design, one.name);
        ASSERT_EQ(front, 1) << one.name;
        send(*design, nav(Direction::down));
        EXPECT_EQ(written(*design, one.name), 2) << one.name;
        const std::vector<Face> parts = faces(*design, texture);
        EXPECT_GE(parts.size(), 4u) << one.name;
        for (const Face &part : parts)
        {
            EXPECT_GT(part.uv.w, 0.0f) << one.name;
            EXPECT_GT(part.uv.h, 0.0f) << one.name;
        }
        expect_drawable(*design);
        next_system(*design);
    }
}

// Three discs of a game with a long name: under their covers and cases, in the
// list, in a wide face as in a narrow one, each says which it is. The end was
// what a cut took, and all three read alike.
TEST_F(LibraryViews, TheDiscsOfALongNameAreToldApart)
{
    settings_.reduced_motion = true;
    const hui::library::Title one = game("Amber Vault");
    for (const char *disc : {"1", "2", "3"})
    {
        hui::library::Title title = one;
        title.id += disc;
        title.path += disc;
        title.rom = title.path;
        title.name = std::string("Long Evening on the Northern Railway of the Outer Isles (Disc ") +
                     disc + ")";
        library_.titles.push_back(title);
    }
    library_.emulator.systems.front().games = 4;
    for (const char *look : {"orion", "pixel", "sketch"})
    {
        ASSERT_TRUE(hui::save::write_atomic(dir_ + "/theme.json",
                                            "{\"base\": \"" + std::string(look) + "\"}\n")
                        .empty());
        for (const char *view : {"grid", "list", "cases", "flat"})
        {
            SCOPED_TRACE(std::string(look) + ", " + view);
            const bool flat = std::string(view) == "flat";
            auto design = show(in_view(flat ? "cases" : view, !flat));
            to_emulators(*design);
            for (const char *disc : {"(Disc 1)", "(Disc 2)", "(Disc 3)"})
            {
                send(*design, nav(Direction::right)); // a case is seen with those beside it
                const std::vector<std::string> all = said(*design);
                const auto named =
                    std::count_if(all.begin(), all.end(), [&](const std::string &text)
                                  { return text.starts_with("Long") && text.ends_with(disc); });
                EXPECT_EQ(named, 1) << disc << ::testing::PrintToString(all);
            }
            expect_drawable(*design);
        }
    }
}

// The name on a drawn back is cut like that too, and keeps its brackets in one
// piece where it is not.
TEST_F(LibraryViews, ABackSaysWhichDiscIsInIt)
{
    settings_.reduced_motion = true;
    hui::library::Title &title = game("Amber Vault");
    for (const char *name :
         {"Long Evening on the Northern Railway (Disc 2)",
          "The Extraordinary Expedition of Captain Merriweather and the Clockwork Sea, Told Again "
          "from Its Beginning to the Very End of the Northern Railway (Disc 2)"})
    {
        SCOPED_TRACE(name);
        title.name = name;
        auto design = show(in_view("cases"));
        to_emulators(*design);
        const auto ends = [&]()
        {
            const std::vector<std::string> all = said(*design);
            return std::count_if(all.begin(), all.end(), [](const std::string &text)
                                 { return text.ends_with("(Disc 2)"); });
        };
        const auto front = ends();
        send(*design, nav(Direction::down));
        EXPECT_EQ(ends(), front + 1) << ::testing::PrintToString(said(*design));
    }
}

// A game starts out of the case it stands in on the shelf, its header and
// its cover on it.
TEST_F(LibraryViews, AGameStartsOutOfTheCaseOnTheShelf)
{
    dress(game("Starfall Arcade"), 41, 512, 512);
    auto design = show(in_view("cases"));
    for (int i = 0; i < 12 && in_focus(*design) != game("Starfall Arcade").id; ++i)
        send(*design, nav(Direction::right), 1.0f);
    ASSERT_EQ(in_focus(*design), game("Starfall Arcade").id);
    send(*design, idle(), 5.0f); // the notes about its star have been read
    const long long bands = written(*design, "PS5");
    const std::size_t covers = faces(*design, 41).size();
    ASSERT_GT(covers, 0u);
    // On its way from there, and as it begins to open, with its disc in it.
    send(*design, press(hui::Action::confirm), 0.1f);
    EXPECT_EQ(written(*design, "PS5"), bands) << screen(*design);
    EXPECT_EQ(faces(*design, 41).size(), covers);
    expect_drawable(*design);
    send(*design, idle(), 0.25f);
    EXPECT_EQ(written(*design, "PS5"), bands + 1) << screen(*design);
    EXPECT_EQ(faces(*design, 41).size(), covers);
}

// The app reads and sends the pictures of a shelf of cases in the order they
// are wished for: the one in front first, then outwards from it.
TEST_F(LibraryViews, AShelfOfCasesWishesForTheOneInFrontFirst)
{
    const std::vector<const char *> shelf = {"Ciel Ouvert",   "Glyph Garden",    "Lantern Row",
                                             "Pocket Cinema", "Starfall Arcade", "Tidal Echo",
                                             "Velvet Circuit"};
    for (const char *name : {"Lantern Row", "Starfall Arcade"})
        game(name).full_cover = dir_ + "/" + name + ".png";
    auto design = show(in_view("cases"));
    const auto wished = [&](const std::vector<std::size_t> &places)
    {
        std::vector<std::string> ids;
        for (const std::size_t place : places)
            ids.push_back(game(shelf[place]).id);
        return ids;
    };
    send(*design, idle());
    EXPECT_EQ(context_.sharp_icons, wished({0, 1, 2, 3}));
    EXPECT_EQ(context_.full_covers, wished({2}));
    for (int i = 0; i < 3; ++i)
        send(*design, nav(Direction::right));
    EXPECT_EQ(context_.sharp_icons, wished({3, 4, 2, 5, 1, 6, 0}));
    EXPECT_EQ(context_.full_covers, wished({4, 2}));
    for (int i = 0; i < 3; ++i)
        send(*design, nav(Direction::right));
    EXPECT_EQ(context_.sharp_icons, wished({6, 5, 4, 3}));
    EXPECT_EQ(context_.full_covers, wished({4}));
}

} // namespace
