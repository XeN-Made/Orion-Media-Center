// ORION Media Center - Tests: the RomM Games screen's lists, and picking games on it.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/romm_browser.hpp"

#include "component_fixture.hpp"
#include "core/save_file.hpp"
#include "question_fixture.hpp"
#include "reading.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace hui
{
namespace
{

library::Title retroarch()
{
    library::ScanOptions options;
    options.roots = {std::string(HUI_SOURCE_DIR) + "/tests/fixtures/retroarch/homebrew"};
    const std::vector<library::Title> titles = library::scan(options);
    return titles.empty() ? library::Title() : titles.front();
}

orion::RommGame game(long long id, const char *slug, const char *name, const char *file)
{
    orion::RommGame out;
    out.id = id;
    out.platform_id = 1;
    out.fs_slug = slug;
    out.name = name;
    out.fs_name = file;
    out.size = 4u << 20;
    return out;
}

// What the screen lists: by system, the console's own games known, the
// saves counted; a system ORION cannot play left out.
TEST(RommBrowser, ListsTheServersGamesBySystem)
{
    std::vector<library::Title> roms;
    const library::Emulator emulator = library::scan_retroarch(retroarch(), &roms);
    ASSERT_FALSE(roms.empty());
    const library::Title &mine = roms.front();
    const std::string folder = mine.system == "Nintendo - Nintendo DS" ? "nds" : "gba";
    const std::string file = mine.path.substr(mine.path.rfind('/') + 1);
    std::vector<orion::RommGame> games = {
        game(1, folder.c_str(), "Another Name", file.c_str()), // the console has it
        game(2, folder.c_str(), "Brand New", "Brand New.bin"),
        game(3, folder.c_str(), "Antique", "Antique.bin"),
        game(4, "not-a-system", "Nowhere", "x.bin"),
    };
    std::vector<orion::RommSave> saves(2);
    saves[0].id = 9;
    saves[0].rom_id = 3;
    saves[1].id = 10;
    saves[1].rom_id = 3;
    saves[1].state = true;
    const library::OwnedGames owned(roms);
    const std::vector<orion::RommEntry> entries =
        orion::romm_entries(games, saves, emulator, owned, "http://nas:3000", "/tmp/orion-none");
    ASSERT_EQ(entries.size(), 3u);
    EXPECT_TRUE(entries[0].owned);
    EXPECT_FALSE(entries[1].owned);
    EXPECT_EQ(entries[2].saves, 1);
    EXPECT_EQ(entries[2].states, 1);
    EXPECT_EQ(entries[1].url, "http://nas:3000/api/roms/2/content/Brand%20New.bin");

    const std::vector<std::string> systems = orion::romm_entry_systems(entries);
    ASSERT_EQ(systems.size(), 1u);
    // Not on the console: by name. With saves: the one. All: the three.
    EXPECT_EQ(orion::romm_view(entries, systems[0], orion::RommFilter::missing),
              (std::vector<int>{2, 1}));
    EXPECT_EQ(orion::romm_view(entries, systems[0], orion::RommFilter::saves),
              (std::vector<int>{2}));
    EXPECT_EQ(orion::romm_view(entries, systems[0], orion::RommFilter::all).size(), 3u);
}

// A game fetched from the server before is marked so when the list opens, one
// that is a folder there by the list of its files, or by the ZIP it came in
// once.
TEST(RommBrowser, KnowsWhatWasDownloadedBefore)
{
    namespace fs = std::filesystem;
    const fs::path folder = fs::temp_directory_path() / "hui-romm-files";
    fs::remove_all(folder);
    fs::create_directories(folder / "gba");
    ASSERT_EQ(save::write_atomic((folder / "gba/Moon Garden (USA).gba").string(), "game"), "");
    ASSERT_EQ(save::write_atomic((folder / "gba/Comet Set.zip").string(), "games"), "");
    std::vector<orion::RommGame> games = {game(1, "gba", "Moon Garden", "Moon Garden (USA).gba"),
                                          game(2, "gba", "Comet Set", "Comet Set"),
                                          game(3, "gba", "Comet Set 2", "Comet Set"),
                                          game(4, "gba", "Brand New", "Brand New.gba"),
                                          game(5, "gba", "Vale", "Vale"),
                                          game(6, "gba", "Moor", "Moor")};
    ASSERT_EQ(save::write_atomic((folder / "gba/Vale.m3u").string(), "a list"), "");
    fs::create_directories(folder / "gba/Moor"); // cut short: it has no list
    for (const std::size_t folders : {1u, 4u, 5u})
        games[folders].multi = true;
    std::string marks;
    for (const orion::RommEntry &entry :
         orion::romm_entries(games, {}, library::Emulator(), library::OwnedGames({}),
                             "http://nas:3000", folder.string()))
        marks += entry.downloaded ? 'd' : '-';
    EXPECT_EQ(marks, "dd--d-");
    fs::remove_all(folder);
}

// A disc whose files lie loose in its system's folder there is one game, as it
// is in the library. A folder of the same name is a game of its own.
TEST(RommBrowser, ADiscsTracksAreNoGames)
{
    const std::vector<orion::RommGame> all = {
        game(1, "psx", "Vale (Track 1)", "Vale (Track 1).bin"),
        game(2, "psx", "Vale (Track 2)", "Vale (Track 2).bin"),
        game(3, "psx", "Vale", "Vale.cue"),
        game(4, "psx", "Fen", "Fen.bin"),
        game(5, "psx", "Fen", "Fen.cue"),
        game(6, "psx", "Kiln", "Kiln.bin"),
        game(7, "psx", "Moor", "Moor.chd"),
        game(8, "gba", "Vale (Track 3)", "Vale (Track 3).bin")};
    std::string ids;
    for (const orion::RommEntry &entry :
         orion::romm_entries(all, {}, library::Emulator(), library::OwnedGames({}),
                             "http://nas:3000", "/tmp/orion-none"))
        ids += std::to_string(entry.game.id) + " ";
    EXPECT_EQ(ids, "3 5 6 7 8 ");
}

// A name is found, and has its place, by the letters the keyboard has: the
// databases a server names its games from write accents, players type none.
TEST(RommBrowser, FindsNamesByTheLettersTheKeyboardHas)
{
    std::vector<orion::RommEntry> entries(5);
    const char *const names[] = {"Zephyr", "Élan Café", "The Fable", "星の庭", "élan café"};
    for (std::size_t i = 0; i < entries.size(); ++i)
        entries[i].game.name = names[i];
    const auto found = [&](const char *query)
    { return orion::romm_view(entries, {}, orion::RommFilter::all, query); };
    EXPECT_EQ(found("elan cafe"), (std::vector<int>{1, 4}));
    EXPECT_EQ(found("CAFÉ"), (std::vector<int>{1, 4}));
    EXPECT_EQ(found("庭"), (std::vector<int>{3}));
    EXPECT_EQ(found("nowhere"), std::vector<int>());
    // By name; two that read the same in the server's order.
    EXPECT_EQ(found(""), (std::vector<int>{1, 4, 2, 0, 3}));
}

class RommBrowserScreen : public hui::testing::ComponentFixture
{
  protected:
    // "Game 1", "Game 2"... of one system.
    static std::vector<orion::RommEntry> games(std::size_t count)
    {
        std::vector<orion::RommEntry> entries(count);
        for (std::size_t i = 0; i < entries.size(); ++i)
        {
            entries[i].game.id = static_cast<long long>(i + 1);
            entries[i].game.name = "Game " + std::to_string(i + 1);
            entries[i].short_name = "GBA";
        }
        return entries;
    }
    // The rows on screen, top to bottom: the game's name, its badge, and "[ ]"
    // for one with a box to tick.
    std::vector<std::string> rows(const orion::RommBrowser &browser)
    {
        ui::Canvas frame = canvas();
        list_.keep_text(true);
        browser.draw(frame);
        const std::vector<std::string> &texts = list_.kept_text();
        const auto line = [this](std::size_t text) { return list_.kept_text_at()[text].y; };
        std::vector<std::string> out;
        for (std::size_t i = 0; i < texts.size(); ++i)
        {
            if (texts[i].rfind("Game ", 0) != 0)
                continue;
            std::string row = texts[i];
            for (std::size_t j = 0; j < texts.size(); ++j)
            {
                if (j != i && std::fabs(line(j) - line(i)) < 20.0f)
                    row += " " + texts[j];
            }
            for (const gfx::Instance &shape : list_.instances())
            {
                const float *rect = shape.rect;
                if (rect[2] == 30.0f && rect[3] == 30.0f &&
                    std::fabs(rect[1] + 15.0f - line(i)) < 20.0f)
                {
                    row += " [ ]";
                    break;
                }
            }
            out.push_back(std::move(row));
        }
        return out;
    }
};

// Cross ticks a game (not one the console has), Square hands the ticked
// ones over, Triangle changes the filter, Circle closes.
TEST_F(RommBrowserScreen, TicksAndDownloadsThePickedGames)
{
    std::vector<orion::RommEntry> entries = games(3);
    entries[2].owned = true;
    orion::RommBrowser browser;
    browser.open(entries, true, feedback_);
    browser.handle(press(Action::jump_next), feedback_); // past Saves, to GBA
    for (int i = 0; i < 30; ++i)
        browser.update(1.0f / 60.0f);
    // Nothing ticked: Square refuses.
    EXPECT_EQ(browser.handle(press(Action::west), feedback_), orion::RommBrowser::Choice::none);
    EXPECT_EQ(browser.handle(press(Action::confirm), feedback_),
              orion::RommBrowser::Choice::none); // ticks Game 1
    EXPECT_EQ(browser.handle(press(Action::west), feedback_), orion::RommBrowser::Choice::download);
    const std::vector<orion::RommEntry> picked = browser.take_picked();
    ASSERT_EQ(picked.size(), 1u);
    EXPECT_EQ(picked[0].game.id, 1);
    EXPECT_TRUE(browser.take_picked().empty());      // the ticks went with them
    browser.handle(press(Action::north), feedback_); // another filter
    browser.update(kFrame);
    ui::Canvas frame = canvas();
    browser.draw(frame);
    expect_drawn("the RomM Games screen");
    EXPECT_EQ(browser.handle(press(Action::back), feedback_), orion::RommBrowser::Choice::closed);
}

// The cursor is always in the list: L2 and R2 change the system from there.
// So what is drawn in the colour of the focus is on the row it is on, and no
// tab is outlined as if the cursor were up there.
TEST_F(RommBrowserScreen, OnlyTheRowInFocusLooksIt)
{
    for (ui::Theme theme : ui::themes())
    {
        theme.focus = {1.0f, 0.0f, 1.0f, 1.0f}; // a colour nothing else has
        orion::RommBrowser browser;
        browser.set_theme(theme, false);
        browser.open(games(3), true, feedback_);
        browser.handle(press(Action::jump_next), feedback_); // past Saves, to GBA
        for (int i = 0; i < 60; ++i)
            browser.update(kFrame);
        ui::Canvas frame = canvas();
        list_.keep_text(true);
        browser.draw(frame);
        // The baseline of a text, in capitals where the theme writes them.
        const auto line = [this](std::string_view text)
        {
            const std::vector<std::string> &texts = list_.kept_text();
            const auto same = [](unsigned char a, unsigned char b)
            { return std::toupper(a) == std::toupper(b); };
            std::size_t at = 0;
            while (at < texts.size() &&
                   !std::equal(texts[at].begin(), texts[at].end(), text.begin(), text.end(), same))
                ++at;
            EXPECT_LT(at, texts.size()) << text;
            return at < texts.size() ? list_.kept_text_at()[at].y : 0.0f;
        };
        const float under_tabs = line("GBA") + 32.0f; // and over the first row
        int lit = 0;
        for (const gfx::Instance &shape : list_.instances())
        {
            const auto in_focus = [](const float *color)
            { return color[0] == 1.0f && color[1] == 0.0f && color[2] == 1.0f && color[3] > 0.0f; };
            if (!in_focus(shape.color_top) && !in_focus(shape.border_color))
                continue;
            ++lit;
            const float middle = shape.rect[1] + shape.rect[3] * 0.5f;
            EXPECT_GT(middle, under_tabs) << theme.name;
            EXPECT_LT(middle, line("Game 2") - 20.0f) << theme.name;
        }
        EXPECT_GT(lit, 0) << theme.name;
    }
}

// What the screen says of itself stays on its sheet in every language and
// theme: the buttons and the reason for an empty list take another line where
// one is too long for them, and the list ends above the buttons.
class RommBrowserWords : public hui::testing::QuestionShown
{
  protected:
    static constexpr float kSheet = 1320.0f;

    std::vector<hui::testing::Reading> read(const orion::RommBrowser &browser)
    {
        ui::Canvas frame = canvas();
        list_.keep_text(true);
        browser.draw(frame);
        return hui::testing::FrameReader(list_, gfx::Color{}).read();
    }
};

TEST_F(RommBrowserWords, StayOnTheSheet)
{
    std::vector<orion::RommEntry> entries(30);
    for (std::size_t i = 0; i < entries.size(); ++i)
    {
        entries[i].game.id = static_cast<long long>(i + 1);
        entries[i].game.name = "Game " + std::to_string(i + 1);
        entries[i].short_name = "GBA";
    }
    int broken = 0;
    for (const i18n::Language *language : every_language())
    {
        i18n::use(language);
        const std::string code = language != nullptr ? language->code : "en";
        for (const ui::Theme &theme : ui::themes())
        {
            orion::RommBrowser browser;
            browser.set_theme(theme, true);
            browser.open(entries, false, feedback_); // no saves read: a note says so
            for (int page = 0; page < 2; ++page)
            {
                for (int i = 0; i < 40; ++i)
                    browser.update(kFrame);
                read(browser); // measures
                for (int i = 0; i < 40; ++i)
                    browser.update(kFrame);
                float list_end = 0.0f;
                float hints = gfx::kVirtualHeight;
                int lines = 0;
                for (const hui::testing::Reading &one : read(browser))
                {
                    if (one.text.rfind("Game ", 0) == 0) // a row, or what is left of it
                    {
                        list_end = std::max(
                            list_end, std::min(one.box.y + one.box.h, one.clip.y + one.clip.h));
                        continue;
                    }
                    EXPECT_GT(one.box.x, gfx::kVirtualWidth - kSheet) << one.text;
                    EXPECT_LT(one.box.x + one.box.w, gfx::kVirtualWidth - 24.0f)
                        << one.text << " in " << theme.name << ", " << code;
                    if (one.box.y < 960.0f)
                        continue;
                    hints = std::min(hints, one.box.y); // a button or more
                    ++lines;
                }
                EXPECT_GE(lines, 1) << theme.name << ", " << code;
                broken += lines > 1 ? 1 : 0;
                EXPECT_LT(list_end, hints) << theme.name << ", " << code;
                browser.handle(press(Action::jump_next), feedback_); // past Saves, to GBA
            }
        }
    }
    EXPECT_GT(broken, 0); // or the test says nothing of the second line
}

// A game on its way says so and takes no tick: ticked again, it came twice.
// Once it is here it says that, and one that did not come can be ticked again.
// All of it where the game is in the list.
TEST_F(RommBrowserScreen, AGameOnItsWayTakesNoTick)
{
    using Choice = orion::RommBrowser::Choice;
    using Rows = std::vector<std::string>;
    const std::string folder = ::testing::TempDir() + "orion-romm-coming/";
    std::filesystem::remove_all(folder);
    ASSERT_TRUE(save::ensure_directory(folder));
    std::vector<orion::RommEntry> entries = games(4);
    for (orion::RommEntry &entry : entries)
        entry.path = folder + entry.game.name + ".gba";
    entries[2].saves = 1;
    orion::RommBrowser browser;
    browser.open(entries, true, feedback_);
    browser.handle(press(Action::jump_next), feedback_); // past Saves, to GBA
    for (int i = 0; i < 60; ++i)
        browser.update(kFrame);
    EXPECT_EQ(rows(browser), (Rows{"Game 1 [ ]", "Game 2 [ ]", "Game 3 1 save [ ]", "Game 4 [ ]"}));
    for (int i = 0; i < 2; ++i) // Game 2 and Game 3
    {
        browser.handle(nav(Direction::down), feedback_);
        browser.handle(press(Action::confirm), feedback_);
    }
    ASSERT_EQ(browser.handle(press(Action::west), feedback_), Choice::download);
    ASSERT_EQ(browser.take_picked().size(), 2u);
    browser.set_coming(entries[1].path, {entries[2].path});
    EXPECT_EQ(rows(browser),
              (Rows{"Game 1 [ ]", "Game 2 Downloading", "Game 3 Waiting", "Game 4 [ ]"}));
    // The cursor is on Game 3 as it was, then on Game 2.
    for (int i = 0; i < 2; ++i)
    {
        feedback_.clear();
        browser.handle(press(Action::confirm), feedback_);
        EXPECT_TRUE(asked(audio::Cue::error));
        EXPECT_EQ(browser.handle(press(Action::west), feedback_), Choice::none);
        browser.handle(nav(Direction::up), feedback_);
    }
    browser.handle(press(Action::confirm), feedback_); // Game 1 meanwhile
    ASSERT_TRUE(save::write_atomic(entries[1].path, "rom").empty());
    browser.set_coming(entries[2].path, {});
    EXPECT_EQ(rows(browser),
              (Rows{"Game 1 [ ]", "Game 2 Downloaded", "Game 3 Downloading", "Game 4 [ ]"}));
    browser.set_coming("", {});
    EXPECT_EQ(rows(browser),
              (Rows{"Game 1 [ ]", "Game 2 Downloaded", "Game 3 1 save [ ]", "Game 4 [ ]"}));
    for (int i = 0; i < 2; ++i)
        browser.handle(nav(Direction::down), feedback_);
    browser.handle(press(Action::confirm), feedback_);
    ASSERT_EQ(browser.handle(press(Action::west), feedback_), Choice::download);
    const std::vector<orion::RommEntry> picked = browser.take_picked();
    ASSERT_EQ(picked.size(), 2u);
    EXPECT_EQ(picked[0].game.id, 1);
    EXPECT_EQ(picked[1].game.id, 3);
    // Looked at anew, the one that is here is left out, as ever.
    for (int i = 0; i < 3; ++i)
        browser.handle(press(Action::north), feedback_);
    EXPECT_EQ(rows(browser), (Rows{"Game 1 [ ]", "Game 3 1 save [ ]", "Game 4 [ ]"}));
    std::filesystem::remove_all(folder);
}

} // namespace
} // namespace hui
